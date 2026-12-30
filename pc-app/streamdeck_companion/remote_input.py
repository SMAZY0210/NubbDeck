"""Keys and knobs for a deck that isn't plugged in: the deck sends what it would have typed
('!rkey', '!rknob', '!rknobpress') and this presses it on this PC.

Only the deck's own action types are accepted: a shortcut (modifiers + one key), a media key,
typed text, and the knobs' volume, scroll, zoom and track actions. Nothing here can run a
program or touch files.
"""
import ctypes
import logging
import platform
import time
from ctypes import wintypes

log = logging.getLogger("remote")
IS_WINDOWS = platform.system() == "Windows"

KEYEVENTF_KEYUP, KEYEVENTF_UNICODE = 0x0002, 0x0004
MOUSEEVENTF_WHEEL = 0x0800
VK = {"ctrl": 0x11, "shift": 0x10, "alt": 0x12, "win": 0x5B}
MOD_CTRL, MOD_SHIFT, MOD_ALT, MOD_WIN = 1, 2, 4, 8

# Arduino USBHIDKeyboard codes (0x80 and up) -> Windows virtual keys
ARDUINO_VK = {
    0xB0: 0x0D, 0xB1: 0x1B, 0xB2: 0x08, 0xB3: 0x09, 0xC1: 0x14,           # return, esc, backspace, tab, caps
    0xD1: 0x2D, 0xD2: 0x24, 0xD3: 0x21, 0xD4: 0x2E, 0xD5: 0x23, 0xD6: 0x22,  # insert, home, pgup, delete, end, pgdn
    0xD7: 0x27, 0xD8: 0x25, 0xD9: 0x28, 0xDA: 0x26,                     # right, left, down, up
    0x80: 0x11, 0x81: 0x10, 0x82: 0x12, 0x83: 0x5B, 0x84: 0x11, 0x85: 0x10, 0x86: 0x12, 0x87: 0x5C,
}
ARDUINO_VK.update({0xC2 + i: 0x70 + i for i in range(12)})   # F1-F12
ARDUINO_VK.update({0xF0 + i: 0x7C + i for i in range(12)})   # F13-F24

# HID consumer usages the deck uses -> Windows media virtual keys
MEDIA_VK = {0xCD: 0xB3, 0xB5: 0xB0, 0xB6: 0xB1, 0xB7: 0xB2, 0xE2: 0xAD, 0xE9: 0xAF, 0xEA: 0xAE}


def _key(vk, up=False):
    ctypes.windll.user32.keybd_event(vk, 0, KEYEVENTF_KEYUP if up else 0, 0)


def _tap(vk):
    _key(vk)
    time.sleep(0.01)
    _key(vk, True)


def _vk_for(code):
    """A shortcut's key: an Arduino special key, or a character (by this keyboard's layout)."""
    if code >= 0x80:
        return ARDUINO_VK.get(code)
    if 0x20 <= code < 0x7F:
        r = ctypes.windll.user32.VkKeyScanW(ctypes.c_wchar(chr(code).lower() if chr(code).isalpha() else chr(code)))
        return None if r == -1 else r & 0xFF
    return None


def _shortcut(mods, code):
    held = [VK[n] for n, bit in (("ctrl", MOD_CTRL), ("shift", MOD_SHIFT), ("alt", MOD_ALT), ("win", MOD_WIN)) if mods & bit]
    vk = _vk_for(code) if code else None
    for m in held:
        _key(m)
    if vk:
        _tap(vk)
    for m in reversed(held):
        _key(m, True)


class _KEYBDINPUT(ctypes.Structure):
    _fields_ = [("wVk", wintypes.WORD), ("wScan", wintypes.WORD), ("dwFlags", wintypes.DWORD),
                ("time", wintypes.DWORD), ("dwExtraInfo", ctypes.c_size_t)]


class _INPUT(ctypes.Structure):
    class _U(ctypes.Union):
        _fields_ = [("ki", _KEYBDINPUT), ("pad", ctypes.c_byte * 32)]
    _anonymous_ = ("u",)
    _fields_ = [("type", wintypes.DWORD), ("u", _U)]


def _type_text(text):
    r"""Types text as Unicode characters, whatever the keyboard layout. \n presses Enter and
    \t Tab (the deck's text boxes are one line), \\ types a backslash."""
    out, i = [], 0
    while i < len(text):
        if text[i] == "\\" and i + 1 < len(text) and text[i + 1] in "nt\\":
            out.append({"n": "\n", "t": "\t", "\\": "\\"}[text[i + 1]])
            i += 2
        else:
            out.append(text[i])
            i += 1
    run = ""
    for ch in out:
        if ch in "\n\t":
            _type_unicode(run)
            run = ""
            time.sleep(0.15)   # the app catches up with the text so far (as on the deck)
            _tap(0x0D if ch == "\n" else 0x09)   # Enter / Tab as real key presses
            time.sleep(0.06)
        else:
            run += ch
    _type_unicode(run)


def _type_unicode(text):
    events = []
    for ch in text[:200]:
        for flags in (KEYEVENTF_UNICODE, KEYEVENTF_UNICODE | KEYEVENTF_KEYUP):
            i = _INPUT(type=1)
            i.ki = _KEYBDINPUT(0, ord(ch) if ord(ch) < 0x10000 else 0x3F, flags, 0, 0)
            events.append(i)
    if events:
        arr = (_INPUT * len(events))(*events)
        ctypes.windll.user32.SendInput(len(events), arr, ctypes.sizeof(_INPUT))


def _wheel(delta):
    ctypes.windll.user32.mouse_event(MOUSEEVENTF_WHEEL, 0, 0, int(delta) * 120, 0)


def handle(parts, text, audio=None):
    """One remote line ('rkey ...', 'rknob ...', 'rknobpress ...') already split; True if handled."""
    if not IS_WINDOWS or not parts:
        return False
    f = dict(p.split("=", 1) for p in parts[1:] if "=" in p)
    try:
        if parts[0] == "rkey":
            kind, mods, code = int(f.get("kind", 0)), int(f.get("mods", 0)), int(f.get("code", 0))
            if kind == 1:
                _shortcut(mods, code)
            elif kind == 2 and code in MEDIA_VK:
                _tap(MEDIA_VK[code])
            elif kind == 3:
                _type_text(text or "")
            return True
        if parts[0] == "rknob":
            fn, delta = f.get("fn"), max(-20, min(20, int(f.get("d", 0))))
            if fn == "volume":
                for _ in range(abs(delta)):
                    _tap(0xAF if delta > 0 else 0xAE)
            elif fn == "scroll":
                _wheel(-delta)
            elif fn == "zoom":
                _key(VK["ctrl"])
                _wheel(delta)
                _key(VK["ctrl"], True)
            elif fn == "tracks":
                for _ in range(abs(delta)):
                    _tap(0xB0 if delta > 0 else 0xB1)
            return True
        if parts[0] == "rknobpress":
            fn = f.get("fn")
            if fn == "mute":
                _tap(0xAD)
            elif fn == "play":
                _tap(0xB3)
            elif fn == "middle":
                ctypes.windll.user32.mouse_event(0x0020, 0, 0, 0, 0)   # middle down
                ctypes.windll.user32.mouse_event(0x0040, 0, 0, 0, 0)   # middle up
            elif fn == "zoomreset":
                _shortcut(MOD_CTRL, ord("0"))
            return True
    except (ValueError, OSError):
        log.warning("bad remote input line: %s", parts)
        return True
    return False

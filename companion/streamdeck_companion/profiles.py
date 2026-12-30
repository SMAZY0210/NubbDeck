"""Keys per app: which app is in front, and the deck's keys for it.

A key set ("profile") replaces some of the 14 keys while its app is the window in front; keys it
doesn't set keep doing what they always do. The deck still sends the keys itself (instant, and
it works in games); the PC only tells it which set to use (PROTOCOL.md, phase 5).
"""
import logging
import platform
import threading
import time

log = logging.getLogger("profiles")

# Clicking these shouldn't drop the keys of the app you were using a moment ago
IGNORED = {"streamdeckv2.exe", "explorer.exe", "python.exe", "pythonw.exe", "shellexperiencehost.exe", "searchhost.exe",
           "startmenuexperiencehost.exe", "lockapp.exe", "taskmgr.exe", "systemsettings.exe"}

# A starting set, until the settings window can make more. Keys 1-3 (Copy, Paste, Undo) and 8-14 stay.
SAMPLE_PROFILES = [
    {"name": "Opera GX", "exe": "opera.exe", "keys": {
        "3": {"kind": 1, "mods": 1, "code": 116, "icon": "Plus", "label": "New tab"},       # Ctrl+T
        "4": {"kind": 1, "mods": 1, "code": 119, "icon": "Cross", "label": "Close tab"},    # Ctrl+W
        "5": {"kind": 1, "mods": 3, "code": 116, "icon": "Refresh", "label": "Reopen"},     # Ctrl+Shift+T
        "6": {"kind": 1, "mods": 0, "code": 0xC6, "icon": "Loop", "label": "Refresh"},      # F5
    }},
]


def front_process():
    """(exe name, full path) of the window in front, or (None, None)."""
    if platform.system() != "Windows":
        return None, None
    try:
        import psutil
        import win32gui
        import win32process
        _, pid = win32process.GetWindowThreadProcessId(win32gui.GetForegroundWindow())
        p = psutil.Process(pid)
        try:
            path = p.exe()
        except Exception:
            path = None
        return p.name(), path
    except Exception:
        return None, None


def front_exe():
    return front_process()[0]


_titles = {}


def app_title(exe, path):
    """A name people know: "Visual Studio Code" rather than "Code.exe" (the program's own description)."""
    from .media import KNOWN_APPS
    low = (exe or "").lower()
    for key, name in KNOWN_APPS.items():
        if low.startswith(key):
            return name
    if path in _titles:
        return _titles[path]
    title = None
    if path:
        try:
            import win32api
            lang, cp = win32api.GetFileVersionInfo(path, "\\VarFileInfo\\Translation")[0]
            title = win32api.GetFileVersionInfo(path, f"\\StringFileInfo\\{lang:04x}{cp:04x}\\FileDescription")
        except Exception:
            title = None
    title = (title or "").strip() or (exe or "An app").rsplit(".", 1)[0]
    _titles[path] = title[:30]
    return _titles[path]


def profile_lines(profile):
    """The '@kp', '@kk' and '@ke' lines that put a set on the deck (None: the usual keys)."""
    if profile is None:
        return ["kp |", "ke"]
    lines = [f"kp | {profile['name'][:22]}"]
    for key, k in sorted(profile.get("keys", {}).items(), key=lambda kv: int(kv[0])):
        label = (k.get("label") or "").replace("|", "/")[:10]
        text = (k.get("text") or "").replace("|", "/")[:40]
        lines.append(f"kk {int(key)} kind={int(k.get('kind', 0))} mods={int(k.get('mods', 0))} code={int(k.get('code', 0))} "
                     f"icon={k.get('icon') or 'None'} | {label} | {text}")
    lines.append("ke")
    return lines


class ProfileWatcher:
    """Follows the window in front and says which key set the deck should use."""

    def __init__(self, settings):
        self.settings = settings
        self.current = None          # the profile in use (dict), or None for the usual keys
        self.front = None
        self.version = 0             # goes up when `current` changes
        self.app_front = None        # the last real app in front (taskbar, Start, Alt+Tab skipped)
        self.app_path = None
        self.app_front_at = 0.0      # when it came to the front (monotonic)
        self._stop = threading.Event()
        if "profiles" not in settings.data:
            settings.data["profiles"] = SAMPLE_PROFILES
            settings.data.setdefault("keys_mode", "auto")   # "auto", "usual", or a profile's name
            settings.save()

    def start(self):
        threading.Thread(target=self._run, name="profiles", daemon=True).start()

    def stop(self):
        self._stop.set()

    def profiles(self):
        return self.settings.data.get("profiles", [])

    def mode(self):
        return self.settings.data.get("keys_mode", "auto")

    def refresh(self):
        """A set was edited: send it again."""
        self._decide(force=True)

    def set_mode(self, mode):
        self.settings.data["keys_mode"] = mode
        self.settings.save()
        self._decide(force=True)

    def _find(self, exe):
        for p in self.profiles():
            if (p.get("exe") or "").lower() == (exe or "").lower():
                return p
        return None

    def _decide(self, force=False):
        exe, path = front_process()
        if exe and exe.lower() not in IGNORED and exe != self.app_front:
            self.app_front, self.app_path, self.app_front_at = exe, path, time.monotonic()
        mode = self.mode()
        if mode == "usual":
            want = None
        elif mode != "auto":
            want = next((p for p in self.profiles() if p.get("name") == mode), None)
        else:
            if exe and exe.lower() in IGNORED and not force:
                return   # the taskbar, the desktop, our own menu: keep what we had
            self.front = exe
            want = self._find(exe)
        if want is not self.current or force:
            if (want or {}).get("name") != (self.current or {}).get("name") or force:
                log.info("keys: %s", want["name"] if want else "usual")
            self.current = want
            self.version += 1

    def _run(self):
        while not self._stop.is_set():
            try:
                self._decide()
            except Exception:
                log.exception("profile check failed")
            self._stop.wait(0.5)

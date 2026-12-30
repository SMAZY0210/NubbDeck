"""What the settings window (ui/index.html) can ask the app. Every method returns plain data."""
import logging
import os
import platform
import sys
import time

from . import layout, logo
from .audio import SKIP, friendly
from .deck_link import clean_bytes
from .profiles import IGNORED
from .sounds import DEFAULT_NAMES, match_output

log = logging.getLogger("window")
IS_WINDOWS = platform.system() == "Windows"
RUN_KEY = r"Software\Microsoft\Windows\CurrentVersion\Run"

# The deck's key icons, by name (src/hal/usb_hid.cpp ICONS)
ICONS = ["None", "Copy", "Paste", "Cut", "Undo", "Redo", "Save", "Image", "Folder", "Home", "Lock", "Eye", "Play", "Pause",
         "Previous", "Next", "Stop", "Mute", "Volume", "Quiet", "Mic", "Video", "Tick", "Cross", "List", "Settings",
         "Keyboard", "Refresh", "Plus", "Minus", "Edit", "Trash", "Upload", "Download", "Bell", "Mail", "Call", "Wi-Fi",
         "Power", "Bolt", "File", "Up", "Down", "Shuffle", "Loop", "Warning", "Location", "Bluetooth",
         "Unlock", "Padlock", "Faster", "Slower"]


def icon_ok(name):
    """A built-in icon's name, or an uploaded one's ("u3")."""
    return name in ICONS or (isinstance(name, str) and len(name) <= 3 and name[:1] == "u" and name[1:].isdigit() and int(name[1:]) < 24)


def visible_apps():
    """Programs with a window on screen now: [{exe, name}]."""
    if not IS_WINDOWS:
        return []
    import psutil
    import win32gui
    import win32process
    found = {}

    def each(hwnd, _):
        if win32gui.IsWindowVisible(hwnd) and win32gui.GetWindowText(hwnd):
            try:
                _, pid = win32process.GetWindowThreadProcessId(hwnd)
                exe = psutil.Process(pid).name()
                if exe.lower() not in IGNORED and exe.lower() != "applicationframehost.exe":
                    found.setdefault(exe, friendly(exe))
            except Exception:
                pass
        return True
    win32gui.EnumWindows(each, None)
    return sorted(({"exe": e, "name": n} for e, n in found.items()), key=lambda a: a["name"].lower())


class WindowApi:
    def __init__(self, app):
        self._app = app
        self._window = None
        self._on_logo = None   # set by app.py: changes the open window's icon

    def attach(self, window):
        self._window = window

    # ---- Deck ----
    def state(self):
        a = self._app
        s = a.last or {}
        t = a.media.track
        return {
            "connected": a.link.connected,
            "port": a.link.port_name,
            "battery": a.link.battery,
            "fw": a.link.info.get("fw"),
            "keys_now": a.profiles.current["name"] if a.profiles.current else None,
            "front": friendly(a.profiles.front) if a.profiles.front else None,
            "front_exe": a.profiles.front,
            "stats": {k: s.get(k) for k in ("cpu", "cput", "cpumhz", "gpu", "gput", "gpumhz", "gpuw", "ram", "ramu", "ramt",
                                             "down", "up", "vramu", "vramt", "gpuname")},
            "cpuname": a.cpu,
            "cputemp": a.cputemp.state,
            "track": None if t is None else {"app": t.app, "title": t.title, "artist": t.artist, "album": t.album,
                                             "playing": t.playing, "pos": int(t.position_now()), "dur": int(t.duration),
                                             "cover": t.cover_url},
            "paused": a.paused,
        }

    def deck_load(self):
        """The deck's memory and load. Asks the deck at most every 2 s, and only while the window's
        Deck page calls this, so the deck does no extra work otherwise. None until it answers."""
        a = self._app
        if not a.link.connected:
            return None
        now = time.monotonic()
        if now - a._load_asked >= 1.9:
            a._load_asked = now
            a.link.send("load")
        d = a.deck_load
        if d is None or now - d["at"] > 8:
            return None
        return {k: v for k, v in d.items() if k != "at"}

    def set_paused(self, on):
        self._app.paused = bool(on)
        return True

    # ---- Stats ----
    def gpus(self):
        a = self._app
        shown = a.stats.gpu()
        return {"choice": a.settings.get("gpu"), "every": a.settings.get("stats_every"),
                "list": [{"name": g.name, "source": g.source, "load": g.load, "temp": g.temp, "vram": g.vram_used,
                          "vram_total": g.vram_total, "shown": g is shown} for g in a.stats.gpus]}

    def set_gpu(self, choice):
        self._app.settings.set("gpu", choice)
        self._app.stats.choice = choice
        return self.gpus()

    def set_stats_every(self, seconds):
        self._app.settings.set("stats_every", max(1, min(5, int(seconds))))
        return True

    # ---- CPU temperature ----
    def cpu_temp(self):
        return self._app.cputemp.info()

    def cpu_allow(self, remember):
        self._app.cputemp.allow(bool(remember))
        return self.cpu_temp()

    def cpu_ask_every_time(self):
        self._app.cputemp.ask_every_time()
        return self.cpu_temp()

    def cpu_turn_off(self):
        self._app.cputemp.turn_off()
        return self.cpu_temp()

    def cpu_restart(self):
        self._app.cputemp.start()
        return self.cpu_temp()

    def cpu_install_driver(self):
        self._app.cputemp.install_driver()
        return self.cpu_temp()

    # ---- Sounds ----
    def sounds(self):
        b = self._app.sounds
        outs = b.outputs()

        def shown(key):
            """The saved output, by the name Windows gives it now."""
            name = self._app.settings.get(key)
            i = match_output(name, outs) if name else None
            return name if i is None else outs[i]
        return {"slots": [{"name": s.name, "file": os.path.basename(s.path) if s.path else None, "duration": round(s.duration, 1),
                           "default_name": DEFAULT_NAMES[i]} for i, s in enumerate(b.slots)],
                "outputs": outs, "output": shown("sound_device"),
                "volume": self._app.settings.get("sound_volume"), "folder": b.folder,
                "output2": shown("sound_device2"), "volume2": self._app.settings.get("sound_volume2"),
                "pics": [b.pic_id(i) for i in range(len(b.slots))]}

    def sound_picture(self, i):
        """Sound i's picture as base64 RGB565 (110 x 90), or None."""
        import base64
        data = self._app.sounds.picture(int(i))
        return base64.b64encode(data).decode() if data else None

    def sound_picture_set(self, i, b64):
        import base64
        try:
            self._app.sounds.set_picture(int(i), base64.b64decode(b64))
        except Exception as e:
            return {"error": str(e), **self.sounds()}
        return self.sounds()

    def sound_picture_clear(self, i):
        self._app.sounds.clear_picture(int(i))
        return self.sounds()

    def choose_sound(self, i):
        import webview
        picked = self._window.create_file_dialog(webview.FileDialog.OPEN if hasattr(webview, "FileDialog") else webview.OPEN_DIALOG,
                                                 file_types=("Sound files (*.mp3;*.wav;*.ogg;*.flac)",))
        if not picked:
            return self.sounds()
        path = picked[0] if isinstance(picked, (list, tuple)) else picked
        try:
            self._app.sounds.assign(int(i), path)
        except Exception as e:
            return {"error": str(e), **self.sounds()}
        return self.sounds()

    def clear_sound(self, i):
        self._app.sounds.clear(int(i))
        return self.sounds()

    def rename_sound(self, i, name):
        self._app.sounds.rename(int(i), name)
        return self.sounds()

    def play_sound(self, i):
        return self._app.sounds.play(int(i))

    def stop_sounds(self):
        self._app.sounds.stop()
        return True

    def set_sound_volume(self, v):
        v = max(0.0, min(1.0, float(v)))
        self._app.settings.set("sound_volume", v)
        self._app.sounds.volume = v
        return True

    def set_sound_output2(self, name):
        """"Also play on": a second output for every sound (None: off)."""
        name = name or None
        self._app.settings.set("sound_device2", name)
        self._app.sounds.device2 = name
        return True

    def set_sound_volume2(self, v):
        v = max(0.0, min(1.0, float(v)))
        self._app.settings.set("sound_volume2", v)
        self._app.sounds.volume2 = v
        return True

    def set_sound_output(self, name):
        name = name or None
        self._app.settings.set("sound_device", name)
        self._app.sounds.device = name
        return True

    def open_sounds_folder(self):
        from .app import open_folder
        open_folder(self._app.sounds.folder)
        return True

    # ---- Now playing ----
    def media(self):
        st = self._app.settings
        return {"source": st.get("media_source"), "apps": self._app.media.apps,
                "sounds": st.get("music_sounds"), "lock": st.get("music_lock"), "cover": st.get("music_cover")}

    def set_media(self, key, value):
        if key not in ("media_source", "music_sounds", "music_lock", "music_cover"):
            return False
        self._app.settings.set(key, value)
        self._app.media_options_changed()
        return self.media()

    # ---- Keys per app ----
    def profiles(self):
        a = self._app
        return {"profiles": a.profiles.profiles(), "mode": a.profiles.mode(), "deck_keys": a.deck_keys, "icons": ICONS,
                "current": a.profiles.current["name"] if a.profiles.current else None}

    def running_apps(self):
        return visible_apps()

    def add_profile(self, exe, name=None):
        profs = self._app.profiles.profiles()
        if not any((p.get("exe") or "").lower() == exe.lower() for p in profs):
            profs.append({"name": (name or friendly(exe))[:22], "exe": exe, "keys": {}})
            self._app.settings.set("profiles", profs)
        return self.profiles()

    def remove_profile(self, name):
        profs = [p for p in self._app.profiles.profiles() if p.get("name") != name]
        self._app.settings.set("profiles", profs)
        self._app.profiles.refresh()
        return self.profiles()

    def set_profile_key(self, name, key, cfg):
        for p in self._app.profiles.profiles():
            if p.get("name") == name:
                kind = int(cfg.get("kind", 0))
                clean = {"kind": kind if 0 <= kind <= 4 else 0, "mods": int(cfg.get("mods", 0)) & 15, "code": int(cfg.get("code", 0)),
                         "icon": cfg.get("icon") if icon_ok(cfg.get("icon")) else "None",
                         "label": str(cfg.get("label", ""))[:10], "text": str(cfg.get("text", ""))[:40]}
                p.setdefault("keys", {})[str(int(key))] = clean
        self._app.settings.save()
        self._app.profiles.refresh()
        return self.profiles()

    def clear_profile_key(self, name, key):
        for p in self._app.profiles.profiles():
            if p.get("name") == name:
                p.get("keys", {}).pop(str(int(key)), None)
        self._app.settings.save()
        self._app.profiles.refresh()
        return self.profiles()

    def set_keys_mode(self, mode):
        self._app.profiles.set_mode(mode)
        return self.profiles()

    # ---- Knobs ----
    def knobs(self):
        a = self._app
        return {"knobs": [dict(a.settings.knob(k), label=a.knob_label(k)) for k in range(3)],
                "recent": a.audio.recent_view() if a.audio.recent_wanted() else [],
                "background": a.audio.recent_view("background") if a.audio.recent_wanted() else [],
                "skipped": [{"exe": e, "name": friendly(e)} for e in (a.settings.get("knob_skip_apps") or [])],
                "apps": [{"exe": e, "name": friendly(e)} for e in dict.fromkeys(a.audio.apps() + a.settings.data["recent_apps"]) if e.lower() not in SKIP],
                "windows": IS_WINDOWS}

    def knob_skip(self, exe, skip):
        """The recent / background knobs never pick this app (skip), or may again."""
        st = self._app.settings
        lst = [e for e in (st.get("knob_skip_apps") or []) if e.lower() != str(exe).lower()]
        if skip:
            lst.append(str(exe))
        st.set("knob_skip_apps", lst)
        return self.knobs()

    def set_knob(self, k, turn, press, app=None):
        self._app.set_knob(int(k), turn=turn, press=press, app=app)
        return self.knobs()

    # ---- Options ----
    # ---- Notifications ----
    def notify_info(self):
        st, n = self._app.settings, self._app.notes
        on_apps = st.get("notify_apps") or {}
        seen = st.get("notify_seen") or {}
        names = list(dict.fromkeys(list(seen) + [a for a, v in on_apps.items() if v]))
        import datetime
        today = datetime.date.today().isoformat()

        def when(e):
            if not e:
                return ""
            if e.get("day") == today:
                return f"{e.get('today', 0)} today"
            return (e.get("last") or "")[:10]
        apps = sorted(({"name": a, "on": bool(on_apps.get(a)), "seen": when(seen.get(a)), "last": (seen.get(a) or {}).get("last", "")}
                       for a in names), key=lambda x: x["last"], reverse=True)
        from .notify import downloads_folder
        return {"on": bool(st.get("notify_on")), "access": n.access, "apps": apps, "downloads": bool(st.get("notify_downloads")),
                "folder": downloads_folder(), "cal_min": int(st.get("notify_cal_min") or 0),
                "quiet_game": bool(st.get("notify_quiet_game")), "quiet_night": bool(st.get("notify_quiet_night")),
                "appswitch": bool(st.get("notify_appswitch"))}

    def notes_kept(self):
        """What the deck keeps in its list: {"kept", "new"}, or None (no deck, or an older firmware)"""
        return self._app.deck_notes if self._app.link.connected else None

    def notes_clear(self):
        self._app.link.send("notesclear")
        time.sleep(0.4)      # the deck answers with what's left
        return self.notes_kept()

    def notify_set(self, key, value):
        if key not in ("notify_on", "notify_downloads", "notify_cal_min", "notify_quiet_game", "notify_quiet_night", "notify_appswitch"):
            return False
        self._app.settings.set(key, int(value) if key == "notify_cal_min" else bool(value))
        self._app._nopt_sent = False   # the deck gets the new calendar / night settings
        return self.notify_info()

    def notify_set_app(self, name, on):
        apps = dict(self._app.settings.get("notify_apps") or {})
        apps[name] = bool(on)
        self._app.settings.set("notify_apps", apps)
        return True

    # ---- Deck layout: the blocks on the deck's pages ----
    def layout_info(self):
        a = self._app
        pages = {p: layout.parse(a.deck_layout.get(p)) for p in layout.PAGES}
        order = a.deck_layout.get("settings")
        read = order is not None and all(b is not None for b in pages.values())
        return {"connected": a.link.connected, "read": read,
                # an older firmware doesn't know "layget" and never answers it
                "old": a.link.connected and not read and a.layout_asked > 0 and time.monotonic() - a.layout_asked > 5,
                "blocks": layout.BLOCKS, "defaults": {p: layout.parse(t) for p, t in layout.DEFAULTS.items()},
                "rows": layout.SETTINGS, "pages": pages, "settings": layout.settings_order((order or "").split(","))}

    def layout_save(self, pages):
        """{page: [{k, c, r, w, h}], "settings": [row names]}: only the pages that changed."""
        a = self._app
        if not a.link.connected:
            return {"ok": False, "msg": "The deck isn't connected.", "saved": []}
        lines = {}
        for p, v in (pages or {}).items():
            if p == "settings":
                lines[p] = ",".join(layout.settings_order(v))
            elif p in layout.PAGES:
                lines[p] = layout.text(v)
                if layout.parse(lines[p]) is None:
                    return {"ok": False, "msg": f"The {p.capitalize()} page has blocks that don't fit.", "saved": []}
        saved = []
        for p, t in lines.items():
            a.layout_answer.pop(p, None)
            a.link.send(f"lay {p} {t}")
            for _ in range(30):            # it answers once the layout is in flash
                if p in a.layout_answer:
                    break
                time.sleep(0.1)
            got = a.layout_answer.get(p)
            if not got:
                return {"ok": False, "saved": saved,
                        "msg": "The deck didn't answer. Try again." if got is None else f"The deck couldn't save the {p.capitalize()} page."}
            saved.append(p)
        return {"ok": True, "msg": "Saved on the deck", "saved": saved}

    # ---- Wallpapers (the Frosted glass theme) ----
    def wallpapers(self):
        return self._app.walls.info()

    def wallpaper_thumb(self, pic):
        return self._app.walls.thumb(pic)

    def wallpaper_use(self, wid):
        a = self._app
        if any(w["id"] == wid for w in a.walls.info()["builtin"] + a.walls.info()["own"]) and a.link.send(f"wpuse {wid}"):
            a.walls.current = wid
        return a.walls.info()

    def wallpaper_glass(self):
        self._app.link.send("wpglass")
        time.sleep(0.4)      # the deck answers with its theme
        return self._app.walls.info()

    def wallpaper_glass_set(self, what, percent):
        """what: "opacity" (how solid the cards are) or "fog" (how blurred the wallpaper is behind them)"""
        a = self._app
        v = max(0, min(100, round(int(percent) / 10) * 10))
        cmd = {"opacity": "wpop", "fog": "wpfog"}.get(what)
        if cmd and a.link.send(f"{cmd} {v}"):
            setattr(a.walls, what, v)
        return a.walls.info()

    def wallpaper_remove(self, slot):
        self._app.walls.remove(int(slot))
        time.sleep(0.4)      # and with the one it fell back to, when it was in use
        return self._app.walls.info()

    def wallpaper_add(self, name, png_b64):
        import base64
        try:
            data = base64.b64decode(png_b64)
        except Exception:
            data = b""
        return {"error_now": self._app.walls.add(name, data), **self._app.walls.info()}

    # ---- Key icons uploaded from this app (kept on the deck; previews kept here) ----
    def icons_info(self):
        a = self._app
        previews = a.settings.get("icon_previews") or {}
        user = [{"slot": s, "name": n, "preview": previews.get(str(s), {}).get("png") if (previews.get(str(s)) or {}).get("name") == n else None}
                for s, n in sorted(a.deck_icons.items())]
        return {"builtin": ICONS, "user": user, "connected": a.link.connected, "read": a.deck_icons_read}

    def icons_refresh(self):
        a = self._app
        if not a.link.connected:
            return False
        a.deck_icons_read = False
        a.link.send("iconsget")
        return True

    def icon_upload(self, name, mask_b64, preview_png):
        """mask_b64: 576 bytes (24x24 alpha), made by the page from the picture; preview_png: a data URL."""
        import base64
        a = self._app
        if not a.link.connected:
            return {"ok": False, "msg": "The deck isn't connected."}
        try:
            if len(base64.b64decode(mask_b64)) != 576:
                raise ValueError
        except Exception:
            return {"ok": False, "msg": "That picture couldn't be turned into an icon."}
        free = [s for s in range(24) if s not in a.deck_icons]
        if not free:
            return {"ok": False, "msg": "The deck has 24 icons already. Remove one first."}
        slot = free[0]
        name = " ".join(str(name or "").replace("|", "/").split())[:23] or f"Icon {slot + 1}"
        a.icon_ok.pop(slot, None)
        a.link.send(f"iconput {slot} {mask_b64} | {name}")
        for _ in range(30):            # the deck answers "!iconok <slot> 1" once it's in flash
            if slot in a.icon_ok:
                break
            time.sleep(0.1)
        if not a.icon_ok.get(slot):
            return {"ok": False, "msg": "The deck didn't keep the icon. Try again."}
        a.deck_icons[slot] = name
        previews = dict(a.settings.get("icon_previews") or {})
        previews[str(slot)] = {"name": name, "png": str(preview_png or "")[:20000]}
        a.settings.set("icon_previews", previews)
        return {"ok": True, "msg": f"{name} is on the deck.", "icon": f"u{slot}", "info": self.icons_info()}

    def icon_delete(self, slot):
        a = self._app
        slot = int(slot)
        if a.link.connected:
            a.link.send(f"icondel {slot}")
        a.deck_icons.pop(slot, None)
        previews = dict(a.settings.get("icon_previews") or {})
        previews.pop(str(slot), None)
        a.settings.set("icon_previews", previews)
        return self.icons_info()

    # ---- Deck keys: the deck's own 14 keys, saved on the deck ----
    @staticmethod
    def _key_line(cmd, k):
        clean = lambda v, n: " ".join(str(v or "").replace("|", "/").split())[:n]
        kind = int(k.get("kind", 0))
        return (f"{cmd} kind={kind if 0 <= kind <= 4 else 0} mods={max(0, min(15, int(k.get('mods', 0))))} "
                f"code={max(0, min(0xFFFF, int(k.get('code', 0))))} icon={clean(k.get('icon') or 'None', 16).replace(' ', '') or 'None'} "
                f"| {clean(k.get('label'), 10)} | {str(k.get('text') or '').replace('|', '/').replace(chr(10), ' ')[:40]}")

    def deck_keys_info(self):
        a = self._app
        keys = list(a.deck_keys) + [None] * (14 - len(a.deck_keys))
        return {"connected": a.link.connected, "keys": keys[:14], "icons": ICONS, "complete": all(keys[:14])}

    def deck_keys_refresh(self):
        a = self._app
        if not a.link.connected:
            return False
        a.deck_keys = []
        a.link.send("keysget")
        return True

    def deck_key_set(self, i, k):
        a = self._app
        i = int(i)
        if not a.link.connected or not 0 <= i < 14:
            return {"ok": False, "msg": "The deck isn't connected, so nothing was saved."}
        a.link.send(self._key_line(f"keyset {i}", k))
        return {"ok": True, "msg": f"Saved on the deck: key {i + 1} is {k.get('label') or 'set'}."}

    def deck_keys_swap(self, i, j):
        """Key i takes key j's action, label and icon, and the other way round (dragged in the window)."""
        a = self._app
        i, j = int(i), int(j)
        if not a.link.connected:
            return {"ok": False, "msg": "The deck isn't connected, so nothing was moved."}
        keys = list(a.deck_keys) + [None] * (14 - len(a.deck_keys))
        if not (0 <= i < 14 and 0 <= j < 14) or i == j or not keys[i] or not keys[j]:
            return {"ok": False, "msg": "The keys aren't read from the deck yet. Try again in a moment."}
        ki, kj = keys[i], keys[j]
        a.link.send(self._key_line(f"keyset {i}", kj))
        a.link.send(self._key_line(f"keyset {j}", ki))
        return {"ok": True, "msg": f"Swapped key {i + 1} ({ki.get('label') or 'no label'}) and key {j + 1} ({kj.get('label') or 'no label'})."}

    def deck_key_try(self, k):
        a = self._app
        if not a.link.connected:
            return {"ok": False, "msg": "The deck isn't connected."}
        a.link.send(self._key_line("keytry", k))
        return {"ok": True, "msg": "The deck pressed it."}

    def deck_keys_reset(self):
        a = self._app
        if not a.link.connected:
            return {"ok": False, "msg": "The deck isn't connected."}
        a.deck_keys = []
        a.link.send("keyreset")
        return {"ok": True, "msg": "All 14 keys are back to the original layout."}

    # ---- Scheduled keys ----
    def sched_info(self):
        a = self._app
        lst = a.sched if a.sched is not None else (a.settings.get("sched_keys") or [])
        last = a.settings.get("sched_last") or {}
        out = []
        for i, e in enumerate(lst):
            l = last.get(str(i)) or {}
            out.append(dict(e, last=l if l.get("name") == e.get("name") else {}))
        keys = [(k or {}).get("label") or f"Key {i + 1}" for i, k in enumerate(a.deck_keys)] or [f"Key {i + 1}" for i in range(14)]
        return {"list": out, "connected": a.link.connected, "from_deck": a.sched is not None, "deck_keys": keys}

    @staticmethod
    def _sched_clean(e):
        kind = int(e.get("kind", 0))
        key = int(e.get("key", -1))
        return {"on": bool(e.get("on", True)), "h": max(0, min(23, int(e.get("h", 0)))), "m": max(0, min(59, int(e.get("m", 0)))),
                "days": max(0, min(127, int(e.get("days", 127)))), "cd": bool(e.get("cd", True)),
                "kind": kind if 0 <= kind <= 3 else 0, "mods": max(0, min(15, int(e.get("mods", 0)))),
                "code": max(0, min(0xFFFF, int(e.get("code", 0)))), "key": key if 0 <= key < 14 else -1,
                "name": " ".join(str(e.get("name") or "").split())[:23] or "Scheduled key", "text": str(e.get("text") or "")[:40]}

    def sched_save(self, entries):
        clean = [self._sched_clean(e) for e in (entries or [])][:8]
        if not self._app.sched_save(clean):
            return {"ok": False, "msg": "The deck isn't connected, so nothing was saved."}
        return {"ok": True, "msg": "Saved on the deck.", "info": self.sched_info()}

    def sched_try(self, e):
        ok = self._app.sched_try(self._sched_clean(e))
        return {"ok": ok, "msg": "The deck pressed it." if ok else "The deck isn't connected."}

    # ---- Reminders ----
    def remind_info(self):
        a = self._app
        known = a.reminders is not None
        return {"list": [dict(e) for e in (a.reminders if known else a.settings.get("reminders") or [])],
                "connected": a.link.connected, "from_deck": known, "paused": known and a.reminders_paused}

    @staticmethod
    def _remind_clean(e):
        def num(k, d, lo, hi):
            return max(lo, min(hi, int(e.get(k, d))))
        return {"on": bool(e.get("on", True)), "icon": num("icon", 5, 0, 5), "daily": bool(e.get("daily")), "days": num("days", 127, 0, 127),
                "every": num("every", 60, 5, 720), "from": num("from", 540, 0, 1439), "to": num("to", 1080, 0, 1439),
                "next": int(e.get("next") or 0), "done": int(e.get("done") or 0),
                "name": clean_bytes(e.get("name"), 23) or "Reminder", "note": clean_bytes(e.get("note"), 100)}

    def _remind_no(self):
        return ("The deck needs its new firmware for reminders." if self._app.link.connected
                else "The deck isn't connected, so nothing was changed.")

    def remind_save(self, entries):
        clean = [self._remind_clean(e) for e in (entries or [])][:8]
        if not self._app.remind_save(clean):
            return {"ok": False, "msg": self._remind_no()}
        return {"ok": True, "msg": "Saved on the deck.", "info": self.remind_info()}

    def remind_try(self, e):
        ok = self._app.remind_try(self._remind_clean(e))
        return {"ok": ok, "msg": "Look at the deck." if ok else self._remind_no()}

    def remind_pause(self, on):
        ok = self._app.remind_pause(bool(on))
        return {"ok": ok, "msg": "" if ok else self._remind_no(), "info": self.remind_info()}

    # ---- From anywhere (Options) ----
    def remote_info(self):
        a, st = self._app, self._app.settings
        r = a.remote
        return {"on": bool(st.get("remote_on")), "host": st.get("remote_host") or "", "port": int(st.get("remote_port") or 8883),
                "user": st.get("remote_user") or "", "has_password": bool(st.get("remote_pass")),
                "sent": st.get("remote_sent") or "", "state": r.state, "problem": r.problem, "rtt": r.rtt_ms,
                "deck_here": a.link.via == "usb", "via": a.link.via}

    def remote_save(self, host, port, user, password):
        """Keeps the relay details (the password only if a new one was typed)."""
        from .remote import protect
        st = self._app.settings
        st.set("remote_host", (host or "").strip())
        st.set("remote_port", int(port or 8883))
        st.set("remote_user", (user or "").strip())
        if password:
            st.set("remote_pass", protect(password))
        self._app.remote.reconnect()
        return self.remote_info()

    def remote_test(self, host, port, user, password):
        from .remote import unprotect
        pw = password or unprotect(self._app.settings.get("remote_pass"))
        if not (host and user and pw):
            return {"ok": False, "msg": "Fill in the address, username and password."}
        ok, msg = self._app.remote.test(host.strip(), int(port or 8883), user.strip(), pw)
        return {"ok": ok, "msg": msg}

    def remote_send(self):
        ok, msg = self._app.remote_send_to_deck()
        return {"ok": ok, "msg": msg}

    def remote_new_key(self):
        """A fresh key: the deck that has the old one stops working at once (a lost deck, say)."""
        from .remote import new_identity, protect
        a = self._app
        if a.link.via == "usb":
            ok, msg = a.remote_send_to_deck(new_key=True)
            return {"ok": ok, "msg": "New key made and given to the deck." if ok else msg}
        rid, key = new_identity()
        a.settings.set("remote_id", rid)
        a.settings.set("remote_key", protect(key))
        a.settings.set("remote_sent", "")
        a.remote.reconnect()
        return {"ok": True, "msg": "New key made. The old one no longer works; plug the deck in and send it the new one."}

    def remote_off(self):
        self._app.remote_turn_off()
        return self.remote_info()

    def open_relay_site(self):
        import webbrowser
        webbrowser.open("https://console.hivemq.cloud/")
        return True

    def options(self):
        from serial.tools import list_ports
        st = self._app.settings
        return {"start_with_os": self._autostart(), "start_hidden": st.get("start_hidden"), "port": st.get("port"),
                "ports": [p.device for p in list_ports.comports()], "current": self._app.link.port_name, "theme": st.get("theme"), "windows": IS_WINDOWS,
                "logo": list(logo.valid(st.get("logo"), st.get("logo_colour")))}

    def set_option(self, key, value):
        if key == "start_with_os":
            self._set_autostart(bool(value))
        elif key in ("start_hidden", "port", "theme"):
            self._app.settings.set(key, value)
        return self.options()

    def logos(self):
        """Every logo as SVG, for the page: art[shape][colour], and art[shape].asleep."""
        art = {s: dict({c: logo.svg(s, c) for c in logo.COLOURS}, asleep=logo.svg(s, "cream", awake=False)) for s in logo.SHAPES}
        return {"shapes": logo.SHAPES, "colours": {c: v[0] for c, v in logo.COLOURS.items()}, "art": art}

    def set_logo(self, shape, colour):
        a = self._app
        shape, colour = logo.valid(shape, colour)
        a.settings.set("logo", shape)
        a.settings.set("logo_colour", colour)
        a.logo_changed.set()
        if self._on_logo:
            self._on_logo()
        return self.options()

    # ---- About ----
    ABOUT_LINKS = {
        "site": "https://smazy0210.tech/",
        "github": "https://github.com/SMAZY0210/",
        "linkedin": "https://www.linkedin.com/in/smazy0210/",
        "facebook": "https://www.facebook.com/smazy0210/",
        "email": "mailto:abrarjawadalap@gmail.com",
    }

    def about_info(self):
        from . import __version__
        from .app import data_dir
        a = self._app
        return {"version": __version__, "fw": a.link.info.get("fw"), "connected": a.link.connected, "folder": data_dir()}

    def open_about_link(self, name):
        url = self.ABOUT_LINKS.get(name)   # only these, never a URL from the page
        if not url:
            return False
        import webbrowser
        webbrowser.open(url)
        return True

    def open_data_folder(self):
        from .app import data_dir, open_folder
        open_folder(data_dir())
        return True

    def open_log(self):
        from .app import data_dir, open_folder
        path = os.path.join(data_dir(), "companion.log")
        if IS_WINDOWS:
            os.startfile(path)
        else:
            open_folder(data_dir())
        return True

    def _command(self):
        exe = sys.executable
        if getattr(sys, "frozen", False):   # the built .exe
            return f'"{exe}"'
        if IS_WINDOWS and exe.lower().endswith("python.exe"):
            exe = exe[:-10] + "pythonw.exe"   # no console window at sign-in
        run = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "run.pyw")
        return f'"{exe}" "{run}"'

    def _autostart(self):
        if not IS_WINDOWS:
            return False
        import winreg
        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, RUN_KEY) as k:
                winreg.QueryValueEx(k, "StreamdeckV2")
                return True
        except OSError:
            return False

    def _set_autostart(self, on):
        if not IS_WINDOWS:
            return
        import winreg
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, RUN_KEY, 0, winreg.KEY_SET_VALUE) as k:
            if on:
                winreg.SetValueEx(k, "StreamdeckV2", 0, winreg.REG_SZ, self._command())
            else:
                try:
                    winreg.DeleteValue(k, "StreamdeckV2")
                except OSError:
                    pass

    def hide(self):
        if self._window:
            self._window.hide()
        return True

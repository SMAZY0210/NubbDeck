"""NubbDeck companion: sends the PC's stats to the deck, from the tray.

    python -m streamdeck_companion              # tray icon
    python -m streamdeck_companion --no-tray --seconds 30 --deck-log   # for testing
"""
import argparse
import logging
import os
import platform
import sys
import threading
import time
from logging.handlers import RotatingFileHandler

from .deck_link import DeckLink, clean_bytes
from .media import MediaWatcher, cover_id, cover_lines, track_line
from .sounds import SoundBoard
from .audio import AudioControl, Target, friendly
from .settings import Settings
from .profiles import ProfileWatcher, profile_lines, app_title
from .games import GameFrames
from .stats import StatsReader, cpu_name, names_line, ram_info, stats_line
from .cpu_temp import CpuTemp
from .remote import LinkSwitch, RemoteLink, new_identity, protect
from . import logo, remote_input
from .notify import NotificationCenter
from .wallpapers import Wallpapers

APP_NAME = "NubbDeck"       # the settings folder, startup entry and task names
DISPLAY_NAME = "NubbDeck"   # what people see: the window, the tray
OLD_NAME = "StreamdeckV2"   # the app's name until Dec 2026: what it left behind is moved over once
log = logging.getLogger("app")


def _clean(s, n):
    return " ".join((s or "").replace("|", "/").split())[:n]


def sched_line(cmd, i, e):
    """'sk <i> on= h= m= days= cd= kind= mods= code= key= | name | text' (PROTOCOL.md)."""
    return (f"{cmd} {i} on={1 if e.get('on', True) else 0} h={int(e.get('h', 0))} m={int(e.get('m', 0))} "
            f"days={int(e.get('days', 127))} cd={1 if e.get('cd', True) else 0} kind={int(e.get('kind', 0))} "
            f"mods={int(e.get('mods', 0))} code={int(e.get('code', 0))} key={int(e.get('key', -1))} "
            f"| {_clean(e.get('name'), 23)} | {(e.get('text') or '').replace('|', '/').replace(chr(10), ' ')[:40]}")


def parse_sched(body):
    head, _, rest = body.partition("|")
    name, _, text = rest.partition("|")
    f = {}
    for kv in head.split()[2:]:
        k, _, v = kv.partition("=")
        try:
            f[k] = int(v)
        except ValueError:
            pass
    if "h" not in f or "m" not in f:
        return None
    return {"on": bool(f.get("on", 1)), "h": f["h"], "m": f["m"], "days": f.get("days", 127), "cd": bool(f.get("cd", 1)),
            "kind": f.get("kind", 0), "mods": f.get("mods", 0), "code": f.get("code", 0), "key": f.get("key", -1),
            "name": name.strip(), "text": text[1:] if text.startswith(" ") else text}


def remind_line(cmd, i, e):
    """'rm <i> on= ic= daily= days= every= from= to= | name | note' (PROTOCOL.md)."""
    return (f"{cmd} {i} on={1 if e.get('on', True) else 0} ic={int(e.get('icon', 0))} daily={1 if e.get('daily') else 0} "
            f"days={int(e.get('days', 127))} every={int(e.get('every', 60))} from={int(e.get('from', 540))} to={int(e.get('to', 1080))} "
            f"| {clean_bytes(e.get('name'), 23)} | {clean_bytes(e.get('note'), 100)}")


def parse_remind(body):
    head, _, rest = body.partition("|")
    name, _, note = rest.partition("|")
    f = {}
    for kv in head.split()[2:]:
        k, _, v = kv.partition("=")
        try:
            f[k] = int(v)
        except ValueError:
            pass
    if "from" not in f or "every" not in f:
        return None
    return {"on": bool(f.get("on", 1)), "icon": f.get("ic", 0), "daily": bool(f.get("daily", 0)), "days": f.get("days", 127),
            "every": f["every"], "from": f["from"], "to": f.get("to", 1080), "next": f.get("next", 0), "done": f.get("done", 0),
            "name": name.strip(), "note": note.strip()}
_crash_file = None


def data_dir():
    if platform.system() == "Windows":
        base = os.environ.get("APPDATA", os.path.expanduser("~"))
    else:
        base = os.path.expanduser("~/Library/Application Support")
    d = os.path.join(base, APP_NAME)
    old = os.path.join(base, OLD_NAME)
    if os.path.isfile(os.path.join(old, "settings.json")) and not os.path.isfile(os.path.join(d, "settings.json")):
        return move_data(old, d)
    os.makedirs(d, exist_ok=True)
    return d


def move_data(old, new):
    """The settings folder from before the app's new name. Returns the folder to use: the old one if
    neither moving nor copying works, so nothing is ever lost."""
    import shutil
    try:
        os.rename(old, new)
        return new
    except OSError:   # a file in it is open, or the new folder is already there: copy instead
        pass
    try:
        # settings.json last: while it's missing, the next start tries again
        shutil.copytree(old, new, dirs_exist_ok=True, ignore=shutil.ignore_patterns("settings.json", "webview", "*.log*"))
        shutil.copy2(os.path.join(old, "settings.json"), os.path.join(new, "settings.json.part"))
        os.replace(os.path.join(new, "settings.json.part"), os.path.join(new, "settings.json"))
        return new
    except OSError:
        return old


def move_autostart(command):
    """"Start with Windows" under the old name starts this copy under the new one."""
    import winreg
    from .window_api import RUN_KEY
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, RUN_KEY, 0, winreg.KEY_READ | winreg.KEY_SET_VALUE) as k:
            winreg.QueryValueEx(k, OLD_NAME)   # not there: nothing to move
            winreg.SetValueEx(k, APP_NAME, 0, winreg.REG_SZ, command)
            winreg.DeleteValue(k, OLD_NAME)
    except OSError:
        pass


def setup_logging(verbose):
    fmt = logging.Formatter("%(asctime)s %(name)s %(levelname)s %(message)s")
    root = logging.getLogger()
    root.setLevel(logging.DEBUG if verbose else logging.INFO)
    fh = RotatingFileHandler(os.path.join(data_dir(), "companion.log"), maxBytes=1_000_000, backupCount=2, encoding="utf-8")
    fh.setFormatter(fmt)
    root.addHandler(fh)
    sh = logging.StreamHandler(sys.stdout)
    sh.setFormatter(fmt)
    root.addHandler(sh)
    # A hard crash (in a driver or native library) leaves its stack here instead of vanishing
    import faulthandler
    global _crash_file
    _crash_file = open(os.path.join(data_dir(), "crash.log"), "a", encoding="utf-8")
    faulthandler.enable(_crash_file)
    for noisy in ("comtypes", "PIL", "asyncio", "pywebview"):   # their debug lines drown ours
        logging.getLogger(noisy).setLevel(logging.INFO)


class Companion:
    def __init__(self, log_deck=False):
        self.settings = Settings(data_dir())
        # USB when the deck is plugged in, else the internet relay (remote.py)
        self.remote = RemoteLink(self.settings, on_line=self._on_deck_line)
        self.link = LinkSwitch(DeckLink(on_line=self._on_deck_line, log_deck=log_deck, port_setting=lambda: self.settings.get("port")),
                               self.remote)
        self.media = MediaWatcher(self.settings)
        self.notes = NotificationCenter(self.settings, send=lambda line: self.link.connected and self.link.send(line),
                                        game_active=lambda: bool(self.last and self.last.get("game")))
        self._nopt_sent = False
        self.sounds = SoundBoard(os.path.join(data_dir(), "sounds"), volume=self.settings.get("sound_volume"),
                                 device=self.settings.get("sound_device"))
        self.sounds.device2 = self.settings.get("sound_device2")
        self.sounds.volume2 = self.settings.get("sound_volume2")
        self.deck_keys = []              # the deck's saved keys, for the key editor
        self.deck_load = None            # the deck's memory and load ("!load"), while the window asks
        self._load_asked = 0.0
        self._mopt_sent = False
        self.audio = AudioControl()
        self.audio.skip_apps = lambda: self.settings.get("knob_skip_apps") or []
        self.audio.recent_wanted = lambda: any(self.settings.knob(k)["turn"] in ("recent", "background") for k in range(3))
        self._knobs_sent = False
        self.sched = None                # the deck's scheduled keys (None until it has told us)
        self.deck_icons = {}             # slot -> name: icons uploaded to the deck
        self.deck_icons_read = False
        self.logo_changed = threading.Event()   # set when Options picks another: the tray follows at once
        self.icon_ok = {}                # slot -> True/False: the deck's answer to an upload
        self.deck_layout = {}            # page -> its layout as the deck has it (layout.py)
        self.layout_answer = {}          # page -> True/False: the deck's answer to a save
        self.layout_asked = 0.0
        self._sk_buf = []
        self._sk_asked = False
        self.reminders = None            # the deck's reminders (None until it has told us)
        self.reminders_paused = False    # paused for today
        self._rm_buf = []
        self._front_sent = None          # the app the deck was last told is in front
        self._profile_at = 0.0           # when a key set last went to the deck
        self._hist = []           # (cpu, gpu, fps) each second since the last stats line
        self.games = GameFrames()
        self.profiles = ProfileWatcher(self.settings)
        self._profile_sent = None        # ProfileWatcher.version the deck has
        self._sounds_sent = None         # SoundBoard.version the deck has
        self._cover_sent = None          # id of the cover the deck has (reset on reconnect)
        self._cover_busy = threading.Lock()
        self.deck_notes = None
        self.walls = Wallpapers(self.link, os.path.join(data_dir(), "wallpapers"), self._cover_busy)
        self.stats = StatsReader()
        self.stats.choice = self.settings.get("gpu")
        self.paused = False
        self.cpu = cpu_name()
        self.ram_kind = ram_info()   # ('DDR5', 4800), for the deck's Monitor page
        self.cputemp = CpuTemp(self.settings, data_dir())
        self._names_tick = 0
        self.last = None
        self._stop = threading.Event()

    def start(self):
        self.link.start()
        self.media.start()
        self.notes.start()
        self.profiles.start()
        threading.Thread(target=self._stats_loop, name="stats", daemon=True).start()
        threading.Thread(target=self._keys_loop, name="keys", daemon=True).start()
        self.cputemp.start_at_launch()

    def stop(self):
        self._stop.set()
        self.cputemp.stop()
        self.notes.stop()
        self.profiles.stop()
        self.media.stop()
        self.link.stop()

    def status_text(self):
        if not self.link.connected:
            return "Looking for the deck..."
        b = self.link.battery
        where = "over the internet" if self.link.via == "internet" else f"over USB ({self.link.port_name})"
        return f"Connected {where}" + (f", battery {b}%" if b is not None else "")

    def media_options_changed(self):
        self._mopt_sent = False
        self._cover_sent = None

    def _send_music(self):
        if not self._mopt_sent:
            self._mopt_sent = True
            st = self.settings
            self.link.send(f"mopt sounds={1 if st.get('music_sounds') else 0} lock={1 if st.get('music_lock') else 0}")
        t = self.media.track
        if t is not None and not self.settings.get("music_cover"):
            import copy
            t = copy.copy(t)
            t.cover = None
        self.link.send(track_line(t))
        # Covers are big (hundreds of lines): only over USB, not through the relay
        if t is not None and t.cover and cover_id(t.cover) != self._cover_sent and self.link.via == "usb":
            self._send_cover(t.cover)

    def _send_cover(self, rgb565):
        """Sends a cover in its own thread, a line every 15 ms, so the deck's buffer keeps up."""
        if not self._cover_busy.acquire(blocking=False):
            return
        cid = cover_id(rgb565)
        self._cover_sent = cid

        def run():
            try:
                for line in cover_lines(rgb565):
                    if not self.link.send(line):
                        self._cover_sent = None
                        return
                    time.sleep(0.015)
                log.info("cover %s sent", cid)
            finally:
                self._cover_busy.release()
        threading.Thread(target=run, name="cover", daemon=True).start()

    def _send_sound_pic(self, i):
        """A sound's picture, a line every 15 ms; waits for a cover being sent (one at a time)."""
        if getattr(self, "_pic_busy", False):
            return   # the deck asks again in a few seconds
        self._pic_busy = True

        def run():
            got = self._cover_busy.acquire(timeout=10)
            try:
                if not got:
                    return
                for line in self.sounds.picture_lines(i):
                    if not self.link.send(line):
                        return
                    time.sleep(0.015)
                log.info("sound %d picture sent", i + 1)
            finally:
                if got:
                    self._cover_busy.release()
                self._pic_busy = False
        threading.Thread(target=run, name="soundpic", daemon=True).start()

    # ---- knobs ----
    TURN_LABELS = {"sysvol": "PC volume", "mic": "Microphone", "scroll": "Scroll", "zoom": "Zoom", "tracks": "Tracks"}

    def knob_label(self, k):
        c = self.settings.knob(k)
        if c["turn"] == "app":
            return "App in front" if c.get("app") == "front" else friendly(c.get("app"))
        if c["turn"] == "recent":
            return "Recent apps"
        if c["turn"] == "background":
            return "Background app"
        return self.TURN_LABELS.get(c["turn"], c["turn"])

    def knobs_line(self):
        """'knobs t=pc,scroll,zoom p=pc,middle,zoomreset | PC volume | Scroll | Zoom' (see PROTOCOL.md)."""
        turns, presses = [], []
        for k in range(3):
            c = self.settings.knob(k)
            pc = c["turn"] in ("sysvol", "mic", "app", "recent", "background")
            turns.append("pc" if pc else c["turn"])
            press = c.get("press", "default")
            if press == "next":
                presses.append("pc")
            elif press == "mute":
                presses.append("pc" if pc else "mute")
            elif press == "play":
                presses.append("play")
            elif press == "none":
                presses.append("none")
            else:   # the knob's own: middle click for scroll, reset for zoom, mute for volume
                presses.append({"scroll": "middle", "zoom": "zoomreset", "tracks": "play"}.get(c["turn"], "pc" if pc else "mute"))
        labels = " | ".join(self.knob_label(k).replace("|", "/")[:22] for k in range(3))
        return f"knobs t={','.join(turns)} p={','.join(presses)} | {labels}"

    def _knob_target(self, k):
        c = self.settings.knob(k)
        if c["turn"] == "sysvol":
            return Target("sys")
        if c["turn"] == "mic":
            return Target("mic")
        if c["turn"] == "app":
            return Target("front") if c.get("app") == "front" else Target("app", c.get("app"))
        if c["turn"] in ("recent", "background"):
            return Target(c["turn"], knob=k)
        return None

    def _knob(self, k, delta, toggle):
        target = self._knob_target(k)
        if target is None:
            return
        if target.kind in ("recent", "background") and toggle and self.settings.knob(k).get("press", "default") in ("default", "next"):
            target.step, toggle = True, False   # the press steps to the next recent app

        def reply(pct, muted, name):
            log.info("knob %d %+d (%s): %s%% %s", k + 1, delta, target.kind, pct, name)
            extra, why = "", ""
            if target.info and target.info[0]:
                extra = f" n={target.info[0]} i={target.info[1]}"
                why = " | " + target.info[2].replace("|", "/")
            self.link.send(f"lvl {k} {pct if pct is not None else -1} mute={1 if muted else 0}{extra} | {name}{why}")
        self.audio.request(target, delta=delta, toggle_mute=toggle, reply=reply)

    def set_knob(self, k, **changes):
        self.settings.set_knob(k, **changes)
        self._knobs_sent = False   # the next tick sends the new setup

    # ---- from anywhere ----
    def remote_send_to_deck(self, new_key=False):
        """Gives the plugged-in deck the relay details and the secret key (over USB only).
        new_key: a fresh id and key, so a deck that has the old ones can't connect any more."""
        if self.link.via != "usb":
            return False, "Plug the deck in by USB first: the details only travel over the cable."
        st = self.settings
        if new_key or not st.get("remote_id") or not st.get("remote_key"):
            rid, key = new_identity()
            st.set("remote_id", rid)
            st.set("remote_key", protect(key))
        cfg = self.remote.config()
        if not (cfg["host"] and cfg["user"] and cfg["password"]):
            return False, "Fill in the relay's address, username and password first."
        import base64
        b64 = lambda v: base64.b64encode(str(v).encode("utf-8")).decode()   # any character survives the trip
        self.link.send(f"remote on=1 port={cfg['port']} id={cfg['id']} key={cfg['key']} "
                       f"host={b64(cfg['host'])} user={b64(cfg['user'])} pass={b64(cfg['password'])}")
        st.set("remote_on", True)
        st.set("remote_sent", time.strftime("%d %b %Y"))
        self.remote.reconnect()
        log.info("relay details sent to the deck%s", " (new key)" if new_key else "")
        return True, "The deck has the details."

    def remote_turn_off(self):
        self.settings.set("remote_on", False)
        if self.link.via == "usb":
            self.link.send("remote on=0")
        self.remote.reconnect()

    def _on_deck_line(self, body):
        parts = body.split()
        if parts and parts[0] == "media" and len(parts) > 1:
            # "media play|next|prev": the deck's music buttons, on the song it shows
            self.media.control(parts[1])
            return
        if parts and parts[0] == "timer":
            # "timer focus|break start|pause | <what did it>": only for the log
            log.info("timer: %s", body[6:])
            return
        if parts and parts[0] in ("rkey", "rknob", "rknobpress"):
            # A deck away from the PC: press its key or knob action here (remote_input.py)
            head, _, text = body.partition("|")
            remote_input.handle(head.split(), text.strip(), self.audio)
            return
        if parts and parts[0] == "key" and len(parts) > 1:
            # "key <i> kind= mods= code= icon=<name> | label | text": a saved key, for the editor
            head, _, rest = body.partition("|")
            label, _, text = rest.partition("|")
            f = dict(p.split("=", 1) for p in head.split()[2:] if "=" in p)
            try:
                i = int(parts[1])
            except ValueError:
                return
            while len(self.deck_keys) <= i:
                self.deck_keys.append(None)
            self.deck_keys[i] = {"kind": int(f.get("kind", 0)), "mods": int(f.get("mods", 0)), "code": int(f.get("code", 0)),
                                 "icon": f.get("icon", "None"), "label": label.strip(), "text": text.strip()}
            return
        if parts and parts[0] == "lay" and len(parts) > 2:
            # "lay <page> <blocks>": a page as the deck has it now (after a save, or asked for with layget)
            self.deck_layout[parts[1]] = parts[2]
            self.layout_answer[parts[1]] = True
            return
        if parts and parts[0] == "layerr" and len(parts) > 1:
            self.layout_answer[parts[1]] = False
            return
        if parts and parts[0] == "notes":
            # "notes kept=<n> new=<n>": the notifications the deck keeps
            f = dict(p.split("=", 1) for p in parts[1:] if "=" in p)
            if f.get("kept", "").isdigit() and f.get("new", "").isdigit():
                self.deck_notes = {"kept": int(f["kept"]), "new": int(f["new"])}
            return
        if parts and parts[0].startswith("wp"):
            self.walls.on_line(parts, body)
            return
        if parts and parts[0] == "load":
            # "load ifree= itotal= ... up= | <page>": the deck's memory and load, for the window
            head, _, pg = body.partition("|")
            f = {}
            for kv in head.split()[1:]:
                k, _, v = kv.partition("=")
                try:
                    f[k] = float(v)
                except ValueError:
                    pass
            f["page"] = pg.strip()
            f["at"] = time.monotonic()
            self.deck_load = f
            return
        if parts and parts[0] == "icon" and len(parts) > 1:
            # "icon <slot> | <name>": an uploaded icon the deck has
            try:
                self.deck_icons[int(parts[1])] = body.partition("|")[2].strip()
            except ValueError:
                pass
            return
        if parts and parts[0] == "iconsend":
            self.deck_icons_read = True
            return
        if parts and parts[0] == "iconok" and len(parts) > 2:
            try:
                self.icon_ok[int(parts[1])] = parts[2] == "1"
            except ValueError:
                pass
            return
        if parts and parts[0] == "sk" and len(parts) > 1:
            # "sk <i> on= h= m= days= cd= kind= mods= code= key= | name | text": one of the deck's scheduled keys
            e = parse_sched(body)
            if e is not None:
                self._sk_buf.append(e)
            return
        if parts and parts[0] == "ske":
            # "ske <n>": that was the whole list
            try:
                n = int(parts[1]) if len(parts) > 1 else len(self._sk_buf)
            except ValueError:
                n = len(self._sk_buf)
            self.sched, self._sk_buf = self._sk_buf[:n], []
            self.settings.set("sched_keys", self.sched)
            log.info("deck has %d scheduled keys", len(self.sched))
            return
        if parts and parts[0] == "skrun" and len(parts) > 2:
            # "skrun <i> ran|missed": a scheduled key's time came
            lst = self.sched or self.settings.get("sched_keys") or []
            try:
                i = int(parts[1])
            except ValueError:
                return
            last = dict(self.settings.get("sched_last") or {})
            last[str(i)] = {"r": parts[2], "t": time.strftime("%Y-%m-%dT%H:%M"),
                            "name": lst[i].get("name", "") if 0 <= i < len(lst) else ""}
            self.settings.set("sched_last", last)
            log.info("scheduled key %d %s", i, parts[2])
            return
        if parts and parts[0] == "rm" and len(parts) > 1:
            # "rm <i> on= ic= daily= days= every= from= to= next= done= | name | note": one of the deck's reminders
            if parts[1] == "0":
                self._rm_buf = []
            e = parse_remind(body)
            if e is not None:
                self._rm_buf.append(e)
            return
        if parts and parts[0] == "rme":
            # "rme <n> paused=0|1": that was the whole list
            try:
                n = int(parts[1]) if len(parts) > 1 else len(self._rm_buf)
            except ValueError:
                n = len(self._rm_buf)
            self.reminders, self._rm_buf = self._rm_buf[:n], []
            self.reminders_paused = "paused=1" in parts
            self.settings.set("reminders", self.reminders)
            log.info("deck has %d reminders", len(self.reminders))
            return
        if parts and parts[0] == "deck":
            if not self._sk_asked:
                self._sk_asked = True
                self._sk_buf = []
                self.link.send("skget")      # the deck's scheduled keys, for the window
                self.link.send("rmget")      # and its reminders
                self.deck_icons = {}
                self.link.send("iconsget")   # and the icons uploaded to it
                self.deck_layout = {}
                self.layout_asked = time.monotonic()
                self.link.send("layget")     # and what's where on its pages
                self.walls.reset()
                self.walls.ask()
                self.deck_notes = None
                self.link.send("notesget")   # how many notifications it keeps
            if not self.deck_keys:     # once per connection; "hi" repeats every 10 s
                self.link.send("keysget")   # the saved keys, for the key editor
            return
        if parts and parts[0] == "sound" and len(parts) > 1:
            # "sound <i>": a sound pressed on the deck (0-11). The deck hears back how long it lasts.
            try:
                i = int(parts[1])
            except ValueError:
                return
            dur = self.sounds.play(i)
            self.link.send(f"sndplay {i} dur={dur:.1f}" + ("" if dur else " err=nofile"))
            return
        if parts and parts[0] in ("knob", "knobpress") and len(parts) > 1:
            # "knob <k> <delta>": a knob the PC handles turned; "knobpress <k>": pressed (mute)
            try:
                k = int(parts[1])
                delta = int(parts[2]) if parts[0] == "knob" and len(parts) > 2 else 0
            except ValueError:
                return
            if 0 <= k < 3:
                self._knob(k, delta, parts[0] == "knobpress")
            return
        if parts and parts[0] == "sndpicneed" and len(parts) > 2:
            # "sndpicneed <i> <id>": the deck hasn't got sound i's picture yet
            try:
                i = int(parts[1])
            except ValueError:
                return
            if self.sounds.pic_id(i) == parts[2] and self.link.via == "usb":
                self._send_sound_pic(i)
            return
        if parts and parts[0] == "soundstop":
            self.sounds.stop()
            return
        if parts and parts[0] == "coverneed":
            t = self.media.track
            if t is not None and t.cover and len(parts) > 1 and cover_id(t.cover) == parts[1]:
                log.info("deck asks for cover %s again", parts[1])
                self._cover_sent = None
                self._send_cover(t.cover)

    def _keys_loop(self):
        while not self._stop.is_set():
            if self.link.connected and self._profile_sent != self.profiles.version:
                first = self._profile_sent is None
                self._profile_sent = self.profiles.version
                lines = profile_lines(self.profiles.current)
                if not first and self.profiles.current is not None:
                    self._profile_at = time.monotonic()   # its own keys: the deck says "Keys switched"
                elif not first and self._front_cards_on() and self.profiles.mode() == "auto":
                    lines[-1] = "ke quiet"   # back to the usual keys: "Switched to <app>" says it instead
                for line in lines:
                    self.link.send(line)
            elif not self.link.connected:
                self._profile_sent = None
                self._front_sent = None
            if self.link.connected:
                self._front_tick()
            self._stop.wait(0.25)

    def _front_cards_on(self):
        st = self.settings
        return bool(st.get("notify_on") and st.get("notify_appswitch"))

    def _front_tick(self):
        """"Switched to ..." on the deck once a new app has stayed in front for 0.6 s."""
        pf = self.profiles
        if not pf.app_front or pf.app_front == self._front_sent or time.monotonic() - pf.app_front_at < 0.6:
            return
        first = self._front_sent is None
        self._front_sent = pf.app_front
        if first or not self._front_cards_on():
            return
        if time.monotonic() - self._profile_at < 2.0:
            return   # the deck shows "Keys switched" for this app instead
        if self.settings.get("notify_quiet_game") and self.last and self.last.get("game"):
            return
        name = app_title(pf.app_front, pf.app_path).replace("|", "/")
        self.link.send(f"front | {name}")
        log.info("front: %s", name)

    # ---- scheduled keys (the deck keeps them and runs them on its own clock) ----
    def sched_save(self, entries):
        if not self.link.connected:
            return False
        for i, e in enumerate(entries):
            self.link.send(sched_line("sk", i, e))
        self.link.send(f"ske {len(entries)}")
        self.sched = entries
        self.settings.set("sched_keys", entries)
        last = {k: v for k, v in (self.settings.get("sched_last") or {}).items()
                if k.isdigit() and int(k) < len(entries) and entries[int(k)].get("name") == v.get("name")}
        self.settings.set("sched_last", last)
        return True

    def sched_try(self, e):
        if not self.link.connected:
            return False
        self.link.send(sched_line("sktry", 0, e))
        return True

    # ---- reminders (the deck keeps them and runs them on its own clock) ----
    def remind_save(self, entries):
        if not self.link.connected or self.reminders is None:   # None: firmware from before reminders
            return False
        for i, e in enumerate(entries):
            self.link.send(remind_line("rm", i, e))
        self.link.send(f"rme {len(entries)}")   # the deck answers with its list, next times included
        self.reminders = entries
        self.settings.set("reminders", entries)
        return True

    def remind_try(self, e):
        if not self.link.connected or self.reminders is None:
            return False
        self.link.send(remind_line("rmtry", 0, e))
        return True

    def remind_pause(self, on):
        if not self.link.connected or self.reminders is None:
            return False
        self.link.send(f"rmpause {1 if on else 0}")
        self.reminders_paused = bool(on)
        return True

    def _stats_loop(self):
        next_t = time.monotonic()
        while not self._stop.is_set():
            next_t += 1.0
            every = max(1, int(self.settings.get("stats_every") or 1))
            try:
                s = self.stats.read()
                s["cput"] = self.cputemp.value()
                s["cpuw"] = self.cputemp.power()
                s["mic"] = self.audio.mic_muted()
                try:
                    s["game"] = self.games.read(self.cputemp.game())   # None unless PresentMon sees a game drawing
                except Exception:
                    log.exception("game frame rate")
                    s["game"] = None
                self.last = s
                if self.link.connected and not self.paused:
                    # Read every second; the graph gets each second even when lines go out less often
                    self._hist.append((s["cpu"], s["gpu"], (s["game"] or {}).get("fps")))
                    del self._hist[:-10]
                    if self._names_tick % every == 0:
                        s["hist"] = list(self._hist)
                        self._hist.clear()
                        self.link.send(stats_line(s))
                    if self._names_tick % 10 == 0:   # on connect, then every 10 s
                        self.link.send(names_line(self.cpu, s.get("gpuname"), self.ram_kind))
                    self._names_tick += 1
                    self._send_music()
                    if self._names_tick % 5 == 1:
                        self.sounds.scan()   # files added or renamed in the sounds folder
                    if not self._knobs_sent:
                        self._knobs_sent = True
                        self.link.send(self.knobs_line())
                        from . import __version__
                        self.link.send(f"pcinfo ver={__version__}")   # for the deck's About screen
                    if not self._nopt_sent:
                        self._nopt_sent = True
                        self.link.send(self.notes.options_line())
                    self.notes.tick()
                    if self._sounds_sent != self.sounds.version:
                        self._sounds_sent = self.sounds.version
                        self.link.send(self.sounds.names_line())
                else:
                    self._names_tick = 0
                    self._hist = []
                    self._cover_sent = None
                    self._sounds_sent = None
                    self._knobs_sent = False
                    self._mopt_sent = False
                    self._nopt_sent = False
                    self._sk_asked = False
                    self.walls.reset()
                    self.deck_notes = None
                    self.deck_layout = {}
                    self.deck_keys = []
            except Exception:
                log.exception("stats failed")
            self._stop.wait(max(0.05, next_t - time.monotonic()))


UI_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "ui")


def logo_choice(app):
    return logo.valid(app.settings.get("logo"), app.settings.get("logo_colour"))


def write_window_icon(app):
    """The window's icon file, in the settings folder: Windows wants a file. None if it can't be written."""
    path = os.path.join(data_dir(), "logo.ico")
    try:
        logo.save_ico(path, *logo_choice(app))
        return path
    except Exception:
        log.warning("the window's icon wasn't written", exc_info=True)
        return None


def set_window_icon(window, path):
    """Changes the icon of a window that's already open (its title bar and taskbar button)."""
    form = getattr(window, "native", None)
    if form is None or not path:
        return
    try:
        from System import Action
        from System.Drawing import Icon

        def change():
            form.Icon = Icon(path)
        form.BeginInvoke(Action(change))   # only the window's own thread may touch it
    except Exception:
        log.warning("the window's icon didn't change", exc_info=True)


def open_folder(path):
    if platform.system() == "Windows":
        os.startfile(path)
    else:
        import subprocess
        subprocess.Popen(["open", path])


def build_tray(app, open_window, quit_all):
    import pystray

    def status_item(_):
        return app.status_text()

    def toggle_pause(icon, item):
        app.paused = not app.paused

    def knob_menu(k):
        def is_turn(turn, appname=None):
            def check(item):
                c = app.settings.knob(k)
                return c["turn"] == turn and (appname is None or (c.get("app") or "").lower() == appname.lower())
            return check

        def pick(turn, appname=None):
            return lambda icon, item: app.set_knob(k, turn=turn, app=appname)

        def items():
            apps = list(dict.fromkeys(app.audio.apps() + app.settings.data["recent_apps"]))
            yield pystray.MenuItem("Whole PC volume", pick("sysvol"), checked=is_turn("sysvol"), radio=True)
            yield pystray.MenuItem("Microphone level", pick("mic"), checked=is_turn("mic"), radio=True)
            yield pystray.MenuItem("Scroll", pick("scroll"), checked=is_turn("scroll"), radio=True)
            yield pystray.MenuItem("Zoom", pick("zoom"), checked=is_turn("zoom"), radio=True)
            yield pystray.MenuItem("Previous / next track", pick("tracks"), checked=is_turn("tracks"), radio=True)
            yield pystray.Menu.SEPARATOR
            yield pystray.MenuItem("Volume of the app in front", pick("app", "front"), checked=is_turn("app", "front"), radio=True)
            for exe in apps:
                yield pystray.MenuItem(f"Volume of {friendly(exe)}", pick("app", exe), checked=is_turn("app", exe), radio=True)
        return pystray.Menu(items)

    def keys_items():
        mode = lambda m: (lambda item: app.profiles.mode() == m)
        setm = lambda m: (lambda icon, item: app.profiles.set_mode(m))
        yield pystray.MenuItem("Switch by itself (app in front)", setm("auto"), checked=mode("auto"), radio=True)
        yield pystray.MenuItem("Always my usual keys", setm("usual"), checked=mode("usual"), radio=True)
        yield pystray.Menu.SEPARATOR
        for prof in app.profiles.profiles():
            yield pystray.MenuItem(f"Always {prof['name']}", setm(prof["name"]), checked=mode(prof["name"]), radio=True)

    knobs_menu = pystray.Menu(*[pystray.MenuItem(lambda item, k=k: f"Knob {k + 1}: {app.knob_label(k)}", knob_menu(k)) for k in range(3)])
    icon = pystray.Icon(APP_NAME, logo.image(*logo_choice(app), awake=False), DISPLAY_NAME, menu=pystray.Menu(
        pystray.MenuItem(status_item, None, enabled=False),
        pystray.Menu.SEPARATOR,
        pystray.MenuItem("Open settings", lambda icon, item: open_window(), default=True),
        pystray.MenuItem("Knobs", knobs_menu),
        pystray.MenuItem(lambda item: "Keys: " + (app.profiles.current["name"] if app.profiles.current else "usual"), pystray.Menu(keys_items)),
        pystray.MenuItem("Pause stats", toggle_pause, checked=lambda item: app.paused),
        pystray.MenuItem("Stop sounds", lambda icon, item: app.sounds.stop()),
        pystray.MenuItem("Open sounds folder", lambda icon, item: open_folder(app.sounds.folder)),
        pystray.Menu.SEPARATOR,
        pystray.MenuItem("Quit", lambda icon, item: quit_all()),
    ))

    def refresher():
        shown = None
        while not app._stop.is_set():
            c = app.link.connected   # not connected: grey, with closed eyes
            now = (c, logo_choice(app))
            if now != shown:
                shown = now
                icon.icon = logo.image(*now[1], awake=c)
                icon.title = f"{DISPLAY_NAME}: {app.status_text()}"
            app.logo_changed.wait(1.0)
            app.logo_changed.clear()

    def ready(icon):
        # pystray's setup hook: the tray window exists now, so the refresher may change the icon
        icon.visible = True
        threading.Thread(target=refresher, name="tray-refresh", daemon=True).start()
    icon.ready = ready
    return icon


def _guard_window_scripts():
    """pywebview (6.2.1) answers every call from the page by running a script in the window. If
    WebView2 fails one of those scripts (seen after hours of calls, e.g. around sleep), its
    callback reads task.Result, which throws inside a .NET callback and takes the whole app down
    (crash.log: 'code 0xe0000008' in edgechromium.evaluate_js). This is the same function with
    the failure caught, and a 15 s limit instead of waiting forever."""
    try:
        from webview.platforms import edgechromium as ec
    except Exception:
        log.debug("window scripts not guarded (not Edge WebView2)", exc_info=True)
        return
    import json

    def evaluate_js(self, script, parse_json):
        result = None
        done = threading.Event()

        def finish(task):
            nonlocal result
            try:
                if not (task.IsFaulted or task.IsCanceled):
                    res = json.loads(task.Result)
                    if parse_json and res is not None:
                        try:
                            res = json.loads(res)
                        except Exception:
                            pass
                    result = res
                else:
                    log.warning("a window script failed (%s)", "faulted" if task.IsFaulted else "cancelled")
            except Exception:
                log.warning("a window script's answer couldn't be read", exc_info=True)
            finally:
                done.set()

        try:
            self.webview.Invoke(ec.Func[ec.Object](
                lambda: self.webview.ExecuteScriptAsync(script).ContinueWith(
                    ec.Action[ec.Task[ec.String]](finish), self.syncContextTaskScheduler)))
            if not done.wait(15):
                log.warning("a window script got no answer in 15 s")
        except Exception:
            log.warning("a window script couldn't run", exc_info=True)
        return result

    ec.EdgeChrome.evaluate_js = evaluate_js
    log.info("window scripts guarded")


class OneCopy:
    """Only one copy of the app may run: two would fight over the deck. Opening it again (the Start
    menu, while it sits in the tray) shows the first one's window. The installer looks for the same
    mutex, to say the app must be quit first (installer.iss)."""
    MUTEX, SHOW = "NubbDeck_running", "NubbDeck_show"

    def __init__(self):
        import win32api
        import win32event
        self._show = win32event.CreateEvent(None, False, False, self.SHOW)
        self._mutex = win32event.CreateMutex(None, False, self.MUTEX)   # held until the app ends
        self.first = win32api.GetLastError() != 183   # ERROR_ALREADY_EXISTS
        if self.first:
            try:   # a copy from before the new name is still running: it counts too
                win32event.OpenMutex(0x00100000, False, OLD_NAME + "_running")   # SYNCHRONIZE
                self._show = win32event.OpenEvent(0x0002, False, OLD_NAME + "_show")   # EVENT_MODIFY_STATE
                self.first = False
            except Exception:
                pass   # none

    def show_first(self):
        import ctypes
        import win32event
        ctypes.windll.user32.AllowSetForegroundWindow(-1)   # lets the first copy come to the front
        win32event.SetEvent(self._show)

    def watch(self, open_window):
        import win32event

        def wait():
            while win32event.WaitForSingleObject(self._show, win32event.INFINITE) == win32event.WAIT_OBJECT_0:
                try:
                    open_window()
                except Exception:
                    log.warning("the window didn't open", exc_info=True)
        threading.Thread(target=wait, name="onecopy", daemon=True).start()


def run_with_window(app, show_at_start=False, one=None):
    """The settings window (hidden until asked for) and the tray icon. The window's loop runs
    on the main thread; the tray runs in its own thread (fine on Windows)."""
    import webview
    from .window_api import WindowApi

    api = WindowApi(app)
    page = os.path.join(UI_DIR, "index.html")
    # The file's date in the address: the window's browser keeps old pages for hours, so after an update
    # it would go on showing the last one
    page += f"?v={int(os.path.getmtime(page))}"
    window = webview.create_window(DISPLAY_NAME, page, js_api=api, width=1000, height=680, min_size=(820, 560),
                                   hidden=not show_at_start, background_color="#0E1116")
    api.attach(window)
    if platform.system() == "Windows":
        api._on_logo = lambda: set_window_icon(window, write_window_icon(app))
    quitting = {"now": False}

    def on_closing():
        if quitting["now"]:
            return True
        window.hide()        # closing the window only hides it; the app stays in the tray
        return False
    window.events.closing += on_closing

    def open_window():
        window.show()
        window.restore()

    def quit_all():
        quitting["now"] = True
        app.stop()
        icon.stop()
        window.destroy()

    icon = build_tray(app, open_window, quit_all)

    def start_tray():
        # Runs once the window's GUI loop is up (webview.start runs it in its own thread). Starting the
        # tray earlier raced webview's start-up (it loads .NET through pythonnet) with the tray window
        # being created, and once in a while the process aborted inside CreateWindowEx.
        threading.current_thread().name = "tray"
        if platform.system() == "Windows":
            _guard_window_scripts()   # now: webview has loaded WebView2 (see the function)
        if one:
            one.watch(open_window)
        icon.run(setup=icon.ready)

    extra = {}
    if platform.system() == "Windows":
        extra["icon"] = write_window_icon(app)
        try:   # else the taskbar treats the window as Python's
            import ctypes
            ctypes.windll.shell32.SetCurrentProcessExplicitAppUserModelID(APP_NAME)
        except Exception:
            log.debug("no taskbar id", exc_info=True)
    webview.start(start_tray, private_mode=False, storage_path=os.path.join(data_dir(), "webview"), **extra)


def main(argv=None):
    ap = argparse.ArgumentParser(prog="streamdeck_companion")
    ap.add_argument("--no-tray", action="store_true", help="run without the tray icon")
    ap.add_argument("--seconds", type=float, default=0, help="quit after this long (testing)")
    ap.add_argument("--deck-log", action="store_true", help="log the deck's own debug lines")
    ap.add_argument("--show", action="store_true", help="open the settings window at start")
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args(argv)
    one = None
    if platform.system() == "Windows" and not args.no_tray:
        one = OneCopy()
        if not one.first:
            one.show_first()
            return
        from .window_api import WindowApi
        move_autostart(WindowApi._command(None))
    setup_logging(args.verbose or args.deck_log)
    app = Companion(log_deck=args.deck_log)
    app.start()
    log.info("started")
    try:
        if args.no_tray:
            end = time.monotonic() + args.seconds if args.seconds else None
            while end is None or time.monotonic() < end:
                time.sleep(0.5)
        else:
            if args.seconds:
                threading.Timer(args.seconds, lambda: os._exit(0)).start()
            run_with_window(app, show_at_start=args.show or not app.settings.get("start_hidden"), one=one)
    except KeyboardInterrupt:
        pass
    finally:
        app.stop()
        log.info("stopped")

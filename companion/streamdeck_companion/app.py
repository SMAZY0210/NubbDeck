"""StreamdeckV2 companion: sends the PC's stats to the deck, from the tray.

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

from .deck_link import DeckLink
from .media import MediaWatcher, cover_id, cover_lines, track_line
from .sounds import SoundBoard
from .audio import AudioControl, Target, friendly
from .settings import Settings
from .profiles import ProfileWatcher, profile_lines
from .stats import StatsReader, cpu_name, names_line, stats_line

APP_NAME = "StreamdeckV2"
log = logging.getLogger("app")


def data_dir():
    if platform.system() == "Windows":
        base = os.environ.get("APPDATA", os.path.expanduser("~"))
    else:
        base = os.path.expanduser("~/Library/Application Support")
    d = os.path.join(base, APP_NAME)
    os.makedirs(d, exist_ok=True)
    return d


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


class Companion:
    def __init__(self, log_deck=False):
        self.link = DeckLink(on_line=self._on_deck_line, log_deck=log_deck)
        self.media = MediaWatcher()
        self.sounds = SoundBoard(os.path.join(data_dir(), "sounds"))
        self.settings = Settings(data_dir())
        self.audio = AudioControl()
        self._knobs_sent = False
        self.profiles = ProfileWatcher(self.settings)
        self._profile_sent = None        # ProfileWatcher.version the deck has
        self._sounds_sent = None         # SoundBoard.version the deck has
        self._cover_sent = None          # id of the cover the deck has (reset on reconnect)
        self._cover_busy = threading.Lock()
        self.stats = StatsReader()
        self.paused = False
        self.cpu = cpu_name()
        self._names_tick = 0
        self.last = None
        self._stop = threading.Event()

    def start(self):
        self.link.start()
        self.media.start()
        self.profiles.start()
        threading.Thread(target=self._stats_loop, name="stats", daemon=True).start()
        threading.Thread(target=self._keys_loop, name="keys", daemon=True).start()

    def stop(self):
        self._stop.set()
        self.profiles.stop()
        self.media.stop()
        self.link.stop()

    def status_text(self):
        if not self.link.connected:
            return "Looking for the deck..."
        b = self.link.battery
        return f"Connected over USB ({self.link.port_name})" + (f", battery {b}%" if b is not None else "")

    def _send_music(self):
        t = self.media.track
        self.link.send(track_line(t))
        if t is not None and t.cover and cover_id(t.cover) != self._cover_sent:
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

    # ---- knobs ----
    TURN_LABELS = {"sysvol": "PC volume", "mic": "Microphone", "scroll": "Scroll", "zoom": "Zoom", "tracks": "Tracks"}

    def knob_label(self, k):
        c = self.settings.knob(k)
        if c["turn"] == "app":
            return "App in front" if c.get("app") == "front" else friendly(c.get("app"))
        return self.TURN_LABELS.get(c["turn"], c["turn"])

    def knobs_line(self):
        """'knobs t=pc,scroll,zoom p=pc,middle,zoomreset | PC volume | Scroll | Zoom' (see PROTOCOL.md)."""
        turns, presses = [], []
        for k in range(3):
            c = self.settings.knob(k)
            pc = c["turn"] in ("sysvol", "mic", "app")
            turns.append("pc" if pc else c["turn"])
            press = c.get("press", "default")
            if press == "mute":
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
        return None

    def _knob(self, k, delta, toggle):
        target = self._knob_target(k)
        if target is None:
            return

        def reply(pct, muted, name):
            self.link.send(f"lvl {k} {pct if pct is not None else -1} mute={1 if muted else 0} | {name}")
        self.audio.request(target, delta=delta, toggle_mute=toggle, reply=reply)

    def set_knob(self, k, **changes):
        self.settings.set_knob(k, **changes)
        self._knobs_sent = False   # the next tick sends the new setup

    def _on_deck_line(self, body):
        parts = body.split()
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
                self._profile_sent = self.profiles.version
                for line in profile_lines(self.profiles.current):
                    self.link.send(line)
            elif not self.link.connected:
                self._profile_sent = None
            self._stop.wait(0.25)

    def _stats_loop(self):
        next_t = time.monotonic()
        while not self._stop.is_set():
            next_t += 1.0
            try:
                s = self.stats.read()
                self.last = s
                if self.link.connected and not self.paused:
                    self.link.send(stats_line(s))
                    if self._names_tick % 10 == 0:   # on connect, then every 10 s
                        self.link.send(names_line(self.cpu, s.get("gpuname")))
                    self._names_tick += 1
                    self._send_music()
                    if self._names_tick % 5 == 1:
                        self.sounds.scan()   # files added or renamed in the sounds folder
                    if not self._knobs_sent:
                        self._knobs_sent = True
                        self.link.send(self.knobs_line())
                    if self._sounds_sent != self.sounds.version:
                        self._sounds_sent = self.sounds.version
                        self.link.send(self.sounds.names_line())
                else:
                    self._names_tick = 0
                    self._cover_sent = None
                    self._sounds_sent = None
                    self._knobs_sent = False
            except Exception:
                log.exception("stats failed")
            self._stop.wait(max(0.05, next_t - time.monotonic()))


def make_icon_image(connected):
    from PIL import Image, ImageDraw
    img = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    c = (46, 155, 232, 255) if connected else (125, 135, 148, 255)
    d.rounded_rectangle((4, 12, 60, 52), radius=8, outline=c, width=5)
    for x in (14, 26, 38):
        d.rectangle((x, 22, x + 8, 28), fill=c)
        d.rectangle((x, 34, x + 8, 40), fill=c)
    return img


def open_folder(path):
    if platform.system() == "Windows":
        os.startfile(path)
    else:
        import subprocess
        subprocess.Popen(["open", path])


def run_tray(app):
    import pystray

    def status_item(_):
        return app.status_text()

    def toggle_pause(icon, item):
        app.paused = not app.paused

    def quit_app(icon, item):
        app.stop()
        icon.stop()

    def knob_menu(k):
        def is_turn(turn, appname=None):
            def check(item):
                c = app.settings.knob(k)
                return c["turn"] == turn and (appname is None or (c.get("app") or "").lower() == appname.lower())
            return check

        def pick(turn, appname=None):
            return lambda icon, item: app.set_knob(k, turn=turn, app=appname)

        def is_press(press):
            return lambda item: app.settings.knob(k).get("press", "default") == press

        def set_press(press):
            return lambda icon, item: app.set_knob(k, press=press)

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
            yield pystray.Menu.SEPARATOR
            yield pystray.MenuItem("Press: the knob's own", set_press("default"), checked=is_press("default"), radio=True)
            yield pystray.MenuItem("Press: mute", set_press("mute"), checked=is_press("mute"), radio=True)
            yield pystray.MenuItem("Press: play / pause", set_press("play"), checked=is_press("play"), radio=True)
            yield pystray.MenuItem("Press: nothing", set_press("none"), checked=is_press("none"), radio=True)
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

    icon = pystray.Icon(APP_NAME, make_icon_image(False), APP_NAME, menu=pystray.Menu(
        pystray.MenuItem(status_item, None, enabled=False),
        pystray.Menu.SEPARATOR,
        pystray.MenuItem("Knobs", knobs_menu),
        pystray.MenuItem(lambda item: "Keys: " + (app.profiles.current["name"] if app.profiles.current else "usual"), pystray.Menu(keys_items)),
        pystray.MenuItem("Pause stats", toggle_pause, checked=lambda item: app.paused),
        pystray.MenuItem("Stop sounds", lambda icon, item: app.sounds.stop()),
        pystray.MenuItem("Open sounds folder", lambda icon, item: open_folder(app.sounds.folder)),
        pystray.MenuItem("Quit", quit_app),
    ))

    def refresher():
        shown = None
        while not app._stop.is_set():
            c = app.link.connected
            if c != shown:
                shown = c
                icon.icon = make_icon_image(c)
                icon.title = f"{APP_NAME}: {app.status_text()}"
            time.sleep(1.0)

    threading.Thread(target=refresher, daemon=True).start()
    icon.run()


def main(argv=None):
    ap = argparse.ArgumentParser(prog="streamdeck_companion")
    ap.add_argument("--no-tray", action="store_true", help="run without the tray icon")
    ap.add_argument("--seconds", type=float, default=0, help="quit after this long (testing)")
    ap.add_argument("--deck-log", action="store_true", help="log the deck's own debug lines")
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args(argv)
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
            run_tray(app)
    except KeyboardInterrupt:
        pass
    finally:
        app.stop()
        log.info("stopped")

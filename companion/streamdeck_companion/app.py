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
        self.link = DeckLink(log_deck=log_deck)
        self.stats = StatsReader()
        self.paused = False
        self.cpu = cpu_name()
        self._names_tick = 0
        self.last = None
        self._stop = threading.Event()

    def start(self):
        self.link.start()
        threading.Thread(target=self._stats_loop, name="stats", daemon=True).start()

    def stop(self):
        self._stop.set()
        self.link.stop()

    def status_text(self):
        if not self.link.connected:
            return "Looking for the deck..."
        b = self.link.battery
        return f"Connected over USB ({self.link.port_name})" + (f", battery {b}%" if b is not None else "")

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
                else:
                    self._names_tick = 0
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


def run_tray(app):
    import pystray

    def status_item(_):
        return app.status_text()

    def toggle_pause(icon, item):
        app.paused = not app.paused

    def quit_app(icon, item):
        app.stop()
        icon.stop()

    icon = pystray.Icon(APP_NAME, make_icon_image(False), APP_NAME, menu=pystray.Menu(
        pystray.MenuItem(status_item, None, enabled=False),
        pystray.Menu.SEPARATOR,
        pystray.MenuItem("Pause stats", toggle_pause, checked=lambda item: app.paused),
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

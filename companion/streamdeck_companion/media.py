"""Now playing: what Windows' media controls show (Spotify, browsers, Apple Music, VLC...).

Uses Windows' "System Media Transport Controls" sessions, the same source as the media flyout
by the volume icon. macOS: to come (the system's Now Playing info).
"""
import asyncio
import base64
import hashlib
import io
import logging
import platform
import threading
import time

log = logging.getLogger("media")
COVER_SIZE = 120          # square, RGB565: 28.8 KB
CHUNK_B64 = 900           # base64 characters per line (the deck's lines hold 1000)

# Friendly names for the media session's app id
KNOWN_APPS = {"spotify": "Spotify", "chrome": "Chrome", "msedge": "Edge", "opera": "Opera GX", "firefox": "Firefox",
              "vlc": "VLC", "applemusic": "Apple Music", "zunemusic": "Media Player", "microsoft.zunemusic": "Media Player",
              "brave": "Brave", "discord": "Discord", "itunes": "iTunes", "foobar2000": "foobar2000"}


def friendly_app(aumid):
    a = (aumid or "").lower()
    for key, name in KNOWN_APPS.items():
        if key in a:
            return name
    base = aumid.split("!")[-1].split("\\")[-1]
    if base.lower().endswith(".exe"):
        base = base[:-4]
    return base[:22] or "Media"


class Track:
    def __init__(self):
        self.app = ""
        self.title = ""
        self.artist = ""
        self.album = ""
        self.playing = False
        self.position = 0.0      # seconds, at `at`
        self.duration = 0.0
        self.at = time.monotonic()
        self.cover = None        # RGB565 bytes, COVER_SIZE x COVER_SIZE, or None
        self.cover_url = None    # the same cover as a PNG data URL, for the settings window

    @property
    def key(self):
        return (self.app, self.title, self.artist, self.album)

    def position_now(self):
        p = self.position + (time.monotonic() - self.at if self.playing else 0)
        return min(p, self.duration) if self.duration else p


def square(image_bytes):
    from PIL import Image
    img = Image.open(io.BytesIO(image_bytes)).convert("RGB")
    w, h = img.size
    side = min(w, h)   # centre square: video thumbnails are wide
    img = img.crop(((w - side) // 2, (h - side) // 2, (w - side) // 2 + side, (h - side) // 2 + side))
    return img.resize((COVER_SIZE, COVER_SIZE), Image.LANCZOS)


def png_url(img):
    buf = io.BytesIO()
    img.save(buf, "PNG")
    return "data:image/png;base64," + base64.b64encode(buf.getvalue()).decode()


def to_rgb565(img):
    out = bytearray(COVER_SIZE * COVER_SIZE * 2)
    i = 0
    for r, g, b in img.getdata():
        v = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
        out[i] = v & 0xFF          # little-endian, as LVGL keeps RGB565
        out[i + 1] = v >> 8
        i += 2
    return bytes(out)


class MediaWatcher:
    """Polls the current media session once a second in its own thread."""

    def __init__(self, settings=None):
        self.settings = settings
        self.track = None          # Track, or None when nothing is playing or paused
        self.apps = []             # friendly names of the apps with a media session now
        self.ok = platform.system() == "Windows"
        self._stop = threading.Event()
        self._cmds = []            # "play", "next", "prev": from the deck's buttons
        self._session = None

    def start(self):
        if self.ok:
            threading.Thread(target=self._run, name="media", daemon=True).start()

    def stop(self):
        self._stop.set()

    def control(self, cmd):
        """The deck's music buttons: acts on the session the deck is showing."""
        if cmd in ("play", "next", "prev"):
            self._cmds.append(cmd)

    def _run(self):
        try:
            asyncio.run(self._loop())
        except Exception:
            log.exception("media watcher stopped")

    async def _loop(self):
        from winrt.windows.media.control import GlobalSystemMediaTransportControlsSessionManager as Manager
        manager = await Manager.request_async()
        cover_key = None
        cover = None
        while not self._stop.is_set():
            try:
                source = self.settings.get("media_source") if self.settings else "any"
                try:
                    sessions = list(manager.get_sessions())
                except Exception:
                    sessions = []
                self.apps = list(dict.fromkeys(friendly_app(x.source_app_user_model_id) for x in sessions))
                if source and source != "any":
                    session = next((x for x in sessions if friendly_app(x.source_app_user_model_id) == source), None)
                else:
                    session = manager.get_current_session()
                self._session = session
                if session is None:
                    self.track = None
                else:
                    t = Track()
                    t.app = friendly_app(session.source_app_user_model_id)
                    props = await session.try_get_media_properties_async()
                    t.title = props.title or ""
                    t.artist = props.artist or props.album_artist or ""
                    t.album = props.album_title or ""
                    info = session.get_playback_info()
                    t.playing = int(info.playback_status) == 4   # Playing
                    tl = session.get_timeline_properties()
                    t.position = tl.position.total_seconds()
                    t.duration = max(0.0, (tl.end_time - tl.start_time).total_seconds())
                    # The position is as of the app's last report; move it on to now
                    try:
                        import datetime
                        age = (datetime.datetime.now(datetime.timezone.utc) - tl.last_updated_time).total_seconds()
                        if t.playing and 0 < age < 24 * 3600:
                            t.position += age
                    except Exception:
                        pass
                    t.at = time.monotonic()
                    if t.key != cover_key:
                        cover_key = t.key
                        cover = await self._cover(props.thumbnail)
                    t.cover, t.cover_url = cover if cover else (None, None)
                    self.track = t if t.title else None
            except Exception as e:
                log.debug("media read failed: %s", e)
                self.track = None
            # Wait a second, acting on the deck's buttons straight away meanwhile
            for _ in range(10):
                if self._cmds:
                    await self._do(self._cmds.pop(0))
                    break   # read the new state at once
                await asyncio.sleep(0.1)

    async def _do(self, cmd):
        s = self._session
        if s is None:
            return
        try:
            if cmd == "play":
                await s.try_toggle_play_pause_async()
            elif cmd == "next":
                await s.try_skip_next_async()
            elif cmd == "prev":
                await s.try_skip_previous_async()
            log.info("media: %s (%s)", cmd, friendly_app(s.source_app_user_model_id))
        except Exception as e:
            log.info("media %s failed: %s", cmd, e)

    async def _cover(self, thumb):
        if thumb is None:
            return None
        try:
            from winrt.windows.storage.streams import Buffer, InputStreamOptions
            stream = await thumb.open_read_async()
            size = stream.size
            if not size or size > 8 * 1024 * 1024:
                return None
            buf = Buffer(size)
            await stream.read_async(buf, size, InputStreamOptions.READ_AHEAD)
            data = bytes(memoryview(buf)[:buf.length])
            img = square(data)
            return to_rgb565(img), png_url(img)
        except Exception as e:
            log.debug("no cover: %s", e)
            return None


def clean(s, n):
    return (s or "").replace("|", "/").replace("\n", " ").strip()[:n]


def track_line(t):
    """'m state=play pos=102 dur=238 cover=<id> | app | title | artist | album' (or 'm state=none')."""
    if t is None:
        return "m state=none"
    cid = cover_id(t.cover) if t.cover else "0"
    return (f"m state={'play' if t.playing else 'pause'} pos={int(t.position_now())} dur={int(t.duration)} cover={cid}"
            f" | {clean(t.app, 22)} | {clean(t.title, 62)} | {clean(t.artist, 46)} | {clean(t.album, 46)}")


def cover_id(rgb565):
    return hashlib.sha1(rgb565).hexdigest()[:8]


def cover_lines(rgb565):
    """The cover as '@cv', '@cd' chunks and '@ce' (see PROTOCOL.md)."""
    b64 = base64.b64encode(rgb565).decode()
    chunks = [b64[i:i + CHUNK_B64] for i in range(0, len(b64), CHUNK_B64)]
    cid = cover_id(rgb565)
    lines = [f"cv id={cid} w={COVER_SIZE} h={COVER_SIZE} n={len(chunks)}"]
    lines += [f"cd {i} {c}" for i, c in enumerate(chunks)]
    lines.append(f"ce id={cid}")
    return lines

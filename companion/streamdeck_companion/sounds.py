"""The deck's 12 sounds, played on the PC.

Until the settings window exists, sounds come from a folder (Open sounds folder in the tray):
a file named "1 Airhorn.mp3" is sound 1 and shows as "Airhorn" on the deck; "12 Outro.wav" is
sound 12. A file named after a sound ("Bell.ogg") also fills that slot. MP3, WAV, OGG and FLAC.
"""
import logging
import os
import re
import shutil
import threading
import time

log = logging.getLogger("sounds")

# PortAudio reads Windows' list of sound devices once. At login the app starts while Windows is
# still setting audio up, and a device it recreates later (a virtual cable, a USB headset) is then
# played into silently. So the list is read again before a sound when it's older than this.
_DEVICES_MAX_AGE = 30.0
_pa = {"at": 0.0}
_pa_lock = threading.Lock()


def _fresh_devices(force=False):
    """Reads the sound devices again if the list is old. Call only with no stream of ours open."""
    with _pa_lock:
        if not force and time.monotonic() - _pa["at"] < _DEVICES_MAX_AGE:
            return
        try:
            import sounddevice as sd
            sd._terminate()
            sd._initialize()
            _pa["at"] = time.monotonic()
        except Exception as e:
            log.warning("can't read the sound devices again: %s", e)


def _plain(name):
    """A device's name without the number Windows adds when it moves to another USB port:
    "Speakers (3- Headset)" and "Speakers (Headset)" are the same headset."""
    return re.sub(r"\(\d+- ?", "(", name).strip().lower()


def match_output(name, names):
    """The place in names of the output saved as name, or None. The exact name wins; then the same
    device under another number. The short names Windows gives are cut off at 31 characters."""
    if name in names:
        return names.index(name)
    want = _plain(name)
    for i, n in enumerate(names):
        a, b = sorted((want, _plain(n)), key=len)
        if a == b or (len(a) >= 20 and b.startswith(a)):
            return i
    return None


def _outputs_now():
    """[(PortAudio's number, name)] of the outputs, one entry per device (Windows lists each one
    once per sound system, so a name alone can mean several)."""
    import sounddevice as sd
    api = sd.default.hostapi if isinstance(sd.default.hostapi, int) and sd.default.hostapi >= 0 else 0
    return [(i, d["name"]) for i, d in enumerate(sd.query_devices())
            if d["max_output_channels"] > 0 and d["hostapi"] == api]


SLOTS = 12
DEFAULT_NAMES = ["Airhorn", "Laugh", "Drums", "Bell", "Win", "Fail", "Intro", "Crowd", "Boo", "Ding", "Rimshot", "Outro"]
EXTENSIONS = (".mp3", ".wav", ".ogg", ".flac")
PIC_W, PIC_H = 110, 90                # a sound's picture on the deck: RGB565, little-endian, row by row
PIC_BYTES = PIC_W * PIC_H * 2
PIC_CHUNK_B64 = 900                    # base64 characters per line (675 bytes), as for covers

README = """Sounds for the StreamdeckV2's Sounds page.

Name a file with the sound's number first, then the name to show on the deck:
  1 Airhorn.mp3
  2 Laugh.wav
  ...
  12 Outro.ogg

The deck shows the name after the number. MP3, WAV, OGG and FLAC work.
A file named after one of the deck's sounds ("Bell.ogg") also works.
Changes are picked up within a few seconds.
"""


class Slot:
    def __init__(self, name):
        self.name = name
        self.path = None
        self.duration = 0.0


class SoundBoard:
    def __init__(self, folder, volume=0.8, device=None):
        self.folder = folder
        self.volume = volume
        self.device = device          # output device name, or None for the system's default
        self.device2 = None           # "Also play on": a second output (your headphones), or None
        self.volume2 = 0.5
        self._streams = []            # the streams playing now (one per device)
        self.slots = [Slot(n) for n in DEFAULT_NAMES]
        self.version = 0              # goes up when the files change
        self._seen = None
        self._lock = threading.Lock()
        os.makedirs(folder, exist_ok=True)
        readme = os.path.join(folder, "README.txt")
        if not os.path.exists(readme):
            with open(readme, "w", encoding="utf-8") as f:
                f.write(README)
        self._pic_ids = [self._read_pic_id(i) for i in range(SLOTS)]
        self.scan()

    # ---- pictures (the deck shows them on the sounds' tiles) ----
    def _pic_path(self, i):
        return os.path.join(self.folder, "pictures", f"{i + 1}.bin")

    def _read_pic_id(self, i):
        data = self.picture(i)
        if not data:
            return "0"
        import hashlib
        return hashlib.md5(data).hexdigest()[:8]

    def picture(self, i):
        """Sound i's picture (PIC_BYTES of RGB565), or None."""
        try:
            with open(self._pic_path(i), "rb") as f:
                data = f.read()
            return data if len(data) == PIC_BYTES else None
        except OSError:
            return None

    def pic_id(self, i):
        return self._pic_ids[i] if 0 <= i < SLOTS else "0"

    def set_picture(self, i, data):
        if not 0 <= i < SLOTS or len(data) != PIC_BYTES:
            raise ValueError("That picture isn't the right size")
        os.makedirs(os.path.dirname(self._pic_path(i)), exist_ok=True)
        with open(self._pic_path(i), "wb") as f:
            f.write(data)
        self._pic_ids[i] = self._read_pic_id(i)
        with self._lock:
            self.version += 1   # the deck hears of it with the next 'snd' line
        log.info("sound %d: picture %s", i + 1, self._pic_ids[i])

    def clear_picture(self, i):
        try:
            os.remove(self._pic_path(i))
        except OSError:
            pass
        self._pic_ids[i] = "0"
        with self._lock:
            self.version += 1
        log.info("sound %d: picture removed", i + 1)

    def picture_lines(self, i):
        """'spv', 'spd' chunks and 'spe' for sound i's picture (see PROTOCOL.md)."""
        import base64
        data = self.picture(i)
        if not data:
            return []
        pid = self.pic_id(i)
        b64 = base64.b64encode(data).decode()
        chunks = [b64[k:k + PIC_CHUNK_B64] for k in range(0, len(b64), PIC_CHUNK_B64)]
        return ([f"spv i={i} id={pid} n={len(chunks)}"] + [f"spd {k} {c}" for k, c in enumerate(chunks)]
                + [f"spe i={i} id={pid}"])

    def scan(self):
        """Reads the folder again if anything in it changed. Returns True if the slots changed."""
        try:
            entries = sorted((e.name, e.stat().st_mtime) for e in os.scandir(self.folder) if e.is_file())
        except OSError:
            entries = []
        if entries == self._seen:
            return False
        self._seen = entries
        slots = [Slot(n) for n in DEFAULT_NAMES]
        for name, _ in entries:
            stem, ext = os.path.splitext(name)
            if ext.lower() not in EXTENSIONS:
                continue
            m = re.match(r"^(\d{1,2})[\s._-]+(.*)$", stem)
            if m and 1 <= int(m.group(1)) <= SLOTS:
                i, label = int(m.group(1)) - 1, m.group(2).strip() or DEFAULT_NAMES[int(m.group(1)) - 1]
            elif stem.lower() in [n.lower() for n in DEFAULT_NAMES]:
                i, label = [n.lower() for n in DEFAULT_NAMES].index(stem.lower()), stem
            else:
                continue
            if slots[i].path:   # a numbered file wins over a named one; the first one found otherwise
                continue
            slots[i].name = label[:14]
            slots[i].path = os.path.join(self.folder, name)
            slots[i].duration = self._duration(slots[i].path)
        with self._lock:
            self.slots = slots
            self.version += 1
        log.info("sounds: %s", [(s.name, os.path.basename(s.path) if s.path else None) for s in slots])
        return True

    @staticmethod
    def _duration(path):
        try:
            import soundfile
            return soundfile.info(path).duration
        except Exception as e:
            log.warning("can't read %s: %s", path, e)
            return 0.0

    def play(self, i):
        """Plays sound i (a new sound stops the last one). Returns its length, or 0 if there's no file."""
        if not 0 <= i < SLOTS:
            return 0.0
        slot = self.slots[i]
        if not slot.path:
            log.info("sound %d (%s): no file", i + 1, slot.name)
            return 0.0
        threading.Thread(target=self._play, args=(slot.path,), daemon=True).start()
        return slot.duration

    def _play(self, path):
        """Plays on the main output and, if set, on the second one too (each at its own volume):
        into a call through a virtual cable, and on your headphones, without your own voice."""
        try:
            import soundfile as sf
            data, rate = sf.read(path, dtype="float32", always_2d=True)
        except Exception as e:
            log.warning("can't read %s: %s", path, e)
            return
        self.stop()
        _fresh_devices()
        outs = [(self.device, self.volume)]
        if self.device2 and self.device2 != self.device:
            outs.append((self.device2, self.volume2))
        streams, played, used = [], [], set()
        for dev, vol in outs:
            try:
                number = self._find(dev)
                if number is not None and number in used:
                    continue   # both settings mean the same device: once is enough
                streams.append(self._start(data * vol, rate, number))
                used.add(number)
                played.append(dev or "the default output")
            except Exception as e:
                log.warning("can't play %s on %s: %s", os.path.basename(path), dev or "the default output", e)
        with self._lock:
            self._streams = streams
        log.info("playing %s on %s", os.path.basename(path), ", ".join(played) or "nothing")

    @staticmethod
    def _find(name):
        """The number of the output saved as name; None is the system's default."""
        if not name:
            return None
        outs = _outputs_now()
        i = match_output(name, [n for _, n in outs])
        if i is None:
            raise RuntimeError("that output isn't connected")
        return outs[i][0]

    @staticmethod
    def _start(data, rate, device):
        import sounddevice as sd
        info = sd.query_devices(device, "output")
        ch = max(1, min(data.shape[1], int(info["max_output_channels"])))
        data = data[:, :ch]
        pos = [0]

        def feed(out, frames, _time, _status):
            chunk = data[pos[0]:pos[0] + frames]
            n = len(chunk)
            out[:n] = chunk
            pos[0] += n
            if n < frames:
                out[n:] = 0
                raise sd.CallbackStop

        s = sd.OutputStream(samplerate=rate, channels=ch, device=device, dtype="float32", callback=feed)
        s.start()
        return s

    def stop(self):
        with self._lock:
            streams, self._streams = self._streams, []
        for s in streams:
            try:
                s.abort()
                s.close()
            except Exception:
                pass

    # ---- for the settings window ----
    def outputs(self):
        """Output device names (one entry per device, as Windows' sound settings list them)."""
        try:
            if not self._streams:
                _fresh_devices()   # a headset plugged in since shows up
            return list(dict.fromkeys(n for _, n in _outputs_now()))
        except Exception:
            return []

    def _slot_files(self, i):
        out = []
        for e in os.scandir(self.folder):
            stem, ext = os.path.splitext(e.name)
            if not e.is_file() or ext.lower() not in EXTENSIONS:
                continue
            m = re.match(r"^(\d{1,2})[\s._-]+", stem)
            if (m and int(m.group(1)) == i + 1) or stem.lower() == DEFAULT_NAMES[i].lower():
                out.append(e.path)
        return out

    def _put_away(self, path):
        """Moves a file out of the way into 'Removed' (never deleted)."""
        removed = os.path.join(self.folder, "Removed")
        os.makedirs(removed, exist_ok=True)
        target = os.path.join(removed, f"{int(time.time())} {os.path.basename(path)}")
        shutil.move(path, target)

    def assign(self, i, src):
        """Copies a file in as sound i, named after the file ("3 Rimshot.mp3")."""
        stem, ext = os.path.splitext(os.path.basename(src))
        if ext.lower() not in EXTENSIONS:
            raise ValueError("Use an MP3, WAV, OGG or FLAC file")
        name = re.sub(r"^\d{1,2}[\s._-]+", "", stem).strip()[:14] or DEFAULT_NAMES[i]
        for old in self._slot_files(i):
            if os.path.abspath(old) != os.path.abspath(src):
                self._put_away(old)
        dest = os.path.join(self.folder, f"{i + 1} {name}{ext.lower()}")
        if os.path.abspath(src) != os.path.abspath(dest):
            shutil.copyfile(src, dest)
        self.scan()

    def clear(self, i):
        for old in self._slot_files(i):
            self._put_away(old)
        self.scan()

    def rename(self, i, name):
        name = re.sub(r'[\\/:*?"<>|]', "", name).strip()[:14]
        files = self._slot_files(i)
        if not name or not files:
            return
        ext = os.path.splitext(files[0])[1]
        os.replace(files[0], os.path.join(self.folder, f"{i + 1} {name}{ext}"))
        self.scan()

    def names_line(self):
        """'snd d=<len,...> | <name> | <name> ...' for the deck (lengths in seconds, 0 = no file)."""
        with self._lock:
            slots = list(self.slots)
        lens = ",".join(f"{s.duration:.1f}" if s.path else "0" for s in slots)
        names = " | ".join(s.name.replace("|", "/") for s in slots)
        pics = ",".join(self._pic_ids)
        return f"snd d={lens} p={pics} | {names}"

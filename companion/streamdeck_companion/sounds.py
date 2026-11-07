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
SLOTS = 12
DEFAULT_NAMES = ["Airhorn", "Laugh", "Drums", "Bell", "Win", "Fail", "Intro", "Crowd", "Boo", "Ding", "Rimshot", "Outro"]
EXTENSIONS = (".mp3", ".wav", ".ogg", ".flac")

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
        self.slots = [Slot(n) for n in DEFAULT_NAMES]
        self.version = 0              # goes up when the files change
        self._seen = None
        self._lock = threading.Lock()
        os.makedirs(folder, exist_ok=True)
        readme = os.path.join(folder, "README.txt")
        if not os.path.exists(readme):
            with open(readme, "w", encoding="utf-8") as f:
                f.write(README)
        self.scan()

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
        try:
            import sounddevice as sd
            import soundfile as sf
            data, rate = sf.read(path, dtype="float32", always_2d=True)
            data *= self.volume
            sd.stop()
            sd.play(data, rate, device=self.device)
        except Exception as e:
            log.warning("can't play %s: %s", path, e)

    def stop(self):
        try:
            import sounddevice as sd
            sd.stop()
        except Exception:
            pass

    # ---- for the settings window ----
    @staticmethod
    def outputs():
        """Output device names (one entry per device, as Windows' sound settings list them)."""
        try:
            import sounddevice as sd
            default_api = sd.default.hostapi if isinstance(sd.default.hostapi, int) else 0
            names = []
            for d in sd.query_devices():
                if d["max_output_channels"] > 0 and d["hostapi"] == default_api and d["name"] not in names:
                    names.append(d["name"])
            return names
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
        return f"snd d={lens} | {names}"

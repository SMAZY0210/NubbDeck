"""The Frosted glass theme's wallpapers: what the deck has, and sending it a new picture.

The user's pictures live on the deck (6 slots); this app keeps a small copy of the ones it sent, to
show in the window. See PROTOCOL.md for the lines.
"""
import base64
import io
import logging
import os
import threading
import time
import zlib

log = logging.getLogger("walls")

BUILTIN = [("soft", "Soft glow"), ("mountains", "Mountains"), ("waves", "Waves"), ("lights", "City lights"), ("folds", "Dark folds")]
SLOTS = 6
W, H = 480, 320
CHUNK_B64 = 900      # base64 characters per line (675 bytes), as for covers


def to_rgb565(img):
    """480x320 little-endian RGB565, with an ordered dither (smooth skies would show steps without it)."""
    import numpy as np
    a = np.asarray(img.convert("RGB"), dtype=np.float32)
    bayer = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], dtype=np.float32) / 16
    d = np.tile(bayer, (H // 4, W // 4))
    r, g, b = (np.clip(np.floor(a[..., c] / 255 * m + d), 0, m).astype(np.uint16) for c, m in ((0, 31), (1, 63), (2, 31)))
    return (r << 11 | g << 5 | b).astype("<u2").tobytes()


class Wallpapers:
    def __init__(self, link, folder, busy):
        self.link = link
        self.folder = folder             # the small copies: <picture id>.jpg
        self.busy = busy                 # the lock for big transfers (covers, sound pictures)
        self.reset()
        self.sending = None              # {"name", "pct"} while one is on its way
        self.error = ""

    def reset(self):
        """Deck disconnected, or asked again: nothing known until it answers."""
        self.read = False
        self.asked = 0.0
        self.current = None
        self.glass = False
        self.opacity = None              # 0 to 100; None: a firmware without it
        self.fog = None                  # the same, how blurred the wallpaper is behind the cards
        self.theme = ""
        self.own = {}                    # slot -> (picture id, name)
        self._buf = {}
        self._ok = None
        self._miss = None

    def ask(self):
        self.asked = time.monotonic()
        self._buf = {}
        self.link.send("wpget")

    def on_line(self, parts, body):
        """A '!wp...' line from the deck."""
        text = body.partition("|")[2].strip()
        cmd = parts[0]
        if cmd == "wpinfo":
            f = dict(p.split("=", 1) for p in parts[1:] if "=" in p)
            self.glass, self.current, self.theme = f.get("glass") == "1", f.get("cur"), text
            self.opacity, self.fog = (int(f[k]) if f.get(k, "").isdigit() else None for k in ("op", "fog"))
            self._buf = {}
        elif cmd == "wp" and len(parts) > 2 and parts[1].isdigit():
            self._buf[int(parts[1])] = (parts[2], text)
        elif cmd == "wpend":
            self.own, self._buf, self.read = self._buf, {}, True
        elif cmd == "wpok" and len(parts) > 2:
            self._ok = parts[2] == "1"
        elif cmd == "wpmiss" and len(parts) > 2:
            self._miss = [int(n) for n in parts[2].split(",") if n.isdigit()]

    def info(self):
        on = self.link.connected
        return {"connected": on, "usb": on and self.link.via == "usb", "read": self.read,
                # an older firmware doesn't know "wpget" and never answers it
                "old": on and not self.read and self.asked > 0 and time.monotonic() - self.asked > 5,
                "glass": self.glass, "theme": self.theme, "current": self.current, "opacity": self.opacity, "fog": self.fog, "slots": SLOTS,
                "builtin": [{"id": i, "name": n} for i, n in BUILTIN],
                "own": [{"id": f"own{s}", "slot": s, "name": n, "pic": p} for s, (p, n) in sorted(self.own.items())],
                "sending": self.sending, "error": self.error}

    def thumb(self, pic):
        """The small copy as a data URL, or None (a picture sent from another PC)."""
        if not str(pic).isalnum():
            return None
        try:
            with open(os.path.join(self.folder, f"{pic}.jpg"), "rb") as f:
                return "data:image/jpeg;base64," + base64.b64encode(f.read()).decode()
        except OSError:
            return None

    def remove(self, slot):
        pic = self.own.get(slot, ("", ""))[0]
        if not self.link.send(f"wpdel {slot}"):
            return
        self.own.pop(slot, None)
        if pic and all(p != pic for p, _ in self.own.values()):
            try:
                os.remove(os.path.join(self.folder, f"{pic}.jpg"))
            except OSError:
                pass

    def add(self, name, image):
        """image: the finished 480x320 picture's bytes (PNG). Returns an error, or "" once it's on its way."""
        from PIL import Image
        if self.sending:
            return "Another picture is still on its way to the deck."
        if not self.link.connected or self.link.via != "usb":
            return "Plug the deck in by USB to send it a picture."
        free = [s for s in range(SLOTS) if s not in self.own]
        if not self.read or not free:
            return "The deck has 6 pictures already. Remove one first." if self.read else "The deck hasn't told its wallpapers yet. Try again."
        try:
            img = Image.open(io.BytesIO(image)).convert("RGB")
            if img.size != (W, H):
                img = img.resize((W, H))
        except Exception:
            return "That picture couldn't be read."
        px = to_rgb565(img)
        pic = f"{zlib.crc32(px):08x}"
        name = " ".join(str(name or "").replace("|", "/").split())[:16].strip() or "Picture"
        os.makedirs(self.folder, exist_ok=True)
        img.resize((W * 2 // 3, H * 2 // 3), Image.LANCZOS).save(os.path.join(self.folder, f"{pic}.jpg"), quality=88)
        self.sending, self.error = {"name": name, "pct": 0}, ""
        threading.Thread(target=self._send, args=(free[0], pic, name, px), name="wallpaper", daemon=True).start()
        return ""

    def _send(self, slot, pic, name, px):
        b64 = base64.b64encode(px).decode()
        chunks = [b64[k:k + CHUNK_B64] for k in range(0, len(b64), CHUNK_B64)]
        got = self.busy.acquire(timeout=20)
        try:
            ok = got and self._transfer(slot, pic, name, chunks)
        except Exception:
            log.exception("sending a wallpaper failed")
            ok = False
        finally:
            if got:
                self.busy.release()
        if ok:
            self.link.send(f"wpuse own{slot}")
            self.ask()
            for _ in range(30):          # so the window's next look already has it
                if slot in self.own:
                    break
                time.sleep(0.1)
            log.info("wallpaper %s (%s) is on the deck, slot %d", name, pic, slot)
        else:
            self.error = f"The deck didn't keep {name}. Try again."
            log.warning("wallpaper %s wasn't saved", name)
        self.sending = None

    def _transfer(self, slot, pic, name, chunks):
        self._ok = None
        self.link.send(f"wpv slot={slot} id={pic} n={len(chunks)} | {name}")
        todo = list(range(len(chunks)))
        for _ in range(6):               # the deck names the pieces it missed; those go again
            for k, i in enumerate(todo):
                if not self.link.send(f"wpd {i} {chunks[i]}"):
                    return False
                if len(todo) == len(chunks):
                    self.sending["pct"] = round(95 * (k + 1) / len(todo))
                time.sleep(0.015)
            self._miss = None
            self.link.send(f"wpe id={pic}")
            for _ in range(300):         # writing it to flash takes the deck a few seconds
                if self._ok is not None or self._miss is not None:
                    break
                time.sleep(0.1)
            if self._ok is not None or not self._miss:
                return bool(self._ok)
            todo = self._miss
        return False

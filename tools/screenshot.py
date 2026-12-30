"""Saves what the deck's screen shows as a PNG: python tools/screenshot.py COM8 out.png
(The PC app must be closed. Needs pyserial and Pillow.)"""
import base64
import sys
import time

W, H = 480, 320
LINES = (W * H * 2 + 44) // 45   # 45 bytes, 60 base64 characters, on each


def shot(port):
    """port: an open serial.Serial. Returns (Pillow image, milliseconds the deck took to draw the screen)."""
    from PIL import Image
    ms, got = 0, {}
    for _ in range(8):   # a line can get lost on the way; another go fills the gaps
        port.reset_input_buffer()
        port.write(b"@test 1\nS")
        data, end = b"", time.time() + 15
        while b"shotend" not in data and time.time() < end:
            data += port.read(8192)
        for line in data.splitlines():
            p = line.strip().split(b" ")
            if p[0] == b"shot" and len(p) == 4:
                ms = int(p[3])
            elif p[0][:1] == b"~" and p[0][1:].isdigit() and len(p) == 2:
                i = int(p[0][1:])
                if i < LINES and len(p[1]) == (60 if i < LINES - 1 else -(-(W * H * 2 - 45 * i) // 3) * 4):
                    got.setdefault(i, base64.b64decode(p[1]))
        if len(got) == LINES:
            break
    else:
        raise RuntimeError(f"{LINES - len(got)} of {LINES} pieces missing")
    raw = b"".join(got[i] for i in range(LINES))
    img = Image.new("RGB", (W, H))
    img.putdata([((c >> 8 & 0xF8) * 255 // 248, (c >> 3 & 0xFC) * 255 // 252, (c << 3 & 0xF8) * 255 // 248)
                 for c in (raw[i] | raw[i + 1] << 8 for i in range(0, W * H * 2, 2))])
    return img, ms


if __name__ == "__main__":
    import serial
    with serial.Serial(sys.argv[1], 115200, timeout=0.1) as p:
        img, ms = shot(p)
    img.save(sys.argv[2])
    print(f"drawn in {ms} ms")

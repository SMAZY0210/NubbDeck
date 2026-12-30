"""Writes the built firmware in small pieces, each tried until it's verified: for when flash_usb.sh fails
halfway because USB drops (the deck is then in its bootloader). Run it with PlatformIO's Python."""
import os
import subprocess
import sys
import tempfile
import time
from serial.tools import list_ports
ET = os.path.expanduser("~/.platformio/packages/tool-esptoolpy/esptool.py")
fw = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), ".pio", "build", "streamdeck", "firmware.bin"), "rb").read()
P = 128 * 1024
tmp = os.path.join(tempfile.gettempdir(), "deck_part.bin")


def rom():
    for _ in range(60):
        for p in list_ports.comports():
            if p.vid == 0x303A and p.serial_number and ":" in p.serial_number:
                return p.device
        time.sleep(.5)
    sys.exit("no bootloader port")


fails = 0
for off in range(0, len(fw), P):
    open(tmp, "wb").write(fw[off:off + P])
    for t in range(6):
        r = subprocess.run([sys.executable, ET, "--chip", "esp32s3", "--port", rom(), "--baud", "921600", "--before", "default_reset", "--after", "no_reset",
                            "write_flash", "--flash_mode", "keep", "--flash_freq", "keep", "--flash_size", "keep", hex(0x10000 + off), tmp],
                           capture_output=True, text=True)
        if "Hash of data verified" in r.stdout:
            break
        fails += 1
        time.sleep(2)
    else:
        sys.exit(f"piece at {off} of {len(fw)} failed 6 times: {r.stdout[-300:]}")
print("all", len(fw), "bytes written,", fails, "retries")

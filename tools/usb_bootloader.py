#!/usr/bin/env python3
"""Ask the running firmware to reboot into the ROM bootloader, and print ROM_PORT=<port>. Used by flash_usb.sh."""
import sys, time, serial
from serial.tools import list_ports
PORT = sys.argv[1]
def rom():
    return next((p.device for p in list_ports.comports() if p.vid == 0x303A and p.serial_number and ':' in p.serial_number), None)
def wait(sec):
    end = time.time() + sec
    while time.time() < end:
        r = rom()
        if r: return r
        time.sleep(0.25)
r = None
for attempt in range(3):
    try:
        s = serial.Serial(); s.port, s.baudrate, s.timeout = PORT, 115200, 0.1
        s.dtr, s.rts = True, True
        s.open(); time.sleep(0.5)
        s.baudrate = 1200          # a change to 1200 is the reboot-to-bootloader request
        time.sleep(0.5); s.close()
        print(f"attempt {attempt+1}: 1200 change sent")
    except Exception as e:
        print(f"attempt {attempt+1}: port dropped during 1200 change ({type(e).__name__})")
    r = wait(15)
    if r: break
print("ROM_PORT=" + (r or "none"))

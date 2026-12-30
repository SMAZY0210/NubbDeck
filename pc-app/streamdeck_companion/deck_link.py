"""The USB serial link to the deck: finds it, keeps it open, and passes lines both ways.

See ../PROTOCOL.md. The deck's app port is an Espressif USB device (VID 0x303A) whose serial
number has no colons; the ROM bootloader's port (used only while flashing) has colons and is
left alone.
"""
import logging
import threading
import time

import serial
from serial.tools import list_ports

log = logging.getLogger("deck")

ESPRESSIF_VID = 0x303A
HELLO_EVERY_S = 10


def clean_bytes(s, n):
    """One line of text for a deck field: at most n bytes of UTF-8, never half a character."""
    return " ".join(str(s or "").replace("|", "/").split()).encode("utf-8")[:n].decode("utf-8", "ignore")


def find_deck_port(preferred="auto"):
    ports = list_ports.comports()
    if preferred and preferred != "auto":
        return preferred if any(p.device == preferred for p in ports) else None
    for p in ports:
        if p.vid == ESPRESSIF_VID and p.serial_number and ":" not in p.serial_number:
            return p.device
    return None


class DeckLink:
    """Owns the serial port in a background thread. send() is safe from any thread."""

    def __init__(self, on_line=None, log_deck=False, port_setting=None):
        self.port_setting = port_setting or (lambda: "auto")   # "auto" or a port name
        self.on_line = on_line          # called with each '!' line from the deck (without the '!')
        self.log_deck = log_deck        # also log the deck's debug lines
        self.port_name = None
        self.info = {}                  # from '!deck': fw, batt
        self.battery = None
        self._ser = None
        self._lock = threading.Lock()
        self._stop = threading.Event()
        self._thread = threading.Thread(target=self._run, name="deck-link", daemon=True)

    # ---- public ----
    def start(self):
        self._thread.start()

    def stop(self):
        self._stop.set()
        self._close()

    @property
    def connected(self):
        return self._ser is not None

    def send(self, line):
        """Sends one '@' line. Returns False if the deck isn't connected."""
        data = ("@" + line.rstrip("\n") + "\n").encode("utf-8")
        with self._lock:
            ser = self._ser
            if ser is None:
                return False
            try:
                ser.write(data)
                return True
            except (serial.SerialException, OSError) as e:
                log.warning("write failed: %s", e)
        self._close()
        return False

    # ---- the thread ----
    def _open(self, port):
        ser = serial.Serial()
        ser.port = port
        ser.baudrate = 115200
        ser.timeout = 0.2
        ser.write_timeout = 1.0
        # Hold DTR and RTS high from the start: some line-state sequences make the chip
        # reboot into its bootloader.
        ser.dtr = True
        ser.rts = True
        ser.open()
        return ser

    def _close(self):
        with self._lock:
            ser, self._ser = self._ser, None
        if ser is not None:
            try:
                ser.close()
            except Exception:
                pass
            log.info("deck disconnected")

    def _run(self):
        while not self._stop.is_set():
            port = find_deck_port(self.port_setting())
            if not port:
                time.sleep(1.0)
                continue
            try:
                ser = self._open(port)
            except (serial.SerialException, OSError) as e:
                log.debug("can't open %s: %s", port, e)
                time.sleep(2.0)
                continue
            with self._lock:
                self._ser = ser
            self.port_name = port
            log.info("deck found on %s", port)
            self.send("hi 1")
            last_hello = time.monotonic()
            buf = b""
            try:
                while not self._stop.is_set() and self._ser is ser:
                    chunk = ser.read(4096)
                    if chunk:
                        buf += chunk
                        *lines, buf = buf.split(b"\n")
                        for raw in lines:
                            self._handle(raw.decode("utf-8", "replace").rstrip("\r"))
                    if time.monotonic() - last_hello > HELLO_EVERY_S:
                        last_hello = time.monotonic()
                        self.send("hi 1")
            except (serial.SerialException, OSError) as e:
                log.info("link lost: %s", e)
            self._close()
            time.sleep(1.0)

    def _handle(self, line):
        if not line.startswith("!"):
            if self.log_deck and line:
                log.debug("deck: %s", line)
            return
        body = line[1:]
        parts = body.split()
        if parts and parts[0] == "deck":
            self.info = dict(p.split("=", 1) for p in parts[2:] if "=" in p)
            try:
                b = int(self.info.get("batt", "-1"))
                self.battery = None if b < 0 else b
            except ValueError:
                pass
            log.info("deck says hello: %s", self.info)
        elif parts and parts[0] == "batt" and len(parts) > 1:
            try:
                b = int(parts[1])
                self.battery = None if b < 0 else b
            except ValueError:
                pass
        if self.on_line:
            try:
                self.on_line(body)
            except Exception:
                log.exception("handler failed for %r", body)

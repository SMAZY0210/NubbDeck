"""The deck from anywhere: the same '@' and '!' lines as over USB, carried by an MQTT relay
(HiveMQ Cloud, say) when the deck isn't plugged in.

Both ends connect out to the relay over TLS. On top of that, every message is encrypted with
AES-256-GCM using a key only this PC and the deck have (sent to the deck over USB when you press
"Send to the deck"), so the relay can neither read nor forge anything. Each message carries the
sender's clock in milliseconds; the receiver drops anything older than the last one it accepted
or more than a minute off, so a recorded message can't be played again.

Topics: sdv2/<id>/d2p (deck to PC) and sdv2/<id>/p2d (PC to deck); <id> is random.
Payload: 12-byte nonce + ciphertext and tag of (8-byte big-endian ms timestamp + the line).
"""
import base64
import logging
import os
import secrets
import struct
import threading
import time

log = logging.getLogger("remote")
LIVE_S = 25          # the deck counts as reachable this long after its last message
HELLO_S = 10         # '@hi' this often while the relay is up, so the deck answers
PING_S = 15          # round-trip measurement
SKEW_MS = 60_000     # a message more than a minute off the receiver's clock is dropped


# ---- secrets at rest: Windows keeps them for this user (DPAPI) ----
def protect(text):
    if not text:
        return ""
    import win32crypt
    return base64.b64encode(win32crypt.CryptProtectData(text.encode("utf-8"), "StreamdeckV2", None, None, None, 0)).decode()


def unprotect(blob):
    if not blob:
        return ""
    try:
        import win32crypt
        return win32crypt.CryptUnprotectData(base64.b64decode(blob), None, None, None, 0)[1].decode("utf-8")
    except Exception:
        return ""


class Crypto:
    def __init__(self, key_hex):
        from cryptography.hazmat.primitives.ciphers.aead import AESGCM
        self._aead = AESGCM(bytes.fromhex(key_hex))
        self._last_in = 0
        self._last_out = 0

    def seal(self, line, aad):
        now = int(time.time() * 1000)
        self._last_out = max(now, self._last_out + 1)   # strictly increasing, even within one ms
        nonce = os.urandom(12)
        return nonce + self._aead.encrypt(nonce, struct.pack(">Q", self._last_out) + line.encode("utf-8"), aad)

    def open(self, payload, aad):
        """The line, or None if it isn't genuine, is a replay, or is too far off in time."""
        if len(payload) < 12 + 16 + 8:
            return None
        try:
            plain = self._aead.decrypt(payload[:12], payload[12:], aad)
        except Exception:
            return None
        ts = struct.unpack(">Q", plain[:8])[0]
        if ts <= self._last_in or abs(ts - time.time() * 1000) > SKEW_MS:
            return None
        self._last_in = ts
        return plain[8:].decode("utf-8", "replace")


def new_identity():
    """A fresh (device id, key): sending them to the deck replaces the old pair."""
    return secrets.token_hex(8), secrets.token_hex(32)


class RemoteLink:
    """The relay end, with the same surface as DeckLink: start, stop, connected, send, port_name,
    info, battery. send() works whenever the relay is up; connected means the deck has been
    heard from lately."""

    def __init__(self, settings, on_line=None):
        self.settings = settings
        self.on_line = on_line
        self.port_name = "Internet"
        self.info = {}
        self.battery = None
        self.rtt_ms = None
        self.state = "off"         # off, connecting, waiting (relay up, no deck yet), connected, error
        self.problem = ""
        self._client = None
        self._crypto = None
        self._heard = 0.0
        self._lock = threading.Lock()
        self._stop = threading.Event()
        self._restart = threading.Event()
        self._thread = threading.Thread(target=self._run, name="remote", daemon=True)

    # ---- settings ----
    def config(self):
        g = self.settings.get
        return {"on": bool(g("remote_on")), "host": g("remote_host") or "", "port": int(g("remote_port") or 8883),
                "user": g("remote_user") or "", "password": unprotect(g("remote_pass")),
                "id": g("remote_id") or "", "key": unprotect(g("remote_key"))}

    def ready(self):
        c = self.config()
        return c["on"] and c["host"] and c["user"] and c["password"] and c["id"] and c["key"]

    def reconnect(self):
        """Settings changed: drop the relay connection and start again with the new ones."""
        self._restart.set()

    # ---- the DeckLink surface ----
    def start(self):
        self._thread.start()

    def stop(self):
        self._stop.set()
        self._restart.set()

    @property
    def connected(self):
        return self.state == "connected" and time.monotonic() - self._heard < LIVE_S

    def send(self, line):
        with self._lock:
            client, crypto, cid = self._client, self._crypto, self.config()["id"]
        if client is None or crypto is None or not client.is_connected():
            return False
        client.publish(f"sdv2/{cid}/p2d", crypto.seal(line.rstrip("\n"), b"p2d"), qos=0)
        return True

    # ---- relay connection ----
    def test(self, host, port, user, password):
        """Connect once with these details: (ok, message). Used by the window's Test button."""
        import paho.mqtt.client as mqtt
        result = {}
        done = threading.Event()
        c = self._make_client(f"sdv2-test-{secrets.token_hex(3)}", user, password)

        def on_connect(client, userdata, flags, reason, props):
            result["ok"], result["msg"] = (not reason.is_failure), str(reason)
            done.set()
        c.on_connect = on_connect
        try:
            c.connect_async(host, int(port), keepalive=30)
            c.loop_start()
            if not done.wait(12):
                result["ok"], result["msg"] = False, "no answer (check the address and port)"
        except Exception as e:
            result["ok"], result["msg"] = False, str(e)
        finally:
            try:
                c.loop_stop()
                c.disconnect()
            except Exception:
                pass
        return bool(result.get("ok")), "Relay answered" if result.get("ok") else f"Relay refused: {result.get('msg')}"

    @staticmethod
    def _make_client(client_id, user, password):
        import certifi
        import paho.mqtt.client as mqtt
        c = mqtt.Client(callback_api_version=mqtt.CallbackAPIVersion.VERSION2, client_id=client_id,
                        protocol=mqtt.MQTTv311)
        c.tls_set(ca_certs=certifi.where())
        c.username_pw_set(user, password)
        return c

    def _run(self):
        while not self._stop.is_set():
            self._restart.clear()
            if not self.ready():
                self.state = "off"
                self._restart.wait(5)
                continue
            cfg = self.config()
            try:
                self._session(cfg)
            except Exception as e:
                log.exception("relay")
                self.state, self.problem = "error", str(e)
            self._restart.wait(10)   # after a drop or an error, try again in a while

    def _session(self, cfg):
        crypto = Crypto(cfg["key"])
        c = self._make_client(f"sdv2-pc-{cfg['id']}", cfg["user"], cfg["password"])
        down, up = f"sdv2/{cfg['id']}/p2d", f"sdv2/{cfg['id']}/d2p"

        def on_connect(client, userdata, flags, reason, props):
            if reason.is_failure:
                self.state, self.problem = "error", f"relay refused: {reason}"
                log.warning("relay refused: %s", reason)
                return
            client.subscribe(up, qos=0)
            self.state, self.problem = "waiting", ""
            log.info("relay connected (%s)", cfg["host"])

        def on_disconnect(client, userdata, flags, reason, props):
            if self.state != "off":
                self.state = "connecting"

        def on_message(client, userdata, msg):
            line = crypto.open(msg.payload, b"d2p")
            if line is None:
                return              # not from our deck, or replayed: ignored without a word
            self._heard = time.monotonic()
            if self.state == "waiting":
                log.info("deck reached over the internet")
            self.state = "connected"
            self._handle(line)

        c.on_connect, c.on_disconnect, c.on_message = on_connect, on_disconnect, on_message
        with self._lock:
            self._client, self._crypto = c, crypto
        self.state = "connecting"
        c.connect_async(cfg["host"], cfg["port"], keepalive=30)
        c.loop_start()
        last_hello = last_ping = 0.0
        try:
            while not self._restart.wait(1.0):
                now = time.monotonic()
                if c.is_connected() and now - last_hello > HELLO_S:
                    last_hello = now
                    self.send("hi 1")
                if c.is_connected() and now - last_ping > PING_S:
                    last_ping = now
                    self.send(f"ping {int(time.time() * 1000)}")
                if self.state == "connected" and now - self._heard > LIVE_S:
                    self.state = "waiting"
                    log.info("deck not heard over the internet for %d s", LIVE_S)
        finally:
            with self._lock:
                self._client, self._crypto = None, None
            c.loop_stop()
            c.disconnect()
            self.state = "off" if not self.ready() else "connecting"

    def _handle(self, line):
        if not line.startswith("!"):
            return
        body = line[1:]
        parts = body.split()
        if parts and parts[0] == "pong" and len(parts) > 1:
            try:
                self.rtt_ms = max(0, int(time.time() * 1000) - int(parts[1]))
                self.send(f"rtt {self.rtt_ms}")
            except ValueError:
                pass
            return
        if parts and parts[0] == "deck":
            self.info = dict(p.split("=", 1) for p in parts[2:] if "=" in p)
            try:
                b = int(self.info.get("batt", "-1"))
                self.battery = None if b < 0 else b
            except ValueError:
                pass
        if self.on_line:
            try:
                self.on_line(body)
            except Exception:
                log.exception("handler failed for %r", body)


class LinkSwitch:
    """What the app talks to: the USB link when the deck is plugged in, else the relay."""

    def __init__(self, usb, remote):
        self.usb, self.remote = usb, remote

    def start(self):
        self.usb.start()
        self.remote.start()

    def stop(self):
        self.usb.stop()
        self.remote.stop()

    @property
    def via(self):
        return "usb" if self.usb.connected else "internet" if self.remote.connected else None

    @property
    def connected(self):
        return self.usb.connected or self.remote.connected

    def _active(self):
        return self.usb if self.usb.connected else self.remote

    def send(self, line):
        # A line break inside (a song title can have one) would end the line early on the deck
        line = line.rstrip("\r\n").replace("\r", " ").replace("\n", " ")
        return self.usb.send(line) if self.usb.connected else self.remote.send(line)

    @property
    def port_name(self):
        return self._active().port_name

    @property
    def info(self):
        return self._active().info

    @property
    def battery(self):
        return self._active().battery

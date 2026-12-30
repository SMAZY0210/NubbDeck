"""The app's settings, kept as JSON next to its log (%APPDATA%\\StreamdeckV2\\settings.json)."""
import copy
import json
import logging
import os
import threading

log = logging.getLogger("settings")

# Knob turn: "sysvol", "mic", "app" (with "app": the program, or "front"), "scroll", "zoom", "tracks"
# Knob press: "mute", "play", "default" (middle click on scroll, reset on zoom), "none"
DEFAULTS = {
    "knobs": [
        {"turn": "sysvol", "press": "mute", "app": None},
        {"turn": "scroll", "press": "default", "app": None},
        {"turn": "zoom", "press": "default", "app": None},
    ],
    "recent_apps": ["Discord.exe", "Spotify.exe", "chrome.exe", "opera.exe"],
    "gpu": "auto",               # "auto" (an NVIDIA card first), "busiest", or a GPU's name
    "stats_every": 1,            # seconds between updates to the deck
    "sound_volume": 0.8,
    "sound_device": None,        # an output's name, or None for the system's default
    "sound_device2": None,       # "Also play on": a second output (your headphones), or None for off
    "sound_volume2": 0.5,
    "media_source": "any",       # "any", or a program name ("Spotify.exe")
    "music_sounds": True,        # show the music on the deck's Sounds page
    "music_lock": True,          # a song line on the lock screen
    "music_cover": True,         # send album covers
    "start_hidden": True,        # start in the tray without opening the window
    "port": "auto",              # "auto", or a port name ("COM8")
    "cpu_temp": "off",
    # From anywhere: the MQTT relay (password and key kept encrypted for this Windows user)
    # Notifications on the deck: apps (by name -> on), downloads, calendar minutes (0 off), quiet rules
    "notify_on": True, "notify_apps": {}, "notify_downloads": True, "notify_cal_min": 10,
    "notify_quiet_game": True, "notify_quiet_night": False, "notify_appswitch": True,
    # Scheduled keys: the deck keeps the list (a copy here for the window); sched_last: what happened last
    "sched_keys": [], "sched_last": {},
    "reminders": [],             # the deck keeps these too; a copy for the window
    # Apps the recent / background app knobs never pick: lighting apps mirror what you hear
    "knob_skip_apps": ["SignalRgb.exe", "OpenRGB.exe", "iCUE.exe"],
    "remote_on": False, "remote_host": "", "remote_port": 8883, "remote_user": "", "remote_pass": "",
    "remote_id": "", "remote_key": "", "remote_sent": "",   # remote_sent: when the deck last got them           # "off", "ask" (each start) or "task" (a Windows task, asks once)
    "theme": "dark",             # "dark", "light" or "system"
    "logo": "deck",              # the app's logo: a shape and a colour (logo.py)
    "logo_colour": "cream",
}


class Settings:
    def __init__(self, folder):
        self.path = os.path.join(folder, "settings.json")
        self._lock = threading.Lock()
        self.data = copy.deepcopy(DEFAULTS)
        try:
            with open(self.path, encoding="utf-8") as f:
                saved = json.load(f)
            self.data.update(saved)   # everything saved, including keys DEFAULTS doesn't list (key sets)
        except FileNotFoundError:
            pass
        except Exception as e:
            log.warning("settings unreadable, using defaults: %s", e)
        knobs = self.data.get("knobs") or []
        self.data["knobs"] = [dict(DEFAULTS["knobs"][i], **(knobs[i] if i < len(knobs) else {})) for i in range(3)]

    def get(self, key):
        return self.data.get(key, DEFAULTS.get(key))

    def set(self, key, value):
        self.data[key] = value
        self.save()

    def save(self):
        with self._lock:
            tmp = self.path + ".tmp"
            with open(tmp, "w", encoding="utf-8") as f:
                json.dump(self.data, f, indent=1)
            os.replace(tmp, self.path)

    def knob(self, k):
        return self.data["knobs"][k]

    def set_knob(self, k, **changes):
        self.data["knobs"][k].update(changes)
        app = changes.get("app")
        if app and app != "front":
            recent = [a for a in self.data["recent_apps"] if a.lower() != app.lower()]
            self.data["recent_apps"] = ([app] + recent)[:8]
        self.save()

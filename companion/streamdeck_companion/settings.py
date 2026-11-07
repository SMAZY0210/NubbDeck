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
}


class Settings:
    def __init__(self, folder):
        self.path = os.path.join(folder, "settings.json")
        self._lock = threading.Lock()
        self.data = copy.deepcopy(DEFAULTS)
        try:
            with open(self.path, encoding="utf-8") as f:
                saved = json.load(f)
            self.data.update({k: v for k, v in saved.items() if k in DEFAULTS})
        except FileNotFoundError:
            pass
        except Exception as e:
            log.warning("settings unreadable, using defaults: %s", e)
        knobs = self.data.get("knobs") or []
        self.data["knobs"] = [dict(DEFAULTS["knobs"][i], **(knobs[i] if i < len(knobs) else {})) for i in range(3)]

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

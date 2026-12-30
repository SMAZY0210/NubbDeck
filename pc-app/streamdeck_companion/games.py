"""A game's frame rate for the deck's Monitor page.

The frame timing comes from Intel PresentMon, run by the CPU temperature helper (it needs
administrator rights; see present_frames.py). This adds what the helper doesn't know: the game's
proper name, the 1 minute average and the refresh rate of the screen it's on.
"""
import logging
from collections import deque

log = logging.getLogger("games")


class GameFrames:
    def __init__(self):
        self._history = deque(maxlen=60)   # one frame rate a second, for the 1 min average
        self._pid = None
        self._names = {}                   # pid -> the game's proper name

    def read(self, game):
        """`game`: the helper's report ({'pid', 'exe', 'path', 'fps', 'ft', 'low'}) or None.
        Returns {'name', 'fps', 'ft', 'low', 'avg', 'hz'} for the deck, or None."""
        if not game or not game.get("fps"):
            if self._pid is not None:
                log.info("game: none")
            self._pid = None
            self._history.clear()
            return None
        pid, fps = game["pid"], float(game["fps"])
        if pid != self._pid:
            self._history.clear()
            self._pid = pid
            log.info("game: %s (pid %s), %.0f fps", game.get("exe"), pid, fps)
        self._history.append(fps)
        return {
            "name": self._name(pid, game.get("path"), game.get("exe")),
            "fps": fps,
            "ft": game.get("ft"),
            "low": game.get("low"),
            "avg": sum(self._history) / len(self._history),
            "hz": self._refresh_hz(pid),
        }

    def _name(self, pid, path, exe):
        """The game's own name from its file ("Counter-Strike 2"), else the file name without .exe."""
        if pid in self._names:
            return self._names[pid]
        name = None
        if path:
            try:
                import win32api
                lang, page = win32api.GetFileVersionInfo(path, "\\VarFileInfo\\Translation")[0]
                for field in ("FileDescription", "ProductName"):
                    v = win32api.GetFileVersionInfo(path, f"\\StringFileInfo\\{lang:04x}{page:04x}\\{field}")
                    if v and v.strip() and len(v.strip()) <= 40:
                        name = v.strip()
                        break
            except Exception:
                pass
        if not name:
            name = (exe or "Game").rsplit("\\", 1)[-1]
            if name.lower().endswith(".exe"):
                name = name[:-4]
        self._names = {pid: name}          # only the current game is kept
        return name

    @staticmethod
    def _refresh_hz(pid):
        """The refresh rate of the screen the game's window is on, else the main screen's."""
        try:
            import win32api
            import win32con
            import win32gui
            import win32process
            hwnd = win32gui.GetForegroundWindow()
            device = None
            if pid and hwnd and win32process.GetWindowThreadProcessId(hwnd)[1] == pid:
                device = win32api.GetMonitorInfo(win32api.MonitorFromWindow(hwnd, win32con.MONITOR_DEFAULTTONEAREST))["Device"]
            return int(win32api.EnumDisplaySettings(device, win32con.ENUM_CURRENT_SETTINGS).DisplayFrequency) or None
        except Exception:
            return None

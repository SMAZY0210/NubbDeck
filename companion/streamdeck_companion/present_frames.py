"""Frame timing for the game in front, from Intel PresentMon. Runs inside the CPU temperature
helper, because PresentMon's Windows event trace needs administrator rights.

PresentMon reads Windows' own record of every frame an app presents (ETW), so nothing is
injected into the game and anti-cheat doesn't mind. It comes with RivaTuner Statistics Server
(Plugins\\Client\\PresentMonDataProvider). It writes one CSV line per frame to its output; this
keeps the last frames of each process and reports, once a second, on the process in front.
"""
import csv
import glob
import logging
import os
import subprocess
import threading
import time
from collections import deque

log = logging.getLogger("cpu-helper")
SESSION = "StreamdeckV2"
NO_WINDOW = 0x08000000
KEEP = 1024                    # frames kept per process (the 1% low is taken over these)
LIVE_S = 2.0                   # a process with no frame for this long isn't drawing
# Apps that draw all the time but aren't games: never picked unless they're the window in front
NOT_GAMES = {"dwm.exe", "explorer.exe", "searchhost.exe", "startmenuexperiencehost.exe", "textinputhost.exe",
             "shellexperiencehost.exe", "applicationframehost.exe", "opera.exe", "chrome.exe", "msedge.exe",
             "firefox.exe", "brave.exe", "discord.exe", "steamwebhelper.exe", "claude.exe", "code.exe",
             "msedgewebview2.exe", "streamdeckv2.exe", "pythonw.exe", "python.exe", "signalrgb.exe", "parsecd.exe",
             "overwolf.exe", "nvcontainer.exe", "rtss.exe", "msiafterburner.exe", "presentmon.exe"}


def find_presentmon():
    """The newest PresentMon 2.x that came with RivaTuner (the plain build, not the DLSS4 one)."""
    roots = [os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"), os.environ.get("ProgramFiles", r"C:\Program Files")]
    found = []
    for root in roots:
        found += glob.glob(os.path.join(root, "RivaTuner Statistics Server", "Plugins", "Client",
                                        "PresentMonDataProvider", "PresentMon-*-x64.exe"))
    plain = [f for f in found if "DLSS" not in os.path.basename(f).upper()]
    return max(plain or found, default=None)


class _Proc:
    def __init__(self, exe):
        self.exe = exe
        self.times = deque(maxlen=KEEP)   # ms between presents, newest last
        self.count = 0                    # frames since the last report
        self.last = 0.0                   # time.monotonic() of the last frame


class PresentFrames:
    def __init__(self):
        self._procs = {}
        self._lock = threading.Lock()
        self._p = None
        self._last_report = time.monotonic()
        self.problem = None

    def start(self):
        exe = find_presentmon()
        if not exe:
            self.problem = "PresentMon not found (it comes with RivaTuner)"
            log.info(self.problem)
            return
        args = [exe, "--output_stdout", "--no_console_stats", "--v1_metrics", "--session_name", SESSION,
                "--stop_existing_session", "--no_track_input", "--no_track_gpu", "--no_track_display",
                "--exclude", "dwm.exe"]
        try:
            self._p = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL,
                                       creationflags=NO_WINDOW, text=True, encoding="utf-8", errors="replace", bufsize=1)
        except OSError as e:
            self.problem = f"PresentMon didn't start ({e})"
            log.info(self.problem)
            return
        log.info("PresentMon started: %s", os.path.basename(exe))
        threading.Thread(target=self._read, name="presentmon", daemon=True).start()

    def stop(self):
        if self._p and self._p.poll() is None:
            self._p.terminate()
            try:
                self._p.wait(3)
            except subprocess.TimeoutExpired:
                self._p.kill()
        # End the trace session too, in case PresentMon left it running
        exe = find_presentmon()
        if exe:
            subprocess.run([exe, "--terminate_existing_session", "--session_name", SESSION],
                           creationflags=NO_WINDOW, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=10)

    def _read(self):
        rows = csv.reader(self._p.stdout)
        head = next(rows, None)
        if not head:
            self.problem = "PresentMon stopped at once (administrator rights?)"
            log.info(self.problem)
            return
        col = {name: i for i, name in enumerate(head)}
        ia, ip, ib = col.get("Application"), col.get("ProcessID"), col.get("msBetweenPresents")
        if None in (ia, ip, ib):
            self.problem = f"PresentMon's columns weren't as expected: {head[:12]}"
            log.info(self.problem)
            return
        for r in rows:
            try:
                pid, ms = int(r[ip]), float(r[ib])
            except (ValueError, IndexError):
                continue
            if ms <= 0:
                continue
            with self._lock:
                p = self._procs.get(pid)
                if p is None:
                    p = self._procs[pid] = _Proc(r[ia])
                p.times.append(ms)
                p.count += 1
                p.last = time.monotonic()
        self.problem = "PresentMon stopped"
        log.info(self.problem)

    def report(self):
        """{'pid', 'exe', 'path', 'fps', 'ft', 'low'} for the game in front, or None. Call once a second."""
        now = time.monotonic()
        span, self._last_report = now - self._last_report, now
        front = _front_pid()
        with self._lock:
            for pid in [k for k, p in self._procs.items() if now - p.last > 30]:
                del self._procs[pid]   # gone for half a minute: forget it
            live = {k: p for k, p in self._procs.items() if now - p.last < LIVE_S}
            if now - getattr(self, "_logged", 0) > 60:   # what's drawing, once a minute (for the helper log)
                self._logged = now
                busy = sorted(live.items(), key=lambda kp: -kp[1].count)[:4]
                log.info("drawing: %s; in front: pid %s", ", ".join(f"{p.exe} {p.count / span:.0f} fps" for _, p in busy) or "nothing", front)
            pick = live.get(front)
            if pick is not None and pick.exe.lower() in NOT_GAMES:
                pick = None            # a browser or the desktop in front isn't a game
            sticky = getattr(self, "_game_pid", None)
            if pick is None and sticky in live:
                # The game picked before is still drawing (Alt+Tab, a second screen): keep showing it,
                # at whatever rate it runs behind other windows, until it closes or another game is in front
                front, pick = sticky, live[sticky]
            if pick is None:           # else the busiest app drawing that looks like a game
                games = [(k, p) for k, p in live.items() if p.exe.lower() not in NOT_GAMES and p.count >= 20 * span]
                if games:
                    front, pick = max(games, key=lambda kp: kp[1].count)
            if pick is None:
                for p in self._procs.values():
                    p.count = 0
                self._game_pid = None
                return None
            self._game_pid = front
            fps = pick.count / span if span > 0 else None
            recent = list(pick.times)
            for p in self._procs.values():
                p.count = 0
        ft = sum(recent[-max(1, int(fps or 1)):]) / len(recent[-max(1, int(fps or 1)):])
        low = None
        if len(recent) >= 100:
            slowest = sorted(recent)[int(len(recent) * 0.99):]
            low = 1000.0 / (sum(slowest) / len(slowest))
        return {"pid": front, "exe": pick.exe, "path": _exe_path(front), "fps": round(fps, 1) if fps else None,
                "ft": round(ft, 2), "low": round(low, 1) if low else None}


def _front_pid():
    try:
        import win32gui
        import win32process
        return win32process.GetWindowThreadProcessId(win32gui.GetForegroundWindow())[1]
    except Exception:
        return None


def _exe_path(pid):
    try:
        import psutil
        return psutil.Process(pid).exe()
    except Exception:
        return None

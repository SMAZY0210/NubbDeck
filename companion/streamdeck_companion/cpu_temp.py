"""CPU temperature, from the helper that runs with administrator rights (cpu_temp_helper.py).

Setting "cpu_temp": "off", "ask" (Windows asks each time the app starts) or "task" (a Windows
task starts the helper with administrator rights, so it asks only once, when the task is made).
The helper needs the PawnIO driver; the window offers to install it.
"""
import json
import logging
import os
import platform
import subprocess
import sys
import tempfile
import threading
import time

log = logging.getLogger("cputemp")
IS_WINDOWS = platform.system() == "Windows"
TASK = "NubbDeck CPU temperature"
OLD_TASK = "StreamdeckV2 CPU temperature"   # made before the app's new name; it still works
PIPE = r"\\.\pipe\NubbDeck.cputemp"
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))       # companion/
HELPER = os.path.join(ROOT, "cpu_helper.pyw")
ERROR_CANCELLED = 1223          # the person said no to Windows' permission window
NO_WINDOW = 0x08000000


def pythonw():
    exe = sys.executable
    if exe.lower().endswith("python.exe"):
        exe = exe[:-10] + "pythonw.exe"
    return exe


def helper_command():
    """(program, its arguments, its folder) for the helper. The built .exe runs itself (run.pyw)."""
    if getattr(sys, "frozen", False):
        return sys.executable, "--cpu-helper", os.path.dirname(sys.executable)
    return pythonw(), f'"{HELPER}"', ROOT


def driver_installed():
    if not IS_WINDOWS:
        return False
    import winreg
    try:
        winreg.CloseKey(winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"SYSTEM\CurrentControlSet\Services\PawnIO"))
        return True
    except OSError:
        return False


def run_elevated(exe, params, wait=False):
    """Run with administrator rights; Windows asks first. Returns the exit code (when waiting),
    0 when started, or "declined"."""
    import pywintypes
    import win32con
    import win32event
    import win32process
    from win32com.shell import shell, shellcon
    try:
        info = shell.ShellExecuteEx(fMask=shellcon.SEE_MASK_NOCLOSEPROCESS, lpVerb="runas", lpFile=exe,
                                    lpParameters=params, nShow=win32con.SW_HIDE)
    except pywintypes.error as e:
        if e.winerror == ERROR_CANCELLED:
            return "declined"
        raise
    if not wait:
        return 0
    h = info["hProcess"]
    win32event.WaitForSingleObject(h, 60_000)
    return win32process.GetExitCodeProcess(h)


def task_name():
    """The helper's Windows task, by its new or its old name; None if there isn't one."""
    if IS_WINDOWS:
        for name in (TASK, OLD_TASK):
            if subprocess.run(["schtasks", "/query", "/tn", name], capture_output=True, creationflags=NO_WINDOW).returncode == 0:
                return name
    return None


def task_exists():
    return task_name() is not None


def task_xml():
    """A task with no trigger (the app starts it), administrator rights, no time limit, and
    allowed on battery."""
    import win32api
    import win32con
    user = win32api.GetUserNameEx(win32con.NameSamCompatible)
    exe, params, folder = helper_command()
    esc = lambda s: s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace('"', "&quot;")
    return f"""<?xml version="1.0" encoding="UTF-16"?>
<Task version="1.2" xmlns="http://schemas.microsoft.com/windows/2004/02/mit/task">
  <RegistrationInfo><Description>Reads the CPU temperature for the NubbDeck companion app.</Description></RegistrationInfo>
  <Principals><Principal id="Author"><UserId>{esc(user)}</UserId><LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal></Principals>
  <Settings>
    <MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy>
    <DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries>
    <StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>
    <ExecutionTimeLimit>PT0S</ExecutionTimeLimit>
    <AllowHardTerminate>true</AllowHardTerminate>
    <StartWhenAvailable>false</StartWhenAvailable>
    <Enabled>true</Enabled>
  </Settings>
  <Actions Context="Author"><Exec><Command>{esc(exe)}</Command><Arguments>{esc(params)}</Arguments><WorkingDirectory>{esc(folder)}</WorkingDirectory></Exec></Actions>
</Task>
"""


class CpuTemp:
    def __init__(self, settings, data_dir):
        self.settings = settings
        self.data_dir = data_dir
        self.state = "off"        # off, no_driver, asking, starting, reading, no_value, declined, stopped, unsupported
        self.reason = ""
        self.temp = None
        self.watts = None
        self.game_report = None   # the game in front's frame timing (PresentMon, in the helper)
        self.frames_problem = None
        self._game_at = 0.0
        self.sensor = None
        self.cpu = None
        self._at = 0.0
        self._lock = threading.Lock()
        self._pipe = None
        self._gen = 0             # each start gets a number; a stale helper can't overwrite a newer one

    # ---- what the rest of the app reads ----
    def value(self):
        """Degrees, or None when there's no fresh reading."""
        if self.state == "reading" and time.monotonic() - self._at < 5:
            return self.temp
        return None

    def game(self):
        """The helper's latest frame timing for the game in front, or None (stale after 3 s)."""
        if self.game_report and time.monotonic() - self._game_at < 3:
            return self.game_report
        return None

    def power(self):
        """Package watts, or None (same freshness as value())."""
        return self.watts if self.value() is not None else None

    def info(self):
        return {"state": self.state, "reason": self.reason, "temp": self.value(), "sensor": self.sensor, "cpu": self.cpu,
                "mode": self.settings.get("cpu_temp"), "driver": driver_installed(), "task": task_exists(),
                "windows": IS_WINDOWS}

    # ---- starting and stopping ----
    def start_at_launch(self):
        if not IS_WINDOWS:
            self.state = "unsupported"
            return
        if self.settings.get("cpu_temp") in ("ask", "task"):
            threading.Thread(target=self.start, name="cputemp-start", daemon=True).start()

    def allow(self, remember):
        """The Allow button: start the helper; with `remember`, through a task (one prompt now,
        none later)."""
        if not IS_WINDOWS:
            return
        if remember and not task_exists():
            if not self._make_task():
                return
        self.settings.set("cpu_temp", "task" if remember else "ask")
        self.start()

    def ask_every_time(self):
        """Drop the task; the helper keeps running until the app quits."""
        if task_exists():
            r = run_elevated("schtasks", f'/delete /tn "{task_name()}" /f', wait=True)
            if r == "declined":
                self.reason = "Windows' permission window was closed, so the task is still there."
                return
        self.settings.set("cpu_temp", "ask")
        self.reason = ""

    def turn_off(self):
        self.settings.set("cpu_temp", "off")
        self._close()
        self.state = "off"
        self.reason = ""
        if task_exists():
            r = run_elevated("schtasks", f'/delete /tn "{task_name()}" /f', wait=True)
            if r == "declined":
                self.reason = "Turned off. The Windows task is still there; Windows' permission window was closed."

    def install_driver(self):
        """PawnIO, from winget, in a console window the person can see and answer."""
        try:
            subprocess.Popen(["cmd", "/c", "winget install --id namazso.PawnIO -e & echo. & pause"],
                             creationflags=subprocess.CREATE_NEW_CONSOLE)
            return True
        except OSError:
            import webbrowser
            webbrowser.open("https://pawnio.eu")
            return False

    def start(self):
        if not driver_installed():
            self.state = "no_driver"
            self.reason = ""
            return
        with self._lock:
            self._close()
            self._gen += 1
            gen = self._gen
            try:
                pipe = make_pipe()
            except Exception as e:
                log.exception("pipe")
                self._fail("stopped", f"Couldn't open the link for the helper ({e}).")
                return
            self._pipe = pipe
        threading.Thread(target=self._serve, args=(pipe, gen), name="cputemp", daemon=True).start()
        mode = self.settings.get("cpu_temp")
        if mode == "task" and task_exists():
            self.state = "starting"
            r = subprocess.run(["schtasks", "/run", "/tn", task_name() or TASK], capture_output=True, text=True, creationflags=NO_WINDOW)
            if r.returncode != 0:
                log.warning("task didn't start: %s", (r.stderr or r.stdout).strip())
                self._close()
                self._fail("stopped", "The Windows task didn't start. Allow it again to remake it.")
                return
        else:
            self.state = "asking"
            r = run_elevated(*helper_command()[:2])
            if r == "declined":
                self._close()
                self._fail("declined", "")
                return
            self.state = "starting"

    def stop(self):
        self._close()

    # ---- the link with the helper ----
    def _make_task(self):
        path = os.path.join(tempfile.gettempdir(), "nubbdeck_cpu_task.xml")
        with open(path, "w", encoding="utf-16") as f:
            f.write(task_xml())
        self.state = "asking"
        try:
            r = run_elevated("schtasks", f'/create /tn "{TASK}" /xml "{path}" /f', wait=True)
        finally:
            try:
                os.remove(path)
            except OSError:
                pass
        if r == "declined":
            self._fail("declined", "")
            return False
        if r != 0:
            self._fail("stopped", f"Windows couldn't make the task (error {r}).")
            return False
        log.info("task made")
        return True

    def _fail(self, state, reason):
        self.state = state
        self.reason = reason
        log.info("cpu temperature: %s %s", state, reason)

    def _close(self):
        pipe, self._pipe = self._pipe, None
        if pipe is not None:
            unblock(pipe)

    def _serve(self, pipe, gen):
        import pywintypes
        import win32file
        import win32pipe
        # No helper within 40 s: knock on the pipe ourselves, so the wait ends
        timer = threading.Timer(40, lambda: self._pipe is pipe and unblock(pipe))
        timer.daemon = True
        timer.start()
        try:
            try:
                win32pipe.ConnectNamedPipe(pipe.handle, None)
            except pywintypes.error as e:
                if e.winerror != 535:      # ERROR_PIPE_CONNECTED: it was quicker than us
                    raise
            timer.cancel()
            buf = b""
            hello = None
            while gen == self._gen and not pipe.closed:
                _, data = win32file.ReadFile(pipe.handle, 4096)
                buf += data
                while b"\n" in buf:
                    line, buf = buf.split(b"\n", 1)
                    msg = json.loads(line.decode("utf-8"))
                    if msg.get("bye"):          # our own knock (unblock): the wait is over
                        raise ValueError("closed")
                    if hello is None:
                        hello = msg
                        if msg.get("hello") != "cputemp":
                            self._fail("stopped", "Something else answered instead of the helper.")
                            return
                        log.info("helper connected (administrator: %s)", msg.get("admin"))
                        continue
                    if gen != self._gen:
                        return
                    self._take(msg)
        except (pywintypes.error, ValueError):
            pass
        finally:
            timer.cancel()
            pipe.close()
        if gen == self._gen and self.settings.get("cpu_temp") != "off":
            self._fail("stopped", "The helper stopped." if hello else "The helper didn't start.")

    def _take(self, msg):
        if "error" in msg:
            self._fail("stopped", msg["error"])
            return
        self.cpu = msg.get("cpu") or self.cpu
        if "game" in msg:
            self.game_report = msg.get("game")
            self._game_at = time.monotonic()
            if msg.get("frames_problem") != self.frames_problem:
                self.frames_problem = msg.get("frames_problem")
                if self.frames_problem:
                    log.info("game frame rate: %s", self.frames_problem)
        self.sensor = msg.get("sensor")
        if msg.get("temp") is None:
            self.state = "no_value"
            self.reason = "The helper runs, but the sensor reads nothing. Is the PawnIO driver installed?"
            return
        self.temp = msg["temp"]
        self.watts = msg.get("watts")
        self._at = time.monotonic()
        if self.state != "reading":
            log.info("reading %s: %.1f°C (%s)", self.cpu, self.temp, self.sensor)
        self.state = "reading"
        self.reason = ""


class Pipe:
    def __init__(self, handle):
        self.handle = handle
        self.closed = False

    def close(self):
        if not self.closed:
            self.closed = True
            try:
                self.handle.Close()
            except Exception:
                pass


def make_pipe():
    """The helper connects here. A named pipe, not a file or a port: an app started from inside
    a packaged app (MSIX) has its AppData writes redirected, and the helper wouldn't see them."""
    import win32pipe
    h = win32pipe.CreateNamedPipe(PIPE, win32pipe.PIPE_ACCESS_INBOUND,
                                  win32pipe.PIPE_TYPE_BYTE | win32pipe.PIPE_READMODE_BYTE | win32pipe.PIPE_WAIT,
                                  1, 0, 65536, 0, None)
    return Pipe(h)


def unblock(pipe):
    """End a wait or a read on our end: connect and leave, then close."""
    import win32file
    try:
        h = win32file.CreateFile(PIPE, win32file.GENERIC_WRITE, 0, None, win32file.OPEN_EXISTING, 0, None)
        win32file.WriteFile(h, b'{"bye": 1}\n')
        h.Close()
    except Exception:
        pass
    pipe.close()

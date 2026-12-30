r"""The CPU temperature helper. Runs with administrator rights (Windows asks first) and does one
thing: reads the CPU's temperature sensor with LibreHardwareMonitor (through the PawnIO driver)
and passes it to the companion app through its named pipe (\\.\pipe\StreamdeckV2.cputemp), once
a second. It quits when the app goes away.
"""
import glob
import json
import logging
import os
import platform
import sys
import time

APP_DIR = os.path.join(os.environ.get("APPDATA", os.path.expanduser("~")), "StreamdeckV2")
VENDOR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "vendor", "lhm")
log = logging.getLogger("cpu-helper")

PIPE = r"\\.\pipe\StreamdeckV2.cputemp"
# Best first: Intel's package sensor, AMD's control temperature, then single-die names
PREFERRED = ("CPU Package", "Core (Tctl/Tdie)", "Tdie", "Tctl", "Package")
POWER = ("Package", "CPU Package")      # the whole chip's power, in watts


def open_sensors():
    from pythonnet import load
    load("coreclr", runtime_config=os.path.join(VENDOR, "runtimeconfig.json"))
    import clr
    arch = "arm64" if platform.machine().lower() in ("arm64", "aarch64") else "x64"
    sys.path.insert(0, VENDOR)
    clr.AddReference(os.path.join(VENDOR, arch, "LibreHardwareMonitorLib.dll"))
    from LibreHardwareMonitor.Hardware import Computer, HardwareType, SensorType
    c = Computer()
    c.IsCpuEnabled = True
    c.Open()
    cpus = [h for h in c.Hardware if h.HardwareType == HardwareType.Cpu]
    return c, cpus, SensorType


def power(cpus, SensorType):
    """The CPU's package power in watts, or None (read after read() has updated the sensors)."""
    for hw in cpus:
        watts = [s for s in hw.Sensors if s.SensorType == SensorType.Power and s.Value is not None and float(s.Value) > 0]
        for name in POWER:
            hit = next((s for s in watts if s.Name == name), None)
            if hit:
                return float(hit.Value)
    return None


def read(cpus, SensorType):
    """(degrees or None, sensor name, cpu name)"""
    best = None
    for hw in cpus:
        hw.Update()
        temps = [s for s in hw.Sensors if s.SensorType == SensorType.Temperature and s.Value is not None and float(s.Value) > 0]
        for name in PREFERRED:
            hit = next((s for s in temps if s.Name == name), None)
            if hit:
                return float(hit.Value), hit.Name, hw.Name
        cores = [s for s in temps if s.Name.startswith("Core") or s.Name.startswith("CCD")]
        if cores:
            top = max(cores, key=lambda s: float(s.Value))
            best = (float(top.Value), top.Name, hw.Name)
    return best or (None, None, cpus[0].Name if cpus else None)


def main():
    os.makedirs(APP_DIR, exist_ok=True)
    logging.basicConfig(filename=os.path.join(APP_DIR, "cpu_helper.log"), level=logging.INFO,
                        format="%(asctime)s %(levelname)s %(message)s")
    import pywintypes
    import win32file
    pipe = None
    for _ in range(40):           # the app may still be opening its end
        try:
            pipe = win32file.CreateFile(PIPE, win32file.GENERIC_WRITE, 0, None, win32file.OPEN_EXISTING, 0, None)
            break
        except pywintypes.error:
            time.sleep(0.25)
    if pipe is None:
        log.error("the app isn't waiting for the helper")
        return 3

    def send(msg):
        try:
            win32file.WriteFile(pipe, (json.dumps(msg) + "\n").encode("utf-8"))
        except pywintypes.error as e:
            raise OSError(str(e))

    send({"hello": "cputemp", "admin": is_admin()})
    try:
        computer, cpus, SensorType = open_sensors()
    except Exception as e:
        log.exception("sensor library failed")
        runtimes = os.path.join(os.environ.get("ProgramFiles", r"C:\Program Files"), "dotnet", "shared", "Microsoft.NETCore.App")
        if not glob.glob(os.path.join(runtimes, "10.*")):
            send({"error": "this needs Microsoft's .NET 10 Runtime (free, from dotnet.microsoft.com/download)"})
        else:
            send({"error": f"library: {e}"})
        return 4
    log.info("reading %s", ", ".join(h.Name for h in cpus))
    # The game in front's frame timing, from PresentMon (it needs these administrator rights too)
    from .present_frames import PresentFrames
    frames = PresentFrames()
    frames.start()
    try:
        while True:
            temp, sensor, cpu = read(cpus, SensorType)
            w = power(cpus, SensorType)
            try:
                game = frames.report()
            except Exception:
                log.exception("frame report")
                game = None
            send({"temp": None if temp is None else round(temp, 1), "sensor": sensor, "cpu": cpu,
                  "watts": None if w is None else round(w, 1), "game": game, "frames_problem": frames.problem})
            time.sleep(1.0)
    except OSError:
        log.info("the app closed the link; quitting")
    finally:
        computer.Close()
        frames.stop()
    return 0


def is_admin():
    try:
        import ctypes
        return bool(ctypes.windll.shell32.IsUserAnAdmin())
    except Exception:
        return False


if __name__ == "__main__":
    sys.exit(main())

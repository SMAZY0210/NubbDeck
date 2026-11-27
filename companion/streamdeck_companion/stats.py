"""PC stats for the deck: CPU, GPU, RAM and network.

GPU, by source:
- NVIDIA: NVIDIA's driver library (NVML): load, temperature, clock, power, name.
- Any GPU on Windows 10/11 (AMD, Intel, Snapdragon/Adreno, others): Windows' "GPU Engine"
  performance counters give the load; names come from the display adapters list.
- macOS (Apple M-series): to come (IOKit's accelerator statistics).
CPU temperature needs an administrator helper on Windows; until then it's reported as unknown.
"""
import logging
import platform
import time

import psutil

log = logging.getLogger("stats")
IS_WINDOWS = platform.system() == "Windows"


class Gpu:
    """One GPU and the latest numbers we have for it (None = not available)."""

    def __init__(self, name, source):
        self.name = name
        self.source = source      # "nvml" or "windows"
        self.load = None
        self.temp = None
        self.mhz = None
        self.watts = None
        self.vram_used = None    # GB
        self.vram_total = None   # GB


class NvidiaGpus:
    def __init__(self):
        self.gpus = []
        self._handles = []
        try:
            import pynvml
            pynvml.nvmlInit()
            self._nv = pynvml
            for i in range(pynvml.nvmlDeviceGetCount()):
                h = pynvml.nvmlDeviceGetHandleByIndex(i)
                name = pynvml.nvmlDeviceGetName(h)
                if isinstance(name, bytes):
                    name = name.decode()
                self._handles.append(h)
                self.gpus.append(Gpu(name, "nvml"))
            log.info("NVIDIA GPUs: %s", [g.name for g in self.gpus])
        except Exception as e:   # no NVIDIA driver, or no NVIDIA card
            log.info("no NVIDIA GPU (%s)", e)
            self._nv = None

    def update(self):
        nv = self._nv
        for g, h in zip(self.gpus, self._handles):
            def read(fn):
                try:
                    return fn()
                except Exception:
                    return None
            u = read(lambda: nv.nvmlDeviceGetUtilizationRates(h))
            g.load = u.gpu if u is not None else None
            g.temp = read(lambda: nv.nvmlDeviceGetTemperature(h, nv.NVML_TEMPERATURE_GPU))
            g.mhz = read(lambda: nv.nvmlDeviceGetClockInfo(h, nv.NVML_CLOCK_GRAPHICS))
            mw = read(lambda: nv.nvmlDeviceGetPowerUsage(h))
            g.watts = mw / 1000.0 if mw is not None else None
            m = read(lambda: nv.nvmlDeviceGetMemoryInfo(h))
            if m is not None:
                g.vram_used, g.vram_total = m.used / 1024 ** 3, m.total / 1024 ** 3


class WindowsGpuLoad:
    """GPU load for every adapter from Windows' GPU Engine counters (any maker)."""

    PATH = r"\GPU Engine(*)\Utilization Percentage"
    MEM_PATH = r"\GPU Adapter Memory(*)\Dedicated Usage"

    def __init__(self):
        self.ok = False
        self.load_by_adapter = {}
        self.vram_by_adapter = {}   # GB in use
        try:
            import win32pdh
            self._pdh = win32pdh
            self._query = win32pdh.OpenQuery()
            self._counters = {}
            self._refresh_instances()
            win32pdh.CollectQueryData(self._query)
            self.ok = True
        except Exception as e:
            log.info("Windows GPU counters unavailable (%s)", e)

    def _refresh_instances(self):
        # Engine instances come and go with processes, so they are listed again now and then
        pdh = self._pdh
        for c in self._counters.values():
            try:
                pdh.RemoveCounter(c)
            except Exception:
                pass
        self._counters = {}
        for path in pdh.ExpandCounterPath(self.PATH):
            try:
                self._counters[path] = pdh.AddCounter(self._query, path)
            except Exception:
                pass
        try:
            for path in pdh.ExpandCounterPath(self.MEM_PATH):
                self._counters[path] = pdh.AddCounter(self._query, path)
        except Exception:
            pass
        self._listed_at = time.monotonic()

    def update(self):
        if not self.ok:
            return
        pdh = self._pdh
        if time.monotonic() - self._listed_at > 15:
            self._refresh_instances()
            pdh.CollectQueryData(self._query)
            time.sleep(0.05)
        try:
            pdh.CollectQueryData(self._query)
        except Exception:
            return
        engines, vram = {}, {}   # (adapter, engine) -> % summed over processes
        for path, c in self._counters.items():
            try:
                _, v = pdh.GetFormattedCounterValue(c, pdh.PDH_FMT_DOUBLE)
            except Exception:
                continue
            # "...luid_0x00000000_0x0000D1A3_phys_0_eng_0_engtype_3D)..." -> adapter "0x0000D1A3"
            luid = path.split("luid_")[1].split("_phys")[0] if "luid_" in path else "?"
            if "Adapter Memory" in path:
                vram[luid] = vram.get(luid, 0.0) + v / 1024 ** 3
            else:
                eng = path.split("_phys_")[1].split(")")[0] if "_phys_" in path else "?"   # "0_eng_0_engtype_3D"
                engines[(luid, eng)] = engines.get((luid, eng), 0.0) + v
        # Task Manager's GPU figure: the busiest engine (3D, copy, video decode...), not their sum
        totals = {}
        for (luid, _), v in engines.items():
            totals[luid] = max(totals.get(luid, 0.0), v)
        self.load_by_adapter = {k: min(100.0, v) for k, v in totals.items()}
        self.vram_by_adapter = vram


def cpu_name():
    try:
        if IS_WINDOWS:
            import winreg
            k = winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"HARDWARE\DESCRIPTION\System\CentralProcessor\0")
            return winreg.QueryValueEx(k, "ProcessorNameString")[0].strip()
        import subprocess
        return subprocess.run(["sysctl", "-n", "machdep.cpu.brand_string"], capture_output=True, text=True).stdout.strip()
    except Exception:
        return platform.processor() or "CPU"


def short_name(name):
    """'AMD Ryzen 7 7700 8-Core Processor' -> 'Ryzen 7 7700'; 'NVIDIA GeForce RTX 3060' -> 'RTX 3060'."""
    import re
    n = re.sub(r"\((R|TM|tm|r)\)", "", name or "")
    n = n.split(" - ")[0]                                  # Snapdragon: "Snapdragon X Elite - X1E78100 - ..."
    n = re.sub(r"\bCPU\b.*$", "", n)                       # Intel: "... CPU @ 3.60GHz"
    n = re.sub(r"\bGPU\b.*$", "", n)
    n = re.sub(r"\s+\d+-Core Processor\s*$", "", n)        # AMD: "... 8-Core Processor"
    n = re.sub(r"\s+Processor\s*$", "", n)
    n = re.sub(r"^\d+th Gen\s+", "", n)                     # "12th Gen Intel Core i5-12400F"
    for prefix in ("NVIDIA GeForce ", "NVIDIA ", "AMD Radeon ", "AMD ", "Intel ", "Qualcomm ", "Apple "):
        if n.startswith(prefix):
            n = n[len(prefix):]
            break
    return " ".join(n.split())[:22] or (name or "")[:22]


def windows_adapter_names():
    try:
        import win32com.client
        wmi = win32com.client.GetObject("winmgmts:")
        names = [v.Name for v in wmi.InstancesOf("Win32_VideoController")]
        return [n for n in names if "Virtual" not in n and "Basic Display" not in n]
    except Exception:
        return []


class StatsReader:
    def __init__(self):
        psutil.cpu_percent(None)
        self._net = psutil.net_io_counters()
        self._net_t = time.monotonic()
        self.nvidia = NvidiaGpus()
        self.winload = WindowsGpuLoad() if IS_WINDOWS else None
        self.choice = "auto"   # settings "gpu": "auto", "busiest" or a GPU's name
        self.gpus = self._list_gpus()
        self.cpu_freq_counter = self._cpu_perf_counter()

    def _list_gpus(self):
        """Every GPU: NVIDIA's through NVML, the rest (and any NVML misses) through Windows."""
        gpus = list(self.nvidia.gpus)
        if not IS_WINDOWS:
            return gpus
        try:
            from .dxgi import adapters
            found = adapters()
        except Exception:
            found = []
        if self.winload:
            self.winload.update()
        seen = {g.name for g in gpus}
        # The same card can be listed twice (a remote-desktop display, say): keep the one with counters
        counted = set(self.winload.load_by_adapter) if self.winload else set()
        found.sort(key=lambda a: a["luid"] not in counted)
        for a in found:
            if a["name"] in seen:
                for g in gpus:
                    if g.name == a["name"] and not hasattr(g, "luid"):
                        g.luid = a["luid"]
                continue
            seen.add(a["name"])
            g = Gpu(a["name"], "windows")
            g.luid = a["luid"]
            g.vram_total = a["vram_gb"] or None
            gpus.append(g)
        if not gpus:
            for n in windows_adapter_names():
                gpus.append(Gpu(n, "windows"))
        log.info("GPUs: %s", [(g.name, g.source) for g in gpus])
        return gpus

    def _update_gpus(self):
        self.nvidia.update()
        if self.winload:
            self.winload.update()
            for g in self.gpus:
                luid = getattr(g, "luid", None)
                if not luid:
                    continue
                if luid in self.winload.load_by_adapter or g.source == "windows":
                    g.load = self.winload.load_by_adapter.get(luid, 0.0)
                if g.source == "windows":
                    g.vram_used = self.winload.vram_by_adapter.get(luid)

    def gpu(self):
        """The GPU shown on the deck, as chosen in Stats (by default an NVIDIA card first)."""
        self._update_gpus()
        if not self.gpus:
            return Gpu("GPU", "windows")
        if self.choice == "busiest":
            return max(self.gpus, key=lambda g: g.load or 0)
        for g in self.gpus:
            if g.name == self.choice:
                return g
        return self.gpus[0]

    def _cpu_perf_counter(self):
        # psutil's cpu_freq() on Windows is the base clock; "% Processor Performance" scales it to now
        if not IS_WINDOWS:
            return None
        try:
            import win32pdh
            q = win32pdh.OpenQuery()
            c = win32pdh.AddCounter(q, r"\Processor Information(_Total)\% Processor Performance")
            try:
                u = win32pdh.AddCounter(q, r"\Processor Information(_Total)\% Processor Time")
            except Exception:
                u = None
            win32pdh.CollectQueryData(q)
            return (win32pdh, q, c, u)
        except Exception:
            return None

    def _cpu(self):
        """(load %, MHz). Load is "% Processor Time", the figure Task Manager shows (averaged since the last
        read), else psutil's time-based figure."""
        load = psutil.cpu_percent(None)
        f = psutil.cpu_freq()
        mhz = f.current if f else None
        if self.cpu_freq_counter:
            pdh, q, c, u = self.cpu_freq_counter
            try:
                pdh.CollectQueryData(q)
                if mhz:
                    _, pct = pdh.GetFormattedCounterValue(c, pdh.PDH_FMT_DOUBLE)
                    mhz = mhz * pct / 100.0
                if u is not None:
                    _, util = pdh.GetFormattedCounterValue(u, pdh.PDH_FMT_DOUBLE)
                    load = min(100.0, max(0.0, util))
            except Exception:
                pass
        return load, mhz

    def read(self):
        now = time.monotonic()
        net = psutil.net_io_counters()
        dt = max(0.001, now - self._net_t)
        down = (net.bytes_recv - self._net.bytes_recv) / dt / 1e6
        up = (net.bytes_sent - self._net.bytes_sent) / dt / 1e6
        self._net, self._net_t = net, now
        vm = psutil.virtual_memory()
        g = self.gpu()
        cpu, mhz = self._cpu()
        return {
            "cpu": cpu,
            "cput": None,   # needs the admin helper
            "cpumhz": mhz,
            "gpu": g.load,
            "gput": g.temp,
            "gpumhz": g.mhz,
            "gpuw": g.watts,
            "ram": vm.percent,
            "ramu": (vm.total - vm.available) / 1024 ** 3,
            "ramt": vm.total / 1024 ** 3,
            "down": max(0.0, down),
            "up": max(0.0, up),
            "vramu": g.vram_used,
            "vramt": g.vram_total,
            "gpuname": g.name,
        }


def stats_line(s):
    def f(v, digits=0):
        if v is None:
            return "-"
        return f"{v:.{digits}f}"
    parts = [f"cpu={f(s['cpu'])}", f"cput={f(s['cput'])}", f"cpumhz={f(s['cpumhz'])}", f"cpuw={f(s.get('cpuw'))}",
             f"gpu={f(s['gpu'])}", f"gput={f(s['gput'])}", f"gpumhz={f(s['gpumhz'])}", f"gpuw={f(s['gpuw'])}",
             f"ram={f(s['ram'])}", f"ramu={f(s['ramu'], 1)}", f"ramt={f(s['ramt'], 0)}",
             f"down={f(s['down'], 1)}", f"up={f(s['up'], 1)}",
             f"vramu={f(s.get('vramu'), 1)}", f"vramt={f(s.get('vramt'), 0)}"]
    hist = s.get("hist")
    if hist:   # the graph's points: one per second since the last line, oldest first
        parts.append("hc=" + ",".join(f(h[0]) for h in hist))
        parts.append("hg=" + ",".join(f(h[1]) for h in hist))
    if s.get("mic") is not None:   # the microphone is muted (1) or not (0); left out without one
        parts.append(f"mic={1 if s['mic'] else 0}")
    game = s.get("game")
    if game:   # a game drawing (RivaTuner): its frame rate, frame time, 1% low, 1 min average, the screen's Hz
        parts += [f"fps={f(game['fps'])}", f"ft={f(game.get('ft'), 1)}", f"low={f(game.get('low'))}",
                  f"avg={f(game.get('avg'))}", f"hz={f(game.get('hz'))}"]
        if hist:
            parts.append("hf=" + ",".join(f(h[2]) if len(h) > 2 else "-" for h in hist))
        return "s " + " ".join(parts) + " | " + game["name"].replace("|", "/")[:40]
    parts.append("fps=-")
    parts.append(f"hz={f(screen_hz())}")   # no game: the screen's refresh rate, for the frame-rate card
    return "s " + " ".join(parts)


def full_name(name):
    """'AMD Ryzen 7 7700 8-Core Processor' -> 'AMD Ryzen 7 7700, 8 cores'; drops (R), (TM) and
    Intel's ' CPU @ 3.60GHz', so the name fits the deck's Monitor page."""
    import re
    n = re.sub(r"\((R|TM|tm|r)\)", "", name or "")
    n = re.sub(r"\s+CPU\s*@.*$", "", n)
    n = re.sub(r"\s+(\d+)-Core Processor\s*$", r", \1 cores", n)
    n = re.sub(r"\s+Processor\s*$", "", n)
    return " ".join(n.split()) or (name or "")


# SMBIOS memory types (Win32_PhysicalMemory.SMBIOSMemoryType) the deck names
_RAM_TYPES = {20: "DDR", 21: "DDR2", 24: "DDR3", 26: "DDR4", 30: "LPDDR4", 34: "DDR5", 35: "LPDDR5"}


def ram_info():
    """('DDR5', 4800): the RAM's type and speed in MT/s, read once from Windows; (None, None) if unknown."""
    try:
        import pythoncom
        import win32com.client
        pythoncom.CoInitialize()
        wmi = win32com.client.GetObject("winmgmts:")
        kinds, speeds = [], []
        for m in wmi.InstancesOf("Win32_PhysicalMemory"):
            kinds.append(_RAM_TYPES.get(int(m.SMBIOSMemoryType or 0)))
            sp = m.ConfiguredClockSpeed or m.Speed
            if sp:
                speeds.append(int(sp))
        kind = next((k for k in kinds if k), None)
        return kind, (min(speeds) if speeds else None)   # mixed sticks run at the slowest one's speed
    except Exception:
        return None, None


_hz = {"at": 0.0, "v": None}


def screen_hz():
    """The main screen's refresh rate, checked every 10 s (for the deck's frame-rate card)."""
    now = time.monotonic()
    if now - _hz["at"] > 10:
        _hz["at"] = now
        try:
            import win32api
            import win32con
            _hz["v"] = int(win32api.EnumDisplaySettings(None, win32con.ENUM_CURRENT_SETTINGS).DisplayFrequency) or None
        except Exception:
            _hz["v"] = None
    return _hz["v"]


def names_line(cpu, gpu, ram=(None, None)):
    """'n | <cpu> | <gpu> | <cpu short> | <gpu short> | <ram type> | <ram MT/s>': the names for the Monitor page."""
    def clean(x):
        return (x or "").replace("|", "/").replace("\n", " ")[:46]
    kind, mts = ram or (None, None)
    return (f"n | {clean(full_name(cpu))} | {clean(full_name(gpu))} | {clean(short_name(cpu))} | {clean(short_name(gpu))}"
            f" | {clean(kind)[:10]} | {mts or ''}")

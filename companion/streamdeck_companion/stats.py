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


class WindowsGpuLoad:
    """GPU load for every adapter from Windows' GPU Engine counters (any maker)."""

    PATH = r"\GPU Engine(*)\Utilization Percentage"

    def __init__(self):
        self.ok = False
        self.load_by_adapter = {}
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
            if "engtype_3D" not in path and "engtype_Compute" not in path:
                continue
            try:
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
        totals = {}
        for path, c in self._counters.items():
            try:
                _, v = pdh.GetFormattedCounterValue(c, pdh.PDH_FMT_DOUBLE)
            except Exception:
                continue
            # "...luid_0x00000000_0x0000D1A3_phys_0_eng_0_engtype_3D)..." -> adapter "0x0000D1A3"
            luid = path.split("luid_")[1].split("_phys")[0] if "luid_" in path else "?"
            totals[luid] = totals.get(luid, 0.0) + v
        self.load_by_adapter = {k: min(100.0, v) for k, v in totals.items()}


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
        self.other_names = [n for n in windows_adapter_names() if not any(n in g.name or g.name in n for g in self.nvidia.gpus)] if IS_WINDOWS else []
        self.cpu_freq_counter = self._cpu_perf_counter()

    def _cpu_perf_counter(self):
        # psutil's cpu_freq() on Windows is the base clock; "% Processor Performance" scales it to now
        if not IS_WINDOWS:
            return None
        try:
            import win32pdh
            q = win32pdh.OpenQuery()
            c = win32pdh.AddCounter(q, r"\Processor Information(_Total)\% Processor Performance")
            win32pdh.CollectQueryData(q)
            return (win32pdh, q, c)
        except Exception:
            return None

    def _cpu_mhz(self):
        f = psutil.cpu_freq()
        base = f.current if f else None
        if base and self.cpu_freq_counter:
            pdh, q, c = self.cpu_freq_counter
            try:
                pdh.CollectQueryData(q)
                _, pct = pdh.GetFormattedCounterValue(c, pdh.PDH_FMT_DOUBLE)
                return base * pct / 100.0
            except Exception:
                pass
        return base

    def gpu(self):
        """The GPU shown on the deck: the first NVIDIA card, else the busiest adapter Windows reports."""
        self.nvidia.update()
        if self.nvidia.gpus:
            return self.nvidia.gpus[0]
        g = Gpu(self.other_names[0] if self.other_names else "GPU", "windows")
        if self.winload:
            self.winload.update()
            if self.winload.load_by_adapter:
                g.load = max(self.winload.load_by_adapter.values())
        return g

    def read(self):
        now = time.monotonic()
        net = psutil.net_io_counters()
        dt = max(0.001, now - self._net_t)
        down = (net.bytes_recv - self._net.bytes_recv) / dt / 1e6
        up = (net.bytes_sent - self._net.bytes_sent) / dt / 1e6
        self._net, self._net_t = net, now
        vm = psutil.virtual_memory()
        g = self.gpu()
        return {
            "cpu": psutil.cpu_percent(None),
            "cput": None,   # needs the admin helper
            "cpumhz": self._cpu_mhz(),
            "gpu": g.load,
            "gput": g.temp,
            "gpumhz": g.mhz,
            "gpuw": g.watts,
            "ram": vm.percent,
            "ramu": (vm.total - vm.available) / 1024 ** 3,
            "ramt": vm.total / 1024 ** 3,
            "down": max(0.0, down),
            "up": max(0.0, up),
            "gpuname": g.name,
        }


def stats_line(s):
    def f(v, digits=0):
        if v is None:
            return "-"
        return f"{v:.{digits}f}"
    parts = [f"cpu={f(s['cpu'])}", f"cput={f(s['cput'])}", f"cpumhz={f(s['cpumhz'])}",
             f"gpu={f(s['gpu'])}", f"gput={f(s['gput'])}", f"gpumhz={f(s['gpumhz'])}", f"gpuw={f(s['gpuw'])}",
             f"ram={f(s['ram'])}", f"ramu={f(s['ramu'], 1)}", f"ramt={f(s['ramt'], 0)}",
             f"down={f(s['down'], 1)}", f"up={f(s['up'], 1)}"]
    name = (s.get("gpuname") or "").replace("\n", " ")[:46]
    return "s " + " ".join(parts) + (f" | {name}" if name else "")

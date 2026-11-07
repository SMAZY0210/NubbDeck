"""Volume control for the knobs: the whole PC, the microphone, one app, or the app in front.

Windows only (Core Audio, through pycaw). Every app that plays sound has an audio session, the
same list as Windows' Volume Mixer; a knob set to an app moves all of that app's sessions.
All calls run on one worker thread, which owns its COM setup.
"""
import logging
import platform
import queue
import threading

log = logging.getLogger("audio")
STEP = 0.02          # one knob click: 2%, the same as one press of Windows' volume keys
VK_VOLUME_MUTE, VK_VOLUME_DOWN, VK_VOLUME_UP = 0xAD, 0xAE, 0xAF


def press_key(vk, times):
    """Press a media key, the way a keyboard would (Windows shows its volume bar for these)."""
    import ctypes
    user32 = ctypes.windll.user32
    for _ in range(times):
        user32.keybd_event(vk, 0, 0, 0)
        user32.keybd_event(vk, 0, 2, 0)    # KEYEVENTF_KEYUP


def friendly(exe):
    from .media import friendly_app
    return friendly_app(exe or "")


class Target:
    """What a knob controls: ("sys",), ("mic",), ("app", "Discord.exe") or ("front",)."""

    def __init__(self, kind, exe=None):
        self.kind = kind
        self.exe = exe


class AudioControl:
    def __init__(self):
        self.ok = platform.system() == "Windows"
        self._q = queue.Queue()
        if self.ok:
            threading.Thread(target=self._run, name="audio", daemon=True).start()

    def request(self, target, delta=0, toggle_mute=False, reply=None):
        """Queues a change; reply(pct or None, muted, name) runs on the worker thread."""
        if self.ok:
            self._q.put((target, delta, toggle_mute, reply))
        elif reply:
            reply(None, False, "Not on this computer")

    def apps(self):
        """Program names that have an audio session now (for the tray menu)."""
        result = []
        done = threading.Event()

        def job():
            from pycaw.pycaw import AudioUtilities
            for s in AudioUtilities.GetAllSessions():
                if s.Process:
                    n = s.Process.name()
                    if n not in result and n.lower() not in ("python.exe", "pythonw.exe"):
                        result.append(n)
            done.set()
        if self.ok:
            self._q.put(job)
            done.wait(2.0)
        return result

    # ---- the worker ----
    def _run(self):
        import comtypes
        comtypes.CoInitialize()
        while True:
            item = self._q.get()
            try:
                if callable(item):
                    item()
                    continue
                target, delta, toggle, reply = item
                pct, muted, name = self._apply(target, delta, toggle)
                if reply:
                    reply(pct, muted, name)
            except Exception:
                log.exception("audio change failed")

    def _endpoint(self, mic):
        from pycaw.pycaw import AudioUtilities
        dev = AudioUtilities.GetMicrophone() if mic else AudioUtilities.GetSpeakers()
        if dev is None:
            return None, None
        ep = getattr(dev, "EndpointVolume", None)
        if ep is None:   # older pycaw: activate it by hand
            from ctypes import POINTER, cast
            from comtypes import CLSCTX_ALL
            from pycaw.pycaw import IAudioEndpointVolume
            ep = cast(dev.Activate(IAudioEndpointVolume._iid_, CLSCTX_ALL, None), POINTER(IAudioEndpointVolume))
        name = getattr(dev, "FriendlyName", None) or ("Microphone" if mic else "Speakers")
        return ep, name

    def _apply(self, target, delta, toggle):
        if target.kind in ("sys", "mic"):
            ep, name = self._endpoint(target.kind == "mic")
            if ep is None:
                return None, False, "No microphone" if target.kind == "mic" else "No speakers"
            if target.kind == "sys":
                # Windows' volume keys (2% a press, like STEP), so Windows shows its volume bar;
                # setting the level directly changes it silently. The keys are handled a moment
                # later, so the reply says where the level is going rather than reading it back.
                v = ep.GetMasterVolumeLevelScalar()
                muted = bool(ep.GetMute())
                if delta:
                    press_key(VK_VOLUME_UP if delta > 0 else VK_VOLUME_DOWN, abs(delta))
                    v = min(1.0, max(0.0, v + delta * STEP))
                    if delta > 0:
                        muted = False      # Windows unmutes on volume up
                if toggle:
                    press_key(VK_VOLUME_MUTE, 1)
                    muted = not muted
                return round(v * 100), muted, "PC volume"
            if delta:
                v = min(1.0, max(0.0, ep.GetMasterVolumeLevelScalar() + delta * STEP))
                ep.SetMasterVolumeLevelScalar(v, None)
                if v > 0 and ep.GetMute():
                    ep.SetMute(0, None)
            if toggle:
                ep.SetMute(0 if ep.GetMute() else 1, None)
            return round(ep.GetMasterVolumeLevelScalar() * 100), bool(ep.GetMute()), "Microphone"
        exe = target.exe
        if target.kind == "front":
            exe = self._front_exe()
            if not exe:
                return None, False, "No app in front"
        from pycaw.pycaw import AudioUtilities
        sessions = [s for s in AudioUtilities.GetAllSessions() if s.Process and s.Process.name().lower() == (exe or "").lower()]
        if not sessions:
            return None, False, f"{friendly(exe)} isn't playing sound"
        vols = [s.SimpleAudioVolume for s in sessions]
        if delta:
            v = min(1.0, max(0.0, vols[0].GetMasterVolume() + delta * STEP))
            for sv in vols:
                sv.SetMasterVolume(v, None)
        if toggle:
            m = 0 if vols[0].GetMute() else 1
            for sv in vols:
                sv.SetMute(m, None)
        return round(vols[0].GetMasterVolume() * 100), bool(vols[0].GetMute()), friendly(exe)

    @staticmethod
    def _front_exe():
        try:
            import psutil
            import win32gui
            import win32process
            _, pid = win32process.GetWindowThreadProcessId(win32gui.GetForegroundWindow())
            return psutil.Process(pid).name()
        except Exception:
            return None

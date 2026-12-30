"""Volume control for the knobs: the whole PC, the microphone, one app, or the app in front.

Windows only (Core Audio, through pycaw). Every app that plays sound has an audio session, the
same list as Windows' Volume Mixer; a knob set to an app moves all of that app's sessions.
All calls run on one worker thread, which owns its COM setup.
"""
import gc
import logging
import platform
import queue
import threading
import time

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
    """What a knob controls: ("sys",), ("mic",), ("app", "Discord.exe"), ("front",) or ("recent",):
    the app in front if it's playing, else the one playing in the background (step: the next one)."""

    def __init__(self, kind, exe=None, knob=0, step=False):
        self.kind = kind
        self.exe = exe
        self.knob = knob
        self.step = step
        self.info = None   # for "recent": (how many, which, why) after the change


SKIP = ("streamdeckv2.exe", "python.exe", "pythonw.exe", "explorer.exe", "shellexperiencehost.exe", "searchhost.exe",
        "startmenuexperiencehost.exe", "lockapp.exe", "systemsettings.exe", "audiodg.exe", "svchost.exe",
        "nvcontainer.exe", "rtkauduservice64.exe")   # Windows itself and audio drivers, not apps you'd turn
PLAYING_S = 3.0    # heard within this long counts as playing
PICK_S = 20.0      # a press picks an app for this long after the knob was last used


def _ago(seconds):
    m = int(seconds // 60)
    return "just now" if m < 1 else f"{m} min ago" if m < 60 else f"{m // 60} h ago"


class AudioControl:
    def __init__(self):
        self.ok = platform.system() == "Windows"
        self._q = queue.Queue()
        self._mic = None          # the microphone muted (True/False), None without one (audio thread)
        self._mic_ep, self._mic_at = None, 0.0
        self.recent_wanted = lambda: False   # set by the app: a knob is on "recent apps"
        self.skip_apps = lambda: ()          # set by the app: apps the recent / background knobs never pick
        self._recent = {}         # exe -> {"heard": t, "front": t} (monotonic), audio thread only
        self._live = set()        # apps with a sound session now
        self._front_now = None
        self._scanned = 0.0
        self._picks = {}          # knob -> (exe, until)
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
                    if n not in result and n.lower() not in SKIP:   # not Windows' own sounds (explorer) or this app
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
            try:
                item = self._q.get(timeout=1.0)
            except queue.Empty:
                self._read_mic()   # once a second when idle: the mic mute light
                if self.recent_wanted():
                    try:
                        self._scan_recent()
                    except Exception:
                        log.debug("recent apps scan failed", exc_info=True)
                    gc.collect()   # pycaw's leftovers, on this thread (see below)
                continue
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
            finally:
                # pycaw leaves COM objects in reference cycles. Collect them here, on the thread
                # that made them: if Python's collector found them later on another thread (the
                # window's), releasing them there crashed the app (an access violation in .NET).
                gc.collect()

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

    def mic_muted(self):
        """True/False for the default microphone, None without one. Read on the audio thread
        (COM objects must stay on the thread that made them); this returns the latest reading."""
        return self._mic

    def _read_mic(self):
        # The microphone's volume control is opened once and kept (opening it every second made
        # pycaw create and drop COM objects all the time; see _run for why that crashed the app).
        # It's opened again only after an error, such as the default microphone changing.
        now = time.monotonic()
        if self._mic_ep is None and now - self._mic_at > 10:   # opened once; again only after an error
            self._mic_at = now
            try:
                self._mic_ep = self._endpoint(True)[0]
            except Exception:
                self._mic_ep = None
            gc.collect()   # the opening's leftovers, on this thread (see _run)
        try:
            self._mic = None if self._mic_ep is None else bool(self._mic_ep.GetMute())
        except Exception:
            self._mic, self._mic_ep = None, None
            gc.collect()

    # ---- recent apps: which apps make sound, and which is in front ----
    def _scan_recent(self):
        from pycaw.pycaw import AudioUtilities, IAudioMeterInformation
        now = time.monotonic()
        front = self._front_exe()
        if front and front.lower() in SKIP:
            front = self._front_now   # our own window, the taskbar: keep the app from before
        live = set()
        skip = {a.lower() for a in self.skip_apps()}
        for s in AudioUtilities.GetAllSessions():
            try:
                if not s.Process:
                    continue
                n = s.Process.name()
            except Exception:
                continue
            if n.lower() in SKIP or n.lower() in skip:
                continue
            live.add(n)
            e = self._recent.setdefault(n, {"heard": 0.0, "front": 0.0, "started": 0.0})
            try:
                if s._ctl.QueryInterface(IAudioMeterInformation).GetPeakValue() > 0.0005:
                    if now - e["heard"] >= PLAYING_S:
                        e["started"] = now   # it was quiet before: it just started playing
                    e["heard"] = now
            except Exception:
                pass
        if front in live:
            self._recent[front]["front"] = now
        self._live, self._front_now, self._scanned = live, front, now

    def _recent_ranked(self):
        """(apps in order, why the first): the playing app in front, else the one playing in the
        background, else the app in front, else the one heard last; then the rest by recency."""
        now = time.monotonic()
        front, live = self._front_now, self._live
        playing = lambda n: now - self._recent.get(n, {}).get("heard", -1e9) < PLAYING_S
        last = lambda n: max(self._recent[n]["heard"], self._recent[n]["front"])
        names = [n for n in live if n in self._recent]
        auto, why = None, ""
        if front in live and playing(front):
            auto, why = front, "In front, playing"
        else:
            bg = sorted((n for n in names if playing(n)), key=lambda n: -self._recent[n].get("started", 0.0))
            if bg:
                auto = bg[0]
                why = f"Playing in the background ({friendly(front)} is silent)" if front in live else "Playing in the background"
            elif front in live:
                auto, why = front, "In front"
            elif names:
                auto = max(names, key=last)
                h = self._recent[auto]["heard"]
                why = f"Last heard {_ago(now - h)}" if h else "Has sound open"
        order = ([auto] if auto else []) + sorted((n for n in names if n != auto), key=lambda n: -last(n))
        return order[:3], why

    def _background_ranked(self):
        """(apps in order, why the first): apps making sound behind the one in front: those playing
        now, the one that started last first (several playing at once all look "heard just now"),
        then the rest by when they were last heard; never the app in front."""
        now = time.monotonic()
        front, live = self._front_now, self._live
        names = [n for n in live if n in self._recent and n != front]
        rec = self._recent
        playing = sorted((n for n in names if now - rec[n]["heard"] < PLAYING_S), key=lambda n: -rec[n].get("started", 0.0))
        quiet = sorted((n for n in names if rec[n]["heard"] and n not in playing), key=lambda n: -rec[n]["heard"])
        order = (playing + quiet) or sorted(names, key=lambda n: -rec[n]["front"])
        if not order:
            return [], ""
        h = self._recent[order[0]]["heard"]
        behind = friendly(front) if front else None
        if h and now - h < PLAYING_S:
            why = f"Playing behind {behind}" if behind else "Playing in the background"
        elif h:
            why = f"Last heard {_ago(now - h)}"
        else:
            why = "Has sound open, silent"
        return order[:3], why

    def recent_view(self, kind="recent"):
        """For the window: [{name, why}] in the order the knob steps through."""
        now = time.monotonic()
        order, _ = self._background_ranked() if kind == "background" else self._recent_ranked()
        out = []
        for n in order:
            e = self._recent.get(n, {})
            if now - e.get("heard", -1e9) < PLAYING_S:
                why = "playing"
            elif n == self._front_now:
                why = "in front, silent"
            elif e.get("heard"):
                why = _ago(now - e["heard"])
            else:
                why = "silent"
            out.append({"name": friendly(n), "exe": n, "why": why})
        return out

    def _recent_target(self, target):
        if time.monotonic() - self._scanned > 1.0:
            self._scan_recent()
        order, why = self._background_ranked() if target.kind == "background" else self._recent_ranked()
        if not order:
            target.info = (0, 0, "")
            return None
        now = time.monotonic()
        pick, until = self._picks.get(target.knob, (None, 0.0))
        if pick not in order or now > until:
            pick = None
        if target.step:
            cur = pick or order[0]
            pick = order[(order.index(cur) + 1) % len(order)]
        if pick:
            self._picks[target.knob] = (pick, now + PICK_S)
            i = order.index(pick)
            why = why if i == 0 else "Press again for the next app"
        else:
            i = 0
        target.info = (len(order), i, why)
        return order[i]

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
        if target.kind in ("recent", "background"):
            exe = self._recent_target(target)
            if not exe:
                return None, False, "No app is making sound" if target.kind == "recent" else "Nothing playing in the background"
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

"""Notifications for the deck: other apps' Windows notifications (the ones you tick), and
downloads that finish. A short card shows on the deck ('@note'); while a game is in front they
wait, and the deck shows how many ('@notecount'). Calendar reminders are the deck's own (it has
the calendar); this only sends it the settings ('@nopt').
"""
import asyncio
import datetime
import logging
import os
import platform
import threading
import time

log = logging.getLogger("notify")
IS_WINDOWS = platform.system() == "Windows"
PARTIAL = (".crdownload", ".part", ".partial", ".tmp", ".download", ".opdownload", ".!ut")


def downloads_folder():
    if IS_WINDOWS:
        try:
            from win32com.shell import shell
            return shell.SHGetKnownFolderPath("{374DE290-123F-4565-9164-39C4925E467B}", 0, None)
        except Exception:
            pass
    return os.path.join(os.path.expanduser("~"), "Downloads")


def size_text(n):
    for unit in ("bytes", "KB", "MB", "GB"):
        if n < 1024 or unit == "GB":
            return f"{n:.0f} {unit}" if unit in ("bytes", "KB") else f"{n:.1f} {unit}"
        n /= 1024


def clean(s, n=80):
    return " ".join((s or "").replace("|", "/").split())[:n]


class NotificationCenter:
    def __init__(self, settings, send, game_active):
        self.settings = settings
        self.send = send                  # sends an '@' line to the deck; False when it isn't there
        self.game_active = game_active    # True while a game is in front (PresentMon)
        self.access = None                # "allowed", "denied" or None (not tried / not Windows)
        self.held = []                    # cards waiting until the game ends
        self._sent_count = None
        self._stop = threading.Event()

    def start(self):
        if IS_WINDOWS:
            threading.Thread(target=self._apps_thread, name="notify-apps", daemon=True).start()
        threading.Thread(target=self._downloads_thread, name="notify-dl", daemon=True).start()

    def stop(self):
        self._stop.set()

    # ---- what's seen, for the window's list ----
    def _seen(self, app):
        seen = dict(self.settings.get("notify_seen") or {})
        today = datetime.date.today().isoformat()
        e = dict(seen.get(app) or {})
        e["today"] = e.get("today", 0) + 1 if e.get("day") == today else 1
        e["day"], e["last"] = today, datetime.datetime.now().isoformat(timespec="minutes")
        seen[app] = e
        if len(seen) > 40:   # keep the 40 most recent apps
            seen = dict(sorted(seen.items(), key=lambda kv: kv[1].get("last", ""), reverse=True)[:40])
        self.settings.set("notify_seen", seen)

    # ---- delivering ----
    def deliver(self, kind, app, title, body):
        if not self.settings.get("notify_on"):
            return
        line = f"note kind={kind} | {clean(app, 30)} | {clean(title)} | {clean(body)}"
        if self.settings.get("notify_quiet_game") and self.game_active():
            self.held.append((app, line))
            self.held = self.held[-20:]
            return
        if self.send(line):
            log.info("note to the deck: %s (%s)", app, kind)

    def tick(self):
        """Once a second from the stats loop: the count while held, the cards once the game ends."""
        n = len(self.held) if self.game_active() else 0
        if n != self._sent_count:
            if self.send(f"notecount {n}"):
                self._sent_count = n
        if self.held and not self.game_active():
            held, self.held = self.held, []
            if len(held) <= 2:
                for _, line in held:
                    self.send(line)
            else:
                apps = ", ".join(dict.fromkeys(a for a, _ in held))
                self.send(f"note kind=app | While you played | {len(held)} notifications | {clean(apps)}")

    def options_line(self):
        """'@nopt cal=<min> night=0|1 on=0|1' for the deck's own calendar reminders and quiet hours."""
        st = self.settings
        return (f"nopt on={1 if st.get('notify_on') else 0} cal={int(st.get('notify_cal_min') or 0)} "
                f"night={1 if st.get('notify_quiet_night') else 0}")

    # ---- other apps' notifications (Windows notification access) ----
    def _apps_thread(self):
        try:
            asyncio.run(self._apps_loop())
        except Exception:
            log.exception("app notifications stopped")

    async def _apps_loop(self):
        from winrt.windows.ui.notifications import KnownNotificationBindings, NotificationKinds
        from winrt.windows.ui.notifications.management import UserNotificationListener
        listener = UserNotificationListener.current
        status = await listener.request_access_async()
        self.access = "allowed" if int(status) == 1 else "denied"
        log.info("Windows notification access: %s", self.access)
        if self.access != "allowed":
            return
        seen_ids = None
        while not self._stop.is_set():
            try:
                notes = list(await listener.get_notifications_async(NotificationKinds.TOAST))
                ids = {n.id for n in notes}
                if seen_ids is None:
                    seen_ids = ids       # what's already there at start isn't new
                for n in notes:
                    if n.id in seen_ids:
                        continue
                    app = n.app_info.display_info.display_name if n.app_info else "An app"
                    binding = n.notification.visual.get_binding(KnownNotificationBindings.toast_generic)
                    texts = [t.text for t in binding.get_text_elements()] if binding else []
                    self._seen(app)
                    if (self.settings.get("notify_apps") or {}).get(app):
                        self.deliver("app", app, texts[0] if texts else app, " ".join(texts[1:2]))
                seen_ids = ids
            except Exception as e:
                log.debug("notifications read failed: %s", e)
            await asyncio.sleep(2.0)

    # ---- downloads ----
    def _downloads_thread(self):
        folder = downloads_folder()
        known, pending = None, {}
        while not self._stop.wait(2.0):
            try:
                now = {e.name: e.stat().st_size for e in os.scandir(folder) if e.is_file()}
            except OSError:
                continue
            if known is None:
                known = set(now)
                continue
            for name, size in now.items():
                if name in known or name.lower().endswith(PARTIAL) or name.startswith("~$"):
                    continue
                # Finished once its size stays the same across two looks
                if pending.get(name) == size and size > 0:
                    known.add(name)
                    pending.pop(name, None)
                    if self.settings.get("notify_downloads"):
                        self.deliver("dl", "Download finished", name, f"{size_text(size)}, in Downloads")
                else:
                    pending[name] = size
            known &= set(now)   # files moved away can come back as new downloads

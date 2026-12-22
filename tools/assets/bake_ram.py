"""Bake RAM guard (#315 sharding 2b, Parity 2026-11-12): how many extra processes a bake step may start, counted ACROSS every map baking at once.
A chunked bitmaps step holds one copy of its map per process (convert_bitmaps.py CHUNK_RAM_MB); on an 8 or 16 GB PC the budget of threads (bake_limits) alone would
start more than the PC holds. Two bounds, both here:
  free RAM now      afford(): (free - RESERVE_MB) // per-process MB, read with GlobalMemoryStatusEx (Windows; ctypes, no dependency) or /proc/meminfo (Linux);
  slots, all maps   Slots: capacity (total RAM - RESERVE_MB) // per-process MB, one file per slot in SLOT_DIR, owned by the process that took it (a dead
                    owner's slot is taken over, with build_lock's race-safe code), so total chunk processes x per-process MB <= RAM - RESERVE_MB whatever number of maps bake side by side.
Where the RAM cannot be read (another system, or the call fails) FALLBACK_TOTAL_MB / FALLBACK_FREE_MB stand in: a PC that small gets one process at most."""
import json
import os
import sys
import time
import uuid
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import build_lock as bl  # noqa: E402  (tools/build_lock.py: the repo's one atomic-file / process-liveness code, #316)

RESERVE_MB = 2048          # a FLOOR, left to Windows, the desktop and the other bake steps (the PC stays usable); with the map editor and the launcher open use 3072
ORPHAN_SECS = 5.0          # an unreadable slot file this old is a creator that died, not one still writing
FALLBACK_TOTAL_MB = 8192   # RAM unreadable: assume an 8 GB PC ...
FALLBACK_FREE_MB = 3072    # ... with 3 GB free: (3072 - 2048) // 700 = 1 process, the single loop
SLOT_DIR = Path(__file__).resolve().parents[2] / "build" / "chunk_slots"


def ram_mb():
    """(total, free) physical RAM in MB; the FALLBACK values (named above) when it cannot be read."""
    if os.name == "nt":
        try:
            import ctypes

            class Status(ctypes.Structure):
                _fields_ = [("dwLength", ctypes.c_ulong), ("dwMemoryLoad", ctypes.c_ulong), ("ullTotalPhys", ctypes.c_ulonglong), ("ullAvailPhys", ctypes.c_ulonglong),
                            ("ullTotalPageFile", ctypes.c_ulonglong), ("ullAvailPageFile", ctypes.c_ulonglong), ("ullTotalVirtual", ctypes.c_ulonglong),
                            ("ullAvailVirtual", ctypes.c_ulonglong), ("ullAvailExtendedVirtual", ctypes.c_ulonglong)]
            s = Status()
            s.dwLength = ctypes.sizeof(Status)
            if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(s)):
                return int(s.ullTotalPhys >> 20), int(s.ullAvailPhys >> 20)
        except (AttributeError, OSError):
            pass
    else:
        try:
            with open("/proc/meminfo", encoding="ascii") as f:
                kb = {name: int(rest.split()[0]) for name, rest in (line.split(":", 1) for line in f)}
            return kb["MemTotal"] >> 10, kb["MemAvailable"] >> 10
        except (OSError, ValueError, KeyError, IndexError):
            pass
    return FALLBACK_TOTAL_MB, FALLBACK_FREE_MB


def afford(per_process_mb, free_mb=None):
    """How many more processes of per_process_mb fit in the free RAM now, over RESERVE_MB (at least 0)."""
    free = ram_mb()[1] if free_mb is None else free_mb
    return max(0, (free - RESERVE_MB) // per_process_mb)


def capacity(per_process_mb, total_mb=None):
    """Most chunk processes the whole PC may run at once, all maps together (at least 0)."""
    total = ram_mb()[0] if total_mb is None else total_mb
    return max(0, (total - RESERVE_MB) // per_process_mb)


def _slot_record():
    return {"pid": os.getpid(), "pstart": bl.pid_start(os.getpid()), "token": uuid.uuid4().hex}


LOCK_SECS = 5.0                # a slot's lock file older than this belongs to a racer that died inside it
LOCK_WAIT = LOCK_SECS + 2.0    # take() waits this long for a slot's lock (past the stale time, so a dead holder's lock is broken, not skipped)


def _remove(path):
    """Remove a file. A file already gone is fine; on Windows another process or thread may hold it open for a moment (PermissionError): look again."""
    for _ in range(40):
        try:
            os.unlink(str(path))
            return
        except FileNotFoundError:
            return
        except PermissionError:
            time.sleep(0.005)
    try:
        os.unlink(str(path))
    except OSError:
        pass   # still held after about 200 ms: carry on (a leftover record is taken over later, a leftover lock is broken after LOCK_SECS)


class Slots:
    """Chunk slots taken by this process: take(n, cap) gets up to n of the cap slots all maps share; release() gives them back (also after a crash: a dead owner's file is
    taken over). Every change to a slot path (publish, take-over of a dead owner's record, release) is made under that slot's lock file (slotN.lock, create-or-fail), so one racer
    at a time reads, decides and writes (Parity 2026-11-30: the earlier rename-and-link-back of a stale slot could move a fresh one and issue a slot twice).
      * a slot file appears whole or not at all: the record (pid, process start time, token) goes to a temp file first and bl._publish() links it to slotN (create-or-fail);
      * a slot whose owner is gone (bl.is_live: the pid is not running, or it is another program since: the process start time differs) or whose file is unreadable AND older than
        ORPHAN_SECS (a creator that died with an empty file) is removed under the lock and published again;
      * a lock older than LOCK_SECS is a holder that died: one racer claims it (slotN.lock.brk, create-or-fail), re-checks its age and removes it (_break)."""

    def __init__(self, directory=None):
        self.dir = Path(directory) if directory else SLOT_DIR
        self.held = []   # [(path, token)]

    @staticmethod
    def _read(path):
        """The record at `path`, or None. Another racer's rename may make a read fail for a moment on Windows (PermissionError): look again before calling it unreadable."""
        for _ in range(4):
            data = bl._parse(path)
            if data is not None or not path.exists():
                return data
            time.sleep(0.005)
        return None

    def _dead(self, path, data):
        if data is None:
            try:
                return time.time() - path.stat().st_mtime > ORPHAN_SECS   # empty / half file: a creator that died, once it is old enough not to be one still writing
            except OSError:
                return False
        return not bl.is_live(data)

    @staticmethod
    def _break(lock):
        """Break a lock that looked older than LOCK_SECS. One racer at a time claims it with slotN.lock.brk (create-or-fail: os.replace of one source by several threads can succeed more
        than once on Windows, measured), reads the lock's age again (a lock made again in the gap reads fresh and is left alone), removes it, then drops the claim. A claim older than
        LOCK_SECS is a breaker that died: removed, the next pass claims again.
        Residual: that claim removal is check-then-remove (two racers may both see a dead claim, the second removing the first's new one; needs a breaker dead inside a millisecond
        window). The break is exact only while a lock holder's critical section stays well under LOCK_SECS; a live holder paused longer loses its lock."""
        claim = lock.with_name(lock.name + ".brk")
        try:
            os.close(os.open(str(claim), os.O_CREAT | os.O_EXCL | os.O_WRONLY))
        except OSError:
            try:
                if time.time() - claim.stat().st_mtime > LOCK_SECS:
                    _remove(claim)
            except OSError:
                pass
            return False
        try:
            if time.time() - os.stat(str(lock)).st_mtime <= LOCK_SECS:
                return False
            _remove(lock)
            return True
        except OSError:
            return False
        finally:
            _remove(claim)

    def _lock(self, path, wait=None):
        """The slot's lock file, made by this call, or None when it stayed held by a live racer for `wait` seconds (LOCK_WAIT)."""
        lock = path.with_name(path.name + ".lock")
        end = time.time() + (LOCK_WAIT if wait is None else wait)
        while True:
            try:
                os.close(os.open(str(lock), os.O_CREAT | os.O_EXCL | os.O_WRONLY))
                return lock
            except OSError:
                pass   # exists, or on Windows being removed at this moment
            try:
                old = time.time() - lock.stat().st_mtime > LOCK_SECS
            except OSError:
                old = False
            if old:
                self._break(lock)
            elif time.time() >= end:
                return None
            time.sleep(0.005)

    def _take_over(self, path, data):
        """True when the stale record `data` is gone from `path` and this process may try to publish; False when something else (a live slot) is there. Called under the lock; read again
        here, so a slot that is not the one judged stale is left alone."""
        now = self._read(path)
        if path.exists() and not ((now is None and data is None) or (now is not None and data is not None and now["token"] == data["token"])):
            return False
        _remove(path)
        return True

    def _take_slot(self, path):
        mine = _slot_record()
        tmp = path.with_name(f"{path.name}.{os.getpid()}.{mine['token'][:8]}.tmp")
        tmp.write_text(json.dumps(mine), encoding="utf-8")
        try:
            for _ in range(3):
                if bl._publish(tmp, path):
                    self.held.append((path, mine["token"]))
                    return
                data = self._read(path)
                if not path.exists():
                    continue   # released between our publish and our read: try again
                if not self._dead(path, data) or not self._take_over(path, data):
                    return
        finally:
            _remove(tmp)

    def take(self, n, cap):
        self.dir.mkdir(parents=True, exist_ok=True)
        for k in range(cap):
            if len(self.held) >= n:
                break
            path = self.dir / f"slot{k}"
            lock = self._lock(path)
            if lock is None:
                continue   # a live racer held it for the whole wait: this slot is not ours now
            try:
                self._take_slot(path)
            finally:
                _remove(lock)
        return len(self.held)

    def _drop(self, path, token):
        """Remove our own record only (read under the lock: a takeover between a read and a remove would delete the new owner's slot). When the lock stays held for the whole wait
        the drop goes on without it: safe for our own token only because this process is alive, so no takeover of our record can start."""
        lock = self._lock(path)
        try:
            data = self._read(path)
            if data is not None and data["token"] == token:
                _remove(path)
        finally:
            if lock is not None:
                _remove(lock)

    def keep(self, n):
        """Hand back all but n (a retry with fewer chunks)."""
        while len(self.held) > n:
            self._drop(*self.held.pop())

    def release(self):
        self.keep(0)


if __name__ == "__main__":   # python tools/assets/bake_ram.py: what this PC would allow (CHUNK_RAM_MB of convert_bitmaps)
    total, free = ram_mb()
    print(f"RAM {total} MB total, {free} MB free, reserve {RESERVE_MB} MB; at 700 MB a process: {afford(700)} now, {capacity(700)} at most", file=sys.stdout)

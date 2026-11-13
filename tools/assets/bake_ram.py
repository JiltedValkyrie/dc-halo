"""Bake RAM guard (#315 sharding 2b, Parity 2026-11-12): how many extra processes a bake step may start, counted ACROSS every map baking at once.
A chunked bitmaps step holds one copy of its map per process (convert_bitmaps.py CHUNK_RAM_MB); on an 8 or 16 GB PC the budget of threads (bake_limits) alone would
start more than the PC holds. Two bounds, both here:
  free RAM now      afford(): (free - RESERVE_MB) // per-process MB, read with GlobalMemoryStatusEx (Windows; ctypes, no dependency);
  slots, all maps   Slots: capacity (total RAM - RESERVE_MB) // per-process MB, one file per slot in SLOT_DIR, owned by the process that took it (a dead
                    owner's slot is taken over, with build_lock's race-safe code), so total chunk processes x per-process MB <= RAM - RESERVE_MB whatever number of maps bake side by side.
Where the RAM cannot be read (not Windows, or the call fails) FALLBACK_TOTAL_MB / FALLBACK_FREE_MB stand in: a PC that small gets one process at most."""
import json
import os
import sys
import time
import uuid
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import build_lock as bl  # noqa: E402  (tools/build_lock.py: the repo's one atomic-file / process-liveness code, #316)

RESERVE_MB = 2048          # a FLOOR, left to Windows, the desktop and the other bake steps (her order: the PC stays usable); with the map editor and the launcher open use 3072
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


class Slots:
    """Chunk slots taken by this process: take(n, cap) gets up to n of the cap slots all maps share; release() gives them back (also after a crash: a dead owner's file is
    taken over). The races are tools/build_lock.py's (Parity 2026-11-12), and its code is used, not copied:
      * a slot file appears whole or not at all: the record (pid, process start time, token) goes to a temp file first and bl._publish() links it to slotN (create-or-fail);
      * a slot whose owner is gone (bl.is_live: the pid is not running, or it is another program since: the process start time differs) or whose file is unreadable AND older than
        ORPHAN_SECS (a creator that died with an empty file) is taken over by a rename to a name of this process alone: one racer wins it, reads the token back, and removes it only
        when it is the stale record it decided on; a fresh slot it caught instead is linked back and the slot left alone.
    RESIDUAL (Parity 2026-11-12, the same class as build_lock's): if that link-back fails because another racer published the slot in the gap, the owner of the caught slot still holds
    it in memory while its file is gone, so one slot can be issued twice: the total can pass the capacity by ONE process at worst (a 700 MB chunk; the RESERVE_MB floor absorbs it)."""

    def __init__(self, directory=None):
        self.dir = Path(directory) if directory else SLOT_DIR
        self.held = []   # [(path, token)]

    def _dead(self, path, data):
        if data is None:
            try:
                return time.time() - path.stat().st_mtime > ORPHAN_SECS   # empty / half file: a creator that died, once it is old enough not to be one still writing
            except OSError:
                return False
        return not bl.is_live(data)

    def _take_over(self, path, data):
        """True when the stale record `data` is gone from `path` and this process may try to publish; False when someone else's live slot was caught (put back)."""
        moved = path.with_name(f"{path.name}.stale.{os.getpid()}.{uuid.uuid4().hex[:8]}")
        try:
            os.replace(str(path), str(moved))
        except OSError:
            return True   # another racer renamed it first: nothing left to take, publish may now succeed or fail
        took = bl._parse(moved)
        same = (took is None and data is None) or (took is not None and data is not None and took["token"] == data["token"])
        if same:
            moved.unlink(missing_ok=True)
            return True
        try:
            os.link(str(moved), str(path))   # a fresh slot of another process: put it back whole
        except OSError:
            pass
        moved.unlink(missing_ok=True)
        return False

    def take(self, n, cap):
        self.dir.mkdir(parents=True, exist_ok=True)
        for k in range(cap):
            if len(self.held) >= n:
                break
            path = self.dir / f"slot{k}"
            mine = _slot_record()
            tmp = path.with_name(f"{path.name}.{os.getpid()}.{mine['token'][:8]}.tmp")
            tmp.write_text(json.dumps(mine), encoding="utf-8")
            try:
                for _ in range(3):
                    if bl._publish(tmp, path):
                        self.held.append((path, mine["token"]))
                        break
                    data = bl._parse(path)
                    if not path.exists() or not self._dead(path, data):
                        if not path.exists():
                            continue   # released between our publish and our read: try again
                        break
                    if not self._take_over(path, data):
                        break
            finally:
                tmp.unlink(missing_ok=True)
        return len(self.held)

    def _drop(self, path, token):
        """Rename to a name of this process alone, read the token back, remove only our own (never read-then-unlink: a takeover between the two lines would delete the new owner's slot)."""
        moved = path.with_name(f"{path.name}.release.{os.getpid()}.{token[:8]}")
        try:
            os.replace(str(path), str(moved))
        except OSError:
            return
        data = bl._parse(moved)
        if data is None or data["token"] == token:
            moved.unlink(missing_ok=True)
            return
        try:
            os.link(str(moved), str(path))   # somebody else's slot: put it back whole
        except OSError:
            pass
        moved.unlink(missing_ok=True)

    def keep(self, n):
        """Hand back all but n (a retry with fewer chunks)."""
        while len(self.held) > n:
            self._drop(*self.held.pop())

    def release(self):
        self.keep(0)


if __name__ == "__main__":   # python tools/assets/bake_ram.py: what this PC would allow (CHUNK_RAM_MB of convert_bitmaps)
    total, free = ram_mb()
    print(f"RAM {total} MB total, {free} MB free, reserve {RESERVE_MB} MB; at 700 MB a process: {afford(700)} now, {capacity(700)} at most", file=sys.stdout)

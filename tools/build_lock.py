"""One build lock for the whole repo (#316 / #317): the launcher's full build and the map editor's Bake cards (the cutscene card bake) write the same assets_build and build folders,
so only one of them may run at a time, from its first step to its last. The lock is the file build/build.lock. A lock whose process is gone (a crash, a closed window) is stale and is
taken over; a live holder is named to whoever asks, with the file's path (so a lock that outlived its build can be deleted by hand). Standard library only: the launcher and the editor
both load it.

    ok, holder = acquire("launcher BUILD")     # ok False: holder is the text "<owner> (pid N, since HH:MM; ...)"
    ... build ...
    release()                                    # only the process that holds it removes it

How it stays right when two processes race (Parity 2026-11-12):
  * The file is never seen half written: the content goes to a temp file of its own first and os.link()s to build/build.lock, an atomic "create with this content, or fail because it exists"
    (Windows without hard links: os.rename, which also fails when the target exists). A reader therefore sees the whole record or nothing.
  * Taking over a stale lock is a rename of that file to a name of this process alone: exactly one racer wins the rename, and it removes the stale file only after it read that file's
    token back and it is the stale one it decided on; if it renamed somebody else's fresh lock it puts it back and refuses.
  * A pid that was reused by another program does not keep a dead build's lock alive: the record carries the process start time, compared with the live process's (Windows).
"""
from __future__ import annotations

import json
import os
import time
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
_held = {}   # lock path -> the token this process wrote when it took the lock (acquire), dropped by release
START_SLACK = 2.0   # seconds between the recorded and the live process start time that still count as the same process


def lock_path(root: Path = ROOT) -> Path:
    return Path(root) / "build" / "build.lock"


def pid_start(pid: int):
    """When the process started (epoch seconds), or None where the platform gives no cheap answer (only Windows is asked: a reused pid is a Windows-session problem here)."""
    if os.name != "nt" or pid <= 0:
        return None
    import ctypes
    from ctypes import wintypes
    kernel = ctypes.windll.kernel32
    kernel.OpenProcess.restype = wintypes.HANDLE
    handle = kernel.OpenProcess(0x1000, False, int(pid))   # PROCESS_QUERY_LIMITED_INFORMATION
    if not handle:
        return None
    try:
        created, ended, kernel_t, user_t = (wintypes.FILETIME() for _ in range(4))
        if not kernel.GetProcessTimes(handle, ctypes.byref(created), ctypes.byref(ended), ctypes.byref(kernel_t), ctypes.byref(user_t)):
            return None
        ticks = (created.dwHighDateTime << 32) | created.dwLowDateTime   # 100 ns since 1601
        return ticks / 1e7 - 11644473600.0
    finally:
        kernel.CloseHandle(handle)


def pid_alive(pid: int) -> bool:
    if pid <= 0:
        return False
    if os.name == "nt":
        import ctypes
        handle = ctypes.windll.kernel32.OpenProcess(0x1000, False, int(pid))   # PROCESS_QUERY_LIMITED_INFORMATION
        if not handle:
            return False
        try:
            code = ctypes.c_ulong()
            ok = ctypes.windll.kernel32.GetExitCodeProcess(handle, ctypes.byref(code))
            return bool(ok) and code.value == 259   # STILL_ACTIVE
        finally:
            ctypes.windll.kernel32.CloseHandle(handle)
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    return True


def _parse(path: Path):
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None
    return data if isinstance(data, dict) and isinstance(data.get("pid"), int) and isinstance(data.get("token"), str) else None


def read(root: Path = ROOT):
    """The lock's record, or None when there is none or it cannot be read."""
    return _parse(lock_path(root))


def is_live(data) -> bool:
    """True when the process the record names is running AND is the same process (a reused pid has another start time)."""
    if not data or not pid_alive(data["pid"]):
        return False
    recorded = data.get("pstart")
    now = pid_start(data["pid"])
    if isinstance(recorded, (int, float)) and now is not None and abs(now - recorded) > START_SLACK:
        return False   # the pid belongs to another program now: the build that wrote this record is gone
    return True


def holder_text(data, root: Path = ROOT) -> str:
    started = time.strftime("%H:%M", time.localtime(data.get("started", 0)))
    return f"{data.get('owner', 'a build')} (pid {data['pid']}, since {started}; if nothing is building, delete {lock_path(root)})"


def holder(root: Path = ROOT):
    """Text naming the live holder, or None when no build holds the lock (a stale lock does not count; this process's own does not either)."""
    data = read(root)
    return holder_text(data, root) if data and data["pid"] != os.getpid() and is_live(data) else None


def _publish(tmp: Path, path: Path) -> bool:
    """Make `path` appear with tmp's whole content, or fail because it exists: True when this call created it."""
    try:
        os.link(str(tmp), str(path))
        return True
    except FileExistsError:
        return False
    except OSError:
        if os.name != "nt":
            raise
        try:
            os.rename(str(tmp), str(path))   # no hard links on this volume: rename fails when the target exists, too
            return True
        except FileExistsError:
            return False
        except OSError:
            return False


def acquire(owner: str, root: Path = ROOT):
    """(True, "") when this process now holds the lock; (False, holder text) when a live process holds it."""
    path = lock_path(root)
    path.parent.mkdir(parents=True, exist_ok=True)
    mine = {"pid": os.getpid(), "owner": owner, "started": int(time.time()), "pstart": pid_start(os.getpid()), "token": uuid.uuid4().hex}
    tmp = path.with_name(f"{path.name}.{os.getpid()}.{mine['token'][:8]}.tmp")
    tmp.write_text(json.dumps(mine), encoding="utf-8")   # the whole record, before it can be seen under the lock's name
    try:
        for _ in range(5):
            if _publish(tmp, path):
                _held[str(path)] = mine["token"]
                return True, ""
            data = read(root)
            if data is not None and (data["pid"] == os.getpid() or is_live(data)):
                return False, holder_text(data, root)   # a live holder (or this process: one build at a time here too)
            # stale or unreadable: take it over. The rename is the race: one racer wins it, the others find nothing to rename and try again.
            moved = path.with_name(f"{path.name}.stale.{os.getpid()}.{mine['token'][:8]}")
            try:
                os.replace(str(path), str(moved))
            except FileNotFoundError:
                continue
            except OSError:
                return False, f"another build (the lock {path} could not be taken over)"
            took = _parse(moved)
            if (took is None and data is None) or (took is not None and data is not None and took["token"] == data["token"]):
                try:
                    moved.unlink()   # the stale one we meant: gone
                except OSError:
                    pass
                continue
            # a fresh lock from another racer slipped in between our read and our rename: put it back and refuse
            try:
                os.link(str(moved), str(path))
            except OSError:
                pass
            try:
                moved.unlink()
            except OSError:
                pass
            return False, holder_text(took, root) if took else f"another build (see {path})"
        return False, f"another build (the lock {path} could not be taken)"
    finally:
        try:
            tmp.unlink()
        except OSError:
            pass


def lost(root: Path = ROOT):
    """None while this process still holds the lock it took (build/build.lock carries ITS token); else the text that says the build must stop. This is DETECTION, not prevention:
    a lock that was renamed away in someone else's takeover and then published by a third racer (Parity 2026-11-12) no longer carries our token, and the build that took it stops
    at its next step boundary and says so; a second build can therefore run until the step in progress ends (bounded to ONE step). Nothing taken here (no acquire): None."""
    mine = _held.get(str(lock_path(root)))
    if mine is None:
        return None
    data = read(root)
    if data is not None and data["token"] == mine:
        return None
    now = f" ({holder_text(data, root)} holds it now)" if data else " (there is no lock file now)"
    return f"{lock_path(root)} no longer carries this build's token{now}: another build took the lock, so this one stops here instead of building beside it."


def release(root: Path = ROOT) -> bool:
    """Give the lock back. Never read-then-unlink (a takeover between the two lines would delete the NEW holder's lock): the file is renamed to a name of this process alone first, then
    its token is read back; it is removed only when it carries OUR token. Another build's lock that the rename caught is linked back (False: ours was lost, see lost()). The token
    is dropped either way. If a third racer publishes between our rename and that link-back, the link fails and the other build's lock is LOST: that build finds out at its next step boundary (lost())."""
    mine = _held.pop(str(lock_path(root)), None)
    if mine is None:
        return False
    path = lock_path(root)
    moved = path.with_name(f"{path.name}.release.{os.getpid()}.{mine[:8]}")
    try:
        os.replace(str(path), str(moved))
    except OSError:
        return False   # no lock file: it was lost
    data = _parse(moved)
    if data is not None and data["token"] == mine:
        try:
            moved.unlink()
        except OSError:
            pass
        return True
    try:
        os.link(str(moved), str(path))   # somebody else's lock: put it back whole
    except OSError:
        pass
    try:
        moved.unlink()
    except OSError:
        pass
    return False

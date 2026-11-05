"""Bake CPU cap, so a rebake leaves the desktop usable. TOTAL threads across ALL parallel bake processes <= logical - reserve, reserve 2 unless the key says otherwise.
config/config.local key BAKE_RESERVE_THREADS (or the environment, which wins): logical threads a bake leaves free; unset = 2 (her rule, 2026-11-03: full speed; 2026-11-04: High priority). At least 1 worker always.
apply(width) at a tool's entry point: width = bake processes running at once; each gets budget // width threads (NUMBA / OMP / OPENBLAS, never raised above that by a caller's value),
BAKE_WIDTH is exported so child tools (convert_audio --jobs, ambient_bank, ffmpeg pools) take the same share. Each tool sets HIGH priority itself (Windows passes only thread counts down, not High). All inherited by child processes."""
import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
KEY = "BAKE_RESERVE_THREADS"
WIDTH_VAR = "BAKE_WIDTH"
DEFAULT_RESERVE = 2
THREAD_VARS = ("NUMBA_NUM_THREADS", "OMP_NUM_THREADS", "OPENBLAS_NUM_THREADS")


def configured(env=None, config_path=None):
    """The key's text: the environment, else config/config.local; None when unset or empty."""
    env = os.environ if env is None else env
    if env.get(KEY):
        return env[KEY]
    path = ROOT / "config" / "config.local" if config_path is None else Path(config_path)
    if path.exists():
        for line in path.read_text(encoding="utf-8").splitlines():
            k, sep, v = line.strip().partition("=")
            if sep and k.strip() == KEY and v.strip():
                return v.strip()
    return None


def budget(logical=None, reserve=None):
    """Threads all bake processes together may use. reserve: the key's text or None. A bad value is an error, never a silent full-load bake."""
    logical = logical or os.cpu_count() or 4
    text = configured() if reserve is None else reserve
    kept = DEFAULT_RESERVE if text is None else int(text)
    if kept < 0:
        raise ValueError(f"{KEY} {text}: negative")
    return max(1, logical - kept)


def current_width(env=None):
    env = os.environ if env is None else env
    try:
        return max(1, int(env.get(WIDTH_VAR) or 1))
    except ValueError:
        return 1


def worker_threads(logical=None, reserve=None, width=None):
    """This process's share of the budget: budget // bake processes at once (width, else the BAKE_WIDTH a parent tool exported)."""
    return max(1, budget(logical, reserve) // max(1, width or current_width()))


def plan(jobs, logical=None, reserve=None):
    """(width, threads each) for `jobs` wanted in parallel: width never above the budget, width * threads <= budget."""
    total = budget(logical, reserve)
    width = max(1, min(jobs, total))
    return width, total // width


def raise_priority():
    """HIGH priority class for this process (Windows only; her order 2026-11-04: Windows does not pass High to a child, so every bake tool sets it itself at its entry)."""
    if os.name != "nt":
        return
    try:
        import ctypes
        from ctypes import wintypes
        k32 = ctypes.WinDLL("kernel32", use_last_error=True)
        k32.GetCurrentProcess.restype = wintypes.HANDLE   # the pseudo handle is -1: a default int argument would cut it to 32 bits
        k32.SetPriorityClass.argtypes = [wintypes.HANDLE, wintypes.DWORD]
        k32.SetPriorityClass(k32.GetCurrentProcess(), 0x80)   # HIGH_PRIORITY_CLASS
    except Exception:
        pass


def leave_cores_free():
    """Pin this process (and so every child, affinity is inherited) to the first budget() logical processors: the last BAKE_RESERVE_THREADS stay idle for the desktop.
    Her order 2026-11-04: a thread count alone did not keep two cores free once the bake ran at High priority (30 busy threads moved over all 32)."""
    if os.name != "nt":
        return
    logical = os.cpu_count() or 0
    keep = budget(logical)
    if logical <= keep or logical > 64:
        return
    try:
        import ctypes
        from ctypes import wintypes
        k32 = ctypes.WinDLL("kernel32", use_last_error=True)
        k32.GetCurrentProcess.restype = wintypes.HANDLE
        k32.SetProcessAffinityMask.argtypes = [wintypes.HANDLE, ctypes.c_size_t]
        k32.SetProcessAffinityMask(k32.GetCurrentProcess(), (1 << keep) - 1)
    except Exception:
        pass


def apply(env=None, width=None):
    """Entry point of a bake tool: thread counts for the libraries (a caller's value may lower, never raise, the share), HIGH priority (her order 2026-11-04). Returns the share."""
    env = os.environ if env is None else env
    if env is os.environ:
        raise_priority()
        leave_cores_free()
    width = max(width or 1, current_width(env))
    env[WIDTH_VAR] = str(width)
    n = worker_threads(width=width)
    for name in THREAD_VARS:
        try:
            have = int(env.get(name) or n)
        except ValueError:
            have = n
        env[name] = str(max(1, min(have, n)))
    if "numba" in sys.modules:   # imported before the entry point ran: the variable came too late
        numba = sys.modules["numba"]
        numba.set_num_threads(min(n, numba.config.NUMBA_NUM_THREADS))
    return n


if __name__ == "__main__":   # build-game.ps1: `bake_limits.py budget` prints the total thread budget
    print(budget())

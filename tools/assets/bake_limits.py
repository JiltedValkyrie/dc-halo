"""Bake CPU cap, so a rebake leaves the desktop usable. config/config.local key BAKE_RESERVE_THREADS (or the environment, which wins): logical threads a bake leaves free.
Unset: max(2, logical / 16). At least 1 worker always. apply() at a tool's entry point: NUMBA / OMP / OPENBLAS thread counts and BelowNormal priority, both inherited by child processes.
The cap is per process: maps baked at once each get it, so BelowNormal is what keeps the machine responsive then."""
import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
KEY = "BAKE_RESERVE_THREADS"
BELOW_NORMAL_PRIORITY_CLASS = 0x00004000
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


def worker_threads(logical=None, reserve=None):
    """Worker threads a bake may use. reserve: the key's text or None. A bad value is an error, never a silent full-load bake."""
    logical = logical or os.cpu_count() or 4
    text = configured() if reserve is None else reserve
    kept = max(2, logical // 16) if text is None else int(text)
    if kept < 0:
        raise ValueError(f"{KEY} {text}: negative")
    return max(1, logical - kept)


def apply(env=None):
    """Entry point of a bake tool: thread counts for the libraries (a value already set stays) and BelowNormal priority. Returns the worker count."""
    env = os.environ if env is None else env
    n = worker_threads()
    for name in THREAD_VARS:
        env.setdefault(name, str(n))
    if "numba" in sys.modules:   # imported before the entry point ran: the variable came too late
        numba = sys.modules["numba"]
        numba.set_num_threads(min(n, numba.config.NUMBA_NUM_THREADS))
    if os.name == "nt":
        import ctypes
        kernel = ctypes.windll.kernel32
        kernel.GetCurrentProcess.restype = ctypes.c_void_p
        kernel.SetPriorityClass.argtypes = (ctypes.c_void_p, ctypes.c_uint32)
        kernel.SetPriorityClass(kernel.GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS)
    return n

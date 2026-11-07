"""Launcher CPU cores (Junior, scope by Senior and Lead): pure functions, no Tk.

The player picks how many logical cores a build may use; the launcher writes it as BAKE_RESERVE_THREADS (logical - chosen) in config/config.local,
kos_env forwards every cfg key to the build, tools/assets/bake_limits.py reads the environment first.
launcher/controller.py plugs these into the Build page; the three keys are listed in launcher.py OPTION_KEYS."""
from __future__ import annotations

import os

RESERVE_KEY = "BAKE_RESERVE_THREADS"
LAST_SECONDS_KEY = "LAST_BUILD_SECONDS"
LAST_CORES_KEY = "LAST_BUILD_CORES"
GROUP_LIMIT = 64   # bake_limits does not pin above 64 logical processors


def _popcount(mask):
    return bin(int(mask)).count("1")


def _windows_counts(kernel32):
    """(active processors over every group, popcount of this process's affinity mask) from a kernel32-like object; raises on any API failure."""
    import ctypes
    active = int(kernel32.GetActiveProcessorCount(0xFFFF))   # ALL_PROCESSOR_GROUPS
    proc, system = ctypes.c_size_t(0), ctypes.c_size_t(0)
    if not kernel32.GetProcessAffinityMask(kernel32.GetCurrentProcess(), ctypes.byref(proc), ctypes.byref(system)):
        raise OSError("GetProcessAffinityMask failed")
    return active, _popcount(proc.value)


def detect_logical_cores(kernel32=None, cpu_count=None) -> int:
    """Logical cores this process may use: the smaller of GetActiveProcessorCount(all groups) and the popcount of its own affinity mask;
    os.cpu_count() when the API is missing or fails; never below 1. Above 64 (several processor groups; the mask covers one group) the real active count is returned (callers use budget_range)."""
    fallback = cpu_count if cpu_count is not None else os.cpu_count()
    try:
        if kernel32 is None:
            import ctypes
            kernel32 = ctypes.windll.kernel32   # AttributeError off Windows -> fallback
        active, affinity = _windows_counts(kernel32)
        if active > GROUP_LIMIT:   # several processor groups: the affinity mask covers one group only, so it cannot be compared; the real count
            return active
        counts = [n for n in (active, affinity) if n > 0]
        if counts:
            return max(1, min(counts))
    except (AttributeError, OSError, ValueError, TypeError):
        pass
    return max(1, int(fallback or 1))


def recommend_threads(logical) -> int:
    """12 or more: all but 4; 6..11: all but 2; fewer: all but 1; at least 1."""
    logical = max(1, int(logical))
    keep = 4 if logical >= 12 else 2 if logical >= 6 else 1
    return max(1, logical - keep)


def _clamp(value, low, high):
    return max(low, min(high, value))


def bake_logical_cores(cpu_count=None) -> int:
    """The count tools/assets/bake_limits.py takes the reserve from (os.cpu_count()): every logical processor, whatever this process's affinity mask says."""
    n = cpu_count if cpu_count is not None else os.cpu_count()
    return max(1, int(n or 1))


def reserve_for(logical, chosen, bake_logical=None) -> int:
    """The BAKE_RESERVE_THREADS value that leaves `chosen` cores to the build (chosen clamped to 1..logical). The reserve is counted from
    bake_logical (bake_limits' os.cpu_count(), default: logical), so that bake_limits.budget() = bake_logical - reserve = chosen exactly."""
    logical = max(1, int(logical))
    bake = max(logical, int(bake_logical or logical))
    return bake - _clamp(int(chosen), 1, logical)


def chosen_threads(cfg, logical, bake_logical=None) -> int:
    """Cores the settings screen shows: a saved BAKE_RESERVE_THREADS wins (logical - reserve, clamped 1..logical); no key, empty or bad or
    negative text -> recommend_threads. (bake_limits itself reserves 2 when the key is unset; a player with no saved key sees the recommendation.)"""
    logical = max(1, int(logical))
    text = str((cfg or {}).get(RESERVE_KEY, "")).strip()
    if text:
        try:
            reserve = int(text)
        except ValueError:
            reserve = -1
        if reserve >= 0:
            return _clamp(max(logical, int(bake_logical or logical)) - reserve, 1, logical)
    return recommend_threads(logical)


def set_threads(cfg, chosen, logical, bake_logical=None):
    """cfg with RESERVE_KEY set for `chosen` cores; every other key untouched; the argument is not modified."""
    out = dict(cfg or {})
    out[RESERVE_KEY] = str(reserve_for(logical, chosen, bake_logical))
    return out


def budget_range(logical):
    """(lowest, highest) the control offers, and a note for the settings screen ('' when none)."""
    logical = max(1, int(logical))
    high = min(logical, GROUP_LIMIT)
    note = "" if logical <= GROUP_LIMIT else f"This PC has {logical} logical cores; builds use at most {GROUP_LIMIT} of them."
    return (1, high), note


def format_last_build(seconds, cores) -> str:
    """'1 h 32 min, 28 cores' / '45 min, 1 core' / '2 h, 8 cores' / '59 s, 4 cores'."""
    seconds = max(0, int(seconds))
    cores = max(1, int(cores))
    if seconds < 60:
        span = f"{seconds} s"
    else:
        minutes = seconds // 60
        hours, rest = divmod(minutes, 60)
        span = f"{minutes} min" if hours == 0 else f"{hours} h" if rest == 0 else f"{hours} h {rest} min"
    return f"{span}, {cores} core{'' if cores == 1 else 's'}"


def record_last_build(cfg, seconds, cores, ok=True):
    """cfg with the finished build's measured time and cores; only a successful build records (a failed one returns the cfg unchanged)."""
    out = dict(cfg or {})
    if ok:
        out[LAST_SECONDS_KEY] = str(max(0, int(seconds)))
        out[LAST_CORES_KEY] = str(max(1, int(cores)))
    return out


def last_build_text(cfg):
    """The settings line, or None before the first successful build (either key missing or not a number)."""
    try:
        seconds, cores = int(str(cfg.get(LAST_SECONDS_KEY, "")).strip()), int(str(cfg.get(LAST_CORES_KEY, "")).strip())
    except (ValueError, AttributeError):
        return None
    return format_last_build(seconds, cores)

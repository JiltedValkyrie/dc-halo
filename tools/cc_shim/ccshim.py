"""gcc-compatible launcher for the host C tests.

Order of the compiler it runs (first hit wins):
  1. HOST_GCC env var: full path to a gcc executable (env wins over config).
  2. MINGW_BIN env var or the MINGW_BIN key of config/config.local: the bin dir of a real gcc (MinGW-w64 / MSYS2 mingw64).
  3. Fallback: `zig cc` from the ziglang wheel (clang, not gcc: -Werror can trip on clang-only warnings).

The config root is DC_HALO_ROOT (set by tools/setup_cc_venv.ps1 in the venv), else the nearest parent of the
working directory that holds config/config.local. config.local is read with the same KEY=VALUE convention as the other tools.
"""
import os
import subprocess
import sys


def _config_root():
    root = os.environ.get("DC_HALO_ROOT")
    if root:
        return root
    here = os.path.abspath(os.getcwd())
    while True:
        if os.path.isfile(os.path.join(here, "config", "config.local")):
            return here
        parent = os.path.dirname(here)
        if parent == here:
            return None
        here = parent


def _config_value(key):
    root = _config_root()
    if not root:
        return None
    path = os.path.join(root, "config", "config.local")
    if not os.path.isfile(path):
        return None
    with open(path, encoding="utf-8", errors="replace") as fh:
        for line in fh:
            if line.startswith("#") or "=" not in line:
                continue
            k, v = line.split("=", 1)
            if k.strip() == key:
                return v.strip() or None
    return None


def _real_gcc():
    """(exe path, extra PATH dir or None) of a real gcc, or (None, None) to fall back to zig."""
    exe = os.environ.get("HOST_GCC") or _config_value("HOST_GCC")
    if exe and os.path.isfile(exe):
        return exe, os.path.dirname(exe)
    bindir = os.environ.get("MINGW_BIN") or _config_value("MINGW_BIN")
    if bindir:
        for name in ("gcc.exe", "gcc"):
            cand = os.path.join(bindir, name)
            if os.path.isfile(cand):
                return cand, bindir
    return None, None


def main():
    exe, bindir = _real_gcc()
    if exe is None:
        sys.exit(subprocess.call([sys.executable, "-m", "ziglang", "cc"] + sys.argv[1:]))
    env = dict(os.environ)
    # the MinGW runtime DLLs live beside gcc.exe: put that dir first on PATH for the child
    env["PATH"] = bindir + os.pathsep + env.get("PATH", "")
    sys.exit(subprocess.call([exe] + sys.argv[1:], env=env))


if __name__ == "__main__":
    main()

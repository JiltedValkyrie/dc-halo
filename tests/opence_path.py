"""Where the OpenCE checkout is, for the tests (and the tools) that read OpenCE's own source text.

The path is never written into the repository. It comes from, in order:
  1. the environment variable OPENCE_SOURCE
  2. the OPENCE_SOURCE=... line of config/config.local (git-ignored, KEY=value lines like the launcher writes)
Neither set, or the folder missing: opence_source() returns None and a test skips with UNAVAILABLE.
OPENCE_SOURCE names the checkout's source folder (the one holding units/, physics/, ai/ ...).
"""
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CONFIG = ROOT / "config" / "config.local"
UNAVAILABLE = ("OpenCE source unavailable: set OPENCE_SOURCE (environment, or config/config.local) "
               "to the OpenCE checkout's source folder")


def config_value(key, config=None):
    """KEY from the environment, else from config/config.local; None when neither has a non-empty value."""
    value = os.environ.get(key, "").strip()
    if value:
        return value
    try:
        lines = Path(config or CONFIG).read_text(encoding="utf-8", errors="replace").splitlines()
    except OSError:
        return None
    for line in lines:
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        k, v = line.split("=", 1)
        if k.strip() == key and v.strip():
            return v.strip()
    return None


def opence_source():
    """The OpenCE source folder as a Path, or None when it is not configured or not on this machine."""
    value = config_value("OPENCE_SOURCE")
    if not value:
        return None
    path = Path(value)
    return path if path.is_dir() else None


def opence_file(relative):
    """OPENCE_SOURCE / relative when that file exists, else None."""
    base = opence_source()
    if base is None:
        return None
    path = base / relative
    return path if path.exists() else None

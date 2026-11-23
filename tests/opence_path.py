"""Where the OpenCE checkout is, for the tests (and the tools) that read OpenCE's own source text.

The path is never written into the repository. It comes from, in order:
  1. the environment variable OPENCE_SOURCE
  2. the OPENCE_SOURCE=... line of config/config.local (git-ignored, KEY=value lines like the launcher writes)
Neither set, or the folder missing: opence_source() returns None and a test skips with UNAVAILABLE.
OPENCE_SOURCE names the checkout's source folder (the one holding units/, physics/, ai/ ...).
"""
import os
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
PIN = "899219cc0a14b03bc12f0517a1e9ee4c37158af8"   # the OpenCE commit native oracles and directory dependencies read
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


def native_path(path):
    """A path git printed, in the form this Python opens. MSYS2's git (make's PATH puts /usr/bin first) is a Cygwin program: --show-toplevel comes back as /d/work/x, which Python
    on Windows reads as the folder d on drive D. Other forms (and every other OS) pass through."""
    match = re.match(r"^/([A-Za-z])(/.*)?$", path)
    if os.name == "nt" and match:
        return match.group(1).upper() + ":" + (match.group(2) or "/")
    return path


def fresh_clone_checkout():
    """third_party/OpenCE when it is there: the checkout tools/fresh_deps.py makes (the pinned commit fetched into it, no checkout; build-game.ps1
    sets OPENCE_SOURCE to it). Only the pinned-revision oracle reads it: the lobby and content tests run on a fresh clone without config/config.local."""
    path = ROOT / "third_party" / "OpenCE"
    return str(path) if path.is_dir() else None


def pinned_opence(revision=PIN):
    """The OpenCE checkout's root as a str when it holds the pinned commit, else None (the caller skips).

    OPENCE_SOURCE (environment, config/config.local) first, else third_party/OpenCE (fresh_clone_checkout). Git objects only, so the working
    tree may sit at any commit. OPENCE_SOURCE may name the checkout or its source folder."""
    value = config_value("OPENCE_SOURCE") or fresh_clone_checkout()
    if not value or not Path(value).is_dir():
        return None
    git = ["git", "-c", "safe.directory=*", "-C", value]
    try:
        root = subprocess.run(git + ["rev-parse", "--show-toplevel"], capture_output=True, text=True, timeout=30)
        held = subprocess.run(git + ["cat-file", "-e", revision + "^0"], capture_output=True, timeout=30)   # ^{commit}: brace-expanded by MSYS2 git (#313)
    except (OSError, subprocess.SubprocessError):
        return None
    if root.returncode or held.returncode:
        return None
    return native_path(root.stdout.strip())

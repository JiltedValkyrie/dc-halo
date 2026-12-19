"""Build lock check for the map editor.

The launcher's full build writes the same assets_build and build folders, so the editor refuses to
switch map while one runs (tools/build_lock.py).
"""
from __future__ import annotations

import importlib.util
from pathlib import Path

from . import ROOT

_LOCK_MODULE = []


def _build_lock_module():
    """tools/build_lock.py, loaded once: the lock token lives in the module, so every call must see the same one."""
    if not _LOCK_MODULE:
        path = Path(__file__).resolve().parents[1] / "build_lock.py"
        spec = importlib.util.spec_from_file_location("dce_build_lock", path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        _LOCK_MODULE.append(module)
    return _LOCK_MODULE[0]


def build_lock_holder(root: Path = ROOT):
    """Text naming the live build that holds the one build lock, or None."""
    return _build_lock_module().holder(root)

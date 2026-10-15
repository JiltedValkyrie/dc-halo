"""Halo Dreamcast map editor: headless core (formats, catalog, timeline, camera) plus the Qt/GL front end.

The core modules (paths, formats, catalog, timeline, camera) use numpy only: no Qt, no OpenGL. They read the files the
Dreamcast build writes (assets_build/a10) through the converters' own readers in tools/assets, so the editor shows what
the Dreamcast draws, not a second interpretation.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ASSET_TOOLS = ROOT / "tools" / "assets"


def ensure_asset_tools():
    """Put tools/assets on sys.path once (the converters import each other by bare name)."""
    path = str(ASSET_TOOLS)
    if path not in sys.path:
        sys.path.insert(0, path)
    return ASSET_TOOLS

#!/usr/bin/env python3
"""The Tk cutscene editor was replaced by the PySide6 map editor (tools/mapeditor). This shim keeps the old command working."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

if __name__ == "__main__":
    print("tools/cutscene_editor.py has been replaced by the map editor (tools/mapeditor); starting it.", file=sys.stderr)
    from tools.mapeditor.__main__ import run
    sys.exit(run())

"""python tools/mapeditor/main.py  - the same editor without -m (puts the project root on sys.path first)."""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
# Running a file puts its own folder first on sys.path; its module names (state, bake, paths, ...) must not shadow anything.
sys.path[:] = [p for p in sys.path if Path(p or ".").resolve() != HERE]
sys.path.insert(0, str(ROOT))

if __name__ == "__main__":
    from tools.mapeditor.__main__ import run
    sys.exit(run())

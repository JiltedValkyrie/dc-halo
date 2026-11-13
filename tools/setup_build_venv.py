"""Make the build Python: tools/bin/build-venv (gitignored) holding the asset tools' packages, so a fresh checkout builds without
touching the system Python. Standard library only, so any Python 3.10+ can run it.

    python tools/setup_build_venv.py            create the venv when missing, install requirements.txt, print the venv's python

Idempotent: a venv that already imports every package is left alone (no network). numba is optional (the bake is several times
faster with it and byte identical without), so a failed numba install only prints a line. Nothing is ever deleted.
"""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VENV = ROOT / "tools" / "bin" / "build-venv"
REQUIRED = (("numpy", "numpy"), ("PIL", "Pillow>=12.3"), ("pymeshlab", "pymeshlab"))
OPTIONAL = (("numba", "numba"),)


def venv_python():
    return VENV / ("Scripts/python.exe" if sys.platform == "win32" else "bin/python")


def has(py, module):
    return subprocess.call([str(py), "-c", f"import {module}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) == 0


def main():
    py = venv_python()
    if not py.is_file():
        print(f"Creating the build Python at {VENV} ...", flush=True)
        code = subprocess.call([sys.executable, "-m", "venv", str(VENV)])
        if code or not py.is_file():
            print("Could not create the virtual environment (python -m venv failed).", file=sys.stderr)
            return code or 1
    missing = [pkg for module, pkg in REQUIRED if not has(py, module)]
    if missing:
        print("Installing " + ", ".join(missing) + " into the build Python ...", flush=True)
        code = subprocess.call([str(py), "-m", "pip", "install", *missing])
        if code:
            print("pip could not install the required packages (offline?). Run: " + f"{py} -m pip install " + " ".join(missing), file=sys.stderr)
            return code
    for module, pkg in OPTIONAL:
        if not has(py, module):
            print(f"Installing {pkg} (optional, makes the bake faster) ...", flush=True)
            if subprocess.call([str(py), "-m", "pip", "install", pkg]):
                print(f"{pkg} was not installed: the bake falls back to NumPy (slower, same output).", flush=True)
    print(f"Build Python ready: {py}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())

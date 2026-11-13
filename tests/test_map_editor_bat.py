"""dce-map-editor.bat first start (#317): a missing Python package (PySide6-Essentials, PyOpenGL, numpy, pillow) is offered ONCE as one pip install, then the editor starts.
Source pins for the wording and the single pip line, and a Windows run with a fake `py` (a .bat on PATH that answers like Python 3) for the three paths: packages there, packages
missing and accepted, packages missing and declined."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BAT = (ROOT / "dce-map-editor.bat").read_text(encoding="utf-8")
PIP = "python -m pip install PySide6-Essentials PyOpenGL numpy pillow"

# the stand-in `py -3`: probes answer 0, the package probe answers 1 until the pip line ran, the pip line and the editor start are logged
FAKE_PY = r"""@echo off
echo %* >> "%FAKE_LOG%"
if "%~2"=="-m" if "%~3"=="pip" (echo x> "%FAKE_DONE%" & exit /b 0)
if "%~3"=="import sys" exit /b 0
if "%~3"=="import PySide6, OpenGL, numpy, PIL" (if exist "%FAKE_DONE%" (exit /b 0) else (exit /b 1))
exit /b 0
"""


class MapEditorBat(unittest.TestCase):
    def test_source_pins(self):
        self.assertEqual(BAT.count("-m pip install"), 3)   # the offer text, the one command, the by-hand hint after a failure
        self.assertIn("py -3 -c", BAT)       # each candidate is RUN: the Microsoft Store stub is on PATH and fails here
        self.assertIn("python -c", BAT)
        self.assertNotIn("where ", BAT)
        self.assertIn("import PySide6, OpenGL, numpy, PIL", BAT)
        self.assertIn("PySide6-Essentials PyOpenGL numpy pillow", BAT)
        self.assertIn("call %PY% -m tools.mapeditor %*", BAT)
        self.assertEqual(BAT.count("call %PY% -m pip install PySide6-Essentials PyOpenGL numpy pillow"), 1)   # ONE pip question, one pip line
        self.assertNotIn("choice", BAT)      # set /p reads the answer from stdin, so the test can drive it

    def run_bat(self, answer, packages_there=False):
        if os.name != "nt":
            self.skipTest("Windows batch file")
        with tempfile.TemporaryDirectory(prefix="mapeditor bat ") as tmp:
            tmp = Path(tmp)
            (tmp / "py.bat").write_text(FAKE_PY, encoding="ascii")
            bat = tmp / "dce-map-editor.bat"
            bat.write_text(BAT.replace("\r\n", "\n").replace("\n", "\r\n"), encoding="ascii")
            log, done = tmp / "log.txt", tmp / "done.txt"
            if packages_there:
                done.write_text("x", encoding="ascii")
            env = {**os.environ, "PATH": str(tmp) + os.pathsep + os.environ.get("PATH", ""), "FAKE_LOG": str(log), "FAKE_DONE": str(done)}
            r = subprocess.run(["cmd", "/c", str(bat)], input=answer, env=env, capture_output=True, text=True, timeout=60, creationflags=0x08000000, cwd=tmp)
            return r, log.read_text(encoding="ascii") if log.exists() else ""

    def test_packages_there_starts_the_editor_with_no_question(self):
        r, log = self.run_bat("", packages_there=True)
        self.assertNotIn("pip install", log)
        self.assertIn("-m tools.mapeditor", log)
        self.assertNotIn("Install them now", r.stdout)

    def test_missing_accepted_runs_one_pip_install_then_the_editor(self):
        r, log = self.run_bat("Y\r\n")
        self.assertIn("Install them now", r.stdout)
        self.assertEqual(log.count("-m pip install PySide6-Essentials PyOpenGL numpy pillow"), 1)
        self.assertLess(log.index("-m pip install"), log.index("-m tools.mapeditor"))

    def test_missing_declined_installs_nothing_and_does_not_start(self):
        r, log = self.run_bat("N\r\n")
        self.assertNotIn("pip install", log)
        self.assertNotIn("-m tools.mapeditor", log)
        self.assertEqual(r.returncode, 1)


if __name__ == "__main__":
    unittest.main()

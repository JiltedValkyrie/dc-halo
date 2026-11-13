"""dc-halo.bat with `--page NAME` (#316c, the map editor's Build game opens it): the window starts with pythonw.exe beside the Python the bat resolved (no console beside the launcher's
own window), python.exe stays the fallback, and a terminal command (status, build, ...) keeps python.exe because its output is the point. Real bat, real Python, a fake launcher.py that
writes which interpreter ran it and its arguments. Windows only."""
import os
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BAT = (ROOT / "dc-halo.bat").read_text(encoding="utf-8")
FAKE = "import sys\nopen(sys.argv[1] if False else __file__ + '.out', 'w').write(sys.executable + '|' + ' '.join(sys.argv[1:]))\n"


class Pins(unittest.TestCase):
    def test_source(self):
        self.assertIn('if /i "%~1"=="--page" goto run_window', BAT)
        self.assertIn("pythonw.exe", BAT)
        self.assertIn('start "" "%PYW%" "%~dp0launcher\\launcher.py" %*', BAT)
        self.assertIn(":run_window_python", BAT)          # python.exe is the fallback
        self.assertEqual(BAT.count('%PY% "%~dp0launcher\\launcher.py" %*'), 2)   # a terminal command and the fallback
        self.assertNotIn("pythonw", BAT.split(":run_launcher")[1].split(":run_window")[0])   # the terminal path never takes pythonw


@unittest.skipUnless(os.name == "nt", "Windows batch file")
class Run(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="dc halo bat ")
        self.addCleanup(self.tmp.cleanup)
        self.repo = Path(self.tmp.name)
        (self.repo / "launcher").mkdir()
        (self.repo / "launcher" / "launcher.py").write_text(FAKE, encoding="utf-8")
        (self.repo / "dc-halo.bat").write_text(BAT.replace("\r\n", "\n").replace("\n", "\r\n"), encoding="ascii")
        self.out = self.repo / "launcher" / "launcher.py.out"
        found = None
        for cmd in (["py", "-3"], ["python"]):   # the bat's own order
            try:
                probe = subprocess.run([*cmd, "-c", "import sys; print(sys.executable)"], capture_output=True, text=True, creationflags=0x08000000)
            except OSError:
                continue
            if probe.returncode == 0 and probe.stdout.strip():
                found = probe.stdout.strip().splitlines()[-1]
                break
        if not found:
            self.skipTest("no Python 3 here")
        self.python = Path(found)

    def run_bat(self, *args):
        subprocess.run(["cmd", "/c", str(self.repo / "dc-halo.bat"), *args], capture_output=True, text=True, stdin=subprocess.DEVNULL, timeout=60, creationflags=0x08000000, cwd=self.repo)
        deadline = time.time() + 15
        while time.time() < deadline and not self.out.exists():
            time.sleep(0.05)
        self.assertTrue(self.out.exists(), "the launcher stand-in did not run")
        time.sleep(0.1)
        return self.out.read_text(encoding="utf-8").split("|", 1)

    def test_the_window_uses_pythonw_beside_python(self):
        if not self.python.with_name("pythonw.exe").is_file():
            self.skipTest("no pythonw.exe beside this Python")
        who, args = self.run_bat("--page", "build")
        self.assertEqual(Path(who).name.lower(), "pythonw.exe")
        self.assertEqual(args, "--page build")

    def test_a_terminal_command_keeps_python_exe(self):
        who, args = self.run_bat("status")
        self.assertEqual(Path(who).name.lower(), "python.exe")
        self.assertEqual(args, "status")


if __name__ == "__main__":
    unittest.main()

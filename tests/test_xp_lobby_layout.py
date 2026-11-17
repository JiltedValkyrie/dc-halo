"""The crossplay lobby's compact roster past two players (src/menu_xp_lobby.h): geometry for 3..8 players, free for all and
Team Slayer. Run: python3 -m unittest tests.test_xp_lobby_layout"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class LobbyLayout(unittest.TestCase):
    def test_layout(self):
        if not CC:
            self.skipTest("needs a host compiler")
        for flags in (["-O2"], ["-O1", "-g", "-fsanitize=address,undefined"]):
            with tempfile.TemporaryDirectory(prefix="xp-lobby-") as tmp:
                exe = Path(tmp) / "t.exe"
                subprocess.run([CC, "-std=c11", "-Wall", "-Wextra", "-Werror", *flags, "-I", str(ROOT / "src"),
                                str(ROOT / "tests/xp_lobby_layout_test.c"), "-o", str(exe)], check=True, timeout=60)
                run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("xp_lobby_layout: 0 failures", run.stdout)


if __name__ == "__main__":
    unittest.main()

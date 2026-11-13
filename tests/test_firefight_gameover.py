"""FIREFIGHT's all-dead screen (src/firefight_gameover.h): the host C test and the pins of the level hooks."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class GameOverTests(unittest.TestCase):
    def test_buttons_state_machine(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), "-I", str(ROOT / "third_party/sh4der-core/include"), "-I", str(ROOT / "third_party/sh4dow-dc/include"),
                            str(ROOT / "tests/firefight_gameover_test.c"), str(ROOT / "src/menu_widgets.c"), str(ROOT / "src/lang.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout
        self.assertIn("firefight_gameover_test: ok", out)

    def test_the_level_hooks(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        for needle in ('#include "firefight_gameover.h"', "ffgo_open(&ff_gameover, a_held, b_held, ff_nav);", "ffgo_update(&ff_gameover, dt, accept, back, ff_nav)",
                       "if (chosen == FFGO_RETRY) ff.retry = 1;", "if (ff.gameover_buttons) ffgo_draw(gallery_mw(), &ff_gameover);",
                       "if(ff.retry) { paused=5;break; }"):
            self.assertIn(needle, level, needle)
        # RETRY is the status 5 fresh run of level_firefight (a death was one before this screen existed)
        self.assertIn("if (status == 5) continue;", level)


if __name__ == "__main__":
    unittest.main()

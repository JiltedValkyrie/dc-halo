"""The a10 tutorial's look prompts: every control scheme turns the camera and latches the four look directions (tests/look_latch_test.c), and the real a10
opening script, stepped on the host with long and short frames, leaves no input or camera block up while the look prompt shows (tests/opening_look_probe.c)."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DCCP = ROOT / "assets_build/a10/campaign/a10.dccp"


def build(test, sources, tmp, extra=()):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    exe = Path(tmp) / "t.exe"
    subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                    str(ROOT / "tests" / test), *[str(ROOT / "src" / s) for s in sources], "-lm", "-o", str(exe), *extra], check=True)
    return exe


class LookLatchTests(unittest.TestCase):
    def test_every_scheme_looks_and_latches(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = subprocess.run([str(build("look_latch_test.c", ["controls.c"], tmp))], capture_output=True, text=True, check=True).stdout
        self.assertIn("look_latch_test: ok", out)

    def test_pause_menu_scheme_switch_applies_next_frame(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = subprocess.run([str(build("look_scheme_switch_test.c", ["menu.c", "lang.c", "controls.c", "map.c"], tmp))], capture_output=True, text=True, check=True).stdout
        self.assertIn("look_scheme_switch_test: ok", out)

    def test_opening_script_leaves_no_look_block(self):
        if not DCCP.exists():
            self.skipTest("assets_build/a10/campaign/a10.dccp missing")
        with tempfile.TemporaryDirectory() as tmp:
            exe = build("opening_look_probe.c", ["campaign.c"], tmp)
            for dt in ("0.0333333", "0.1"):
                out = subprocess.run([str(exe), str(DCCP), dt, "1"], capture_output=True, text=True, check=True).stdout
                help_lines = [l for l in out.splitlines() if "HELP TEXT" in l]
                self.assertTrue(help_lines, out)
                for line in help_lines:   # the look prompt: the camera script holds nothing (the free look stays with the input off, players.c:4982)
                    self.assertIn("cinematic_on=0 scam.on=0", line)


if __name__ == "__main__":
    unittest.main()

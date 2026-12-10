"""Chibi Cortana on the VMU LCD: the host logic test (tests/vmu_cortana_test.c), the generated frames in step with tools/assets/make_vmu_cortana.py, the menu
defaults (VMU 1), any screen on any VMU, and the wiring (src/vmu.c, src/level.c)."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class CortanaTests(unittest.TestCase):
    def test_host_logic(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/vmu_cortana_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True).stdout
        self.assertIn("vmu_cortana_test: ok", out)

    def test_generated_frames_in_step_with_the_art(self):
        r = subprocess.run([sys.executable, "-I", str(ROOT / "tools/assets/make_vmu_cortana.py"), "--check"])
        self.assertEqual(r.returncode, 0, "run tools/assets/make_vmu_cortana.py")

    def test_default_and_any_screen_on_any_vmu(self):
        menu_c, menu_h = read("src/menu.c"), read("src/menu.h")
        self.assertIn("vmu_defaults[VMU_SLOTS] = { VMU_SCREEN_LEADERBOARD, VMU_SCREEN_CORTANA };", menu_c)   # F-VMU-LOADOUT (her 11-03): VMU 2 = Cortana
        self.assertRegex(menu_h, r"VMU_SCREEN_FRAME, VMU_SCREEN_CORTANA, VMU_SCREEN_LOADOUT, VMU_SCREEN_LEADERBOARD, VMU_SCREEN_COUNT")   # appended: saved ids keep their meaning
        self.assertIn('"CORTANA", "LOADOUT", "LEADERBOARD" }', menu_c)
        self.assertIn('"Cortana keeps you company."', menu_c)   # her card note (MENU_WORDING.md G3i)
        self.assertNotIn("no screen on two VMUs", menu_c.lower())
        self.assertNotIn("_Static_assert(VMU_SCREEN_COUNT > VMU_SLOTS", menu_c)
        self.assertIn("vmu_screen_note(vmu_screen_effective(m->vmu_screen, m->vmu_row))", read("src/menu_draw.c"))   # the card says what the picked screen is
        prof = read("docs/archive/build/PROFILING.md") if (ROOT / "docs/archive/build/PROFILING.md").exists() else ""
        self.assertNotIn("No screen shows on two VMUs", read("src/menu_draw.c") + prof + menu_h)
        self.assertIn("#define VERSION 45", read("src/settings.c"))   # no byte changed: an older save keeps its picks

    def test_wiring(self):
        vmu, level = read("src/vmu.c"), read("src/level.c")
        self.assertIn("case VMU_SCREEN_CORTANA:", vmu)
        self.assertIn("vmu_screens_animate(", level)
        self.assertRegex(level, r"vmu_anim_ms = now_ms \+ VMU_ANIM_MS")
        self.assertIn("CORTANA", read("docs/CONTROLS.md"))
        if (ROOT / "docs/archive/build/PROFILING.md").exists():
            self.assertIn("CORTANA", read("docs/archive/build/PROFILING.md"))


if __name__ == "__main__":
    unittest.main()

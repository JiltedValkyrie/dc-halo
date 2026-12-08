"""#442 SETTINGS > DEBUG > CONTROLLERS (dev images, read only): the tab that proves a pad's answer. tests/ctl_tab_test.c feeds a PantherDC as her b5 log saw it (word 0xffff3f00) and checks the notes the
tab draws; these pins keep the wiring: both ELFs' tables carry the six rows, the rows never change anything, controls_dc.c fills the data on a dev image only, and the MP ELF greys them like every row
that is not DEBUG information."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


class Wiring(unittest.TestCase):
    def test_tab_rows_and_counts(self):
        h, m = read("src/menu.h"), read("src/menu.c")
        self.assertIn("VIDEO_TAB_AI, VIDEO_TAB_CONTROLLERS, PVR_FX_TAB_ENUM", h)
        self.assertIn("VROW_DEBUG_CTL_A, VROW_DEBUG_CTL_B, VROW_DEBUG_CTL_C, VROW_DEBUG_CTL_D, VROW_DEBUG_CTL_SECOND, VROW_DEBUG_CTL_SUBS", h)
        self.assertEqual(m.count("{ VROW_DEBUG_CTL_A, VROW_DEBUG_CTL_B, VROW_DEBUG_CTL_C, VROW_DEBUG_CTL_D, VROW_DEBUG_CTL_SECOND, VROW_DEBUG_CTL_SUBS },"), 2)   # the MP ELF's table and the campaign's
        self.assertIn('"TOOLS", "AI", "CONTROLLERS", /* LANG DEV END */', read("src/menu_draw.c"))   # English only, in no language table

    def test_read_only_in_both_ways(self):
        m = read("src/menu.c")
        self.assertIn("case VROW_DEBUG_CTL_SUBS:   /* #442: read only */\n                return MENU_SILENT;", m)   # LEFT, RIGHT and A change nothing
        self.assertIn("return MENU_END_FIRST | MENU_END_LAST;   /* #442: read only, LEFT and RIGHT change nothing */", m)
        self.assertIn("#442: read only, greyed in a match", m)   # menu_dbg_row_locked

    def test_the_console_fills_it_on_a_dev_image_only(self):
        c = read("src/controls_dc.c")
        self.assertIn("if (menu_dev_image) ctl_probe_fill();   /* #442 */", c)
        self.assertIn("maple_device_t *d = maple_enum_dev(p, 0);", c)
        self.assertIn("menu_ctl_trusted = controls_caps_trusted(caps); menu_ctl_seen = seen != 0; menu_ctl_second = in->second_stick;", c)
        self.assertNotIn("menu_ctl", read("src/settings.c"))   # never saved


@unittest.skipUnless(CC, "host compiler unavailable")
class Notes(unittest.TestCase):
    def test_notes_carry_the_whole_answer(self):
        srcs = ["ctl_tab_test.c"]
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-include", str(ROOT / "tests/host_no_dialogs.h"), "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/ctl_tab_test.c"), *[str(ROOT / "src" / f) for f in ("menu_draw.c", "menu_widgets.c", "font.c", "menu.c", "lang.c", "controls.c", "map.c", "video_costs.c")], "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("ctl_tab_test: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()

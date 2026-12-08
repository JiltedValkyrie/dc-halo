"""FIREFIGHT allies (src/firefight_revive.h, src/firefight_allies.h): the host C tests."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def build_and_run(test):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-ffast-math", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                        str(ROOT / "tests" / test), "-lm", "-o", str(exe)], check=True)
        return subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout


class AlliesTests(unittest.TestCase):
    def test_revive(self):
        self.assertIn("firefight_revive_test: ok", build_and_run("firefight_revive_test.c"))

    def test_allies(self):
        self.assertIn("firefight_allies_test: ok", build_and_run("firefight_allies_test.c"))

    def test_headers_do_not_bring_the_bots_data_in_unasked(self):
        """firefight_allies.h takes 83's orders from firefight_chat_data.h when that header exists and carries the same layout otherwise: the two must not both define them."""
        text = (ROOT / "src/firefight_allies.h").read_text(encoding="utf-8")
        self.assertIn("#ifndef FFB_ORDERS_DEFINED", text)
        self.assertIn('__has_include("firefight_chat_data.h")', text)


class PlayersRowTests(unittest.TestCase):
    """The PLAYERS row of the FIREFIGHT page (menu.c / menu_draw.c): between FRAME RATE and START, 1 to 4, the choice in the HALOFIRE flags."""
    def test_the_row_is_wired(self):
        menu_h = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        menu_c = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        self.assertIn("#define MENU_FF_ROWS (OUTPOST_RELEASE ? 7 : 8)", menu_h)   # DIFFICULTY (row 2) came in after ARENA
        self.assertIn("#define MENU_FF_ROW_PLAYERS 4", menu_h)
        self.assertIn("#define MENU_FF_ROW_START 5", menu_h)
        self.assertIn("#define MENU_FF_ROW_CODEX 7", menu_h)
        self.assertIn("ffa_flags_with_players(m->ff_table.flags, next)", menu_c)
        self.assertIn("ffa_players_from_flags(m->ff_table.flags)", draw)
        self.assertIn('list_row(p, MENU_FF_ROW_PLAYERS, "PLAYERS"', draw)



if __name__ == "__main__":
    unittest.main()

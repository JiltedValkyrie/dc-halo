"""OUTPOST O1 (docs/plans/OUTPOST.md): the HALOPOST save and the roster table, host tests, and the source pins that keep the departure label and the wiring."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class OutpostSave(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/outpost_save_test.c"), str(ROOT / "src/outpost_vmu.c"), "-lm", "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("outpost_save_test: ok", result.stdout)

    def test_labels_and_wiring(self):
        for path in ("src/outpost_save.h", "src/outpost_vmu.c"):
            self.assertIn("DEPARTURE", read(path), path)
        save = read("src/outpost_save.h")
        for needle in ('#define OPS_FILE_NAME "HALOPOST"', "#define OPS_FILE_BYTES 896", "#define OPS_ROSTER 21"):
            self.assertIn(needle, save, needle)
        main = read("src/main.c")
        self.assertIn("outpost_load()", main)

    def test_hub(self):
        """O1: the main row opens the hub under OUTPOST_RELEASE, MISSIONS is the FIREFIGHT page, FORERUNNER needs the switch."""
        menu, draw, header = read("src/menu.c"), read("src/menu_draw.c"), read("src/menu.h")
        self.assertIn("PAGE_OUTPOST", header)
        self.assertIn("#define MENU_FF_SIDES 3", header)
        self.assertIn("menu_ff_side_ok", header)
        self.assertIn("m->page = !OUTPOST_RELEASE ? PAGE_FIREFIGHT : (m->op.flags & OPS_F_PROFILE) ? PAGE_OUTPOST : PAGE_OP_YOU;", menu)
        self.assertIn("PAGE_OP_YOU", header)
        self.assertIn("static void page_op_you(", draw)
        self.assertIn("static void page_op_interests(", draw)
        self.assertIn("outpost = menu.op;", read("src/main.c"))
        self.assertIn("YOU (O4", read("docs/MENU_LAYOUT.md"))
        self.assertIn("static void page_outpost(", draw)
        self.assertIn('"FORERUNNER"', draw)
        self.assertIn("a Halo: DCE DEPARTURE", draw)
        self.assertIn("OUTPOST hub (O1", read("docs/MENU_LAYOUT.md"))


if __name__ == "__main__":
    unittest.main()

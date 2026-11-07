"""FIELD OPS (VMU) auto-check and SUPPLY award (src/outpost_train.h, docs/archive/feature/VMU_MINIGAME.md section 5): the host test tests/outpost_train_test.c, the save layout pin (body 540..547, used 548), and the source pins for the hub row, its menu note and the report page."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class OutpostTrain(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/outpost_train_test.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("outpost_train_test: ok", result.stdout)

    def test_departure_label_and_award_constants(self):
        header = read("src/outpost_train.h")
        self.assertIn("DEPARTURE", header)
        self.assertIn("not OpenCE", header)
        self.assertIn("#define OT_SUPPLY_PER_DAY 10u", header)
        self.assertIn("#define OT_SUPPLY_PER_LEVEL 1u", header)
        self.assertIn("#define OT_SUPPLY_PER_CHECK 30u", header)

    def test_save_layout_pin(self):
        save = read("src/outpost_save.h")
        self.assertIn("#define OPS_TRAIN_OFF 540", save)
        self.assertIn("#define OPS_TRAIN_BYTES 8", save)
        self.assertIn("#define OPS_TRAIN_END (OPS_TRAIN_OFF + OPS_TRAIN_BYTES)", save)   # 548; #51 put the Legendary mask after it (OPS_USED_BYTES 552)
        self.assertIn("vchr_store_t train;", save)

    def test_hub_row_and_note(self):
        self.assertIn("OP_ROW_PROFILE, OP_ROW_FIELDOPS, OP_ROWS", read("src/menu.h"))
        draw = read("src/menu_draw.c")
        self.assertIn('"PROFILE", "FIELD OPS (VMU)" };', draw)
        note = re.search(r'"(Training on a VMU card[^"]*)"', draw)   # pass 2 wording (Gouache / Scholar 11-03)
        self.assertIsNotNone(note)
        # the menu note rule (AGENTS.md): what, not where, 100 characters at most
        self.assertLessEqual(len(note.group(1)), 100)

    def test_report_page_wired(self):
        menu = read("src/menu.c")
        self.assertIn("m->op_row == OP_ROW_FIELDOPS", menu)
        self.assertIn("m->page == PAGE_OP_FIELDOPS", menu)
        self.assertIn("case PAGE_OP_FIELDOPS: page_op_fieldops(&p, m); return 1;", read("src/menu_draw.c"))
        main = read("src/main.c")
        self.assertIn("outpost_train_scan(&menu.train_report);", main)
        self.assertIn("if (menu.train_report.merged) outpost_store();", main)


if __name__ == "__main__":
    unittest.main()

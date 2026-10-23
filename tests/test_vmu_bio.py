"""DREAMCAST MAGIC VMU bios: the scroller's host test (tests/vmu_bio_test.c), the generated table in step with the text, a bio for every catalog label, and the
viewer's wiring (src/level.c, src/vmu.c)."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import gen_gallery_bios as gb  # noqa: E402

LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")
VMU = (ROOT / "src/vmu.c").read_text(encoding="utf-8")


def catalog_labels():
    src = (ROOT / "src/gallery.h").read_text(encoding="utf-8")
    return re.findall(r'\{ GALLERY_TAB_\w+, \d, "([^"]+)", "[^"]+", (?:NULL|"[^"]+"), 0x[0-9a-f]+u, 0x[0-9a-f]+u', src)


class BiosTests(unittest.TestCase):
    def test_host_scroller(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/vmu_bio_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True).stdout
        self.assertIn("vmu_bio_test: ok", out)

    def test_every_catalog_label_has_a_bio(self):
        labels = catalog_labels()
        self.assertGreaterEqual(len(labels), 58)
        have = {label for _, label, _ in gb.entries()}
        self.assertEqual([x for x in labels if x not in have], [])

    def test_bios_have_the_agreed_shape(self):
        for tab, label, bio in gb.entries():
            self.assertTrue(100 <= len(bio) <= 180, f"{label}: {len(bio)} characters")

    def test_generated_table_is_in_step_with_the_text(self):
        self.assertEqual((ROOT / "src/gallery_bios.inc").read_text(encoding="utf-8"), gb.render(gb.entries()), "run tools/assets/gen_gallery_bios.py")

    def test_wiring(self):
        gallery = LEVEL[LEVEL.index("int level_gallery("):]
        self.assertIn("vmu_bio_set(bio ? bio : want, now);", gallery)
        self.assertIn("vmu_bio_tick(now);", gallery)
        self.assertIn("vmu_bio_stop();", gallery)
        self.assertLess(gallery.index("vmu_bio_stop();"), gallery.index("vmu_text_restore();"))   # the screen is given back after the scroller stops
        self.assertIn("gallery_bio_of(want)", gallery)
        self.assertIn("count ? gallery_entry_label(list[row], gallery_egg_revealed)", gallery)   # the picker's selection, else the loaded model
        self.assertIn("gallery_vmu_role(i) == GALLERY_VMU_TEXT", VMU[VMU.index("static void bio_write"):])   # only VMU 1
        self.assertIn("now_ms - bio_last_write_ms < 250u", VMU)   # a write at most every 250 ms (a scroll step is 900 ms)
        self.assertNotIn("vmu_bio_tick", LEVEL[:LEVEL.index("int level_gallery(")].split("static void gallery_load_entry")[-1])   # never inside a load


if __name__ == "__main__":
    unittest.main()

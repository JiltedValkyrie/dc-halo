"""The PT-BR menu table of the player's own MCC install (sister repo, tools/assets/export_lang_mcc.py: assets_build/lang_pt.bin) reaches the disc root and sits in load order (F-LANG-TABLE, src/lang.c
lang_files[LANG_PT_BR] = /cd/lang_pt.bin). Inert without the file; a committed src/lang_pt.json (a human translation) wins."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_map  # noqa: E402
import disc_sort as ds  # noqa: E402


class Hooks(unittest.TestCase):
    def test_the_name_is_the_one_lang_c_opens(self):
        text = (ROOT / "src" / "lang.c").read_text(encoding="utf-8")
        self.assertIn('"/cd/lang_pt.bin"', text)
        self.assertIn("lang_pt.bin", ds.ROOT_FILES)
        self.assertLess(ds.ROOT_FILES.index("lang_ru.bin"), ds.ROOT_FILES.index("lang_pt.bin"))

    def stage(self, tmp, built=None, committed=False, ships=True):
        root, disc = Path(tmp) / "repo", Path(tmp) / "disc"
        (root / "src").mkdir(parents=True)
        (root / "assets_build").mkdir()
        if built is not None:
            (root / "assets_build" / "lang_pt.bin").write_bytes(built)
        if committed:
            (root / "src" / "lang_pt.json").write_text(json.dumps({"lang": "pt-br", "strings": []}), encoding="utf-8")
        old = (build_map.ROOT, build_map.B)
        try:
            build_map.ROOT, build_map.B = root, root / "assets_build"
            build_map.stage_lang_tables(disc, ships)
        finally:
            build_map.ROOT, build_map.B = old
        return disc

    def test_a_built_table_is_staged_to_the_disc_root(self):
        with tempfile.TemporaryDirectory() as tmp:
            disc = self.stage(tmp, built=b"DCLT-made-up-table")
            self.assertEqual((disc / "lang_pt.bin").read_bytes(), b"DCLT-made-up-table")

    def test_nothing_built_stages_nothing(self):
        with tempfile.TemporaryDirectory() as tmp:
            disc = self.stage(tmp)
            self.assertFalse((disc / "lang_pt.bin").exists())

    def test_not_without_the_menu_fonts(self):
        with tempfile.TemporaryDirectory() as tmp:
            disc = self.stage(tmp, built=b"x", ships=False)
            self.assertFalse((disc / "lang_pt.bin").exists())          # lang.c offers a language only with its table AND the font paks

    def test_a_committed_translation_wins(self):
        with tempfile.TemporaryDirectory() as tmp:
            disc = self.stage(tmp, built=b"MCC-made-up", committed=True)
            self.assertNotEqual((disc / "lang_pt.bin").read_bytes(), b"MCC-made-up")   # the stage baked src/lang_pt.json, the MCC table was not copied over it


if __name__ == "__main__":
    unittest.main()

"""The PT-BR menu table a localisation step bakes (assets_build/lang_pt.bin) reaches the disc root and sits in load order (F-LANG-TABLE, src/lang.c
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

    def test_a10_stages_its_tag_text_table(self):   # stage_a10_disc does not go through stage_map: its T table (a10's hud messages, help, objective) is its own call
        text = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        body = text.split("def stage_a10_disc():", 1)[1].split("\ndef ", 1)[0]
        self.assertIn('stage_lang_map("a10", A10)', body)

    def test_not_without_the_menu_fonts(self):
        with tempfile.TemporaryDirectory() as tmp:
            disc = self.stage(tmp, built=b"x", ships=False)
            self.assertFalse((disc / "lang_pt.bin").exists())          # lang.c offers a language only with its table AND the font paks

    def test_the_committed_tables_reach_the_disc(self):   # PT-BR and RU from src: the stage bakes each in its code page; with the font paks lang_probe offers three languages
        import lang_strings as ls
        text = (ROOT / "src" / "lang.c").read_text(encoding="utf-8")
        self.assertIn('{ NULL, "/cd/lang_pt.bin", "/cd/lang_ru.bin", "/cd/lang_fr.bin", "/cd/lang_it.bin", "/cd/lang_de.bin", "/cd/lang_ja.bin", "/cd/lang_el.bin" }', text)
        self.assertIn('return lang_now == LANG_RU ? "/cd/dossier_fonts_ru.pak" : lang_now == LANG_JA ? "/cd/dossier_fonts_ja.pak" : lang_now == LANG_EL ? "/cd/dossier_fonts_el.pak" : "/cd/dossier_fonts.pak";', text)   # PT-BR draws with the Latin pak (0xA1..0xFF)
        with tempfile.TemporaryDirectory() as tmp:
            disc = Path(tmp) / "disc"
            build_map.stage_lang_tables(disc, True)
            for code, lang in (("pt", "pt-br"), ("ru", "ru")):
                src = json.loads((ROOT / "src" / f"lang_{code}.json").read_text(encoding="utf-8"))
                self.assertEqual((disc / f"lang_{code}.bin").read_bytes(), ls.bake(ls.load_all(), src, lang))
                for blob, name in (("H", "hud"), ("F", "ff"), ("O", "op")):   # D2: the level's tables; none while the translation has no row of one
                    want = ls.bake(ls.load_all(), src, lang, blob)
                    path = disc / f"lang_{code}_{name}.bin"
                    self.assertEqual(path.read_bytes() if path.exists() else b"", want)

    def test_a_committed_translation_wins(self):
        with tempfile.TemporaryDirectory() as tmp:
            disc = self.stage(tmp, built=b"baked-made-up", committed=True)
            self.assertNotEqual((disc / "lang_pt.bin").read_bytes(), b"baked-made-up")   # the stage baked src/lang_pt.json, the baked table was not copied over it


if __name__ == "__main__":
    unittest.main()

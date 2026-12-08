"""The places the subtitle blobs (F-SUBTITLES-DCSB, tools/assets/subtitle_blob.py file_name) have to be named so a baked file reaches the disc, sits in load order and is checked
against its build. #522: ONE list (subtitle_blob.disc_file_names) feeds the bake default, the stage, the disc order and the stage check, for every language.
The files exist only after the separate 'subtitles' localisation step: without them every list below is inert."""
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_map  # noqa: E402
import disc_sort as ds  # noqa: E402
import subtitle_blob as sb  # noqa: E402
import verify_build_inputs as vbi  # noqa: E402

NAMES = tuple(sb.file_name(lang) for lang in ("EN", "PT_BR", "RU", "FR", "IT", "DE", "JA", "EL")) + ("subtitles_ja_font.bin",)   # all eight languages and the ja glyph file


class Hooks(unittest.TestCase):
    def test_the_names_are_the_writers(self):
        self.assertEqual(set(sb.disc_file_names()), set(NAMES))
        self.assertEqual(len(sb.disc_file_names()), len(NAMES))
        self.assertEqual(sb.disc_file_names()[:3], ("subtitles_en.bin", "subtitles_pt_br.bin", "subtitles_ru.bin"))   # the order the disc keeps

    def test_a_switched_off_language_is_not_staged_nor_checked(self):
        """src/lang.h LANG_DISABLED_MASK (gdrom: ja, el): its blob and the glyph file stay in assets_build. 'pt' is PT_BR's code in lang_strings."""
        got = sb.disc_file_names({"ja", "el"})
        self.assertEqual(got, ("subtitles_en.bin", "subtitles_pt_br.bin", "subtitles_ru.bin", "subtitles_fr.bin", "subtitles_it.bin", "subtitles_de.bin"))
        self.assertNotIn("subtitles_pt_br.bin", sb.disc_file_names({"pt"}))
        self.assertIn("subtitles_ja_font.bin", sb.disc_file_names())
        self.assertNotIn("subtitles_ja_font.bin", sb.disc_file_names({"ja"}))

    def test_the_bake_default_is_every_language(self):
        import convert_subtitles as cs
        self.assertEqual(tuple(cs.CODES), tuple(sb.LANGUAGES))
        text = (ROOT / "tools" / "assets" / "convert_subtitles.py").read_text(encoding="utf-8")
        self.assertIn('default=",".join(c for c in CODES.values())', text)
        self.assertNotIn('default="en,pt_br,ru"', text)
        self.assertEqual(cs.JA_FONT_FILE, sb.JA_FONT_FILE)

    def test_every_stage_loop_takes_them(self):
        text = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        self.assertEqual(text.count("*subtitle_files()"), 2)                 # stage_map (every map but a10) and the a10 stage
        self.assertIn('"anims_ff.pak", *subtitle_files(), "weapons.bin"', text)
        self.assertIn('"anims.pak", \n                 *subtitle_files(), "weapons.bin"', text)
        self.assertNotIn('glob("subtitles_*.bin")', text)                    # no glob: a stale file of another language never reaches a disc
        self.assertEqual(set(build_map.subtitle_files()) | {"subtitles_ja.bin", "subtitles_ja_font.bin", "subtitles_el.bin"}, set(NAMES))   # the default tree: ja and el off

    def test_the_disc_order_lists_them_with_the_paks(self):
        for n in NAMES:
            self.assertIn(n, ds.PAK_FILES)
        with tempfile.TemporaryDirectory() as tmp:
            for n in ("a10/map.bin", "a10/models.pak", "a10/odd.bin", "a10/subtitles_en.bin", "a10/subtitles_pt_br.bin", "a10/subtitles_ru.bin", "a10/subtitles_ja_font.bin", "a10/subtitles_el.bin", "a10/audio/d.bin"):
                p = Path(tmp) / n
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_bytes(b"x")
            got = ds.order(Path(tmp), [("a10", ["a10a"])])
        self.assertLess(got.index("/a10/models.pak"), got.index("/a10/subtitles_en.bin"))
        self.assertLess(got.index("/a10/subtitles_en.bin"), got.index("/a10/subtitles_pt_br.bin"))
        self.assertLess(got.index("/a10/subtitles_pt_br.bin"), got.index("/a10/subtitles_ru.bin"))
        self.assertLess(got.index("/a10/subtitles_ru.bin"), got.index("/a10/subtitles_ja_font.bin"))
        self.assertLess(got.index("/a10/subtitles_ja_font.bin"), got.index("/a10/subtitles_el.bin"))
        self.assertLess(got.index("/a10/subtitles_el.bin"), got.index("/a10/odd.bin"))   # with the paks, before the rest of the map's files
        self.assertLess(got.index("/a10/odd.bin"), got.index("/a10/audio/d.bin"))            # the audio stream stays last

    def test_the_stage_is_checked_byte_for_byte(self):
        self.assertEqual(vbi.staged_same()[len(vbi.STAGED_SAME):], build_map.subtitle_files())   # the check reads the list the stage reads

    def test_nothing_changes_without_the_files(self):
        """A missing file is skipped by the stage loops (an exists() test) and by the verify (src.is_file()): a build without those files is as before."""
        text = (ROOT / "tools" / "verify_build_inputs.py").read_text(encoding="utf-8")
        self.assertIn("if src.is_file() and not dst.is_file():", text)
        self.assertIn("if (src / f).exists():", (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()

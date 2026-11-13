"""The three places the subtitle blobs (F-SUBTITLES-DCSB, tools/assets/subtitle_blob.py file_name: subtitles_en.bin, subtitles_pt_br.bin) have to be named so a baked file reaches the disc,
sits in load order and is checked against its build. The files exist only after the sister repo's 'subtitles' step (the player's own MCC install): without them every tuple below is inert."""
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

NAMES = tuple(sb.file_name(lang) for lang in ("EN", "PT_BR", "RU"))


class Hooks(unittest.TestCase):
    def test_the_names_are_the_writers(self):
        self.assertEqual(NAMES, ("subtitles_en.bin", "subtitles_pt_br.bin", "subtitles_ru.bin"))
        self.assertEqual(build_map.SUBTITLE_FILES, NAMES)

    def test_every_stage_loop_takes_them(self):
        text = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        self.assertEqual(text.count("*SUBTITLE_FILES"), 2)                  # stage_map (every map but a10) and the a10 stage
        self.assertIn("anims_ff.pak\", *SUBTITLE_FILES, \"weapons.bin\"", text)
        self.assertIn("\"anims.pak\", \n                 *SUBTITLE_FILES, \"weapons.bin\"", text)

    def test_the_disc_order_lists_them_with_the_paks(self):
        for n in NAMES:
            self.assertIn(n, ds.PAK_FILES)
        with tempfile.TemporaryDirectory() as tmp:
            for n in ("a10/map.bin", "a10/models.pak", "a10/odd.bin", "a10/subtitles_en.bin", "a10/subtitles_pt_br.bin", "a10/subtitles_ru.bin", "a10/audio/d.bin"):
                p = Path(tmp) / n
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_bytes(b"x")
            got = ds.order(Path(tmp), [("a10", ["a10a"])])
        self.assertLess(got.index("/a10/models.pak"), got.index("/a10/subtitles_en.bin"))
        self.assertLess(got.index("/a10/subtitles_en.bin"), got.index("/a10/subtitles_pt_br.bin"))
        self.assertLess(got.index("/a10/subtitles_pt_br.bin"), got.index("/a10/subtitles_ru.bin"))
        self.assertLess(got.index("/a10/subtitles_ru.bin"), got.index("/a10/odd.bin"))   # with the paks, before the rest of the map's files
        self.assertLess(got.index("/a10/odd.bin"), got.index("/a10/audio/d.bin"))            # the audio stream stays last

    def test_the_stage_is_checked_byte_for_byte(self):
        for n in NAMES:
            self.assertIn(n, vbi.STAGED_SAME)

    def test_nothing_changes_without_the_files(self):
        """A missing file is skipped by the stage loops (an exists() test) and by the verify (src.is_file()): the build of a player without MCC is as before."""
        text = (ROOT / "tools" / "verify_build_inputs.py").read_text(encoding="utf-8")
        self.assertIn("if src.is_file() and not dst.is_file():", text)
        self.assertIn("if (src / f).exists():", (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()

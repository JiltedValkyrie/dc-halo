"""The credits roll (src/credits.h): timeline, layout and the line table (tests/credits_test.c), the DCM1 writer of its music, the d40 build step.
Run: python -m unittest tests.test_credits
"""
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
CC = shutil.which("gcc") or shutil.which("cc")


class CreditsTest(unittest.TestCase):
    @unittest.skipUnless(CC, "no C compiler")
    def test_timeline_and_table(self):
        # the Licences block (#74) in every build shape: campaign, MP, the crossplay image, and with the disc pointers on
        for flags in ((), ("-DDCE_MULTIPLAYER=1",), ("-DDCE_MULTIPLAYER=1", "-DMP_CHUPATHINGY=1", "-DDCE_LICENSES_TXT=1"), ("-DDCE_LICENSES_TXT=1",)):
            with self.subTest(flags=flags), tempfile.TemporaryDirectory() as t:
                exe = Path(t) / "credits_test.exe"
                subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags, "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                                str(ROOT / "tests/credits_test.c"), str(ROOT / "src/credits.c"), str(ROOT / "src/credits_text.c"), "-lm", "-o", str(exe)], check=True)
                subprocess.run([str(exe)], check=True)

    @unittest.skipUnless(CC, "no C compiler")
    def test_one_roll_on_every_disc(self):
        """Her order 2026-11-27: the roll is the same on every disc: the campaign, MULTIPLAYER and crossplay builds list the same lines; only the two statements about the disc itself
        (the online disc's AGPL line, the SOURCE.TXT pointer) differ, so no #if MP_CHUPATHINGY / DCE_MULTIPLAYER hides a credit."""
        import re
        shapes = {"campaign": (), "mp": ("-DDCE_MULTIPLAYER=1",), "crossplay": ("-DDCE_MULTIPLAYER=1", "-DMP_CHUPATHINGY=1")}
        rolls = {}
        for name, flags in shapes.items():
            text = subprocess.run([CC, "-E", "-P", *flags, "-I", str(ROOT / "src"), str(ROOT / "src/credits_text.c")], check=True, capture_output=True, text=True).stdout
            rolls[name] = [m.group(1) for m in re.finditer(r'\{ CREDITS_(?:HEADER|NAME), "([^"]*)" \}', text)]
        disc_only = ("This online disc as a whole:", "GNU AGPL 3.0, source on the disc", "(c) 2026 Jilted Valkyrie, MIT License", "Source: see SOURCE.TXT on the disc")
        base = [x for x in rolls["campaign"] if x not in disc_only]
        for name, lines in rolls.items():
            self.assertEqual([x for x in lines if x not in disc_only], base, name)
        for lib in ("Mbed TLS", "Monocypher", "KCP", "OpenCE, ChupathingyCE"):
            self.assertIn(lib, rolls["campaign"])   # named on the campaign discs too
        src = (ROOT / "src/credits_text.c").read_text(encoding="utf-8")
        self.assertNotIn("#if defined(DCE_MULTIPLAYER)", src)

    def test_dcm1(self):
        import export_credits_audio as eca
        data = eca.dcm1(b"\x01\x00\x02\x00" * 3)
        self.assertEqual(struct.unpack("<4sIII", data[:16]), (b"DCM1", 22050, 0, 12))
        with self.assertRaises(ValueError):
            eca.dcm1(b"\x00\x00")

    def test_d40_build_and_stage(self):
        import build_map
        self.assertIn("credits-audio", build_map.steps("d40"))
        self.assertNotIn("credits-audio", build_map.steps("d20"))
        self.assertTrue(build_map.disc_file("audio/credits.dcm"))
        self.assertIn("credits-art", build_map.steps("d40"))   # the picture carousel (build_credits_art.py)
        self.assertNotIn("credits-art", build_map.steps("d20"))
        self.assertTrue(build_map.disc_file("credits_art.pak"))

    def test_art_pack_staged_to_the_root(self):
        """credits_art.pak goes to the disc ROOT beside credits.dcm; either alone stages, neither stages nothing."""
        import build_map
        with tempfile.TemporaryDirectory() as t:
            fake = Path(t) / "built"
            (fake / build_map.CREDITS_MAP).mkdir(parents=True)
            (fake / build_map.CREDITS_MAP / "credits_art.pak").write_bytes(b"DCCA" + b"y" * 60)
            old = build_map.B
            build_map.B = fake
            try:
                disc = Path(t) / "disc"
                disc.mkdir()
                self.assertEqual(build_map.stage_credits(disc), 64)   # the pack alone: the music is missing, the roll plays the pictures silent
                self.assertEqual((disc / "credits_art.pak").read_bytes()[:4], b"DCCA")
                self.assertFalse((disc / build_map.CREDITS_MAP).exists())
                (fake / build_map.CREDITS_MAP / "audio").mkdir()
                (fake / build_map.CREDITS_MAP / "audio" / "credits.dcm").write_bytes(b"DCM1" + b"x" * 12)
                self.assertEqual(build_map.stage_credits(Path(t) / "both"), 80)
                self.assertTrue((Path(t) / "both" / "credits.dcm").exists() and (Path(t) / "both" / "credits_art.pak").exists())
            finally:
                build_map.B = old
        sys.path.insert(0, str(ROOT / "tools"))
        import disc_sort
        self.assertIn("credits_art.pak", disc_sort.ROOT_STREAMS)

    def test_staged_to_the_root_of_every_disc(self):
        """credits.dcm is in the ROOT of the disc folder (whichever maps are staged), moved out of d40/audio: disc 1 plays the roll's music from the menu too."""
        import build_map
        built = Path(build_map.B) / build_map.CREDITS_MAP / "audio" / "credits.dcm"
        with tempfile.TemporaryDirectory() as t:
            fake = Path(t) / "built"
            (fake / build_map.CREDITS_MAP / "audio").mkdir(parents=True)
            (fake / build_map.CREDITS_MAP / "audio" / "credits.dcm").write_bytes(b"DCM1" + b"x" * 12)
            old = build_map.B
            build_map.B = fake
            try:
                disc = Path(t) / "disc1"
                disc.mkdir()
                self.assertEqual(build_map.stage_alpha_maps(disc, []), {})   # no map staged (disc 1 without d40): the root file still goes
                self.assertEqual((disc / "credits.dcm").read_bytes()[:4], b"DCM1")
                self.assertFalse((disc / build_map.CREDITS_MAP).exists(), "not in a map folder")
                self.assertEqual(build_map.stage_credits(Path(t) / "again"), 16)
                build_map.B = Path(t) / "unbuilt"
                self.assertEqual(build_map.stage_credits(Path(t) / "none2"), 0, "not built: nothing staged, the roll plays silent")
            finally:
                build_map.B = old
        text = Path(build_map.__file__).read_text(encoding="utf-8")
        self.assertNotIn('copy(src / "audio" / "credits.dcm", dst / "audio" / "credits.dcm")', text)
        sys.path.insert(0, str(ROOT / "tools"))
        import disc_sort
        self.assertIn("credits.dcm", disc_sort.ROOT_STREAMS)


if __name__ == "__main__":
    unittest.main()

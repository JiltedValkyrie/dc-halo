"""OUTPOST's people and codex cards (Halo: DCE DEPARTURE, not OpenCE): the host test of src/outpost_persona.h and src/outpost_codex.h (tests/outpost_codex_test.c, real fonts), KILN on the ring in the bots
file, and the words a public text must not carry. Run: python tests/test_outpost_codex.py"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


@unittest.skipUnless(CC and PACK.exists(), "needs a compiler and assets_build/menu/fonts.pak")
class Host(unittest.TestCase):
    def test_cards_and_cast(self):
        with tempfile.TemporaryDirectory() as t:
            exe = Path(t) / "t.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/outpost_codex_test.c"), str(ROOT / "src/font.c"), "-o", str(exe), "-lm"], check=True)
            out = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("outpost_codex_test: ok", out.stdout)


class Pins(unittest.TestCase):
    def test_kiln_was_on_the_ring(self):
        bots = read("src/firefight_bots.h")
        self.assertIn("Eighteen years a Marine gunnery sergeant, on the ring when it fell, then the Spartan program took him", bots)

    def test_public_text(self):
        for path in ("src/outpost_codex.h", "src/outpost_persona.h"):
            h = read(path)
            for bad in ("Mark V", "Mark VI", "MJOLNIR", "Halo 2", "Itagaki", "jiggle", "Cortana", "Halsey", "Ivanoff"):
                self.assertNotIn(bad, h, (path, bad))
            for bad in ("kos.h", "<dc/"):
                self.assertNotIn(bad, h)
            self.assertIn("Halo: DCE DEPARTURE, not OpenCE", h)
        codex = read("src/outpost_codex.h")
        self.assertIn("A COMBAT SIMULATION BUILT FROM", codex)   # the story's public sentence, nothing more about the reward


if __name__ == "__main__":
    unittest.main()

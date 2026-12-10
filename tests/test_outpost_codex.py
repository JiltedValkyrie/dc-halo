"""OUTPOST's people and codex cards (Halo: DCE DEPARTURE, not OpenCE): the host test of src/outpost_persona.h and src/outpost_codex.h (tests/outpost_codex_test.c, real fonts), the cast
pinned to the plan's table (docs/archive/outpost/OUTPOST.md section 8: kind, gender, skill, unlock) so the roster file, the skills and the chat cannot drift apart, KILN on the ring in the bots
file and the bible alike, and the words a public text must not carry. Run: python tests/test_outpost_codex.py"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")
ARENAS = ["LANDFALL", "SALT PAN", "KESTREL YARD", "VARGA RING", "LOW CAIRN", "DEAD LIGHT", "PURGATORY", "TERMINUS"]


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
    def test_the_cast_is_the_plans(self):
        if not (ROOT / "docs/archive/outpost/OUTPOST.md").exists():
            self.skipTest("docs/archive is git-ignored")
        plan, h = read("docs/archive/outpost/OUTPOST.md"), read("src/outpost_persona.h")
        rows = re.findall(r"^\| (\d+) \| ([A-Z]+) \| ([^|]+?) \| ([MF]) \|[^|]*\| ([A-Z]+) \| ([^|]+?) \| ([LNR]) \|[^|]*\| ([A-Z ]+?|start) ?(?:/ ?(\w+))? \|$", plan, re.M)
        self.assertEqual(len(rows), 20, rows)
        person = re.findall(r'\{ "([A-Z]+)",\s+OPX_K_(\w+),\s+OPX_(MALE|FEMALE),\s+OPX_V_\w+,\s+\d, \d, [^,]+,\s+[^"]*"([A-Z]+)",\s+(\d), OPX_SIDE_(\w+) \}', h)
        self.assertEqual(len(person), 20, len(person))
        for (n, call, kind, gender, skill, _weapon, _drive, where, side), p in zip(rows, person):
            self.assertEqual(call, p[0])
            self.assertEqual("MARINE" in kind.upper() or "marine" in kind, p[1] in ("MARINE", "ARMOURED"), call)
            self.assertEqual(gender == "F", p[2] == "FEMALE", call)
            self.assertEqual(skill, p[3], call)
            if where == "start":
                self.assertEqual((p[4], p[5]), ("0", "START"), call)
            else:
                self.assertEqual(ARENAS.index(where.strip()) + 1, int(p[4]), call)
                self.assertEqual(side.upper(), p[5].upper(), call)

    def test_kiln_was_on_the_ring(self):
        if not (ROOT / "docs/archive/firefight/FIREFIGHT_BOTS.md").exists():
            self.skipTest("docs/archive is git-ignored")
        bots, bible = read("src/firefight_bots.h"), read("docs/archive/firefight/FIREFIGHT_BOTS.md")
        for doc in (bots, bible):
            self.assertIn("Eighteen years a Marine gunnery sergeant, on the ring when it fell, then the Spartan program took him", doc)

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

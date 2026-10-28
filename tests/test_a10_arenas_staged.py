"""OUTPOST contracts 1 and 2 read a10's arenas.bin from the disc: every tools/assets/outpost_arenas/<map>.bin must reach disc/<map>/arenas.bin.
b2 shipped without a10's (build_a10.py, now build_map.stage_a10_disc, stages a10 with its own list and had no arenas.bin line): contract 1 'no MESS HALL piece on a10'."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class ArenasStaged(unittest.TestCase):
    def test_build_a10_stages_arenas_bin(self):
        text = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        text = text[text.index("def stage_a10_disc("):text.index("def main(")]
        self.assertIn('"outpost_arenas" / "a10.bin"', text)
        self.assertIn('copy(arenas, A10 / "arenas.bin")', text)
        self.assertTrue((ROOT / "tools" / "assets" / "outpost_arenas" / "a10.bin").is_file())

    def test_build_map_stages_arenas_bin_for_the_other_maps(self):
        text = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        self.assertIn('copy(arenas, dst / "arenas.bin")', text)

    def test_staged_discs_carry_every_arenas_bin(self):
        disc = ROOT / "assets_build" / "disc"
        if not disc.is_dir():
            self.skipTest("no staged disc on this machine")
        for src in sorted((ROOT / "tools" / "assets" / "outpost_arenas").glob("*.bin")):
            staged = disc / src.stem / "arenas.bin"
            if not (disc / src.stem).is_dir():
                continue
            self.assertTrue(staged.is_file(), f"{src.stem}: arenas.bin missing from the staged disc folder")
            self.assertEqual(staged.read_bytes(), src.read_bytes(), src.stem)


if __name__ == "__main__":
    unittest.main()

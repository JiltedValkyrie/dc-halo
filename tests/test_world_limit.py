"""World base maps at 256 px (docs/plans/WORLD_LOOK.md item 1, her go 2026-10-31): convert_bitmaps.choose gives a `levels\\` default bitmap WORLD_TEXTURE_LIMIT; every other
category and every existing special rule keeps its limit."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cbm  # noqa: E402

BM = {"usage": "default", "type": "2d textures"}
BD = {"format": "dxt1", "type": "2d texture"}


class WorldLimit(unittest.TestCase):
    def test_world_default_is_256(self):
        self.assertEqual(cbm.WORLD_TEXTURE_LIMIT, 256)
        self.assertEqual(cbm.choose(BM, BD, r"levels\a30\bitmaps\river_a"), ("default", 256))
        self.assertEqual(cbm.choose(BM, BD, r"levels\b30\devices\interior tech objects\bitmaps\panel"), ("default", 256))

    def test_everything_else_keeps_its_limit(self):
        self.assertEqual(cbm.choose(BM, BD, r"characters\marine\bitmaps\marine"), ("default", 128))
        self.assertEqual(cbm.choose(BM, BD, r"scenery\rocks\bitmaps\rock"), ("default", 128))
        self.assertEqual(cbm.choose(dict(BM, usage="detail map"), BD, r"levels\a30\bitmaps\detail"), ("detail", 128))
        self.assertEqual(cbm.choose(dict(BM, type="sprites"), BD, r"levels\a30\bitmaps\fx"), ("sprite", 64))
        self.assertEqual(cbm.choose(dict(BM, type="interface bitmaps"), BD, r"levels\a30\bitmaps\ui thing"), ("interface", 256))
        self.assertEqual(cbm.choose(BM, dict(BD, type="cube map"), r"levels\a30\bitmaps\cube"), ("cube", 64))
        self.assertEqual(cbm.choose(BM, BD, r"sky\planets\threshold space"), ("sky", 512))
        self.assertEqual(cbm.choose(BM, BD, r"levels\a30\a30"), ("lightmap", 256))   # the BSP's own lightmap atlas (three parts)

    def test_special_rules_still_win(self):
        for path in cbm.HIRES512_BITMAPS:
            self.assertEqual(cbm.choose(BM, BD, path), ("default", cbm.HIRES512_SIDE), path)
        for path in cbm.HIRES_BITMAPS:
            self.assertEqual(cbm.choose(BM, BD, path), ("default", cbm.HIRES_TEXTURE_LIMIT), path)

    def test_side_for(self):
        self.assertEqual(cbm.side_for(512, 512, 256), 256)
        self.assertEqual(cbm.side_for(1024, 1024, 256), 256)
        self.assertEqual(cbm.side_for(128, 128, 256), 128)      # never upscaled
        self.assertEqual(cbm.side_for(512, 512, 128), 128)


if __name__ == "__main__":
    unittest.main()

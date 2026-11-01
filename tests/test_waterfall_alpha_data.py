"""Item C data pin (F131): the waterfall / river picture (`waterfall_color`) keeps an alpha on disc, so the PVR modulate (vertex alpha x texel alpha, level.c flow_hdr = t->tr) has something to modulate.
Real a30 bake (assets_build/a30/bitmaps.json); skipped without it."""
import json
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
JSON = ROOT / "assets_build" / "a30" / "bitmaps.json"
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


@unittest.skipUnless(JSON.exists(), "a30 bake not present")
class WaterfallPictureAlpha(unittest.TestCase):
    def test_the_picture_is_argb4444_so_its_alpha_is_kept(self):
        rows = [e for e in json.loads(JSON.read_text(encoding="utf-8")) if e["name"].endswith("levels\a30\bitmaps\waterfall_color".split("\\")[-1]) and "a30" in e["name"]]
        self.assertTrue(rows)
        d = rows[0]["data"][0]
        self.assertEqual(d["fmt"], 2)                    # ARGB4444 (0 ARGB1555, 1 RGB565, 2 ARGB4444): an alpha plane
        self.assertEqual((d["w"], d["h"]), (256, 1024))

    def test_the_draw_no_longer_disables_the_texel_alpha(self):
        at = LEVEL.index("if (flowing && t)")
        self.assertNotIn("PVR_TA_PM2_TXRALPHA", LEVEL[at:at + 400].split("const pvr_poly_hdr_t *header")[0])


if __name__ == "__main__":
    unittest.main()

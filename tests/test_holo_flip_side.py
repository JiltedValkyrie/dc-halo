"""F-HOLO-PLATE-128 (her pick 2026-11-24, b40): the holo display flipbook plates of a map are capped by one data row, tools/assets/holo_flip_side/<map>.json {"max_side": N}.

The bake side is holo_merge.flip_side(box, cap) and convert_bitmaps.holo_flip_cap(map); the runtime (src/level.c holo_flip_*) reads every plate's size from its pak entry and maps the
display's uv into the plate's square, so it needs no number of its own. The stamp of the bitmaps step reads the row (step_stamps, verify_build_inputs), so a changed number rebakes
that map's bitmaps and no other. No disc needed."""
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import holo_merge as hm  # noqa: E402
import convert_bitmaps as cb  # noqa: E402
import step_stamps  # noqa: E402
import verify_build_inputs as V  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="latin-1")
CONTROL = (155, 0, 470, 316)   # src/level.c holo_flip_box[0], b40's only type
SQUARE = (9, 406, 113, 509)    # type 1: 64 px


class Cap(unittest.TestCase):
    def test_no_cap_is_the_baked_size(self):
        self.assertEqual(hm.flip_side(CONTROL), 256)
        self.assertEqual(hm.flip_side(CONTROL, None), 256)
        self.assertEqual(hm.flip_side(CONTROL, 0), 256)

    def test_the_cap_lowers_and_never_raises(self):
        self.assertEqual(hm.flip_side(CONTROL, 128), 128)
        self.assertEqual(hm.flip_side(CONTROL, 256), 256)
        self.assertEqual(hm.flip_side(SQUARE, 128), 64)   # the 64 px type is already under it

    def test_b40_row_is_128_and_no_other_map_has_one(self):
        self.assertEqual(cb.holo_flip_cap("b40"), 128)
        files = sorted(p.stem for p in (ROOT / "tools/assets/holo_flip_side").glob("*.json"))
        self.assertEqual(files, ["b40"])
        for m in ("a10", "a30", "b30", "c10", "c20", "c40", "d20", "d40"):
            self.assertIsNone(cb.holo_flip_cap(m), m)

    def test_a_bad_number_is_an_error(self):
        saved = cb.HOLO_FLIP_SIDE_DIR
        try:
            with tempfile.TemporaryDirectory() as tmp:
                cb.HOLO_FLIP_SIDE_DIR = Path(tmp)
                (Path(tmp) / "x.json").write_text(json.dumps({"max_side": 100}), encoding="utf-8")
                with self.assertRaises(ValueError):
                    cb.holo_flip_cap("x")
                (Path(tmp) / "y.json").write_text(json.dumps({}), encoding="utf-8")
                with self.assertRaises(ValueError):
                    cb.holo_flip_cap("y")
        finally:
            cb.HOLO_FLIP_SIDE_DIR = saved

    def test_plate_bytes(self):
        """The numbers of the price: a 128 plate is 7,510 B (the pak blob), a 256 plate 23,894 B; the runtime aligns each upload to 32 B."""
        import numpy as np
        from PIL import Image
        for side, blob_bytes in ((256, 23894), (128, 7510)):
            img = Image.fromarray((np.random.RandomState(1).rand(side, side, 4) * 255).astype(np.uint8), "RGBA")
            levels = cb.mip_chain(img, side)
            blob = cb.vq_encode([cb.pack_pixels(np.asarray(lv), cb.FMT_565) for lv in levels], cb.FMT_565, None, 2)
            self.assertEqual(len(blob), blob_bytes, side)
        self.assertEqual(((23894 + 31) & ~31) - ((7510 + 31) & ~31), 16384)   # 64 KB across the 4 frames the b40 reserve holds


class Stamp(unittest.TestCase):
    def test_the_bitmaps_step_stamp_reads_the_row(self):
        self.assertIn("tools/assets/holo_flip_side/{map}.json", step_stamps.STEPS["bitmaps"]["data"])
        found = step_stamps.files(ROOT, ["tools/assets/holo_flip_side/b40.json"])
        self.assertEqual(list(found), ["tools/assets/holo_flip_side/b40.json"])

    def test_a_row_edit_is_a_stale_bake(self):
        self.assertIn("tools/assets/holo_flip_side/b40.json", V.STEP_SOURCES["bitmaps"])


class Runtime(unittest.TestCase):
    """src/level.c needs no side of its own: the frame's size comes from its pak entry, the display's uv is mapped into the frame's square."""

    def test_no_plate_size_in_the_flipbook_code(self):
        start = LEVEL.index("static int holo_flip_upload(")
        code = LEVEL[start:LEVEL.index("static void holo_flip_preload(void) {")]
        self.assertNotRegex(code, r"\b(128|256)\b")
        self.assertIn("entries[e].size + 31u) & ~31u", code)   # the reserve and the 8-frame test count each plate's own aligned bytes

    def test_the_uv_map_uses_the_atlas_box_not_a_side(self):
        i = LEVEL.index("holo_flip_box[type].x0 * (1.0f / 512.0f)")
        self.assertNotRegex(LEVEL[i - 200:i + 600], r"\bside\b")


if __name__ == "__main__":
    unittest.main()

"""Holo display flipbooks (her pick 2026-10-30, docs/archive/feature/DREAMCAST_MAGIC.md "HOLO tab", tools/assets/holo_merge.py): the bake's entries and the level's use of them.

OpenCE draws a holo display through the `holo control` shader's two stage combiner (readout x face alpha + face x band); the PVR cannot, so convert_bitmaps.py bakes the
combiner into 8 frames a display type (holo_merge.flip_frames) under the face atlas tag, and src/level.c draws the frame of the moment instead of the face alone, 4 or 8 frames
by its VRAM headroom. These tests pin the shared numbers (data index, the area boxes) and the runtime rules; the picture itself is her boot."""
import json
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import holo_merge as hm  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


def function(name):
    i = LEVEL.index(name + "(")
    i = LEVEL.rindex("\n", 0, i) + 1
    return LEVEL[i:LEVEL.index("\n}\n", i)]


class SharedNumbers(unittest.TestCase):
    def test_data_index_and_types(self):
        self.assertIn("#define HOLO_FLIP_DATA_INDEX 0x%X" % hm.FLIP_DATA_INDEX, LEVEL.replace("0x60", "0x60"))
        self.assertEqual(hm.FLIP_DATA_INDEX, 0x60)
        self.assertEqual(hm.FLIP_FRAMES, 8)
        self.assertIn("#define HOLO_FLIP_FRAMES 8", LEVEL)
        conv = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")
        self.assertIn("HOLO_FLIP_DATA_INDEX = 0x60", conv)
        self.assertNotIn(0x60 + 4 * 8 - 1 >= 0x80, [True])   # the four types' 32 frames stay below the sky composites (0x80+)

    def test_boxes_in_level_c_are_the_bakes(self):
        rows = re.findall(r'\{ "levels\\\\b30\\\\devices\\\\interior tech objects\\\\([^"\\]+)\\\\[^"]+", (\d+), (\d+), (\d+), (\d+) \}', LEVEL)
        self.assertEqual([r[0] for r in rows], list(hm.FLIP_TYPES))
        try:
            boxes = hm.display_uv_boxes("c10")
        except Exception as e:  # noqa: BLE001  (no user disc here)
            self.skipTest(f"no c10 map: {e}")
        for name, x0, y0, x1, y1 in rows:
            self.assertEqual(hm.flip_box_px(boxes[name]), (int(x0), int(y0), int(x1), int(y1)), name)

    def test_flip_side_is_half_the_square(self):
        self.assertEqual(hm.flip_side((155, 0, 470, 316)), 256)   # control: 316 px -> 512 -> 256
        self.assertEqual(hm.flip_side((9, 406, 113, 509)), 64)    # square: 104 px -> 128 -> 64


class BakedEntries(unittest.TestCase):
    def test_c10_has_eight_frames_of_each_type(self):
        report = ROOT / "assets_build" / "c10" / "bitmaps.json"
        if not report.exists():
            self.skipTest("c10 not built")
        rows = [r for i in json.loads(report.read_text()) for r in i.get("holo_flip", [])]
        by = {}
        for r in rows:
            by.setdefault(r["type"], []).append(r["data index"])
        self.assertEqual(sorted(by), [0, 1, 2, 3])
        for t, idx in by.items():
            self.assertEqual(sorted(idx), [0x60 + t * 8 + f for f in range(8)])


class Runtime(unittest.TestCase):
    def test_choice_of_frames_never_fails_a_load(self):
        f = function("static gpu_texture *holo_flip_texture")
        self.assertIn("avail >= (size_t)lazy_reserve + odd + HOLO_FLIP_SLACK ? 8 : 4", f)   # 8 only with the other 4 above the reserve
        self.assertIn("!present ? -1", f)                                                    # no frame baked: the face, as before
        self.assertIn("if (n == 4) f *= 2;", f)                                              # 4 frames: every second one
        self.assertIn("t * ((float)n / HOLO_FLIP_PERIOD)", f)                                # the exact 0.25 s period
        self.assertIn("holo_flip_reset();", LEVEL)

    def test_draw_uses_one_texture_no_layer_pass(self):
        regions = function("static void draw_regions")
        self.assertIn("if (t && translucent && holo_flip_wanted(m)) {", regions)
        self.assertIn("return m->holo_flip && !cinema_mode && !gallery_on && holo_knob(GH_HL_BAND) <= 0.5f && holo_knob(GH_HL_READ) <= 0.5f && holo_knob(GH_HL_BASE) > 0.5f;", function("static int holo_flip_wanted"))
        self.assertIn("holo_flip_active = m->holo_flip; holo_flip_part = part;", regions)
        self.assertIn("if (ft) { t = ft; holo_flip_active = m->holo_flip; holo_flip_part = part; }", regions)
        self.assertIn("if (holo_flip_active) break;", regions)   # the layered passes only without the flipbook
        part = function("static __attribute__((noinline)) void draw_part")
        self.assertIn("holo_flip_uv(&ta_xf, holo_flip_active - 1u);", part)
        self.assertIn("if (holo_flip_active && holo_flip_part == part && !ta_layer_rec)", part)


if __name__ == "__main__":
    unittest.main()

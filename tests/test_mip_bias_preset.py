"""MIP BIAS 0.75 in all four QUALITY presets, saved (F-MIP-BIAS-PRESET, her call 2026-11-02): the runtime gate keeps a10 at 1.00 (F78 / F82 frozen). Host C: tests/settings_test.c, tests/menu_test.c."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def function(text, head):
    at = text.index(head)
    end = text.index("\n}\n", at)
    return text[at:end]


class MipBiasPreset(unittest.TestCase):
    def test_every_map_takes_the_bias(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        apply = function(level, "static void video_apply_options(const video_t *video) {")
        line = "gallery_bias = video && video->shader_mip_bias ? 3u : 0u;"
        self.assertIn(line, apply)   # every map 3 (0.75), a10 too (her 2026-11-10 lift, docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry)
        self.assertLess(apply.index(line), apply.index("#if SHADERS_TEST"))   # every image, not the test image only

    def test_every_preset_and_the_save(self):
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        table = menu[menu.index("const video_preset_t video_presets[VIDEO_PRESETS] = {"):]
        table = table[:table.index("};")]
        rows = [r for r in re.findall(r"\{([^{}]*)\}", table)]
        self.assertEqual(len(rows), 4)
        for r in rows:
            self.assertEqual(r.split(",")[-2].strip(), "1")   # MIP BIAS 0.75 (EYE ADAPT #218 is the last column now)
        self.assertIn("v->shader_mip_bias = p->shader_mip_bias;", menu)
        settings = (ROOT / "src/settings.c").read_text(encoding="utf-8")
        self.assertIn("(m->video.shader_mip_bias ? 0 : 8)", settings)   # byte 327 bit 3, inverted


if __name__ == "__main__":
    unittest.main()

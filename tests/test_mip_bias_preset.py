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
        line = "gallery_bias = !video ? 0u : video->texture_filter == VIDEO_TF_OFF ? 4u : video->texture_filter == VIDEO_TF_PLAIN ? 0u : 3u;"
        self.assertIn(line, apply)   # every map 3 (0.75), a10 too (her 2026-11-10 lift, docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry)
        self.assertLess(apply.index(line), apply.index("#if SHADERS_TEST"))   # every image, not the test image only

    def test_every_preset_and_the_save(self):
        menu = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        table = menu[menu.index("const video_preset_t video_presets[VIDEO_PRESETS] = {"):]
        table = table[:table.index("};")]
        rows = [r for r in re.findall(r"\{([^{}]*)\}", table)]
        self.assertEqual(len(rows), 4)
        for r in rows:
            self.assertEqual(r.split(",")[-2].strip(), "1")   # TEXTURE FILTER FAKE AF (VIDEO_TF_FAKE_AF = 1; EYE ADAPT #218 is the last column)
        self.assertIn("v->texture_filter = p->texture_filter;", menu)
        settings = (ROOT / "src/settings.c").read_text(encoding="utf-8")
        self.assertIn("out[SETTINGS_SIZE_TEXFILTER] = (uint8_t)(128 |", settings)   # byte 370, bit 7 = written
        self.assertNotIn("shader_mip_bias", settings)   # the old byte 327 bit 3 is read once, no longer written
        header = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        self.assertIn("VIDEO_TF_OFF 0", header)
        self.assertIn("VIDEO_TF_FAKE_AF 1", header)
        self.assertIn("VIDEO_TF_BILINEAR 2", header)

    def test_filter_row_note_and_clear(self):
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        self.assertIn("case VROW_TEXTURE_FILTER:", draw)
        note = "Keeps surfaces clear at a slant."
        self.assertIn(note, draw)
        self.assertLessEqual(len(note), 60)
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("if (tf_point) f->mode2 &= ~(3u << 13);", level)   # OFF: nearest, no mip bias; the filter bits are PVR_TA_PM2_FILTER (world_header writes through a pointer since F-FX-CARD-SQSEND)
        for lang in ("en", "pt", "ru", "fr", "it", "de", "ja", "el"):
            self.assertIn(note if lang == "en" else '"text": "%s"' % note,
                          (ROOT / ("src/lang_%s.json" % lang)).read_text(encoding="utf-8"), lang)


if __name__ == "__main__":
    unittest.main()

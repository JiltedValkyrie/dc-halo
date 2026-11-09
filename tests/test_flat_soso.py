"""#178 a10 bridge alert lens: a map-less soso whose colour is only its animation colour constant is drawn flat in that colour.

Synthetic shader fixtures only (no game data). convert_models.flat_colour picks the one shader by name; the flag bit and the
base-field colour are checked against the runtime constant in src/level.c (MODEL_SHADER_FLAT) and its draw branch.
OpenCE: rasterizer_xbox_models.c:1931-1953 (self_illumination_color from the animation colour), :1840 (base_map NONE, no texture)."""
import re
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT))
import convert_models as cm  # noqa: E402

LENS = "levels\\a10\\shaders\\light siren"
LOCK = "levels\\a10\\shaders\\obj-light lock"


def soso(path=LENS, lo=(1.0, 0.0, 0.0), hi=None, base=None, multi=None, detail=None):
    node = {"base map": base, "multipurpose map": multi, "detail map": detail,
            "animation color lower bound": lo, "animation color upper bound": lo if hi is None else hi}
    return SimpleNamespace(path=path, cls="soso", tag=SimpleNamespace(node=node))


class FlatSosoRule(unittest.TestCase):
    def setUp(self):   # the a10 build (convert_bsp.BUILD_MAP is set by convert_models.main; the flat rule is a10 only)
        self._saved = cm.cb.BUILD_MAP
        cm.cb.BUILD_MAP = "a10"

    def tearDown(self):
        cm.cb.BUILD_MAP = self._saved

    def test_light_siren_red_constant_is_flat_red(self):
        # (1, 0, 0) -> 0xBBGGRR = 0x0000FF
        self.assertEqual(cm.flat_colour(soso()), 0x0000FF)

    def test_colour_packs_bgr_order(self):
        # 0.25 / 0.5 / 1.0 -> R 64, G 128, B 255 -> 0xFF8040
        self.assertEqual(cm.flat_colour(soso(lo=(0.25, 0.5, 1.0))), 0xFF8040)

    def test_other_shader_name_untouched(self):
        # obj-light lock is map-less white too: it stays on the old path
        self.assertIsNone(cm.flat_colour(soso(path=LOCK, lo=(1.0, 1.0, 1.0))))

    def test_textured_or_masked_untouched(self):
        self.assertIsNone(cm.flat_colour(soso(base=SimpleNamespace(tag=object()))))
        self.assertIsNone(cm.flat_colour(soso(multi=SimpleNamespace(tag=object()))))
        self.assertIsNone(cm.flat_colour(soso(detail=SimpleNamespace(tag=object()))))

    def test_animated_or_black_untouched(self):
        self.assertIsNone(cm.flat_colour(soso(lo=(0.0, 0.0, 0.0))))
        self.assertIsNone(cm.flat_colour(soso(lo=(0.2, 0.0, 0.0), hi=(1.0, 0.0, 0.0))))

    def test_wrong_class_or_no_shader(self):
        s = soso()
        s.cls = "schi"
        self.assertIsNone(cm.flat_colour(s))
        self.assertIsNone(cm.flat_colour(None))

    def test_scope_is_one_shader_name_and_the_a10_build(self):
        self.assertEqual(cm.FLAT_SOSO_SHADERS, (LENS,))
        self.assertEqual(cm.FLAT_SOSO_MAPS, ("a10", "d40", "wizard"))   # the builds that place alert_light

    def test_other_build_keeps_the_old_output(self):
        # any build without the alert_light model: no flag; d40 and the wizard test map place it and get the flat lens as a10 does
        saved = cm.cb.BUILD_MAP
        try:
            for name in ("b30", "bloodgulch", ""):
                cm.cb.BUILD_MAP = name
                self.assertIsNone(cm.flat_colour(soso()), name)
            for name in ("a10", "d40", "wizard"):
                cm.cb.BUILD_MAP = name
                self.assertEqual(cm.flat_colour(soso()), 0x0000FF, name)
        finally:
            cm.cb.BUILD_MAP = saved

    def test_flag_bit_is_free(self):
        known = (1, 2, cm.SHADER_CC, cm.SHADER_CC_MAP, cm.SHADER_METER, cm.SHADER_SH4DER, 4, 0x1F << 8, 3 << 16, 0xF << 20, 1 << 19)
        mask = 0
        for k in known:
            self.assertEqual(mask & k, 0, hex(k))
            mask |= k
        self.assertEqual(cm.SHADER_FLAT & mask, 0)
        self.assertEqual(cm.SHADER_FLAT, 1 << 24)

    def test_runtime_constants_match(self):
        src = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
        self.assertRegex(src, r"#define MODEL_SHADER_FLAT \(1u << 24\)")
        self.assertIn("m->flat[i] = flags & MODEL_SHADER_FLAT ? base & 0xFFFFFFu : 0;", src)
        self.assertIn("m->tex[i] = base == 0xFFFFFFFFu || (flags & MODEL_SHADER_FLAT) ? -1 : find_entry(base, 0);", src)
        # the draw branch sits before the missing-texture skip, opaque only, colour through draw_kind 4
        branch = src.index("if (!t && m->flat && m->flat[shader] && kind == 0 && !sh4) {")
        skip = src.index("if (!t && kind != 4 && !sh4) { draw_part_missing = 1; continue; }")
        self.assertLess(branch, skip)
        self.assertRegex(src[branch:skip], r"draw_kind = 4;")
        self.assertRegex(src[branch:skip], r"prim_world\(&flat_model_header\);")
        self.assertIn("free(m->flat);", src)
        self.assertIn("pvr_poly_compile(&flat_model_header, &c);", src)
        self.assertRegex(src, r"(?m)^\s*m->flat = calloc\(")


if __name__ == "__main__":
    unittest.main()

"""#175 (her answer 2026-11-08: "bake it into the low and disable the detail from low"): the far Pelican's hull draws a baked twin of its base map (base x the shader's detail map) and skips its detail pass.

Converter: convert_bitmaps.py far_twin_table / apply_detail_bake / the FAR_TWIN_DATA_INDEX entry. Runtime: level.c far_twin_entry / far_twin_texture (guard: this load's lazy reserve), the pick in draw_regions' base pass (no detail skip: the far LOD sits past the detail reach).
The bake is mean-preserving (the hull's detail map averages 0.256: C = 2*C*D alone halves the brightness and pops dark past the far cut). Real-map cases skip without her Halo CE maps."""
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import convert_bitmaps as cbm  # noqa: E402

LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")


class Source(unittest.TestCase):
    def test_data_index_is_agreed_and_free(self):
        self.assertEqual(cbm.FAR_TWIN_DATA_INDEX, 0xB3)
        self.assertIn("#define FAR_TWIN_DATA_INDEX 0xB3", LEVEL)
        used = {cbm.HERO512_DATA_INDEX, cbm.SELF_ILLUM_DATA_INDEX, cbm.ENV_PROBE_DATA_INDEX, cbm.RIPPLE_DATA_INDEX, cbm.HOLO_FLIP_DATA_INDEX, 0xB1, 0xF0, 0xF4}
        self.assertNotIn(cbm.FAR_TWIN_DATA_INDEX, used)
        self.assertFalse(cbm.CC_COPY_DATA_INDEX <= cbm.FAR_TWIN_DATA_INDEX < cbm.CC_COPY_DATA_INDEX + cbm.CC_COPY_ROWS)

    def test_the_pick_and_the_guard(self):
        a = LEVEL.index("if (lod && t && kind == 0 && !m->num_limit[shader] && m->detail && m->detail[shader].tex >= 0) {")   # the base pass: only a shader with a detail row
        body = LEVEL[a:LEVEL.index("}\n", LEVEL.index("if (twin) t = twin;", a)) + 2]
        self.assertIn("far_twin_entry(m->tex[shader])", body)
        self.assertIn("far_twin_texture(te, tex_scope)", body)
        self.assertLess(LEVEL.index("static int far_twin_entry"), LEVEL.index("static void draw_regions("))
        g = LEVEL.index("static gpu_texture *far_twin_texture(int e, int scope) {")
        guard = LEVEL[g:LEVEL.index("\n}\n", g)]
        self.assertIn("vram_free_now() < ((entries[e].size + 31u) & ~31u) + lazy_reserve) return NULL;", guard)   # Parity P175: never under this load's lazy reserve (a50: 461 KB free, 448 KB reserve)
        self.assertLess(LEVEL.index("static uint32_t lazy_reserve"), g)

    def test_no_detail_skip(self):
        # the far LOD starts at about 44.5 wu, the detail layer reaches 24 wu at most (22.6 on the hull): a far hull never draws a detail pass, so no skip is needed (Parity P175)
        self.assertNotIn("/* #175: a far hull whose twin is resident has the detail baked in */", LEVEL)
        self.assertEqual(LEVEL.count("far_twin_entry(m->tex[shader])"), 1)   # the base pass only, behind `lod`
        self.assertIn("if (lod && t && kind == 0", LEVEL)


class Size(unittest.TestCase):
    """The twin is 128 px VQ, 7,510 B a map (the cost Parity passed and the tracker states). It followed the hull base map's own vehicle budget until 2026-11-14: a30 a50 b30 b40 c10 d40
    baked 256 px, 23,894 B (+16,384 B VRAM a map when a far Pelican draws)."""
    def test_the_cap_is_in_the_source(self):
        src = (ROOT / "tools/assets/convert_bitmaps.py").read_text(encoding="utf-8")
        self.assertEqual(cbm.FAR_TWIN_SIDE, 128)
        self.assertIn("if twin is not None:", src)
        self.assertIn("limit = min(limit, FAR_TWIN_SIDE)", src)
        self.assertLess(src.index("limit = min(veh[\"side\"]"), src.index("limit = min(limit, FAR_TWIN_SIDE)"))   # after the vehicle budget set the limit

    def test_built_maps_carry_the_small_twin(self):
        import struct
        built = sorted((ROOT / "assets_build").glob("*/bitmaps.pak"))
        if not built:
            self.skipTest("no built maps")
        seen = 0
        converter = (ROOT / "tools/assets/convert_bitmaps.py").stat().st_mtime
        for pak in built:
            if pak.stat().st_mtime < converter:   # baked before this converter: a rebake is pending, not a fault
                continue
            data = pak.read_bytes()
            if data[:4] != b"DCBM":
                continue
            count, = struct.unpack_from("<I", data, 4)
            for i in range(count):
                tag, _off, size, _ow, _oh, side, _fmt, _flags, _mips, index, _h = struct.unpack_from("<IIIHHHBBBBH8x", data, 8 + 32 * i)
                if index == cbm.FAR_TWIN_DATA_INDEX:
                    seen += 1
                    with self.subTest(map=pak.parent.name, tag=tag):
                        self.assertEqual((side, size), (128, 7510))
        if not seen:
            self.skipTest("no far twin in the built maps")


class Bake(unittest.TestCase):
    def setUp(self):
        self.decode = cbm.decode
        rng = np.random.default_rng(5)
        self.detail = np.clip(rng.normal(0.256 * 255, 0.08 * 255, (32, 32, 3)), 0, 255).astype(np.uint8)   # the hull's detail: mean 0.256
        cbm.decode = lambda m, bd: Image.fromarray(self.detail, "RGB")
        self.tag = SimpleNamespace(node={"bitmap data": [None]})

    def tearDown(self):
        cbm.decode = self.decode

    def test_brightness_is_kept_and_contrast_added(self):
        base = Image.new("RGBA", (128, 128), (120, 140, 100, 255))
        out = np.asarray(cbm.apply_detail_bake(None, base, (self.tag, 16.0, 16.0, 0))).astype(np.float32)
        ref = np.asarray(base).astype(np.float32)
        for c in range(3):
            self.assertAlmostEqual(float(out[..., c].mean()) / float(ref[..., c].mean()), 1.0, delta=0.03)   # not the 0.5 of 2*C*D
        self.assertGreater(float(out[..., 0].std()), 3.0)   # the mottling is there
        self.assertTrue((out[..., 3] == 255).all())          # alpha untouched

    def test_func_0_and_1_agree_once_the_mean_is_removed(self):
        base = Image.new("RGBA", (64, 64), (200, 200, 200, 255))
        a = np.asarray(cbm.apply_detail_bake(None, base, (self.tag, 4.0, 4.0, 0)))
        b = np.asarray(cbm.apply_detail_bake(None, base, (self.tag, 4.0, 4.0, 1)))
        self.assertTrue((a == b).all())

    def test_contrast_knob_softens(self):
        base = Image.new("RGBA", (64, 64), (128, 128, 128, 255))
        full = np.asarray(cbm.apply_detail_bake(None, base, (self.tag, 4.0, 4.0, 0))).astype(np.float32)
        saved, cbm.FAR_TWIN_CONTRAST = cbm.FAR_TWIN_CONTRAST, 0.5
        try:
            soft = np.asarray(cbm.apply_detail_bake(None, base, (self.tag, 4.0, 4.0, 0))).astype(np.float32)
        finally:
            cbm.FAR_TWIN_CONTRAST = saved
        self.assertLess(float(soft[..., 0].std()), float(full[..., 0].std()))

    def test_missing_detail_returns_the_base(self):
        cbm.decode = lambda m, bd: None
        base = Image.new("RGBA", (16, 16), (1, 2, 3, 255))
        self.assertIs(cbm.apply_detail_bake(None, base, (self.tag, 1.0, 1.0, 0)), base)

    def test_the_entry_is_only_for_the_hull_shader(self):
        self.assertEqual(cbm.FAR_TWIN_SHADERS, ("vehicles\\pelican\\shaders\\hull",))
        # the converter packs the twin under the same tag, and convert_tag leaves the gameplay entry alone without the hook
        src = (ROOT / "tools/assets/convert_bitmaps.py").read_text(encoding="utf-8")
        self.assertIn("convert_tag(m, t, None, FAR_TWINS[t.index])", src)
        self.assertIn("out_ents.append((t.index, FAR_TWIN_DATA_INDEX,", src)   # #315 sharding 2: convert_one hands the entry back, add_entries lays it out
        self.assertIn("if bi == 0 and twin is not None:", src)


if __name__ == "__main__":
    unittest.main()

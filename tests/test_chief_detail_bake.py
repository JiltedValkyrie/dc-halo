"""F-CHIEF-DETAIL-BAKE (her calls 2026-12-07, DEPARTURE perf): convert_bitmaps.apply_armour_detail bakes the Chief's armour detail layer and the first person hands' two
layers into their base maps (OpenCE's 2ab under the shader's mask, on that shader's own uv triangles): the gameplay 256, the bots' colour maps and the 512 twin (cutscenes
and matches). level.c drops the Chief's detail layers at load (no pass anywhere, his detail map never loaded); a match draws every Spartan with the 512 twin."""
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cb  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
BM = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")
from tests import xiso_config   # HALO_XISO: a named skip on the real-data class; the module imports without the disc
XISO = xiso_config.present()


def flat(v, size=4):
    return Image.fromarray(np.full((size, size, 4), (v, v, v, 255), np.uint8), "RGBA")


class Bake(unittest.TestCase):
    """apply_armour_detail on synthetic maps: decode is replaced by the detail / mask picture of the layer."""

    def run_bake(self, base, detail, red=None, func=0, mask=0, poly=None, scale=1.0):
        poly = poly if poly is not None else np.array([[[0.0, 0.0], [2.0, 0.0], [0.0, 2.0]]])   # the whole map
        dtag = SimpleNamespace(node={"bitmap data": ["detail"]})
        mtag = SimpleNamespace(node={"bitmap data": ["mask"]}) if mask else None
        orig = cb.decode
        cb.decode = lambda m, bd: detail if bd == "detail" else red
        try:
            return np.asarray(cb.apply_armour_detail(None, base, [([poly], dtag, scale, scale, func, mask, mtag)])).astype(int)
        finally:
            cb.decode = orig

    def test_double_biased_multiply(self):
        self.assertTrue((self.run_bake(flat(100), flat(128))[..., :3] == 100).all())    # detail 0.5: neutral (2 x 0.5 = 1, within a level)
        self.assertTrue((self.run_bake(flat(100), flat(255))[..., :3] == 200).all())    # detail 1: twice
        self.assertTrue((self.run_bake(flat(100), flat(64))[..., :3] == 50).all())      # a dark detail darkens, as the runtime layer did
        self.assertTrue((self.run_bake(flat(100), flat(64))[..., 3] == 255).all())      # alpha untouched

    def test_multiply_function(self):
        self.assertTrue((self.run_bake(flat(100), flat(255), func=1)[..., :3] == 100).all())   # ab: detail 1 is neutral

    def test_reflection_mask(self):
        red0 = self.run_bake(flat(100), flat(255), red=flat(0), mask=2)
        red1 = self.run_bake(flat(100), flat(255), red=flat(255), mask=2)
        inv1 = self.run_bake(flat(100), flat(255), red=flat(255), mask=1)
        self.assertTrue((red0[..., :3] == 100).all())    # mask 0: the neutral level, the map as it was
        self.assertTrue((red1[..., :3] == 200).all())    # mask 1: the full layer
        self.assertTrue((inv1[..., :3] == 100).all())    # the inverse mask

    def test_only_the_shaders_texels(self):
        out = self.run_bake(flat(100, 16), flat(255), poly=np.array([[[0.0, 0.0], [0.25, 0.0], [0.0, 0.25]]]))
        self.assertEqual(out[0, 0, 0], 200)      # inside the uv triangle
        self.assertEqual(out[15, 15, 0], 100)    # outside: another shader's (the visor's) texels stay plain

    def test_detail_filtered_to_the_texel_rate(self):
        checker = Image.fromarray(np.stack([np.indices((128, 128)).sum(0) % 2 * 255] * 3 + [np.full((128, 128), 255)], -1).astype(np.uint8), "RGBA")
        out = self.run_bake(flat(100, 32), checker, scale=10.0)
        self.assertLess(np.ptp(out[..., 0]), 12)   # a one-texel checker at 10 repeats over 32 texels averages to grey (the mip), not to aliasing stripes

    def test_detail_after_reflection_order(self):
        """OpenCE shader model flags bit 0 (detail after reflection): the layer lands over the reflection bake, else under it. Stubs: the reflection adds 20,
        the detail doubles (detail 1, 2ab)."""
        dtag = SimpleNamespace(node={"bitmap data": ["detail"]})
        poly = [np.array([[[0.0, 0.0], [2.0, 0.0], [0.0, 2.0]]])]
        saved = cb.decode, cb.apply_reflection, dict(cb.DETAIL_BAKE), dict(cb.REFLECT), cb.DETAIL_BAKE_ON
        cb.decode = lambda m, bd: flat(255)
        cb.apply_reflection = lambda m, img, r: Image.fromarray((np.asarray(img).astype(int) + [20, 20, 20, 0]).clip(0, 255).astype(np.uint8), "RGBA")
        try:
            cb.DETAIL_BAKE_ON = True
            cb.REFLECT.clear(); cb.REFLECT[7] = None
            got = {}
            for after in (False, True):
                cb.DETAIL_BAKE.clear(); cb.DETAIL_BAKE[7] = [(poly, dtag, 1.0, 1.0, 0, 0, None, after)]
                got[after] = int(np.asarray(cb.detail_and_reflection(None, flat(50), 7, True))[0, 0, 0])
            self.assertEqual(got[False], 120)   # the hands' order: (50 x 2) + 20
            self.assertEqual(got[True], 140)    # the Chief's armour: (50 + 20) x 2
            cb.DETAIL_BAKE.clear()
            self.assertEqual(int(np.asarray(cb.detail_and_reflection(None, flat(50), 7, True))[0, 0, 0]), 70)   # no layer: the reflection alone, as before
        finally:
            cb.decode, cb.apply_reflection = saved[0], saved[1]
            cb.DETAIL_BAKE.clear(); cb.DETAIL_BAKE.update(saved[2]); cb.REFLECT.clear(); cb.REFLECT.update(saved[3]); cb.DETAIL_BAKE_ON = saved[4]


class Wiring(unittest.TestCase):
    def test_converter_paths(self):
        self.assertIn("DETAIL_BAKE_ON = True", BM)
        self.assertIn("DETAIL_BAKE.update(detail_bake_table(m))", BM)
        self.assertEqual(BM.count("img = apply_armour_detail(m, "), 2)   # only in detail_and_reflection: under the reflection, over it
        self.assertEqual(BM.count("img = detail_and_reflection(m, img, tag.index, "), 3)   # the bots' maps, the gameplay map, the 512 twin
        bot = BM[BM.index("if bi == 0 and cc is not None and len(cc) == 3:"):]
        bot = bot[:bot.index("        else:")]
        self.assertLess(bot.index("img = apply_tint(m, img.convert(\"RGBA\"), (cc[1], cc[0]))"), bot.index("img = detail_and_reflection(m, img, tag.index, True)"))
        self.assertNotIn("apply_reflection(", bot)   # the reflection only through the helper
        hero = BM[BM.index("def hero512_entry(m, tag, floor_side=0):"):BM.index("    e = encode_hero512(img, floor_side)")]
        self.assertLess(hero.index("img = apply_tint(m, img, TINT[tag.index])"), hero.index("img = detail_and_reflection(m, img, tag.index, tag.index in TINT)"))
        self.assertNotIn("apply_reflection(", hero)
        self.assertIn('bool(int(n["shader model flags"] or 0) & 1)', BM)   # OpenCE _shader_model_detail_after_reflection_bit (models/models.c:162)

    def test_runtime_no_pass_and_the_match_512(self):
        body = LEVEL[LEVEL.index("static void chief_model_loaded(model_t *m) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("free(m->detail);\n    m->detail = NULL;", body)   # no layer: no pass in play, cutscenes, matches or the viewer; the detail map never preloaded
        self.assertIn("for (unsigned s = 0; mp_mode && s < m->shaders; s++) {", body)   # a match only (the campaign ELF has no DCE_MULTIPLAYER block)
        self.assertIn("const int hi = find_entry(entries[base].tag, HERO512_DATA_INDEX);", body)
        self.assertIn("entries[hi].flags |= TEXCAP_F_KEEP512;", body)   # past TEXCAP_MAX_SIDE; the Performance actor cap still applies
        self.assertIn("m->tex[s] = hi;", body)   # the 256 is never uploaded
        self.assertIn('printf("CHIEF MAPS: %u 512 copies (detail baked, no pass)\\n", n);', body)
        self.assertIn("    if (m->chief) chief_model_loaded(m);", LEVEL)   # load_slot
        self.assertIn("    if (!own) chief_model_loaded(m);", LEVEL)   # the player body (a shared mesh has the placed Chief's maps)
        self.assertIn("            if (nm->chief) chief_model_loaded(nm);", LEVEL)   # load_models
        self.assertIn("else if (name && !strcmp(name, HANDS_MODEL_NAME)) { free(m->detail); m->detail = NULL; }", LEVEL)   # the hands: baked, never drawn, not loaded
        self.assertNotIn("chief_detail_row", LEVEL)
        self.assertIn("#define MODEL_DETAIL_SKIN_SLOTS 1", LEVEL)   # the viewer's posed model only


@unittest.skipUnless(XISO, xiso_config.REASON)
class RealData(unittest.TestCase):
    def test_a30_table(self):
        import halotags as ht
        m = ht.load_map("a30")
        t = cb.detail_bake_table(m)
        paths = {m.tags[b].path: [(round(l[2], 3), l[4], l[5], l[6] is not None, l[7]) for l in layers] for b, layers in t.items()}
        bs = chr(92)
        self.assertEqual(paths[bs.join(("characters", "cyborg", "bitmaps", "cyborg"))], [(10.0, 0, 2, True, True)])   # the armour: 2ab, reflection mask, scale 10, detail after reflection
        self.assertEqual(sorted(paths[bs.join(("characters", "cyborg", "fp", "bitmaps", "cyborg hands"))]), [(6.0, 0, 0, False, False), (10.0, 0, 0, False, False)])   # rubber 6, armour 10, detail before the reflection
        self.assertEqual(len(paths), 2)


if __name__ == "__main__":
    unittest.main()

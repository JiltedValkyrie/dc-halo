"""F-RGB565-STRAGGLERS (tools/assets/opaque_runtime.py, convert_bitmaps.opaque_at_runtime): opaque-list base maps whose alpha the game never reads are stored RGB565.
Synthetic bsp / models.pak files, no retail data: the tier A / B derivation, the exclusions, a10 only for the metal relief family, the committed tables (tier B = the tag verified subset), the same VQ bytes as 4444."""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cbm  # noqa: E402
import opaque_runtime as orun  # noqa: E402

NONE = 0xFFFFFFFF


def dcb(mats, env=None, anim=()):
    """A minimal DCBS v7: mats = [(base tag, kind)], env = world_env flags per material, anim = animated material indices."""
    n = len(mats)
    mat_off, env_off = 160, 160 + 16 * n
    ta_off = env_off + 40 * n
    d = bytearray(ta_off + 80 * len(anim) + 32)
    d[:4] = b"DCBS"
    struct.pack_into("<II", d, 4, 7, n)
    struct.pack_into("<I", d, 64, mat_off)
    struct.pack_into("<II", d, 116, env_off, n)
    struct.pack_into("<II", d, 128, ta_off, len(anim))
    for i, (base, kind) in enumerate(mats):
        struct.pack_into("<IhHIHH", d, mat_off + 16 * i, 0, -1, 0, base, kind, 0)
        struct.pack_into("<I", d, env_off + 40 * i + 36, (env or [0] * n)[i])
    for k, i in enumerate(anim):
        struct.pack_into("<H", d, ta_off + 80 * k, i)
    return bytes(d)


def models_pak(shaders):
    """One DCMD model with the given (kind, base tag, flags) shaders."""
    table = 80
    m = bytearray(table + 16 * len(shaders))
    m[:4] = b"DCMD"
    struct.pack_into("<8H", m, 4, 0, 0, 0, 0, len(shaders), 0, 0, 0)
    struct.pack_into("<I", m, 36 + 16, table)
    for i, (kind, base, flags) in enumerate(shaders):
        struct.pack_into("<HHII", m, table + 16 * i + 4, 0, kind, base, flags)
    return b"DCMP" + struct.pack("<I", 1) + struct.pack("<III", 1, 20, len(m)) + bytes(m)


class Derive(unittest.TestCase):
    def derive(self, mats, shaders=(), only=None, **kw):
        with tempfile.TemporaryDirectory() as t:
            root = Path(t)
            (root / "bsp").mkdir()
            (root / "bsp" / "x.dcb").write_bytes(dcb(mats, **kw))
            (root / "models.pak").write_bytes(models_pak(list(shaders)))
            return orun.derive(root, only)

    def test_an_opaque_only_base_is_tier_a(self):
        self.assertEqual(self.derive([(10, 0), (11, 0)]), ([10, 11], []))

    def test_any_alpha_kind_excludes(self):
        for kind in (1, 2, 3, 4, 5):
            self.assertEqual(self.derive([(10, 0), (10, kind)]), ([], []), kind)

    def test_water_glass_flow_rows_exclude(self):
        for bit in (2, 8, 32):
            self.assertEqual(self.derive([(10, 0)], env=[bit]), ([], []), bit)
        self.assertEqual(self.derive([(10, 0)], env=[1]), ([10], []))   # a plain env cube row reads no base alpha

    def test_texanim_material_excluded(self):
        self.assertEqual(self.derive([(10, 0), (11, 0)], anim=(1,)), ([10], []))

    def test_model_users_are_tier_b_only_when_kind_0_and_flags_0(self):
        self.assertEqual(self.derive([(10, 0)], [(0, 10, 0)]), ([], [10]))
        self.assertEqual(self.derive([(10, 0)], [(3, 10, 0)]), ([], []))      # alpha tested model
        for flag in (2, 4, 8, 16, 32, 64, 1 << 19):                           # numeric, RAIN, CC, CC map, METER, SH4DER, HAIR
            self.assertEqual(self.derive([(10, 0)], [(0, 10, flag)]), ([], []), flag)

    def test_a_model_only_base_is_tier_b_not_tier_a(self):
        self.assertEqual(self.derive([(10, 0)], [(0, 20, 0)]), ([10], [20]))      # 20: no BSP material, kind 0 flags 0 model shader
        self.assertEqual(self.derive([(10, 0)], [(3, 20, 0)]), ([10], []))        # alpha tested model: out
        self.assertEqual(self.derive([(10, 0)], [(0, 20, 0)], only={10}), ([10], []))   # a10 family restriction applies to model-only bases too

    def test_only_restricts_the_answer_to_a_family(self):
        mats = [(10, 0), (11, 0), (12, 0)]
        self.assertEqual(self.derive(mats, [(0, 11, 0)], only={10, 11}), ([10], [11]))
        self.assertEqual(self.derive(mats, only=set()), ([], []))

    def test_no_base_is_not_listed(self):
        self.assertEqual(self.derive([(NONE, 0)]), ([], []))


class FakeTag:
    def __init__(self, index, cls="bitm", node=None, path="levels/x/bitmaps/t"):
        self.index, self.cls, self.node, self.path = index, cls, node, path


class Dep:
    def __init__(self, tag):
        self.tag = tag


class FakeMap:
    """just enough of a halotags map for verify_tier_b: senv / soso shaders naming base maps, and the bitmap tags."""
    def __init__(self, shaders, bitmaps):
        self.tags = [FakeTag(i, node={"bitmap data": [{"width": 8, "height": 8}]}) for i in range(bitmaps)]
        self.shaders = shaders   # (class, base tag, flags)

    def find(self, cls):
        key = {"senv": "shader environment flags", "soso": "shader model flags"}[cls]
        return [FakeTag(900 + i, cls, {"base map": Dep(self.tags[b]), key: f}) for i, (c, b, f) in enumerate(self.shaders) if c == cls]


class Verify(unittest.TestCase):
    def run_verify(self, shaders, tags, alpha=255, refs=None, decoded=True):
        fm = FakeMap(shaders, 8)
        saved = (orun.referrers, cbm.decode, cbm.choose, cbm.target_size, cbm.apply_texture_override, cbm.USE_IMPORT)
        orun.referrers = lambda m: refs or {}
        cbm.decode = lambda m, bd: Image.new("RGBA", (8, 8), (10, 20, 30, alpha)) if decoded else None
        cbm.choose = lambda *a, **k: ("default", 256)
        cbm.target_size = lambda *a, **k: (8, 8)
        cbm.apply_texture_override = lambda tag, img: img
        cbm.USE_IMPORT = True
        try:
            return orun.verify_tier_b(fm, tags)
        finally:
            orun.referrers, cbm.decode, cbm.choose, cbm.target_size, cbm.apply_texture_override, cbm.USE_IMPORT = saved

    def test_senv_flag_clear_is_ok_flag_set_is_dropped(self):
        self.assertEqual(self.run_verify([("senv", 1, 0)], [1])[0], [1])
        ok, dropped = self.run_verify([("senv", 1, 1)], [1])
        self.assertEqual((ok, list(dropped)), ([], [1]))

    def test_soso_bit2_ok_bit3_dropped_flag_0_needs_min_alpha(self):
        self.assertEqual(self.run_verify([("soso", 1, 4)], [1], alpha=0)[0], [1])        # not alpha tested: no decode needed
        self.assertEqual(list(self.run_verify([("soso", 1, 4 | 8)], [1])[1]), [1])       # alpha blended decal
        self.assertEqual(self.run_verify([("soso", 1, 0)], [1], alpha=0x80)[0], [1])    # every texel passes the test
        self.assertEqual(list(self.run_verify([("soso", 1, 0)], [1], alpha=0x7F)[1]), [1])

    def test_undecodable_other_referrer_and_synthetic_are_dropped(self):
        self.assertEqual(list(self.run_verify([("soso", 1, 0)], [1], decoded=False)[1]), [1])
        self.assertEqual(list(self.run_verify([("senv", 1, 0)], [1], refs={1: {("part", "bitmap")}})[1]), [1])
        self.assertEqual(list(self.run_verify([], [99])[1]), [99])
        self.assertEqual(self.run_verify([("senv", 1, 0)], [1], refs={1: {("senv", "bump map")}})[0], [1])   # a bump map referrer is not an alpha reader


class Rule(unittest.TestCase):
    def setUp(self):
        self.saved = (cbm.MAP_ID, cbm.OPAQUE_AT_RUNTIME)
        cbm.MAP_ID, cbm.OPAQUE_AT_RUNTIME = "a30", frozenset({7})

    def tearDown(self):
        cbm.MAP_ID, cbm.OPAQUE_AT_RUNTIME = self.saved
        cbm.OPAQUE_EXCLUDE.clear()

    def test_listed_default_base_takes_the_rule(self):
        self.assertTrue(cbm.opaque_at_runtime(7, "default", 0, None, None))

    def test_not_listed_other_category_other_data_index(self):
        self.assertFalse(cbm.opaque_at_runtime(8, "default", 0, None, None))
        for cat in ("sprite", "interface", "sky", "detail", "env", "lightmap"):
            self.assertFalse(cbm.opaque_at_runtime(7, cat, 0, None, None), cat)
        self.assertFalse(cbm.opaque_at_runtime(7, "default", 1, None, None))

    def test_a10_only_the_metal_relief_family(self):
        cbm.MAP_ID = "a10"
        self.assertFalse(cbm.opaque_at_runtime(7, "default", 0, None, None))   # a listed tag that is no relief base: a display or a lit panel stays as it is
        cbm.RELIEF_FROM_BUMP[7] = object()
        try:
            self.assertTrue(cbm.opaque_at_runtime(7, "default", 0, None, None))
        finally:
            del cbm.RELIEF_FROM_BUMP[7]

    def test_a10_table_holds_only_relief_bases_and_no_display(self):
        t = json.loads(orun.table_path("a10").read_text(encoding="utf-8"))
        self.assertEqual(t["map"], "a10")
        self.assertTrue(t["tags"] or t["tier_b_ok"])
        self.assertTrue(set(t["tags"]) | set(t["tier_b"]))
        # the display locks (tests/test_a10_displays_locked.py) name the display bitmap tag indices; none of them may be in the table
        from a10_displays_locked_data import LOCK
        display_tags = {tag for group in LOCK.values() for tag in group.get("bitmaps", {})}
        self.assertTrue(display_tags)
        self.assertFalse((set(t["tags"]) | set(t["tier_b"])) & display_tags)

    def test_bake_hooks_and_named_exceptions_keep_the_old_format(self):
        self.assertFalse(cbm.opaque_at_runtime(7, "default", 0, {"side": 64}, None))
        self.assertFalse(cbm.opaque_at_runtime(7, "default", 0, None, (1, 2, 3)))
        cbm.OPAQUE_EXCLUDE[7] = "test"
        self.assertFalse(cbm.opaque_at_runtime(7, "default", 0, None, None))
        cbm.OPAQUE_EXCLUDE.clear()
        for table in ("CC_COPIES", "ALPHA_FROM_BUMP", "TINT", "REFLECT", "WEAR"):
            getattr(cbm, table)[7] = (0,)
            try:
                self.assertFalse(cbm.opaque_at_runtime(7, "default", 0, None, None), table)
            finally:
                del getattr(cbm, table)[7]

    def test_tier_b_takes_only_the_verified_subset(self):
        self.assertTrue(cbm.OPAQUE_TIER_B)
        for m in orun.MAPS:
            t = json.loads(orun.table_path(m).read_text(encoding="utf-8"))
            if "tier_b_ok" not in t:
                continue
            self.assertLessEqual(set(t["tier_b_ok"]), set(t["tier_b"]), m)
            self.assertFalse(set(t["tier_b_ok"]) & {int(k) for k in t["tier_b_dropped"]}, m)
            self.assertEqual(set(t["tier_b_ok"]) | {int(k) for k in t["tier_b_dropped"]}, set(t["tier_b"]), m)
            self.assertEqual(orun.load(m, True), frozenset(t["tags"]) | frozenset(t["tier_b_ok"]), m)

    def test_tier_b_rule_is_the_opence_rule(self):
        src = (ROOT / "tools" / "assets" / "opaque_runtime.py").read_text(encoding="utf-8")
        for needle in ("rasterizer_xbox_models.c", ":1155-1180", ":1824-1834", "alpha_blended_decal", "0x80", "a senv user is alpha tested"):
            self.assertIn(needle, src)

    def test_565_costs_the_bytes_of_4444(self):
        rng = np.random.default_rng(1)
        img = Image.fromarray(rng.integers(0, 256, (64, 64, 4), dtype=np.uint8), "RGBA")
        levels = cbm.mip_chain(img, 64, None)
        sizes = [len(cbm.vq_encode([cbm.pack_pixels(np.asarray(lv), f) for lv in levels], f, None, 4)) for f in (cbm.FMT_565, cbm.FMT_4444)]
        self.assertEqual(sizes[0], sizes[1])


class Tables(unittest.TestCase):
    def test_committed_tables(self):
        for m in orun.MAPS:
            t = json.loads(orun.table_path(m).read_text(encoding="utf-8"))
            self.assertEqual(t["map"], m)
            self.assertEqual(t["tags"], sorted(set(t["tags"])))
            self.assertFalse(set(t["tags"]) & set(t.get("tier_b", ())), m)
            self.assertEqual(orun.load(m), frozenset(t["tags"]))
            self.assertEqual(orun.load(m, True), frozenset(t["tags"]) | frozenset(t.get("tier_b_ok", ())))

    def test_tables_are_bake_inputs(self):
        text = (ROOT / "tools" / "verify_build_inputs.py").read_text(encoding="utf-8")
        self.assertIn("tools/assets/opaque_runtime.py", text)
        self.assertIn("opaque_runtime/{m}.json", text)


if __name__ == "__main__":
    unittest.main()

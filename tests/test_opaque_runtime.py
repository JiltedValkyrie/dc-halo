"""F-RGB565-STRAGGLERS (tools/assets/opaque_runtime.py, convert_bitmaps.opaque_at_runtime): opaque-list base maps whose alpha the game never reads are stored RGB565.
Synthetic bsp / models.pak files, no retail data: the tier A / B derivation, the exclusions, a10 never, the committed tables, the same VQ bytes as 4444."""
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
    def derive(self, mats, shaders=(), **kw):
        with tempfile.TemporaryDirectory() as t:
            root = Path(t)
            (root / "bsp").mkdir()
            (root / "bsp" / "x.dcb").write_bytes(dcb(mats, **kw))
            (root / "models.pak").write_bytes(models_pak(list(shaders)))
            return orun.derive(root)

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

    def test_no_base_is_not_listed(self):
        self.assertEqual(self.derive([(NONE, 0)]), ([], []))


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

    def test_a10_never(self):
        cbm.MAP_ID = "a10"
        self.assertFalse(cbm.opaque_at_runtime(7, "default", 0, None, None))
        self.assertEqual(orun.load("a10"), frozenset())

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

    def test_tier_b_is_off_by_default(self):
        self.assertFalse(cbm.OPAQUE_TIER_B)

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
            self.assertEqual(orun.load(m, True), frozenset(t["tags"]) | frozenset(t.get("tier_b", ())))
        self.assertFalse(orun.table_path("a10").exists())

    def test_tables_are_bake_inputs(self):
        text = (ROOT / "tools" / "verify_build_inputs.py").read_text(encoding="utf-8")
        self.assertIn("tools/assets/opaque_runtime.py", text)
        self.assertIn("opaque_runtime/{m}.json", text)


if __name__ == "__main__":
    unittest.main()

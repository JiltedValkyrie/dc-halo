"""tools/assets/ring_sheen.py: the x10 ring's masked reflection record and the invented sky ring sheen (docs/archive/graphics/SPACE_RENDERING.md "Ring water sheen").
The map checks are optional: they run against the locally extracted maps."""
from pathlib import Path
import re
import sys
import unittest
from types import SimpleNamespace

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))

import env_reflect as er
import halotags as ht
import ring_sheen as rs


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
def load(name):
    try:
        return ht.load_map(name)
    except Exception:  # noqa: BLE001  (no extracted map on this machine)
        return None


@unittest.skipUnless(XISO, xiso_config.REASON)
class RecordTests(unittest.TestCase):
    def test_ext_carries_level_and_mask_tag(self):
        soso = {"perpendicular tint color": (0.1, 0.2, 0.3), "perpendicular brightness": 1.0, "parallel tint color": (1, 1, 1),
                "parallel brightness": 0.5, "reflection falloff distance": 0.0, "reflection cutoff distance": 0.0}
        row = er.env_entry(soso, SimpleNamespace(index=1693), rs.RING_SPEC, 1692)
        self.assertEqual((row[0], row[14] & 255, row[14] >> 8), (1693, rs.ENV_LEVEL_RING, 1692))
        row = er.env_entry(soso, None, rs.SKY_SPEC, 8)
        self.assertEqual((row[0], row[14] & 255, row[14] >> 8), (0xFFFFFFFF, rs.ENV_LEVEL_SKY_RING, 8))
        self.assertEqual(er.env_entry(soso, SimpleNamespace(index=5))[14], 1)   # the visor's row is unchanged

    def test_constants_match_runtime(self):
        text = (ROOT / "src" / "env_levels.h").read_text(encoding="utf-8")
        for name, value in (("ENV_LEVEL_RING", rs.ENV_LEVEL_RING), ("ENV_LEVEL_SKY_RING", rs.ENV_LEVEL_SKY_RING),
                            ("ENV_MASK_DATA_INDEX", rs.MASK_DATA_INDEX)):
            self.assertEqual(int(re.search(rf"#define {name} (\w+)", text).group(1), 0), value, name)


@unittest.skipUnless(XISO, xiso_config.REASON)
class MapTests(unittest.TestCase):
    def test_x10_ring_masks_with_its_multipurpose_red(self):
        m = load("a10")
        if m is None:
            self.skipTest("a10 unavailable")
        ring = [t for t in m.find("mode") if t.path == rs.X10_MODEL][0]
        found = [rs.env_source(m, ring, s["shader"]) for s in ring.node["shaders"]]
        self.assertEqual([f is not None for f in found], [True, False, False])   # the inner ring only (outer metal, multiply shadow: no)
        _, cube, spec, mask = found[0]
        self.assertEqual((cube.path, spec, m.tags[mask].path), ("scenery\\halo\\bitmaps\\cubemap halo", rs.RING_SPEC,
                                                                 "scenery\\halo\\bitmaps\\halo inner ring multi"))
        img = np.asarray(rs.mask_sources(m)[mask][1]())
        self.assertGreater(img.max(), 200)   # white oceans
        self.assertEqual(img.min(), 0)       # black land

    def test_sky_ring_mask_stays_on_the_ring_triangles(self):
        m = load("b30")
        if m is None:
            self.skipTest("b30 unavailable")
        sky = m.find("sky ")[0].node["model"].tag
        index = [i for i, s in enumerate(sky.node["shaders"]) if rs.is_sky_ring(s["shader"])][0]
        stand_in, cube, spec, base = rs.env_source(m, sky, sky.node["shaders"][index]["shader"])
        self.assertIsNone(cube)
        self.assertIs(spec, rs.SKY_SPEC)
        fog = m.find("sky ")[0].node["outdoor fog color"]
        self.assertAlmostEqual(stand_in["perpendicular tint color"][2], fog[2] * rs.X10_PERP[2])
        img = np.asarray(rs.sky_mask(m, sky, index, m.tags[base]))
        self.assertGreater(img.max(), 128)
        self.assertEqual(int(img[:, :8].max()), 0)        # the haze island (left edge of the map): no sheen
        self.assertLess(float((img > 0).mean()), 0.75)    # uncovered atlas texels stay 0

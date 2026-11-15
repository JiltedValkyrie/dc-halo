"""d40 oxy tank (#386, her b2 boot: d40 still drew Halo's own 335 triangle tank, not the lower-polygon one a10 uses).

d40 carries the tag levels\a10\devices\h oxy tank\h oxy tank, but import_3d.import_root only reads import/3d/<map>/ for a map other than a10, so the a10 hand cut
(import/3d/devices/h_oxy_tank, 198 triangles) never reached it. import/3d/d40/devices/h_oxy_tank is the same file. Data pin; skipped without import/3d."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
import sys
sys.path.insert(0, str(ROOT / "tools" / "assets"))
IMPORT = ROOT / "import" / "3d"


class OxyTankD40(unittest.TestCase):
    def test_d40_copy_is_the_a10_hand_cut(self):
        a10 = IMPORT / "devices" / "h_oxy_tank"
        d40 = IMPORT / "d40" / "devices" / "h_oxy_tank"
        if not a10.exists():
            raise unittest.SkipTest("import/3d has no a10 oxy tank")
        for name in ("h_oxy_tank.obj", "h_oxy_tank.mtl"):
            self.assertEqual((d40 / name).read_bytes(), (a10 / name).read_bytes(), name)

    def test_no_held_cut_or_disabled_manifest_for_it(self):
        import import_3d as i3
        self.assertNotIn("devices/h_oxy_tank", i3.HELD_CUTS.get("d40", ()))
        self.assertTrue(i3.override_enabled("d40", "model", "devices/h_oxy_tank", True))


if __name__ == "__main__":
    import sys
    sys.path.insert(0, str(ROOT / "tools" / "assets"))
    unittest.main()

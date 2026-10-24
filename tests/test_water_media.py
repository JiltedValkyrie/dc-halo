"""Water media (src/water.h, tools/assets/export_water.py): the DCWT file, OpenCE's scenario_get_fog_region_index / scenario_location_underwater
against an oracle, the level wiring, and the real maps (b30 sea, c10 swamp, d20 coolant) when the map files are there. The matfx environment
rows and the foot material 28 override are in tests/test_matfx.py (tests/matfx_test.c water_tests)."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import export_water as ew  # noqa: E402

# a b30 sea: plane (0, 0, 1, 12.5): s = z - 12.5, under water below it (z < 12.5); region 0 water, plane distance 0
SEA = (0.0, 0.0, 1.0, 12.5, 0)
# the c10 swamp: `distance to water plane` 0.4 shifts the surface up: under water when z - 3.0 + 0.4 < 0
SWAMP = (0.0, 0.0, 1.0, 3.0, 0)


class WaterTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            raise unittest.SkipTest("host gcc unavailable")
        cls.tmp = tempfile.mkdtemp()
        cls.exe = Path(cls.tmp) / "water_test.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                        str(ROOT / "tests/water_test.c"), "-lm", "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def run_lines(self, blob, lines):
        path = Path(self.tmp) / "f.dcw"
        path.write_bytes(blob)
        out = subprocess.run([str(self.exe), str(path)], input="\n".join(lines) + "\n", capture_output=True, text=True, check=True).stdout
        return out.splitlines()

    def test_parse_and_damage(self):
        blob = ew.pack([SEA], [(1, 0.0)])
        self.assertEqual(len(blob), 16 + 20 + 8)
        self.assertEqual(self.run_lines(blob, [])[0], "parse 0 1 1")
        self.assertTrue(self.run_lines(blob[:40], [])[0].startswith("parse -3"))
        bad = ew.pack([(0.0, 0.0, 1.0, 0.0, 3)], [(1, 0.0)])   # a plane's region past the regions
        self.assertTrue(self.run_lines(bad, [])[0].startswith("parse -4"))
        self.assertTrue(self.run_lines(b"XXXX" + blob[4:], [])[0].startswith("parse -1"))

    def test_designators(self):
        blob = ew.pack([SEA], [(1, 0.0)])
        out = self.run_lines(blob, ["U -1 0 0 0", "U -32768 0 0 5", "U -32768 0 0 20", "U 0 0 0 99", "U 5 0 0 0", "U -32767 0 0 0"])[1:]
        self.assertEqual(out, ["0",    # NONE: no fog
                               "1",    # plane designator, below the surface
                               "0",    # above it
                               "1",    # a region alone: the whole cluster is in it
                               "0",    # a region the BSP does not have
                               "0"])   # a plane the BSP does not have

    def test_plane_distance_shifts_the_surface(self):
        blob = ew.pack([SWAMP], [(1, 0.4)])
        out = self.run_lines(blob, ["U -32768 0 0 3.5", "U -32768 0 0 2.7", "U -32768 0 0 2.5"])[1:]
        self.assertEqual(out, ["0", "0", "1"])   # z - 3.0 + 0.4 < 0 only below z = 2.6

    def test_a_fog_that_is_not_water_is_never_underwater(self):
        blob = ew.pack([SEA], [(0, 0.0)])   # a snow fog region
        self.assertEqual(self.run_lines(blob, ["R -32768 0 0 5", "U -32768 0 0 5"])[1:], ["0", "0"])   # inside the region, not water

    def test_region_of_a_plane_is_the_planes(self):
        blob = ew.pack([(0.0, 0.0, 1.0, 0.0, 1)], [(0, 0.0), (1, 0.0)])
        self.assertEqual(self.run_lines(blob, ["R -32768 0 0 -1", "U -32768 0 0 -1", "R -32768 0 0 1"])[1:], ["1", "1", "-1"])


class WiringTest(unittest.TestCase):
    def test_level_loads_and_asks(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn('snprintf(path, sizeof(path), "%s/bsp/%s.dcw", map_root(), name);', text)
        self.assertIn("water_underwater(&water_set, clusters[c].fog, p)", text)
        self.assertIn("matfx_set_water_fn(water_at);", text)
        self.assertIn("free(water_data); water_data = NULL;", text)
        self.assertIn('"WATER fx: under=%lu of %lu  mat28 override=%lu', text)

    def test_foot_material_is_28_under_water(self):
        text = (ROOT / "src/footstep.c").read_text(encoding="utf8")
        self.assertIn("matfx_foot_material(hit, t.material)", text)
        self.assertIn("foot_snd((unsigned)foot, (unsigned)event, material)", text)
        self.assertIn("matfx_foot(foot, event, material, at, t.normal, player);", text)

    def test_the_staging_knows_the_file(self):
        for rel in ("tools/assets/build_map.py", "tools/assets/build_a10.py"):
            self.assertIn('".dcw"', (ROOT / rel).read_text(encoding="utf8"), rel)
        self.assertIn('".dcw"', (ROOT / "tools/disc_sort.py").read_text(encoding="utf8"))


class RealMapsTest(unittest.TestCase):
    """The water maps' fog tags: b30 / d20 flag 1, c10 flag 3 with the 0.4 wu water plane distance (read from the map; skipped without it)."""

    def test_water_maps(self):
        try:
            import halotags as ht
            import convert_bsp  # noqa: F401
        except Exception as e:  # noqa: BLE001
            self.skipTest(f"tools unavailable: {e}")
        got = {}
        for name in ("b30", "c10", "d20"):
            try:
                m = ht.load_map(name)
            except Exception as e:  # noqa: BLE001
                self.skipTest(f"{name} map file unavailable: {e}")
            scn = m.find("scnr")[0].node
            for entry in scn["structure bsps"]:
                if not entry["structure bsp"] or not entry["structure bsp"].tag:
                    continue
                short = entry["structure bsp"].tag.path.split("\\")[-1]
                r = ew.bsp_water(m, entry)
                if r:
                    got[short] = r
        self.assertTrue({"b30a", "c10_exteriora", "c10_exteriorb", "d20_exterior"} <= set(got), sorted(got))
        self.assertNotIn("b30b", got)   # its water fog tag has no region: no cluster can be under it
        self.assertAlmostEqual(got["c10_exteriora"][1][0][1], 0.4, places=5)
        self.assertEqual(got["b30a"][1][0][0], 1)


if __name__ == "__main__":
    unittest.main()

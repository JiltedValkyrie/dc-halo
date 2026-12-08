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
SEA = (0.0, 0.0, 1.0, 12.5, 0, 28)
# the c10 swamp: `distance to water plane` 0.4 shifts the surface up: under water when z - 3.0 + 0.4 < 0
SWAMP = (0.0, 0.0, 1.0, 3.0, 0, 28)


class WaterTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            raise unittest.SkipTest("host gcc unavailable")
        cls.tmp = tempfile.mkdtemp()
        cls.exe = Path(cls.tmp) / "water_test.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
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
        self.assertEqual(len(blob), 16 + 24 + 8)
        self.assertEqual(self.run_lines(blob, [])[0], "parse 0 1 1")
        self.assertTrue(self.run_lines(blob[:40], [])[0].startswith("parse -3"))
        bad = ew.pack([(0.0, 0.0, 1.0, 0.0, 3, 28)], [(1, 0.0)])   # a plane's region past the regions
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
        blob = ew.pack([(0.0, 0.0, 1.0, 0.0, 1, 28)], [(0, 0.0), (1, 0.0)])
        self.assertEqual(self.run_lines(blob, ["R -32768 0 0 -1", "U -32768 0 0 -1", "R -32768 0 0 1"])[1:], ["1", "1", "-1"])


    def test_media_crossing(self):
        """collisions.c:583-641: the plane shifted by the fog's plane distance, the normal facing the start, water from below."""
        blob = ew.pack([SEA], [(1, 0.0)])
        out = self.run_lines(blob, ["M -32768 0 0 20 0 0 5",      # down through z = 12.5 at t 0.5
                                    "M -32768 0 0 5 0 0 20",      # up through it: the normal faces the start (down)
                                    "M -32768 0 0 20 0 0 15",     # stays above
                                    "M -32768 0 0 5 0 0 1",       # stays below
                                    "M -1 0 0 20 0 0 5",          # no fog designator
                                    "M 0 0 0 20 0 0 5",           # a region alone is no plane
                                    "M -32767 0 0 20 0 0 5"])[1:]  # a plane the BSP does not have
        self.assertEqual(out[0], "0.5000 0 0 1 28")
        self.assertEqual(out[1], "0.5000 -0 -0 -1 28")   # n * -1: the zero components print as -0
        self.assertEqual(out[2:], ["0"] * 5)
        shifted = ew.pack([SWAMP], [(1, 0.4)])   # the surface at z = 3.0 - 0.4 = 2.6: from z 5 to z 0 crosses it at 2.4 / 5
        self.assertEqual(self.run_lines(shifted, ["M -32768 0 0 5 0 0 0"])[1], "0.4800 0 0 1 28")

    def test_plane_without_material_is_no_media(self):
        blob = ew.pack([(0.0, 0.0, 1.0, 12.5, 0, -1)], [(1, 0.0)])   # a10's planar smoke has none (collisions.c:358)
        self.assertEqual(self.run_lines(blob, ["M -32768 0 0 20 0 0 5", "U -32768 0 0 5"])[1:], ["0", "1"])

    def test_pretest_never_hides_a_crossing(self):
        blob = ew.pack([SEA], [(1, 0.0)])
        for z0, z1 in ((20, 5), (5, 20), (12.4, 12.6), (12.6, 12.4)):
            line = self.run_lines(blob, [f"M -32768 0 0 {z0} 0 0 {z1}"])[1]
            self.assertNotIn("NOPRETEST", line)
            self.assertNotEqual(line, "0")


class WiringTest(unittest.TestCase):
    def test_level_loads_and_asks(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn('snprintf(path, sizeof(path), "%s/bsp/%s.dcw", map_root(), name);', text)
        self.assertIn("water_underwater(&water_set, clusters[c].fog, p)", text)
        self.assertIn("matfx_set_water_fn(matfx_water_at);", text)   # 0a8ed0ef: the feet / effects test is matfx_water_at (the ocean's plane under OCEAN_GALLERY, else water_at)
        self.assertIn("gameplay_set_media(world_media);", text)
        self.assertIn("water_media(&water_set,clusters[c].fog,from,to,fraction,normal,&material)", text)
        self.assertIn("if(kind==GP_EVENT_PROJECTILE_WATER) { projectile_water_fx(id,pos,target);return; }", text)
        self.assertIn("matfx_vehicle(foot,(int)GP_WATER_WHICH(id),WATER_MATERIAL,pos,normal,GP_WATER_SCALE(id),(int)GP_WATER_MINE(id));", text)
        self.assertIn("free(water_data); water_data = NULL;", text)
        self.assertIn('"WATER fx: under=%lu of %lu  mat28 override=%lu', text)

    def test_foot_material_is_28_under_water(self):
        text = (ROOT / "src/footstep.c").read_text(encoding="utf8")
        self.assertIn("matfx_foot_material(hit, t.material)", text)
        self.assertIn("foot_snd_or_fallback((unsigned)foot, (unsigned)event, material)", text)   # F123: 28 first, its fallbacks (0, 1) only when the export cut 28's sound
        self.assertIn("matfx_foot(foot, event, material, at, t.normal, player);", text)

    def test_the_staging_knows_the_file(self):
        text = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf8")
        for name, part in (("stage_a10_disc", text[text.index("def stage_a10_disc("):text.index("def main(")]), ("stage_map", text[text.index("def stage_map("):text.index("def built(")])):
            self.assertIn('".dcw"', part, name)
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
        for short in ("b30a", "c10_exteriora", "c10_exteriorb", "d20_exterior"):
            self.assertTrue(all(p[5] == 28 for p in got[short][0]), short)   # every water plane carries the water material


if __name__ == "__main__":
    unittest.main()

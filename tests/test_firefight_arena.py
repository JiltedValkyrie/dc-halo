"""69 ARENA (Halo: DCE DEPARTURE): FIREFIGHT's BSP arenas. The baked table (tools/assets/arena_bake.py -> src/firefight_arenas.h) and the world's BSP parts (tests/firefight_arena_test.c),
that the table is current against the staged collision BSPs, and the level.c wiring behind FIREFIGHT_BSP_ARENA (off until a boot proves it)."""
import os
import subprocess
import sys
import unittest
from pathlib import Path

import test_firefight
from test_firefight import read

ROOT = Path(__file__).resolve().parents[1]


class ArenaHost(unittest.TestCase):
    run_c = test_firefight.FirefightHost.run_c   # the base class itself is not imported here (its tests would run twice)

    def test_table_and_world(self):
        self.assertIn("firefight_arena_test: ok", self.run_c(["tests/firefight_arena_test.c"]))

    def test_table_is_current(self):
        need = [ROOT / "assets_build/disc" / m / "bsp" / f"{b}.{e}" for m, b in (("b30", "b30a"), ("c40", "c40_a")) for e in ("dcb", "dcc")]
        if not all(p.exists() for p in need):
            self.skipTest("needs the staged b30a and c40_a BSPs")
        r = subprocess.run([sys.executable, str(ROOT / "tools/assets/arena_bake.py"), "--check"], capture_output=True, text=True, env=dict(os.environ, OPENBLAS_NUM_THREADS="1"))
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


class ArenaWiring(unittest.TestCase):
    def test_switch_and_paths(self):
        level = read("src/level.c")
        self.assertIn("#define FIREFIGHT_BSP_ARENA 0", level)   # the plane stays the default until a boot proves the BSP path
        self.assertIn("if (firefight_mode && !ff_world.bsp) return load_assets_firefight(name);", level)
        self.assertIn("if (firefight_mode) firefight_bsp_arena_before_models();", level)
        self.assertIn("if (firefight_mode) firefight_bsp_arena_after_models();", level)
        self.assertIn("ff_world.ground = bsp_arena ? firefight_bsp_ground : NULL;", level)
        self.assertIn("const int status = level_view(bsp_arena ? bsp_arena->bsp : \"ff\", controls, run_video, 1);", level)
        self.assertIn("for (unsigned i = 0; i < n; i++) firefight_bsp_spawn_spot(&orders[i], where);", level)
        self.assertNotIn("if (ff_world.bsp) return -1;", level)   # 9c: FFVEH reads the baked vehicle spots (firefight_vehicles.h ffvh_spawn_point_bsp)
        before = level[level.index("static void firefight_bsp_arena_before_models(void) {"):]
        before = before[:before.index("\n}\n")]
        for needle in ("coll_set_analytic(0);", "firefight_vehicles_load();", "objcoll_load_features(map_file(\"campaign/objfeat.pak\"))"):
            self.assertIn(needle, before)
        self.assertIn("if (!ff_world.bsp && cam[2] > 0.001f) {", level)   # no floor disc over a level

    def test_firefight_h_bsp_parts(self):
        h = read("src/firefight.h")
        self.assertIn("if (!w->bsp && b[2] < a[2] && b[2] < radius) {", h)   # the plane floor is not a BSP arena's
        self.assertIn("const float lim = ff_radius(w) - radius, lim2 = lim * lim, ox = ff_origin_x(w), oy = ff_origin_y(w);", h)


if __name__ == "__main__":
    unittest.main()

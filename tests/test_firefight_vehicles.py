"""FIREFIGHT / OUTPOST vehicles (FFVEH, Halo: DCE DEPARTURE; plan D:/tmp/patches/9c_ffveh_plan.md): the pure rules (src/firefight_vehicles.h,
tests/firefight_vehicles_test.c) and the level glue pins: the host's vehicles.bin is loaded for the run, FIREFIGHT owns its vehicles, the Warthog's model
is loaded without a BSP placement, the switch, the arena gravity reaching the vehicles, ffmaw carrying the three files."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def body(text, head):
    start = text.index(head)
    return text[start:text.index("\n}\n", start)]


class FirefightVehicleRules(unittest.TestCase):
    def test_rules(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/firefight_vehicles_test.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True).stdout
        self.assertIn("firefight_vehicles_test: ok", out, out)


class LevelGlue(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.level = (ROOT / "src/level.c").read_text(encoding="utf-8")

    def test_switch_and_load(self):
        self.assertIn("#ifndef FIREFIGHT_VEHICLES\n#define FIREFIGHT_VEHICLES 1\n#endif", self.level)
        load = body(self.level, "static void firefight_vehicles_load(void) {")
        self.assertIn("if (!FIREFIGHT_VEHICLES) return;", load)
        self.assertIn('vehicle_defs_load(map_file("vehicles.bin"), NULL, NULL);', load)
        ff = body(self.level, "static int load_assets_firefight(const char *name) {")
        self.assertLess(ff.index("firefight_vehicles_load();"), ff.index("if (load_models(name) < 0) return -1;"))
        tick = body(self.level, "static void firefight_vehicles_tick(unsigned events) {")
        self.assertIn("if (!FIREFIGHT_VEHICLES || !vehicle_ready || ff_veh.hog_type < 0) return;", tick)
        self.assertIn("firefight_vehicles_tick(events);", body(self.level, "static void firefight_tick(float dt, int accept, int back) {"))
        lf = self.level[self.level.index("int level_firefight("):]
        self.assertRegex(lf, r"firefight_gravity\(1\.0f\);\s*vehicle_defs_free\(\); vehicle_player_clear\(\);")

    def test_firefight_owns_its_vehicles(self):
        rec = body(self.level, "static void vehicles_reconcile(void) {")
        self.assertLess(rec.index("if (firefight_mode) { vehicle_lost_riders(); return; }"), rec.index("for (unsigned pi = 0; pi < vehicle_defs.placement_count; pi++)"))
        models = body(self.level, "static void vehicle_models_load(FILE *pakf, const uint32_t *table, uint32_t mcount, int16_t *loaded_as) {")
        self.assertIn("int used = firefight_mode && (int)t == ff_veh.hog_type;", models)
        self.assertIn("!used && !firefight_mode", models)   # the campaign's placement rule is unchanged outside FIREFIGHT

    def test_respawn_uses_the_dead_flag(self):
        """53 / the coordinator: destroyed is VEH_F_DEAD (the Warthog has max body 0 and never dies by OpenCE data, so abandoned = empty and flipped / outside)."""
        tick = body(self.level, "static void firefight_vehicles_tick(unsigned events) {")
        self.assertIn("st.dead = (v->flags & VEH_F_DEAD) != 0;", tick)
        self.assertIn("ffvh_hog_respawn(&st, ff_arena_of(&ff_world)->radius)", tick)

    def test_arena_gravity_reaches_the_vehicles(self):
        """Item 7: TERMINUS's gravity scale (T2) is firefight_gravity, which sets the vehicles' too; every vehicle force reads VEHICLE_G."""
        grav = body(self.level, "static void firefight_gravity(float scale) {")
        self.assertIn("vehicle_set_gravity_scale(scale);", grav)
        vh = (ROOT / "src/vehicle.h").read_text(encoding="utf-8")
        self.assertIn("#define VEHICLE_G (VEHICLE_GRAVITY * vehicle_gravity_scale())", vh)
        vc = (ROOT / "src/vehicle.c").read_text(encoding="utf-8")
        self.assertGreaterEqual(len(re.findall(r"\bVEHICLE_G\b", vc)), 4)

    def test_ffmaw_carries_the_vehicle_files(self):
        sys.path.insert(0, str(ROOT / "tools/assets"))
        import build_map
        for f in ("vehicles.bin", "vehcoll.pak", "vehfeat.pak"):
            self.assertIn(f, build_map.FIREFIGHT_HOST_FILES)
        self.assertNotIn("vehpaths.bin", build_map.FIREFIGHT_HOST_FILES)


if __name__ == "__main__":
    unittest.main()

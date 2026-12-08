"""The fuel rod ball, the Hunter charge glow and the Banshee wingtip ribbon (her order 2026-11-04; src/energy_glow.h, level.c draw_projectiles / draw_trail_quads / draw_wing_ribbons /
draw_hunter_charge_glow; FEATURE_GAPS F-FUEL-BALL, F-FUEL-TRAIL, F-HUNTER-CHARGE, F-WINGTIP). The numbers are host tested in C (tests/fuel_fx_test.c); level.c cannot be built on the
host, so its glue is pinned as source text. The data pin reads the baked weapons.json where a bake exists: the Hunter's fuel rod def is a charge-cycle AI trigger, the Banshee's is not.
Run: python -m unittest tests.test_fuel_fx"""
import json
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Numbers(unittest.TestCase):
    def test_c_header(self):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("no gcc")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "fuel_fx_test.exe"
            build = subprocess.run([cc, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                                    str(ROOT / "tests/fuel_fx_test.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("fuel_fx_test: ok", run.stdout)


def function_body(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


class Wiring(unittest.TestCase):
    level = (ROOT / "src/level.c").read_text(encoding="utf8")

    def test_ball_is_scaled_for_the_ground_fuel_rod_only(self):
        body = function_body(self.level, "static int fuel_rod_ground_scan(unsigned def) {")
        self.assertIn("fuel_charge_ticks(f, t)", body)
        cache = function_body(self.level, "static int fuel_rod_ground_def(unsigned def) {")   # scanned once per def: not every shot every frame
        self.assertIn("static uint64_t asked, yes;", cache)
        self.assertIn("if (fuel_rod_ground_scan(def)) yes |= 1ull << def;", cache)
        self.assertIn("key != (const void *)wpn_variant_at(0) || key_count != wpn_variant_count()", cache)   # a new weapons.bin table clears it   # a charge cycle AI trigger: the Hunter and the spec-ops grunt, never the Banshee (no actor variant fires its def)
        branch = self.level[self.level.index("} else if (d->render_class == WPN_RENDER_BOLT) {"):self.level.index("} else if (d->render_class == WPN_RENDER_GRENADE) {")]
        self.assertIn("const int fuel = fuel_rod_ground_def(p->def);", branch)
        self.assertIn("if (fuel) { size *= ENERGY_FUEL_BALL_K; energy_shot_core_min = ENERGY_FUEL_CORE_MIN_PX; energy_shot_halo_min = ENERGY_FUEL_HALO_MIN_PX; }", branch)
        self.assertIn("energy_shot_core_min = ENERGY_CORE_MIN_PX; energy_shot_halo_min = ENERGY_HALO_MIN_PX;", branch)   # the floors go back: no other shot is touched
        self.assertIn("if (fuel) draw_energy_trail_spec(&ENERGY_SPEC_FUEL, i, p, head,", branch)
        self.assertLess(branch.index("draw_energy_shot(head, tail, size,"), branch.index("energy_shot_core_min = ENERGY_CORE_MIN_PX;"))
        self.assertLess(branch.index("energy_shot_core_min = ENERGY_CORE_MIN_PX;"), branch.index("draw_energy_trail_spec(&ENERGY_SPEC_FUEL"))

    def test_the_default_floors_are_the_old_constants(self):
        self.assertIn("static float energy_shot_core_min = ENERGY_CORE_MIN_PX, energy_shot_halo_min = ENERGY_HALO_MIN_PX;", self.level)
        self.assertIn("#define SHOT_HALO(px) energy_halo_px_min((px), energy_shot_halo_min)", self.level)
        body = function_body(self.level, "static void draw_energy_shot(")
        self.assertNotIn("energy_halo_px(", body)
        self.assertNotIn("ENERGY_CORE_MIN_PX", body)

    def test_trail_floor_is_per_form(self):
        body = function_body(self.level, "static void draw_trail_quads(")
        self.assertIn("const float floor_px = shz_fmaxf(streak_min_px, sp->min_px);", body)
        self.assertNotIn("streak_min_px);\n", body.replace("shz_fmaxf(streak_min_px, sp->min_px);", ""))   # no other use of the bare frame floor

    def test_needle_call_is_the_same(self):
        self.assertIn("if (!attached) draw_energy_trail(i, p, head, ENERGY_NEEDLER_RGB);", self.level)
        self.assertIn("{ draw_energy_trail_spec(&ENERGY_SPEC_NEEDLE, slot, p, head, base_rgb); }", self.level)

    def test_charge_glow(self):
        body = function_body(self.level, "static void draw_hunter_charge_glow(void) {")
        self.assertIn("!a->fire.held", body)                                    # the trigger held down: ai_fire_t.held counts the charge cycle
        self.assertIn("fuel_charge_ticks(f, t)", body)                       # fuel rod triggers only (charging 37, rate 10)
        self.assertIn("energy_charge_near(a->pos[0] - cam[0], a->pos[1] - cam[1], a->pos[2] - cam[2])", body)   # the 150 wu cull
        self.assertIn("verts_left < ENERGY_CHARGE_VERTS + ENERGY_HALO_VERTS", body)   # the halo gate: it drops first when the list fills
        self.assertEqual(body.count("emit_glow_quad("), 2)                      # 8 vertices
        self.assertIn("HELD_MUZZLE_MAX_AGE", body)                              # the captured muzzle while fresh, else the ready hands point
        self.assertIn("held_ready_point(", body)
        top = function_body(self.level, "static void draw_projectiles(void) {")
        self.assertIn("draw_hunter_charge_glow();", top)
        self.assertLess(top.index("draw_hunter_charge_glow();"), top.index("for (int i = 0; i < GP_MAX_PROJECTILES; i++) {"))
        self.assertLess(top.index("if (!walk_mode || cinema_mode || !campaign_mode) return;"), top.index("draw_hunter_charge_glow();"))

    def test_wingtip_ribbon_follows_function_c(self):
        body = function_body(self.level, "static void draw_wing_ribbons(void) {")
        self.assertIn("t->vehicle_type != DCVH_VEHICLE_ALIEN_FIGHTER", body)   # the Banshee, not the Ghost
        self.assertIn("vehsound_mode_value(VEHSND_VEH_BOOST, &in) - 0.1f) * 5.0f", body)   # function C: `wingtip contrail new`, bounds 0.1 .. 0.3, clip and normalise
        find = function_body(self.level, "static void wing_marker_find(")   # the marker scan is once per loaded model, not per frame
        self.assertIn('"wingtip", 7', find)
        self.assertIn("n < 2", find)
        self.assertNotIn("strncasecmp", body)
        self.assertIn("if (wing_marker[v->type].data != m->data) wing_marker_find(v->type, m);", body)
        self.assertLess(body.index("energy_charge_near(v->com[0] - cam[0]"), body.index("vehsound_sample(t, v, &in);"))   # the range test comes before the sample and the pose
        self.assertLess(body.index("vehsound_sample(t, v, &in);"), body.index("vehicle_node_pose(&vehicle_defs, v, &vp);"))
        self.assertIn("wing_release(vi);", body)   # a destroyed or removed Banshee gives its slot back
        self.assertIn("if (old >= 0) wing_owner[old] = 0;", function_body(self.level, "static void wing_release(int vi) {"))   # off or far: the ribbon slot is given back, it restarts at the wing
        tip = function_body(self.level, "static void draw_wing_tip(")
        self.assertIn("energy_trail_sample_spec(&ENERGY_SPEC_WING,", tip)
        self.assertIn("draw_trail_quads(&ENERGY_SPEC_WING, pts, age, 0xffe8e8e8u, c, 1);", tip)
        reset = function_body(self.level, "static void energy_history_reset(void) {")
        self.assertIn("memset(wing_trail, 0, sizeof(wing_trail));", reset)
        self.assertIn("memset(wing_owner, 0, sizeof(wing_owner));", reset)
        self.assertIn("memset(wing_marker, 0, sizeof(wing_marker));", reset)
        self.assertIn("#define WING_SLOTS 3", self.level)
        self.assertIn("draw_wing_ribbons();", function_body(self.level, "static void draw_projectiles(void) {"))

    def test_charge_test_is_the_ai_fire_one(self):
        # level.c cannot see ai_fire.h's body (gameplay.c compiles it): the twin must stay the same two statements
        twin = function_body(self.level, "static inline unsigned fuel_charge_ticks(")
        original = function_body((ROOT / "src/ai_fire.h").read_text(encoding="utf8"), "static inline uint8_t ai_fire_charge_ticks(")
        for line in ("if (!t || p->rate_of_fire != 0.0f || !(t->rof_initial > 0.0f || t->rof_final > 0.0f)) return 0;", "t->charging_ticks > 255u ? 255u :"):
            self.assertIn(line, twin)
            self.assertIn(line, original)

    def test_banshee_bomb_is_not_scaled(self):
        # the bomb (vehicles\banshee\banshee bomb) is a model projectile, never the BOLT branch; the Banshee fuel rod bolt is not a ground fuel rod
        self.assertNotIn("banshee", function_body(self.level, "static int fuel_rod_ground_scan(unsigned def) {").lower())


class Data(unittest.TestCase):
    def test_fuel_rods_are_bolts_and_only_the_ground_ones_are_charge_cycles(self):
        seen = 0
        for path in sorted((ROOT / "assets_build").glob("*/weapons.json")):
            data = json.loads(path.read_text(encoding="utf8"))
            defs = data["projectiles"]
            ground = {t["projectile_def"] for t in data["ai_triggers"] if t.get("charging_ticks", 0) > 0 and max(t["rate_of_fire"]) > 0 and t["projectile_def"] < len(defs)}
            for index, d in enumerate(defs):
                if "fuel rod" not in d["path"]:
                    continue
                self.assertEqual(d["render"], 1, (path, d["path"]))   # BOLT: the bolt branch draws it
                if d["path"].startswith("vehicles\\banshee"):
                    self.assertNotIn(index, ground, (path, d["path"]))
                    seen += 1
                else:
                    self.assertIn(index, ground, (path, d["path"]))
                    seen += 1
        if not seen:
            self.skipTest("no baked weapons.json")


if __name__ == "__main__":
    unittest.main()

"""FIREFIGHT / OUTPOST vehicles (FFVEH, Halo: DCE DEPARTURE; plan <patches>/9c_ffveh_plan.md): the pure rules (src/firefight_vehicles.h,
tests/firefight_vehicles_test.c) and the level glue pins: the host's vehicles.bin is loaded for the run, FIREFIGHT owns its vehicles, the Warthog's model
is loaded without a BSP placement, the switch, the arena gravity reaching the vehicles, ffmaw carrying the three files."""
import os
import sys
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import lang_strings  # noqa: E402  (D2: source() is the English view of a hooked file)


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
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), "-I", str(ROOT / "third_party/sh4der-core/include"), "-I", str(ROOT / "third_party/sh4dow-dc/include"),
                            str(ROOT / "tests/firefight_vehicles_test.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True).stdout
        self.assertIn("firefight_vehicles_test: ok", out, out)


class LevelGlue(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.level = lang_strings.source(ROOT / "src/level.c")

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
        self.assertRegex(lf, r"firefight_gravity\(1\.0f\);\s*(?:fx_set_spark_scale\(1\.0f\);[^\n]*\s*)?(?:gameplay_set_player_damage_scale\(1\.0f\);[^\n]*\s*)?(?:gameplay_set_overshield_decay\(0\);[^\n]*\s*)?vehicle_defs_free\(\); vehicle_player_clear\(\);")

    def test_firefight_owns_its_vehicles(self):
        rec = body(self.level, "static void vehicles_reconcile(void) {")
        self.assertLess(rec.index("if (firefight_mode) { vehicle_lost_riders(); return; }"), rec.index("for (unsigned pi = 0; pi < vehicle_defs.placement_count; pi++)"))
        models = body(self.level, "static void vehicle_models_load(FILE *pakf, const uint32_t *table, uint32_t mcount, int16_t *loaded_as) {")
        self.assertIn("int used = firefight_mode && ((int)t == ff_veh.hog_type || (int)t == ff_veh.ghost_type || (int)t == ff_veh.turret_type);", models)
        self.assertIn("!used && !firefight_mode", models)   # the campaign's placement rule is unchanged outside FIREFIGHT

    def test_respawn_uses_the_dead_flag(self):
        """53 / the coordinator: destroyed is VEH_F_DEAD (the Warthog has max body 0 and never dies by OpenCE data, so abandoned = empty and flipped / outside)."""
        tick = body(self.level, "static void firefight_vehicles_tick(unsigned events) {")
        self.assertIn("st.dead = (v->flags & VEH_F_DEAD) != 0;", tick)
        self.assertIn("ffvh_hog_respawn(&st, ff_radius(&ff_world))", tick)   # 69 ARENA: the barrier of a BSP arena too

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

    def test_ffveh2_drivers_and_seats(self):
        """FFVEH2: the arena's firing positions and a bot driver's target feed the drivers (the campaign's view comes back at the run's end); the seat plan runs
        after the allies' foot plans, a seated bot sits through vehicle_enter_actor + GP_AI_SEATED and leaves through vehicle_actor_try_exit."""
        load = body(self.level, "static void firefight_vehicles_load(void) {")
        self.assertIn("vehicle_ai_view = firefight_vehicle_ops();", load)
        self.assertIn("static const vehicle_fighter_ops_t ff_vehicle_glue = { NULL, ffv_target, ffv_positions, vf_sight, NULL };", self.level)
        lf = self.level[self.level.index("int level_firefight("):]
        self.assertIn("vehicle_ai_view = &vehicle_fighter_glue;", lf)
        tick = body(self.level, "static void firefight_tick(float dt, int accept, int back) {")
        self.assertRegex(tick, r"firefight_allies_frame\(dt\);[^\n]*\n\s*firefight_hog_seats\(\);")
        seats = body(self.level, "static void firefight_hog_seats(void) {")
        self.assertIn("if (vehicle_enter_actor(&vehicles, &vehicle_defs, wi, seat, b->actor)) a->ai_flags |= GP_AI_SEATED;", seats)
        self.assertIn("vehicle_actor_try_exit(b->actor)", seats)
        self.assertIn("ffa_reviver(&gameplay, &ff_allies)", seats)   # the same pick as ffa_frame's (d2)
        self.assertIn("ffh_assign(&in, bots, &out);", seats)
        self.assertIn("if (vehicle_ai_driver(vi)->order) vehicle_ai_go_to(&vehicles, vi, NULL);", seats)   # P4's choice is not reset every check
        tgt = body(self.level, "static int ffv_target(void *user, int slot, float pos[3]) {")
        self.assertIn("if (!ff_is_bot_id(a->id)) return vf_target(user, slot, pos);", tgt)

    def test_ffveh3_the_ghost_waves(self):
        """FFVEH3: COVENANT waves 4 and 8 (ffvh_ghost_wave, host tested above): one Ghost with the roster's elite (else its jackal, as the seat's actor kinds allow)
        seated by the campaign's way, the driver counted as one of the wave's units; no Ghost: +3 infantry; an empty Ghost from an earlier wave goes at a wave's end;
        a prize Ghost takes a bot only by a DRIVE / PICK_UP order."""
        load = body(self.level, "static void firefight_vehicles_load(void) {")
        self.assertIn("ff.side == FF_SIDE_COVENANT", load)
        self.assertIn("DCVH_VEHICLE_ALIEN_SCOUT", load)
        models = body(self.level, "static void vehicle_models_load(FILE *pakf, const uint32_t *table, uint32_t mcount, int16_t *loaded_as) {")
        self.assertIn("(int)t == ff_veh.ghost_type", models)
        start = body(self.level, "static void firefight_ghost_wave_start(void) {")
        self.assertIn("ffvh_ghost_wave(ff.side, ff.dir.wave, ff_dir_is_mayhem(&ff.dir), host, roster >= 0 && gi >= 0, firefight_live_vehicles() - firefight_pool_live(), &extra)", start)
        self.assertIn("ff.dir.to_spawn += extra;", start)
        self.assertIn("if (ff.dir.to_spawn) ff.dir.to_spawn--;", start)
        self.assertIn("vehicle_enter_actor(&vehicles, &vehicle_defs, vi, seat, i)) a->ai_flags |= GP_AI_SEATED;", start)
        roster = body(self.level, "static int firefight_ghost_driver_roster(void) {")
        self.assertIn("const uint8_t want[2] = { GP_ELITE, GP_JACKAL };", roster)
        self.assertIn("ai_kinds", roster)
        end = body(self.level, "static void firefight_ghosts_wave_end(int ended_wave) {")
        self.assertIn("ffvh_ghost_despawn(&st, ended_wave - (int)ff_veh.ghost_wave[k])", end)
        tick = body(self.level, "static void firefight_vehicles_tick(unsigned events) {")
        self.assertLess(tick.index("firefight_ghosts_wave_end(ff.dir.ended_wave);"), tick.index("firefight_ghost_wave_start();"))
        prize = body(self.level, "static void firefight_ghost_prize_seats(void) {")
        self.assertIn("order != FFB_DRIVE_DRIVE && order != FFB_DRIVE_PICK_UP", prize)
        self.assertIn("v->driver >= 0", prize)   # only a driverless Ghost is a prize

    def test_ffveh4_the_engine_loops(self):
        """FFVEH4: "ff" is in no sfx area, so the level gives vehsound the mask of FIREFIGHT's types (the loop entries of the Warthog / Ghost only; tests/vehsound_test.c)
        and puts the campaign's area rule back at the run's end; the serial line prints the bytes against the budget."""
        load = body(self.level, "static void firefight_vehicles_load(void) {")
        self.assertIn("vehsound_set_types(vehicle_ready ? mask : 0u);", load)
        self.assertLess(load.index("ff_veh.ghost_type = (int16_t)t;"), load.index("vehsound_set_types("))
        lf = self.level[self.level.index("int level_firefight("):]
        self.assertIn("vehsound_set_types(0);", lf)
        self.assertIn("FIREFIGHT vehicle sound: %s, %lu B of loop and impulse clips", self.level)
        vs = (ROOT / "src/vehsound.c").read_text(encoding="utf-8")
        self.assertIn("for (uint32_t i = 0; i < vs_block_rows && !MASKED; i++) {", vs)   # the campaign's area loop, untouched with no mask (MASKED = a type mask or the sentinels' deferred hum)
        self.assertIn("#define MASKED (vs_type_mask || vs_actor_loops)", vs)

    def test_ffvsnd_the_engine_loops_load_first(self):
        """9c FFVSND (her 2nd playtest, build 513: "Where are the vehicle sounds when driving?"): a FIREFIGHT run preloads every weapon, projectile, response and
        melee sound of its host; on c40 and d40 that fills the AICA budget (about 1 KB / 3 KB left of 1,769,472 B), so the loops, loaded last, did not fit and the
        Warthog drove silent. In FIREFIGHT with vehicles the loops now load before every other preload (the plane and the BSP arena share this level_view block),
        the one-shots after the weapons; the campaign keeps its order (vehicle sound after ambient). The per-frame update is not gated: every created vehicle is a source."""
        view = self.level[self.level.index("    if (sfx_up) {  /* missing sfx files just mean silence */"):]
        view = view[:view.index('    load_phase("sounds");')]
        first = view.index("ff_vs_ok = vehsound_load(map_file(\"sfx/vehsfx.bin\"), vehicle_sound_marker, NULL);")
        self.assertIn("if (firefight_mode && (vehicle_ready || FF_HUM)) {   /* a sentinel run's host without vehicles still has the sentinels' hum */\n            loading_show(\"Loading vehicle sound\",\"vehsfx.bin\");", view)
        self.assertLess(view.index("sfx_enter_area(name);"), first)
        for later in ("preload_weapon_sound(x->fire_sound);", "PRELOAD_RESPONSE(rs[i].default_sound);", "weapon_melee_hit_sound(t);", "hud_game_sound_tags[i]",
                      "footstep_preload_surfaces(0xFFFFFFFFu, GAMEPLAY_FOOT_PERMS)", "weapon_audio_load();", "ambient_init(name,"):
            self.assertLess(first, view.index(later), later)
        shots = view.index("shot_bytes = vehsound_preload_shots(), hum_bytes = vehsound_preload_actors();")
        self.assertLess(view.index("ambient_init(name,"), shots)
        self.assertIn("FIREFIGHT vehicle sound: %s, %lu B of engine loops (first) + %lu B of impulse clips + %lu B of sentinel hum (AICA %lu of %lu B resident)", view)
        campaign = view.index("} else if (!camp_vs_early && (vehicle_ready || campaign_mode)) {")   # a campaign map without gameplay vehicles (a10) and a FIREFIGHT host without vehicles.bin: after ambient, as before; a map WITH vehicles loads its loops first (camp_vs_early, bug report b8, a30)
        self.assertLess(view.index("ambient_init(name,"), campaign)
        self.assertEqual(view.count("vehsound_load("), 3)
        vs = (ROOT / "src/vehsound.c").read_text(encoding="utf-8")
        self.assertIn("if (!MASKED && !VS_DEFER && !vs_no_vehicles) vs_preload_shots();", vs)   # a masked load: loops only; the campaign's load keeps its one-shots (#45: on a BSP with a vehicle)
        self.assertIn("vs_loaded_bytes = 0;\n    vehsound_shutdown();", vs)       # a refused load prints 0 B, not the last load's bytes
        frame = body(self.level, "static void vehicle_sound_frame(float dt) {")
        self.assertIn("if (!v->created || v->type >= VEHICLE_TYPES_MAX || v->type >= vehicle_defs.type_count) continue;", frame)   # FIREFIGHT's Warthog and Ghosts, any driver
        self.assertNotIn("firefight_mode", frame)
        self.assertNotIn("player_vehicle", frame)
        loop = self.level[self.level.index("        PROFILE_JOB(FP_AUDIO, ambient_frame(dt));"):]
        self.assertTrue(loop.startswith("        PROFILE_JOB(FP_AUDIO, ambient_frame(dt));\n        PROFILE_JOB(FP_AUDIO, vehicle_sound_frame(dt));"))

    def test_warthog_inbound_line(self):
        """Her first playtest (2026-10-25): "I never saw a warthog spawn" (her image, build 463 = bc94a37, predates FFVEH). The Warthog now announces itself: a green
        HUD line WARTHOG INBOUND with its clock hour and distance from the view, live for FFVH_NOTICE_S when it is made (the run's start, a respawn at a wave's end),
        and the reminder at the start of waves 2 .. FFVH_REMIND_LAST_WAVE while nobody sits in it."""
        tick = body(self.level, "static void firefight_vehicles_tick(unsigned events) {")
        self.assertEqual(tick.count("ff_veh.notice = 1; ff_veh.notice_age = 0.0f;"), 2)   # the start spawn and the respawn
        self.assertIn("ff.dir.wave >= 2 && ff.dir.wave <= FFVH_REMIND_LAST_WAVE", tick)
        self.assertIn("!vehicle_occupied(&vehicles.v[hv])) { ff_veh.notice = 2;", tick)
        draw = self.level[self.level.index("static void firefight_draw(int translucent) {"):]
        self.assertIn('"WARTHOG INBOUND" : "WARTHOG", ffvh_clock(dx, dy, yaw), metres);', draw)
        self.assertIn("if (ff_veh.notice) ff_veh.notice_age += dt;", self.level)
        self.assertIn("ff_veh.seat_timer = 0; ff_veh.notice = 0;", self.level)   # a fresh run forgets the line
        self.assertIn('printf("FIREFIGHT vehicle: type %d at (%.1f, %.1f), slot %d\\n"', self.level)   # the serial line of a spawn stays

    def test_bsp_arena_spots(self):
        """69 ARENA: on a piece of a real level the Warthog and the Ghost spawn on the arena's baked vehicle spots, the drivers use its baked drive positions, and the
        BREAK's barrier test is from the arena's centre (the C test runs every arena of firefight_arenas.h); A1's placeholder guard is gone."""
        spawn = body(self.level, "static int firefight_vehicle_spawn(int type, float min_player, int nearest) {")
        self.assertNotIn("if (ff_world.bsp) return -1;", spawn)
        tick = body(self.level, "static void firefight_vehicles_tick(unsigned events) {")
        self.assertIn("ff_origin_x(&ff_world), ff_origin_y(&ff_world)", tick)
        self.assertIn("ffvh_hog_respawn(&st, ff_radius(&ff_world))", tick)
        vh = (ROOT / "src/firefight_vehicles.h").read_text(encoding="utf-8")
        self.assertIn("if (w->bsp) return ffvh_spawn_point_bsp(", vh)
        self.assertIn("for (unsigned i = 0; i < w->bsp->drive_count && i < FFVH_POSITIONS && n < max; i++) {", vh)

    def test_playtest2_seating(self):
        """Her 2nd playtest: bots walked out of the Warthog, a dead ally kept the wheel, the Chief drove from the side seat, the riders were not seen in their seats.
        (1) ai_apply_actor keeps GP_AI_SEATED (populate_actors calls it on resident units every 8 ticks; tests/ai_test.c); (2) vehicle_riders_frame frees a seat whose actor is gone,
        dead or no longer seated; (3) the player's stick drives only from the driver seat (units.c :5546-5596); (4) a seated bot is drawn in the seat (sync_vehicle_placements),
        not by the bot body pass."""
        ai = (ROOT / "src/ai.c").read_text(encoding="utf-8")
        self.assertIn("a->ai_flags &= GP_AI_SEATED;   /* populate_actors calls this for a RESIDENT unit too", ai)
        riders = body(self.level, "static void vehicle_riders_frame(void) {")
        self.assertIn("if (!a->occupied || a->state == GP_DEAD || !(a->ai_flags & GP_AI_SEATED)) vehicle_exit_actor(&vehicles, vi, s);", riders)
        self.assertLess(riders.index("vehicle_exit_actor(&vehicles, vi, s);"), riders.index("for (int slot = 0; slot < GP_MAX_ACTORS; slot++) {"))
        seated = body(self.level, "static void vehicle_seated_input(const controls_out_t *co, float dt, float look_scale, float pitch_sign, int entered_now) {")
        self.assertLess(seated.index("if (vehicle_player_seat(v) < 0 || v->driver != 0) {"), seated.index("vehicle_control_t *c = &vehicle_ctl[player_vehicle];"))
        sync = body(self.level, "static void sync_vehicle_placements(void) {")
        self.assertIn("if (ra->occupied && ra->state != GP_DEAD && ff_is_bot_id(ra->id)) bot = (int)(ra->id - FF_BOT_ROW0);", sync)
        self.assertIn("c->bot = (uint8_t)(bot + 1);", sync)
        bodies = body(self.level, "static void firefight_bot_bodies(void) {")
        self.assertIn("if (!down && (a->ai_flags & GP_AI_SEATED)) continue;", bodies)


if __name__ == "__main__":
    unittest.main()

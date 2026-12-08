"""The gameplay actors on OpenCE's biped mover (src/actor_mover.c over src/bipmove.c, level.c glue): docs/PERF_NOTES.md "Actors on OpenCE's mover".

  * tests/actor_mover_test.c   the per BSP decision and its fallbacks, the biped row of every spawn of every compiled campaign, the per actor state, gravity, the settle pass
  * tests/hardblock_places_test.c   the places where the step-up removal analysis found the old mover's redo carries a body and the plain slide does not
  * level.c glue (source checks: the host cannot link level.c): load / unload order, the fallback path unchanged, the registration, the corpse slots, the VERBOSE MOVE row
  * the RAM accounting: build_map.mover_bytes / campaign_floor against the compiled sizes of bipmove.c's structures, the staging whitelist
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SH4ZAM = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam"))
sys.path.insert(0, str(ROOT / "tools/assets"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
MAPS = ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
SOURCES = ("src/actor_mover.c", "src/bipmove.c", "src/collision.c")


def compiler():
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc and os.name == "nt" and Path("C:/msys64/mingw64/bin/gcc.exe").exists():
        cc = "C:/msys64/mingw64/bin/gcc.exe"
    if not cc:
        raise unittest.SkipTest("host C compiler missing")
    return cc


def build(directory, main, extra=()):
    cc = compiler()
    exe = Path(directory) / (Path(main).stem + (".exe" if os.name == "nt" else ""))
    env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
    subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-I", str(SH4ZAM / "include"), "-Dmemalign(a,n)=malloc(n)", main, *SOURCES, *extra, "-lm", "-o", str(exe)],
                   cwd=ROOT, env=env, check=True)
    return exe, env


def a10a():
    bsp = ROOT / "assets_build/a10/bsp"
    need = [bsp / "a10a.dcc", bsp / "a10a.dcm", ROOT / "tests/data/stepup_places_a10a.txt"]
    if not all(p.exists() for p in need):
        raise unittest.SkipTest("built a10 assets (bsp/a10a.dcc and .dcm) missing")
    return need


class GlueTests(unittest.TestCase):
    """tests/actor_mover_test.c: the mover module over the real a10a BSP and the spawn rows of every compiled campaign."""

    @classmethod
    def setUpClass(cls):
        dcc, dcm, places = a10a()
        with tempfile.TemporaryDirectory() as temp:
            exe, env = build(temp, "tests/actor_mover_test.c", ["src/campaign.c"])
            out = subprocess.run([str(exe), str(dcc), str(dcm), str(places), str(ROOT / "assets_build/a10/campaign/a10.dccp")], cwd=ROOT, env=env, capture_output=True, text=True)
            cls.out, cls.err, cls.code = out.stdout, out.stderr, out.returncode
            cls.other, cls.packages = {}, {}
            for m in MAPS:   # the biped rows of every map (any of a map's BSPs carries them) against that map's compiled campaign, when it has one
                first = sorted((ROOT / f"assets_build/{m}/bsp").glob("*.dcc"))
                if first and first[0].with_suffix(".dcm").exists():
                    package = ROOT / f"assets_build/{m}/campaign/{m}.dccp"
                    r = subprocess.run([str(exe), str(first[0]), str(first[0].with_suffix(".dcm")), "-", *([str(package)] if package.exists() else [])], cwd=ROOT, env=env,
                                       capture_output=True, text=True)
                    cls.other[m] = r.stdout
                    cls.packages[m] = (r.returncode, r.stdout, r.stderr)

    def test_the_glue_test_passes(self):
        self.assertEqual(self.code, 0, self.out + self.err)
        self.assertTrue(self.out.rstrip().endswith("ok"), self.out)
        self.assertNotIn("FAIL", self.err)

    def test_every_walking_spawn_of_every_compiled_campaign_finds_its_row_by_its_variant(self):
        # tools/assets/collision_features.py build_phys: the actv -> bipd table; a spawn that fell back to the GP kind's first row (or the plain sphere) would use another unit's radius and slope
        seen = 0
        for m, (code, out, err) in self.packages.items():
            self.assertEqual(code, 0, f"{m}: {out}{err}")
            for path, spawns, by_variant, by_kind, none, hover, climbers in re.findall(
                    r"^rows (\S+) spawns (\d+) by_variant (\d+) by_kind (\d+) none (\d+) hover (\d+) climbers (\d+)$", out, re.M):
                seen += 1
                self.assertEqual(int(by_kind) + int(none), 0, path)
                self.assertEqual(int(by_variant) + int(hover), int(spawns), path)
        self.assertGreaterEqual(seen, 5)   # a10, a30, a50, b30, b40 have compiled campaigns

    def test_the_flood_infection_form_is_a_climber_where_the_map_has_one(self):
        seen = 0
        for m, out in self.other.items():
            line = re.search(r"^infection_climbs (-?\d+)$", out, re.M)
            if line and line.group(1) != "-1":
                seen += 1
                self.assertEqual(line.group(1), "1", m)
        self.assertGreaterEqual(seen, 3, "c10 / c20 / c40 / d20 / d40 carry the flood_infection row (climbs_anything)")

    def test_gravity_and_resets_numbers_are_sane(self):
        settle = re.search(r"^settle_ticks (\d+) rest_z_minus_floor (-?[\d.]+)$", self.out, re.M)
        self.assertIsNotNone(settle)
        self.assertTrue(8 < int(settle.group(1)) < 40)      # 0.6 wu at 3.2 wu/s^2 is 19 ticks
        self.assertLess(abs(float(settle.group(2))), 0.1)

    def test_player_keeps_full_camera_aim_for_climbable_ladders(self):
        # OpenCE bipeds.c biped_update_moving :3560 feeds unit_get_aiming_vector into biped_update_physics :2503.
        # The Chief is not climbs_anything; a climbable vertical surface projects that pitched aim onto its plane.
        mover = (ROOT / "src/actor_mover.c").read_text(encoding="utf-8")
        header = (ROOT / "src/actor_mover.h").read_text(encoding="utf-8")
        self.assertIn("amove_player_step_aim", header)
        self.assertIn("mi.aiming[2] = az;", mover)
        self.assertIn("player_walk_bip(feet, move, heading, aim_fwd", LEVEL)


class WorldTests(unittest.TestCase):
    """tests/actor_mover_test.c --world on b30a (open air, a 3.6 degree ramp): the fall limit, the probe's step cap, the ramp that is no block."""

    def test_falls_caps_and_the_ramp(self):
        bsp = ROOT / "assets_build/b30/bsp"
        if not (bsp / "b30a.dcc").exists() or not (bsp / "b30a.dcm").exists():
            self.skipTest("built b30 assets missing")
        with tempfile.TemporaryDirectory() as temp:
            exe, env = build(temp, "tests/actor_mover_test.c", ["src/campaign.c"])
            out = subprocess.run([str(exe), "--world", str(bsp / "b30a.dcc"), str(bsp / "b30a.dcm")], cwd=ROOT, env=env, capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        fell = int(re.search(r"^fell_at (\d+)$", out.stdout, re.M).group(1))
        self.assertTrue(90 <= fell <= 100, fell)            # 0.343003 / 0.0035651792 = 96 ticks of gravity
        ramp = re.search(r"^ramp_reach ([\d.]+) ramp_xy_ratio ([\d.]+) ramp_dz (-?[\d.]+)$", out.stdout, re.M)
        self.assertGreaterEqual(float(ramp.group(1)), 0.999)
        self.assertLess(float(ramp.group(2)), 0.999)        # the old xy test refused this walk

    def test_the_max_fall_velocity_is_the_tag_value_of_every_map(self):
        # AMOVE_MAX_FALL_VELOCITY = matg falling damage "maximum falling velocity" (runtime_maximum_falling_velocity, bipeds.c:841), the same 16.5 wu maximum falling distance in all 10 maps
        import convert_collision as cc
        import halotags as ht
        header = (ROOT / "src/actor_mover.h").read_text(encoding="utf-8")
        constant = float(re.search(r"#define AMOVE_MAX_FALL_VELOCITY ([\d.]+)f", header).group(1))
        checked = 0
        for m in MAPS:
            directory = ROOT / "assets_build" / m
            if not (directory / "tags.pak").exists():
                continue
            index, pak = cc.read_index(directory), cc.read_pak(directory)
            tags = {i: ht.Tag(None, i, cls, i, name.replace("/", "\\"), 0) for i, (cls, name, _) in enumerate(index)}

            class Packed(ht.HaloMap):
                def __init__(self, blob):
                    self.data, self.by_id = blob, tags

                def a2o(self, a):
                    return a
            for i, (cls, blob) in pak.items():
                if cls == "matg":
                    falling = ht.Node(Packed(blob), ht.CLASS_STRUCT["matg"], 0)["falling damage"][0]
                    self.assertAlmostEqual(float(falling["maximum falling velocity"]), constant, places=5, msg=m)
                    self.assertAlmostEqual(float(falling["maximum falling distance"]), 16.5, places=4, msg=m)
                    checked += 1
        if not checked:
            self.skipTest("no built tags.pak")


class WallClimbTests(unittest.TestCase):
    """tests/actor_mover_test.c --wall: the airborne player pressing into a face steeper than the walkable limit must not climb it (K2 reviewer finding: instant air control + the clipped
    vertical part of the velocity rose 5.8 wu in 53 frames on b30b and 13.6 wu on a30_b). The guard: amove_player_step drops the part of the desired step that pushes into such a face."""

    REPROS = (   # map, bsp, feet x y z, heading in degrees: the reviewer's two repros
        ("b30", "b30b", "-13.8", "-16.6", "-79.141", "0"),
        ("a30", "a30_b", "-453.0", "39.4", "63.639", "315"),
    )

    @classmethod
    def setUpClass(cls):
        cls.results = {}
        with tempfile.TemporaryDirectory() as temp:
            exe, env = build(temp, "tests/actor_mover_test.c", ["src/campaign.c"])
            for m, b, x, y, z, h in cls.REPROS:
                dcc = ROOT / f"assets_build/{m}/bsp/{b}.dcc"
                if not dcc.exists() or not dcc.with_suffix(".dcm").exists():
                    continue
                r = subprocess.run([str(exe), "--wall", str(dcc), str(dcc.with_suffix(".dcm")), x, y, z, h], cwd=ROOT, env=env, capture_output=True, text=True)
                cls.results[b] = (r.returncode, r.stdout, r.stderr)

    def test_the_two_repros_stay_at_the_foot_of_the_wall(self):
        if not self.results:
            self.skipTest("built b30b / a30_b assets missing")
        for b, (code, out, err) in self.results.items():
            self.assertEqual(code, 0, f"{b}: {out}{err}")
            rises = re.findall(r"^wall_rise (\d+) fps (-?[\d.]+) redos (\d+)$", out, re.M)
            self.assertEqual(len(rises), 3, out)
            for fps, rise, redos in rises:
                self.assertLess(float(rise), 0.2, f"{b} {fps} fps")   # 03_mover_wedge: the redo's budget (AMOVE_WALL_BUDGET 0.04 wu) lets a body creep a frame's worth: measured 0.164 (a30_b, 60 fps), 0.088 (30), 0.044 (b30b); 13.6 wu without the guard
            self.assertLess(float(dict((f, r) for f, r, _ in rises)["30"]), 0.1, b)   # 120 frames at the reviewer's rate
            self.assertGreater(int(dict((f, n) for f, _, n in rises)["30"]), 0, b)

    def test_the_guard_is_the_only_air_control_change(self):
        # the jump and the air speed on open ground are asserted by actor_mover_test.c --world (player_jump_air_speed 1.6 wu/s at every dt, no wall redos); here only the source contract
        src = (ROOT / "src/actor_mover.c").read_text(encoding="utf-8")
        # #50 (her rule: the Chief exactly like the Xbox): level.c passes exact, so the player gets OpenCE's 0.035 / 30 air control (bipeds.c :3848-3849) and no redo; host callers that
        # fill the struct by position (exact 0) keep the old instant air control and the guard
        self.assertIn("mi.airborne_acceleration_maximum = in->exact ? in->air_accel * dt * dt : BIPMOVE_REAL_MAX;", src)
        self.assertIn("if (in->exact || !was_airborne || pass >= AMOVE_WALL_REDOS", src)
        self.assertIn("AMOVE_WALL_REDOS", src)


class HardBlockPlaceTests(unittest.TestCase):
    """The places the step-up removal analysis found (tests/data/hardblock_places.txt: a PLAYER walked 3 wu with the old redo and stopped before half without it). Since K2 the redo
    is deleted, so the "old" mover here is the plain slide ("redo off" of the analysis). Walked by a marine at 1 wu/s on that slide and on OpenCE's mover, and by the PLAYER at 3 wu/s
    on OpenCE's mover (amove_player_step, the analysis' frame model). Most of those places are not OpenCE-legal rests at all (the old body rested embedded in the geometry, the sphere
    of the OpenCE row sits inside a feature there); the report keeps the legal ones apart. NOT a claim that the new mover must pass them: where it does not, OpenCE's own mover
    (verified against the compiled OpenCE code by tests/test_bipmove.py) does not either."""

    def test_report(self):
        places = ROOT / "tests/data/hardblock_places.txt"
        if not places.exists() or not (ROOT / "assets_build/a10/bsp/a10a.dcm").exists():
            self.skipTest("hard block places or built maps missing")
        with tempfile.TemporaryDirectory() as temp:
            exe, env = build(temp, "tests/hardblock_places_test.c")
            out = subprocess.run([str(exe), str(places), str(ROOT / "assets_build")], cwd=ROOT, env=env, capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        if os.environ.get("HARDBLOCK_PRINT"):
            print(out.stdout)
        total = re.search(r"^all places (\d+) .* old_walks (\d+) new_walks (\d+) old_stuck (\d+) new_stuck (\d+)", out.stdout, re.M)
        self.assertIsNotNone(total, out.stdout)
        places_n, old_walks, new_walks, old_stuck, new_stuck = map(int, total.groups())
        self.assertGreater(places_n, 1000)
        # measured 2026-10-21 (K2, redo deleted): 1146 places, the plain slide walks 214 / stuck 905, the OpenCE mover walks 864 / stuck 132 (stuck = under half of 3 wu).
        # #375 (2026-11-15): collision.c tests a split's far child at the exact crossing, so the plain slide (coll_slide_height, collision.c) no longer stops on the
        # near-duplicate plane slivers: it walks 389 / stuck 728. The OpenCE mover (the .dcm, not collision.c) is unchanged at 864 / 132, so the ratio pin is 2x, not 3x.
        self.assertLess(new_stuck, 0.25 * old_stuck)
        self.assertGreater(new_walks, 0.65 * places_n)
        self.assertGreater(new_walks, 2 * old_walks)
        player = re.search(r"^player places (\d+) walks_2.5wu (\d+) stuck_under_half (\d+) legal_walks (\d+) legal_stuck (\d+) legal (\d+)", out.stdout, re.M)
        self.assertIsNotNone(player, out.stdout)
        player_n, player_walks, player_stuck, player_legal_walks, player_legal_stuck, player_legal_n = map(int, player.groups())
        self.assertEqual(player_n, places_n)
        self.assertGreater(player_walks, 0.75 * places_n)        # measured 911 of 1146 (K2-C4; 909 before it, 955 at K2): the places the old redo carried the player through
        self.assertLess(player_stuck, 0.1 * places_n)            # measured 111 of 1146 (K2-C4; 113 before it, 90 at K2); the plain slide stops 905 of them
        self.assertLess(player_stuck, old_stuck / 5)
        legal = re.search(r"^legal_rest places (\d+) .* old_walks (\d+) new_walks (\d+) old_stuck (\d+) new_stuck (\d+)", out.stdout, re.M)
        self.assertIsNotNone(legal)
        legal_n, _, legal_new_walks, _, legal_new_stuck = map(int, legal.groups())
        self.assertEqual(legal_n, player_legal_n)
        self.assertGreater(legal_n, 250)
        self.assertGreater(legal_new_walks, 0.5 * legal_n)     # measured 191 of 306
        self.assertLess(legal_new_stuck, 0.35 * legal_n)       # measured 70 of 306: the hard blocks OpenCE keeps (stairs of 0.10-0.12 wu rises)
        self.assertLess(player_legal_stuck, 0.25 * legal_n)    # measured 50 of 306 for the player


class LevelGlueTests(unittest.TestCase):
    def test_load_and_unload_order(self):
        load = LEVEL.index("coll_load(path));")
        self.assertLess(load, LEVEL.index("load_mover(path);"))
        # 03_mover_wedge: the .dcm is the FIRST of the loads that can be left out (right after the collision tables, before the models, the cards and the shadow proxies): the mover is never
        # declined for RAM (no heap probe), our additions degrade instead (1:1 gameplay); only a failed allocation declines it
        self.assertLess(LEVEL.index("load_mover(path);"), LEVEL.index("if (load_models(name) < 0)"))
        self.assertLess(LEVEL.index("render_buffers_alloc(max_chunk_vertices > max_part_vertices ? max_chunk_vertices : max_part_vertices)"), LEVEL.index("load_mover(path);"))   # 2026-10-27: the render buffers right after the BSP, before the mover and every optional load
        self.assertIn("amove_set_heap_probe(NULL);", LEVEL)
        self.assertIn("size_t free_ram=sys_free_ram();", LEVEL)
        unload = LEVEL.index("amove_unload();   /* borrows the collision tables: before coll_free */")
        self.assertEqual(unload + len("amove_unload();   /* borrows the collision tables: before coll_free */\n    "), LEVEL.index("coll_free();", unload))
        # a cutscene moves neither a gameplay actor nor the player: it does not load the features. EVERY other BSP does (K2: the player walks on the mover in each of them; it used
        # to load only where a campaign BSP had a walking spawn row), and a short heap or a missing .dcm leaves the old mover
        block = LEVEL[LEVEL.index("if(coll_loaded() && !cinema_mode) {"):LEVEL.index("load_phase(\"mover\");")]
        self.assertNotIn("walkers", block)
        self.assertIn("load_mover(path);", block)

    def test_the_old_mover_is_the_fallback_and_unchanged(self):
        start = LEVEL.index("static int actor_move(void *user,float pos[3],const float delta[3]) {")
        move = LEVEL[start:LEVEL.index("\n}\n", start)]
        self.assertIn("if(amove_on()) {", move)
        # 2026-10-26 (e570570): the fallback raises hull_body_on around move_body so the vehicle hulls are walls in the flat arenas (firefight_extra_trace); the move itself is unchanged
        self.assertIn("pos[2]+=COLL_RADIUS;\n        hull_body_on=1;   /* the flat arenas: the vehicle hulls are walls (firefight_extra_trace) */\n"
                      "        blocked=move_body(pos,delta,COLL_HEAD);\n        hull_body_on=0;\n        coll_ground(pos,.4f);pos[2]-=COLL_RADIUS;", move)
        slot = LEVEL[LEVEL.index("static int actor_move_slot(void *user,int slot,float pos[3],const float delta[3]) {"):]
        slot = slot[:slot.index("\n}\n")]
        self.assertIn("if(!amove_on() || slot<0 || slot>=GP_MAX_ACTORS) return actor_move(user,pos,delta);", slot)
        # K2: both step-up inventions are gone (coll_slide_height has no redo, device_step is deleted); move_body stays as the FALLBACK of the player and of the actors
        self.assertNotIn("static int device_step(", LEVEL)
        self.assertNotIn("device_step(", LEVEL.replace("the old device_step (", ""))     # no call (the comments may name it)
        self.assertNotIn("COLL_STEP * t.fraction", (ROOT / "src/collision.c").read_text(encoding="utf-8"))   # the redo of coll_slide_height
        bip = LEVEL[LEVEL.index("static int bip_step("):LEVEL.index("static int actor_move(void *user")]
        self.assertNotIn("device_step", bip)
        self.assertNotIn("coll_ground", bip)
        self.assertNotIn("COLL_STEP", bip)

    def test_probes_use_the_stateless_probe_and_steps_the_stateful_one(self):
        bip = LEVEL[LEVEL.index("static int bip_probe("):LEVEL.index("static int actor_move(void *user")]
        self.assertIn("amove_probe_reach(who,pos,delta,&r)", bip)
        self.assertNotIn("amove_step", bip)
        steer = LEVEL[LEVEL.index("static float ai_body_trace_for("):LEVEL.index("static float ai_body_trace(void *user")]
        self.assertIn("bip_probe(&who,pos,delta,&reach);", steer)
        self.assertIn("const float answer=reach>=0.999f ? 1.0f : reach;", steer)    # the share of the walk along the slope, not the xy the probe made (a 3.6 degree ramp made 0.9977 of its length)
        self.assertNotIn("made>=0.999f*length", steer.split("if(actor && amove_on())")[1].split("} else")[0])
        self.assertNotIn("bip_step", steer)
        # #373: the hook goes through the fast-travel LOD, which steps actor_move_slot (tests/test_travel_lod_373.py pins actor_move_travel)
        self.assertIn("gameplay_set_move_actor(actor_move_travel);ai_set_body_trace_actor(ai_body_trace_actor);", LEVEL)
        self.assertIn("return actor_move_slot(user,slot,pos,delta);", LEVEL)

    def test_state_is_reset_where_the_snapshot_comes_back(self):
        restore = LEVEL[LEVEL.index("static int restore_checkpoint(void) {"):]
        restore = restore[:restore.index("\n}\n")]
        self.assertIn("amove_reset_all();", restore)
        begin = LEVEL[LEVEL.index("static int campaign_begin_state("):]
        self.assertIn("amove_reset_all();", begin[:begin.index("gameplay_init(")])

    def test_corpses_slide_in_their_own_slots_after_the_actors(self):
        corpse = LEVEL[LEVEL.index("static void corpse_move("):LEVEL.index("static void corpse_tick(")]
        self.assertIn("bip_step((unsigned)(GP_MAX_ACTORS+slot),&who,c->pos,delta);", corpse)
        self.assertIn("{c->actor_id,GP_INVALID_ID,GP_MARINE,1,c->yaw}", corpse)
        self.assertIn("corpse_move(i, c, delta);", LEVEL)
        header = (ROOT / "src/actor_mover.h").read_text(encoding="utf-8")
        self.assertIn("#define AMOVE_CORPSES 20", header)
        self.assertIn("CORPSE_MAX 20", (ROOT / "src/corpse.h").read_text(encoding="utf-8"))

    def test_the_gravity_pass_runs_after_the_combat_update_and_the_burst_flush(self):
        self.assertRegex(LEVEL, r"gameplay_update\(&gameplay,dt,feet,&combat_world\)\);\n(?:[ \t]+[^\n]*\n)*?[ \t]+PROFILE_JOB\(FP_AI, carrier_burst_flush\(\)\);[^\n]*\n[ \t]+PHYS_JOB\(PS_SETTLE, actor_settle\(\)\);")   # PHYS_JOB: PROFILE_JOB(FP_PHYSICS, ...) with the PHYSDIAG part (src/phys_split.h)

    def test_actors_that_pass_the_maximum_falling_velocity_are_killed_after_the_update(self):
        # bipeds.c:838-851 biped_falling_damage's maximum_distance_damage branch; run from actor_settle (after gameplay_update), never inside the actor loop
        kills = LEVEL[LEVEL.index("static void actor_fall_kills(void) {"):]
        kills = kills[:kills.index("\n}\n")]
        self.assertIn("amove_fell((unsigned)i)", kills)
        self.assertIn("gameplay_damage_actor(&gameplay,i,10000,&combat_world)", kills)
        settle = LEVEL[LEVEL.index("static void actor_settle(void) {"):]
        settle = settle[:settle.index("\n}\n")]
        self.assertIn("actor_fall_kills();", settle)

    def test_verbose_move_row_merged_into_the_sim_row_and_short(self):
        sim = re.search(r'snprintf\(line,sizeof\(line\),"(SIM ai [^"]*MOVE[^"]*)"', LEVEL)
        self.assertIsNotNone(sim, "the MOVE counters live on the SIM row (the gameplay branch has no spare row)")
        fmt = sim.group(1)
        self.assertIn("MOVE %s", fmt)
        filled = fmt.replace("%lu", "99999").replace("%u", "99").replace("%s", "bip")
        self.assertLess(len(filled), 96, filled)                  # every VERBOSE row under 96 characters, with 5 digit counters
        self.assertIn("amove_frame_read_reset(&amove_f);", LEVEL)

    def test_nothing_else_moves_a_gameplay_actor_by_the_old_mover(self):
        # callers of the old stateless move (the redo path): the fallback inside actor_move, the player (move_body), the corpse fallback; no actor caller bypasses actor_move_slot
        gameplay = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        self.assertEqual(gameplay.count("world->move("), 1)                       # world_move's fallback
        self.assertEqual(gameplay.count("world_move(g, a, world, delta)"), 4)     # walking, the dive root motion (dive_update, fc9152ea F-PARITY-EVADE: the clip's frame info moves the body through the world's move each tick), the melee advance and the knock-back (actor_knock)


class RamAccountingTests(unittest.TestCase):
    def test_constants_match_the_compiled_structures(self):
        import build_map as ba
        cc = compiler()
        with tempfile.TemporaryDirectory() as temp:
            src = Path(temp) / "sz.c"
            src.write_text('#include "%s"\n#include <stdio.h>\nint main(void){ printf("%%zu %%zu %%zu %%zu\\n", sizeof(bipmove_bsp_t), bipmove_cache_bytes(BIPMOVE_SURF_SLOTS, BIPMOVE_LEAF_SLOTS), bipmove_cache_bytes(BIPMOVE_OBJECT_SURF_SLOTS, BIPMOVE_OBJECT_LEAF_SLOTS), sizeof(scratch_t)); return 0; }\n' % (ROOT / "src/bipmove.c").as_posix())
            exe = Path(temp) / "sz.exe"
            env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
            subprocess.run([cc, "-std=gnu17", "-O2", "-I", str(ROOT / "src"), "-I", str(SH4ZAM / "include"), "-Dmemalign(a,n)=malloc(n)", str(src), "-lm", "-o", str(exe)], check=True, env=env)
            sizes = subprocess.run([str(exe)], capture_output=True, text=True, env=env).stdout.split()
        if sys.maxsize <= 2 ** 32:
            self.skipTest("the constants are the 64 bit host sizes (an upper bound for the SH4)")
        self.assertEqual((ba.MOVER_STRUCT_BYTES, ba.MOVER_SCRATCH_BYTES, ba.MOVER_PART_BYTES, ba.MOVER_OBJECT_CACHE_BYTES),
                         (int(sizes[0]) + int(sizes[1]), int(sizes[3]), int(sizes[0]), int(sizes[2])))

    def test_mover_bytes(self):
        import build_map as ba
        with tempfile.TemporaryDirectory() as temp:
            area = Path(temp) / "x"
            self.assertEqual(ba.mover_bytes(area), 0)                       # no .dcm: the old mover, nothing held
            area.with_suffix(".dcm").write_bytes(bytes(1000))
            self.assertEqual(ba.mover_bytes(area), 1000 + ba.MOVER_STRUCT_BYTES + ba.MOVER_SCRATCH_BYTES)
            # K2: the player walks on the mover in every BSP, so a BSP with no walking unit placed in it holds it too (there is no `walkers` switch any more)
            self.assertFalse(hasattr(ba, "walker_bsps"))

    def test_object_features_are_counted_per_map(self):
        import build_map as ba
        import struct
        with tempfile.TemporaryDirectory() as temp:
            self.assertEqual(ba.object_mover_bytes(temp), 0)                 # no objfeat.pak: no scenery collision, nothing held
            (Path(temp) / "objfeat.pak").write_bytes(struct.pack("<4sIII", b"DCOF", 1, 5, 0) + bytes(1000))
            self.assertEqual(ba.object_mover_bytes(temp), 1016 + 5 * ba.MOVER_PART_BYTES + ba.MOVER_OBJECT_CACHE_BYTES)

    def test_every_built_campaign_floor_includes_the_mover_and_stays_under_the_tripwire(self):
        import campaign_floor as cf
        import build_map as ba
        ceiling = int(11.0 * 1048576)   # tests/test_anims_alpha_maps.py FLOOR_CEILING
        maps = ("a30", "a50", "b30", "b40")
        missing = [m for m in maps if not (ROOT / "assets_build" / m / "campaign/runtime_audit.json").is_file()]
        if missing:
            self.skipTest(f"campaign floor audits not built: {', '.join(missing)}")
        checked = 0
        for m in maps:
            for bsp, a in cf.floors(m).items():
                dcm = ROOT / "assets_build" / m / "bsp" / f"{bsp}.dcm"
                if a["mover_bytes"]:
                    self.assertEqual(a["mover_bytes"], dcm.stat().st_size + ba.MOVER_STRUCT_BYTES + ba.MOVER_SCRATCH_BYTES, bsp)
                    checked += 1
                self.assertLessEqual(a["floor"], ceiling, f"{m} {bsp}: {a['floor'] / 1048576:.2f} MiB")
        self.assertGreater(checked, 5)


class WedgeTests(unittest.TestCase):
    """03_mover_wedge: the airborne wall redo's budget (actor_mover.c, Halo: DCE DEPARTURE) over the real a10d pile and b30b wall."""

    def test_a10d_crease_leaves_and_b30b_wall_holds(self):
        a10 = ROOT / "assets_build/a10"
        b30 = ROOT / "assets_build/b30"
        need = [a10 / "bsp/a10d.dcc", a10 / "bsp/a10d.dcm", a10 / "campaign/objcoll.pak", a10 / "campaign/objfeat.pak", ROOT / "tests/data/a10d_pile_scenery.txt", b30 / "bsp/b30b.dcc", b30 / "bsp/b30b.dcm"]
        if not all(p.exists() for p in need):
            self.skipTest("built a10 and b30 assets missing")
        cc = compiler()
        env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / ("amove_wedge_test.exe" if os.name == "nt" else "amove_wedge_test")
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Wno-unused-function", "-Isrc", "-I", str(SH4ZAM / "include"), "-Dmemalign(a,n)=malloc(n)", "tests/amove_wedge_test.c",
                            "src/bipmove.c", "src/collision.c", "src/objcoll.c", "-lm", "-o", str(exe)], cwd=ROOT, env=env, check=True)
            out = subprocess.run([str(exe)] + [str(p) for p in need], capture_output=True, text=True, env=env, cwd=ROOT)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("amove_wedge_test: ok", out.stdout)

    def test_the_budget_is_in_the_source(self):
        mover = (ROOT / "src/actor_mover.c").read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))
        self.assertIn("!(origin[2] > b->air_low + AMOVE_WALL_BUDGET)", mover)
        self.assertIn("if (!was_airborne || origin[2] < b->air_low) b->air_low = origin[2];", mover)
        self.assertIn("Halo: DCE DEPARTURE (OpenCE units/bipeds.c biped_update_airborne", mover)
        header = (ROOT / "src/actor_mover.h").read_text(encoding="utf-8")
        self.assertIn("#define AMOVE_WALL_BUDGET 0.04f", header)


class LoadOrderTests(unittest.TestCase):
    """03_mover_wedge: the mover loads before the loads that can be left out, never declined for RAM (1:1 gameplay: our additions degrade instead)."""

    def test_the_mover_loads_right_after_the_collision_tables(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))
        load = level.index('load_mover(path);')
        self.assertEqual(level.count('amove_load(path)'), 1)   # load_mover: the one attempt and, when it fails for RAM with the body's hole held, the one retry (campaign_additions_yield, tests/test_a30_mover_priority.py)
        self.assertGreater(load, level.index('LOAD_FILE("collision dcc", coll_load(path));'))
        for later in ("if (load_models(name) < 0)", "load_cards();", "shadow_proxy_attach_all();", "cc_copies_decide();"):
            self.assertLess(load, level.index(later), later)
        block = level[level.index('LOAD_FILE("collision dcc"'):load]
        self.assertIn("amove_set_heap_probe(NULL);", block)   # only a failed allocation declines it
        self.assertNotIn("amove_set_heap_probe(sys_free_ram)", level)

    def test_every_map_floor_holds_the_mover_inside_the_ceiling(self):
        import campaign_floor as cf
        ceiling = int(11.0 * 1048576)
        checked = 0
        for m in MAPS:
            if not (ROOT / "assets_build" / m / "campaign/runtime_audit.json").exists():
                continue
            for bsp, a in cf.floors(m).items():
                if not a["mover_bytes"]:
                    continue
                checked += 1
                self.assertLess(a["mover_bytes"], 1 << 20, f"{m} {bsp}: the mover alone is under 1 MiB")
                self.assertLessEqual(a["floor"], ceiling, f"{m} {bsp}: the floor with the mover first")
        if not checked:
            self.skipTest("no built map floors")


class StagingTests(unittest.TestCase):
    def test_the_whitelists_stage_the_dcm_next_to_every_dcc(self):
        text = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        for name, part in (("stage_a10_disc", text[text.index("def stage_a10_disc("):text.index("def main(")]), ("stage_map", text[text.index("def stage_map("):text.index("def built(")])):
            self.assertIn('".dcc", ".dcm", ".dcv"', part, name)
        disc = ROOT / "assets_build/disc"
        if not disc.exists():
            self.skipTest("nothing staged")
        for m in MAPS:
            bsp = disc / m / "bsp"
            if bsp.exists():
                dccs = {p.stem for p in bsp.glob("*.dcc")}
                dcms = {p.stem for p in bsp.glob("*.dcm")}
                self.assertEqual(dccs, dcms, f"{m}: every staged .dcc has its .dcm (run build_map.py --map a10 --stage-only)")


class HeapReserveTests(unittest.TestCase):
    """K2-C3: amove_load runs LAST in load_assets and keeps AMOVE_RAM_RESERVE free for what level.c allocates after it. The number is derived (actor_mover.h), these recompute the
    inputs from the built data and the compiled structs, so growth of any of them fails here instead of on a boot."""

    def reserve(self):
        header = (ROOT / "src/actor_mover.h").read_text(encoding="utf-8")
        persistent = int(re.search(r"#define AMOVE_RAM_PERSISTENT \((\d+)u << 10\)", header).group(1)) << 10
        transient = int(re.search(r"#define AMOVE_RAM_TRANSIENT \((\d+)u << 10\)", header).group(1)) << 10
        self.assertIn("#define AMOVE_RAM_RESERVE (AMOVE_RAM_PERSISTENT + AMOVE_RAM_TRANSIENT)", header)
        return persistent, transient

    def test_the_reserve_is_the_derived_sum_and_below_the_unmeasured_mebibyte(self):
        persistent, transient = self.reserve()
        self.assertLess(persistent + transient, 1 << 20)       # the K1b estimate this replaces
        self.assertGreaterEqual(persistent + transient, 512 << 10)   # not a guess below the derivation

    def test_persistent_allocations_after_load_assets_fit(self):
        import struct
        persistent, _ = self.reserve()
        worst = 0
        for index in sorted((ROOT / "assets_build/disc").glob("*/sfx/sfx_index.bin")):
            d = index.read_bytes()
            _, _, groups, entries, areas, tags, preload = struct.unpack_from("<4sIIIIII", d, 0)
            sfx = len(d) + entries * 16 + tags * 8                  # sfx_init: the blob, slot_t, tagstate_t (sfx.c)
            sibling = index.parent
            small = sum((sibling / n).stat().st_size for n in ("ambient.bin", "footsteps.bin", "aivox.bin", "vehsfx.bin") if (sibling / n).exists())
            dialogue = sibling.parent / "audio/dialogue_index.bin"
            small += dialogue.stat().st_size if dialogue.exists() else 0
            worst = max(worst, sfx + small + 4096 + 64 * 1024)      # + the ambient row tables and the aim / HUD tag reads
        if not worst:
            self.skipTest("no staged sfx index")
        self.assertLessEqual(worst, persistent, f"persistent allocations after load_assets need {worst} B, the reserve allows {persistent}")

    def test_transient_allocations_fit(self):
        import struct
        _, transient = self.reserve()
        # the stock 16 MB console's run size (src/ram32.h; a 32 MB mod reads bigger runs out of a ~27 MB heap)
        m = re.search(r"#define RAM32_SFX_BLOCK_READ_BASE\s+\((\d+)u << 10\)", (ROOT / "src/ram32.h").read_text(encoding="utf-8"))
        self.assertIsNotNone(m)
        read_max = int(m.group(1)) << 10
        span = biggest_block = 0
        for index in sorted((ROOT / "assets_build/disc").glob("*/sfx/sfx_index.bin")):
            d = index.read_bytes()
            _, version, groups, entries, areas, tags, preload = struct.unpack_from("<4sIIIIII", d, 0)
            if version != 2:
                continue
            at = 28 + groups * 24
            rows = [struct.unpack_from("<IIIIHBBHH", d, at + 24 * i) for i in range(entries)]
            at += entries * 24 + tags * 12 + areas * 24 + preload * 4
            blocks, = struct.unpack_from("<I", d, at)
            for b in range(blocks):
                _, first, count, _, _ = struct.unpack_from("<16sIIII", d, at + 4 + 32 * b)
                if not count:
                    continue
                biggest_block = max(biggest_block, rows[first + count - 1][1] + rows[first + count - 1][2] - rows[first][1])
                i = first   # sfx.c block_run: one read per run of clips spanning at most SFX_BLOCK_READ_MAX, a bigger clip alone
                while i < first + count:
                    start, end = rows[i][1], rows[i][1] + rows[i][2]
                    i += 1
                    while i < first + count and rows[i][1] + rows[i][2] - start <= read_max:
                        end = rows[i][1] + rows[i][2]
                        i += 1
                    span = max(span, (end - start + 31) & ~31)   # the one buffer, 32 byte padded
            span = max(span, max(r[2] for r in rows))
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler missing")
        with tempfile.TemporaryDirectory() as temp:
            src = Path(temp) / "sz.c"
            src.write_text('#include <stdio.h>\n#include "savegame.h"\n#include "gameplay.h"\n#include "devices.h"\n'
                           'int main(void){ printf("%zu %zu %zu %d\\n", sizeof(save_t), sizeof(gameplay_t), sizeof(devices_t), (int)GP_MAX_PERSISTENT); return 0; }\n')
            exe = Path(temp) / "sz.exe"
            env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
            subprocess.run([cc, "-std=gnu17", "-I", str(ROOT / "src"), "-I", str(SH4ZAM / "include"), str(src), "-o", str(exe)], check=True, env=env)
            save_t, gameplay_t, devices_t, persistent_rows = (int(v) for v in subprocess.run([str(exe)], capture_output=True, text=True, env=env).stdout.split())
        save = save_t + max(gameplay_t + (32 + 8) * persistent_rows, devices_t)   # level.c save_build: its gameplay copy (+ record pool + sort keys) is freed before save_reference_devices
        self.assertLessEqual(max(save, span), transient, f"save_build {save} B, the largest sound read {span} B (largest block {biggest_block} B), the reserve allows {transient}")

    def test_the_scratch_is_counted_once_not_twice(self):
        """objcoll_load_features (campaign load: a10 a30 a50 b30) holds the shared scratch before amove_load runs; `need` and amove_memory() must not pay for it again (reviewer: 75.5 KB
        double count on the story maps). The reserve itself never contained the scratch, so it stays what the sources derive; actor_mover_test.c ram_tests runs both cases."""
        text = (ROOT / "src/actor_mover.c").read_text(encoding="utf-8").replace("\r\n", "\n")
        self.assertIn("size_t scratch = bipmove_scratch_users() ? 0 : bipmove_scratch_bytes();", text)
        self.assertIn("+ scratch + AMOVE_RAM_RESERVE", text)
        self.assertNotIn("bipmove_scratch_bytes() + AMOVE_RAM_RESERVE", text)
        self.assertIn("(bipmove_scratch_users() <= 1 ? bipmove_scratch_bytes() : 0)", text)
        self.assertIn("int bipmove_scratch_users(void)", (ROOT / "src/bipmove.h").read_text(encoding="utf-8"))
        self.assertIn("RAM short: the mover declines", (ROOT / "tests/actor_mover_test.c").read_text(encoding="utf-8"))

    def test_the_decline_says_why(self):
        text = (ROOT / "src/actor_mover.c").read_text(encoding="utf-8").replace("\r\n", "\n")
        self.assertIn('"RAM short: %lu KB free, needs %lu KB incl. a %lu KB reserve"', text)
        self.assertIn('printf("OpenCE mover off (%s): %s - old mover\\n", dcm_path, why);', text)
        self.assertIn("load_mover(path);", LEVEL)
        self.assertLess(LEVEL.index("amove_set_heap_probe(NULL);"), LEVEL.index("load_mover(path);"))   # 03_mover_wedge: no probe, only a failed allocation declines it (the probe API stays for the tests)


class StandUpTests(unittest.TestCase):
    """K2-C3: the crouch's stand-up gate is OpenCE's own cannot-stand test (bipeds.c:3022), the exact standing pill, not a ring sampled sphere trace."""

    def test_level_asks_the_mover_and_keeps_the_trace_only_for_the_fallback(self):
        start = LEVEL.index("int want_crouch=crouch_latched;")
        block = LEVEL[start:LEVEL.index("gameplay.player.crouched=player_head<COLL_HEAD;", start)]
        self.assertIn("amove_player_cannot_stand(base)", block)
        self.assertIn("want_crouch=1", block)                                # bipeds.c:4028 animation->crouching = TRUE: the blend turns back down
        self.assertIn("if(desired>player_head && !amove_on())", block)       # the sphere trace is the fallback mover's gate only
        self.assertLess(block.index("amove_player_cannot_stand"), block.index("float target="))

    def test_bipmove_runs_the_same_function_for_the_out_flag(self):
        text = (ROOT / "src/bipmove.c").read_text(encoding="utf-8").replace("\r\n", "\n")
        self.assertIn("if (bipmove_cannot_stand(b, p->new_position, p->standing_height, p->collision_radius))", text)
        self.assertEqual(text.count("features_test_vector(&f, base, standing, &hit)"), 1)   # one implementation of bipeds.c:3030-3065


if __name__ == "__main__":
    unittest.main()

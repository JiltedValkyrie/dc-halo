"""69 ARENA (Halo: DCE DEPARTURE): FIREFIGHT's BSP arenas. The baked table (tools/assets/arena_bake.py -> src/firefight_arenas.h) and the world's BSP parts (tests/firefight_arena_test.c),
that the table is current against the staged collision BSPs, and the level.c wiring behind FIREFIGHT_BSP_ARENA (off until a boot proves it)."""
import os
import re
import struct
import subprocess
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))   # test_firefight.py sits beside this file (python -m unittest tests.<module> has no tests/ on sys.path)
import test_firefight
from test_firefight import read

ROOT = Path(__file__).resolve().parents[1]


class ArenaHost(unittest.TestCase):
    run_c = test_firefight.FirefightHost.run_c   # the base class itself is not imported here (its tests would run twice)

    def test_arena_file(self):
        self.assertIn("firefight_arena_file_test: ok", self.run_c(["tests/firefight_arena_file_test.c"]))

    def test_walk_graph(self):
        """#410: a contract piece's walk graph (src/firefight_nav.h): the route up the ramp, thinned to the turns; no graph = the portal route."""
        self.assertIn("firefight_nav_test: ok", self.run_c(["tests/firefight_nav_test.c"]))
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("if (ff_walk.node_count) return ffn_route(&ff_walk, ff_nav_work, from, to, out, max);", level)   # the squad (ffa_route_goal) and the waves
        self.assertIn("ffaf_read_nav(", level)
        self.assertIn("free(ff_nav_buf)", level)   # freed with the piece: 0 B between runs

    def test_table_and_world(self):
        self.assertIn("firefight_arena_test: ok", self.run_c(["tests/firefight_arena_test.c"]))

    def test_table_is_current(self):
        assets = Path(os.environ.get("DCE_ASSETS_BUILD", ROOT / "assets_build"))   # a scratch tree bakes against the shared staging (arena_bake.py --assets)
        need = [assets / "disc" / m / "bsp" / f"{b}.{e}" for m, b in (("b30", "b30a"), ("c40", "c40_a"), ("c20", "c20_4"), ("d40", "d40e")) for e in ("dcb", "dcc")]
        if not all(p.exists() for p in need):
            self.skipTest("needs the staged BSPs (b30a, c40_a and the OUTPOST M2 pieces')")
        r = subprocess.run([sys.executable, str(ROOT / "tools/assets/arena_bake.py"), "--check", "--keep-nav", "--assets", str(assets)], capture_output=True, text=True, env=dict(os.environ, OPENBLAS_NUM_THREADS="1"))
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


class ArenaWiring(unittest.TestCase):
    def test_switch_and_paths(self):
        level = read("src/level.c")
        self.assertIn("#define FIREFIGHT_BSP_ARENA 1", level)   # the real-level arenas are offered by default since her arena boot (addendum 3 A)
        self.assertIn("if (firefight_mode && !ff_world.bsp) return load_assets_firefight(name);", level)
        self.assertIn("if (firefight_mode) firefight_bsp_arena_before_models();", level)
        self.assertIn("if (firefight_mode) firefight_bsp_arena_after_models();", level)
        self.assertIn("ff_world.ground = bsp_arena ? firefight_bsp_ground : NULL;", level)
        self.assertIn("const int status = level_view(bsp_arena ? bsp_arena->bsp : \"ff\", controls, run_video, 1);", level)
        self.assertIn("for (unsigned i = 0; i < n; i++) firefight_spawn_spot(&orders[i], where);", level)
        self.assertIn("if (a && a->spawn_count) {", level)   # a BSP arena's baked spots are the candidates (firefight_spawn.h)
        self.assertNotIn("if (ff_world.bsp) return -1;", level)   # 9c: FFVEH reads the baked vehicle spots (firefight_vehicles.h ffvh_spawn_point_bsp)
        before = level[level.index("static void firefight_bsp_arena_before_models(void) {"):]
        before = before[:before.index("\n}\n")]
        for needle in ("coll_set_analytic(0);", "firefight_vehicles_load();", "objcoll_load_features(map_file(\"campaign/objfeat.pak\"))"):
            self.assertIn(needle, before)
        self.assertIn("if (!ff_world.bsp && cam[2] > 0.001f) {", level)   # no floor disc over a level

    def test_routes(self):
        """A2: on a BSP arena the chasing units steer by the BSP's portals (ai_nav_path); the bots (d2) and seated units are left alone; the plane chases straight."""
        level = read("src/level.c")
        tick = level[level.index("static void firefight_routes_tick(float dt) {"):]
        tick = tick[:tick.index("\n}\n")]
        for needle in ("if (!ff_world.bsp) return;", "ff_is_bot_id(a->id)", "(a->ai_flags & GP_AI_SEATED)", "if (via) r->owns = 1;",
                       "via = ai_chase_steer(&w, a, i, a->last_target);"):   # C01: src/ai.c's chase steering (route, stuck detour)
            self.assertIn(needle, tick)
        route = level[level.index("static int firefight_route(void *user, const float from[3], const float to[3], float out[][3], int max) {"):]
        self.assertIn("return ai_nav_path(&ai_navigation, f, t, out, max);", route[:1200])   # looked up AI_PATH_LIFT over the feet
        self.assertIn("    firefight_routes_tick(dt);", level)
        self.assertIn("memset(ff_route, 0, sizeof(ff_route));", level)
        self.assertIn("ffa_set_env(&ff_allies, firefight_route, ff_bot_los, NULL);", level)   # d2's bots walk the same portals

    def test_scenery(self):
        """A1b: a BSP arena keeps its level's scenery and light fixtures near the barrier (no units, vehicles, pickups or machines of the campaign); the mover and the rays meet it."""
        level = read("src/level.c")
        fn = level[level.index("static uint32_t firefight_bsp_scenery(const char *name, uint8_t **out) {"):]
        fn = fn[:fn.index("\n}\n")]
        for needle in ("if ((r[28] != 0 && r[28] != 7) || shz_vec2_distance_sqr(", "*out = malloc((size_t)(kept + FF_RING_ROWS) * PL_ROW_BYTES + 1);"):   # the row stride: 48 bytes, the .pl row convert_placements.py writes
            self.assertIn(needle, fn)
        self.assertIn("if (ff_world.bsp) ff_scenery = firefight_bsp_scenery(name, &rows);", level)
        # #116: the not automatic rows (objects.bin flags bit0, a script's object: a10's x10 dressing in the Mess Hall) stay out; the table is read and freed inside
        self.assertLess(fn.index("scripted_objects_load(map_file(\"campaign/objects.bin\"));"), fn.index("if (ff_row_not_automatic(r)) { scripted++; continue; }"))
        self.assertLess(fn.index("if ((r[28] != 0 && r[28] != 7) || shz_vec2_distance_sqr("), fn.index("if (ff_row_not_automatic(r))"))
        self.assertLess(fn.index("if (ff_row_not_automatic(r))"), fn.index("scripted_objects_free();"))
        self.assertLess(fn.index("scripted_objects_free();"), fn.index("*out = malloc("))
        rule = level[level.index("static int ff_row_not_automatic(const uint8_t *r) {"):]
        rule = rule[:rule.index("\n}\n")]
        self.assertIn("if (!(o->flags & 1u) || o->kind != r[28] || o->model_tag != tag) continue;", rule)
        self.assertIn("<= SCRIPT_MATCH_DISTANCE2", rule)
        self.assertIn("pcount = ff_scenery + firefight_ring_rows(table, mcount, rows + (size_t)ff_scenery * PL_ROW_BYTES);", level)
        self.assertIn("bipmove_set_objects(objcoll_features_loaded() ? level_objects_gather : NULL, NULL);   /* A1b", level)
        self.assertIn("(ff_world.live_count || ff_world.bsp) && objcoll_trace(a, b, radius, &o)", level)

    def test_barrier_on_foot_and_sky(self):
        """Her 2nd playtest addendum 3: G, the barrier stops a body on the OpenCE mover too (the mover never asks coll_trace's hook); B, the flat arena keeps its host's first sky
        index even when the sky tag has no model (c40), so the sky's fog colour is behind it, as on a BSP arena."""
        level = read("src/level.c")
        for fn in ("static float bip_world_clip(", "static float player_clip("):
            body = level[level.index(fn):]
            body = body[:body.index("\n}\n")]
            self.assertIn("ff_barrier_trace(&ff_world,", body, fn)
        self.assertIn("clusters[0].sky = md->loaded && md->sky_count ? 0 : -1;", level)

    def test_firefight_h_bsp_parts(self):
        h = read("src/firefight.h")
        self.assertIn("if (!w->bsp && b[2] < a[2] && b[2] < radius) {", h)   # the plane floor is not a BSP arena's
        self.assertIn("const float lim = ff_radius(w) - radius, lim2 = lim * lim, ox = ff_origin_x(w), oy = ff_origin_y(w);", h)

    def test_arena_row_names(self):
        """Addendum 3 A: the ARENA row's six names agree in firefight.h, menu_draw.c and the baked table; each real-level row names its pick; level_firefight_arenas offers them per host."""
        import re
        names = ["PURGATORY", "TERMINUS", "BEACHHEAD", "HIGH GROUND", "ICEFALL", "WHITEOUT"]   # pick 2 BEACHHEAD (Lead 11-03)
        o6 = ["LANDFALL", "SALT PAN", "KESTREL YARD", "VARGA RING", "LOW CAIRN", "DEAD LIGHT"]   # OUTPOST O6: the missions' flat arenas, picks 6..11
        h2 = ["LOCKOUT", "ZANZIBAR", "MIDSHIP", "IVORY TOWER"]   # H2b: the Halo 2 war games, picks 12 to 15
        quoted = ", ".join(f'"{n}"' for n in names + o6 + h2)
        self.assertIn("static const char *const ff_pick_names[FF_PICKS] = { " + quoted + " };", read("src/firefight.h"))
        menu_n = int(re.search(r"#define MENU_FF_ARENAS (\d+)", read("src/menu.h")).group(1))
        self.assertIn(menu_n, (6, 12, 13, 14, 15, 16))   # 12 once d2's MISSIONS page offers O6's arenas, 13 to 15 with the Halo 2 war games
        self.assertIn("static const char *const arenas[MENU_FF_ARENAS] = { " + ", ".join(f'"{n}"' for n in (names + o6 + h2)[:menu_n]) + " };", read("src/menu_draw.c"))
        table = read("src/firefight_arenas.h")
        rows = re.findall(r'"([A-Z ,]+)", (\d+), (NULL|&\w+), \d+, (?:NULL|\w+),\n    \}', table)   # ... then the sealers (SEALS: 0, NULL on the free-play rows)
        self.assertEqual(rows[:4], [("BEACHHEAD", "2", "NULL"), ("HIGH GROUND", "3", "NULL"), ("ICEFALL", "4", "NULL"), ("WHITEOUT", "5", "NULL")])
        self.assertEqual([r[:2] for r in rows[4:]], [("LOCKOUT", "12")] * 2 + [("ZANZIBAR", "13")] * 2 + [("MIDSHIP", "14")] * 2 + [("IVORY TOWER", "15")] * 2)   # the last eight: the Halo 2 war games on c40 and b30
        self.assertEqual(len(rows), 12)   # OUTPOST M2: the contract pieces (FF_PICK_CONTRACT, no ARENA row) are files, not rows (ArenaFiles)
        level = read("src/level.c")
        self.assertIn("unsigned level_firefight_arenas(int side) {", level)
        self.assertIn("if (!FIREFIGHT_BSP_ARENA || ff_pick_flat_row(pick) >= 0) return NULL;", level)
        self.assertIn("firefight_gravity(bsp_arena ? 1.0f : ff_arenas[arena].gravity_scale);", level)
        self.assertIn("for (int s = 0; s < MENU_FF_SIDES; s++)", read("src/main.c"))
        self.assertIn("level_firefight_arenas(s) & MENU_FF_FREEPLAY_MASK", read("src/main.c"))   # 569eb82: ff_arenas_refresh asks every side, then drops the locked OUTPOST missions   # every side, FORERUNNER included (d2's O1)


class ArenaModelM2(unittest.TestCase):
    """OUTPOST M2 (her answers 2026-10-25, docs/archive/outpost/OUTPOST_MISSIONS.md section 12): the barrier per piece, the spawn minimum and floor trace per piece in level.c, the contract-only pieces kept out of
    the ARENA row, INDEX VAULT's kill volume (the player's fall is a death as the level's script makes it; no wall) and the bots' no-go cells."""
    def test_level_wiring(self):
        level = read("src/level.c")
        self.assertIn("if (!ff_bsp_arena_free_play(a) || (int)a->pick != pick || strcmp(a->map, id)) continue;", level)
        self.assertIn("if (strcmp(a->map, id) || !ff_bsp_arena_free_play(a)) continue;", level)
        self.assertIn("scale = ff_bsp_spawn_scale(a);", level)
        self.assertIn("up = ar ? ff_bsp_ground_up(ar) : 25.0f;", level)
        self.assertIn("const float z0 = !ar ? 0.0f : ar->barrier ? ar->centre[2] : ff_ground_ref(ar, x, y)", level)
        self.assertIn("if (near_edge > 0.01f && ff_barrier_on(&ff_world)) {", level)
        self.assertIn("ffa_set_nogo(&ff_allies, ff_world.bsp ? ff_world.bsp->nogo : NULL);", level)
        tick = level[level.index("static void firefight_tick(float dt, int accept, int back) {"):]
        self.assertIn("    firefight_kill_volumes();", tick[:tick.index("\n}\n")])
        fn = level[level.index("static void firefight_kill_volumes(void) {"):]
        fn = fn[:fn.index("\n}\n")]
        self.assertIn("if (ff_nogo_kills(a->nogo, cam))", fn)
        self.assertIn("gameplay_damage_player(&gameplay, 10000, &combat_world);", fn)
        self.assertIn("if (okz_place(&okz_player, NULL, to) && !ff_nogo_cell(a->nogo, to[0], to[1])) firefight_killz_player_to(to);", fn)   # M3: he dies on his last safe ground, to be revived
        self.assertIn("else { ff_term.adren_block = 1; if (ff_allies_ready) ffa_player_lost(&ff_allies); }", fn)   # no safe ground (or a no-go cell): dead for good, no revive walk into the shaft
        self.assertLess(fn.index("firefight_killz_player_to(to)"), fn.index("gameplay_damage_player(&gameplay, 10000, &combat_world);"))   # moved first, then killed
        note = level[level.index("/* OUTPOST M2, INDEX VAULT"):level.index("static void firefight_kill_volumes(void) {")]
        for cite in ("units/bipeds.c biped_falling_damage", "hs_library_external.c hs_damage_object", "objects/damage.c object_cause_damage", "Halo: DCE DEPARTURE"):
            self.assertIn(cite, note)
        actor = level[level.index("static void actor_fall_kills(void) {"):]
        self.assertNotIn("nogo", actor[:actor.index("\n}\n")])   # the campaign's own fall rule is untouched

    def test_headers(self):
        h = read("src/firefight.h")
        self.assertIn("if (!ff_barrier_on(w)) return fraction;", h)
        self.assertIn("if (w->bsp && !w->bsp->barrier && !ff_bsp_near_spot(w->bsp, p.x, p.y, FF_ROOM_PROP_WU)) return 0;", h)
        allies = read("src/firefight_allies.h")
        self.assertIn("if (ffa_nogo_blocks(a, B, c[0], c[1])) continue;", allies)
        self.assertIn("ffa_bot_tactics_pick(a, slot, in, dt, t, out);", allies)
        drive = read("src/firefight_allies_drive.h")
        self.assertIn("        ffa_nogo_walk(a, &a->tac[i], act, plan.want == FFA_WANT_GO_REVIVE);", drive)   # every walk (goal, PUSH's chase, revive) goes round the shaft (ff_nogo_steer)
        fn = drive[drive.index("static inline void ffa_nogo_walk("):]
        fn = fn[:fn.index("\n}\n")]
        self.assertIn("ff_nogo_steer(a->nogo, act->pos, goal, to_body && was_goal, &t->nogo_side)", fn)
        self.assertIn("act->last_target", fn)
        self.assertIn("if (ffa_fell_lost(a, at)) ffa_bot_lost(a, i + 1, at);", drive)   # a bot down the shaft is lost, not downed
        nogo = read("src/firefight_nogo.h")
        import re
        self.assertEqual(re.findall(r"#include (\S+)", nogo), ["<math.h>", "<stdint.h>", "<sh4zam/shz_sh4zam.h>"])   # portable: no level code (the allies' AI and the host tests use it)

    def test_bake_rows(self):
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import arena_bake
        rows = arena_bake.ARENAS
        self.assertEqual(len(rows), 23)
        for r in rows[:4]:   # the free-play four: today's model
            self.assertEqual((r["barrier"], r["floor"], r["near"], r["ring_r"], r["ground_up"]), (1, "raster", 10.0, 5.0, 25.0), r["label"])
        new = rows[4:]
        self.assertTrue(all(r["pick"] == arena_bake.PICK_CONTRACT for r in new))
        self.assertEqual(sorted(r["contract"] for r in new), [1, 2, 3, 4, 5, 7, 8, 11, 12, 13, 15, 16, 17, 18, 22, 23, 24, 26, 27])
        coll = {r["name"] for r in new if r["floor"] == "coll"}
        self.assertEqual(coll, {"SECURITY CENTRE", "THE GENERATOR", "THE CONTROL DECK", "ENGINE ROOM"})   # b30b, c40_a3, d20_control, d40e (the census verify pass)
        by = {r["name"]: r for r in new}
        self.assertEqual((by["THE GENERATOR"]["cx"], by["THE GENERATOR"]["cy"]), (175.8, -45.3))   # the verify pass's moves and widening
        self.assertEqual((by["ENGINE ROOM"]["cx"], by["ENGINE ROOM"]["cy"]), (-93.0, -1.3))
        self.assertEqual(by["THE CONTROL DECK"]["radius"], 14.0)
        self.assertEqual((by["INDEX VAULT"]["barrier"], by["THE STACKS"]["barrier"]), (1, 1))   # their floor runs on past the reach: the barrier contains them
        self.assertTrue(all(r["flood"] for r in new if r["barrier"] == 0 or r["name"] in ("INDEX VAULT", "THE STACKS")))
        self.assertEqual(sorted(r["name"] for r in new if r["barrier"] == 0), ["ENGINE ROOM", "LIFEBOAT BAY", "MESS HALL", "SECURITY CENTRE", "SHUTTLE BAY", "SHUTTLE BAY, FLOODED",
                                                                             "THE CONTROL DECK", "THE GENERATOR"])


class ArenaFiles(unittest.TestCase):
    """OUTPOST M2, the lead's ruling (2026-10-26): the contract pieces are not resident rows. They are repo data files (arena_bake.py), staged as <map>/arenas.bin, read one at a time into a heap block
    on a run's entry (level.c level_firefight_contract_arena) and freed at its exit."""
    def test_header_holds_the_free_play_four_only(self):
        header = read("src/firefight_arenas.h")
        self.assertEqual(header.count("FF_PICK_CONTRACT"), 0)
        self.assertEqual(len(re.findall(r"^    \{   /\* ", header, re.M)), 12)   # the CE four and H2b's war games on c40 and b30; the contract pieces are files
        self.assertNotIn("static const uint8_t ff_nogo_", header)   # the kill volume's cells are in INDEX VAULT's file

    def test_files_are_committed_and_staged(self):
        files = sorted(p.name for p in (ROOT / "tools/assets/outpost_arenas").glob("*.bin"))
        self.assertEqual(files, [f"{m}.bin" for m in ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")])
        for name in files:
            data = (ROOT / "tools/assets/outpost_arenas" / name).read_bytes()
            self.assertEqual(data[:4], b"DFAR")
            self.assertEqual(struct.unpack_from("<H", data, 4)[0], 2)   # #410: version 2, each piece's walk graph after its record
            self.assertLess(len(data), 128 * 1024)   # the file is read one record + one piece's graph at a time, never whole (so only the disc holds it); a30 65 KB, c40 80 KB after the #413 graphs
            for i in range(struct.unpack_from("<H", data, 6)[0]):
                _c, _, _, _, _, nav_off, nav_len = struct.unpack_from("<BBHIIII", data, 8 + 20 * i)
                self.assertTrue(nav_len and nav_off % 4 == 0 and data[nav_off:nav_off + 4] == b"MPN1", f"{name} piece {i}: walk graph")
                self.assertLessEqual(struct.unpack_from("<H", data, nav_off + 6)[0], 400)   # arena_bake.py NAV_PIECE_CAP
        self.assertLess(sum(len(p.read_bytes()) for p in (ROOT / "tools/assets/outpost_arenas").glob("*.bin")), 520_000)   # about 377 KB on the disc (#410 graphs 368 KB); RAM holds one piece, only during its run
        self.assertIn("!tools/assets/outpost_arenas/*.bin", read(".gitignore"))   # *.bin is ignored as build output; these are repo data
        build = read("tools/assets/build_map.py")
        self.assertIn('arenas = ROOT / "tools" / "assets" / "outpost_arenas" / f"{name}.bin"', build)
        self.assertIn('copy(arenas, dst / "arenas.bin")', build)

    def test_level_loads_one_and_frees_it(self):
        level = read("src/level.c")
        self.assertIn('#include "firefight_arena_file.h"', level)
        self.assertIn('ffaf_load(map_file("arenas.bin"), contract, ff_contract_piece)', level)
        run = level[level.index("int level_firefight(const controls_t *controls"):]
        run = run[:run.index("\n}\n")]
        self.assertIn("level_firefight_contract_free();", run)   # every way out of a run
        self.assertLess(run.index("level_firefight_contract_free();"), run.index("level_set_map(entry_map);"))
        self.assertIn("level_firefight_contract_arena", read("src/level.h"))

    def test_loader_is_pure_and_bounded(self):
        head = read("src/firefight_arena_file.h")
        for needle in ("FFAF_MAX_PIECES", "FFAF_REC_MAX", "FFAF_NOGO_BYTES", "if (c.bad || c.left != 0) goto bad;", "memset(out, 0, sizeof(*out));"):
            self.assertIn(needle, head)
        self.assertNotIn("kos.h", head)


class ArenaHalo2(unittest.TestCase):
    """H2b P6: the Halo 2 war game LOCKOUT is ARENA pick 12 (firefight.h FF_PICK_H2), baked for c40 and b30 from assets_build/h2/lockout and staged into those hosts."""
    def setUp(self):
        sys.path.insert(0, str(ROOT / "tools" / "assets"))

    def test_pick_and_hosts_agree(self):
        import arena_bake
        import re
        header = read("src/firefight.h")
        first = int(re.search(r"#define FF_PICK_H2 (\d+)", header).group(1))
        names = re.search(r"ff_pick_names\[FF_PICKS\] = \{ (.*?) \};", header).group(1).replace('"', "").split(", ")
        table = read("src/firefight_arenas.h")
        for k, (short, (hosts, pick, name)) in enumerate(arena_bake.H2_ARENAS.items()):
            self.assertEqual(pick, first + k)             # the Halo 2 picks follow each other
            self.assertEqual(names[pick], name)
            self.assertEqual(hosts, ("c40", "b30"))
            for h in hosts:
                self.assertRegex(table, '"' + h + r'", 0, [01], \d+, \d+, "' + short + '"')
        self.assertEqual(len(names), first + len(arena_bake.H2_ARENAS))
        self.assertEqual(arena_bake.strip_h2(table).count("(Halo 2)"), 0)

    def test_table_without_the_h2_rows_is_the_ce_table(self):
        import arena_bake
        table = read("src/firefight_arenas.h")
        ce = arena_bake.strip_h2(table)
        self.assertNotIn("lockout", ce)
        self.assertTrue(ce.rstrip().endswith("#endif"))
        self.assertEqual(ce.count("    {   /* "), 4)   # b30a beach, plateau, c40_a canyon, snow bowl

    def test_stage_hook_follows_the_hosts(self):
        import build_map
        import stage_h2_arena
        import tempfile
        calls = []
        saved_b, saved_stage = build_map.B, stage_h2_arena.stage
        with tempfile.TemporaryDirectory() as tmp:
            build_map.B = Path(tmp)
            (Path(tmp) / "h2" / "lockout").mkdir(parents=True)
            (Path(tmp) / "h2" / "lockout" / "lockout.dcb").write_bytes(b"x")
            stage_h2_arena.stage = lambda src, host, name, force=False, objects=False: calls.append((Path(host).name, name, force, objects))
            try:
                dst = Path(tmp) / "disc" / "c40"
                dst.mkdir(parents=True)
                self.assertEqual(build_map.stage_h2_arenas("c40", dst), ["lockout"])
                self.assertEqual(build_map.stage_h2_arenas("d40", dst), [])            # d40 hosts no Halo 2 arena
                self.assertEqual(build_map.stage_h2_arenas("b30", Path(tmp) / "none"), [])   # a folder that was not staged
                build_map.B = Path(tmp) / "elsewhere"
                self.assertEqual(build_map.stage_h2_arenas("c40", dst), [])            # nothing converted: nothing staged
            finally:
                build_map.B, stage_h2_arena.stage = saved_b, saved_stage
        self.assertEqual(calls, [("c40", "lockout", True, False)])   # the plain level unless H2_OBJECTS=1 and the objects variant was converted
        with tempfile.TemporaryDirectory() as tmp:
            build_map.B = Path(tmp)
            (Path(tmp) / "h2" / "lockout").mkdir(parents=True)
            (Path(tmp) / "h2" / "lockout" / "lockout.dcb").write_bytes(b"x")
            dst = Path(tmp) / "c40"
            dst.mkdir()
            stage_h2_arena.stage = lambda src, host, name, force=False, objects=False: calls.append((Path(host).name, name, force, objects))
            os.environ["H2_OBJECTS"] = "1"
            try:
                calls.clear()
                build_map.stage_h2_arenas("c40", dst)                                    # asked for, not converted: the plain level, said on the log
                (Path(tmp) / "h2" / "lockout" / "lockout.objects.dcb").write_bytes(b"x")
                build_map.stage_h2_arenas("c40", dst)                                    # converted: the variant
            finally:
                del os.environ["H2_OBJECTS"]
                build_map.B, stage_h2_arena.stage = saved_b, saved_stage
        self.assertEqual(calls, [("c40", "lockout", True, False), ("c40", "lockout", True, True)])


class ArenaDisc(unittest.TestCase):
    """A4: disc 1's Flood host is ffc40 (c40's FIREFIGHT files + bsp/c40_a, its arena) when the source has c40, else ffmaw; the make switch; the FIREFIGHT RAM rows."""
    def test_ffc40_staging(self):
        import tempfile
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import build_map
        with tempfile.TemporaryDirectory() as tmp:
            src, disc = Path(tmp) / "src", Path(tmp) / "disc1"
            for m in ("c40", "d40"):
                for f in ("models.pak", "map.bin", "weapons.bin", "campaign/objcoll.pak", f"campaign/{m}.dccp"):
                    (src / m / f).parent.mkdir(parents=True, exist_ok=True)
                    (src / m / f).write_bytes(b"x")
            for f in ("c40_a.dcb", "c40_a.dcc", "c40_a.dcm", "c40_a.pl", "c40_a.features.json", "c40_b.dcb"):
                (src / "c40/bsp" / f).parent.mkdir(parents=True, exist_ok=True)
                (src / "c40/bsp" / f).write_bytes(b"x")
            disc.mkdir()
            folder, n = build_map.stage_firefight_disc1(disc, src)
            self.assertEqual(folder, build_map.FIREFIGHT_FLOOD_FOLDER)
            got = sorted(p.relative_to(disc / folder).as_posix() for p in (disc / folder).rglob("*") if p.is_file())
            self.assertEqual(got, ["arenas.bin", "bsp/c40_a.dcb", "bsp/c40_a.dcc", "bsp/c40_a.dcm", "bsp/c40_a.pl", "campaign/objcoll.pak", "map.bin", "models.pak", "outpost_lines.bin", "outpost_roster.bin", "outpost_story.bin", "weapons.bin"])   # arenas.bin: the host map's contract pieces (repo data, M2); one BSP, no json, no campaign package; OUTPOST's roster, lines and story are repo data the staging always writes
            self.assertFalse((disc / build_map.FIREFIGHT_HOST_FOLDER).exists())
            (src / "c40/models.pak").unlink()   # no c40: the Maw's copy, as before
            disc2 = Path(tmp) / "disc1b"
            disc2.mkdir()
            self.assertEqual(build_map.stage_firefight_disc1(disc2, src)[0], build_map.FIREFIGHT_HOST_FOLDER)
        self.assertNotIn(build_map.FIREFIGHT_FLOOD_FOLDER, build_map.MAPS)
        self.assertIn(f'#define FF_C40_FOLDER "{build_map.FIREFIGHT_FLOOD_FOLDER}"', read("src/level.c"))

    def test_make_switch(self):
        mk = read("Makefile")
        for needle in ("FIREFIGHT_BSP_ARENA ?= 1", "build/level.o: $(ARENA_STAMP)", "build/level.o: EXTRA_CFLAGS += -DFIREFIGHT_BSP_ARENA=$(FIREFIGHT_BSP_ARENA)"):
            self.assertIn(needle, mk)

    def test_ram_rows_read_the_arena_table(self):
        # the FIREFIGHT RAM rows find the free-play circles in the checked-in header (OUTPOST M2 put barrier, near_dm and up_dm before the bsp name; the contract-only rows are not hosted)
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import re
        import campaign_floor
        circles = campaign_floor.firefight_arena_circles()
        self.assertEqual(circles[:4], [("b30", "b30a", -61.75, -13.75, 22.0), ("b30", "b30a", 28.75, -15.75, 22.0),
                                       ("c40", "c40_a", 46.84, -42.34, 22.0), ("c40", "c40_a", 162.84, -114.84, 22.0)])   # then H2b's war games, whose bsp names the CE scenery never matches
        self.assertEqual(len(re.findall(campaign_floor.ARENA_ROW, read("src/firefight_arenas.h"), re.S)), 12)   # every row parses (the contract pieces are files, not rows)

    def test_firefight_ram_rows(self):
        if not all((ROOT / "assets_build" / m / "campaign/runtime_audit.json").exists() for m in ("b30", "c40")):
            self.skipTest("needs the built b30 and c40")
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import campaign_floor
        for m, bsp in (("b30", "b30a"), ("c40", "c40_a")):
            row = campaign_floor.firefight_floors(m)[bsp]
            self.assertLess(row["floor"], campaign_floor.BUDGET, (m, bsp, row["floor"]))   # the arena fits the 11 MiB floor: no gameplay degrades for it


class Seals(unittest.TestCase):
    """SEALS (her request 2026-10-27): the doorways out of a BSP arena's play area are shut for every sweep, the units' routes and the eye (pin of the wiring)."""
    def test_wiring(self):
        self.assertIn("ff_seal_trace(w->bsp, a, b, radius, normal)", read("src/firefight.h"))
        level = read("src/level.c")
        self.assertIn("if(ff_world.bsp->seal[i].portal==portal) return 1;", level)
        self.assertIn("firefight_seals_draw();", level)
        self.assertIn("a->seal = seals ? out->seal : NULL;", read("src/firefight_arena_file.h"))


if __name__ == "__main__":
    unittest.main()

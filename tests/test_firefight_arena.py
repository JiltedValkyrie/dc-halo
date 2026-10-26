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
        for needle in ("if (!ff_world.bsp) return;", "ff_is_bot_id(a->id)", "(a->ai_flags & GP_AI_SEATED)", "a->goal_valid = 1; r->owns = 1;",
                       "const int n = firefight_route(NULL, a->pos, a->last_target, r->pts, FF_ROUTE_POINTS);"):
            self.assertIn(needle, tick)
        route = level[level.index("static int firefight_route(void *user, const float from[3], const float to[3], float out[][3], int max) {"):]
        self.assertIn("return ai_nav_path(&ai_navigation, from, to, out, max);", route[:600])
        self.assertIn("    firefight_routes_tick(dt);", level)
        self.assertIn("memset(ff_route, 0, sizeof(ff_route));", level)
        self.assertIn("ffa_set_env(&ff_allies, firefight_route, ff_bot_los, NULL);", level)   # d2's bots walk the same portals

    def test_scenery(self):
        """A1b: a BSP arena keeps its level's scenery and light fixtures near the barrier (no units, vehicles, pickups or machines of the campaign); the mover and the rays meet it."""
        level = read("src/level.c")
        fn = level[level.index("static uint32_t firefight_bsp_scenery(const char *name, uint8_t **out) {"):]
        fn = fn[:fn.index("\n}\n")]
        for needle in ("if ((r[28] != 0 && r[28] != 7) || shz_vec2_distance_sqr(", "*out = malloc((size_t)(kept + FF_RING_ITEMS) * 32 + 1);"):
            self.assertIn(needle, fn)
        self.assertIn("if (ff_world.bsp) ff_scenery = firefight_bsp_scenery(name, &rows);", level)
        self.assertIn("pcount = ff_scenery + firefight_ring_rows(table, mcount, rows + (size_t)ff_scenery * 32);", level)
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
        names = ["PURGATORY", "TERMINUS", "LANDFALL", "HIGH GROUND", "ICEFALL", "WHITEOUT"]
        o6 = ["LANDFALL", "SALT PAN", "KESTREL YARD", "VARGA RING", "LOW CAIRN", "DEAD LIGHT"]   # OUTPOST O6: the missions' flat arenas, picks 6..11
        h2 = ["LOCKOUT", "ZANZIBAR", "MIDSHIP", "IVORY TOWER"]   # H2b: the Halo 2 war games, picks 12 to 15
        quoted = ", ".join(f'"{n}"' for n in names + o6 + h2)
        self.assertIn("static const char *const ff_pick_names[FF_PICKS] = { " + quoted + " };", read("src/firefight.h"))
        menu_n = int(re.search(r"#define MENU_FF_ARENAS (\d+)", read("src/menu.h")).group(1))
        self.assertIn(menu_n, (6, 12, 13, 14, 15, 16))   # 12 once d2's MISSIONS page offers O6's arenas, 13 and 14 with the Halo 2 war games
        self.assertIn("static const char *const arenas[MENU_FF_ARENAS] = { " + ", ".join(f'"{n}"' for n in (names + o6 + h2)[:menu_n]) + " };", read("src/menu_draw.c"))
        table = read("src/firefight_arenas.h")
        self.assertEqual(re.findall(r'"([A-Z ]+)", (\d+),\n    \}', table), [("LANDFALL", "2"), ("HIGH GROUND", "3"), ("ICEFALL", "4"), ("WHITEOUT", "5"), ("LOCKOUT", "12"), ("LOCKOUT", "12"), ("ZANZIBAR", "13"), ("ZANZIBAR", "13"), ("MIDSHIP", "14"), ("MIDSHIP", "14"), ("IVORY TOWER", "15"), ("IVORY TOWER", "15")])   # the last four: the Halo 2 war games on c40 and b30
        level = read("src/level.c")
        self.assertIn("unsigned level_firefight_arenas(int side) {", level)
        self.assertIn("if (!FIREFIGHT_BSP_ARENA || ff_pick_flat_row(pick) >= 0) return NULL;", level)
        self.assertIn("firefight_gravity(bsp_arena ? 1.0f : ff_arenas[arena].gravity_scale);", level)
        self.assertIn("for (int s = 0; s < MENU_FF_SIDES; s++) {", read("src/main.c"))
        self.assertIn("const unsigned host = level_firefight_arenas(s);", read("src/main.c"))   # 569eb82: ff_arenas_refresh asks every side, then drops the locked OUTPOST missions   # every side, FORERUNNER included (d2's O1)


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
                self.assertIn('"' + h + '", 0, "' + short + '"', table)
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
            self.assertEqual(got, ["bsp/c40_a.dcb", "bsp/c40_a.dcc", "bsp/c40_a.dcm", "bsp/c40_a.pl", "campaign/objcoll.pak", "map.bin", "models.pak", "outpost_lines.bin", "outpost_roster.bin", "outpost_story.bin", "weapons.bin"])   # one BSP, no json, no campaign package; OUTPOST's roster, lines and story are repo data the staging always writes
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

    def test_firefight_ram_rows(self):
        if not all((ROOT / "assets_build" / m / "campaign/runtime_audit.json").exists() for m in ("b30", "c40")):
            self.skipTest("needs the built b30 and c40")
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import campaign_floor
        for m, bsp in (("b30", "b30a"), ("c40", "c40_a")):
            row = campaign_floor.firefight_floors(m)[bsp]
            self.assertLess(row["floor"], campaign_floor.BUDGET, (m, bsp, row["floor"]))   # the arena fits the 11 MiB floor: no gameplay degrades for it


if __name__ == "__main__":
    unittest.main()

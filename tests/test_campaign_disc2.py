"""c40 (Two Betrayals) and d20 (Keyes) as campaign maps, disc 2 bring-up (same method as b40, work item L1): their modules, their pins in the runtime tables, and a dry run of each
through the generic compiler.

The data tests need `assets_build/<map>`; they skip (never pass) without it. Nothing here writes a file: every compile is an in-memory dry run.
The skip tables are the EXPECTED sets of the packages: a new skipped op, or one that stops being skipped, is a decision and edits them.
c10, c20 and d40 (1196, 847, 947 spawn rows) compile since the spawn tables are sized at load (CAMPAIGN_MAX_SPAWNS 1216, docs/archive/campaign/CAMPAIGN_RUNTIME.md): every map is a compiled campaign.
"""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import campaign_maps
import convert_campaign as cc


def needs(name):
    d = ROOT / "assets_build" / name
    return unittest.skipUnless((d / "campaign/inventory.json").is_file() and (d / "campaign/scripts.json").is_file() and (d / "tags.pak").is_file()
                               and (d / "audio/audio_manifest.json").is_file(), f"assets_build/{name} not built")


class ModuleTests(unittest.TestCase):
    def test_contracts(self):
        for name in ("c10", "c20", "c40", "d20", "d40"):
            m = campaign_maps.load(name)
            self.assertEqual(name, m.NAME)
            self.assertTrue(m.PLAYABLE)
            self.assertFalse(m.STRICT)
            self.assertEqual(name in ("c10", "c40", "d20", "d40"), bool(m.VEHICLES))   # d40 simulates its Warthog run, c40 its palette (9c P5a); the other palettes: ops skipped and logged, nothing baked
            self.assertEqual(0, m.FLAGS)
            self.assertTrue(m.PRUNE_UNUSED_GLOBALS)
            self.assertEqual(False, bool(getattr(m, "SILENT_CONVERSATIONS", False)))   # c10 (2026-10-29), c20 and c40 (2026-10-30) stream their dialogue
            self.assertTrue(m.OPENCE_ZERO_COUNT)
            self.assertEqual((), tuple(m.INLINE_DORMANT))
            self.assertIsNone(m.point_bsp("anything"))
            for attr in ("NAME", "STRICT", "PLAYABLE", "FLAGS", "MOVIES", "SKIPPED_STATICS", "SCOPE", "LIMITATIONS", "bsp_names", "threads", "point_bsp", "strict_starts", "startup_tracks"):
                self.assertTrue(hasattr(m, attr), (name, attr))
        # c40: the opening cinematic is a baked scene in a real skip window (CINEMATIC_SCENES, SKIPPABLE_BODIES); no map skips a static any more
        self.assertEqual(("cutscene_insertion", "cutscene_extraction"), campaign_maps.load("c40").SKIPPABLE_BODIES)   # the ending too since 2026-10-30
        self.assertEqual(["insertion", "extraction"], [row[0] for row in campaign_maps.cinematic_scenes(campaign_maps.load("c40"))])
        for name in ("c10", "c20", "c40", "d20"):
            self.assertEqual({}, dict(campaign_maps.load(name).SKIPPED_STATICS), name)
        self.assertEqual({}, dict(campaign_maps.load("d40").SKIPPED_STATICS))   # the ending is baked: x70 and its Legendary branch (CINEMATIC_SCENES)
        self.assertEqual([("x70", "x70_finale", {"difficulty": (0, 1, 2), "suppress_bsp_objects": True}), ("x70_legendary", "x70_finale", {"difficulty": (3,), "suppress_bsp_objects": True})],
                         list(campaign_maps.cinematic_scenes(campaign_maps.load("d40")))[:2])
        self.assertEqual(["insertion", "bridge", "lose"], [r[0] for r in campaign_maps.cinematic_scenes(campaign_maps.load("d40"))][2:])   # 2026-10-30
        self.assertEqual(("d40_space",), campaign_maps.load("d40").EMPTY_BSPS)
        self.assertFalse(hasattr(campaign_maps.load("d40"), "SKIP_VALUES"))   # the HUD timer is real: the escape has OpenCE's time limit
        self.assertTrue(campaign_maps.load("d40").GAME_LOST)                    # and game_lost reverts (main.c:2213)

    def test_compiled_in_every_table(self):
        import aivox
        import build_map
        import export_map_info
        for name in ("c10", "c20", "c40", "d20", "d40"):
            self.assertIn(name, campaign_maps.AVAILABLE)
            self.assertIn(name, build_map.CAMPAIGN)
            self.assertIn(name, export_map_info.CAMPAIGN)
            self.assertEqual(name in ("c10", "c40", "d20", "d40"), build_map.has_vehicles(name))
            self.assertNotIn(name, aivox.NO_VOCALS_YET)   # c10 and c20 have their full dialogue audio since 2026-10-30
        text = (ROOT / "src/map.c").read_text(encoding="utf-8")
        self.assertTrue(re.search(r'\{ "c40", "TWO BETRAYALS", 2, 0, 13,', text))
        self.assertTrue(re.search(r'\{ "d20", "KEYES", 2, 0, 5,', text))
        self.assertTrue(re.search(r'\{ "c10", "343 GUILTY SPARK", 2, 0, 6,', text))
        self.assertTrue(re.search(r'\{ "c20", "THE LIBRARY", 2, 0, 4,', text))
        self.assertTrue(re.search(r'\{ "d40", "THE MAW", 2, 0, 10,', text))   # d40_space (9): x70's set
        self.assertIn("return map == 2 || map == 8 ? 1u << 1 : map == 9 ? 3u << 8 : 0;", text)   # d20's exterior, d40's terrain and space have no start point

    def test_runtime_names_the_bsps(self):
        text = (ROOT / "src/campaign.c").read_text(encoding="utf-8")
        self.assertIn("if (map==7) return bsp<13 ? c40[bsp] : NULL;", text)
        self.assertIn("if (map==8) return bsp<5 ? d20[bsp] : NULL;", text)
        self.assertIn("map>=1 && map<=9 ? 1 : 0", text)
        self.assertIn("if (map==9) return bsp<9 ? d40[bsp] : NULL;", text)   # d40_space (9) is not converted
        c40 = ["c40_a", "c40_b", "c40_c", "c40_a1", "c40_a2", "c40_a3", "c40_b1", "c40_b2", "c40_b3", "c40_b4", "c40_b5", "c40_c1", "c40_c2"]
        self.assertIn("c40[]={" + ",".join(f'"{n}"' for n in c40) + "}", text)
        self.assertIn('d20[]={"d20_start","d20_exterior","d20_muster","d20_hangar","d20_control"}', text)

    def test_new_ops_are_appended(self):
        """CAMP_P_NONSWARM and CAMP_P_DIV come after every older predicate value; AI_OP_SPAWN_ACTOR after every older AI op (packages of a10 .. b40 do not move)."""
        names = list(cc.PRED)
        self.assertEqual(["nonswarm", "/", "hud_timer", "obj_health", "player_health", "device_power", "allegiance_broken"], names[names.index("nonswarm"):][:7])   # appended values are never reused: later ones follow   # hud_timer: CAMP_P_HUD_TIMER (d40); obj_health / player_health: CAMP_P_OBJ_HEALTH / CAMP_P_PLAYER_HEALTH (unit_get_health, 2026-10-29), after hud_timer so no older value moves
        self.assertEqual(27, cc.AI_OPS["ai_spawn_actor"])
        self.assertEqual(36, max(cc.AI_OPS.values()))   # 36: AI_OP_FOLLOW_AI (ai_follow_target_ai, F105), 35: AI_OP_BERSERK (ai_berserk), 34: AI_OP_NO_MELEE (object_set_melee_attack_inhibited of one unit), 33: AI_OP_PREFER_TARGET (ai_prefer_target, 2026-10-30) after 32, AI_OP_IMPERVIOUS (unit_impervious) after 31, AI_OP_TELEPORT_START (ai_teleport_to_starting_location*, 2026-10-30) after 30, AI_OP_LINK_ACTIVATION (ai_link_activation, 2026-10-30) after 29, AI_OP_FOLLOW_DISTANCE (ai_follow_distance) after 28, AI_OP_TELEPORT (free actors)
        h = (ROOT / "src/campaign.h").read_text(encoding="utf-8")
        self.assertIn("#define CAMP_AI_OP_SPAWN_ACTOR 27", h)
        self.assertIn("#define CAMP_P_DIV (CAMP_P_NONSWARM + 1)", h)
        ai_h = (ROOT / "src/ai.h").read_text(encoding="utf-8")
        ops = re.search(r"enum \{ (AI_OP_MAGIC_SEE.*?)AI_OP_COUNT \}", ai_h, re.S).group(1)
        self.assertEqual(36, len(re.findall(r"\bAI_OP_[A-Z_]+", ops)) - 1)   # AI_OP_SPAWN_ACTOR 27, AI_OP_TELEPORT 28, AI_OP_FOLLOW_DISTANCE 29, AI_OP_LINK_ACTIVATION 30, AI_OP_TELEPORT_START 31, AI_OP_IMPERVIOUS 32, AI_OP_PREFER_TARGET 33, AI_OP_NO_MELEE 34 (the last values)


class _MapCase:
    NAME = None
    TRACKS = AUTO = DORMANT = SPAWNS = GLOBALS = PRUNED = GATED = SILENT = SPAWN_ACTOR = NONSWARM = DIV = 0
    WINS = ()
    BSPS = ()
    SAVE_DEVICES = 640   # the changed devices of the late-game save test (every one of the map's by default)
    UNRESOLVED = []   # squads with no actor type: OpenCE encounter_place_actor (:3235) places nothing for them either
    UNITS = {}
    EXPECTED_SKIPS = {}

    @classmethod
    def setUpClass(cls):
        cls.dir = ROOT / "assets_build" / cls.NAME
        cls.source = cls.dir / "campaign"
        cls.inv = json.loads((cls.source / "inventory.json").read_text())
        cls.report = {}
        cls.before = {p.name: p.stat().st_mtime_ns for p in cls.source.iterdir()}
        cc.package(cls.dir, None, campaign_maps.load(cls.NAME), dry_run=True, report=cls.report)

    def test_a_dry_run_writes_nothing(self):
        self.assertEqual(self.before, {p.name: p.stat().st_mtime_ns for p in self.source.iterdir()})

    def test_tracks(self):
        comp = self.report["compiler"]
        self.assertEqual(self.AUTO, sum(1 for t in comp.tracks if t[3] in {n for n, _ in comp.threads}))
        self.assertEqual(self.TRACKS, len(comp.tracks))
        self.assertLessEqual(len(comp.tracks), cc.MAX_TRACKS)
        self.assertEqual(0, self.report["audit"]["tracks_past_the_table"])
        self.assertEqual(self.DORMANT, len(comp.dormant_names))

    def test_bsps(self):
        self.assertEqual([f"levels\\{self.NAME}\\{b}" for b in self.BSPS], [s["structure bsp"]["path"] for s in self.inv["structure bsps"]])

    def test_spawns_fit_the_tables(self):
        """One row per placed starting location (OpenCE zero-count squads place nothing) against CAMPAIGN_MAX_SPAWNS; the runtime rows (carrier forms, ai_spawn_actor) fit beside them."""
        self.assertEqual(self.SPAWNS, self.report["counts"][3])
        self.assertLessEqual(self.SPAWNS, cc.MAX_SPAWNS)   # campaign_dynamic_enable adds up to CAMPAIGN_DYNAMIC_SPAWNS (24) runtime rows within the table (c10: 20)
        self.assertEqual(self.UNRESOLVED, [(r["encounter"], r["squad"]) for r in self.report["audit"]["unresolved_spawns"]])
        units = {}
        for s in self.report["audit"]["spawns"]:
            units[s["unit"]] = units.get(s["unit"], 0) + 1
        self.assertEqual(self.UNITS, units)

    def test_globals(self):
        comp = self.report["compiler"]
        self.assertEqual(self.GLOBALS, comp.global_count)
        self.assertEqual(self.PRUNED, len(comp.pruned_globals))
        self.assertLessEqual(comp.global_count, cc.SHAKE_TEMP)

    THREAD_WAKES = {}          # MAP_STARTS P1: the threads a (wake) parks-and-wakes, name -> CAMP_WAKE events
    TITLES = None              # MAP_STARTS P6: the chapter titles as (string index, no shadow, up_time ticks) in script order
    DIFFICULTY_PREDS = None    # MAP_STARTS P2: the difficulty predicates (game_difficulty_get_real and game_difficulty_get)

    def test_thread_wakes_and_difficulty_predicates_are_pinned(self):
        comp = self.report["compiler"]
        names = [t[3] for t in comp.tracks]
        threads = {n for n, _ in comp.threads}
        woken = {}
        for ins in comp.code:
            if ins[0] == cc.OPS["event"] and ins[1] == cc.EVENT["wake"] and names[ins[2]] in threads:
                woken[names[ins[2]]] = woken.get(names[ins[2]], 0) + 1
        self.assertEqual(self.THREAD_WAKES, woken)
        if self.DIFFICULTY_PREDS is not None:
            self.assertEqual(self.DIFFICULTY_PREDS, sum(1 for p in comp.pred if p[0] == cc.PRED["difficulty"]))

    def test_second_starting_location_is_packaged(self):
        """MAP_STARTS P9. players.c:1281: the scenario's locations are drawn at random; the package carries __startalt_<bsp> = the second location of every BSP that has two (never a10)."""
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "x.dccp"
            path.write_bytes(self.report["files"]["%s.dccp" % self.NAME])
            points = {r[0].split(b"\0")[0]: r for r in cc.read_package(path)["points"]}
        inv = json.loads((ROOT / "assets_build" / self.NAME / "campaign" / "inventory.json").read_text())
        for bsp in sorted({s["bsp index"] for s in inv["player starting locations"]}):
            starts = [s for s in inv["player starting locations"] if s["bsp index"] == bsp]
            alt = points.get(("__startalt_%d" % bsp).encode())
            if len(starts) > 1:
                self.assertIsNotNone(alt, bsp)
                self.assertEqual([round(v, 4) for v in starts[1]["position"]], [round(v, 4) for v in alt[1:4]])
                self.assertEqual(round(starts[1]["facing"], 4), round(alt[4], 4))
                self.assertEqual(bsp, alt[6])
            else:
                self.assertIsNone(alt, bsp)
        self.assertEqual(len([n for n in points if n.startswith(b"__startalt_")]), len([b for b in {s["bsp index"] for s in inv["player starting locations"]} if sum(1 for s in inv["player starting locations"] if s["bsp index"] == b) > 1]))

    SUSPENDED = None           # MAP_STARTS P8: the unit_suspended (player0) events as the on / off values in script order

    def test_player_suspension_is_an_event(self):
        comp = self.report["compiler"]
        rows = [int(i[2]) for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["player"] and i[3] == cc.PLAYER_AUX["suspended"]]
        self.assertEqual([] if self.SUSPENDED is None else self.SUSPENDED, rows)

    def test_chapter_titles_are_screen_events(self):
        comp = self.report["compiler"]
        rows = [(i[2], (int(i[4]) >> 12) & 1, int(i[4]) & 4095) for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["screen"] and i[3] == 2]
        self.assertEqual(self.TITLES, rows)

    def test_the_skip_census(self):
        folded = {}
        for row in self.report["audit"]["skipped"]:
            folded[row["op"]] = folded.get(row["op"], 0) + row["count"]
        self.assertEqual(self.EXPECTED_SKIPS, folded)

    def test_no_wait_can_deadlock(self):
        gated = self.report["audit"]["gated_waits"]
        self.assertEqual(self.GATED, len(gated))
        self.assertEqual(0, sum(g["deadlock_risk"] for g in gated))

    def test_new_ops_compile(self):
        """ai_spawn_actor (CAMP_AI value 27), ai_nonswarm_count (CAMP_P_NONSWARM) and `/` (CAMP_P_DIV) are real ops now, none is skipped."""
        comp = self.report["compiler"]
        self.assertEqual(self.SPAWN_ACTOR, sum(1 for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["ai"] and i[-1] == cc.AI_OPS["ai_spawn_actor"]))
        self.assertEqual(self.NONSWARM, sum(1 for p in comp.pred if p[0] == cc.PRED["nonswarm"]))
        self.assertEqual(self.DIV, sum(1 for p in comp.pred if p[0] == cc.PRED["/"]))
        for op in ("ai_spawn_actor", "ai_nonswarm_count", "/"):
            self.assertNotIn(op, self.EXPECTED_SKIPS)

    def test_game_won_is_reachable(self):
        comp = self.report["compiler"]
        wins = [t[3] for t in comp.tracks if any(i[0] == cc.OPS["event"] and i[1] == cc.EVENT["win"] for i in comp.code[t[0]:t[0] + t[1]])]
        self.assertEqual(list(self.WINS), wins)
        self.assertEqual(self.SILENT, len(self.report["audit"].get("silent_sound_tags", [])))   # c10 has its dialogue audio built (2026-10-30): the key is absent, no silent tag

    def test_built_package_is_the_compile(self):
        p = cc.read_package(self.source / f"{self.NAME}.dccp")
        self.assertEqual((p["version"], p["flags"], len(p["spawns"]), len(p["tracks"])), (cc.VERSION, 0, self.SPAWNS, self.TRACKS))
        self.assertEqual(sum(1 for t in p["tracks"] if t[2] & cc.TRACK_DORMANT), self.DORMANT)
        names = [r[0].split(b"\0")[0] for r in p["points"]]
        self.assertEqual([n for n in names if n.startswith(b"__start_")], [f"__start_{i}".encode() for i in self.STARTS])

    def test_save_fits_the_vmu_cap(self):
        """tests/savegame_disc2_test.c: every track asleep, every spawn placed, every device changed, 200 units asked: the late game save fits the 14208 byte cap."""
        compiler = shutil.which("gcc") or shutil.which("cc")
        if not compiler:
            self.skipTest("no host compiler")
        p = cc.read_package(self.source / f"{self.NAME}.dccp")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / ("sg.exe" if os.name == "nt" else "sg")
            subprocess.run([compiler, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/sh4zam/include", "-Dmemalign(a,n)=malloc(n)",
                            "tests/savegame_disc2_test.c", "src/savegame.c", "-lm", "-o", str(exe)], cwd=ROOT, check=True)
            out = subprocess.run([str(exe), str(self.MAP_INDEX), str(len(p["tracks"])), str(min(len(p["spawns"]) + 24, cc.MAX_SPAWNS)), str(min(len(p["doors"]), self.SAVE_DEVICES))],
                                 cwd=ROOT, check=True, capture_output=True, text=True).stdout
        self.assertIn("passed", out)


@needs("c40")
class RealC40Tests(_MapCase, unittest.TestCase):
    THREAD_WAKES = {'ban_spawn_2': 3, 'e65_a_spawner': 3, 'e66_a_spawner': 2, 'speech_check': 3}   # PARK_THREADS: a park (aux 1) and a wake (aux 0) each count; the scripts are parked by kill_all_continuous / dialog clears and woken by their mission (F-PARK-THREADS)
    TITLES = [(0, 1, 120), (1, 1, 120), (2, 1, 120), (3, 1, 120)]
    NAME, MAP_INDEX = "c40", 7
    TRACKS, AUTO, DORMANT, SPAWNS, GLOBALS, PRUNED, GATED, SILENT = 94, 5, 88, 787, 33, 8, 0, 0   # 2026-10-30: the dialogue stream is built (no silent line; 17 before); the ending is a baked scene (extraction_music inline: one dormant track and 9 lines are the movie's); 9c P5a: the 5 gated waits were on vehicle predicates, real now
    SPAWN_ACTOR, NONSWARM, DIV = 2, 5, 0
    WINS = ("end",)
    BSPS = ("c40_a", "c40_b", "c40_c", "c40_a1", "c40_a2", "c40_a3", "c40_b1", "c40_b2", "c40_b3", "c40_b4", "c40_b5", "c40_c1", "c40_c2")
    STARTS = tuple(range(13))
    UNITS = {"characters\\elite\\elite": 64, "characters\\elite\\elite special": 14, "characters\\flood_infection\\flood_infection": 295, "characters\\floodcarrier\\floodcarrier": 25, "characters\\floodcombat elite\\floodcombat elite": 129, "characters\\floodcombat_human\\floodcombat_human": 84, "characters\\grunt\\grunt": 87, "characters\\grunt\\grunt specops": 9, "characters\\hunter\\hunter": 4, "characters\\jackal\\jackal": 49, "characters\\sentinel\\sentinel": 27}
    # the opening's four scenes (return, handoff, chill_woman, revelation) are no longer skipped statics: cutscene_insertion is the baked scene "insertion"
    # 9c P5a: the palette is simulated, so its 49 vehicle ops are real (ai_go_to_vehicle 2, ai_vehicle_encounter 12, enterable_actor_type 9, enterable_distance 11,
    # unit_set_enterable_by_player 6, vehicle_test_seat_list 9); objects_attach stays (unsupported op)
    EXPECTED_SKIPS = {
        # 2026-10-30: custom_animation 3, object_set_scale, object_teleport, objects_attach, rasterizer_model_ambient_reflection_tint 2, unit_stop_custom_animation are the ending's (baked)
        # unit_get_health is gone (was 2): both calls are real CAMP_P_OBJ_HEALTH / CAMP_P_PLAYER_HEALTH predicates now (2026-10-29).
    }

    def test_p5_seat_labels_are_the_built_vehicles(self):
        """9c P5a: the module's SEAT_LABELS are the c40 tags' seats in tag order (assets_build/c40/vehicles.json)."""
        path = self.dir / "vehicles.json"
        if not path.is_file(): self.skipTest("c40 vehicles.json not built")
        v = json.loads(path.read_text())["model"]
        labels = {t["path"].replace(chr(92), "/").split("/")[-1]: [s["label"] for s in v["seats"][t["first_seat"]:t["first_seat"] + t["seat_count"]]] for t in v["types"]}
        m = campaign_maps.load("c40")
        for name in m.SIMULATED_VEHICLES: self.assertEqual(list(m.SEAT_LABELS[name]), labels[name], name)

    def test_p3_vehicle_ai_ops_are_real_with_the_palette_simulated(self):
        """9c P3 ops on the simulated palette (9c P5a): 12 ai_vehicle_encounter, 11 enterable_distance (the turrets, 7 wu), 9 enterable_actor_type (grunt, port kind 2)."""
        comp = self.report["compiler"]
        ops = {v: k for k, v in cc.VEH_OPS.items()}
        rows = [(ops[int(i[3]) & 255], int(i[2]), i[4]) for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["vehicle"] and 21 <= (int(i[3]) & 255) <= 26]
        count = {}
        for op, _, _ in rows: count[op] = count.get(op, 0) + 1
        self.assertEqual({"ai_encounter": 12, "enterable_distance": 11, "enterable_type": 9}, count)
        self.assertEqual({7.0}, {v for op, _, v in rows if op == "enterable_distance"})
        self.assertEqual({2}, {a for op, a, _ in rows if op == "enterable_type"})

    def test_the_opening_is_a_skippable_baked_scene(self):
        """mission_c40: (if (cinematic_skip_start) (cutscene_insertion)) (cinematic_skip_stop). The window opens (CAMP_CAMERA_SKIP 1), the save is asked, the movie of scene 0
        plays, the window closes; cinematics.bin holds the one scene, skippable (no CINEMATIC_SCENE_LOCKED), first BSP c40_c (2), about 229 s, with the monitor's flights."""
        import struct
        comp = self.report["compiler"]
        rows = [(i[1], i[2], i[3]) for i in comp.code if i[0] == cc.OPS["event"] and i[1] in (cc.EVENT["movie"], cc.EVENT["camera"])]
        skip = cc.CAMERA_AUX["skip"]
        movie = rows.index((cc.EVENT["movie"], 0, 0))
        self.assertEqual((cc.EVENT["camera"], 1, skip), rows[movie - 1])
        self.assertEqual((cc.EVENT["camera"], 0, skip), rows[movie + 1])
        blob = (ROOT / "assets_build/c40/campaign/cinematics.bin").read_bytes() if (ROOT / "assets_build/c40/campaign/cinematics.bin").is_file() else None
        if blob is None:
            self.skipTest("c40 cinematics not built")
        magic, version, scenes, events, size, _ = struct.unpack_from("<4s5I", blob)
        self.assertEqual((magic, version, scenes, size), (b"DCCI", 1, 2, 48))   # the opening and (2026-10-30) the ending
        first, count, ticks, bsp = struct.unpack_from("<4I", blob, 24)
        self.assertEqual(2, bsp)                     # skippable: no 0x100
        self.assertGreater(ticks, 6500)              # 228.7 s; the monitor's command list waits end with its baked flights
        self.assertLess(ticks, 7200)
        self.assertTrue((ROOT / "assets_build/c40/campaign/cinematic_vpaths.bin").is_file())
        # START in a scene inside an open skip window reverts to the window's save (OpenCE main_skip_cinematic, main.c:2037) through the death revert's status 5
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("if(scene_skipped && skip_window && skip_saved && checkpoint_valid) { forced_status=5;goto revert; }", level)
        self.assertIn("status=forced_status ? forced_status : level_view(name,controls,video,1);", level)


@needs("d20")
class RealD20Tests(_MapCase, unittest.TestCase):
    TITLES = [(0, 1, 120), (1, 1, 120), (2, 1, 120)]
    THREAD_WAKES = {'banshee_safety_net': 3, 'enc1_1_exploration': 3, 'enc1_5_spawner': 2, 'enc3_2_spawner': 5, 'enc3_4_spawner': 4, 'enc3_5_spawner': 3, 'enc3_8_lift_manager': 2, 'enc3_8_spawner': 3, 'enc4_2_spawner': 3, 'enc4_4_spawner': 3, 'enc4_8_manager': 3, 'enc5_1_manager': 4, 'enc5_7_manager': 3, 'enc6_1_manager': 3, 'enc6_2_manager': 3, 'enc6_5_manager': 3, 'enc7_5_spawner': 1, 'enc7_6_manager': 3}   # PARK_THREADS: a park (aux 1) and a wake (aux 0) each count; the scripts are parked by kill_all_continuous / dialog clears and woken by their mission (F-PARK-THREADS)
    NAME, MAP_INDEX = "d20", 8
    TRACKS, AUTO, DORMANT, SPAWNS, GLOBALS, PRUNED, GATED, SILENT = 81, 20, 60, 607, 50, 8, 0, 0   # 2026-10-30: the dialogue stream is built, no silent line (24 before); TRACKS 83 / DORMANT 62 before the d20 music wakes ran inline in the scene (F-CINE-MUSIC-WAKE)
    SPAWN_ACTOR, NONSWARM, DIV = 19, 10, 1
    WINS = ("enc7_2",)
    BSPS = ("d20_start", "d20_exterior", "d20_muster", "d20_hangar", "d20_control")
    STARTS = (0, 2, 3, 4)   # the exterior (1) has no player start and no switch volume leads to it: a script switches there
    UNITS = {'characters\\elite\\elite': 36, 'characters\\elite\\elite special': 20, 'characters\\flood_infection\\flood_infection': 242, 'characters\\floodcarrier\\floodcarrier': 57, 'characters\\floodcombat elite\\floodcombat elite': 80, 'characters\\floodcombat_human\\floodcombat_human': 76, 'characters\\grunt\\grunt': 60, 'characters\\grunt\\grunt specops': 32, 'characters\\hunter\\hunter': 4}
    # the four cutscenes are baked scenes (CINEMATIC_SCENES): their camera, custom animation, attach and effect ops are no longer skipped in the level
    EXPECTED_SKIPS = {}   # 2026-10-30: placed-dead bodies (PLACED_DEAD_OBJECTS), object_(can|cannot)_take_damage of the players and of a simulated vehicle, object_set_melee_attack_inhibited (AI_OP_NO_MELEE) and the dropships (c_dropship, D20_PLANE_CHAINS) compile

    def test_the_four_cutscenes_are_baked_scenes(self):
        """cutscene_insertion, _captain, _lift, _fall: one movie event each where the script calls them (no skip window: locked), cinematics.bin has the four scenes."""
        import struct
        comp = self.report["compiler"]
        movies = sorted(i[2] for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["movie"])
        self.assertEqual([0, 1, 2, 3, 4], movies)   # and (2026-10-30) the outro
        path = ROOT / "assets_build/d20/campaign/cinematics.bin"
        if not path.is_file():
            self.skipTest("d20 cinematics not built")
        blob = path.read_bytes()
        self.assertEqual(5, struct.unpack_from("<I", blob, 8)[0])
        if struct.unpack_from("<4I", blob, 24)[3] & 0x100:   # scene 0 locked: a bake from before d85151b9 (F-D20-BOOT made the insertion skippable); tests/test_scene_skip_callers.py pins the generator
            self.skipTest("assets_build/d20 cinematics.bin predates d85151b9 (opening scene still locked): needs d20 campaign rebake")
        for i in range(5):
            self.assertEqual(i != 0, bool(struct.unpack_from("<4I", blob, 24 + 16 * i)[3] & 0x100))   # CINEMATIC_SCENE_LOCKED: only the opening (scene 0) has OpenCE's skip window

    def test_the_opening_has_the_skip_window(self):
        """F-D20-BOOT: mission wraps cinematic_intro in cinematic_skip_start: the window, the save, the wait, the revert test, before the first movie; closed after it. Nothing else opens one."""
        comp = self.report["compiler"]
        camera = cc.EVENT["camera"]
        skip = cc.CAMERA_AUX["skip"]
        at = [(n, i[2]) for n, i in enumerate(comp.code) if i[0] == cc.OPS["event"] and i[1] == camera and i[3] == skip]
        movie = next(n for n, i in enumerate(comp.code) if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["movie"] and i[2] == 0)
        self.assertEqual([1, 0], [state for _, state in at])
        self.assertLess(at[0][0], movie)
        self.assertLess(movie, at[1][0])
        self.assertEqual(("cinematic_intro",), campaign_maps.load("d20").SKIPPABLE_BODIES)
        # (not (game_reverted)) guards the body: after a skip or a revert to the window's save the intro does not play again. The branch jumps past the movie, to the window's close
        branches = [i for i in comp.code[at[0][0]:movie] if i[0] == cc.OPS["branch"]]
        self.assertEqual(1, len(branches))
        self.assertEqual([cc.PRED["reverted"], cc.PRED["not"]], [t[0] for t in comp.pred[branches[0][1]:branches[0][1] + branches[0][2]]])
        self.assertGreater(branches[0][3], movie)
        self.assertLessEqual(branches[0][3], at[1][0])


@needs("c10")
class RealC10Tests(_MapCase, unittest.TestCase):
    THREAD_WAKES = {'ini_flood_prefer_sentinels': 1, 'ini_swamp_b_flood_emitter': 2, 'swamp_b_save': 2}   # PARK_THREADS: a park (aux 1) and a wake (aux 0) each count; the scripts are parked by kill_all_continuous / dialog clears and woken by their mission (F-PARK-THREADS)
    def test_flicker_bridge_sets_a_random_position(self):
        """F106: (device_set_position bridge_c (real_random_range 0.5 1.0)) is RANDOM_DEVICE_STEPS equally likely door events over the range, never left at 0."""
        comp = self.report["compiler"]
        track = next(t for t in comp.tracks if t[3] == "flicker_bridge")
        code = comp.code[track[0]:track[0] + track[1]] if len(track) > 1 and isinstance(track[1], int) and track[1] < 400 else comp.code
        values = sorted({i[4] for i in code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["door"] and i[4] > 0.0})
        steps = cc.RANDOM_DEVICE_STEPS
        self.assertEqual([0.5 + (k + 0.5) * 0.5 / steps for k in range(steps)], values)

    TITLES = [(8, 0, 120), (9, 0, 120), (10, 0, 120)]
    DIFFICULTY_PREDS = 7
    NAME, MAP_INDEX = "c10", 5
    TRACKS, AUTO, DORMANT, SPAWNS, GLOBALS, PRUNED, GATED, SILENT = 98, 15, 82, 1250, 25, 45, 0, 0   # TRACKS 99 / DORMANT 83 before the c10 extraction music wake ran inline in the scene (F-CINE-MUSIC-WAKE); x50 and the extraction are baked scenes: their dormant helpers and lines are the scenes'
    SPAWN_ACTOR, NONSWARM, DIV = 0, 0, 0
    WINS = ("mission_swamp_b",)
    BSPS = ('c10_exteriora', 'c10_interiora', 'c10_interiorb', 'c10_interiorc', 'c10_interiord', 'c10_exteriorb')
    STARTS = (0, 1, 2, 3, 4, 5)
    UNITS = {'characters\\flood_infection\\flood_infection': 63, 'characters\\flood_infection\\flood_infection nopop': 802, 'characters\\floodcombat elite\\floodcombat elite': 217, 'characters\\floodcombat_human\\floodcombat_human': 35, 'characters\\grunt\\grunt': 59, 'characters\\jackal\\jackal': 44, 'characters\\jackal\\jackal major': 1, 'characters\\marine\\marine': 22, 'characters\\marine_suicidal\\marine_suicidal': 1, 'characters\\monitor\\monitor': 2, 'characters\\sentinel\\sentinel': 4}
    # x50 (Jenkins' helmet camera) and cutscene_extraction are baked scenes: their camera, animation, recording and attach ops are no longer skipped in the level
    EXPECTED_SKIPS = {"cinematic_set_title": 2, "set": 2}   # 2026-10-31 F106: flicker_bridge's real_random_range position compiles (RANDOM_DEVICE_STEPS); 2026-10-30: the opening ride (insertion_pelican, seats, recordings 1 and 0), garbage_collect_now, unit_impervious, ai_disregard (players), the suicidal marine (NAMED_BIPEDS, ai_attach, current vitality) compile; left: the two chapter titles of test-flag scripts (play_flash / ffw_flash: $test_* never true), flicker_bridge's real_random_range position, two sets of an engine global, ai_allegiance
    # unit_get_health is gone (was 1): the call is a real CAMP_P_OBJ_HEALTH / CAMP_P_PLAYER_HEALTH predicate now (2026-10-29).

    def test_the_placed_dead_bipeds_are_bodies(self):
        """MAP_STARTS P5a. units.c:4769 unit_place: a scenario biped with the dead flag is a dead unit at load; bsp_biped_recycler's object_create_anew_containing "bsp0_biped" (the 25 of swamp A) and
        its object_destroy_containing "biped" are events on the bodies of campaign/bodies.bin (60 B rows, 67 of them: bsp 0 25, bsp 1 21, bsp 2 6, bsp 3 6, bsp 4 9)."""
        import collections
        import placed_bodies
        blob = self.report["files"]["bodies.bin"]
        count = int.from_bytes(blob[4:8], "little")
        self.assertEqual(b"DCBD", blob[:4])
        self.assertEqual(8 + 60 * count, len(blob))
        rows = [placed_bodies.BODY_ROW.unpack_from(blob, 8 + 60 * i) for i in range(count)]
        self.assertEqual({0: 25, 1: 21, 2: 6, 3: 6, 4: 9}, dict(collections.Counter(r[2] for r in rows)))
        self.assertEqual(67, count)
        comp = self.report["compiler"]
        creates = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["object"] and i[3] == 0 and i[2] in {r[0] for r in rows}]
        self.assertGreaterEqual(len(creates), 25)   # the recycler creates a BSP's bodies each time the BSP is entered (one event per body)

    def test_x50_and_the_extraction_are_skippable_baked_scenes(self):
        """mission_control (if (cinematic_skip_start) (x50)), mission_swamp_b (if (cinematic_skip_start) (cutscene_extraction)): each movie inside its skip window; cinematics.bin
        holds the two scenes, both skippable."""
        import struct
        comp = self.report["compiler"]
        rows = [(i[1], i[2], i[3]) for i in comp.code if i[0] == cc.OPS["event"] and i[1] in (cc.EVENT["movie"], cc.EVENT["camera"])]
        skip = cc.CAMERA_AUX["skip"]
        for scene in (0, 1):
            at = rows.index((cc.EVENT["movie"], scene, 0))
            self.assertEqual((cc.EVENT["camera"], 1, skip), rows[at - 1], scene)
            self.assertEqual((cc.EVENT["camera"], 0, skip), rows[at + 1], scene)
        path = ROOT / "assets_build/c10/campaign/cinematics.bin"
        if not path.is_file():
            self.skipTest("c10 cinematics not built")
        blob = path.read_bytes()
        self.assertEqual(2, struct.unpack_from("<I", blob, 8)[0])
        for i in range(2):
            self.assertFalse(struct.unpack_from("<4I", blob, 24 + 16 * i)[3] & 0x100)


@needs("c20")
class RealC20Tests(_MapCase, unittest.TestCase):
    THREAD_WAKES = {'enc1_9_spawner': 3, 'enc2_0_spawner': 3, 'enc2_11_spawner': 2, 'enc2_4_spawner': 3, 'enc2_9_spawner': 3, 'enc3_4_spawner': 4, 'enc3_6_spawner': 1, 'enc4_0_spawner': 3, 'enc4_3_spawner': 3, 'enc4_6_spawner': 3, 'enc4_8_spawner': 3, 'enc4_spawner': 3, 'enc5_3_spawner': 3, 'enc5_5_spawner': 4, 'enc6_2_spawner': 2, 'enc6_2b_spawner': 3, 'enc6_4_spawner': 4, 'enc6_7_spawner': 3, 'enc6_8_spawner': 1, 'enc7_12_spawner': 4, 'enc7_3_spawner': 2, 'enc7_5_spawner': 2, 'enc7_spawner': 4, 'floor3_door2_counter': 3, 'floor4_door2_counter': 3}   # PARK_THREADS: a park (aux 1) and a wake (aux 0) each count; the scripts are parked by kill_all_continuous / dialog clears and woken by their mission (F-PARK-THREADS)
    TITLES = [(0, 0, 120), (5, 0, 120), (1, 0, 120), (2, 0, 150), (3, 0, 120), (4, 0, 90)]
    DIFFICULTY_PREDS = 5   # diff_control: game_difficulty_get_real is read as the real setting (easy is easy)
    NAME, MAP_INDEX = "c20", 6
    # c20 has 357 machines: a save with every one changed AND every track asleep AND every spawn placed does not fit 14,208 B even with no unit (save_pack refuses it, the save
    # is not written, as b40's absolute worst); 250 changed devices fit with 56 units kept. An open risk for a very late c20 save (docs/archive/campaign/CAMPAIGN_RUNTIME.md).
    SAVE_DEVICES = 250
    TRACKS, AUTO, DORMANT, SPAWNS, GLOBALS, PRUNED, GATED, SILENT = 150, 29, 120, 854, 47, 3, 0, 0   # 2026-10-30: the dialogue stream is built, no line is silent (28 before; 29 before the two baked scenes)
    SPAWN_ACTOR, NONSWARM, DIV = 49, 4, 0
    WINS = ("enc7_10",)
    BSPS = ('c20_1', 'c20_2', 'c20_3', 'c20_4')
    STARTS = (0, 1, 2, 3)
    UNITS = {'characters\\flood_infection\\flood_infection': 396, 'characters\\floodcarrier\\floodcarrier': 178, 'characters\\floodcombat elite\\floodcombat elite': 127, 'characters\\floodcombat_human\\floodcombat_human': 114, 'characters\\monitor\\monitor': 4, 'characters\\sentinel\\sentinel': 35}
    EXPECTED_SKIPS = {}   # 2026-10-30: object_cannot_take_damage (players) is CAMP_PLAYER_NO_DAMAGE; the opening and the ending are baked scenes: their cinematic ops are the movies'

    def test_fall_killerz_tests_the_real_player_not_constant_true(self):
        """F110: (volume_test_object v (list_get (players) n)): n 0 is the player's volume test, n >= 1 names no object (FALSE). It compiled as constant TRUE: damage_object on the player every tick."""
        comp = self.report["compiler"]
        names = [t[3] for t in comp.tracks]
        start, length = comp.tracks[names.index("fall_killerz")][:2]
        tests = [comp.pred[i[1]:i[1] + i[2]] for i in comp.code[start:start + length] if i[0] in (cc.OPS["branch"], cc.OPS["wait"])]
        volume = [t for t in tests if len(t) == 1 and t[0][0] == cc.PRED["volume"]]
        false = [t for t in tests if len(t) == 1 and t[0][0] == cc.PRED["const"] and t[0][2] == 0.0]
        self.assertEqual(5, len(volume))
        self.assertEqual(5, len(false))
        self.assertFalse([t for t in tests if len(t) == 1 and t[0][0] == cc.PRED["const"] and t[0][2] == 1.0])

    def test_easy_start_is_a_profile_the_equipment_event_names(self):
        """MAP_STARTS P2b. diff_control: (if (= easy (game_difficulty_get_real)) ... (player_add_equipment (player0) easy_start true)): OpenCE players.c:4694 deletes the unit's weapons and
        grenades (reset_equipment) and gives profile 2: shotgun 12/48, pistol 12/60, 4 frags. campaign/profiles.bin carries the three scenario profiles; the event names index 2, aux 1 = reset."""
        import struct
        comp = self.report["compiler"]
        events = [(i[2], i[3]) for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["equipment"]]
        self.assertEqual([(2, 1)], events)
        blob = self.report["files"]["profiles.bin"]
        self.assertEqual(b"DCPF", blob[:4])
        count = struct.unpack_from("<I", blob, 4)[0]
        self.assertEqual((3, 8 + 20 * 3), (count, len(blob)))
        row = struct.unpack_from(cc.PROFILE_ROW, blob, 8 + 20 * 2)
        inv = json.loads((ROOT / "assets_build/c20/campaign/inventory.json").read_text())
        easy = inv["player starting profile"][2]
        self.assertEqual("easy_start", easy["name"])
        self.assertEqual((easy["primary weapon"]["tag_index"], 12, 48, easy["secondary weapon"]["tag_index"], 12, 60, 4, 0, 0), row)

    def test_ai_follow_distance_and_maneuver_are_events_not_skips(self):
        """ai_follow_distance (enc3_5, 5.0 wu; ai_script.c:1508, :1521): AI_OP_FOLLOW_DISTANCE (29), the float bits of the distance in aux. ai_maneuver (enc3_4, enc2_12, enc6_6;
        ai_script.c:1148 ai_scripting_maneuver, the body of ai_scripting_retreat) is AI_OP_RETREAT (12): an event row, not a skipped node."""
        import struct
        comp = self.report["compiler"]
        ai = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["ai"]]
        follow = [i for i in ai if i[4] == cc.AI_OPS["ai_follow_distance"]]
        self.assertEqual(29, cc.AI_OPS["ai_follow_distance"])
        self.assertEqual(1, len(follow))
        self.assertEqual(struct.unpack("<I", struct.pack("<f", 5.0))[0], follow[0][3])
        self.assertGreaterEqual(sum(1 for i in ai if i[4] == cc.AI_OPS["ai_maneuver"]), 3)
        skipped = {s["op"] for s in self.report["audit"]["skipped"]}
        self.assertFalse({"ai_follow_distance", "ai_maneuver"} & skipped)

    def test_the_intro_is_a_skip_window_with_the_tick_0_save(self):
        """MAP_STARTS P3. mission: (if (cinematic_skip_start) (begin (set cinematic_ran true) (wake intro_cutscene_aux) (cinematic_intro))): the window opens, the unsafe save is written
        at tick 0 (cinematics.c:163, main.c:2037), the VM waits for it and tests game_reverted; the close is cinematic_skip_stop."""
        comp = self.report["compiler"]
        track = next(t for t in comp.tracks if t[3] == "mission")
        code = comp.code[track[0]:track[0] + track[1]]
        E = cc.OPS["event"]
        opens = [k for k, i in enumerate(code) if i[0] == E and i[1] == cc.EVENT["camera"] and i[2] == 1 and i[3] == cc.CAMERA_AUX["skip"]]
        closes = [k for k, i in enumerate(code) if i[0] == E and i[1] == cc.EVENT["camera"] and i[2] == 0 and i[3] == cc.CAMERA_AUX["skip"]]
        self.assertEqual(1, len(opens))
        self.assertEqual(1, len(closes))
        save = code[opens[0] + 1]
        self.assertEqual((E, cc.EVENT["checkpoint"], cc.SAVE_AUX["game_save_totally_unsafe"]), (save[0], save[1], save[3]))
        self.assertLess(opens[0], closes[0])
        self.assertEqual(150, len(comp.tracks))



@needs("d40")
class RealD40Tests(_MapCase, unittest.TestCase):
    THREAD_WAKES = {'enc1_4_manager': 3, 'enc3_5_manager': 3, 'enc3_6_manager': 3, 'enc4_2_manager': 3, 'enc5_1_explosions': 2, 'enc5_1_manager': 3, 'enc5_1_spawner': 3, 'enc5_1_spawner_sents': 3, 'enc6_1_ambients': 3, 'enc6_5_ambients': 4, 'enc6_6_ambients': 3, 'enc6_8_ambients': 3, 'trench_jeep_test': 3}   # PARK_THREADS: a park (aux 1) and a wake (aux 0) each count; the scripts are parked by kill_all_continuous / dialog clears and woken by their mission (F-PARK-THREADS)
    SUSPENDED = None   # 2026-10-30: the freezes were in cutscene_insertion, x70_bridge and cutscene_lose, baked scenes now (the movie holds the player)
    TITLES = [(1, 1, 210), (2, 1, 120), (3, 1, 120), (0, 1, 120)]
    DIFFICULTY_PREDS = 14
    NAME, MAP_INDEX = "d40", 9
    UNRESOLVED = [("enc2_2_cov", "squad2")]   # actor type -1 (OpenCE encounter_place_actor :3235 places nothing)
    TRACKS, AUTO, DORMANT, SPAWNS, GLOBALS, PRUNED, GATED, SILENT = 127, 16, 111, 991, 57, 8, 0, 0   # TRACKS 129 / DORMANT 113 before the d40 music wakes ran inline in the scene (F-CINE-MUSIC-WAKE); 2026-10-30: the dialogue stream is built (34 silent before); 136 / 120 / 56 before the three baked scenes
    SPAWN_ACTOR, NONSWARM, DIV = 12, 0, 0
    WINS = ("endgame_cinematics",)
    BSPS = ('d40a', 'd40b', 'd40c', 'd40d', 'd40e', 'd40f', 'd40g', 'd40h', 'd40_terrain', 'd40_space')
    STARTS = (0, 1, 2, 3, 4, 5, 6, 7)
    UNITS = {'characters\\elite\\elite special': 24, 'characters\\flood_infection\\flood_infection': 614, 'characters\\floodcarrier\\floodcarrier': 26, 'characters\\floodcombat elite\\floodcombat elite': 101, 'characters\\floodcombat_human\\floodcombat_human': 82, 'characters\\grunt\\grunt specops': 57, 'characters\\hunter\\hunter': 8, 'characters\\monitor\\monitor': 1, 'characters\\monitor\\monitor_no_light': 1, 'characters\\sentinel\\sentinel': 77}
    EXPECTED_SKIPS = {"custom_animation": 1, 
                      "object_destroy_all": 1, "object_set_ranged_attack_inhibited": 1, "object_teleport": 2, "recording_play": 2, "recording_time": 2,
                      "vehicle_hover": 1}   # 2026-10-30: the manifold detectors are damage targets (d40 DAMAGE_TARGETS: unit_get_health, can / cannot take damage) and the explosion effect_new calls compile; the trench Banshees' recording_play / recording_time compile (their paths are baked); the other drops are the baked d40 cutscenes (another lane)   # x70_finale is no skip: its call is the movie of the difficulty (CINEMATIC_SCENES)   # 2026-11-05 F-D40-BREAKABLE: breakable_surfaces_reset / _enable are explicit substitutions (convert_campaign 'optional' set: d40 runs with glass breaking OFF, the port has no break system), no longer skips: 12 -> 10 rows

    def test_the_placed_dead_flood_are_bodies(self):
        """MAP_STARTS P8b. asspain_9 / asspain_10 (mission) and nipple_flood_1a..1i (food_nipple_test) are Flood bodies placed dead (scenario flags 1), no longer "cannot be created": campaign/bodies.bin
        holds the scenario's 32 placed-dead bipeds (bsp 7 9, bsp 3 8, bsp 1 6, bsp 8 4, bsp 2 3, bsp 5 2)."""
        import collections
        import placed_bodies
        blob = self.report["files"]["bodies.bin"]
        count = int.from_bytes(blob[4:8], "little")
        rows = [placed_bodies.BODY_ROW.unpack_from(blob, 8 + 60 * k) for k in range(count)]
        self.assertEqual(32, count)
        self.assertEqual({7: 9, 3: 8, 1: 6, 8: 4, 2: 3, 5: 2}, dict(collections.Counter(r[2] for r in rows)))
        skipped = {r["op"] for r in self.report["audit"]["skipped"]}
        self.assertNotIn("object_create_containing", skipped)
        self.assertNotIn("object_create_anew_containing", skipped)

    def test_elevator_blocker_starts_placed(self):
        """Halo: DCE DEPARTURE (her ruling 2026-10-29, after a floor-fall-through boot report): elevator_blocker (object name 167, the door_blast_collision
        scenery next to d40's elevator) is OpenCE's script-created class (not placed at level load, a script's object_create makes it solid) -- enc5_3's
        object_create of it, gated on a trigger volume, did not make it solid soon enough on her route. START_PLACED_OBJECTS (campaign_maps/d40.py) writes
        objects.bin's flags bit clear for this one name only, so campaign_object_alive reads it alive from the first frame (src/campaign.c; the same
        mechanism every other named object uses, host tested generically at tests/campaign_test.c:258). d40 has no object_destroy of this name anywhere
        in its compiled scripts (checked the whole expression table): a later scripted removal cannot exist to break."""
        import struct
        blob = self.report["files"]["objects.bin"]
        count = struct.unpack_from("<I", blob, 4)[0]
        rows = {}
        for i in range(count):
            name, kind, model_tag, px, py, pz, flags = struct.unpack_from("<IIIfffI", blob, 8 + 28 * i)
            rows[name] = (kind, model_tag, flags)
        self.assertIn(167, rows)
        self.assertEqual((0, 1966, 0), rows[167])   # scenery, door_blast_collision's model tag, flags bit 0 (not automatic) clear: placed from load
        still_scripted = sum(1 for name, (kind, model_tag, flags) in rows.items() if name != 167 and flags & 1)
        self.assertGreater(still_scripted, 0)   # the override is scoped to this one name: every other script-created object is unaffected

    def test_the_reactor_explosions_name_their_effect_through_globals(self):
        """d40's run: effect_new takes a global of type effect ($explosion_large_no ...), hs_runtime evaluates it to its initialization expression since no script sets it:
        150 explosions are CAMP_EFFECT events. $current_explosion is set by enc5_1_explosions (medium, then large): since 2026-10-30 its 15 calls compile as a branch on the global's
        value over the three effects it can hold (initial, $explosion_medium_no, $explosion_large_no), 3 CAMP_EFFECT events each."""
        comp = self.report["compiler"]
        self.assertEqual(192, sum(1 for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["effect"]))   # 147 + 15 x 3; 150 before the baked bridge / lose scenes (2026-10-30): 3 are the movies'
        self.assertEqual([], [k for k in comp.skips if k["op"] == "effect_new"])

    def test_the_ending_is_two_baked_scenes(self):
        """endgame_cinematics -> cinematic_finale -> x70_finale: the call compiles to scene 0 (x70) when game_difficulty_get_real is 0, 1 or 2 and scene 1 (x70_legendary,
        happy_easter instead of launch_1 / launch_2) on Legendary; game_won follows. The baked scenes: both locked (no cinematic_skip_start), first BSP d40h (7), the
        Legendary one passes through d40_terrain (8) and both end in d40_space (9)."""
        import struct
        movies = [i for i in self.report["compiler"].code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["movie"]]
        self.assertEqual([0, 1], [i[2] for i in movies if i[2] < 2])   # scenes 2-4 (insertion, bridge, lose) since 2026-10-30
        blob = (ROOT / "assets_build/d40/campaign/cinematics.bin").read_bytes() if (ROOT / "assets_build/d40/campaign/cinematics.bin").is_file() else None
        if blob is None:
            self.skipTest("d40 cinematics not built")
        magic, version, scenes, events, size, _ = struct.unpack_from("<4s5I", blob)
        self.assertEqual((magic, version, scenes, size), (b"DCCI", 1, 5, 48))
        rows = [struct.unpack_from("<4I", blob, 24 + 16 * i) for i in range(2)]
        self.assertEqual([r[3] for r in rows], [7 | 0x100 | 0x200, 7 | 0x100 | 0x200])   # first BSP 7, CINEMATIC_SCENE_LOCKED (0x100), CINEMATIC_SCENE_NO_BSP_OBJECTS (0x200, F87)
        for first, count, ticks, _ in rows:
            bsps = {struct.unpack_from("<4I", blob, 24 + 16 * scenes + 48 * n)[2] for n in range(first, first + count) if struct.unpack_from("<4I", blob, 24 + 16 * scenes + 48 * n)[1] == 1}
            self.assertIn(9, bsps)
            self.assertGreater(ticks, 4800)   # about 167 s each


if __name__ == "__main__":
    unittest.main()


@needs("d40")
class D40Warthog(unittest.TestCase):
    """d40's escape: the Warthog is simulated (VEHICLES, SIMULATED_VEHICLES ("warthog",)), its 8 placements are in vehicles.bin and the 14 vehicle_test_seat_list tests of the
    scripts compile (units.c:1688 unit_scripting_vehicle_test_seat_list); every other vehicle class is skipped and logged (docs/archive/campaign/CAMPAIGN_RUNTIME.md "d40 Warthog")."""
    def test_module_and_build(self):
        m = campaign_maps.load("d40")
        self.assertEqual(("warthog", "banshee", "c gun turret"), m.SIMULATED_VEHICLES)   # the Banshees and gun turrets since 2026-10-29
        v = json.loads((ROOT / "assets_build/d40/vehicles.json").read_text())["model"]
        labels = {t["path"].replace("\\", "/").split("/")[-1]: [s["label"] for s in v["seats"][t["first_seat"]:t["first_seat"] + t["seat_count"]]] for t in v["types"]}
        self.assertEqual(list(m.SEAT_LABELS["warthog"]), labels["warthog"])
        types = [t["path"].replace("\\", "/").split("/")[-1] for t in v["types"]]
        self.assertEqual(8, sum(1 for p in v["placements"] if types[p["type"]] == "warthog"))
        self.assertLessEqual(len(v["placements"]), 36)   # vehicle.h VEHICLE_MAX
        self.assertLessEqual(len(types), 12)              # VEHICLE_TYPES_MAX

    def test_seat_tests_compile_and_other_classes_are_logged(self):
        report = {}
        cc.package(ROOT / "assets_build/d40", None, campaign_maps.load("d40"), dry_run=True, report=report)
        comp = report["compiler"]
        self.assertEqual(14, sum(1 for p in comp.pred if p[0] == cc.PRED["veh_seat_test"]))
        logged = [k for k in comp.skips if "does not simulate" in str(k["reason"])]
        # the trench Banshees and the gun turrets are simulated since 2026-10-29 (ai_vehicle_encounter, ai_go_to_vehicle compile); the dropships stay logged
        self.assertTrue({k["op"] for k in logged} <= {"recording_play", "recording_time", "vehicle_hover"}, {k["op"] for k in logged})
        self.assertEqual(0, sum(1 for k in logged if k["op"] == "ai_vehicle_encounter"))


class FreeActors(unittest.TestCase):
    """ai_attach_free (ai_script.c:3513: actor_create_for_unit with no encounter) on c10 (Jenkins' infection forms, the cinematic marines, the monitor) and d40 (the engine / bridge
    sentinels, the hangar and launch Flood, the monitor): each biped is a named spawn row in encounter FREE = the scenario's encounter count (no scenario reference matches it), with
    the biped's own unit (actors.c keeps it) and the call's variant; object_create(_anew)(_containing) makes it, object_teleport puts it on its flag (AI_OP_TELEPORT 28),
    object_destroy_containing deletes it (from 2026-10-30 on every map compiles the op, FREE_ACTORS only decides the actors). Only c10 and d40 set FREE_ACTORS (the a10 .. b40 packages do not move)."""
    EXPECT = {"c10": (13, 0), "d40": (35, 0)}   # free rows, compiled teleports (c10's 22 teleports were x50's, d40's 11 its insertion / bridge / lose (baked 2026-10-30): the scenes place their free bipeds now)

    def test_only_c10_and_d40(self):
        for name in campaign_maps.AVAILABLE:
            self.assertEqual(name in ("c10", "d40"), bool(getattr(campaign_maps.load(name), "FREE_ACTORS", False)), name)
        self.assertEqual(28, cc.AI_OPS["ai_teleport"])
        self.assertIn("#define CAMP_AI_OP_TELEPORT 28", (ROOT / "src/campaign.h").read_text(encoding="utf-8"))

    def test_rows_and_ops(self):
        for name, (rows, teleports) in self.EXPECT.items():
            if not (ROOT / f"assets_build/{name}/campaign/inventory.json").is_file():
                self.skipTest(f"assets_build/{name} not built")
            report = {}
            cc.package(ROOT / "assets_build" / name, None, campaign_maps.load(name), dry_run=True, report=report)
            inv = json.loads((ROOT / f"assets_build/{name}/campaign/inventory.json").read_text())
            free = [s for s in report["audit"]["spawns"] if s.get("named") and s["encounter"] == "(free)"]
            self.assertEqual(rows, len(free), name)
            comp = report["compiler"]
            self.assertEqual(teleports, sum(1 for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["ai"] and i[-1] == cc.AI_OPS["ai_teleport"]), name)
            for op in ("ai_attach_free", "ai_command_list_by_unit"):
                self.assertFalse([k for k in comp.skips if k["op"] == op], (name, op))
            p = cc.read_package(ROOT / f"assets_build/{name}/campaign/{name}.dccp")
            for s in free:
                row = p["spawns"][s["id"]]
                self.assertEqual(len(inv["encounters"]), row[1], s["named"])   # encounter FREE

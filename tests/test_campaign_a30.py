"""a30 as a campaign map (vehicles spec phases P-A2 and P-A4): its module, its tracks, its BSPs, and a dry run through the generic compiler.

The data tests need `assets_build/a30`; they skip (never pass) without it. Nothing here writes a file: every compile is an in-memory dry run.
P-A4 made the module PLAYABLE, so `build_map.py --map a30 --only campaign,campaign-runtime` writes the full package; the skip table and the
gated-wait list below are the EXPECTED sets of that package: a new skipped op, or one that stops being skipped, is a decision and edits them.
"""
import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import campaign_maps
import convert_campaign as cc

A30 = ROOT / "assets_build/a30"
SOURCE = A30 / "campaign"
needs_a30 = unittest.skipUnless((SOURCE / "inventory.json").is_file() and (SOURCE / "scripts.json").is_file() and (A30 / "tags.pak").is_file(),
                                "assets_build/a30 not built")


class ModuleTests(unittest.TestCase):
    def test_registry(self):
        self.assertEqual(("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"), campaign_maps.AVAILABLE)
        self.assertIsNone(campaign_maps.load("x99"))          # a map without a module keeps alpha_package (none of the ten since the disc 2 bring-up)
        self.assertEqual("b30", campaign_maps.load("b30").NAME)   # work item K1
        self.assertEqual("a50", campaign_maps.load("a50").NAME)   # work item J1
        self.assertIsNone(campaign_maps.load("../a10"))
        self.assertIsNone(campaign_maps.load(None))

    def test_a30_contract(self):
        m = campaign_maps.load("a30")
        self.assertEqual("a30", m.NAME)
        self.assertFalse(m.STRICT)
        self.assertTrue(m.PLAYABLE)     # P-A4: main() writes the full package
        self.assertEqual(0, m.FLAGS)    # no stage gates on BSP switches
        self.assertEqual((), tuple(m.MOVIES))
        self.assertEqual(set(), set(m.SKIPPED_STATICS))   # docs/archive/campaign/CUTSCENE_CENSUS.md C3: cutscene_bridge is a baked scene now
        scenes = campaign_maps.cinematic_scenes(m)
        self.assertEqual([("bridge", "cutscene_bridge")], [(n, s) for n, s, _ in scenes])
        self.assertEqual(0, scenes[0][2]["bsp"])                        # the cave: a30_a
        self.assertNotIn("skippable", scenes[0][2])                     # OpenCE has no cinematic_skip_start there
        self.assertIsNone(m.point_bsp("chief_basea10"))   # a10's hand-placed points are not a30's

    def test_both_modules_say_the_same_things(self):
        for name in ("NAME", "STRICT", "PLAYABLE", "FLAGS", "SKIPPED_STATICS", "SCOPE", "LIMITATIONS", "bsp_names", "threads",
                     "point_bsp", "strict_starts"):
            for m in ("a10", "a30"):
                self.assertTrue(hasattr(campaign_maps.load(m), name), (m, name))
        self.assertTrue(hasattr(campaign_maps.load("a10"), "startup_tracks"))
        self.assertTrue(hasattr(campaign_maps.load("a30"), "startup_tracks"))    # one track: the encounters OpenCE creates at map load (mission_a30 compiles from its own HSC)


@needs_a30
class RealA30Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.inv = json.loads((SOURCE / "inventory.json").read_text())
        cls.scripts = json.loads((SOURCE / "scripts.json").read_text())
        cls.module = campaign_maps.load("a30")
        cls.report = {}
        cls.before = {p.name: p.stat().st_mtime_ns for p in SOURCE.iterdir()}
        cc.package(A30, None, cls.module, dry_run=True, report=cls.report)

    def test_eighteen_automatic_entry_points(self):
        threads = self.module.threads(self.inv, self.scripts)
        self.assertEqual(18, len(threads))
        self.assertTrue(all(gate == 0 for _, gate in threads))
        names = [n for n, _ in threads]
        self.assertEqual(["mission_a30", "mission_killer"], names[-2:])   # the 2 startup scripts
        types = [s["script type"] for s in self.inv["scripts"] if s["name"] in names]
        self.assertEqual({"startup": 2, "continuous": 16}, {t: types.count(t) for t in set(types)})

    def test_two_bsps_named_from_the_scenario(self):
        pack = cc.Pack(A30)
        try:
            scn = pack.node(next(i for i, t in pack.tags.items() if t.cls == "scnr"))
            self.assertEqual(["a30_a", "a30_b"], self.module.bsp_names(pack, scn))
        finally:
            pack.stream.close()

    def test_dry_run_writes_nothing(self):
        self.assertEqual(self.before, {p.name: p.stat().st_mtime_ns for p in SOURCE.iterdir()})

    def test_dry_run_compiles_every_track(self):
        comp = self.report["compiler"]
        self.assertEqual(18, sum(1 for t in comp.tracks if t[3] in {n for n, _ in comp.threads}))
        self.assertEqual(142, len(comp.tracks))           # dc_initial_encounters + 18 automatic + 86 woken dormant scripts reached from them (save_cave_bridge since C3) + 37 conversations (one track each, ai_script.c:2794)
        self.assertEqual("dc_initial_encounters", comp.tracks[0][3])
        self.assertEqual(comp.skipped_rows(), self.report["audit"]["skipped"])
        self.assertEqual(comp.gated, self.report["audit"]["gated_waits"])
        self.assertIn("a30.dccp", self.report["files"])
        self.assertEqual([{"encounter": "the_last_stand", "squad": "wolf", "actor_type": -1}], self.report["audit"]["unresolved_spawns"])

    # (op, kind) -> skipped nodes of the a30 package after P-A4 (the audit's `skipped`, folded). Each row belongs to a later phase or a labelled departure:
    EXPECTED_SKIPS = {
        # vehicle class (spec D12): skipped until phase P-C makes it real. P-B5 made the Warthog's ops real: the 29 Warthog seat tests, the 27 volume tests over a
        # named Warthog, the Warthog riders and (zero) Warthog enterable / teleport calls. P-C2 made the Pelican real: its 12 seat tests, the 7 cargo boardings of the
        # Warthogs, 8 hovers, 7 teleports, 9 recording_time, 15 recordings, 10 enterable flags (393 -> 322 skipped nodes, 71 fewer). What stays is every dropship /
        # Banshee / lifepod op (P-C4 .. P-C5), the AI boarding and the named biped `gunner` (no unit in the port).
        # P-C3 made the 13 scripted c_dropships real: their 16 teleports, 32 hovers, 22 + 16 recordings, 23 recording_time, the 12 squad loads and the 96 unloads
        # (322 -> 117 skipped nodes, 205 fewer). What stayed of phase C: the 10 teleports and 3 recording_play_and_delete of the lifepods and the 4 Banshees (object_teleport),
        # the 4 Banshees' enterable flags, ai_go_to_vehicle / ai_going_to_vehicle, the named biped `gunner`
        # P-C4 made the 4 Banshees real: their 4 teleports and 4 enterable flags (117 -> 109 skipped nodes); their 4 pilot loads and the 6 command-list flights were never skips.
        # What stays: the 6 teleports and 3 recording_play_and_delete of the lifepods (P-C5), ai_go_to_vehicle / ai_going_to_vehicle, the named biped `gunner`
        # P-C5 made the 5 lifepod_entry real (3 lifeboats of mission_first, the 2 intro pods of cutscene_intro): their 5 teleports, 3 recording_play_and_delete and 2
        # recording_play (109 -> 112: cutscene_intro now compiles, so its still unported lines are listed one by one instead of as one skipped static). What stays of
        # phase C: the Chief's teleports in the three extractions, the named biped `gunner` and the Chief (unit_enter_vehicle), ai_go_to_vehicle / ai_going_to_vehicle.
        # Work item E (marines boarding): the 45 ai_go_to_vehicle and the 4 ai_going_to_vehicle are real (CAMP_VEH_GO_TO, CAMP_P_VEH_GOING), the named biped gunner is a spawn row
        # (object_create, unit_enter_vehicle and ai_attach compile): 84 -> 33 skipped nodes. unit_enter_vehicle keeps the Chief entering intro_pod_2.
        # CE fidelity A2: the Chief's unit_enter_vehicle (invisible "stand" seat of intro_pod_2), camera_set_first_person and recording_play of chief_intro_cam (his aim, baked into
        # vehpaths.bin) are real (CAMERA_UNITS, CAMP_VEH_FIRST_PERSON / CAMP_VEH_AIM): 11 -> 8 skipped nodes. The pilot's attach / detach and the custom animations stay (UNPORTED_STAGING).
        ("objects_detach", "action"): 1,
        # cinematic_set_near_clip_distance is real since the CE fidelity plan A5 (CAMP_CAMERA_NEAR_CLIP): 12 -> 11 skipped nodes
        # object_destroy of (list_get (ai_actors ..) 0), the 4 cont_*_kill scripts, is real since work item B (CAMP_ACTOR_DESTROY); the 4 + 4
        # activate / deactivate_team_nav_point_object (the jeep, the three foehammers) are real since work item C (CAMP_NAV_OBJECT)
        # dropship collision toggle (D3: affects the c_dropship only, no objcoll toggle yet); camera_time is real since P-C2 (the extraction cutscenes sleep on it)
        # work item F: the 11 object_set_collideable (CAMP_VEH_COLLIDEABLE), the 3 `ai` (AI_OP_ACTIVE), the 4 damage_object of con_emitter_death (CAMP_PLAYER_DAMAGE) and the 3 teleports of
        # (player1) (hs_object_teleport of NONE) are real or single-player no-ops: 33 -> 12 skipped nodes
        # cutscene and presentation scripts (D3b). setup_dead's 4 objects_attach, 4 custom_animation and 4 ai_disregard on the placed-dead bodies are baked into
        # campaign/bodies.bin (work item B, placed_bodies.py), so only cutscene_intro's/mission_a30's remain
        ("custom_animation", "action"): 3, ("objects_attach", "action"): 2,
        # skip and log by decision (D3): beam emitters never die, no alliances or attachments, tutorial_sniper help only
        # tutorial_sniper's unit_has_weapon_readied and night vision predicates are real (CAMP_P_WEAPON_READIED, CAMP_P_NIGHT_VISION): 112 -> 108
    }

    def test_skip_table_of_the_dry_run(self):
        comp = self.report["compiler"]
        totals = {}
        for k in comp.skips:
            totals[(k["op"], k["kind"])] = totals.get((k["op"], k["kind"]), 0) + 1
        self.assertEqual(self.EXPECTED_SKIPS, totals)
        self.assertEqual(6, len(comp.skips))
        # compiled for real since P-A4 (D3 "implement now"): none of these is skipped any more
        for op in ("device_group_get", "game_safe_to_save", "game_safe_to_speak", "ai_living_fraction", "game_time", "ai_maneuver_enable",
                   "ai_free_units", "ai_erase_all", "volume_teleport_players_not_inside", "begin_random", "music_a30_01", "player_count",
                   "cinematic_skip_start", "list_count"):
            self.assertNotIn(op, {k[0] for k in totals}, op)

    def test_the_implemented_ops_compile_to_their_events_and_predicates(self):
        comp = self.report["compiler"]
        tokens = {}
        names = {i: n for n, i in cc.PRED.items()}
        for op, arg, value in comp.pred:
            tokens[names[op]] = tokens.get(names[op], 0) + 1
        for name, at_least in (("group", 4), ("safe_save", 3), ("safe_speak", 5), ("living_fraction", 18), ("game_time", 9)):
            self.assertGreaterEqual(tokens.get(name, 0), at_least, name)
        ai = [row for row in comp.code if row[0] == cc.OPS["event"] and row[1] == cc.EVENT["ai"]]
        self.assertGreaterEqual(sum(1 for row in ai if row[4] == cc.AI_OPS["ai_maneuver_enable"]), 10)
        self.assertGreaterEqual(sum(1 for row in ai if row[4] == cc.AI_OPS["ai_disregard"]), 25)
        erases = [row for row in comp.code if row[0] == cc.OPS["event"] and row[1] == cc.EVENT["erase"] and row[2] < len(self.inv["encounters"])]
        self.assertGreaterEqual(len(erases), 3 * len(self.inv["encounters"]))        # ai_erase_all x3 expands over the 22 encounters
        self.assertEqual(22, len(self.inv["encounters"]))

    def test_tutorial_sniper_predicates_are_real(self):
        """unit_has_weapon_readied resolves the weapon tag path to the port's WPN_SNIPER (4); night vision is its own predicate. Neither is skipped any more,
        so the continuous tutorial_sniper script waits for the sniper instead of re-showing the help every tick."""
        comp = self.report["compiler"]
        names = {i: n for n, i in cc.PRED.items()}
        readied = [arg for op, arg, value in comp.pred if names[op] == "weapon_readied"]
        self.assertEqual([4, 4], readied)
        self.assertEqual(2, sum(1 for op, arg, value in comp.pred if names[op] == "night_vision"))
        self.assertEqual([], [k for k in comp.skips if k["op"] in ("unit_has_weapon_readied", "unit_solo_player_integrated_night_vision_is_active")])

    def test_checkpoints_compile_from_the_save_scripts(self):
        comp = self.report["compiler"]
        by_aux = {}
        for row in comp.code:
            if row[0] == cc.OPS["event"] and row[1] == cc.EVENT["checkpoint"]:
                by_aux[row[3]] = by_aux.get(row[3], 0) + 1
        # game_save 14, game_save_no_timeout 17, game_save_totally_unsafe 1. The census counts 14 + 22 + 3 = 39 call nodes: the other 7 are the five save_*
        # scripts that NOTHING wakes in the scenario (save_rubble_arrival, save_rubble_wave_1, save_river_wave_1/3/4), save_cave_bridge (woken only by the
        # cutscene_bridge: since C3 it is woken by the scene's campaign side and compiled) and the totally-unsafe save inside the static `cinematic_skip_start` (the approximated-true predicate, D3b)
        # work item F: mission_a30's `(if (cinematic_skip_start) (cutscene_intro))` is the real static script now, so its game_save_totally_unsafe is compiled; cutscene census piece C1 adds the
        # three extraction bodies (one totally unsafe save each) and C3 save_cave_bridge: 2 + 3 + 1 = 6
        self.assertEqual({0: 14, 1: 17, 2: 6}, by_aux)
        compiled = {t[3] for t in comp.tracks}
        for orphan in ("save_rubble_arrival", "save_rubble_wave_1", "save_river_wave_1", "save_river_wave_3", "save_river_wave_4"):
            self.assertNotIn(orphan, compiled, orphan)

    def nav_events(self):
        """(track, CAMP_NAV_ON/OFF, reference, hudg arrow, z) of every nav event of the dry run; the reference names a flag or an object."""
        comp = self.report["compiler"]
        flags = [f["name"] for f in self.inv["cutscene flags"]]
        objects = [o["name"] for o in self.inv["object names"]]
        rows = []
        for start, count, _, name in comp.tracks:
            for row in comp.code[start:start + count]:
                if row[0] == cc.OPS["event"] and row[1] in (cc.EVENT["nav_on"], cc.EVENT["nav_off"]):
                    ref = ("object", objects[row[2] & ~cc.NAV_OBJECT]) if row[2] & cc.NAV_OBJECT else ("flag", flags[row[2]])
                    rows.append((name, "on" if row[1] == cc.EVENT["nav_on"] else "off", ref, row[3], row[4]))
        return rows

    def test_object_nav_points_are_real_work_item_c(self):
        """activate / deactivate_team_nav_point_object (hs.c:14815 -> hud_nav_points.c:506, :565): the jeep of objective_cave and the three foehammers of the
        extractions, team 1 (the player's, players.c:1264), the hudg arrow 1 and the script's z offset; each activation is undone by its own deactivation."""
        rows = [r for r in self.nav_events() if r[2][0] == "object"]
        self.assertEqual({("objective_cave", "on", ("object", "jeep"), 1, 0.5), ("objective_cave", "off", ("object", "jeep"), 0, 0.0),
                          ("mission_extraction_cliff", "on", ("object", "foehammer_cliff"), 1, 1.0), ("mission_extraction_cliff", "off", ("object", "foehammer_cliff"), 0, 0.0),
                          ("mission_extraction_rubble", "on", ("object", "foehammer_rubble"), 1, 1.0), ("mission_extraction_rubble", "off", ("object", "foehammer_rubble"), 0, 0.0),
                          ("mission_extraction_river", "on", ("object", "foehammer_river"), 1, 1.0), ("mission_extraction_river", "off", ("object", "foehammer_river"), 0, 0.0)},
                         set(rows))
        self.assertEqual(8, len(rows))
        vehicles = {o["name"] for o in self.inv["object names"] if o["object type"] == "vehicle"}
        self.assertTrue(all(r[2][1] in vehicles for r in rows))                      # all four are scenario vehicles (the level reads them from the vehicle table)
        package = self.package_of_the_dry_run()
        self.assertEqual(8, sum(1 for t in package["instructions"] if t[0] == cc.OPS["event"] and t[1] in (cc.EVENT["nav_on"], cc.EVENT["nav_off"]) and t[2] & cc.NAV_OBJECT))

    def test_flag_nav_points_of_the_extraction_choice_are_compiled(self):
        """The cliff / river / rubble / cave nav flags (the waypoints of the three extraction choices and the cave): switched on by mission_obj and
        objective_cave, switched off by the abandon scripts and when a choice is made."""
        flag_rows = [r for r in self.nav_events() if r[2][0] == "flag"]
        on = {(r[0], r[2][1]) for r in flag_rows if r[1] == "on"}
        off = {(r[0], r[2][1]) for r in flag_rows if r[1] == "off"}
        for flag in ("cliff_nav_flag", "river_nav_flag", "rubble_nav_flag"):
            self.assertIn(("mission_obj", flag), on)
            self.assertTrue({(s, flag) for s in ("mission_rubble", "mission_river", "obj_cliff_abandon", "obj_rubble_abandon", "obj_river_abandon")} <= off, flag)
        self.assertEqual({("objective_cave", "cave_nav_flag")}, {r for r in on if r[1] == "cave_nav_flag"})
        self.assertIn(("objective_cave", "cave_nav_flag"), off)
        self.assertTrue(all(r[3] == 1 for r in flag_rows if r[1] == "on"))          # hudg arrow 1 (default_red), the same in a30's tags.pak

    def package_of_the_dry_run(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "a30.dccp"
            path.write_bytes(self.report["files"]["a30.dccp"])
            return cc.read_package(path)

    def test_spawns_stream_in_both_bsps(self):
        """229 squad rows across the two BSPs (92 in a30_a, 137 in a30_b: river_wave/wave_1_elite_2 places 2 actors on impossible at its 1 location, encounters.c:2205, so the
        location is used twice), the named biped gunner (work item E, a30_a: one more row of first_marine/left_back, last in the table), and the 6 locations of the one
        unresolved squad: 236. OPENCE_ZERO_COUNT: the 22 units that the compiler used to add for the squads with counts 0/0 (OpenCE places none,
        encounters.c:2158) are gone: wave_2_grunt 5, the 2 cave bridge jackal squads 10, river wounded_marine 1, the 6 final_banshee pilots."""
        package = self.package_of_the_dry_run()
        self.assertEqual(230, len(package["spawns"]))
        self.assertEqual({0: 93, 1: 137}, {b: sum(1 for s in package["spawns"] if s[6] == b) for b in (0, 1)})
        self.assertLessEqual(len(package["spawns"]), 768)                            # CAMPAIGN_MAX_SPAWNS
        self.assertEqual(236, len(package["spawns"]) + 6)
        self.assertEqual((cc.VERSION, 0), (package["version"], package["flags"]))

    def test_a_squad_with_counts_zero_places_nothing_as_in_opence(self):
        """OpenCE encounters.c:2158 encounter_create places min_count (Easy, Normal) or max_count (Impossible) actors per squad: none for 0/0. The compiler used to place len(locations) for
        such a squad (OPENCE_ZERO_COUNT is the a30 switch). mission_first wave 2 was 11 units for the 8 seats of its dropship: the 3 in the air kept ai_living_count above 3 and the Pelican
        never came (tests/test_a30_full_route.py)."""
        self.assertTrue(self.module.OPENCE_ZERO_COUNT)
        package = self.package_of_the_dry_run()
        placed = {(s[1], s[2]) for s in package["spawns"] if not (s[-1] >> 8) & 1023}   # (encounter, squad) of every ordinary spawn row
        zero = {(ei, si) for ei, e in enumerate(self.inv["encounters"]) for si, q in enumerate(e["squads"])
                if q["starting locations"] and q["normal diff count"] <= 0 and q["insane diff count"] <= 0}
        self.assertTrue(zero)                                        # wave_2_grunt among them
        self.assertEqual(set(), zero & placed)
        wave = next(i for i, e in enumerate(self.inv["encounters"]) if e["name"] == "first_wave")
        grunt = next(i for i, q in enumerate(self.inv["encounters"][wave]["squads"]) if q["name"] == "wave_2_grunt")
        self.assertIn((wave, grunt), zero)
        # the dropship rows: the second wave of first_wave rides fort_cship with its OpenCE units, not 11
        rows = [r for r in self.report["audit"]["dropship_squads"] if r["encounter"] == "first_wave" and r["dropship"] == "fort_cship"]
        self.assertEqual([6, 7], sorted(r["units"] for r in rows))
        self.assertTrue(all(r["units"] <= 8 for r in self.report["audit"]["dropship_squads"] if r["encounter"] == "first_wave"))   # every wave fits its 8 seats

    def test_the_old_compiler_rule_stays_for_the_other_maps(self):
        """a10 is byte identical and a50 is untouched: only a30 sets the switch."""
        self.assertFalse(getattr(campaign_maps.load("a10"), "OPENCE_ZERO_COUNT", False))
        self.assertFalse(getattr(campaign_maps.load("a50"), "OPENCE_ZERO_COUNT", False))

    def test_every_spawn_model_is_in_models_pak(self):
        models = json.loads((A30 / "models.json").read_text())
        have = {int(m["tag"]) for m in models}
        missing = sorted({s[4] for s in self.package_of_the_dry_run()["spawns"]} - have)
        self.assertEqual([], missing, "an actor model of a30 is not in models.pak: rebuild with build_map.py --map a30 --only models")

    def test_gated_waits_of_the_dry_run(self):
        comp = self.report["compiler"]
        # P-B5 made objective_cave's vehicle_test_seat_list wait a real predicate; work item E made the last four, the (= 0 (ai_going_to_vehicle ...)) waits of mission_first / _cliff /
        # _rubble / _river, real too: no wait of a30 is made only of skipped predicates any more
        self.assertEqual(0, len(comp.gated))
        # P-A1 found that device_group_get in a value position with no timeout (mission_cave) is the one wait that would deadlock; since P-A4 it is real
        self.assertEqual([], [g["script"] for g in comp.gated if g["deadlock_risk"]])
        self.assertEqual(0, sum(g["passes"] for g in comp.gated))
        self.assertEqual(set(), {p for g in comp.gated for p in g["predicates"]})

    def test_the_boarding_waits_are_real_and_keep_the_own_timeouts_of_the_scripts(self):
        """The four Pelican boarding waits: the scripts give them NO timeout (a sleep_until period only: 45 ticks in mission_first, 15 in the other three), and the compiler keeps exactly
        that. What keeps them from a deadlock is the runtime, not a timeout invented here: a walk ends when the unit is stuck for 8 windows of 150 ticks, has no floor for 50 steps, or
        after VEHICLE_BOARD_MAX_TICKS (src/vehicle.h, tests/vehicle_test.c test_boarding), and a unit that is not resident is pinned resident until then."""
        comp = self.report["compiler"]
        names = {i: n for n, i in cc.PRED.items()}
        found = {}
        for start, count, _, name in comp.tracks:
            for row in comp.code[start:start + count]:
                if row[0] != cc.OPS["wait"]: continue
                preds = comp.pred[row[1]:row[1] + row[2]]
                if any(names[p[0]] == "veh_going" for p in preds):
                    found[name] = (row[3], row[4], [names[p[0]] for p in preds])
        self.assertEqual({"mission_first", "mission_cliff", "mission_rubble", "mission_river"}, set(found))
        for script, (period, timeout, tokens) in found.items():
            self.assertEqual(-1.0, timeout, script)                                    # the script's own: none
            self.assertEqual(45 if script == "mission_first" else 15, period, script)
            self.assertEqual(["const", "veh_going", "="], tokens, script)           # (= 0 (ai_going_to_vehicle @pelican))
        self.assertEqual(4, sum(1 for op, arg, v in comp.pred if names[op] == "veh_going"))

    def test_marines_board_the_pelicans_and_the_warthogs(self):
        """ai_go_to_vehicle compiles to CAMP_VEH_GO_TO with the seat mask of the text of the script: 25 on the four Pelicans (rider / riderlb / riderrb / riderlm / riderrm), 20 on the three
        Warthogs (gunner / passenger). The gunner biped is a spawn row of first_marine/left_back that mission_first creates and seats."""
        comp = self.report["compiler"]
        by_object = {}
        names = {i: o["name"] for i, o in enumerate(self.inv["object names"])}
        masks = {}
        for row in comp.code:
            if row[0] == cc.OPS["event"] and row[1] == cc.EVENT["vehicle"] and row[3] & 255 == 15:
                vehicle = names[row[3] >> 8]
                by_object[vehicle] = by_object.get(vehicle, 0) + 1
                masks.setdefault(vehicle, set()).add(int(row[4]))
        pelicans = {n for n in by_object if n.startswith("foehammer_")}
        warthogs = {n for n in by_object if n.startswith("jeep")}
        self.assertEqual(45, sum(by_object.values()))
        self.assertEqual(25, sum(by_object[n] for n in pelicans))
        self.assertEqual(20, sum(by_object[n] for n in warthogs))
        self.assertEqual({"foehammer_first", "foehammer_cliff", "foehammer_rubble", "foehammer_river"}, pelicans)
        self.assertEqual({"jeep", "jeep2", "jeep3"}, warthogs)
        labels = self.module.SEAT_LABELS
        def mask(kind, text): return sum(1 << n for n, label in enumerate(labels[kind]) if text in label.lower())
        self.assertEqual({mask("warthog", "gunner"), mask("warthog", "passenger")}, set.union(*(masks[n] for n in warthogs)))
        self.assertEqual({mask("pelican", t) for t in ("rider", "riderlb", "riderrb", "riderlm", "riderrm")}, set.union(*(masks[n] for n in pelicans)))
        self.assertEqual({1 << 2, 1 << 1}, {mask("warthog", "gunner"), mask("warthog", "passenger")})   # W-driver, W-passenger, W-gunner
        self.assertTrue(all(m < 65536 for v in masks.values() for m in v))
        package = self.package_of_the_dry_run()
        gunner = next(i for i, o in enumerate(self.inv["object names"]) if o["name"] == "gunner")
        named = [s for s in package["spawns"] if (s[-1] >> 8) & 1023]   # bits 8..17 (bits 18-19 are the marine leader)
        self.assertEqual(1, len(named))
        spawn = named[0]
        self.assertEqual(((gunner + 1) << 8, 0, 1), (spawn[-1], spawn[1], spawn[2]))   # flags: the object name + 1; encounter first_marine (0), squad left_back (1)
        self.assertEqual(229, package["spawns"].index(spawn))                          # after every encounter row
        self.assertEqual(1, spawn[7])                                                  # a marine
        audit_rows = [r for r in self.report["audit"]["spawns"] if r.get("named")]
        self.assertEqual(["gunner"], [r["named"] for r in audit_rows])
        events = [row for row in comp.code if row[0] == cc.OPS["event"]]
        ref = cc.CAMP_AI_NAMED | gunner
        self.assertEqual(1, sum(1 for r in events if r[1] == cc.EVENT["spawn"] and r[2] == ref))             # object_create @gunner
        self.assertEqual(1, sum(1 for r in events if r[1] == cc.EVENT["vehicle"] and r[3] & 255 == 3 and r[2] == ref))   # unit_enter_vehicle @gunner @jeep "w-gunner"

    def test_begin_random_sites(self):
        comp = self.report["compiler"]
        self.assertEqual([], [a for a in comp.audit if a["operation"] == "begin_random"])
        self.assertEqual(12, comp.random_sites)           # #359: every a30 site (8 children each, mission_first_wave_1..6 among them) picks as OpenCE, none runs in order
        self.assertEqual(12 * 9, sum(1 for r in comp.code if r[0] == cc.OPS["switch"]))   # n + 1 entries a site

    def test_the_capacity_phase_p_a3_lifted_and_the_audio_of_p_a4(self):
        comp = self.report["compiler"]
        self.assertEqual(0, comp.track_overflow)
        self.assertEqual((142, 123), (len(comp.tracks), len(comp.dormant_names)))   # 1 startup track + 18 entry points + 86 woken dormant scripts + 37 conversations, 192 fit
        self.assertLessEqual(len(comp.tracks), cc.MAX_TRACKS)
        self.assertNotIn("wake_slots_past_the_table", self.report["audit"])
        # the audio manifest is a30's own since P-A4 (halotags.audio_dir): real sound lengths, not the fake 30 ticks of a dry run without one
        self.assertNotIsInstance(comp.sound_durations, cc.DryRunDurations)
        self.assertGreater(len(comp.sound_durations), 100)
        self.assertEqual("a30", json.loads((A30 / "audio/audio_manifest.json").read_text())["map"])

    def test_every_wake_names_a_dormant_track_and_every_dormant_track_is_woken(self):
        comp = self.report["compiler"]
        wakes = [row for row in comp.code if row[0] == cc.OPS["event"] and row[1] == cc.EVENT["wake"]]
        dormant = {i for i, t in enumerate(comp.tracks) if t[2] & cc.TRACK_DORMANT}
        self.assertEqual(123, len(dormant))
        self.assertTrue(all(row[2] in dormant for row in wakes))                   # patched, in range, never an automatic entry point
        self.assertEqual(dormant, {row[2] for row in wakes})                       # a dormant track nobody wakes would waste a slot
        self.assertTrue(all(t[2] == 0 for i, t in enumerate(comp.tracks) if i not in dormant))
        self.assertEqual(19, len(comp.tracks) - len(dormant))                       # 18 entry points + the startup track dc_initial_encounters

    def test_the_conversation_table_reaches_index_58(self):
        comp = self.report["compiler"]
        indices = {row[2] for row in comp.code if row[0] == cc.OPS["event"] and row[1] == cc.EVENT["conversation"]}
        self.assertEqual(58, max(indices))                                         # P-A1: indices up to 58 (47 unused)
        self.assertEqual([], [k for k in comp.skips if k["op"] == "ai_conversation"])

    # ---- P-A5: dropship waves. P-C3: the squads of the 12 loaded dropships ride them (seats by mask, unload by mask); the audit lists them. The interim landing (Decision 3, off)
    # is superseded: with the c_dropship simulated no landing order is compiled even when the flag is on ----
    def ai_land_events(self, comp):
        return [row for row in comp.code if row[0] == cc.OPS["event"] and row[1] == cc.EVENT["ai"] and row[4] == cc.AI_OPS["ai_land"]]

    def test_dropship_squads_ride_their_ship_in_the_package(self):
        audit = self.report["audit"]
        rows = audit["dropship_squads"]
        self.assertFalse(getattr(self.module, "DROPSHIP_INTERIM", True))              # off until the user says yes
        self.assertEqual(12, len(rows))                                               # 12 loads (the earlier "16" was never verified); 12 x 8 seats = the 96 skipped unloads
        self.assertEqual(96, sum(r["unloads"] for r in rows))
        self.assertEqual({8}, {r["unloads"] for r in rows})
        self.assertTrue(all(r["dropship"].endswith("_cship") and r["landing_flag"] == r["dropship"] + "_flag" for r in rows))
        self.assertTrue(all(r["units"] >= 6 and r["seat"] == "passenger" for r in rows))   # wave 2 of first_wave is 6 units since OPENCE_ZERO_COUNT (it was 11 for the 8 seats)
        self.assertEqual(95, sum(r["units"] for r in rows))
        self.assertTrue(all("rides the c_dropship" in r["behaviour"] for r in rows))
        self.assertEqual({"first_wave": 6, "rubble_wave": 4, "river_wave": 1, "lz_search": 1}, {e: sum(1 for r in rows if r["encounter"] == e) for e in {r["encounter"] for r in rows}})
        self.assertEqual([], self.ai_land_events(self.report["compiler"]))              # no landing order is compiled
        self.assertEqual(0, sum(1 for k in self.report["compiler"].skips if k["op"] in ("vehicle_unload", "vehicle_load_magic")))
        events = [row for row in self.report["compiler"].code if row[0] == cc.OPS["event"] and row[1] == cc.EVENT["vehicle"]]
        squads = [row for row in events if row[3] & 255 == 12]
        unloads = [row for row in events if row[3] & 255 == 13]
        self.assertEqual((16, 96), (len(squads), len(unloads)))                       # 12 dropship squads + the 4 Banshee pilots (P-C4, mask 1 = the one driver seat)
        self.assertEqual([1, 1, 1, 1], sorted(int(row[4]) for row in squads if int(row[4]) == 1))
        squads = [row for row in squads if int(row[4]) != 1]
        self.assertEqual(12, len(squads))
        passenger = sum(1 << n for n, label in enumerate(self.module.SEAT_LABELS["c_dropship"]) if "passenger" in label.lower())
        self.assertEqual(0b0000000111111110, passenger)                               # the 8 CD-passenger seats are seats 1..8 of the c_dropship
        self.assertEqual({passenger}, {int(row[4]) for row in squads})                  # "passenger" matches those eight and nothing else
        self.assertEqual({1 << n for n in range(1, 9)}, {int(row[4]) for row in unloads})   # one seat per unload, each of the 8 seats
        tracks = {t[3] for t in self.report["compiler"].tracks}
        self.assertTrue(all(r["script"] in tracks for r in rows))

    def test_the_seat_labels_of_the_module_are_the_ones_of_vehicles_bin(self):
        report = json.loads((A30 / "vehicles.json").read_text())["report"]["types"]
        by_type = {t["path"].split("\\")[-1]: t for t in report}
        built = json.loads((A30 / "vehicles.json").read_text())["model"]
        for name, labels in self.module.SEAT_LABELS.items():
            index = next(i for i, t in enumerate(report) if t["path"].split("\\")[-1] == name)
            first, count = built["types"][index]["first_seat"], built["types"][index]["seat_count"]
            self.assertEqual(list(labels), [s["label"] for s in built["seats"][first:first + count]], name)
        self.assertEqual(14, len(by_type["c_dropship"]["enterable"]) + len(by_type["c_dropship"]["not_enterable"]))

    def test_dropship_interim_is_superseded_by_the_real_ship_and_is_off_again_after(self):
        self.assertFalse(getattr(self.module, "DROPSHIP_INTERIM", False))
        report = {}
        self.module.DROPSHIP_INTERIM = True
        try:
            cc.package(A30, None, self.module, dry_run=True, report=report)
        finally:
            self.module.DROPSHIP_INTERIM = False                                      # the module is shared by every test: always back to the default
        comp = report["compiler"]
        rows = report["audit"]["dropship_squads"]
        self.assertEqual([], self.ai_land_events(comp))                               # P-C3: the squad rides the ship, no landing order even with the flag on
        self.assertTrue(all("rides the c_dropship" in r["behaviour"] for r in rows))
        self.assertEqual(6, len(comp.skips))
        self.assertEqual(self.report["counts"][3], report["counts"][3])               # the spawn table is untouched
        self.assertEqual(self.report["files"]["a30.dccp"], report["files"]["a30.dccp"])   # and so is every byte of the package
        # off again: the default compile is byte-identical to the one this class started from
        again = {}
        cc.package(A30, None, self.module, dry_run=True, report=again)
        self.assertEqual(self.report["files"]["a30.dccp"], again["files"]["a30.dccp"])

    def test_the_chief_of_cutscene_intro_is_a_first_person_camera(self):
        """CE fidelity A2: unit_enter_vehicle @chief @intro_pod_2 "stand" (an invisible seat), camera_set_first_person @chief, recording_play @chief 60."""
        comp = self.report["compiler"]
        events = [r for r in comp.code if r[0] == cc.OPS["event"] and r[1] == cc.EVENT["vehicle"]]
        names = {row["name"]: i for i, row in enumerate(self.inv["object names"])}
        pod = names["intro_pod_2"]
        fp = [r for r in events if r[3] & 255 == cc.VEH_OPS["first_person"]]
        aim = [r for r in events if r[3] & 255 == cc.VEH_OPS["aim"]]
        self.assertEqual([(1, pod)], [(r[2], r[3] >> 8) for r in fp])     # seat 1 of lifepod_entry = "stand"
        self.assertEqual([(60, pod)], [(r[2], r[3] >> 8) for r in aim])   # chief_intro_cam
        self.assertEqual([{"unit": "chief", "vehicle": "intro_pod_2", "name_index": pod, "recording": 60}], self.report["audit"]["aim_tracks"])
        self.assertLess(comp.code.index(fp[0]), comp.code.index(aim[0]))   # the script order: camera first, then the recording in the same tick
        for k in comp.skips:
            self.assertNotIn("of a vehicle the runtime does not simulate", k["reason"])   # the old, wrong label of the Chief's biped recording
        reasons = {k["op"]: k["reason"] for k in comp.skips if k["script"] == "mission_a30"}
        self.assertIn("x30 cinematic", reasons["custom_animation"])
        self.assertIn("pilot_intro", reasons["objects_attach"])

    def test_the_camera_seat_is_invisible_in_the_tag(self):
        """CAMERA_SEATS must name seats with _unit_seat_invisible_bit (unit_definitions.h :53): OpenCE never draws a unit there."""
        vj = json.loads((A30 / "vehicles.json").read_text())["model"]
        for vtype, label in self.module.CAMERA_SEATS:
            t = next(t for t in vj["types"] if t["path"].replace("\\", "/").split("/")[-1] == vtype)
            seats = vj["seats"][t["first_seat"]:t["first_seat"] + t["seat_count"]]
            self.assertEqual([s["label"] for s in seats], list(self.module.SEAT_LABELS[vtype]))
            seat = next(s for s in seats if s["label"].lower() == label)
            self.assertTrue(seat["flags"] & 1, (vtype, label))
            self.assertFalse(seat["flags"] & (1 << 7), (vtype, label))       # no first person camera flag: the camera marker and the aim, not "primary trigger"
            self.assertTrue(seat["camera_marker"])


if __name__ == "__main__":
    unittest.main()

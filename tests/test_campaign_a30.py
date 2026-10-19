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
        self.assertEqual(("a10", "a30"), campaign_maps.AVAILABLE)
        self.assertIsNone(campaign_maps.load("a50"))          # an Alpha map without a module keeps alpha_package
        self.assertIsNone(campaign_maps.load("../a10"))
        self.assertIsNone(campaign_maps.load(None))

    def test_a30_contract(self):
        m = campaign_maps.load("a30")
        self.assertEqual("a30", m.NAME)
        self.assertFalse(m.STRICT)
        self.assertTrue(m.PLAYABLE)     # P-A4: main() writes the full package
        self.assertEqual(0, m.FLAGS)    # no stage gates on BSP switches
        self.assertEqual((), tuple(m.MOVIES))
        self.assertEqual({"cutscene_bridge"}, set(m.SKIPPED_STATICS))   # P-C5 (F3): cutscene_intro plays
        self.assertIsNone(m.point_bsp("chief_basea10"))   # a10's hand-placed points are not a30's

    def test_both_modules_say_the_same_things(self):
        for name in ("NAME", "STRICT", "PLAYABLE", "FLAGS", "MOVIES", "SKIPPED_STATICS", "SCOPE", "LIMITATIONS", "bsp_names", "threads",
                     "point_bsp", "strict_starts"):
            for m in ("a10", "a30"):
                self.assertTrue(hasattr(campaign_maps.load(m), name), (m, name))
        self.assertTrue(hasattr(campaign_maps.load("a10"), "startup_tracks"))
        self.assertFalse(hasattr(campaign_maps.load("a30"), "startup_tracks"))   # a30's mission_a30 compiles from its own HSC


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
        self.assertEqual(103, len(comp.tracks))           # 18 automatic + 85 woken dormant scripts reached from them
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
        ("ai_go_to_vehicle", "action"): 45, ("unit_enter_vehicle", "action"): 2,
        ("object_teleport", "action"): 3,
        ("recording_play", "action"): 1,   # the Chief's chief_intro_cam (a biped recording)
        ("objects_detach", "action"): 1, ("camera_set_first_person", "action"): 1, ("cinematic_set_near_clip_distance", "action"): 1,
        ("ai_going_to_vehicle", "predicate"): 4, ("activate_team_nav_point_object", "action"): 4,
        ("deactivate_team_nav_point_object", "action"): 4, ("object_destroy", "action"): 4,
        # dropship collision toggle (D3: affects the c_dropship only, no objcoll toggle yet); camera_time is real since P-C2 (the extraction cutscenes sleep on it)
        ("object_set_collideable", "action"): 11,
        # cutscene and presentation scripts (D3b); `ai_disregard` is the four setup_dead cutscene objects, which are object names, not ai references
        ("custom_animation", "action"): 7, ("objects_attach", "action"): 6, ("ai", "action"): 3, ("ai_disregard", "action"): 4,
        ("cutscene_bridge", "action"): 1,
        # skip and log by decision (D3): beam emitters never die, no alliances or attachments, tutorial_sniper help only
        ("damage_object", "action"): 4, ("ai_allegiance", "action"): 1, ("ai_attach", "action"): 1,
        # tutorial_sniper's unit_has_weapon_readied and night vision predicates are real (CAMP_P_WEAPON_READIED, CAMP_P_NIGHT_VISION): 112 -> 108
    }

    def test_skip_table_of_the_dry_run(self):
        comp = self.report["compiler"]
        totals = {}
        for k in comp.skips:
            totals[(k["op"], k["kind"])] = totals.get((k["op"], k["kind"]), 0) + 1
        self.assertEqual(self.EXPECTED_SKIPS, totals)
        self.assertEqual(108, len(comp.skips))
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
        # skipped cutscene_bridge) and the totally-unsafe save inside the static `cinematic_skip_start` (the approximated-true predicate, D3b)
        self.assertEqual({0: 14, 1: 17, 2: 1}, by_aux)
        compiled = {t[3] for t in comp.tracks}
        for orphan in ("save_rubble_arrival", "save_rubble_wave_1", "save_river_wave_1", "save_river_wave_3", "save_river_wave_4", "save_cave_bridge"):
            self.assertNotIn(orphan, compiled, orphan)

    def package_of_the_dry_run(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "a30.dccp"
            path.write_bytes(self.report["files"]["a30.dccp"])
            return cc.read_package(path)

    def test_spawns_stream_in_both_bsps(self):
        """250 placed units across the two BSPs (107 in a30_a, 143 in a30_b) plus the 6 locations of the one unresolved squad: 256 precomputed."""
        package = self.package_of_the_dry_run()
        self.assertEqual(250, len(package["spawns"]))
        self.assertEqual({0: 107, 1: 143}, {b: sum(1 for s in package["spawns"] if s[6] == b) for b in (0, 1)})
        self.assertLessEqual(len(package["spawns"]), 512)                            # CAMPAIGN_MAX_SPAWNS
        self.assertEqual(256, len(package["spawns"]) + 6)
        self.assertEqual((cc.VERSION, 0), (package["version"], package["flags"]))

    def test_every_spawn_model_is_in_models_pak(self):
        models = json.loads((A30 / "models.json").read_text())
        have = {int(m["tag"]) for m in models}
        missing = sorted({s[4] for s in self.package_of_the_dry_run()["spawns"]} - have)
        self.assertEqual([], missing, "an actor model of a30 is not in models.pak: rebuild with build_map.py --map a30 --only models")

    def test_gated_waits_of_the_dry_run(self):
        comp = self.report["compiler"]
        self.assertEqual(4, len(comp.gated))   # P-B5: objective_cave's vehicle_test_seat_list wait is a real predicate now
        # P-A1 found that device_group_get in a value position with no timeout (mission_cave) is the one wait that would deadlock; since P-A4 it is real
        self.assertEqual([], [g["script"] for g in comp.gated if g["deadlock_risk"]])
        self.assertEqual(4, sum(g["passes"] for g in comp.gated))
        self.assertEqual({"ai_going_to_vehicle"},
                         {p for g in comp.gated for p in g["predicates"]})

    def test_begin_random_sites(self):
        comp = self.report["compiler"]
        fallbacks = [a for a in comp.audit if a["operation"] == "begin_random"]
        self.assertEqual(12, len(fallbacks))              # every a30 site has 8 children: run in order, logged
        self.assertTrue(all("in order" in a["adaptation"] for a in fallbacks))
        self.assertEqual(0, comp.random_sites)

    def test_the_capacity_phase_p_a3_lifted_and_the_audio_of_p_a4(self):
        comp = self.report["compiler"]
        self.assertEqual(0, comp.track_overflow)
        self.assertEqual((103, 85), (len(comp.tracks), len(comp.dormant_names)))   # 18 entry points + 85 woken dormant scripts, 160 fit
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
        self.assertEqual(85, len(dormant))
        self.assertTrue(all(row[2] in dormant for row in wakes))                   # patched, in range, never an automatic entry point
        self.assertEqual(dormant, {row[2] for row in wakes})                       # a dormant track nobody wakes would waste a slot
        self.assertTrue(all(t[2] == 0 for i, t in enumerate(comp.tracks) if i not in dormant))
        self.assertEqual(18, len(comp.tracks) - len(dormant))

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
        self.assertTrue(all(r["units"] >= 7 and r["seat"] == "passenger" for r in rows))
        self.assertEqual(100, sum(r["units"] for r in rows))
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
        self.assertEqual(108, len(comp.skips))
        self.assertEqual(self.report["counts"][3], report["counts"][3])               # the spawn table is untouched
        self.assertEqual(self.report["files"]["a30.dccp"], report["files"]["a30.dccp"])   # and so is every byte of the package
        # off again: the default compile is byte-identical to the one this class started from
        again = {}
        cc.package(A30, None, self.module, dry_run=True, report=again)
        self.assertEqual(self.report["files"]["a30.dccp"], again["files"]["a30.dccp"])


if __name__ == "__main__":
    unittest.main()

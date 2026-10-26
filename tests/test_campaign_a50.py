"""a50 (Truth and Reconciliation) as a campaign map, work item J1 (bring-up): its module, the global pruning, the switch_bsp op, and a dry run through the generic compiler.

The data tests need `assets_build/a50`; they skip (never pass) without it. Nothing here writes a file: every compile is an in-memory dry run.
The skip table and the gated-wait list are the EXPECTED sets of the bring-up package: a new skipped op, or one that stops being skipped, is a decision and edits them.
"""
import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import campaign_maps
import convert_campaign as cc

A50 = ROOT / "assets_build/a50"
SOURCE = A50 / "campaign"
needs_a50 = unittest.skipUnless((SOURCE / "inventory.json").is_file() and (SOURCE / "scripts.json").is_file() and (A50 / "tags.pak").is_file(), "assets_build/a50 not built")


class ModuleTests(unittest.TestCase):
    def test_a50_contract(self):
        m = campaign_maps.load("a50")
        self.assertEqual("a50", m.NAME)
        self.assertTrue(m.PLAYABLE)
        self.assertFalse(m.STRICT)
        self.assertEqual(0, m.FLAGS)
        self.assertTrue(m.PRUNE_UNUSED_GLOBALS)
        self.assertEqual({"cutscene_rescue", "cutscene_extraction"}, set(m.SKIPPED_STATICS))
        self.assertEqual(("pelican", "c_dropship", "c gun turret"), tuple(m.SIMULATED_VEHICLES))   # J2b: the gun turret is a fixed vehicle (gunner seat only); the Wraith has no placement and no script op
        self.assertEqual(("insertion_pelican", "c_dropship_a", "hangar_dropship_b"), tuple(m.VEHICLE_PATH_OBJECTS))
        self.assertIsNone(m.point_bsp("anything"))
        for name in ("NAME", "STRICT", "PLAYABLE", "FLAGS", "MOVIES", "SKIPPED_STATICS", "SCOPE", "LIMITATIONS", "bsp_names", "threads", "point_bsp", "strict_starts", "startup_tracks"):
            self.assertTrue(hasattr(m, name), name)

    def test_player_aux_matches_the_header_enum(self):
        """MAP_STARTS P7 / P8: PLAYER_AUX (the converter) and CAMP_PLAYER_* (src/campaign.h) number the player events the same."""
        import re
        text = (ROOT / "src/campaign.h").read_text(encoding="utf-8")
        body = re.sub(r"/\*.*?\*/", "", re.search(r"enum \{ (CAMP_PLAYER_INPUT.*?)\};", text, re.S).group(1), flags=re.S)
        names = [n.strip() for n in body.split(",")]
        header = {n[len("CAMP_PLAYER_"):].lower(): i for i, n in enumerate(n for n in names if n)}
        self.assertEqual(header, cc.PLAYER_AUX)

    def test_only_a50_prunes_globals(self):
        self.assertFalse(getattr(campaign_maps.load("a10"), "PRUNE_UNUSED_GLOBALS", False))   # a10's package stays byte-identical (test_campaign_split)
        self.assertFalse(getattr(campaign_maps.load("a30"), "PRUNE_UNUSED_GLOBALS", False))

    def test_the_chain_table_names_the_module_objects(self):
        import recorded_paths as rp
        objects = {key.split("#")[0] for key in rp.A50_PLANE_CHAINS}
        self.assertEqual(objects, set(campaign_maps.load("a50").VEHICLE_PATH_OBJECTS))
        recordings = [index for _, _, steps in rp.A50_PLANE_CHAINS.values() for index, _ in steps]
        self.assertEqual(len(recordings), len(set(recordings)), "a (object, recording) pair names one path: a recording index repeats")


@needs_a50
class RealA50Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.inv = json.loads((SOURCE / "inventory.json").read_text())
        cls.scripts = json.loads((SOURCE / "scripts.json").read_text())
        cls.module = campaign_maps.load("a50")
        cls.report = {}
        cls.before = {p.name: p.stat().st_mtime_ns for p in SOURCE.iterdir()}
        cc.package(A50, None, cls.module, dry_run=True, report=cls.report)

    def test_a_dry_run_writes_nothing(self):
        self.assertEqual(self.before, {p.name: p.stat().st_mtime_ns for p in SOURCE.iterdir()})

    def test_nineteen_automatic_entry_points_and_four_bsps(self):
        comp = self.report["compiler"]
        self.assertEqual(19, sum(1 for t in comp.tracks if t[3] in {n for n, _ in comp.threads}))   # 1 startup + 18 continuous
        self.assertEqual(139, len(comp.tracks))     # 19 automatic + 120 woken dormant scripts
        self.assertEqual(0, self.report["audit"]["tracks_past_the_table"])
        self.assertEqual(["mission_a50"], [n for n, _ in comp.threads if n.startswith("mission_")])
        self.assertEqual(["a50_exterior", "a50_muster", "a50_hangar", "a50_control"], [s["structure bsp"]["path"].split("\\")[-1] for s in self.inv["structure bsps"]])

    def test_the_global_table_fits_with_its_scratch_slots(self):
        """128 scenario globals; the 15 no script reads or writes are left out, so the 113 left stay below the shake scratch slots (SHAKE_TEMP 116)."""
        comp = self.report["compiler"]
        self.assertEqual(128, len(self.inv["globals"]))
        self.assertEqual(113, comp.global_count)
        self.assertLessEqual(comp.global_count, cc.SHAKE_TEMP)
        self.assertEqual(15, len(comp.pruned_globals))
        self.assertEqual(comp.pruned_globals, self.report["audit"]["pruned_globals"])
        self.assertIn("global_music_on", comp.pruned_globals)
        referenced = {n["data"] & 0xffff for n in self.scripts["nodes"] if n["flags"] & 4}
        self.assertEqual(sorted(comp.gslot_map), sorted(referenced))                                  # exactly the referenced globals keep a slot
        self.assertEqual(list(range(113)), sorted(comp.gslot_map.values()))                           # in scenario order, no hole
        self.assertTrue(all(comp.gslot_map[i] <= i for i in comp.gslot_map))

    def test_pruned_globals_are_never_an_operand_of_the_code(self):
        comp = self.report["compiler"]
        for op, a, b, c, value in comp.code:
            if op == cc.OPS["set"]: self.assertTrue(a < comp.global_count or a in (cc.SHAKE_TEMP, *cc.RANDOM_MASKS, cc.RANDOM_DRAW, cc.RUMBLE_TEMP_LOW, cc.RUMBLE_TEMP_HIGH) or cc.SHAKE_TEMP <= a < cc.SHAKE_TEMP + 6, a)   # a scenario slot or a scratch one
        for op, arg, value in comp.pred:
            if op == cc.PRED["global"]: self.assertLess(arg, 128)
        slots = {v for v in comp.gslot_map.values()}
        used = {arg for op, arg, value in comp.pred if op == cc.PRED["global"]}
        self.assertTrue(used <= slots | set(cc.RANDOM_MASKS) | {cc.RANDOM_DRAW})

    def test_spawns_fit_the_raised_table(self):
        """476 rows (one per actor of each squad's largest difficulty count, encounters.c:2205) plus the 22 named bipeds of the module (work item J2a): fewer than CAMPAIGN_DISC1_SPAWNS 768 (src/campaign.h)."""
        self.assertEqual((768, 1280), (cc.DISC1_SPAWNS, cc.MAX_SPAWNS))   # a disc 1 map keeps 768 rows (its save layout), runtime rows included
        self.assertEqual(476 + 22, self.report["counts"][3])
        # hangar_marines/marines_ini has counts 0/0 (and a NONE actor type): encounter_create (encounters.c:2205) places no actor, so the squad has no row at all and is
        # no longer listed unresolved (J2b listed it while the compiler placed every location of a 0/0 squad)
        self.assertEqual([], self.report["audit"]["unresolved_spawns"])

    def test_switch_bsp_is_a_bsp_event(self):
        """switch_bsp 1 (mission_area5), switch_bsp 3 (ini_prison_cleanup, ini_post_rescue): the cutscene copies in the two skipped statics are not compiled."""
        comp = self.report["compiler"]
        events = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["bsp"]]
        self.assertEqual([1, 3, 3], sorted(i[2] for i in events))
        self.assertEqual(0, sum(1 for s in self.report["audit"]["skipped"] if s["op"] == "switch_bsp"))

    def test_console_ops_are_noted_not_skipped(self):
        skipped = {s["op"] for s in self.report["audit"]["skipped"]}
        self.assertFalse({"cls", "inspect", "object_type_predict"} & skipped)

    # the census of the package (work items J1 and J2a, docs/CAMPAIGN_RUNTIME.md "a50"): op -> skipped nodes. J1 skipped 405 nodes; J2a made ai_status, ai_attach, ai_command_list_by_unit,
    # ai_automatic_migration_target, ai_conversation, ai_migrate_by_unit, ai_migrate_and_speak, ai_kill_silent, ai_renew, ai_allow_dormant, sound_impulse_time and the player1 seat ops real (or a note), and the gun turrets
    # (J2b) took the 43 ai_go_to_vehicle with them
    EXPECTED_SKIPS = {
        "custom_animation_list": 25, "object_set_permutation": 16, "custom_animation": 14, "device_one_sided_set": 13, "ai_braindead_by_unit": 7,
        "object_teleport": 7, "unit_set_seat": 6, "ai_teleport_to_starting_location_if_unsupported": 5, "sound_class_set_gain": 5, "ai_link_activation": 4, "unit_stop_custom_animation": 4,
        "units_set_desired_flashlight_state": 4, "ai_allegiance": 3, "camera_set_relative": 3, "object_destroy_containing": 2, "activate_team_nav_point_object": 1,
        "ai_allegiance_broken": 1, "ai_detach": 1, "camera_set_dead": 1, "cutscene_extraction": 1, "cutscene_rescue": 1, "device_group_change_only_once_more_set": 1, "game_lost": 1,
        "object_create_anew_containing": 1, "objects_attach": 1, "players_unzoom_all": 1, "recording_kill": 1, "recording_play": 1, "unit_get_health": 1,
    }

    def test_the_player_is_turned_to_the_insertion_flag(self):
        """MAP_STARTS P7. mission_a50 ends the insertion with (object_set_facing (player0) flag) and (object_set_facing (player1) flag): hs_library_external.c hs_object_orient :948 turns
        the player's look to the flag; player1 is NONE in single player (a noted no-op). One CAMP_PLAYER_FACING event, no skip."""
        comp = self.report["compiler"]
        rows = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["player"] and i[3] == cc.PLAYER_AUX["facing"]]
        self.assertEqual(1, len(rows))
        self.assertLess(rows[0][2], len(json.loads((ROOT / "assets_build/a50/campaign/inventory.json").read_text())["cutscene flags"]))

    def test_general_save_is_woken_and_difficulty_is_read(self):
        """MAP_STARTS P1 / P2: the 24 wakes of general_save (parked by (sleep -1)) are events; the 40 game_difficulty_get reads are difficulty clamped to normal (hs.c:9433)."""
        comp = self.report["compiler"]
        names = [t[3] for t in comp.tracks]
        threads = {n for n, _ in comp.threads}
        woken = {}
        for ins in comp.code:
            if ins[0] == cc.OPS["event"] and ins[1] == cc.EVENT["wake"] and names[ins[2]] in threads:
                woken[names[ins[2]]] = woken.get(names[ins[2]], 0) + 1
        self.assertEqual({"general_save": 24}, woken)
        self.assertEqual(40, sum(1 for p in comp.pred if p[0] == cc.PRED["difficulty"]))
        self.assertEqual(40, sum(1 for p in comp.pred if p[0] == cc.PRED["max"]))

    def test_second_starting_location_is_packaged(self):
        """MAP_STARTS P9. players.c:1275: the scenario's locations are drawn at random; the package carries __startalt_<bsp> = the second location of every BSP that has two."""
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "x.dccp"
            path.write_bytes(self.report["files"]["a50.dccp"])
            points = {r[0].split(b"\x00")[0]: r for r in cc.read_package(path)["points"]}
        inv = json.loads((ROOT / "assets_build/a50/campaign/inventory.json").read_text())
        starts = [s for s in inv["player starting locations"] if s["bsp index"] == 0]
        self.assertEqual(2, len(starts))
        alt = points[b"__startalt_0"]
        self.assertEqual([round(v, 4) for v in starts[1]["position"]], [round(v, 4) for v in alt[1:4]])
        self.assertEqual(round(starts[1]["facing"], 4), round(alt[4], 4))
        self.assertEqual(1, len([n for n in points if n.startswith(b"__startalt_")]))

    def test_chapter_titles_are_screen_events(self):
        comp = self.report["compiler"]
        rows = [(i[2], (int(i[4]) >> 12) & 1, int(i[4]) & 4095) for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["screen"] and i[3] == 2]
        self.assertEqual([(0, 0, 120), (1, 0, 120)], rows)   # MAP_STARTS P6: shadow alpha 255 (a50 titles keep the shadow)

    def test_the_skip_census(self):
        folded = {}
        for row in self.report["audit"]["skipped"]:
            folded[row["op"]] = folded.get(row["op"], 0) + row["count"]
        self.assertEqual(self.EXPECTED_SKIPS, folded)
        self.assertEqual(132, sum(folded.values()))   # 134 before MAP_STARTS P7 (the two object_set_facing)

    def test_no_wait_can_deadlock(self):
        """J1 listed three waits that never ended (ai_status was skipped, so a wait for status 6 never passed): with the ai_status predicate (OpenCE ai_script.c ai_scripting_status) only the two
        waits made of a skipped ai_allegiance_broken / unit_get_health are left, and both pass at once."""
        gated = {g["script"]: g["deadlock_risk"] for g in self.report["audit"]["gated_waits"]}
        self.assertEqual({"traitor_bitch": False, "game_lost_script": False}, gated)

    def test_ai_status_is_a_predicate(self):
        """The 19 compiled uses of ai_status are CAMP_P_AI_STATUS predicates of the encounter, platoon or squad they name, and none is skipped."""
        comp = self.report["compiler"]
        uses = [p for p in comp.pred if p[0] == cc.PRED["ai_status"]]
        self.assertGreaterEqual(len(uses), 19)
        self.assertTrue(all(p[1] != cc.NONE and (p[1] & 0xffff) < len(self.inv["encounters"]) for p in uses))
        self.assertEqual(0, sum(1 for s in self.report["audit"]["skipped"] if s["op"] == "ai_status"))

    def test_named_bipeds_are_spawn_rows_of_their_squads(self):
        """ai_attach of a scenario biped (ai_script.c ai_scripting_attach): the module names 22 bipeds, each one more spawn row of its squad, created by its object_create; all 22 ai_attach calls
        of the compiled scripts are notes, none is skipped."""
        comp = self.report["compiler"]
        names = {n["name"]: i for i, n in enumerate(self.inv["object names"])}
        self.assertEqual(22, len(self.module.NAMED_BIPEDS))
        self.assertEqual({names[n] for n in self.module.NAMED_BIPEDS}, set(comp.named_bipeds))
        for index, nb in comp.named_bipeds.items():
            self.assertEqual((nb["encounter"], nb["squad"]), (nb["ref"] & 0xffff, nb["ref"] >> 16 & 0xff))
            self.assertEqual(self.module.NAMED_BIPEDS[nb["object"]], (self.inv["encounters"][nb["encounter"]]["name"], self.inv["encounters"][nb["encounter"]]["squads"][nb["squad"]]["name"]))
        self.assertEqual(0, sum(1 for s in self.report["audit"]["skipped"] if s["op"] in ("ai_attach", "ai_command_list_by_unit", "ai_migrate_by_unit")))
        created = {i[2] & 0xffff for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["spawn"] and i[2] >> 30 == 3}
        # the biped the scripts never create stays a row nobody places (ini_marine_3 and _6, ship_marine_2 and _6: OpenCE has no object either)
        self.assertEqual({names[n] for n in self.module.NAMED_BIPEDS} - {names[n] for n in ("ini_marine_3", "ini_marine_6", "ship_marine_2", "ship_marine_6")}, created)
        by_unit = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["ai"] and i[4] == cc.AI_OPS["ai_command_list_by_unit"] and i[2] >> 30 == 3]
        self.assertGreaterEqual(len(by_unit), 28)                                       # the 14 + 14 marine exits of the two Pelican scripts, in the order the scripts name them
        self.assertTrue(all(i[3] >> 16 == 1 for i in by_unit))                          # the first (only) unit of the named reference

    def test_automatic_migration_targets_are_ai_events(self):
        """ai_automatic_migration_target (ai_script.c:1462) is AI_OP_AUTO_MIGRATION with the on / off flag as extra, for the squads of the reference."""
        comp = self.report["compiler"]
        events = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["ai"] and i[4] == cc.AI_OPS["ai_automatic_migration_target"]]
        self.assertEqual(55, len(events))
        self.assertEqual({0, 1}, {i[3] for i in events})
        self.assertEqual(22, cc.AI_OPS["ai_automatic_migration_target"])

    def test_conversations_run_on_the_clip_durations(self):
        """a50 has its dialogue stream (docs/AUDIO.md "Dialogue, music and unit vocals on a50, b30, b40"): the ai_conversation calls take their line times from the clips of the index
        (the source snd! longest permutation: the manifest's source_sound_duration_ms equals them), and no sound is silent any more."""
        audit = self.report["audit"]
        self.assertNotIn("silent_sound_tags", audit)
        self.assertGreater(len(audit["sound_tags"]), 60)
        manifest = json.loads((A50 / "audio/audio_manifest.json").read_text())
        comp = self.report["compiler"]
        ticks = {p[1]: p[2] for p in comp.pred if p[0] == cc.PRED["sound_time"]}
        for tag in audit["sound_tags"]:
            if tag in ticks and str(tag) in manifest["source_sound_duration_ms"]:
                self.assertEqual(manifest["source_sound_duration_ms"][str(tag)] * 30 // 1000, ticks[tag])
        self.assertEqual(0, sum(1 for s in audit["skipped"] if s["op"] in ("ai_conversation", "sound_impulse_time")))
        self.assertEqual(39, sum(1 for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["conversation"] and i[3] == 0))

    def test_ships_play_exactly_the_baked_recordings(self):
        """Every recording a ship plays in the compiled scripts has a chain in recorded_paths.A50_PLANE_CHAINS (vehpaths.bin), and no chain is unused."""
        import recorded_paths as rp
        comp = self.report["compiler"]
        vehicle = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["vehicle"]]
        played = {(int(i[3]) >> 8, int(i[2])) for i in vehicle if (int(i[3]) & 0xff) == cc.VEH_OPS["recording"]}
        names = {n["name"]: k for k, n in enumerate(self.inv["object names"])}
        baked = {(names[key.split("#")[0]], index) for key, (_, _, steps) in rp.A50_PLANE_CHAINS.items() for index, _ in steps}
        self.assertEqual(baked, played)


if __name__ == "__main__":
    unittest.main()

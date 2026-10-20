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
        self.assertEqual(("pelican", "c_dropship"), tuple(m.SIMULATED_VEHICLES))   # the gun turret and the Wraith have no runtime support yet
        self.assertEqual(("insertion_pelican", "c_dropship_a", "hangar_dropship_b"), tuple(m.VEHICLE_PATH_OBJECTS))
        self.assertIsNone(m.point_bsp("anything"))
        for name in ("NAME", "STRICT", "PLAYABLE", "FLAGS", "MOVIES", "SKIPPED_STATICS", "SCOPE", "LIMITATIONS", "bsp_names", "threads", "point_bsp", "strict_starts", "startup_tracks"):
            self.assertTrue(hasattr(m, name), name)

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
        """689 rows (one per placed starting location of the 33 encounters): more than the old 512, fewer than CAMPAIGN_MAX_SPAWNS 768 (src/campaign.h)."""
        self.assertEqual(768, cc.MAX_SPAWNS)
        self.assertEqual(689, self.report["counts"][3])
        self.assertEqual([{"encounter": "hangar_marines", "squad": "marines_ini", "actor_type": -1}], self.report["audit"]["unresolved_spawns"])

    def test_switch_bsp_is_a_bsp_event(self):
        """switch_bsp 1 (mission_area5), switch_bsp 3 (ini_prison_cleanup, ini_post_rescue): the cutscene copies in the two skipped statics are not compiled."""
        comp = self.report["compiler"]
        events = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["bsp"]]
        self.assertEqual([1, 3, 3], sorted(i[2] for i in events))
        self.assertEqual(0, sum(1 for s in self.report["audit"]["skipped"] if s["op"] == "switch_bsp"))

    def test_console_ops_are_noted_not_skipped(self):
        skipped = {s["op"] for s in self.report["audit"]["skipped"]}
        self.assertFalse({"cls", "inspect", "object_type_predict"} & skipped)

    # the census of the bring-up package (work item J1, docs/CAMPAIGN_RUNTIME.md "a50"): op -> skipped nodes
    EXPECTED_SKIPS = {
        "ai_automatic_migration_target": 55, "ai_go_to_vehicle": 43, "ai_conversation": 39, "ai_command_list_by_unit": 33, "custom_animation_list": 25, "ai_attach": 22,
        "ai_status": 19, "object_set_permutation": 16, "unit_exit_vehicle": 15, "custom_animation": 14, "device_one_sided_set": 13, "ai_renew": 10, "ai_allow_dormant": 9,
        "ai_migrate_by_unit": 8, "ai_migrate_and_speak": 8, "object_teleport": 7, "ai_braindead_by_unit": 7, "recording_play": 1, "unit_set_seat": 6,
        "ai_teleport_to_starting_location_if_unsupported": 5, "ai_kill_silent": 5, "sound_class_set_gain": 5, "units_set_desired_flashlight_state": 4, "sound_impulse_time": 4,
        "ai_link_activation": 4, "unit_stop_custom_animation": 4, "ai_allegiance": 3, "camera_set_relative": 3, "object_set_facing": 2, "object_destroy_containing": 2,
        "unit_enter_vehicle": 1, "players_unzoom_all": 1, "object_create_anew_containing": 1, "objects_attach": 1, "recording_kill": 1, "ai_detach": 1, "cutscene_rescue": 1,
        "ai_allegiance_broken": 1, "activate_team_nav_point_object": 1, "unit_get_health": 1, "camera_set_dead": 1, "game_lost": 1,
        "device_group_change_only_once_more_set": 1, "cutscene_extraction": 1,
    }

    def test_the_skip_census(self):
        folded = {}
        for row in self.report["audit"]["skipped"]:
            folded[row["op"]] = folded.get(row["op"], 0) + row["count"]
        self.assertEqual(self.EXPECTED_SKIPS, folded)
        self.assertEqual(405, sum(folded.values()))

    def test_three_waits_can_deadlock(self):
        """Waits made only of skipped predicates: ai_status (OpenCE ai_script.c ai_scripting_status) is not implemented, so a wait for a status of 6 never ends."""
        gated = {g["script"]: g["deadlock_risk"] for g in self.report["audit"]["gated_waits"]}
        self.assertEqual({"mission_gravity_room": True, "mig_marines_area5": True, "dialog_area5_guns": True,
                          "traitor_bitch": False, "dialog_muster_clear": False, "game_lost_script": False}, gated)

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

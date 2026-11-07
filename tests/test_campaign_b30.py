"""b30 (The Silent Cartographer) as a campaign map, work item K1 (bring-up): its module, its pins in the runtime tables, and a dry run through the generic compiler.

The data tests need `assets_build/b30`; they skip (never pass) without it. Nothing here writes a file: every compile is an in-memory dry run.
The skip table is the EXPECTED set of the package: a new skipped op, or one that stops being skipped, is a decision and edits it (K2: the ship ops are real).
"""
import json
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import campaign_maps
import convert_campaign as cc

B30 = ROOT / "assets_build/b30"
SOURCE = B30 / "campaign"
needs_b30 = unittest.skipUnless((SOURCE / "inventory.json").is_file() and (SOURCE / "scripts.json").is_file() and (B30 / "tags.pak").is_file()
                                and (B30 / "audio/audio_manifest.json").is_file(), "assets_build/b30 not built")


class ModuleTests(unittest.TestCase):
    def test_b30_contract(self):
        m = campaign_maps.load("b30")
        self.assertEqual("b30", m.NAME)
        self.assertTrue(m.PLAYABLE)
        self.assertFalse(m.STRICT)
        self.assertEqual(0, m.FLAGS)
        self.assertTrue(m.PRUNE_UNUSED_GLOBALS)
        self.assertFalse(getattr(m, "SILENT_CONVERSATIONS", False))   # the dialogue stream is built: lines take the clip lengths
        self.assertEqual({}, dict(m.SKIPPED_STATICS))
        self.assertIsNone(m.point_bsp("anything"))
        for name in ("NAME", "STRICT", "PLAYABLE", "FLAGS", "MOVIES", "SKIPPED_STATICS", "SCOPE", "LIMITATIONS", "bsp_names", "threads", "point_bsp", "strict_starts", "startup_tracks"):
            self.assertTrue(hasattr(m, name), name)

    def test_b30_is_a_compiled_campaign_in_every_table(self):
        import aivox
        import build_map
        import export_map_info
        self.assertIn("b30", campaign_maps.AVAILABLE)
        self.assertIn("b30", build_map.CAMPAIGN)
        self.assertIn("b30", export_map_info.CAMPAIGN)
        self.assertIn("b40", build_map.CAMPAIGN)          # work item L1: compiled too; c10 is the first Alpha map
        self.assertTrue(re.search(r'\{ "b30", "THE SILENT CARTOGRAPHER", 1, 0, 2,', (ROOT / "src/map.c").read_text(encoding="utf-8")))   # alpha 0
        self.assertNotIn("b30", aivox.NO_VOCALS_YET)   # unit vocals built (docs/archive/audio/AUDIO.md "Dialogue, music and unit vocals on a50, b30, b40")

    def test_runtime_names_the_two_bsps(self):
        text = (ROOT / "src/campaign.c").read_text(encoding="utf-8")
        self.assertIn('b30[]={"b30a","b30b"}', text)
        self.assertIn("if (map==3) return bsp<2 ? b30[bsp] : NULL;", text)
        self.assertIn("map>=1 && map<=9 ? 1 : 0", text)


@needs_b30
class RealB30Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.inv = json.loads((SOURCE / "inventory.json").read_text())
        cls.scripts = json.loads((SOURCE / "scripts.json").read_text())
        cls.module = campaign_maps.load("b30")
        cls.report = {}
        cls.before = {p.name: p.stat().st_mtime_ns for p in SOURCE.iterdir()}
        cc.package(B30, None, cls.module, dry_run=True, report=cls.report)

    def test_a_dry_run_writes_nothing(self):
        self.assertEqual(self.before, {p.name: p.stat().st_mtime_ns for p in SOURCE.iterdir()})

    def test_a_polled_conversation_runs_in_its_own_track(self):
        """F103b: mission_beach_lz polls (ai_conversation_line jeep_load); OpenCE's ai_conversation does not block (hs.c:9215, ai_script.c:2794). The call wakes the conversation's
        own track; the line goes -1 at the call, 0.. per line, 999 at the end (ai_communication.c:2691, :5216, :5681) in a scratch global the poll reads."""
        comp = self.report["compiler"]
        names = [t[3] for t in comp.tracks]
        conv = [n for n in names if n.startswith("conversation:")]
        self.assertEqual(13, len(conv))   # every ai_conversation has its track since 2026-11-01
        def line_sets(name):
            start, length = comp.tracks[names.index(name)][:2]
            return [i for i in comp.code[start:start + length] if i[0] == cc.OPS["set"] and cc.CONV_LINE_TEMP <= i[1] < cc.CONV_LINE_TEMP + 4]
        polled = [n for n in conv if line_sets(n)]
        self.assertEqual(1, len(polled))   # jeep_load: only a conversation a script polls has the scratch global
        jeep = polled[0]
        sets = line_sets(jeep)
        self.assertGreaterEqual(len(sets), 2)   # a line index per line, then 999
        index = names.index(jeep)
        lz = comp.tracks[names.index("mission_beach_lz")]
        wakes = [i for i in comp.code[lz[0]:lz[0] + lz[1]] if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["wake"] and i[2] == index]
        self.assertEqual(1, len(wakes))

    def test_eleven_automatic_entry_points_and_two_bsps(self):
        comp = self.report["compiler"]
        self.assertEqual(11, sum(1 for t in comp.tracks if t[3] in {n for n, _ in comp.threads}))   # 2 startup + 9 continuous
        self.assertEqual(78, len(comp.tracks))      # 80 before the b30 music wakes ran inline in the scene (F-CINE-MUSIC-WAKE, 2026-11-05); 11 automatic + 13 conversations (F103b jeep_load the first) + the woken dormant scripts
        self.assertEqual(0, self.report["audit"]["tracks_past_the_table"])
        self.assertEqual(["levels\\b30\\b30a", "levels\\b30\\b30b"], [s["structure bsp"]["path"] for s in self.inv["structure bsps"]])
        types = [s["script type"] for s in self.inv["scripts"] if s["name"] in {n for n, _ in comp.threads}]
        self.assertEqual({"startup": 2, "continuous": 9}, {t: types.count(t) for t in set(types)})

    def test_spawns_fit_the_table(self):
        self.assertEqual(230, self.report["counts"][3])
        self.assertLessEqual(230, cc.MAX_SPAWNS)
        self.assertEqual([], self.report["audit"]["unresolved_spawns"])

    def test_the_global_table_fits_with_its_scratch_slots(self):
        comp = self.report["compiler"]
        self.assertEqual(74, len(self.inv["globals"]))
        self.assertEqual(41, comp.global_count)
        self.assertEqual(33, len(comp.pruned_globals))
        self.assertLessEqual(comp.global_count, cc.SHAKE_TEMP)

    # the census of the package (work item K1, then K2: the ships): op -> skipped nodes. K1 skipped 102 nodes in 21 ops; K2 made the Pelicans, c_dropships and the beach Warthog real
    # (vehicle_hover, recording_*, vehicle_test_seat_list, unit_set_enterable_by_player, ai_go_to_vehicle, vehicle_unload, camera_set_relative and the teleports of ships), so what is left
    # is no ship op: the 27 teleports are the 7 falling boxes (never created), 16 dust emitters and 4 bipeds; the ledge cutscene's biped recording is a baked scene since 2026-10-30.
    EXPECTED_SKIPS = {   # 2026-10-30: the ledge cutscene is a baked scene (campaign_maps/b30.py CINEMATIC_SCENES): its custom_animation, recording_play, scenery_animation_start, one objects_attach, one unit_set_seat and two teleports are gone
        # 2026-10-31 F103a: object_pvs_activate (2) compiles (CAMP_OBJECT_PVS_SET); 2026-10-30: cutscene_map is a baked scene too; its teleport, objects_attach and custom animation left the census
    }

    def test_the_skip_census(self):
        folded = {}
        for row in self.report["audit"]["skipped"]:
            folded[row["op"]] = folded.get(row["op"], 0) + row["count"]
        self.assertEqual(self.EXPECTED_SKIPS, folded)
        self.assertEqual(0, sum(folded.values()))   # 2 until object_pvs_activate compiled (F103a, 2026-10-31); 38 until cutscene_extraction_exit (24 teleports, 2 pvs, 2 gain) and cutscene_shaftb_goal's actor teleport became real (2026-10-30)
        #   # 47 until ai_set_blind (2, obj_shafta_goal) became AI_OP_SET_BLIND; 45 until the ledge cutscene was baked (7 nodes)

    def test_conversations_and_containing_creates_are_real(self):
        skipped = {s["op"] for s in self.report["audit"]["skipped"]}
        self.assertFalse({"ai_conversation", "ai_conversation_line", "object_create_containing", "object_create_anew_containing"} & skipped)
        self.assertNotIn("silent_sound_tags", self.report["audit"])   # the dialogue stream is built: every conversation line has a clip

    def test_ai_conversation_line_is_999(self):
        """OpenCE ai_communication.c ai_conversation_line: 999 when the scenario conversation has no conversation_datum. The port's conversation blocks its thread to the last line, so the read after it sees 999."""
        comp = self.report["compiler"]
        self.assertIn((cc.PRED["const"], 0, 999.0), [tuple(p) for p in comp.pred])

    def test_create_containing_makes_every_matching_name(self):
        """hs_object_iterate_names_containing: strstr over every object name. object_create_containing downed_smolder = the 23 downed_smolder_* scenery names, one create event each."""
        comp = self.report["compiler"]
        made = [i[2] for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["object"] and i[3] == 0]
        smolder = [i for i, r in enumerate(self.inv["object names"]) if "downed_smolder" in r["name"]]
        self.assertEqual(23, len(smolder))
        for i in smolder:
            self.assertIn(i, made)
        dust = [i for i, r in enumerate(self.inv["object names"]) if "dust" in r["name"]]     # cutscene_extraction_exit's dust is the baked scene's now (2026-10-30), not a VM create
        self.assertEqual(8, len(dust))

    def test_no_wait_can_deadlock(self):
        """The ai_conversation_line wait of mission_beach_lz read 0 (skipped predicate, deadlock risk): a real predicate since K1. The three waits made of a skipped ai_going_to_vehicle
        and vehicle_test_seat_list (K1: proceed value) are real since K2 (the Warthog and the extraction Pelican are simulated): no wait is made only of skipped predicates."""
        self.assertEqual([], self.report["audit"]["gated_waits"])

    def test_game_won_is_reachable_in_obj_shafta_goal(self):
        """The track ends in the win event (game_won); every wait before it is a real predicate or a passing gated one (test_no_wait_can_deadlock)."""
        comp = self.report["compiler"]
        start, length, _, _ = next(t for t in comp.tracks if t[3] == "obj_shafta_goal")
        code = comp.code[start:start + length]
        wins = [i for i in code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["win"]]
        self.assertEqual(1, len(wins))
        self.assertEqual(cc.OPS["end"], code[-1][0])

    def test_built_package_is_the_compile(self):
        """The built b30.dccp is a full compile (not the Alpha package): 230 spawns, 78 tracks (80 before the music wakes ran inline in the scene, F-CINE-MUSIC-WAKE), 13 conversation tracks."""
        p = cc.read_package(SOURCE / "b30.dccp")
        self.assertEqual((p["version"], p["flags"], len(p["spawns"]), len(p["tracks"])), (cc.VERSION, 0, 230, 78))   # 78: 80 after the one-track-per-conversation rebake, minus the two music wakes the scenes run inline (F-CINE-MUSIC-WAKE)
        self.assertEqual(sum(1 for t in p["tracks"] if t[2] & cc.TRACK_DORMANT), 67)   # 54 woken scripts (56 before the two music wakes ran inline in the scenes, F-CINE-MUSIC-WAKE) + 13 conversation tracks (F103b: dormant until the ai_conversation call wakes it)
        names = [r[0].split(b"\0")[0] for r in p["points"]]
        self.assertEqual([n for n in names if n.startswith(b"__start_")], [b"__start_0", b"__start_1"])


if __name__ == "__main__":
    unittest.main()

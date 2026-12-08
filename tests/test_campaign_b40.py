"""b40 (Assault on the Control Room) as a campaign map, work item L1 (bring-up): its module, its pins in the runtime tables, and a dry run through the generic compiler.

The data tests need `assets_build/b40`; they skip (never pass) without it. Nothing here writes a file: every compile is an in-memory dry run.
The skip table is the EXPECTED set of the package: a new skipped op, or one that stops being skipped, is a decision and edits it. VEHICLES is True since 9c P5a: the palette is
simulated but the Scorpion (P5b), so the vehicle ops that stay skipped are the Scorpion's and the cutscene units' recordings.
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

B40 = ROOT / "assets_build/b40"
SOURCE = B40 / "campaign"
needs_b40 = unittest.skipUnless((SOURCE / "inventory.json").is_file() and (SOURCE / "scripts.json").is_file() and (B40 / "tags.pak").is_file()
                                and (B40 / "audio/audio_manifest.json").is_file(), "assets_build/b40 not built")


# The ten dormant scripts that CAMPAIGN_VERSION 5's 160 track table forced into their wake sites (INLINE_DORMANT, a 1 tick departure from hs_wake).
FORMER_INLINE = ("a2_setup", "ext_c_bridge_setup", "insertion_turrets", "enc_a_bridge_reins_sword", "ext_c_setup", "a1_setup", "ext_b_setup", "pelican_up", "ext_a_setup",
                 "ini_ext_a_area_c_turrets")


class ModuleTests(unittest.TestCase):
    def test_b40_contract(self):
        m = campaign_maps.load("b40")
        self.assertEqual("b40", m.NAME)
        self.assertTrue(m.PLAYABLE)
        self.assertFalse(m.STRICT)
        self.assertTrue(m.VEHICLES)      # 9c P5a / P5b: the whole palette is simulated, vehicles.bin and vehpaths.bin are built
        self.assertEqual(("ghost", "wraith", "banshee", "c gun turret", "warthog", "pelican", "c_dropship", "scorpion"), m.SIMULATED_VEHICLES)   # 9c P5b: the Scorpion
        self.assertEqual(("insertion_pelican", "pelican_a", "c_dropship_b"), m.VEHICLE_PATH_OBJECTS)
        self.assertEqual(0, m.FLAGS)
        self.assertTrue(m.PRUNE_UNUSED_GLOBALS)
        self.assertFalse(getattr(m, "SILENT_CONVERSATIONS", False))   # the dialogue stream is built
        self.assertTrue(m.OPENCE_ZERO_COUNT)
        self.assertEqual({}, dict(m.SKIPPED_STATICS))
        self.assertIsNone(m.point_bsp("anything"))
        for name in ("NAME", "STRICT", "PLAYABLE", "FLAGS", "MOVIES", "SKIPPED_STATICS", "SCOPE", "LIMITATIONS", "bsp_names", "threads", "point_bsp", "strict_starts", "startup_tracks"):
            self.assertTrue(hasattr(m, name), name)

    def test_b40_is_a_compiled_campaign_in_every_table(self):
        import aivox
        import build_map
        import export_map_info
        self.assertIn("b40", campaign_maps.AVAILABLE)
        self.assertIn("b40", build_map.CAMPAIGN)
        self.assertIn("b40", export_map_info.CAMPAIGN)
        self.assertIn("c10", build_map.CAMPAIGN)          # the disc 2 bring-up compiled c10 too: b40's win begins it
        self.assertTrue(build_map.has_vehicles("b40"))
        self.assertTrue(build_map.has_vehicle_paths("b40"))
        self.assertTrue(re.search(r'\{ "b40", "ASSAULT ON THE CONTROL ROOM", 1, 0, 13,', (ROOT / "src/map.c").read_text(encoding="utf-8")))   # alpha 0
        self.assertNotIn("b40", aivox.NO_VOCALS_YET)   # unit vocals built (docs/archive/audio/AUDIO.md "Dialogue, music and unit vocals on a50, b30, b40")

    def test_runtime_names_the_thirteen_bsps(self):
        text = (ROOT / "src/campaign.c").read_text(encoding="utf-8")
        self.assertIn("if (map==4) return bsp<13 ? b40[bsp] : NULL;", text)
        self.assertIn("map>=1 && map<=9 ? 1 : 0", text)
        names = ["b40_a", "b40_b", "b40_c", "b40_a1", "b40_a2", "b40_a3", "b40_b1", "b40_b2", "b40_b3", "b40_b4", "b40_b5", "b40_c1", "b40_c2"]
        self.assertIn("b40[]={" + ",".join(f'"{n}"' for n in names) + "}", text)

    def test_nothing_is_inlined_any_more(self):
        """CAMPAIGN_VERSION 6 holds 192 tracks: b40 wakes every dormant script through CAMP_WAKE as OpenCE hs_wake does."""
        m = campaign_maps.load("b40")
        self.assertEqual((), tuple(m.INLINE_DORMANT))
        self.assertEqual(10, len(set(FORMER_INLINE)))


@needs_b40
class RealB40Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.inv = json.loads((SOURCE / "inventory.json").read_text())
        cls.module = campaign_maps.load("b40")
        cls.report = {}
        cls.before = {p.name: p.stat().st_mtime_ns for p in SOURCE.iterdir()}
        cc.package(B40, None, cls.module, dry_run=True, report=cls.report)

    def test_wakes_of_parked_threads_are_events(self):
        """OpenCE hs_wake (hs_runtime.c:1469) ends the (sleep -1) of general_save (a running continuous script): each of the 31 wake sites, the 16 save_script volumes
        and cont_crev_save wake it. Before MAP_STARTS P1 the compiler dropped them and only 3 CHECKPOINT events could ever fire (death after a1 reverted to a1)."""
        comp = self.report["compiler"]
        names = [t[3] for t in comp.tracks]
        woken = {}
        for ins in comp.code:
            if ins[0] == cc.OPS["event"] and ins[1] == cc.EVENT["wake"] and ins[3] == 0 and names[ins[2]] in {n for n, _ in comp.threads}:
                woken[names[ins[2]]] = woken.get(names[ins[2]], 0) + 1
        self.assertEqual({'ext_a_migration': 1, 'general_save': 46, 'ini_a_bridge_turret_far': 1, 'ini_a_bridge_turret_near': 1, 'ini_control_turrets': 1, 'ini_crevasse_turret_a': 1, 'ini_crevasse_turret_b': 1, 'ini_crevasse_turret_c': 1, 'ini_ext_c_ghosts': 2, 'ini_ext_c_turrets': 1, 'ini_jeep_exit_a': 1, 'ini_jeep_exit_b': 1, 'ini_tank_exit_a': 1, 'ini_tank_exit_b': 1, 'ini_zig_bottom_turrets': 1, 'ini_zig_top_turrets': 1}, woken)   # PARK_THREADS: the 15 threads kill_all_continuous parks at tick 0 are woken too (a wake of a parked thread was a no-op before park_targets)
        gs = next(t for t in comp.tracks if t[3] == "general_save")
        body = comp.code[gs[0]:gs[0] + gs[1]]
        self.assertEqual(1, sum(1 for i in body if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["checkpoint"]))   # woken once = one save
        self.assertEqual(173, len(comp.tracks))   # no new track: the thread's own track is woken (174 before the b40 extraction music wake ran inline in the scene, F-CINE-MUSIC-WAKE)
        self.assertEqual(12, sum(1 for p in comp.pred if p[0] == cc.PRED["difficulty"]))   # P2: 11 game_difficulty_get (clamped to normal, hs.c:9439) + 1 game_difficulty_get_real
        self.assertEqual(11, sum(1 for p in comp.pred if p[0] == cc.PRED["max"]))

    def test_sleep_minus_one_of_another_thread_parks_it(self):
        """MAP_STARTS P4. The 24 (sleep -1 <script>) of kill_all_continuous and the dialog_*_clear scripts are CAMP_WAKE aux 1 (the dormant bit): 16 continuous scripts and the dialogue
        scripts that are running are parked (hs_evaluate_sleep, hs_runtime.c:2575-2650); a woken one resumes."""
        comp = self.report["compiler"]
        names = [t[3] for t in comp.tracks]
        parks = [names[i[2]] for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["wake"] and i[3] == 1]
        self.assertEqual(28, len(parks))
        self.assertIn("general_save", parks)
        self.assertIn("ext_a_migration", parks)
        self.assertEqual(173, len(comp.tracks))

    def test_a_dry_run_writes_nothing(self):
        self.assertEqual(self.before, {p.name: p.stat().st_mtime_ns for p in SOURCE.iterdir()})

    def test_tracks_have_headroom(self):
        """173 tracks (174 before the b40 extraction music wake ran inline in the scene, F-CINE-MUSIC-WAKE; 18 automatic + woken dormant scripts + 4 of the conversations), none inlined, against CAMPAIGN_MAX_TRACKS 192: 19 tracks of headroom."""
        comp = self.report["compiler"]
        self.assertEqual(18, sum(1 for t in comp.tracks if t[3] in {n for n, _ in comp.threads}))   # 1 startup + 17 continuous
        self.assertEqual(173, len(comp.tracks))
        self.assertEqual(cc.MAX_TRACKS - 19, len(comp.tracks))
        self.assertEqual(0, self.report["audit"]["tracks_past_the_table"])
        self.assertEqual(155, len(comp.dormant_names))
        for name in FORMER_INLINE:
            self.assertIn(name, [t[3] for t in comp.tracks], name)   # its own track again, woken by CAMP_WAKE
        self.assertIn("#define CAMPAIGN_MAX_TRACKS 192", (ROOT / "src/campaign.h").read_text(encoding="utf-8"))

    def test_blind_and_deaf_are_ai_ops(self):
        """ai_set_blind (2) and ai_set_deaf (2) compile to AI_OP_SET_BLIND / AI_OP_SET_DEAF (src/ai.h) with the OpenCE encounter reference."""
        comp = self.report["compiler"]
        ai = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["ai"]]
        self.assertEqual((25, 26), (cc.AI_OPS["ai_set_blind"], cc.AI_OPS["ai_set_deaf"]))
        self.assertEqual(2, sum(1 for i in ai if i[-1] == 25))
        self.assertEqual(2, sum(1 for i in ai if i[-1] == 26))

    def test_thirteen_bsps(self):
        self.assertEqual([f"levels\\b40\\b40_{s}" for s in "a b c a1 a2 a3 b1 b2 b3 b4 b5 c1 c2".split()], [s["structure bsp"]["path"] for s in self.inv["structure bsps"]])

    def test_spawns_fit_the_tables(self):
        """628 rows (OpenCE zero-count squads place nothing: 649 without OPENCE_ZERO_COUNT) against the disc 1 limit CAMPAIGN_DISC1_SPAWNS 768. No squad is unresolved any more."""
        self.assertEqual(630, self.report["counts"][3])
        self.assertLessEqual(630, cc.MAX_SPAWNS)
        self.assertEqual([], self.report["audit"]["unresolved_spawns"])
        self.assertIn("#define CAMPAIGN_DISC1_SPAWNS 768", (ROOT / "src/campaign.h").read_text(encoding="utf-8"))   # the disc 1 row limit (CAMPAIGN_MAX_SPAWNS is 1216 since the disc 2 spawn tables)
        self.assertLessEqual(630 + 24, 768)
        units = {}
        for s in self.report["audit"]["spawns"]:
            units[s["unit"]] = units.get(s["unit"], 0) + 1
        self.assertEqual(340, units["characters\\grunt\\grunt"])
        self.assertEqual(126, units["characters\\jackal\\jackal"])

    def test_the_global_table_fits_with_its_scratch_slots(self):
        comp = self.report["compiler"]
        self.assertEqual(36, comp.global_count)
        self.assertEqual(9, len(comp.pruned_globals))
        self.assertLessEqual(comp.global_count, cc.SHAKE_TEMP)

    # 125 skipped nodes in 23 ops (129 / 24 before unit_get_health became a real predicate, 2026-10-29; 133 / 26 before MAP_STARTS P2 and P6) (306 with VEHICLES False, 9c P1; 9c P5a
    # made 165 vehicle ops real, 9c P5b the Scorpion's 8). The vehicle ops left are the recordings of units and of the game_win cutscene; the rest is cutscene, presentation and
    # animation leftovers.
    EXPECTED_SKIPS = {
        # 2026-10-31 F105: ai_follow_target_ai (4) compiles (AI_OP_FOLLOW_AI)
        # 2026-10-30: device_one_sided_set (4) and device_set_never_appears_locked (4) compile (CAMP_DOOR_ONE_SIDED / NEVER_LOCKED)
        # 2026-10-31 F103a: object_pvs_activate (1) compiles (CAMP_OBJECT_PVS_SET / _CLEAR)
        # 2026-10-30: object_create_containing (13) and object_destroy_containing (13) compile: b40 sets PLACED_DEAD_OBJECTS (the 45 loot bodies of the *_dump_* sets) so a biped match
        # is a body of campaign/bodies.bin, and the destroy op no longer needs FREE_ACTORS.
        # 2026-10-30: cutscene_insertion_a is a baked scene too: its custom_animation, recording_play / _kill (the cast Pelican), unit_set_seat, object_pvs_activate,
        # the cast's object_teleport (2) and one sound_class_set_gain are the movie's now.
        # 2026-10-29: cutscene_extraction is a baked scene (CINEMATIC_SCENES): its 73 cinematic ops (custom_animation 23, unit_stop_custom_animation 22,
        # unit_set_emotion 9, object_set_scale 4, ...) are the movie's now, not VM skips.
        # unit_get_health is gone (was 4): dialog_ext_a_c and music_b40_03's wraith_a/b health checks are real CAMP_P_OBJ_HEALTH predicates now (src/campaign.c object_health
        # over their SIMULATED_VEHICLES rows), not skips; the gate they made (gated_waits) is gone with them, see test_no_wait_can_deadlock.
    }

    def test_second_starting_location_is_packaged(self):
        """MAP_STARTS P9. players.c:1281: the scenario's locations are drawn at random; the package carries __startalt_<bsp> = the second location of every BSP that has two."""
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "x.dccp"
            path.write_bytes(self.report["files"]["b40.dccp"])
            points = {r[0].split(b"\x00")[0]: r for r in cc.read_package(path)["points"]}
        inv = json.loads((ROOT / "assets_build/b40/campaign/inventory.json").read_text())
        starts = [s for s in inv["player starting locations"] if s["bsp index"] == 0]
        self.assertEqual(2, len(starts))
        alt = points[b"__startalt_0"]
        self.assertEqual([round(v, 4) for v in starts[1]["position"]], [round(v, 4) for v in alt[1:4]])
        self.assertEqual(round(starts[1]["facing"], 4), round(alt[4], 4))
        self.assertEqual(1, len([n for n in points if n.startswith(b"__startalt_")]))

    def test_chapter_titles_are_screen_events(self):
        """MAP_STARTS P6: intro / thunder / control (cutscene titles: bounds 425,0,444,597, right, plain, shadow alpha 0, fade 30 / up 120 / 30) are CAMP_SCREEN_TITLE events, no longer skipped."""
        comp = self.report["compiler"]
        rows = [(i[2], (int(i[4]) >> 12) & 1, int(i[4]) & 4095) for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["screen"] and i[3] == 2]
        self.assertEqual([(0, 1, 120), (1, 1, 120), (2, 1, 120)], rows)

    def test_the_skip_census(self):
        folded = {}
        for row in self.report["audit"]["skipped"]:
            folded[row["op"]] = folded.get(row["op"], 0) + row["count"]
        self.assertEqual(self.EXPECTED_SKIPS, folded)
        self.assertEqual(0, sum(folded.values()))   # 1 before object_pvs_activate compiled (F103a); 5 before ai_follow_target_ai compiled (F105, 2026-10-31); 43 before the *_dump_* sets compiled (b40 PLACED_DEAD_OBJECTS, 2026-10-30); 52 before the baked opening (2026-10-30); 125 before the baked ending (2026-10-29); 129 before unit_get_health became a real predicate (2026-10-29); 133 before MAP_STARTS P2 (game_difficulty_get_real is a predicate now: insertion_turrets wakes on Legendary only); cinematic_set_near_clip_distance is real since CE fidelity A5; ai_exit_vehicle since 9c P1; the palette since 9c P5a / P5b

    def test_p3_vehicle_ai_ops_are_real_with_the_palette_simulated(self):
        """9c P3 ops on the simulated palette (9c P5a / P5b): 42 ai_vehicle_encounter, 13 radii (Ghosts 10 / 15 / 20 wu, turrets), 3 turret
        types (grunt, port kind 2), 15 disables."""
        comp = self.report["compiler"]
        ops = {v: k for k, v in cc.VEH_OPS.items()}
        rows = [(ops[int(i[3]) & 255], int(i[2]), i[4]) for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["vehicle"] and 21 <= (int(i[3]) & 255) <= 26]
        count = {}
        for op, _, _ in rows: count[op] = count.get(op, 0) + 1
        self.assertEqual({"ai_encounter": 42, "enterable_distance": 13, "enterable_type": 3, "enterable_disable": 15}, count)
        self.assertEqual({10.0, 15.0, 20.0}, {v for op, _, v in rows if op == "enterable_distance"})
        self.assertEqual({2}, {a for op, a, _ in rows if op == "enterable_type"})
        self.assertTrue(all(a >> 30 <= 2 for op, a, _ in rows if op == "ai_encounter"))

    def test_p5_every_ship_recording_has_a_baked_path(self):
        """9c P5a: every recording event the package plays on a ship (CAMP_VEH_RECORDING below the Banshee flight base) has its row in vehpaths.bin (recorded_paths.py
        B40_PLANE_CHAINS): insertion_pelican 19 / 20, pelican_a 0 / 1, c_dropship_b 11 / 12, 14 / 15."""
        import recorded_paths as rp
        path = B40 / "vehpaths.bin"
        if not path.is_file(): self.skipTest("b40 vehpaths.bin not built")
        rows = rp.unpack_paths(path.read_bytes())
        comp = self.report["compiler"]
        played = {(int(i[3]) >> 8, int(i[2])) for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["vehicle"] and (int(i[3]) & 255) == cc.VEH_OPS["recording"]
                  and int(i[2]) < cc.BANSHEE_RECORDING_BASE}
        names = {r["name"]: k for k, r in enumerate(self.inv["object names"])}
        self.assertEqual({(names["insertion_pelican"], 19), (names["insertion_pelican"], 20), (names["pelican_a"], 0), (names["pelican_a"], 1),
                          (names["c_dropship_b"], 11), (names["c_dropship_b"], 12), (names["c_dropship_b"], 14), (names["c_dropship_b"], 15)}, played)   # rec 16 (ext_b_b_dropship_b) is baked but no compiled code plays it
        self.assertTrue(played <= set(rows), sorted(played - set(rows)))

    def test_p5_seat_labels_are_the_built_vehicles(self):
        """9c P5a: the module's SEAT_LABELS are the b40 tags' seats in tag order (assets_build/b40/vehicles.json), every simulated type has a row."""
        path = B40 / "vehicles.json"
        if not path.is_file(): self.skipTest("b40 vehicles.json not built")
        v = json.loads(path.read_text())["model"]
        labels = {t["path"].replace("\\", "/").split("/")[-1]: [s["label"] for s in v["seats"][t["first_seat"]:t["first_seat"] + t["seat_count"]]] for t in v["types"]}
        m = campaign_maps.load("b40")
        for name in m.SIMULATED_VEHICLES: self.assertEqual(list(m.SEAT_LABELS[name]), labels[name], name)
        self.assertEqual(list(m.SEAT_LABELS["scorpion"]), labels["scorpion"])

    def test_no_wait_can_deadlock(self):
        """0 waits are made only of skipped predicates (1 before unit_get_health became a real predicate, 2026-10-29: dialog_ext_a_c's wait on wraith_a/b health is a real
        CAMP_P_OBJ_HEALTH check now, src/campaign.c object_health; 7 before the palette was simulated, 4 before the Scorpion, 9c P5a / P5b)."""
        gated = self.report["audit"]["gated_waits"]
        self.assertEqual(0, len(gated))

    def test_game_won_is_reachable(self):
        comp = self.report["compiler"]
        wins = [t[3] for t in comp.tracks if any(i[0] == cc.OPS["event"] and i[1] == cc.EVENT["win"] for i in comp.code[t[0]:t[0] + t[1]])]
        self.assertEqual(["game_win_script"], wins)
        self.assertNotIn("silent_sound_tags", self.report["audit"])   # the dialogue stream is built

    def test_built_package_is_the_compile(self):
        p = cc.read_package(SOURCE / "b40.dccp")
        self.assertEqual((p["version"], p["flags"], len(p["spawns"]), len(p["tracks"])), (cc.VERSION, 0, 630, 173))
        self.assertEqual(sum(1 for t in p["tracks"] if t[2] & cc.TRACK_DORMANT), 155)
        names = [r[0].split(b"\0")[0] for r in p["points"]]
        self.assertEqual([n for n in names if n.startswith(b"__start_")], [f"__start_{i}".encode() for i in range(13)])

    def test_save_fits_the_vmu_cap(self):
        """tests/savegame_b40_test.c: 170 tracks, 649 spawns (the old count, a little pessimistic), 94 devices, 32 groups, blind and deaf bits, 200 units asked: 13773 of 14208 bytes, 154 units kept (13593 with 160 tracks and no senses)."""
        compiler = shutil.which("gcc") or shutil.which("cc")
        if not compiler:
            self.skipTest("no host compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / ("sg.exe" if os.name == "nt" else "sg")
            subprocess.run([compiler, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include", "-Dmemalign(a,n)=malloc(n)",
                            "tests/savegame_b40_test.c", "src/savegame.c", "-lm", "-o", str(exe)], cwd=ROOT, check=True)
            out = subprocess.run([str(exe)], cwd=ROOT, check=True, capture_output=True, text=True).stdout
        self.assertIn("passed", out)


if __name__ == "__main__":
    unittest.main()

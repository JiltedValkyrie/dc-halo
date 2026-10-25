"""b40 (Assault on the Control Room) as a campaign map, work item L1 (bring-up): its module, its pins in the runtime tables, and a dry run through the generic compiler.

The data tests need `assets_build/b40`; they skip (never pass) without it. Nothing here writes a file: every compile is an in-memory dry run.
The skip table is the EXPECTED set of the package: a new skipped op, or one that stops being skipped, is a decision and edits it. VEHICLES is False, so the 333 skips are mostly the
vehicle ops of the Scorpion / Wraith / Ghost / Banshee / turret palette (333 once ai_set_blind and ai_set_deaf are real ops).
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
        self.assertFalse(m.VEHICLES)     # the palette is not simulated: vehicle ops are skipped and logged, nothing is baked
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
        self.assertFalse(build_map.has_vehicles("b40"))
        self.assertTrue(re.search(r'\{ "b40", "ASSAULT ON THE CONTROL ROOM", 1, 0, 13,', (ROOT / "src/map.c").read_text(encoding="utf-8")))   # alpha 0
        self.assertNotIn("b40", aivox.NO_VOCALS_YET)   # unit vocals built (docs/AUDIO.md "Dialogue, music and unit vocals on a50, b30, b40")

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

    def test_a_dry_run_writes_nothing(self):
        self.assertEqual(self.before, {p.name: p.stat().st_mtime_ns for p in SOURCE.iterdir()})

    def test_tracks_have_headroom(self):
        """170 tracks (18 automatic + 152 woken dormant scripts), none inlined, against CAMPAIGN_MAX_TRACKS 192: 22 tracks of headroom."""
        comp = self.report["compiler"]
        self.assertEqual(18, sum(1 for t in comp.tracks if t[3] in {n for n, _ in comp.threads}))   # 1 startup + 17 continuous
        self.assertEqual(170, len(comp.tracks))
        self.assertEqual(cc.MAX_TRACKS - 22, len(comp.tracks))
        self.assertEqual(0, self.report["audit"]["tracks_past_the_table"])
        self.assertEqual(152, len(comp.dormant_names))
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

    # 306 skipped nodes in 37 ops (333 until CAMP_CAMERA_NEAR_CLIP; 332 until ai_exit_vehicle became the real op CAMP_VEH_AI_EXIT, 9c P1). The vehicle ops of the palette that is not simulated (VEHICLES False) are the bulk; the rest is cutscene, presentation and animation leftovers.
    EXPECTED_SKIPS = {
        "ai_allegiance": 2, "ai_follow_target_ai": 4, "ai_go_to_vehicle": 47, "ai_teleport_to_starting_location": 1,
        "ai_vehicle_encounter": 42, "ai_vehicle_enterable_actor_type": 3, "ai_vehicle_enterable_disable": 15, "ai_vehicle_enterable_distance": 13,
        "cinematic_set_title": 3, "custom_animation": 24, "device_one_sided_set": 4, "device_set_never_appears_locked": 4, "effect_new_on_object_marker": 1, "game_difficulty_get_real": 1,
        "object_create_containing": 13, "object_destroy_containing": 13, "object_pvs_activate": 3, "object_set_scale": 4, "object_teleport": 8, "objects_attach": 2,
        "rasterizer_model_ambient_reflection_tint": 2, "recording_kill": 2, "recording_play": 5, "recording_play_and_delete": 4, "recording_play_and_hover": 2, "recording_time": 5,
        "sound_class_set_gain": 2, "unit_get_custom_animation_time": 2, "unit_get_health": 4, "unit_set_emotion": 9, "unit_set_enterable_by_player": 1, "unit_set_seat": 2,
        "unit_stop_custom_animation": 22, "unit_suspended": 1, "vehicle_hover": 4, "vehicle_test_seat_list": 13, "vehicle_unload": 19,
    }

    def test_the_skip_census(self):
        folded = {}
        for row in self.report["audit"]["skipped"]:
            folded[row["op"]] = folded.get(row["op"], 0) + row["count"]
        self.assertEqual(self.EXPECTED_SKIPS, folded)
        self.assertEqual(306, sum(folded.values()))   # cinematic_set_near_clip_distance is real since CE fidelity A5; ai_exit_vehicle since 9c P1

    def test_p3_vehicle_ai_ops_compile_once_the_palette_is_simulated(self):
        """9c P3: ai_vehicle_encounter and ai_vehicle_enterable_* are real ops (CAMP_VEH_AI_ENCOUNTER ..). With VEHICLES False they stay skipped (the census above); with the palette
        simulated, as P5 will set it, every call compiles: 42 encounters, 13 radii (Ghosts 10 / 15 / 20 wu, turrets), 3 turret types (grunt, port kind 2), 15 disables."""
        import types
        m = campaign_maps.load("b40")
        p = types.SimpleNamespace(**{k: getattr(m, k) for k in dir(m) if not k.startswith("__")})
        p.SIMULATED_VEHICLES = ("ghost", "wraith", "banshee", "c gun turret", "warthog", "scorpion")
        report = {}
        cc.package(B40, None, p, dry_run=True, report=report)
        comp = report["compiler"]
        ops = {v: k for k, v in cc.VEH_OPS.items()}
        rows = [(ops[int(i[3]) & 255], int(i[2]), i[4]) for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["vehicle"] and 21 <= (int(i[3]) & 255) <= 26]
        count = {}
        for op, _, _ in rows: count[op] = count.get(op, 0) + 1
        self.assertEqual({"ai_encounter": 42, "enterable_distance": 13, "enterable_type": 3, "enterable_disable": 15}, count)
        self.assertEqual({10.0, 15.0, 20.0}, {v for op, _, v in rows if op == "enterable_distance"})
        self.assertEqual({2}, {a for op, a, _ in rows if op == "enterable_type"})
        self.assertTrue(all(a >> 30 <= 2 for op, a, _ in rows if op == "ai_encounter"))
        self.assertEqual([], [k for k in comp.skips if k["op"].startswith("ai_vehicle_e")])

    def test_no_wait_can_deadlock(self):
        """7 waits are made only of skipped predicates; every one passes with the proceed value of its call site: 0 deadlock risks."""
        gated = self.report["audit"]["gated_waits"]
        self.assertEqual(7, len(gated))
        self.assertEqual(0, sum(g["deadlock_risk"] for g in gated))

    def test_game_won_is_reachable(self):
        comp = self.report["compiler"]
        wins = [t[3] for t in comp.tracks if any(i[0] == cc.OPS["event"] and i[1] == cc.EVENT["win"] for i in comp.code[t[0]:t[0] + t[1]])]
        self.assertEqual(["game_win_script"], wins)
        self.assertNotIn("silent_sound_tags", self.report["audit"])   # the dialogue stream is built

    def test_built_package_is_the_compile(self):
        p = cc.read_package(SOURCE / "b40.dccp")
        self.assertEqual((p["version"], p["flags"], len(p["spawns"]), len(p["tracks"])), (cc.VERSION, 0, 630, 170))
        self.assertEqual(sum(1 for t in p["tracks"] if t[2] & cc.TRACK_DORMANT), 152)
        names = [r[0].split(b"\0")[0] for r in p["points"]]
        self.assertEqual([n for n in names if n.startswith(b"__start_")], [f"__start_{i}".encode() for i in range(13)])

    def test_save_fits_the_vmu_cap(self):
        """tests/savegame_b40_test.c: 170 tracks, 649 spawns (the old count, a little pessimistic), 94 devices, 32 groups, blind and deaf bits, 200 units asked: 13773 of 14208 bytes, 154 units kept (13593 with 160 tracks and no senses)."""
        compiler = shutil.which("gcc") or shutil.which("cc")
        if not compiler:
            self.skipTest("no host compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / ("sg.exe" if os.name == "nt" else "sg")
            subprocess.run([compiler, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/sh4zam/include", "-Dmemalign(a,n)=malloc(n)",
                            "tests/savegame_b40_test.c", "src/savegame.c", "-lm", "-o", str(exe)], cwd=ROOT, check=True)
            out = subprocess.run([str(exe)], cwd=ROOT, check=True, capture_output=True, text=True).stdout
        self.assertIn("passed", out)


if __name__ == "__main__":
    unittest.main()

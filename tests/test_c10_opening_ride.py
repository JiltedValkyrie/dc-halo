"""c10's remaining skipped ops (2026-10-30): the opening Pelican ride, garbage_collect_now, unit_impervious, ai_disregard (players), the suicidal marine.

* `insertion` (hsc_census.py --map c10 --dump insertion): insertion_pelican is made, put on flag 19, the players take p-riderlf / p-riderrf, recording 1 plays and hovers, then recording 0 plays
  and deletes it: the vehicle events and the two baked paths of vehpaths.bin (recorded_paths.py C10_PLANE_CHAINS).
* The other ops are events: CAMP_GC, CAMP_PLAYER_IGNORED, AI_OP_IMPERVIOUS and the named biped marine_suicidal (NAMED_BIPEDS).
Needs the built c10 campaign (skips without it)."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
C10 = ROOT / "assets_build" / "c10"


@unittest.skipUnless((C10 / "campaign/inventory.json").exists(), "c10 not built")
class OpeningRide(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import campaign_maps
        import convert_campaign as cc
        cls.cc = cc
        cls.module = campaign_maps.load("c10")
        report = {}
        cc.package(C10, None, cls.module, dry_run=True, report=report)
        cls.comp = report["compiler"]
        cls.names = {r["name"]: i for i, r in enumerate(cls.comp.inv["object names"])}

    def events(self, kind):
        cc = self.cc
        return [i for i in self.comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT[kind]]

    def test_the_module(self):
        self.assertEqual(("c gun turret", "pelican"), tuple(self.module.SIMULATED_VEHICLES))
        self.assertEqual(("insertion_pelican",), tuple(self.module.VEHICLE_PATH_OBJECTS))
        self.assertEqual({"marine_suicidal": ("int_b_crazy_marine", "crazy_marine")}, self.module.NAMED_BIPEDS)

    def test_the_ride_is_vehicle_events(self):
        cc = self.cc
        pel = self.names["insertion_pelican"]
        ops = [int(i[3]) & 255 for i in self.events("vehicle") if int(i[3]) >> 8 == pel]
        for op in ("teleport", "enter", "enterable", "hover", "recording"):
            self.assertIn(cc.VEH_OPS[op], ops, op)
        self.assertEqual(1, ops.count(cc.VEH_OPS["enter"]))   # player0 takes p-riderlf (player1 does not exist in single player: a note)
        recs = sorted(int(i[2]) for i in self.events("vehicle") if int(i[3]) >> 8 == pel and (int(i[3]) & 255) == cc.VEH_OPS["recording"])
        self.assertEqual([0, 1], recs)                                                                # lift_a and lift_b

    def test_the_cutscene_pelican_gets_no_vehicle_event(self):
        pel = self.names["x50_pelican_1"]   # same palette type as insertion_pelican, so sim_vehicle accepts it; only the baked x50 scene names it
        self.assertEqual([], [i for i in self.events("vehicle") if int(i[3]) >> 8 == pel])

    def test_the_paths_are_baked(self):
        import recorded_paths as rp
        paths = rp.unpack_paths((C10 / "vehpaths.bin").read_bytes())
        pel = self.names["insertion_pelican"]
        self.assertEqual({(pel, 0), (pel, 1)}, set(paths))
        for key, blob in paths.items():
            self.assertGreater(len(rp.decode_path(blob)), 100, key)

    def test_the_other_ops(self):
        cc = self.cc
        self.assertGreaterEqual(len(self.events("gc")), 7)                                           # bsp_biped_recycler x6 and mission_control
        ignored = [i for i in self.events("player") if int(i[3]) == cc.PLAYER_AUX["ignored"]]
        self.assertEqual(3, len(ignored))                                                              # ai_disregard (players): insertion x2, mission_swamp_b
        impervious = [i for i in self.events("ai") if int(i[4]) == cc.AI_OPS["unit_impervious"]]
        self.assertEqual(6, len(impervious))                                                           # inc_log, inc3 .. inc7
        self.assertEqual([], [k for k in self.comp.skips if k["op"] in ("unit_impervious", "garbage_collect_now", "ai_disregard", "ai_attach", "unit_set_current_vitality", "unit_enter_vehicle")])
        suicidal = [i for i in self.events("actor") if int(i[3]) == 3 and int(i[2]) & 0xffff == self.names["marine_suicidal"]]
        self.assertEqual(1, len(suicidal))                                                             # unit_set_current_vitality marine_suicidal 1 0 (CAMP_ACTOR_HEALTH)


class Wiring(unittest.TestCase):
    def test_corpse_collect(self):
        import os
        import shutil
        import subprocess
        import tempfile
        cc_exe = shutil.which(os.environ.get("CC", "gcc"))
        if not cc_exe:
            self.skipTest("no host compiler")
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "t.exe"
            build = subprocess.run([cc_exe, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/corpse_collect_test.c"), str(ROOT / "src/corpse.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("corpse collect: passed", run.stdout)

    def test_runtime(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")
        self.assertIn("if(e.type==CAMP_GC) corpse_collect(&corpse_pool,corpse_frame);", level)
        self.assertIn("case CAMP_PLAYER_IGNORED: gameplay.player_ignored=(uint8_t)(e->arg!=0);break;", level)
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        self.assertIn("(a->ai_flags & GP_AI_IMPERVIOUS) || !a->ping_enabled", gp)
        self.assertIn("!g->player_ignored", gp)
        ai = (ROOT / "src/ai.c").read_text(encoding="utf-8")
        self.assertIn("case AI_OP_IMPERVIOUS:", ai)
        self.assertIn("case AI_OP_PREFER_TARGET:", ai)   # ai_prefer_target (c40)
        self.assertIn("in->value>=37.0f", (ROOT / "src/campaign.c").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()

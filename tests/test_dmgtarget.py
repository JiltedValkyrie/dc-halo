"""d40's invisible damage detectors as damage targets (src/dmgtarget.c, level.c vehicle_combat_ops ids VEHICLE_MAX .., FEATURE_GAPS skipped ops 2026-10-30).

OpenCE: a scenario biped with a collision model of 125 body vitality (tag levels\d40\devices\invisible_collision_object); weapons and blasts damage it (objects/damage.c), the script
enc5_1_destroyed_poll reads unit_get_health <= 0.1 (units/unit_scripting_commands.c:171) and enc5_1_damage_detector_control switches object_cannot_take_damage / object_can_take_damage.
tests/dmgtarget_test.c over a synthetic file and the built d40 targets.bin; the compiler and level wiring as source rules. Run from PowerShell (host gcc DLLs)."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
CC = shutil.which(os.environ.get("CC", "gcc"))
D40 = ROOT / "assets_build" / "d40" / "campaign"
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


@unittest.skipUnless(CC, "no host compiler")
class DamageTargetC(unittest.TestCase):
    def test_the_c_module(self):
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "t.exe"
            build = subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/dmgtarget_test.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            args = [str(exe)] + ([str(D40 / "targets.bin")] if (D40 / "targets.bin").exists() else [])
            run = subprocess.run(args, capture_output=True, text=True, cwd=folder)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("dmgtarget: passed", run.stdout)


class Wiring(unittest.TestCase):
    def test_compiler(self):
        import campaign_maps
        import convert_campaign as cc
        d40 = campaign_maps.load("d40")
        self.assertEqual(8, len(d40.DAMAGE_TARGETS))
        self.assertIn("target", cc.EVENT)
        self.assertEqual(cc.EVENT["target"] + 1, cc.EVENT["anim"])   # appended in order: target, then anim (CAMP_ANIM)
        src = (ROOT / "tools/assets/convert_campaign.py").read_text(encoding="utf-8")
        self.assertIn('self.event("target", self.damage_target(args[0]), int(name == "object_can_take_damage"))', src)
        self.assertIn("elif self.damage_target(args[0]) is not None:", src)
        self.assertIn("def build_targets(pack, scn, inv, module):", src)
        self.assertIn('"targets.bin"', (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8"))

    def test_level_glue(self):
        self.assertIn('dmgt_load(map_file("campaign/targets.bin"));', LEVEL)
        self.assertIn("VEHICLE_MAX + DMGT_MAX + SHIELD_GEN_MAX, vc_death", LEVEL)   # #142: the shield walls after the targets
        start = LEVEL.index("static int restore_checkpoint(void) {")
        body = LEVEL[start:LEVEL.index("\n}\n", start)]
        self.assertIn('dmgt_load(map_file("campaign/targets.bin"));', body)   # a revert / restored save starts the targets whole
        self.assertIn("return ti >= 0 ? VEHICLE_MAX + ti : id;", LEVEL)
        self.assertIn("if(e.type==CAMP_TARGET) dmgt_set_damageable(e.arg,e.aux!=0);", LEVEL)
        self.assertIn("if (kind == CAMP_VQ_HEALTH && dmgt_has(name)) return dmgt_health_milli(name);", LEVEL)
        for needle in ("dmgt_damage(vi - VEHICLE_MAX, fraction)", "dmgt_distance(vi - VEHICLE_MAX, point)"):
            self.assertIn(needle, LEVEL)


if __name__ == "__main__":
    unittest.main()

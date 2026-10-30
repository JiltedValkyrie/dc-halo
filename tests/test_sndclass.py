"""hs sound_class_set_gain (OpenCE sound/sound_classes.c :435; a50 / b30 / b40 duck the vehicle classes around their dialogue and cutscenes).

tests/sndclass_test.c over src/sndclass.c; the compiler turns the op into CAMP_SOUND_CLASS events whose arg indexes the class strings that follow the permutations in
campaign/customanim.bin; the engine loops of vehsound.c multiply the class gain in; level.c resets the table with the scripted animations. Run from PowerShell."""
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
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


class SoundClass(unittest.TestCase):
    @unittest.skipUnless(CC, "no host compiler")
    def test_the_c_table(self):
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "t.exe"
            build = subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", str(ROOT / "tests/sndclass_test.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("sndclass: passed", run.stdout)

    def test_class_names_match_opence(self):
        import vehicle_audio as va
        src = (ROOT / "src/sndclass.c").read_text(encoding="utf-8")
        for name in va.SOUND_CLASS_NAMES:
            if name:
                self.assertIn(f'"{name}"', src)
        self.assertEqual(51, len(va.SOUND_CLASS_NAMES))
        self.assertEqual(23, va.SOUND_CLASS_NAMES.index("vehicle_engine"))

    def test_the_compiler(self):
        import campaign_maps
        import convert_campaign as cc
        for name in ("a50", "b30", "b40"):
            if not (ROOT / "assets_build" / name / "campaign/inventory.json").exists():
                continue
            module = campaign_maps.load(name)
            report = {}
            cc.package(ROOT / "assets_build" / name, None, module, dry_run=True, report=report)
            comp = report["compiler"]
            events = [i for i in comp.code if i[0] == cc.OPS["event"] and i[1] == cc.EVENT["sound_class"]]
            self.assertGreaterEqual(len(events), 1, name)
            base = len(getattr(module, "CUSTOM_CLIPS", ())) + len(getattr(module, "PERMUTATIONS", ()))
            self.assertTrue(all(base <= i[2] < base + len(module.SOUND_CLASS_ARGS) for i in events), name)
            self.assertEqual([], [k for k in comp.skips if k["op"] == "sound_class_set_gain"], name)

    def test_wiring(self):
        self.assertIn("sndclass_set_gain(custom_names[e.arg],e.value,(int)e.aux);", LEVEL)
        self.assertIn("sndclass_reset();", LEVEL[LEVEL.index("static void custom_anim_reset(void) {"):][:400])
        vs = (ROOT / "src/vehsound.c").read_text(encoding="utf-8")
        self.assertNotIn("vs_class_gain", vs)   # the class gain is applied once, in sfx.c
        sfx = (ROOT / "src/sfx.c").read_text(encoding="utf-8")
        self.assertIn("volume = (int)((float)volume * sndclass_gain(entries[id].flags >> 8) + 0.5f);", sfx)   # every one shot
        self.assertIn("quant_vol((int)((float)l->tvol * sndclass_gain(entries[l->entry].flags >> 8) + 0.5f))", sfx)   # every loop
        self.assertIn("sndclass_frame(dt);", LEVEL[LEVEL.index("static void ambient_frame(float dt) {"):][:700])
        self.assertNotIn("sndclass_update((unsigned)steps);", vs)   # the class gains move in sndclass_frame (once per frame, for every sound sfx.c plays)


if __name__ == "__main__":
    unittest.main()

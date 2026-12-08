"""F-AI-FIRE-FLOOR: no AI trigger fires faster than every 2 ticks unless the weapon's own rate is over 15 / s (the sentinel beam). tests/ai_fire_floor_test.c runs every actor
variant of every baked weapons.bin 300 ticks bursting, and a hand-built variant with rate 0 on no trigger / a trigger with no rate."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class AiFireFloorTests(unittest.TestCase):
    def test_floor(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        bins = sorted(ROOT.glob("assets_build/*/weapons.bin"))
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/ai_fire_floor_test.c"), str(ROOT / "src/weapon.c"),
                            str(ROOT / "src/collision.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), *map(str, bins)], capture_output=True, text=True, cwd=ROOT).stdout
        self.assertIn("ai fire floor: checked", out, out)
        self.assertNotIn("FAIL", out, out)
        self.assertEqual(len(re.findall(r"^SYNTH rate 0, .*, 0 closer than 2 ticks$", out, re.M)), 2, out)
        self.assertEqual(len(re.findall(r"^FLOOR ", out, re.M)), len(bins), out)

    def test_floor_is_in_the_trigger_test(self):
        text = (ROOT / "src/ai_fire.h").read_text(encoding="utf-8")
        self.assertIn("#define AIF_FLOOR_TICKS 2.0f", text)
        self.assertIn("rate > 0.0001f ? AIF_TICKS / rate : AIF_FLOOR_TICKS", text)


if __name__ == "__main__":
    unittest.main()

"""Her ruling 2026-10-30: on BALANCED the cutscene Chief is HIGH under 5 wu from the camera and MEDIUM beyond (level.c chief_balanced_pick; hysteresis to 5.5 wu).
CUTSCENE DETAIL itself stays MEDIUM on Balanced; the other stars and every other preset are untouched. The host test includes the block of level.c as it is."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(name):
    return (ROOT / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


class ChiefTier(unittest.TestCase):
    def test_wiring(self):
        level = read("src/level.c")
        self.assertIn("#define CHIEF_HIGH_NEAR 5.0f", level)
        self.assertIn("#define CHIEF_HIGH_FAR 5.5f", level)
        self.assertIn("chief_cine_near = video && video->object_detail == VIDEO_OBJECT_DYNAMIC && cine_tier == MODEL_TIER_BALANCED;", level)
        self.assertIn("? chief_balanced_pick(m->tier.rows ? (int)placement_order[k].i + 1 : 0, dist2, model_tier_cinematic(&m->tier, cine_tier,", level)
        menu = read("src/menu.h")
        self.assertIn("#define VIDEO_CUT_DEFAULT 1", menu)   # CUTSCENE DETAIL of Balanced stays MEDIUM

    @unittest.skipUnless(CC, "host gcc missing")
    def test_host(self):
        level = read("src/level.c")
        block = level[level.index("#define CHIEF_HIGH_NEAR"):level.index("static unsigned chief_balanced_pick(")]
        fn = level[level.index("static unsigned chief_balanced_pick("):]
        fn = fn[:fn.index("\n}\n") + 3]
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "chief_tier_block.h").write_text(block + fn, encoding="utf8")
            exe = Path(tmp) / "chief_tier.exe"
            build = subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", tmp, str(ROOT / "tests/chief_tier_test.c"), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("chief_tier: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()

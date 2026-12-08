"""#387 sentinels inside each other (her report; Senior's memo 387, Junior's memo_387): the campaign's and FIREFIGHT's sentinels keep apart from each other.

OpenCE: the sentinel biped's flags are flying + pill centered + spherical, passes_through_bipeds NOT set (units/biped_definitions.h:25-37; bipeds.c:1150-1155 collides it with every biped, :3977
sets the pass-through only with that flag), collision radius 0.38; the monitor passes through. 74 of the shipped maps' sentinel starting locations lie closer than two radii (c20 11, c40 57, d40 6).
tests/sentinel_separate_test.c (host: the 32 sentinels of c40's e59_b through src/sentinel_separate.h) and text pins on level.c firefight_separate."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


def separate_body():
    i = LEVEL.index("static void firefight_separate(void) {")
    return LEVEL[i:LEVEL.index("\n}\n", i)]


class SentinelSeparate(unittest.TestCase):
    def test_host_model_separates_e59_b(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "sentinel_separate_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/sentinel_separate_test.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("0 fails", run.stdout)
            self.assertIn("57 overlapping pairs at the start", run.stdout)
            self.assertIn("0 overlaps left", run.stdout)

    def test_wiring(self):
        self.assertIn('#include "sentinel_separate.h"', LEVEL)
        body = separate_body()
        self.assertIn("const int fly = a->kind == GP_SENTINEL_K;", body)
        self.assertIn("fly != (b->kind == GP_SENTINEL_K)", body)               # a sentinel pairs with sentinels only, a walker with walkers only
        self.assertIn("sensep_pair(a->pos, a->radius, b->pos, b->radius, (unsigned)(i * 7 + j), p3)", body)
        self.assertNotIn("a->kind == GP_SENTINEL_K || separate_skips", body)   # the old blanket skip is gone
        self.assertIn("unsigned sweeps = SENSEP_SWEEPS;", body)
        self.assertIn("coll_trace(fl->pos, to, FFS_RADIUS, &h)", body)         # the flyers' own sweep (firefight_sentinels_tick), never the biped ground walk
        self.assertNotIn("bip_probe(&who, fl", body)

    def test_monitor_and_infection_stay_out_in_the_campaign(self):
        skips = LEVEL[LEVEL.index("static int separate_skips("):]
        skips = skips[:skips.index("\n}\n")]
        self.assertIn("a->kind == GP_INFECTION || a->kind == GP_MONITOR", skips)   # the monitor passes through (biped flags 60); no sentinel row here

    def test_constants(self):
        header = (ROOT / "src" / "sentinel_separate.h").read_text(encoding="utf-8")
        self.assertIn("#define SENSEP_STEP 0.05f", header)
        self.assertEqual(re.search(r"#define FF_SEP_STEP ([0-9.]+f)", LEVEL).group(1), "0.05f")   # the walkers' step: the same push rule
        self.assertIn("#define SENSEP_SWEEPS 8u", header)


if __name__ == "__main__":
    unittest.main()

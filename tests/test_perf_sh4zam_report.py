"""Networking's PERF_SH4ZAM report (2026-11-06), item #2 anim.c typed loads. #5 and #9 have their own tests (test_model_tag_memo, test_skull_free_sticky), #7 test_hud_text_dr.
#6 (sky hoist) and #10 (tick conversions) were evaluated and skipped (Lead, 2026-11-06).

#2 : tests/anim_typed_loads_test.c reads every graph of the built anims.pak files from a 4 aligned copy (the typed loads) and from a copy 2 bytes off (the memcpy path = the old reads) and
     hashes every orientation; they must match. Compiled against the pre-change anim.c the same driver gave the same hash for every real pak (Senior, 2026-11-06).
"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text()
ANIM = (ROOT / "src/anim.c").read_text()


@unittest.skipUnless(CC, "host compiler unavailable")
class AnimTypedLoadsTests(unittest.TestCase):
    def test_aligned_and_skewed_reads_give_the_same_orientations(self):
        paks = sorted(str(p) for p in (ROOT / "assets_build").glob("*/anims*.pak"))
        with tempfile.TemporaryDirectory() as folder:
            exe = Path(folder) / "typed.exe"
            build = subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"),
                                    str(ROOT / "tests/anim_typed_loads_test.c"), str(ROOT / "src/anim.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)] + paks, capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertRegex(run.stdout, r"graphs \d+ clips \d+ hash [0-9a-f]+")

    def test_one_alignment_test_decides_every_load(self):
        self.assertIn("d.aligned = !((uintptr_t)d.flags & 3);", ANIM)
        self.assertIn("anim_i16_t", ANIM)
        self.assertIn("may_alias", ANIM)   # the typed loads read bytes of a uint8_t buffer: no strict aliasing break


if __name__ == "__main__":
    unittest.main()

"""dce_compact.c NaN guards under the MP image's float flags (issue #240 A1): -ffast-math folds `x - x == 0`, so mk/mp.mk builds the
codec with -fno-finite-math-only. The driver is tests/nw_compact_nan_test.c; the flag is pinned on the `make -n` line of build/mp/dce_compact.o."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

from tests.test_mp_makefile import MAKE, dry

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")
MP_FLOAT_FLAGS = ["-O2", "-ffast-math", "-ffp-contract=fast", "-fno-math-errno", "-fno-finite-math-only"]   # MATHFLAGS plus the guard flag


@unittest.skipUnless(MAKE, "GNU make unavailable")
class CompactNanGuardFlags(unittest.TestCase):
    def test_mp_build_keeps_the_guards_out_of_fast_math(self):
        # dce_compact.o is an MP object only in the OpenCE world-probe images (mk/mp.mk MP_ONLY_OBJS)
        for args in (("MP_OPENCE=1", "MP_OPENCE_WORLD_PROBE=1"), ("MP_CHUPATHINGY=1",)):
            with self.subTest(args=args):
                line = [l for l in dry("mp-elf", None, *args).splitlines() if " -o build/mp/dce_compact.o" in l]
                self.assertEqual(len(line), 1, "one compile line for build/mp/dce_compact.o")
                self.assertIn("-ffast-math", line[0])
                self.assertIn("-fno-finite-math-only", line[0])
                self.assertLess(line[0].index("-ffast-math"), line[0].index("-fno-finite-math-only"))


@unittest.skipUnless(CC, "needs host C compiler")
class CompactNanGuards(unittest.TestCase):
    def test_guards_hold_under_mp_float_flags(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "nan_guard"
            subprocess.run([CC, "-std=c99", "-Wall", "-Wextra", "-Werror", *MP_FLOAT_FLAGS, "-I", str(ROOT / "src/net"),
                            str(ROOT / "src/net/dce_compact.c"), str(ROOT / "tests/nw_compact_nan_test.c"), "-lm", "-o", str(exe)], check=True, timeout=120)
            out = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertIn("NAN GUARD OK", out.stdout)


if __name__ == "__main__":
    unittest.main()

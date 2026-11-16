"""#265 diag: hostiles drawn per distance band, once a second, PARITYTEST only (src/xxfar_band.h). tests/xxfar_band_test.c (host) and text pins on level.c."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


class XxfarBand(unittest.TestCase):
    def test_host_model(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "xxfar_band_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-I" + str(ROOT / "src"), str(ROOT / "tests/xxfar_band_test.c"), "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("0 fails", run.stdout)
            self.assertIn("rows 120 (cap 120)", run.stdout)

    def test_wiring_is_verbose_only(self):
        self.assertIn('#include "xxfar_band.h"', LEVEL)
        for needle in ("xband_count(&xband,", "xband_frame(&xband)", "xband_sent(&xband)", 'XXFAR BAND'):
            at = LEVEL.index(needle)
            guard = LEVEL.rfind("#if SERIAL_VERBOSE", 0, at)
            end = LEVEL.rfind("#endif", 0, at)
            self.assertGreater(guard, end, needle + " must sit inside #if SERIAL_VERBOSE")   # a release image carries 0 B of it


if __name__ == "__main__":
    unittest.main()

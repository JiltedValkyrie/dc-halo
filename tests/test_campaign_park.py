"""MAP_STARTS P4: (sleep -1 <script>) of another thread parks it (CAMP_WAKE aux 1 = the dormant bit); tests/campaign_park_test.c runs the real campaign.c."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class ParkTests(unittest.TestCase):
    def test_park_and_wake_over_the_real_campaign_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "park.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/campaign_park_test.c"), str(ROOT / "src/campaign.c"),
                            "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=tmp, env={**os.environ, "TEMP": tmp})
        self.assertEqual(0, run.returncode, run.stdout + run.stderr)
        self.assertTrue(run.stdout.rstrip().endswith("ok"), run.stdout)


if __name__ == "__main__":
    unittest.main()

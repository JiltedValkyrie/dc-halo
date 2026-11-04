"""Native delayed-position traces; does not certify the host prediction path."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Prediction(unittest.TestCase):
    def test_delayed_position_traces(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        self.assertIsNotNone(cc)
        version = subprocess.check_output([cc, "--version"], text=True).lower()
        include = Path(os.environ.get("SH4ZAM", ROOT / "third_party/sh4zam")) / "include"
        self.assertTrue((include / "sh4zam/shz_sh4zam.h").is_file())
        with tempfile.TemporaryDirectory(prefix="mp-prediction-") as temp:
            for fast in (False, True):
                flags = ["-ffast-math"] if fast else []
                if fast and ("clang" in version or "zig" in version):
                    flags += ["-Wno-nan-infinity-disabled"]
                exe = Path(temp) / f"prediction-{int(fast)}.exe"
                build = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                    *flags, "-Isrc", f"-I{include}", "tests/mp_prediction_test.c", "-lm", "-o", str(exe)],
                    cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(build.returncode, 0, build.stdout + build.stderr)
                run = subprocess.run([str(exe)], cwd=ROOT, capture_output=True, text=True)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("PASS prediction history:", run.stdout)
                print(f"fast={int(fast)}: {run.stdout.strip()}")


if __name__ == "__main__":
    unittest.main()

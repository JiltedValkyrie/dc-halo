"""Runs tests/jet_glow_test.c on the host: the procedural jet / light glow (src/jet_glow.c, docs/archive/graphics/JET_GLOW.md).

The plain C path (-DSH4DER_CORE_NO_SH4ZAM) with SH4DOW-DC's include directory, as tests/test_sh4der_core.py does (SH4DOW-DC is required).
Skipped when no host gcc is found (a skipped run proves nothing about the C harness, see LEADAGENT.md section 5).
"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class JetGlowTest(unittest.TestCase):
    def test_host_build_and_run(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            raise unittest.SkipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "jet_glow_test.exe"
            build = subprocess.run(
                [cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-DSH4DER_CORE_NO_SH4ZAM",
                 "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), "-I", str(ROOT / "third_party/sh4dow-dc/include"),
                 "-I", str(ROOT / "third_party/sh4der-core/include"),
                 str(ROOT / "tests/jet_glow_test.c"), str(ROOT / "src/jet_glow.c"), "-lm", "-o", str(exe)],
                capture_output=True, text=True, cwd=tmp, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True, cwd=tmp,
                                 creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("jet_glow_test: ok", run.stdout)


if __name__ == "__main__":
    unittest.main()

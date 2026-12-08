"""Particles: host build and run of tests/fx_test.c with src/fx.c (pool, spawns, VIDEO MORE particle cap wrap and clamp, attachment emitters:
the DCAT parser, effe event timing and skip rule, pctl key tracks, live counts, and every built assets_build/*/bsp/*.att)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class FxTests(unittest.TestCase):
    def test_fx(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:   # temp dir: no host .o left in build/
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/fx_test.c"),
                            str(ROOT / "src/fx.c"), "-lm", "-o", str(exe)], check=True)
            # the exporter's real emitter tables (tools/assets/export_attachments.py), when built: they must parse and run
            atts = sorted(str(p) for p in (ROOT / "assets_build").glob("*/bsp/*.att"))
            run = subprocess.run([str(exe), *atts], capture_output=True, text=True, cwd=ROOT)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertNotIn("FAIL", run.stdout)
        self.assertEqual(run.stdout.strip().splitlines()[-1], "ok")


if __name__ == "__main__":
    unittest.main()

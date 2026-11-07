"""Actual level tick include with real clock/control/prediction engines."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class LevelTick(unittest.TestCase):
    def test_actual_tick_wiring(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs host C compiler")
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/sh4zam"))
        with tempfile.TemporaryDirectory(prefix="opence-level-tick-") as tmp:
            for mode, flags in (("strict", []), ("fast", ["-ffast-math"]),
                                ("sanitize", ["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])):
                with self.subTest(mode=mode):
                    exe = Path(tmp) / mode
                    sources = ["tests/opence_level_tick_test.c", "src/net/copyleft/opence_tick.c",
                               "src/net/copyleft/opence_clock.c", "src/net/copyleft/opence_control.c",
                               "src/net/copyleft/opence_prediction.c", "src/net/copyleft/opence_distributed.c"]
                    subprocess.run([cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                                    "-Wno-unused-parameter", *flags, "-DDCE_MULTIPLAYER=1",
                                    "-DDCE_OPENCE=1", "-DDCE_CHUPATHINGY_POC=1", "-DDCE_OPENCE_WORLD_PROBE=1",
                                    "-I", str(ROOT / "src"), "-I", str(sh4zam / "include"),
                                    *(str(ROOT / s) for s in sources), "-lm", "-o", str(exe)],
                                   check=True, timeout=90)
                    result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                    self.assertIn("opence_level_tick: 0 failures", result.stdout)
                    print(mode, result.stdout.strip())


if __name__ == "__main__":
    unittest.main()

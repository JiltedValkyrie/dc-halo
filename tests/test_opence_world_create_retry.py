"""Failed live biped creation recovers on reliable replay; retired bodies stay retired."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class WorldCreateRetry(unittest.TestCase):
    def fixture(self, flags=()):
        if not CC:
            self.skipTest("needs host C compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "world-create-retry.exe"
            subprocess.run([
                CC, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                "-isystem", str(ROOT / "third_party/sh4zam/include"), "-I", str(ROOT / "src"),
                *(str(ROOT / p) for p in (
                    "src/net/opence_world.c", "src/net/opence_player_state.c",
                    "src/net/opence_distributed.c", "src/net/dce_compact.c",
                    "tests/opence_world_create_retry_test.c")),
                "-lm", "-o", str(exe),
            ], check=True, timeout=60)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn(" 0 failures", run.stdout)
            print(run.stdout.strip())

    def test_reliable_replay_and_terminal_placeholders(self):
        self.fixture()

    def test_fast_math(self):
        self.fixture(["-ffast-math"])

    def test_sanitizers(self):
        self.fixture(["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])


if __name__ == "__main__":
    unittest.main()

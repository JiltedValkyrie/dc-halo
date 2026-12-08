"""Network version 42 compact kinds: the server's encoder (src/net/dce_compact.c) against the client decoders and world."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class CompactKinds(unittest.TestCase):
    def fixture(self, flags=()):
        if not CC:
            self.skipTest("needs host C compiler")
        host_cc.skip_unless_sanitizer(self, flags, CC)   # the sanitize variant needs a compiler that links libasan / libubsan
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "compact.exe"
            subprocess.run([host_cc.cc_for(flags, CC), "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                            "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"),
                            *(str(ROOT / p) for p in ("src/net/opence_world.c", "src/net/opence_player_state.c",
                                                      "src/net/opence_distributed.c", "src/net/dce_compact.c",
                                                      "tests/opence_compact_test.c")),
                            "-lm", "-o", str(exe)], check=True, timeout=60)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn(" 0 failures", run.stdout)
            print(run.stdout.strip())

    def test_round_trip_against_the_server_encoder(self):
        self.fixture()

    def test_fast_math(self):
        self.fixture(["-ffast-math"])

    def test_sanitizers(self):
        self.fixture(["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])


if __name__ == "__main__":
    unittest.main()

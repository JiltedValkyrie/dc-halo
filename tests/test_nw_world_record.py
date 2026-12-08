"""Review #239 B-4 (networking H1): the record callback's INVALID (an authority stop) ends the match through the world;
an unsupported record stays a soft drop. Host fixture (tests/opence_world_record_test.c); not native evidence."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def _sanitizer_links(cc):
    with tempfile.TemporaryDirectory() as tmp:
        src = Path(tmp) / "probe.c"; src.write_text("int main(void){return 0;}\n", encoding="utf-8")
        return subprocess.run([cc, "-fsanitize=address,undefined", str(src), "-o", str(Path(tmp) / "probe.exe")],
                              capture_output=True, timeout=60).returncode == 0


class WorldRecord(unittest.TestCase):
    def fixture(self, flags=()):
        if not CC:
            self.skipTest("needs host C compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "world-record.exe"
            subprocess.run([CC, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                            "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"),
                            *(str(ROOT / p) for p in ("src/net/opence_world.c", "src/net/opence_player_state.c",
                                                      "src/net/opence_distributed.c", "src/net/dce_compact.c",
                                                      "tests/opence_world_record_test.c")),
                            "-lm", "-o", str(exe)], check=True, timeout=60)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("opence_world_record: 0 failures", run.stdout)
            print(run.stdout.strip())

    def test_authority_stop_ends_the_world_and_unsupported_stays_soft(self):
        self.fixture()

    def test_fast_math(self):
        self.fixture(["-ffast-math"])

    def test_sanitizers(self):
        if not CC or not _sanitizer_links(CC):
            self.skipTest("no compiler on this machine links the AddressSanitizer / UBSan runtime")
        self.fixture(["-O1", "-g", "-fsanitize=address,undefined", "-fno-omit-frame-pointer"])


if __name__ == "__main__":
    unittest.main()

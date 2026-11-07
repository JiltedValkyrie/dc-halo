"""Actual native authority callbacks and lifecycle fixtures; no runtime claim."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class NativeAuthority(unittest.TestCase):
    def run_fixture(self, flags=()):
        if not CC:
            self.skipTest("needs a host C compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "opence_authority.exe"
            subprocess.run([CC, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                            "-I", str(ROOT / "src"),
                            str(ROOT / "src/net/copyleft/opence_distributed.c"),
                            str(ROOT / "src/net/copyleft/opence_authority.c"),
                            str(ROOT / "tests/opence_authority_test.c"), "-o", str(exe)],
                           check=True, timeout=90)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("opence_authority: 0 failures", run.stdout)
        print(run.stdout.strip())

    def test_authority_inventory_lifecycle_and_provenance(self):
        self.run_fixture()

    def test_fast_math_preserves_authority_guards(self):
        self.run_fixture(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])


if __name__ == "__main__":
    unittest.main()

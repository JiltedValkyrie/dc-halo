"""Bounded staging lifecycle only; no TLS, signature, WAN or UI claim."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]

class DirectoryRequest(unittest.TestCase):
    def test_lifecycle(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        if not cc:
            self.skipTest("requires host C compiler")
        host_cc.skip_unless_sanitizer(self, ["-fsanitize=address,undefined"], cc)
        with tempfile.TemporaryDirectory(prefix="dce-directory-") as tmp:
            exe = Path(tmp) / "request"
            subprocess.run([host_cc.cc_for(['-fsanitize'], cc), "-std=c11", "-Os", "-Wall", "-Wextra", "-Werror",
                            "-fsanitize=address,undefined", "-I", str(ROOT / "src"),
                            str(ROOT / "tests/directory_request_test.c"),
                            str(ROOT / "src/net/directory_request.c"),
                            str(ROOT / "src/net/directory_response.c"),
                            str(ROOT / "src/net/directory_listing.c"), "-o", str(exe)],
                           check=True, timeout=60)
            result = subprocess.run([str(exe)], text=True, capture_output=True, timeout=20)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("directory lifecycle passed", result.stdout)

if __name__ == "__main__":
    unittest.main()

"""F-HOST-LISTING: actual publisher worker, fake clock, modelled master."""
import os, shutil, subprocess, tempfile, unittest
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]

class HostListing(unittest.TestCase):
    def test_listing_lifetime(self):
        cc = shutil.which(os.environ.get("CC", "cc"))
        if not cc:
            self.skipTest("host C compiler required")
        with tempfile.TemporaryDirectory() as tmp:
            for extra in ([], ["-DDIRECTORY_CONSOLE_SETUP=1", "-Wno-missing-field-initializers"]):
                exe = Path(tmp)/("listing"+str(len(extra)))
                subprocess.run([cc, "-std=c11", "-O1", "-g", "-Wall", "-Wextra", "-Werror", *extra,
                    "-I"+str(ROOT/"tests/fixtures/directory_kos"), "-I"+str(ROOT/"src"),
                    str(ROOT/"tests/directory_host_listing_test.c"), str(ROOT/"src/net/directory_publish.c"),
                    "-o", str(exe)], check=True, capture_output=True, timeout=60)
                result = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
                self.assertEqual(result.returncode, 0, result.stdout+result.stderr)
                self.assertIn("host listing checks PASS", result.stdout)

if __name__ == "__main__": unittest.main()

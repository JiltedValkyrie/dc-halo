"""F-SIZE-PRINTF: src/dce_stdio.c prints the same bytes as a stream printf, on both streams, past each buffer edge.
The host C library stands in for newlib here; the Dreamcast link facts are pinned in FEATURE_GAPS.md."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which("gcc"), "needs host gcc")
class DceStdioTest(unittest.TestCase):
    def test_same_bytes_as_stream_printf(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "dce_stdio_test"
            subprocess.run(["gcc", "-std=gnu11", "-Wall", "-Wextra", "-Wno-format", "-O1", "-fno-builtin", "-DDCE_MULTIPLAYER=1",
                            str(ROOT / "tests/dce_stdio_test.c"), "-o", str(exe)], check=True)
            dce = subprocess.run([str(exe), "dce"], capture_output=True, check=True)
            lib = subprocess.run([str(exe), "lib"], capture_output=True, check=True)
        self.assertGreater(len(lib.stdout), 15000)
        self.assertEqual(dce.stdout, lib.stdout)
        self.assertEqual(dce.stderr, lib.stderr)

    def test_entry_points_only(self):
        src = (ROOT / "src/dce_stdio.c").read_text(encoding="utf-8")
        for entry in ("int vprintf(", "int printf(", "int fprintf("):
            self.assertIn(entry, src)
        self.assertNotIn("vfprintf(stream", src.replace("dce_stdio_vfprintf(stream", ""))


if __name__ == "__main__":
    unittest.main()

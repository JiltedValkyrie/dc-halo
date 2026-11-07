"""tools/check_disc_tail.py: a stage file ending within 32 B of a sector end fails unless its reader is guarded."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools" / "check_disc_tail.py"


class DiscTail(unittest.TestCase):
    def run_on(self, files):
        with tempfile.TemporaryDirectory() as d:
            for name, size in files.items():
                p = Path(d) / name
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_bytes(b"\0" * size)
            return subprocess.run([sys.executable, str(TOOL), d], capture_output=True, text=True)

    def test_exposed_file_fails(self):
        r = self.run_on({"map/new.bin": 2048 - 4})
        self.assertEqual(r.returncode, 1)
        self.assertIn("new.bin", r.stdout)

    def test_edge_is_exact(self):
        self.assertEqual(self.run_on({"a.bin": 2048 - 32}).returncode, 0)
        self.assertEqual(self.run_on({"a.bin": 2048 - 31}).returncode, 1)
        self.assertEqual(self.run_on({"a.bin": 2048}).returncode, 0)

    def test_guarded_readers_pass(self):
        r = self.run_on({"ratrace/sfx/sfx_index.bin": 30716, "bloodgulch/models.pak": 2191332, "hangemhigh/bsp/lockout.dcn": 8168})
        self.assertEqual(r.returncode, 0, r.stdout)

    def test_mp_disc_runs_it(self):
        self.assertIn("tools/check_disc_tail.py", (ROOT / "mk" / "mp.mk").read_text(encoding="utf8"))


if __name__ == "__main__":
    unittest.main()

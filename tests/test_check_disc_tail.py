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

    def test_the_native_manifest_collision_and_language_readers_are_guarded(self):   # #424 follow-up: by reader, any size the stage produces
        r = self.run_on({"damnation/pvp_manifest.bin": 2048 * 3 - 24, "bloodgulch/bsp/zanzibar.dcc": 2048 * 9 - 28, "lang_it_hud.bin": 2048 * 4 - 20,
                         "lang_ru.bin": 2048 * 23 - 1, "hangemhigh/bsp/x.dcc": 2048 - 1})
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertEqual(self.run_on({"a/lang_it.json": 2048 - 4}).returncode, 1)   # only the guarded readers' names

    def test_the_match_body_tag_pack_and_hosted_arena_readers_are_guarded(self):
        r = self.run_on({"wizard/spartan_f.bin": 2048 * 40 - 6, "chillout/tags.pak": 2048 * 9 - 4,
                         "bloodgulch/bsp/headlong.dco": 2048 - 24, "bloodgulch/mpnav_headlong.bin": 2048 * 5 - 20})
        self.assertEqual(r.returncode, 0, r.stdout)

    def test_a_reader_that_loses_the_guard_fails_the_check(self):
        sys.path.insert(0, str(ROOT / "tools"))
        import check_disc_tail
        self.assertEqual(check_disc_tail.reader_problems(), [])
        with tempfile.TemporaryDirectory() as d:
            for rel in check_disc_tail.READERS:
                p = Path(d) / rel
                p.parent.mkdir(parents=True, exist_ok=True)
                p.write_text("FILE *f = fopen(path, \"rb\");\n", encoding="utf-8")   # no discio_route.h, no disc_fopen
            self.assertEqual(len(check_disc_tail.reader_problems(d)), len(check_disc_tail.READERS))

    def test_mp_disc_runs_it(self):
        self.assertIn("tools/check_disc_tail.py", (ROOT / "mk" / "mp.mk").read_text(encoding="utf8"))


if __name__ == "__main__":
    unittest.main()

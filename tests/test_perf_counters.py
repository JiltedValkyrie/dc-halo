"""PERF_PLAN phase 0: the portable sim counters (src/perf_counters.h) and where the game code bumps them."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


def read(name):
    return (ROOT / name).read_text(encoding="utf8")


class PerfCountersTests(unittest.TestCase):
    def test_counters_share_one_instance_and_reset(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "perf_counters_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-I" + str(ROOT / "src"),
                            str(ROOT / "tests/perf_counters_test.c"), str(ROOT / "tests/perf_counters_other.c"),
                            "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_increment_sites(self):
        """Each counter has its call site; a refactor that drops one would blank a VERBOSE overlay row."""
        sites = {"src/gameplay.c": ["trace_sight", "trace_fire", "trace_proj"],
                 "src/ai.c": ["trace_steer", "trace_pick"],
                 "src/campaign.c": ["script_preds"],
                 "src/level.c": ["trace_move", "trace_player"]}
        for path, fields in sites.items():
            text = read(path)
            for field in fields:
                self.assertIn("PERF_ADD(%s)" % field, text, "%s lost PERF_ADD(%s)" % (path, field))

    def test_overlay_rows_and_gated_sampler(self):
        level = read("src/level.c")
        for row in ('"TRACE sight', '"COLL pt', '"CULL walks', '"SIM ai'):
            self.assertNotIn(row, level)   # the rows left with the old VERBOSE rows (KOS panel); the counters still count and snapshot per render
        self.assertIn("perf_counters_read_reset(&perf_frame);", level)
        self.assertIn("if(campaign_mode && show_stats) sample_resource_peaks();", level)


if __name__ == "__main__":
    unittest.main()

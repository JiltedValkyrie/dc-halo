"""SPAWN CAP: new bodies per tick refresh are capped; the rows, counts, loads, riders, runtime rows and FIREFIGHT are not."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
CAMPAIGN = (ROOT / "src/campaign.c").read_text(encoding="utf-8", errors="replace")
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")


class Rule(unittest.TestCase):
    def test_header(self):
        cc = shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)
        if not cc:
            self.skipTest("no gcc")
        env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "t.exe"
            subprocess.run([cc, "-std=c11", "-I", str(ROOT / "src"), str(ROOT / "tests/spawn_cap_test.c"), "-o", str(exe)], check=True, env=env)
            self.assertEqual(0, subprocess.run([str(exe)], capture_output=True, env=env).returncode)


class Wiring(unittest.TestCase):
    def test_only_the_tick_refresh_is_capped(self):
        self.assertEqual(1, len(re.findall(r"populate_capped\s*=\s*campaign_mode", LEVEL)))
        self.assertIn("populate_capped=campaign_mode&&!firefight_mode&&!cinema_mode;PROFILE_JOB(FP_ACTORS, populate_actors());populate_capped=0;", LEVEL)

    def test_exempt(self):
        self.assertIn("s->id>=campaign_package_spawns(&campaign) || candidates[j].d<0.0f || record_of", LEVEL.replace("had_record", "record_of"))

    def test_op_on_a_waiting_unit_is_not_lost(self):
        self.assertIn("if(populate_waiting && (e.type==CAMP_AI || e.type==CAMP_ACTOR || e.type==CAMP_ANIM || e.type==CAMP_VEHICLE)) populate_actors();", LEVEL)

    def test_waiting_is_derived(self):
        self.assertIn("populate_waiting=0;", LEVEL)   # every call starts over from the rows: a load, a revert and a BSP switch keep no queue
        self.assertNotIn("populate_waiting", (ROOT / "src/campaign.h").read_text(encoding="utf-8", errors="replace"))

    def test_counts_stay_at_the_ack(self):
        self.assertIn("bit_set(c->state.spawn_active,i,1);", CAMPAIGN)
        self.assertNotIn("spawn_cap", CAMPAIGN)


if __name__ == "__main__":
    unittest.main()

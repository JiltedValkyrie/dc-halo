"""Silent-failure guard: level.c campaign_events says so (one serial row) when an event type has no handler (src/camp_unhandled.h).
tests/camp_unhandled_test.c (host: which types, one row a type, the cap) and text pins on level.c."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


class CampUnhandled(unittest.TestCase):
    def test_host_model(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "camp_unhandled_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-I" + str(ROOT / "src"), str(ROOT / "tests/camp_unhandled_test.c"), "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("0 fails", run.stdout)
            self.assertIn("rows printed 4 (cap 4)", run.stdout)

    def test_wiring(self):
        self.assertIn('#include "camp_unhandled.h"', LEVEL)
        at = LEVEL.index("static int campaign_events(float dt) {")
        body = LEVEL[at:LEVEL.index("\n}\n", at)]
        self.assertIn("camp_unhandled_first(&camp_unhandled_seen,&camp_unhandled_rows,e.type)", body)
        self.assertIn(r'printf("CAMP event %lu unhandled\n"', body)
        self.assertLess(body.index("camp_unhandled_first("), body.index("campaign_ack(&campaign,e.id)<0) return -1;\n        if(e.type==CAMP_SPAWN && ai_data.storage)"))
        self.assertIn("camp_unhandled_seen = 0;", LEVEL)   # reset with the level's other row counters (aifire_map_reset)
        # the row is an error row: no QUIET / flood prefix may swallow it
        tier = (ROOT / "src" / "serial_tier.h").read_text(encoding="utf-8")
        self.assertIsNone(re.search(r'"CAMP ', tier))


if __name__ == "__main__":
    unittest.main()

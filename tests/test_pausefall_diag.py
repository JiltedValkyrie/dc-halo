"""#459 PAUSEFALL serial diagnostic: START while he is in the air prints three capped one-line rows (open, resume, the next two walking frames) and changes nothing else. Source pins, no suite."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace(chr(13) + chr(10), chr(10))


class PauseFall(unittest.TestCase):
    def test_rows_are_capped_and_event_driven(self):
        self.assertIn("#define PAUSEFALL_ROWS 24", LEVEL)
        rows = [m.start() for m in re.finditer(r'printf\("PAUSEFALL ', LEVEL)]
        self.assertEqual(len(rows), 3)   # open, resume, step
        for at in rows:
            line = LEVEL[LEVEL.rfind(chr(10), 0, at) + 1:LEVEL.index(chr(10), at)]
            self.assertIn("pausefall_rows++", line)   # every row counts against the cap
            self.assertTrue("pf_air" in line or "pausefall_probe" in line)

    def test_only_from_the_air_and_the_campaign(self):
        self.assertIn("const int pf_air = campaign_mode && !grounded && pausefall_rows < PAUSEFALL_ROWS;", LEVEL)
        self.assertIn("if (pausefall_probe && pausefall_rows < PAUSEFALL_ROWS) { pausefall_probe--;", LEVEL)

    def test_no_gameplay_state_written(self):
        # the rows read; only the two diagnostic counters change
        for name in ("pausefall_probe = 2;", "pausefall_rows++;", "pausefall_probe--;"):
            self.assertIn(name, LEVEL)
        i = LEVEL.index("const int pf_air")
        block = LEVEL[i:LEVEL.index("look_scale=0.4f+0.12f*ctl->look_sens;", i)]
        self.assertEqual(len(re.findall(r"\bfall_speed\s*=[^=]", block)), 0)
        self.assertEqual(len(re.findall(r"\bplayer_fall\s*=[^=]", block)), 0)
        self.assertEqual(len(re.findall(r"\bgrounded\s*=[^=]", block)), 0)


if __name__ == "__main__":
    unittest.main()

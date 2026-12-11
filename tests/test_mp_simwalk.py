"""Simulated bot walks (#586): tools/assets/mp_simwalk.py reads the rows of tests/mp_simwalk_probe.c; a booted play trace reader never takes them."""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import mp_playtrace  # noqa: E402
import mp_simwalk  # noqa: E402

LOG = """PLAYTRACE SIM v1 bodies 2 ticks 32 life 16 seed 1 h2 1 radius 0.200 speed 2.250
SE 00 0000 S
SE 01 0000 S
ST 00 0008 0010 0020 fff0 1
ST 00 0010 0018 0020 fff0 0
SE 00 0011 L
SE 00 0010 D
SE 00 0011 S
ST 00 0018 0100 0100 0000 1
ST 01 0008 0000 0000 0000 1
SIM END stuck 1 falls 0 hops 2 teleports 0""".splitlines()


class RowsApart(unittest.TestCase):
    def test_lives_and_counts(self):
        lives, end = mp_simwalk.parse_sim(LOG)
        self.assertEqual(sorted(lives), [0, 1])
        self.assertEqual(len(lives[0]), 2)   # a death, then a spawn: a new life
        s = lives[0][0][0]
        self.assertEqual([x[0] for x in s], [8, 16])
        self.assertEqual(s[0][1], (1.0, 2.0, -1.0))
        self.assertEqual((s[0][5], s[1][5]), (True, False))
        self.assertEqual(end, {"stuck": 1, "falls": 0, "hops": 2, "teleports": 0})

    def test_readers_refuse_each_other(self):
        with self.assertRaises(ValueError):
            mp_playtrace.parse_all(LOG)
        with self.assertRaises(ValueError):
            mp_simwalk.parse_sim([mp_playtrace.encode_sample(1, (0, 0, 0), 0, 0, 0, True)])


class SimWalkSmoke(unittest.TestCase):
    def test_probe_builds_and_lists_personas(self):
        with tempfile.TemporaryDirectory(dir=os.environ.get("TEMP")) as temp:
            try:
                exe = mp_simwalk.build_probe(Path(temp))
            except SystemExit as e:
                self.fail(f"{e}: {(Path(temp) / 'build.log').read_text(errors='replace')[-2000:]}")
            out = subprocess.run([str(exe), "personas"], capture_output=True, text=True, timeout=60,
                                 creationflags=mp_simwalk.NO_WINDOW if os.name == "nt" else 0)
        self.assertEqual(out.returncode, 0, out.stderr)
        rows = [r.split() for r in out.stdout.splitlines() if r.startswith("PERSONA ")]
        self.assertEqual(len(rows), mp_simwalk.PERSONAS)
        self.assertEqual(rows[2][6], "1")   # Ranger, the one camper (src/mp_bot.h)


if __name__ == "__main__":
    unittest.main()

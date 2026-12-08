"""CE fidelity G / V4 piece G1: the Ghost (OpenCE alien scout, vehicle type 4) on the src/vehicle.c mass point solver, on the host.

tests/vehicle_ghost_test.c drives the Ghost row of the already built assets_build/b30/vehicles.bin (palette type 6) on a synthetic flat / ramp / wall world:
rest on the hull, seat power ramp, hover height and force balance, top speeds (plain, jump held, strafe, diagonal, reverse), the yaw seek, the hull-contact
acceleration cut, upside down, air levelling, the driver leaving, a dead Ghost, the trace count and a random-input soak. The Warthog stays covered by
tests/test_vehicle.py, unchanged. docs/archive/feature/GHOST_DESIGN.md is the design; docs/archive/feature/VEHICLES.md "Ghost (V4)" the record.
"""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
B30 = ROOT / "assets_build/b30/vehicles.bin"
CC = shutil.which(os.environ.get("CC", "gcc"))
BASE = ["-std=gnu17", "-O2", "-Wall", "-Wextra", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include")]


@unittest.skipUnless(CC, "host compiler unavailable")
@unittest.skipUnless(B30.exists(), "b30 vehicles.bin not built")
class GhostSolverTests(unittest.TestCase):
    def run_flags(self, name, flags):
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / name
            subprocess.run([CC, *BASE, "-Werror", *flags, str(ROOT / "tests/vehicle_ghost_test.c"), "-lm", "-o", str(exe)], check=True, capture_output=True,
                           text=True)
            run = subprocess.run([str(exe), str(B30), name], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn(" 0 failures", run.stdout, run.stdout)
        return run.stdout

    def test_ghost_with_dc_math_flags(self):
        out = self.run_flags("ghost_fast", ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])
        print("\n" + out)
        top = float(re.search(r"speeds: top ([0-9.]+)", out).group(1))
        self.assertAlmostEqual(top, 0.2244, delta=0.002)

    def test_ghost_with_strict_math(self):
        self.run_flags("ghost_strict", [])


@unittest.skipUnless(CC, "host compiler unavailable")
@unittest.skipUnless(B30.exists(), "b30 vehicles.bin not built")
class WarthogIdentity(unittest.TestCase):
    """The Warthog's 3000 driven ticks (tests/vehicle_warthog_hash.c, no strafe input) hash to what the solver gave before G1 (measured 2026-10-22 against
    HEAD's vehicle.c of that day, the same on a30 and b30): the Ghost code moves the jeep by not one bit, with strict or DC fast math."""
    PINNED = {"strict": "4a5c40c0", "fast": "e718b119"}

    def hash_of(self, flags):
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "warthog_hash"
            subprocess.run([CC, *BASE, *flags, str(ROOT / "tests/vehicle_warthog_hash.c"), "-lm", "-o", str(exe)], check=True, capture_output=True, text=True)
            out = subprocess.run([str(exe), str(B30)], capture_output=True, text=True, check=True).stdout
        com = [float(x) for x in re.search(r"com (\S+) (\S+) (\S+)", out).groups()]
        self.assertGreater(abs(com[0]) + abs(com[1]), 1.0, out)   # it drove somewhere
        return re.search(r"warthog hash ([0-9a-f]{8})", out).group(1)

    def test_strict(self):
        self.assertEqual(self.hash_of([]), self.PINNED["strict"])

    def test_dc_fast_math(self):
        self.assertEqual(self.hash_of(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]), self.PINNED["fast"])


class GhostSourceRules(unittest.TestCase):
    """The G1 rules in the source: the sh-elf gcc ICE workarounds (own noinline functions), the OpenCE functions named, the departures written down."""

    def setUp(self):
        self.c = (ROOT / "src/vehicle.c").read_text()

    def test_noinline_and_named(self):
        self.assertRegex(self.c, r"__attribute__\(\(noinline\)\) int antigrav_force\(")
        self.assertRegex(self.c, r"__attribute__\(\(noinline\)\) void scout_magic\(")
        for cite in ("update_alien_scout_physics", "physics_compute_new :1007-1041", ":2356-2388", ":917-918", "units.c :6058-6098", "DEPARTURE D1",
                     "DEPARTURE D2"):
            self.assertIn(cite, self.c, cite)

    def test_scout_code_has_no_double_literals(self):
        """-m4-single: a double literal in the scout code would pull in the software double path on the SH4."""
        start = self.c.index("static inline shz_vec2_t scout_normalize2d(")
        body = self.c[start:self.c.index("physics_update_new for one jeep tick", start)]
        body += self.c[self.c.index("static __attribute__((noinline)) int antigrav_force("):self.c.index("static __attribute__((noinline)) void point_forces(")]
        code = re.sub(r"/\*.*?\*/", "", body, flags=re.S)
        doubles = [m.group(0) for m in re.finditer(r"(?<![\w.])\d+\.\d*(?:e-?\d+)?(?![\w])(?!f)", code)]
        self.assertEqual(doubles, [])


if __name__ == "__main__":
    unittest.main()

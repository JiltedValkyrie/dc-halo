"""Native crossplay vehicles (XP_VEHICLES): placement pick, riding resolution, seat steps, host poses. Host fixtures, not live gameplay evidence."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
from tests.test_mp_makefile import MAKE, dry, compiles  # noqa: E402


class NativeVehicles(unittest.TestCase):
    def run_vehicles(self, flags=()):
        if not CC:
            self.skipTest("needs a host C compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "opence_vehicles.exe"
            subprocess.run([CC, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-DDCE_XP_VEHICLES=1", *flags,
                            "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"),
                            str(ROOT / "src/net/opence_vehicles.c"), str(ROOT / "src/net/opence_world.c"),
                            str(ROOT / "src/net/opence_distributed.c"), str(ROOT / "src/net/dce_compact.c"),
                            str(ROOT / "src/net/opence_player_state.c"),
                            str(ROOT / "tests/opence_vehicles_test.c"), "-lm", "-o", str(exe)],
                           check=True, timeout=60)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn(" 0 failures", run.stdout)
        print(run.stdout.strip())

    def test_binding_rules(self):
        self.run_vehicles()

    def test_fast_math(self):
        self.run_vehicles(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])

    def capabilities(self, flags):
        """OPENCE_CONTENT_GAME_CAPABILITIES as the compiler sees it with these flags (the admission's game set)."""
        if not CC:
            self.skipTest("needs a host C compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "caps.exe"
            probe = Path(tmp) / "caps.c"
            probe.write_text('#include <stdio.h>\n#include "net/opence_content.h"\n'
                             'int main(void){printf("%u %u\\n",(unsigned)OPENCE_CONTENT_GAME_CAPABILITIES,(unsigned)OPENCE_CAP_VEHICLES);return 0;}\n')
            subprocess.run([CC, "-std=gnu11", *flags, "-I", str(ROOT / "src"), str(probe), "-o", str(exe)], check=True, timeout=60)
            caps, vehicles = map(int, subprocess.run([str(exe)], capture_output=True, text=True, timeout=30).stdout.split())
        return caps, vehicles

    def test_switch_is_off_by_default(self):
        # The vehicle capability stays out of the POC's game set unless XP_VEHICLES=1: admission refuses vehicle maps as before
        caps, vehicles = self.capabilities(["-DDCE_CHUPATHINGY_POC=1"])
        self.assertTrue(caps and not caps & vehicles)
        caps, vehicles = self.capabilities(["-DDCE_CHUPATHINGY_POC=1", "-DDCE_XP_VEHICLES=1"])
        self.assertTrue(caps & vehicles)

    @unittest.skipUnless(MAKE, "GNU make not found")
    def test_make_switch(self):
        # mk/mp.mk as make reads it (make -n on single objects, no KallistiOS needed)
        self.assertNotIn("-DDCE_XP_VEHICLES", compiles(dry("build/mp/level.o", None, "MP_CHUPATHINGY=1"))["build/mp/level.o"])
        self.assertIn("-DDCE_XP_VEHICLES=1", compiles(dry("build/mp/level.o", None, "MP_CHUPATHINGY=1", "XP_VEHICLES=1"))["build/mp/level.o"])
        for args in (("XP_VEHICLES=1",), ("MP_CHUPATHINGY=1", "XP_VEHICLES=2"), ("MP_CHUPATHINGY=1", "XP_VEHICLES=yes")):
            with self.subTest(args=args), self.assertRaises(AssertionError):
                dry("build/mp/level.o", None, *args)


if __name__ == "__main__":
    unittest.main()

"""QA autopilot (XP_QA_AUTOPILOT) scheduler against a model host; and the test-image-only switches. Host fixtures, not live gameplay."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
from tests.test_mp_makefile import MAKE, dry, compiles  # noqa: E402


class Autopilot(unittest.TestCase):
    def run_c(self, flags=()):
        if not CC:
            self.skipTest("needs a host C compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "xp_autopilot.exe"
            subprocess.run([CC, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", *flags, "-isystem", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "src"),
                            str(ROOT / "src/net/xp_autopilot.c"), str(ROOT / "tests/xp_autopilot_test.c"), "-lm", "-o", str(exe)],
                           check=True, timeout=60)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=30)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn(" 0 failures", run.stdout)
        print(run.stdout.strip().splitlines()[-1])

    def test_script_and_wander(self):
        self.run_c()

    def test_fast_math(self):
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])


@unittest.skipUnless(MAKE, "GNU make not found")
class TestImageSwitches(unittest.TestCase):
    """mk/mp.mk as make reads it (make -n on single objects, no KallistiOS needed): the switches stay out of a player build."""
    def test_off_by_default(self):
        for args in (("MP_CHUPATHINGY=1",), ("MP_CHUPATHINGY=1", "XP_VEHICLES=1"), ("MP_CHUPATHINGY=1", "NET_MODEM_DIAG=1")):
            with self.subTest(args=args):
                line = compiles(dry("build/mp/level.o", None, *args))["build/mp/level.o"]
                self.assertNotIn("-DDCE_XP_AUTOJOIN", line)
                self.assertNotIn("-DDCE_XP_QA_AUTOPILOT", line)
                menu = compiles(dry("build/mp/menu_net.o", None, *args))["build/mp/menu_net.o"]
                self.assertNotIn("-DDCE_XP_AUTOJOIN", menu)

    def test_refused_outside_a_test_image(self):
        for args in (("MP_CHUPATHINGY=1", "XP_AUTOJOIN=1"),                         # no NET_MODEM_DIAG: a player disc
                     ("MP_CHUPATHINGY=1", "XP_VEHICLES=1", "XP_QA_AUTOPILOT=1"),
                     ("NET_MODEM_DIAG=1", "XP_AUTOJOIN=1"),                          # no crossplay
                     ("MP_CHUPATHINGY=1", "NET_MODEM_DIAG=1", "XP_QA_AUTOPILOT=2")):   # the autopilot drives vehicles: XP_VEHICLES=1
            with self.subTest(args=args), self.assertRaises(AssertionError):
                dry("build/mp/level.o", None, *args)

    def test_on_in_a_test_image(self):
        args = ("MP_CHUPATHINGY=1", "NET_MODEM_DIAG=1", "XP_VEHICLES=1", "XP_AUTOJOIN=1", "XP_QA_AUTOPILOT=3")
        self.assertIn("-DDCE_XP_QA_AUTOPILOT=3", compiles(dry("build/mp/level.o", None, *args))["build/mp/level.o"])
        self.assertIn("-DDCE_XP_AUTOJOIN=1", compiles(dry("build/mp/menu_net.o", None, *args))["build/mp/menu_net.o"])
        self.assertIn("build/mp/xp_autopilot.o", compiles(dry("build/mp/xp_autopilot.o", None, *args)))


if __name__ == "__main__":
    unittest.main()

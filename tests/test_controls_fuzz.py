"""Host fuzz of src/controls.c (Lead's bug hunt 2026-11-14): CLASSIC + MOUSE, the wheel debounce, the FISHING ROD (EXP) layer and the #351 filter, dual-analog pads, hot-plug and a mouse with a rod,
under the UBSan trap build. tests/controls_fuzz_test.c checks values (finite, 0..1), no action pressed twice in a row by one hand, the rod's melee lockout, and nothing held / pressed / released
1 s after everything is let go. It found two bugs, both fixed and kept by tests/controls_test.c test_rod_layer: the rod's automatic level taken mid-swing (the view turned for good) and the
rod layer turning a mouse's or keyboard's melee into a grenade."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class ControlsFuzz(unittest.TestCase):
    def test_fuzz(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "fuzz.exe"
            flags = ["-std=c11", "-fasm", "-O1", "-Wall", "-Wextra", "-Werror", "-include", str(ROOT / "tests/host_no_dialogs.h"), "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include")]
            sources = [str(ROOT / "tests/controls_fuzz_test.c"), str(ROOT / "src/controls.c"), "-lm", "-o", str(exe)]
            build = subprocess.run([cc, *flags, "-fsanitize=undefined", "-fsanitize-trap=all", *sources], capture_output=True, text=True)
            if build.returncode != 0:   # a host gcc without the UBSan trap: the same checks without it
                build = subprocess.run([cc, *flags, *sources], capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=120)
            self.assertEqual(run.returncode, 0, run.stdout[-2000:] + run.stderr[-2000:])
            self.assertIn("controls_fuzz: 200000 frames, 0 failures", run.stdout)


if __name__ == "__main__":
    unittest.main()

"""#266 F-LOOK-SQUARE: the on-foot look input takes OpenCE's two steps (not a departure): a look stick's round gate is stretched to the square
(input_abstraction.c:543-554) and a pair past 0.1 on both axes is scaled so the larger reads 1 (player_control.c:1147-1172, look_scale). A full stick diagonal turns at
(yaw 1, pitch 1) as on CE; a pure push is unchanged. Keys / D-pad take the look_scale only. Mouse look and vehicle steering untouched."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8").replace("\r\n", "\n")


class LookSquareTests(unittest.TestCase):
    def test_on_the_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc or not (ROOT / "third_party/sh4zam/include").exists():
            self.skipTest("needs a host gcc and third_party/sh4zam")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "look_square_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/look_square_test.c"), *[str(ROOT / "src" / s) for s in ("aim.c", "gameplay.c", "weapon.c", "collision.c", "vehweapon.c")],
                            "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("look_square_test: ok", run.stdout)

    def test_cites_and_wiring(self):
        aim = read("src/aim.c")
        self.assertIn("input_abstraction.c:543-554", aim)
        self.assertIn("player_control.c:1147-1172", aim)
        level = read("src/level.c")
        self.assertEqual(level.count("aim_look_square(sq, "), 1)   # on-foot look only
        i = level.index("aim_look_square(sq, ")
        self.assertLess(i, level.index("pin *= pitch_sign;", i))   # before the pitch flip, on the stick's own axes
        self.assertLess(level.index("yin = sq[0]; pin = sq[1];", i) - i, 200)


if __name__ == "__main__":
    unittest.main()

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
        if not cc or not (ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include").exists():
            self.skipTest("needs a host gcc and third_party/SH4DER-PVR/third_party/sh4zam")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "look_square_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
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
        self.assertLess(level.index("yin = sq[0]; pin = sq[1];", i) - i, 260)
        self.assertIn("LOOK_DOWN)), look_diag_k);", level)

    def test_diagonal_blend_266_b3(self):
        """Her b3 boot: \"diagonal movement is now feeling like double speed. I am sure there is a sweetspot between the two.\" A blend k, 50 % shipped, a
        PARITYTEST-only DEBUG > TOOLS row (0 / 25 / 50 / 75 / 100 %, never saved) to find the number in one boot."""
        aim_h = read("src/aim.h")
        self.assertIn("#define AIM_LOOK_DIAG_K 0.5f", aim_h)
        self.assertIn("#define AIM_LOOK_DIAG_STEP 0.25f", aim_h)
        self.assertIn("look[0] = shz_lerpf(in[0], look[0], k);", read("src/aim.c"))   # SH4ZAM
        menu_h = read("src/menu.h")
        self.assertIn("#define VIDEO_LOOK_DIAG_PCT(step) (50 + 25 * (step))", menu_h)   # = 100 x (AIM_LOOK_DIAG_K + step x AIM_LOOK_DIAG_STEP)
        self.assertIn("int8_t look_diag;", menu_h)
        menu_c = read("src/menu.c")
        self.assertIn("m->video.look_diag = menu_dev_image && ", menu_c)   # a release image: 0, the shipped k
        self.assertIn("if (!menu_dev_image || accept || to < -2 || to > 2) return MENU_SILENT;", menu_c)
        self.assertNotIn("look_diag", read("src/settings.c"))   # never saved
        self.assertIn("look_diag_k = AIM_LOOK_DIAG_K + (video && menu_dev_image && !mp_mode ? (float)video->look_diag * AIM_LOOK_DIAG_STEP : 0.0f);", read("src/level.c"))
        note = "Stick look speed on a diagonal. 0% before, 100% the original. Not saved."
        self.assertIn(note, read("src/menu_draw.c"))
        self.assertLessEqual(len(note), 100)


if __name__ == "__main__":
    unittest.main()

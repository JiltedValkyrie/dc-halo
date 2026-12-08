"""#273: shz_expf (SH4ZAM's fasterpow2 bit trick, the same code on the SH-4: no backend branch) is up to 3.9 % off and reads 0.971 at 0, so time-based eases and decays
ran too fast or started off. src/dce_exp.h dce_expf (Pade (2,2) on x / 32, squared 5 times) takes over every TIME use: crt_filter degauss, flood_pop drag flight,
fx.c's per-tick 0.3 cut, level.c beam brightness and climb. Shapes (gaussians) keep shz_expf."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
HARNESS = r"""
#include <math.h>
#include <stdio.h>
#include "dce_exp.h"
int main(void) {
    double worst8 = 0.0, worst16 = 0.0, step_worst = 0.0, shz_step = 0.0;
    for (int i = -16000; i <= 16000; i++) {
        const float x = (float)i / 1000.0f;
        const double rel = fabs((double)dce_expf(x) / exp((double)x) - 1.0);
        if (rel > worst16) worst16 = rel;
        if (i >= -8000 && i <= 8000 && rel > worst8) worst8 = rel;
    }
    for (int i = 5; i <= 40; i++) {   /* a frame's x: 0.005 .. 0.04 */
        const float x = (float)i / 1000.0f;
        const double exact = 1.0 - exp(-(double)x);
        const double r = fabs((1.0 - (double)dce_expf(-x)) / exact - 1.0), s = (1.0 - (double)shz_expf(-x)) / exact;
        if (r > step_worst) step_worst = r;
        if (i == 10) shz_step = s;
    }
    printf("%.7f %.7f %.7f %.4f %.7f\n", worst8, worst16, step_worst, shz_step, (double)dce_expf(0.0f));
    return 0;
}
"""


@unittest.skipUnless(CC, "host compiler unavailable")
class Accuracy(unittest.TestCase):
    def test_against_libm(self):
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
            src.write_text(HARNESS)
            for flags in ([], ["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"]):
                subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", *flags, "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                                str(src), "-lm", "-o", str(exe)], check=True, capture_output=True, text=True)
                w8, w16, step, shz_step, at0 = map(float, subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split())
                self.assertLess(w8, 1e-4)        # 5e-5 measured
                self.assertLess(w16, 2e-3)       # 1.4e-3 measured at -16
                self.assertLess(step, 1e-3)      # a frame's step 1 - e^-x within 0.1 %
                self.assertGreater(shz_step, 3.0)   # the finding: shz_expf's step at x 0.01 is 3.6x too big
                self.assertEqual(at0, 1.0)


class Callers(unittest.TestCase):
    def test_time_uses_take_dce_expf(self):
        crt = (ROOT / "src/crt_filter.h").read_text(encoding="utf-8")
        self.assertIn('#include "dce_exp.h"', crt)
        self.assertIn("*amp = peak * dce_expf(-dt * (1.0f / CRT_DEGAUSS_TAU));", crt)
        self.assertIn("*wob = peak * 1.2f * dce_expf(-dt * (1.0f / CRT_DEGAUSS_WOB_TAU));", crt)
        flood = (ROOT / "src/flood_pop.c").read_text(encoding="utf-8")
        self.assertIn("float flp_decay(const fp_slot_t *s) { return dce_expf(-FP_DRAG * s->age); }", flood)
        fx = (ROOT / "src/fx.c").read_text(encoding="utf-8")
        self.assertIn("t->time_left *= dce_expf(dt * TICKS * -1.2039728f);", fx)
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("dce_expf(-shz_fmaxf(s - BEAM_HOLD_S, 0.0f) * (1.0f / BEAM_TAIL_S))", level)
        self.assertIn("(dce_expf(BEAM_FIRE_CURVE * tau * (1.0f / BEAM_FIRE_S)) - 1.0f)", level)
        eye = (ROOT / "src/eye_light.h").read_text(encoding="utf-8")
        self.assertNotIn("1.0f - shz_expf(", eye)   # #218 took the first-order step there

    def test_no_time_step_shz_expf_left(self):
        for f in ("src/crt_filter.h", "src/flood_pop.c", "src/fx.c", "src/eye_light.h"):
            text = (ROOT / f).read_text(encoding="utf-8")
            for bad in ("shz_expf(-dt", "shz_expf(-FP_DRAG", "shz_powf(0.3f, dt"):
                self.assertNotIn(bad, text, f)


if __name__ == "__main__":
    unittest.main()

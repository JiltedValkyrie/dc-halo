"""hud_layout.c hud_nav_place: the nav arrow scale uses shz_powf (Gouache 2026-11-08: invisible in motion). The host build of SH4ZAM's shz_powf against libm powf over the whole range of the
curve scale = powf(1 - distance / 15, 0.7) + 0.5: the largest size difference on a 32 px arrow stays within 1 px (measured about 0.83 px)."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r"""
#include <math.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>
int main(void) {
    double worst = 0.0;
    for (int i = 0; i <= 15000; i++) {
        const float distance = (float)i * 0.001f;
        const float x = 1.0f - distance * (1.0f / 15.0f);
        if (x <= 0.0f) continue;
        const double d = fabs((double)(shz_powf(x, 0.7f) + 0.5f) - (double)(powf(x, 0.7f) + 0.5f)) * 32.0;
        if (d > worst) worst = d;
    }
    printf("%.4f\n", worst);
    return 0;
}
"""


class NavArrowScale(unittest.TestCase):
    def test_the_source_uses_shz_powf(self):
        src = (ROOT / "src" / "hud_layout.c").read_text(encoding="utf-8")
        self.assertIn("shz_powf(1.0f - distance * (1.0f / 15.0f), 0.7f) + 0.5f", src)

    def test_the_largest_size_difference_is_within_one_pixel(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
            c.write_text(HARNESS, encoding="utf-8")
            subprocess.run([cc, "-std=gnu11", "-O2", "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c), "-lm", "-o", str(exe)], check=True)
            worst = float(subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout)
        self.assertLessEqual(worst, 1.0, f"the nav arrow size is {worst:.3f} px off")
        self.assertGreater(worst, 0.0)   # it is an approximation: the test would be vacuous if the two were equal


if __name__ == "__main__":
    unittest.main()

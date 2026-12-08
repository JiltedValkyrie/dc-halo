"""#375 (her d40 run: the Warthog hard-stops in the tunnel at x 249, nothing drawn there): d40f planes 1765 / 1767 are near-duplicates
0.0004 wu apart. hull() tested the far child at mid, EPS (0.002) on the near side, so that sliver read as solid: a phantom wall across the
lane. It now tests at the exact crossing, the way OpenCE starts the far child at t = -distance / dot (physics/collision_bsp.c
collision_bsp_test_vector_recursive). tests/collision_sliver_375_test.c: synthetic trees always, her spot when assets_build/d40 is built."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
D40F = ROOT / "assets_build/d40/bsp/d40f.dcc"
D40H = ROOT / "assets_build/d40/bsp/d40h.dcc"   # #395: the trench ramp
D40V = ROOT / "assets_build/d40/vehicles.bin"


class CollisionSliverTests(unittest.TestCase):
    def test_source_tests_the_far_child_at_the_crossing(self):
        text = (ROOT / "src/collision.c").read_text(encoding="utf-8")
        self.assertIn("float inv = shz_invf(d1 - d2), cross = d1 * inv;", text)
        self.assertIn("q = (dup ? d_on : dist(qp, mid)) >= 0 ? qn->front : qn->back;", text)   # only a near-duplicate plane is read at the crossing
        self.assertIn("const int dup = (par > FAR_PARALLEL || par < -FAR_PARALLEL) && a_on < FAR_BAND && a_on > FAR_TIE;", text)
        self.assertIn("if (!far_solid(far_child, pl, mid, on))", text)   # mid for the rest: an EPS graze goes on (the a30 bridge, tests/bridge_test.c)

    def test_slivers_pass_real_faces_hit(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "collision_sliver_375_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Dmemalign(a,n)=malloc(n)", "-I" + str(ROOT / "src"),
                            "-I" + str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/collision_sliver_375_test.c"),
                            str(ROOT / "src/vehicle.c"), "-lm", "-o", str(exe)], check=True)
            args = [str(exe)] + ([str(D40F), str(D40V), str(D40H) if D40H.exists() else ""] if D40F.exists() and D40V.exists() else [])
            run = subprocess.run(args, capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("0 fails", run.stdout)
            self.assertNotIn("FAIL", run.stdout)


if __name__ == "__main__":
    unittest.main()

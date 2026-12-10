"""#77 the Halo 2 gravity lifts (src/mp_lift.h, src/mp_h2_lifts.h; DEPARTURE: Havok phantoms, no CE source; FEATURE_GAPS F-MP-LIFT). The header is the exporter's output for
the three maps; a host ride under the port's gravity carries a body up each lift and out of it; the hooks sit in the MP ELF only. Run: python -m unittest tests.test_mp_lift"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import export_netgame_h2 as h2  # noqa: E402

RIDE = r"""
#include <stdio.h>
#include "mp_h2_lifts.h"
int main(void) {
    for (unsigned i = 0; i < MP_H2_LIFT_COUNT; i++) {
        const mp_lift_t *l = &mp_h2_lifts[i];
        if (l->dir[2] < 0.9f) continue;   /* the ride starts in the upward shapes */
        unsigned map = 0;
        while (mp_h2_lift_first[map + 1] <= i) map++;
        const mp_lift_t *rows = &mp_h2_lifts[mp_h2_lift_first[map]];
        const unsigned n = mp_h2_lift_first[map + 1] - mp_h2_lift_first[map];
        float feet[3], vel[3] = { 0.0f, 0.0f, 0.0f }, top = 0.0f, dv[3];
        for (int k = 0; k < 3; k++) feet[k] = l->a[k];
        if (l->kind == MP_LIFT_BOX) feet[2] -= l->half[2] - 0.05f;
        feet[2] -= MP_LIFT_BODY_CENTRE - 0.05f;
        feet[0] += 0.2f;   /* off the axis: the pull (or none) must not throw him out of the side */
        const float start = feet[2];
        top = start;
        int inside = 0, out_at = -1;
        for (int t = 0; t < 300; t++) {   /* 10 s at 30 Hz */
            if (mp_lift_push(rows, n, feet, vel, 1.0f / 30.0f, dv)) { inside++; for (int k = 0; k < 3; k++) vel[k] += dv[k]; }
            else if (out_at < 0 && inside) out_at = t;
            vel[2] -= 3.2087f / 30.0f;   /* BIPMOVE_GRAVITY 0.0035651792 wu/tick^2 */
            for (int k = 0; k < 3; k++) feet[k] += vel[k] / 30.0f;
            if (feet[2] > top) top = feet[2];
            if (out_at >= 0) break;
        }
        printf("%u %u %d %d %.3f\n", i, map, inside, out_at, top - start);
    }
    return 0;
}
"""


class MpLiftTest(unittest.TestCase):
    def test_header_matches_maps(self):
        import h2map
        if not all(h2map.find_map(n + ".map") for n in h2.H2_MAPS):
            self.skipTest("Halo 2 maps not extracted")
        self.assertEqual((ROOT / "src" / "mp_h2_lifts.h").read_text(), h2.lifts_header(h2.map_lifts()))

    def test_rows(self):
        text = (ROOT / "src" / "mp_h2_lifts.h").read_text()
        self.assertIn("#define MP_H2_LIFT_COUNT 26", text)
        self.assertIn("mp_h2_lift_first[9] = { 0, 5, 7, 13, 13, 21, 26, 26, 26 }", text)   # midship 5 (2 power, 3 pillar), lockout 2 (tube, top), cyclotron 6 (3 lifts x up + lateral), zanzibar 0, foundation 8, colossus 5

    def test_quat_forward(self):
        f = h2.quat_forward((0.0, 0.7071068, 0.0, -0.7071068))   # lockout lower_lift_direction: straight up
        self.assertAlmostEqual(f[2], 1.0, places=5)
        f = h2.quat_forward((-0.183, 0.683, -0.183, -0.683))   # cyclotron hvac_lift_short up marker
        self.assertAlmostEqual(f[2], 1.0, places=2)

    def test_ride(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc not installed")
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / "ride.c", Path(tmp) / "ride.exe"
            src.write_text(RIDE)
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(src), "-o", str(exe), "-lm"], check=True, capture_output=True)
            out = subprocess.run([str(exe)], check=True, capture_output=True, text=True).stdout.split("\n")
        rides = [tuple(float(x) for x in r.split()) for r in out if r.strip()]
        self.assertEqual(len(rides), 14)   # midship 5, lockout 1, cyclotron 3, foundation 5 upward shapes (the 4 Colossus columns point down)
        for i, _map, inside, out_at, rise in rides:
            self.assertGreater(out_at, 0, f"row {int(i)}: never left the lift")
            self.assertGreater(rise, 0.9, f"row {int(i)}: rose only {rise:.2f} wu")

    def test_hooks_mp_only(self):
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        for m in re.finditer(r"mp_lift_push\(", level):
            head = level[:m.start()]
            self.assertGreater(head.rfind("#if DCE_MULTIPLAYER"), head.rfind("#else\n#define mp_mode 0") if "#define mp_mode 0" in head else -1)
        self.assertEqual(level.count("mp_lift_push("), 3)   # the human, a remote human, a bot
        mover = (ROOT / "src" / "actor_mover.c").read_text(encoding="utf-8")
        self.assertRegex(mover, r"#if DCE_MULTIPLAYER\nstatic body_t \*ai_body")


if __name__ == "__main__":
    unittest.main()

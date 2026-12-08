"""#164 a dead body lies in its slope (her b8 MP report: bodies partly sunk into the floor). OpenCE units/bipeds.c:3172-3200 (pre-deadplane-snapfacing): a dead biped
that is not airborne turns its up and forward about up x ground normal onto the ground plane's normal. src/level.c corpse_ground_tilt (one down trace under the
origin at the body's start and after each slide tick) and corpse_rotation (rotation(yaw) turned by the slot's tilt) do it for every body: kills, the player's,
the scenario's placed bodies. A host harness runs the real corpse_rotation text from level.c over sh4zam."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def function(name):
    start = LEVEL.index(name)
    return LEVEL[start:LEVEL.index("\n}\n", start) + 3]


HARNESS = r'''
#include <math.h>
#include <stdio.h>
#include <sh4zam/shz_sh4zam.h>
#define CORPSE_MAX 16
static shz_quat_t corpse_tilt[CORPSE_MAX];
%(rotation)s
%(corpse_rotation)s
static int near(float a, float b) { return fabsf(a - b) < 1e-4f; }
int main(void) {
    float r[9], flat[9];
    /* flat floor (identity) and a slot no body set (all zero): the plain yaw */
    corpse_tilt[0] = shz_quat_identity();
    corpse_rotation(0, 0.7f, r); rotation(0.7f, 0.0f, 0.0f, flat);
    for (int i = 0; i < 9; i++) if (!near(r[i], flat[i])) { puts("identity changed the yaw"); return 1; }
    corpse_rotation(1, 0.7f, r);
    for (int i = 0; i < 9; i++) if (!near(r[i], flat[i])) { puts("an unset slot changed the yaw"); return 1; }
    /* a 20 degree slope rising to +x: up (the third column) becomes the floor normal, forward stays in the slope plane, the yaw about it is kept */
    const float s = sinf(0.349066f), c = cosf(0.349066f);
    corpse_tilt[2] = shz_quat_from_rotated_axis(shz_vec3_init(0, 0, 1), shz_vec3_init(-s, 0, c));
    for (int k = 0; k < 8; k++) {
        const float yaw = k * 0.785398f;
        corpse_rotation(2, yaw, r);
        if (!near(r[2], -s) || !near(r[5], 0.0f) || !near(r[8], c)) { printf("up not the normal at yaw %f\n", yaw); return 1; }
        const float dot = r[0] * -s + r[6] * c + r[3] * 0.0f;
        if (!near(dot, 0.0f)) { printf("forward off the slope at yaw %f\n", yaw); return 1; }
        const float len = sqrtf(r[0] * r[0] + r[3] * r[3] + r[6] * r[6]);
        if (!near(len, 1.0f)) { puts("not a rotation"); return 1; }
        /* OpenCE rotate_vector_about_axis(forward, up x n, sin, cos): axis (0, -1, 0), 20 degrees; Rodrigues of (cos yaw, sin yaw, 0) is (cos yaw c, sin yaw, cos yaw s) */
        if (!near(r[0], cosf(yaw) * c) || !near(r[3], sinf(yaw)) || !near(r[6], cosf(yaw) * s)) { printf("forward not OpenCE's at yaw %f\n", yaw); return 1; }
    }
    /* a body lying along its forward 0.35 wu (the MP Chief death clips' reach, bloodgulch antr) on that slope: the far end sits on the slope, not 0.13 wu in it */
    corpse_rotation(2, 3.14159265f, r);
    const float tip_z = r[6] * 0.35f, floor_z = -0.35f * s / c;   /* x = r[0] * 0.35 = -0.35 cos: the floor there is (x) tan(20) */
    if (!near(tip_z, r[0] * 0.35f * s / c)) { puts("tip not on the slope"); return 1; }
    (void)floor_z;
    puts("ok");
    return 0;
}
'''


class Tilt(unittest.TestCase):
    def test_harness(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / "h.c").write_text(HARNESS.replace("%(rotation)s", function("static void rotation(float yaw, float pitch, float roll, float *r) {"))
                                     .replace("%(corpse_rotation)s", function("static void corpse_rotation(int slot, float yaw, float *r) {")), encoding="utf-8")
            exe = tmp / "h.exe"
            build = subprocess.run([cc, "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(tmp / "h.c"), "-lm", "-o", str(exe)],
                                   capture_output=True, text=True)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("ok", run.stdout)

    def test_wiring(self):
        self.assertIn("static shz_quat_t corpse_tilt[CORPSE_MAX];", LEVEL)
        tilt = function("static void corpse_ground_tilt(int slot, const float pos[3]) {")
        self.assertIn("corpse_tilt[slot] = shz_quat_identity();", tilt)   # no floor found: upright
        self.assertIn("coll_trace(top, bottom, 0.0f, &t)", tilt)
        self.assertIn("|| !finite_f32(t.normal[0]) || !finite_f32(t.normal[1]) || !finite_f32(t.normal[2])", tilt)   # F-B10-CORPSE-TILT-NAN: a NaN normal stays upright
        self.assertIn("|| t.normal[2] < CORPSE_TILT_MIN_UP || t.normal[2] > 0.99999f) return;", tilt)
        self.assertIn("shz_quat_from_rotated_axis(", tilt)
        self.assertIn("corpse_ground_tilt(cs, corpse_pool.c[cs].pos);   /* #164 */", function("static int body_start("))
        self.assertIn("corpse_ground_tilt(cs,corpse_pool.c[cs].pos);", function("static int placed_body_add("))
        self.assertIn("corpse_ground_tilt(i, c->pos);", function("static void corpse_tick(uint32_t now) {"))
        self.assertIn("corpse_rotation(s,c->yaw,p->r);", LEVEL)
        self.assertNotIn("rotation(c->yaw,0,0,p->r)", LEVEL)
        self.assertIn("corpse_tilt[destination]=corpse_tilt[corpse];", LEVEL)   # the player's body handed to its retired actor keeps its tilt
        death = function("static int actor_death_start(")
        self.assertIn("amove_airborne((unsigned)slot)", death)   # only an airborne kill is put on the floor
        self.assertIn("body_start(m, a->id, 0, body_pos,", death)


if __name__ == "__main__":
    unittest.main()

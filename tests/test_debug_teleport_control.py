"""DEBUG TELEPORT to a control (Lead 11-07, b5: Parity's keyboard driver cannot steer 70+ wu): TELEPORT TO CLUSTER's picks past the rooms are this BSP's bound device controls;
src/level.c debug_control_pick / debug_teleport_control, sliced and compiled on the host over stub devices and a stub floor.
The c10 lift_b control (-16.4 20.6 2.6), front marker toward -x, into the open lift shaft (b5 boot: "no floor", the player in the air); the floor (1.9) is on its +y side only
(c10_interiorc.dcc probe, Senior 11-07): front, either side, then behind, the first with a floor: the player stands on +y inside the offer's reach (#54, b11: 1.2 wu stood
outside lift_d_cont_a's 0.80 wu; now 0.7 x (bound radius 0.35 + DEVICE_BIPED_RADIUS 0.45) = 0.56 wu), facing it (yaw -90), pitch level.
The a30_a control (-178 20.1 35), no front marker, the machine faces +y over the open bridge gap (b5: stood in the air, fell 5.8 s, died): no column floor, so the
nearest cluster floor within 6 wu. A control with floor only under itself stands there. A control with no floor within 6 wu: the row, the player not moved.
Never in the air (Lead 11-07). An unbound control (another BSP) is no pick.
#86 #87 (b14 c10 lift_d: the stand was the floor beside the platform, the panel rose without the player): a machine top under a side point comes first (another device than
the control; a top facing up), so the player stands ON the platform the control rides.
Dev images only (START_POINT_TOOLS), so a release level.o is unchanged."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
DRAW = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8", errors="replace")


def function(text, signature):
    start = text.index(signature)
    depth, i = 0, text.index("{", start)
    while True:
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
        if depth == 0:
            return text[start:i]


PROGRAM = r"""
#include <math.h>
#include <sh4zam/shz_sh4zam.h>
#include "atan2_refined.h"
#include <stdint.h>
#include <stdio.h>
#define DEVICE_NAMES 64
#define COLL_RADIUS 0.2f
#define DEVICE_BIPED_RADIUS 0.45f
typedef struct { float centre[3], forward[3], bound_radius; } device_t;
static struct { device_t dev[DEVICE_NAMES]; } devices;
typedef struct { uint32_t id; uint8_t bound, has_front; float front[3]; } device_control_t;
static struct { uint32_t count; device_control_t c[6]; } device_controls;
static float cam[3], yaw, pitch, player_fall, walk_vel[2], player_head = 1.0f;
static int player_grounded, player_vehicle = -1, left_seat;
static float cluster_lo[2][3], cluster_hi[2][3];
static int campaign_mode = 1;
static float devices_trace_hit(const void *d, const float a[3], const float b[3], float radius, float normal[3], int *hit_id) {   /* a lift platform (device 13, top z 0) round (60, 0), the panel 12 on it */
    (void)d; (void)radius; (void)b;
    normal[0] = normal[1] = 0.0f; normal[2] = 1.0f; *hit_id = -1;
    if (fabsf(a[0] - 60.0f) < 0.05f && fabsf(a[1]) < 0.05f) { *hit_id = 12; return 0.2f; }   /* the panel itself: never a stand */
    if (fabsf(a[0] - 60.0f) < 1.0f && fabsf(a[1]) < 1.0f) { *hit_id = 13; return a[2] / 4.0f; }
    return 1.0f;
}
static uint32_t counts[2] = { 0, 2 };
static float coll_eye_offset(float head) { return 0.42f * head; }
static int coll_loaded(void) { return 1; }
static void vehicle_player_leave(void) { left_seat++; player_vehicle = -1; }
static int start_floor_column(float x, float y, float top, float bottom, float *floor_z) {
    if (x > -30.0f && y > 21.0f && 1.9f <= top && 1.9f >= bottom) { *floor_z = 1.9f; return 1; }   /* c10 lift_b: floor north of the control, shaft south, wall east */
    if (fabsf(x + 50.0f) < 0.01f && fabsf(y) < 0.01f) { *floor_z = 2.0f; return 1; }   /* a floor under the control only */
    return 0;
}
static int start_floor_pick(const float feet[3], const float (*lo)[3], const float (*hi)[3], int n, float out[3]) {   /* one cluster floor near a30_a, one far from the lone control */
    (void)lo; (void)hi; (void)n;
    if (feet[0] < -170.0f) { out[0] = -176.0f; out[1] = 24.0f; out[2] = 34.0f; return 0; }
    out[0] = feet[0] + 10.0f; out[1] = feet[1]; out[2] = feet[2]; return 1;
}
@DEFINE@
@BODY@
int main(void) {
    device_controls.count = 5;
    device_controls.c[0].id = 9;   /* another BSP: not bound, no pick */
    device_controls.c[1].id = 5; device_controls.c[1].bound = 1; device_controls.c[1].has_front = 1;
    device_controls.c[1].front[0] = -1.0f;   /* lift_b_cont_a, its front marker toward -x: the shaft */
    devices.dev[5].centre[0] = -16.4f; devices.dev[5].centre[1] = 20.6f; devices.dev[5].centre[2] = 2.6f; devices.dev[5].bound_radius = 0.35f;
    device_controls.c[2].id = 7; device_controls.c[2].bound = 1;   /* a30_a bridge control: no front marker */
    devices.dev[7].centre[0] = -178.0f; devices.dev[7].centre[1] = 20.1f; devices.dev[7].centre[2] = 35.0f; devices.dev[7].forward[1] = 1.0f;
    device_controls.c[3].id = 8; device_controls.c[3].bound = 1;   /* floor under it only */
    devices.dev[8].centre[0] = -50.0f; devices.dev[8].centre[2] = 2.6f; devices.dev[8].forward[0] = 1.0f;
    device_controls.c[4].id = 11; device_controls.c[4].bound = 1;   /* no floor within 6 wu */
    devices.dev[11].centre[0] = 100.0f; devices.dev[11].centre[2] = 5.0f; devices.dev[11].forward[0] = 1.0f;
    printf("picks %d %d %d %d %d\n", debug_control_pick(0), debug_control_pick(1), debug_control_pick(2), debug_control_pick(3), debug_control_pick(4));
    player_vehicle = 2; yaw = 2.0f; pitch = 0.4f; walk_vel[0] = 3.0f; player_fall = 5.0f;
    debug_teleport_control(debug_control_pick(0));
    printf("%.2f %.2f %.2f %.2f %.2f %.2f %d %.1f %.1f\n", cam[0], cam[1], cam[2], yaw, pitch, walk_vel[0], left_seat, player_fall, (float)player_grounded);
    debug_teleport_control(debug_control_pick(1));
    printf("%.2f %.2f %.2f %.2f %.2f\n", cam[0], cam[1], cam[2], yaw * 57.29578f, pitch);
    debug_teleport_control(debug_control_pick(2));
    printf("%.2f %.2f %.2f\n", cam[0], cam[1], cam[2]);
    player_vehicle = 3; yaw = 1.0f;
    debug_teleport_control(debug_control_pick(3));
    printf("%.2f %.2f %.2f %.2f %d\n", cam[0], cam[1], cam[2], yaw, player_vehicle);
    device_controls.count = 6;   /* #86 #87: a lift panel on its platform */
    device_controls.c[5].id = 12; device_controls.c[5].bound = 1; device_controls.c[5].has_front = 1; device_controls.c[5].front[0] = 1.0f;
    devices.dev[12].centre[0] = 60.0f; devices.dev[12].centre[2] = 1.0f; devices.dev[12].bound_radius = 0.35f;
    debug_teleport_control(debug_control_pick(4));
    printf("%.2f %.2f %.2f\n", cam[0], cam[1], cam[2]);
    return 0;
}
"""


def tools_block():
    start = LEVEL.index("#define DEBUG_CONTROL_STAND_WU")
    return LEVEL[start:LEVEL.index("#endif", start)]


@unittest.skipUnless(CC, "needs a host compiler")
class TeleportToControl(unittest.TestCase):
    def test_stands_in_front_on_the_floor_facing_it(self):
        block = tools_block().replace("int menu_debug_control_first = -1, menu_debug_control_count;", "")
        define, body = block.split("\n", 1)
        src = PROGRAM.replace("@DEFINE@", define).replace("@BODY@", body)   # the facing's refined atan2: atan2_refined.h in PROGRAM
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "control.c", Path(tmp) / "control.exe"
            c.write_text(src, encoding="utf-8")
            subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c), "-lm", "-o", str(exe)], check=True)
            lines = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.splitlines()
        rows = [l for l in lines if l.startswith("DEBUG TELEPORT:")]
        out = [l for l in lines if not l.startswith("DEBUG TELEPORT:")]
        self.assertEqual(out[0], "picks 1 2 3 4 -1")   # the unbound control is skipped
        x, y, z, yaw, pitch, vel, left, fall, grounded = map(float, out[1].split())
        eye = 0.1 + 0.2 + 0.42
        self.assertAlmostEqual(x, -16.4, places=2)   # front (-x) and the -y side have no floor: the +y side, before the back
        self.assertAlmostEqual(y, 21.16, places=2)   # 0.56 wu: inside the 0.80 wu reach (devices.c device_control_examine)
        self.assertAlmostEqual(z, 1.9 + eye, places=2)   # on the floor under the stand spot
        self.assertAlmostEqual(yaw, -1.57, places=2)   # facing the control (-y)
        self.assertEqual((pitch, vel, left, fall, grounded), (0.0, 0.0, 1.0, 0.0, 0.0))   # level, still, out of the seat
        x, y, z, deg, pitch = map(float, out[2].split())
        self.assertEqual((x, y), (-176.0, 24.0))   # no column floor round the a30_a control: the cluster floor 4.5 wu off
        self.assertAlmostEqual(z, 34.0 + eye, places=2)
        self.assertAlmostEqual(deg, -117.15, places=1)   # facing the control
        x, y, z = map(float, out[3].split())
        self.assertEqual((x, y), (-50.0, 0.0))   # the floor under the control
        self.assertAlmostEqual(z, 2.0 + eye, places=2)
        x, y, z, yaw, vehicle = out[4].split()
        self.assertEqual((x, y, yaw, vehicle), ("-50.00", "0.00", "1.00", "3"))   # no floor within 6 wu: not moved, still in the seat, facing kept
        self.assertEqual(rows, ["DEBUG TELEPORT: control 1 (name 5) at -16.4 20.6 2.6, stand -16.4 21.2 1.9 (floor, right side)",
                                "DEBUG TELEPORT: control 2 (name 7) at -178.0 20.1 35.0, stand -176.0 24.0 34.0 (cluster floor)",
                                "DEBUG TELEPORT: control 3 (name 8) at -50.0 0.0 2.6, stand -50.0 0.0 2.0 (floor under it)",
                                "DEBUG TELEPORT: control 4 (name 11) at 100.0 0.0 5.0: no floor within 6 wu, not moved",
                                "DEBUG TELEPORT: control 5 (name 12) at 60.0 0.0 1.0, stand 60.6 0.0 0.0 (machine top)"])
        x, y, z = map(float, out[5].split())
        self.assertAlmostEqual(x, 60.56, places=2)   # the front stand point, on the platform (device 13), not the panel
        self.assertAlmostEqual(z, 0.0 + eye, places=2)
        self.assertNotIn("control height", tools_block())   # never the air

    def test_picks_follow_the_rooms_on_dev_images_only(self):
        frame = function(LEVEL, "static void debug_teleport_frame(void) {")
        gate = frame.index("#if START_POINT_TOOLS")
        self.assertLess(gate, frame.index("if (menu_debug_pick >= menu_debug_clusters) menu_debug_pick = 0;"))
        block = frame[gate:frame.index("#endif", gate)]
        self.assertIn("menu_debug_control_first = menu_debug_clusters; menu_debug_clusters += menu_debug_control_count; menu_debug_cluster_valid = debug_pick_ok;", block)
        self.assertIn("if (i >= 0 && !cinematic_on && !gameplay.player.dead) { SKULL_CHEAT_SRC(3); prf_cheat(&profile); debug_teleport_control(i); }", block)   # as the cluster jump; #23 locks the profile
        self.assertRegex(LEVEL, r"#if START_POINT_TOOLS\n/\* TELEPORT TO CLUSTER, the control picks")
        self.assertIn("#if SHADERS_TEST || START_POINT_TOOLS\nstatic int debug_pick_ok(int c)", LEVEL)
        self.assertEqual(LEVEL.count("debug_teleport_control(i);"), 1)

    def test_menu_names_the_control_picks(self):
        row = DRAW[DRAW.index('*label = "TELEPORT TO CLUSTER";'):]
        row = row[:row.index("break;\n        case VROW_TOOL_NEXT:")]
        self.assertIn('#if SERIAL_VERBOSE\n            if (menu_debug_control_first >= 0 && menu_debug_pick >= menu_debug_control_first) {', row)
        self.assertIn('"< CONTROL %d OF %d >", menu_debug_pick - menu_debug_control_first + 1, menu_debug_control_count', row)
        control = row[row.index("#if SERIAL_VERBOSE"):row.index("#endif")]
        self.assertIn('*note = "A stands you in front of the control when you resume.";', control)   # Parity 11-07: the room note is wrong on a control pick
        self.assertLessEqual(len("A stands you in front of the control when you resume."), 60)
        self.assertTrue(re.search(r"#if SERIAL_VERBOSE\nextern int menu_debug_control_first, menu_debug_control_count;", DRAW))


if __name__ == "__main__":
    unittest.main()

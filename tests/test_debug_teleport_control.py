"""DEBUG TELEPORT to a control (Lead 11-07, b5: Parity's keyboard driver cannot steer 70+ wu): TELEPORT TO CLUSTER's picks past the rooms are this BSP's bound device controls;
src/level.c debug_control_pick / debug_teleport_control, sliced and compiled on the host over stub devices and a stub floor.
The c10 lift_b control (-16.4 20.6 2.6), front marker toward -x: the player stands 1.2 wu in front, on the floor under that spot (1.9), facing it (yaw 0), pitch level.
The a30_a control (-178 20.1 35), no front marker, the machine faces +y, no floor in reach: the stand keeps the control's own height. An unbound control (another BSP) is no pick.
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
#include <stdint.h>
#include <stdio.h>
#define DEVICE_NAMES 64
#define COLL_RADIUS 0.2f
typedef struct { float centre[3], forward[3]; } device_t;
static struct { device_t dev[DEVICE_NAMES]; } devices;
typedef struct { uint32_t id; uint8_t bound, has_front; float front[3]; } device_control_t;
static struct { uint32_t count; device_control_t c[4]; } device_controls;
static float cam[3], yaw, pitch, player_fall, walk_vel[2], player_head = 1.0f;
static int player_grounded, player_vehicle = -1, left_seat;
static float coll_eye_offset(float head) { return 0.42f * head; }
static int coll_loaded(void) { return 1; }
static void vehicle_player_leave(void) { left_seat++; player_vehicle = -1; }
static int start_floor_column(float x, float y, float top, float bottom, float *floor_z) {   /* one floor slab: the c10 shaft room at z 1.9 */
    (void)y;
    if (x > -30.0f && 1.9f <= top && 1.9f >= bottom) { *floor_z = 1.9f; return 1; }
    return 0;
}
@DEFINE@
@BODY@
int main(void) {
    device_controls.count = 3;
    device_controls.c[0].id = 9;   /* another BSP: not bound, no pick */
    device_controls.c[1].id = 5; device_controls.c[1].bound = 1; device_controls.c[1].has_front = 1;
    device_controls.c[1].front[0] = -1.0f;   /* lift_b_cont_a, its front marker toward -x */
    devices.dev[5].centre[0] = -16.4f; devices.dev[5].centre[1] = 20.6f; devices.dev[5].centre[2] = 2.6f;
    device_controls.c[2].id = 7; device_controls.c[2].bound = 1;   /* a30_a bridge control: no front marker */
    devices.dev[7].centre[0] = -178.0f; devices.dev[7].centre[1] = 20.1f; devices.dev[7].centre[2] = 35.0f; devices.dev[7].forward[1] = 1.0f;
    printf("picks %d %d %d\n", debug_control_pick(0), debug_control_pick(1), debug_control_pick(2));
    player_vehicle = 2; yaw = 2.0f; pitch = 0.4f; walk_vel[0] = 3.0f; player_fall = 5.0f;
    debug_teleport_control(debug_control_pick(0));
    printf("%.2f %.2f %.2f %.2f %.2f %.2f %d %.1f %.1f\n", cam[0], cam[1], cam[2], yaw, pitch, walk_vel[0], left_seat, player_fall, (float)player_grounded);
    debug_teleport_control(debug_control_pick(1));
    printf("%.2f %.2f %.2f %.2f %.2f\n", cam[0], cam[1], cam[2], yaw * 57.29578f, pitch);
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
        src = PROGRAM.replace("@DEFINE@", define).replace("@BODY@", body)
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "control.c", Path(tmp) / "control.exe"
            c.write_text(src, encoding="utf-8")
            subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", str(c), "-lm", "-o", str(exe)], check=True)
            lines = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.splitlines()
        rows = [l for l in lines if l.startswith("DEBUG TELEPORT:")]
        out = [l for l in lines if not l.startswith("DEBUG TELEPORT:")]
        self.assertEqual(out[0], "picks 1 2 -1")   # the unbound control is skipped
        x, y, z, yaw, pitch, vel, left, fall, grounded = map(float, out[1].split())
        eye = 0.1 + 0.2 + 0.42
        self.assertAlmostEqual(x, -17.6, places=2)   # 1.2 wu along the front marker
        self.assertAlmostEqual(y, 20.6, places=2)
        self.assertAlmostEqual(z, 1.9 + eye, places=2)   # on the floor under the stand spot
        self.assertAlmostEqual(yaw, 0.0, places=2)   # facing the control (+x)
        self.assertEqual((pitch, vel, left, fall, grounded), (0.0, 0.0, 1.0, 0.0, 0.0))   # level, still, out of the seat
        x, y, z, deg, pitch = map(float, out[2].split())
        self.assertEqual((x, y), (-178.0, 21.3))   # no front marker: the machine's forward
        self.assertAlmostEqual(z, 35.0 + eye, places=2)   # no floor in reach: the control's own height
        self.assertAlmostEqual(deg, -90.0, places=1)
        self.assertEqual(rows, ["DEBUG TELEPORT: control 1 (name 5) at -16.4 20.6 2.6, stand -17.6 20.6 1.9 (floor)",
                                "DEBUG TELEPORT: control 2 (name 7) at -178.0 20.1 35.0, stand -178.0 21.3 35.0 (no floor: control height)"])

    def test_picks_follow_the_rooms_on_dev_images_only(self):
        frame = function(LEVEL, "static void debug_teleport_frame(void) {")
        gate = frame.index("#if START_POINT_TOOLS")
        self.assertLess(gate, frame.index("if (menu_debug_pick >= menu_debug_clusters) menu_debug_pick = 0;"))
        block = frame[gate:frame.index("#endif", gate)]
        self.assertIn("menu_debug_control_first = menu_debug_clusters; menu_debug_clusters += menu_debug_control_count; menu_debug_cluster_valid = debug_pick_ok;", block)
        self.assertIn("if (i >= 0 && !cinematic_on && !gameplay.player.dead) { prf_cheat(&profile); debug_teleport_control(i); }", block)   # as the cluster jump; #23 locks the profile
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

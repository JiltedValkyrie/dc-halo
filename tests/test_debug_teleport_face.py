"""DEBUG TELEPORT faces a control (Lead 11-07, for Parity's keyboard driver): src/level.c debug_teleport_face_control, sliced and compiled on the host over stub devices.
Parity's c10 case: the teleport eye at the lift_b shaft (-18.0 18.9 1.9 feet), the lift_b control at (-16.4 20.6 2.6), 2.3 wu off at ~47 degrees: the yaw turns to it, pitch level;
nothing within DEBUG_FACE_CONTROL_WU: the facing stays. Dev images only (START_POINT_TOOLS), so a release level.o is unchanged."""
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


def function(signature):
    start = LEVEL.index(signature)
    depth, i = 0, LEVEL.index("{", start)
    while True:
        depth += {"{": 1, "}": -1}.get(LEVEL[i], 0)
        i += 1
        if depth == 0:
            return LEVEL[start:i]


PROGRAM = r"""
#include <math.h>
#include <sh4zam/shz_sh4zam.h>
#include "atan2_refined.h"
#include <stdint.h>
#include <stdio.h>
typedef struct { float centre[3]; } device_t;
static struct { device_t dev[8]; } devices;
typedef struct { uint32_t id; } device_control_t;
static struct { uint32_t count; device_control_t c[4]; } device_controls;
static float cam[3], yaw, pitch;
@DEFINE@
@BODY@
int main(void) {
    const float eye = 0.62f;   /* about the standing eye over the feet */
    cam[0] = -18.0f; cam[1] = 18.9f; cam[2] = 1.9f + eye; yaw = 3.0f; pitch = 0.3f;
    device_controls.count = 2;
    device_controls.c[0].id = 5; devices.dev[5].centre[0] = -16.4f; devices.dev[5].centre[1] = 20.6f; devices.dev[5].centre[2] = 2.6f;   /* lift_b */
    device_controls.c[1].id = 6; devices.dev[6].centre[0] = -10.0f; devices.dev[6].centre[1] = 18.9f; devices.dev[6].centre[2] = 2.6f;   /* 8 wu: too far */
    debug_teleport_face_control();
    printf("%.2f %.2f\n", yaw * 57.29578f, pitch);
    device_controls.c[0].id = 6;   /* nothing near */
    yaw = 1.0f; pitch = 0.2f;
    debug_teleport_face_control();
    printf("%.2f %.2f\n", yaw, pitch);
    return 0;
}
"""


@unittest.skipUnless(CC, "needs a host compiler")
class FaceControl(unittest.TestCase):
    def test_turns_to_the_nearest_control(self):
        define = re.search(r"#define DEBUG_FACE_CONTROL_WU [0-9.]+f", LEVEL).group()
        src = PROGRAM.replace("@DEFINE@", define).replace("@BODY@", function("static void debug_teleport_face_control(void) {"))
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "face.c", Path(tmp) / "face.exe"
            c.write_text(src, encoding="utf-8")
            subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c), "-lm", "-o", str(exe)], check=True)
            lines = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.splitlines()
        rows = [l for l in lines if l.startswith("DEBUG TELEPORT:")]
        out = [l for l in lines if not l.startswith("DEBUG TELEPORT:")]
        deg, pitch = map(float, out[0].split())
        self.assertAlmostEqual(deg, 46.7, delta=1.0)   # atan2(1.7, 1.6)
        self.assertEqual(pitch, 0.0)
        self.assertEqual(out[1].split(), ["1.00", "0.20"])   # none within 6 wu: unchanged
        self.assertEqual(len(rows), 1)
        self.assertTrue(rows[0].startswith("DEBUG TELEPORT: facing control 0 (name 5) at (-16.4 20.6 2.6), 2.3 wu"), rows[0])

    def test_cluster_teleport_calls_it_on_dev_images_only(self):
        frame = function("static void debug_teleport_frame(void) {")
        row = frame.index('printf("DEBUG TELEPORT: cluster %d at (%.1f %.1f %.1f)\\n"')
        self.assertIn("if (START_POINT_TOOLS) debug_teleport_face_control();", frame[row:row + 200])
        self.assertEqual(LEVEL.count("debug_teleport_face_control();"), 1)   # the cluster teleport alone: the vehicle teleport keeps its own facing


if __name__ == "__main__":
    unittest.main()

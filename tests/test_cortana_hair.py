"""CORTANA HAIR (src/level.c load_model_hair / cortana_hair_apply, tools/assets/custom_models.py hair_section): the runtime turns each hair node's
skin about its pivot by the loop's key, refuses a section with a key past its cap, and the hooks pose it once per fresh pose (the draw, the viewer)."""
import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import custom_models as cu  # noqa: E402

LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")


def function(sig: str) -> str:
    at = LEVEL.index(sig)
    return LEVEL[at:LEVEL.index("\n}\n", at) + 3]


def quat_matrix(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)],
                     [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
                     [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]])


HARNESS = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#define CORTANA_HAIR 1
static uint32_t texanim_ms;
typedef struct { const uint8_t *hair; } model_t;
%(defines)s
%(load)s
%(apply)s
int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "rb");
    static uint8_t blob[65536];
    const uint32_t size = (uint32_t)fread(blob, 1, sizeof(blob), f);
    fclose(f);
    model_t m = { load_model_hair(blob, size, 96, 30) };
    if (!m.hair) { printf("refused\n"); return 0; }
    for (int a = 2; a < argc; a++) {
        anim_mat_t skin[ANIM_MAX_NODES];
        for (int n = 0; n < ANIM_MAX_NODES; n++) anim_mat_identity(&skin[n]);
        texanim_ms = (uint32_t)atoi(argv[a]);
        cortana_hair_apply(&m, skin);
        for (int n = 25; n < 29; n++) {
            printf("%%d", n);
            for (int k = 0; k < 12; k++) printf(" %%.7f", skin[n].elem[k]);
            printf("\n");
        }
    }
    return 0;
}
"""


class Runtime(unittest.TestCase):
    def run_c(self, section: bytes, times):
        cc = shutil.which("gcc")
        if not cc:
            self.skipTest("host gcc unavailable")
        defines = "\n".join(re.findall(r"^#define HAIR_[A-Z_]+ .*$", LEVEL, re.M))
        src = HARNESS % dict(defines=defines, load=function("static const uint8_t *load_model_hair("),
                             apply=function("static void cortana_hair_apply("))
        with tempfile.TemporaryDirectory() as tmp:
            c, exe, blob = Path(tmp) / "t.c", Path(tmp) / "t.exe", Path(tmp) / "blob.bin"
            c.write_text(src, encoding="utf-8")
            blob.write_bytes(bytes(96) + section)
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(c), str(ROOT / "src/anim.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            return subprocess.run([str(exe), str(blob), *map(str, times)], capture_output=True, text=True, check=True).stdout

    @staticmethod
    def section(w_last=None):
        """Node 26 turns about x through 0, 2, 0 degrees, node 27 about z through 0, -2, 0; pivots off the origin."""
        def key(axis, deg):
            q = np.zeros(4)
            q[axis] = np.sin(np.radians(deg) / 2)
            q[3] = np.cos(np.radians(deg) / 2)
            q = q * np.array([-1, -1, -1, 1])   # stored conjugated (anim_mat_from's convention)
            return [int(v) for v in np.rint(q * 32767)]
        nodes = [{"node": 26, "pivot": [0.0, 0.001, 0.17], "keys": [key(0, 0), key(0, 2), key(0, 0)]},
                 {"node": 27, "pivot": [0.002, 0.0, 0.175], "keys": [key(2, 0), key(2, -2), key(2, 0)]}]
        if w_last is not None:
            nodes[1]["keys"][2] = [0, 0, 0, w_last]
        return cu.hair_section(json.dumps({"format": 1, "period_ms": 3000, "cap_deg": 6.0, "nodes": nodes}), 30) if w_last is None else nodes

    def test_turns_about_the_pivot_by_the_key(self):
        out = self.run_c(self.section(), [1000, 500, 3000 + 1000])   # key 1, halfway to it, a loop later key 1 again
        rows = [list(map(float, line.split()[1:])) for line in out.split("\n") if line]
        mats = np.array(rows).reshape(3, 4, 12)
        for n in (0, 3):   # nodes 25 and 28 are not in the loop: the identity
            np.testing.assert_allclose(mats[0, n], [1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0], atol=1e-6)
        for frame, deg in ((0, 2.0), (1, 1.0), (2, 2.0)):
            for slot, axis, sign, pivot in ((1, 0, 1, (0.0, 0.001, 0.17)), (2, 2, -1, (0.002, 0.0, 0.175))):
                e = mats[frame, slot]
                rot = np.array(e[:9]).reshape(3, 3).T   # columns: the images of the axes
                q = np.zeros(4)
                q[axis] = np.sin(np.radians(sign * deg) / 2)
                q[3] = np.cos(np.radians(sign * deg) / 2)
                np.testing.assert_allclose(rot, quat_matrix(q), atol=2e-4)
                p = np.array(pivot)
                np.testing.assert_allclose(rot @ p + e[9:], p, atol=1e-6)   # the pivot stays put

    def test_a_key_past_the_cap_is_refused(self):
        sec = bytearray(self.section())
        keys = 16 + 2 * 16
        struct.pack_into("<4h", sec, keys + 8, 0, 0, 0, 30000)   # node 26 key 1 now turns 47 degrees
        self.assertEqual(self.run_c(bytes(sec), []).strip(), "refused")


class Hooks(unittest.TestCase):
    def test_the_loop_is_read_from_the_partless_record_and_posed_once(self):
        self.assertIn("#define MODEL_SHADER_HAIR (1u << 19)", LEVEL)
        self.assertEqual(cu.SHADER_HAIR, 1 << 19)
        self.assertIn("if ((flags & MODEL_SHADER_HAIR) && base == 0xFFFFFFFFu) hair_off = (uint32_t)permutation * 32u;", LEVEL)
        self.assertIn("m->hair = load_model_hair(d, size, hair_off, m->nodes);", LEVEL)
        self.assertEqual(LEVEL.count("cortana_hair_apply("), 4)   # the function, the draw, the viewer's clip pose and its bind pose
        draw = LEVEL[LEVEL.index("PROFILE_JOB(FP_ANIMATION, pose_placement_b(m, &pl->anim"):]
        self.assertLess(draw.index("cortana_hair_apply(m, skin);"), draw.index("memcpy(matcap_skin[matcap_skin_used], skin"))
        self.assertIn("!(translucent && mc_mark && mc_mark <= MATCAP_SKIN_SLOTS)", draw[:draw.index("cortana_hair_apply(m, skin);")])
        pose = function("static void gallery_pose(void)")
        self.assertEqual(pose.count("cortana_hair_apply("), 2)
        self.assertNotIn("cortana_hair_apply(", function("static void gallery_model_pass(int translucent)"))   # twice a frame there


if __name__ == "__main__":
    unittest.main()

"""F-AI-SPEED step 2: an AI unit steps at the root motion of the move clip it plays (OpenCE units/bipeds.c:3633-3702: the playing clip's frame info dx / dy is the
biped's velocity), not one speed per kind. The bake (tools/assets/convert_anims.py move_rows: the DCDA moves trailer), the C reader (src/anim.c
anim_damage_move_speed, compiled here) and the glue (gameplay.c gameplay_set_clip_speed, level.c actor_animate) pinned. A pak baked before this has no trailer:
anim_damage_move_speed gives 0 and the kind's speed stays (gameplay_walk_speed)."""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
sys.path.insert(0, str(ROOT / "tests"))
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None
from test_anim_damage import Clip, floats, variant  # noqa: E402

CC = shutil.which(os.environ.get("CC", "gcc"))


def clips():
    """0 idle (info, not a move clip), 1 move-front 0.07 wu a tick, 2 dropped, 3 move-left (3-4-5 triangle: 0.05 a tick), 4 move-back no info, 5 move-right vertical only."""
    return [Clip("stand rifle idle", 4, info_type=1, info=floats(*[0.5] * 8)),
            Clip("stand rifle move-front", 10, info_type=1, info=floats(*[0.07, 0.0] * 10)),
            Clip("lost", usable=False),
            Clip("stand rifle move-left", 4, info_type=2, info=floats(*[0.03, 0.04, 0.1] * 4)),
            Clip("stand rifle move-back", 6),
            Clip("stand rifle move-right", 2, info_type=3, info=floats(*[0.0, 0.0, 1.0, 0.0] * 2))]


def bake(moves):
    c = clips()
    return ca.bake_damage([-1] * 176, (-1, -1), c, [(1.0, 0)] * len(c), ca.usable_index(c), [variant(7)], moves=moves)


@unittest.skipUnless(INVADER, invader_defs.REASON)
class Bake(unittest.TestCase):
    def test_move_rows(self):
        blob, report = bake(True)
        d = ca.read_damage(blob)
        self.assertEqual(d["moves"], {1: 2100, 2: 1500})   # DCN2 indices (the dropped clip renumbers left 3 -> 2): front 0.07 x 30, left 0.05 x 30; back (no info), right (no dx / dy) and idle: no row
        self.assertTrue(d["flags"] & ca.DAMAGE_FLAG_MOVES)
        self.assertEqual(report["move_speeds"], 2)
        self.assertEqual(blob[-2:], struct.pack("<H", ca.DAMAGE_MOVE_MAGIC))

    def test_no_moves_is_the_old_blob(self):
        old, _ = bake(False)
        self.assertFalse(ca.read_damage(old)["flags"] & ca.DAMAGE_FLAG_MOVES)
        self.assertEqual(len(bake(True)[0]) - len(old), 2 * 4 + 4)   # two rows + the tail


READER = r"""
#include <stdio.h>
#include <stdlib.h>
#include "anim.h"
int main(int argc, char **argv) {
    if (argc < 3) return 2;
    FILE *f = fopen(argv[1], "rb");
    static unsigned char b[1 << 16];
    size_t n = fread(b, 1, sizeof(b), f);
    fclose(f);
    anim_damage_t d;
    if (anim_damage_init(&d, b, n, atoi(argv[2])) != 0) { printf("init failed\n"); return 1; }
    for (int c = -1; c <= 5; c++) printf("%d=%.4f\n", c, anim_damage_move_speed(&d, c));
    return 0;
}
"""


@unittest.skipUnless(CC, "needs a host compiler")
@unittest.skipUnless(INVADER, invader_defs.REASON)
class Reader(unittest.TestCase):
    def run_reader(self, blob, count=5):
        with tempfile.TemporaryDirectory() as tmp:
            src, exe, bin_ = Path(tmp) / "r.c", Path(tmp) / "r.exe", Path(tmp) / "d.bin"
            src.write_text(READER, encoding="utf-8")
            bin_.write_bytes(blob)
            subprocess.run([CC, "-std=gnu17", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(src),
                            str(ROOT / "src/anim.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), str(bin_), str(count)], capture_output=True, text=True, check=True).stdout
        return {int(k): float(v) for k, v in (line.split("=") for line in out.split())}

    def test_speeds(self):
        self.assertEqual(self.run_reader(bake(True)[0]), {-1: 0.0, 0: 0.0, 1: 2.1, 2: 1.5, 3: 0.0, 4: 0.0, 5: 0.0})

    def test_old_blob_and_a_bad_tail(self):
        self.assertEqual(set(self.run_reader(bake(False)[0]).values()), {0.0})
        bad = bytearray(bake(True)[0])
        bad[-4:-2] = struct.pack("<H", 60000)   # a row count past the blob: the trailer is dropped, the blob still loads
        self.assertEqual(set(self.run_reader(bytes(bad)).values()), {0.0})


@unittest.skipUnless(INVADER, invader_defs.REASON)
class Glue(unittest.TestCase):
    def test_gameplay(self):
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        self.assertIn("else if (own_slot >= 0 && own_slot < GP_MAX_ACTORS && actor_clip_speed[own_slot] > 0.0f) speed = actor_clip_speed[own_slot];", gp)   # a scale wins
        self.assertIn("actor_speed_scale[slot] = actor_clip_speed[slot] = 0.0f;", gp)   # every spawn

    def test_level(self):
        lv = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        body = lv[lv.index("static void actor_animate(int slot,"):]
        hook = body.index("gameplay_set_clip_speed(slot, move >= 0 && m->graph->has_damage ? anim_damage_move_speed(&m->graph->damage, move) : 0.0f);")
        self.assertLess(body.index("actor_locomotion(a, m, &idle, &move);"), hook)

    def test_bake_call(self):
        self.assertIn("moves=at in actor_labels)", (ROOT / "tools/assets/convert_anims.py").read_text(encoding="utf-8"))   # AI graphs only: the Chief's has no trailer


if __name__ == "__main__":
    unittest.main()

"""Characters behind walls and scenery (level.c character_hidden / sight_ray_clear; tracker F-B13-SCENERY-OCCL, DEPARTURE for performance like the
2026-10-19 wall cull): the two functions are cut out of level.c by name (tests/bsp_stream_funcs/cextract.py) and run on the host against a stub world:
a wall (the BSP hull, coll_trace_vision) and a tree (placed scenery with collision, objcoll_trace). Host gcc and SH4ZAM's SW backend; skips without gcc."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests" / "bsp_stream_funcs"))
import cextract  # noqa: E402

PROVIDED = ("coll_trace_vision", "objcoll_trace", "placement_shooter", "coll_loaded", "cinema_mode", "cam", "gameplay", "placement_t",
            "GP_MAX_ACTORS", "CORPSE_MAX")

STUBS = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#define GP_MAX_ACTORS 4
#define CORPSE_MAX 2
typedef struct { float fraction; unsigned material; } coll_trace_t;
typedef struct { float pos[3]; int actor; int corpse; int shooter; } placement_t;
static struct { struct { float height, radius; } actors[GP_MAX_ACTORS]; } gameplay;
static int cinema_mode;
static float cam[3];
static int coll_loaded(void) { return 1; }
static int placement_shooter(const placement_t *pl) { return pl->shooter; }
/* the world: a wall (BSP) at x = wall_x across the whole map, a tree (scenery) as a vertical cylinder at (tree_x, tree_y) of radius tree_r */
static float wall_x = 1e9f, tree_x = 1e9f, tree_y = 0.0f, tree_r = 0.0f;
static int coll_trace_vision(const float a[3], const float b[3], coll_trace_t *t) {
    t->fraction = 1.0f; t->material = 0;
    if ((a[0] - wall_x) * (b[0] - wall_x) >= 0.0f) return 0;
    t->fraction = (wall_x - a[0]) / (b[0] - a[0]);
    return 1;
}
static int objcoll_trace(const float a[3], const float b[3], float radius, coll_trace_t *t) {
    (void)radius; t->fraction = 1.0f;
    for (int i = 0; i <= 256; i++) {   /* a march is enough for a test */
        float f = i / 256.0f, x = a[0] + (b[0] - a[0]) * f - tree_x, y = a[1] + (b[1] - a[1]) * f - tree_y;
        if (x * x + y * y <= tree_r * tree_r) { t->fraction = f; return 1; }
    }
    return 0;
}
"""

MAIN = r"""
static int hidden_after(placement_t *pl) {   /* the answer once the hold is over: OCCL_HOLD + OCCL_RETEST frames of tests */
    int h = 0;
    for (int f = 0; f < OCCL_HOLD + 2 * OCCL_RETEST + 2; f++) { occl_frame++; h = character_hidden(pl, 0); }
    return h;
}
static void reset(void) { memset(occl, 0, sizeof(occl)); occl_frame = 1000; wall_x = 1e9f; tree_x = 1e9f; tree_r = 0.0f; }
int main(void) {
    gameplay.actors[0].height = 0.6f; gameplay.actors[0].radius = 0.2f;   /* a jackal-sized body */
    placement_t pl = { { 10.0f, 0.0f, 0.0f }, 0, 0, 0 };                  /* 10 wu in front of the camera at the origin */
    reset();                                                  printf("open %d\n", hidden_after(&pl));
    reset(); wall_x = 5.0f;                                   printf("wall %d\n", hidden_after(&pl));
    reset(); tree_x = 8.0f; tree_r = 0.6f;                    printf("tree %d\n", hidden_after(&pl));
    reset(); tree_x = 8.0f; tree_r = 0.1f;                    printf("thin %d\n", hidden_after(&pl));   /* a sapling: the side rays pass, partly visible */
    reset(); tree_x = 8.0f; tree_r = 0.6f; pl.shooter = 1;    printf("shooter %d\n", hidden_after(&pl)); pl.shooter = 0;
    reset(); tree_x = 2.0f; tree_r = 0.6f; pl.pos[0] = 3.0f;  printf("near %d\n", hidden_after(&pl)); pl.pos[0] = 10.0f;
    reset(); tree_x = 12.0f; tree_r = 0.6f;                   printf("behind %d\n", hidden_after(&pl));   /* the tree is past the body */
    return 0;
}
"""


def program():
    level = (ROOT / "src/level.c").read_text(encoding="utf-8")
    ix = cextract.Index(cextract.multiplayer_branch(cextract.poc_branch(level)))
    items, missing, _ = ix.closure(["character_hidden"], provided=PROVIDED)
    assert not missing, missing
    return STUBS + "\n".join(it.text for it in items if it.kind in ("pp", "func") or "occl" in "".join(it.names)) + MAIN


@unittest.skipUnless(shutil.which(os.environ.get("CC", "gcc")), "needs a host compiler")
class SceneryOcclusion(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "occl.c", Path(tmp) / "occl.exe"
            c.write_text(program(), encoding="utf-8")
            subprocess.run([shutil.which(os.environ.get("CC", "gcc")), "-std=gnu11", "-O1", "-Wall", "-Wno-unused-function", "-Wno-unused-variable",
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c), "-o", str(exe), "-lm"], check=True,
                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0)).stdout
        cls.r = dict(line.split() for line in out.splitlines())

    def test_open_ground_draws(self):
        self.assertEqual(self.r["open"], "0")

    def test_wall_hides_as_before(self):
        self.assertEqual(self.r["wall"], "1")

    def test_tree_hides(self):
        """b13 (her c10 night shot): a jackal wholly behind a tree trunk was drawn; scenery with collision now blocks the seven rays."""
        self.assertEqual(self.r["tree"], "1")

    def test_partly_visible_draws(self):
        self.assertEqual(self.r["thin"], "0")   # her rule: a target that peeks out is never culled

    def test_shooter_never_culled(self):
        self.assertEqual(self.r["shooter"], "0")

    def test_near_never_culled(self):
        self.assertEqual(self.r["near"], "0")   # inside OCCL_NEAR (4 wu)

    def test_scenery_behind_the_body_hides_nothing(self):
        self.assertEqual(self.r["behind"], "0")


if __name__ == "__main__":
    unittest.main()

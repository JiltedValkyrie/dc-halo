"""Cull before transform (src/level.c build_chunk_order, PERF_NOTES 2026-10-21): the chunk's OWN box is tested against the view frustum after the cell group's box.
The wiring is asserted on the source; the data tests replay build_chunk_order over the converted BSPs (tests/bsp_replay.py) and prove the extra test
exact: every chunk it drops has no triangle that draw_chunk's outcode and facing tests would keep (frustum drops) and the image the ray tracer draws
from the chunk sets is the same, 0 differing pixels at 128x96, over random poses on three maps. They skip without assets_build.
HALO_CULL_POSES sets the pose count per map (default 40)."""
import math
import os
from pathlib import Path
import random
import struct
import sys
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))

MAPS = (("a10", "a10a", (-55.43, 0.80, 0.62), -0.25, 0.16),
        ("a10", "a10b", (-0.59, -2.25, 0.62), -5.39, -0.08),
        ("b30", "b30a", None, 0.0, 0.0),
        ("a30", "a30_a", None, 0.0, 0.0))
GUARD = 2.0


def have(root, name):
    return (ROOT / "assets_build" / root / "bsp" / (name + ".dcb")).exists() and (ROOT / "assets_build" / root / "bsp" / (name + ".dcn")).exists()


def strip_triangles(B, i):
    """Local vertex index triples of chunk i, wound as draw_chunk draws them (bsp_replay.chunk_triangles' rule)."""
    cache = B.__dict__.setdefault("_cull_tris", {})
    if i not in cache:
        ch = B.chunks[i]
        idx = B.idx[ch["fi"]:ch["fi"] + ch["ic"]].astype(int)
        tris = []
        if struct.unpack_from("<I", B.raw, 4)[0] >= 4:
            p = 0
            while p < len(idx):
                n = idx[p]; st = idx[p + 1:p + 1 + n]; p += 1 + n
                for k in range(len(st) - 2):
                    tris.append((st[k + 1], st[k], st[k + 2]) if k & 1 else (st[k], st[k + 1], st[k + 2]))
        else:
            for k in range(0, len(idx) - 2, 3):
                tris.append((idx[k], idx[k + 1], idx[k + 2]))
        cache[i] = np.array(tris, int).reshape(-1, 3)
    return cache[i]


def frustum_outside(C, lo, hi):
    """build_chunk_order's chunk_in_view frustum half: all eight corners past one view plane."""
    corners = np.array([[hi[0] if k & 1 else lo[0], hi[1] if k & 2 else lo[1], hi[2] if k & 4 else lo[2]] for k in range(8)])
    import bsp_replay as r
    q = r.to_view(C, corners); z = q[:, 2]
    outs = [(z < r.NEAR).sum(), (z > C["far"]).sum(), (q[:, 0] < -z * C["fx"]).sum(), (q[:, 0] > z * C["fx"]).sum(),
            (q[:, 1] < -z * C["fy"]).sum(), (q[:, 1] > z * C["fy"]).sum()]
    return max(outs) == 8


def surviving_triangles(B, C, i):
    """How many triangles of chunk i draw_chunk would not drop (all three corners past one plane, or back facing on a one sided material)."""
    import bsp_replay as r
    ch = B.chunks[i]
    V = B.verts[ch["fv"]:ch["fv"] + ch["vc"], :3].astype(float)
    T = strip_triangles(B, i)
    q = r.to_view(C, V); x, y, z = q[:, 0], q[:, 1], q[:, 2]
    kx, ky = C["fx"], C["fy"]
    o = ((z < r.NEAR) * 1) | ((z > C["far"]) * 2) | ((x < -kx * z) * 4) | ((x > kx * z) * 8) | ((y < -ky * z) * 16) | ((y > ky * z) * 32)
    rej = (o[T[:, 0]] & o[T[:, 1]] & o[T[:, 2]]) != 0
    A = V[T[:, 0]]
    n = np.cross(V[T[:, 1]] - A, V[T[:, 2]] - A)
    back = ((A - C["pos"]) * n).sum(1) >= 0   # view space (right, up, forward) is a mirror of the world: engine a.(b x c) <= 0
    cull = struct.unpack_from("<I", B.raw, 4)[0] >= 3 and not B.mats[ch["material"]][5]
    return int((~(rej | (back & cull))).sum())


def far_image(C, scene, gx, gy):
    """bsp_replay.render without its who_* tables (they fail on an empty subset), and with the engine's frame far clip (outcode bit 1, chunk_in_view),
    which the ray tracer lacks: a surface past it is a miss."""
    import bsp_replay as r
    op = scene["opaque"]
    nearest_opaque, _ = r.nearest(C, scene["A"][op], scene["B"][op], scene["C"][op], scene["cull"][op], gx, gy)
    tt = ~op
    nearest_translucent, _ = r.nearest(C, scene["A"][tt], scene["B"][tt], scene["C"][tt], scene["cull"][tt], gx, gy)
    nearest_translucent = np.where(nearest_translucent < nearest_opaque, nearest_translucent, 1e30)
    return dict(opaque=np.where(nearest_opaque > C["far"], 1e30, nearest_opaque),
                translucent=np.where(nearest_translucent > C["far"], 1e30, nearest_translucent))


def poses_for(B, r, n, seed, fixed):
    rng = random.Random(seed)
    out = []
    if fixed[0] is not None:
        out.append((fixed[0], fixed[1], fixed[2]))
    tries = 0
    while len(out) < n and tries < n * 400:
        tries += 1
        c = B.portals[rng.randrange(len(B.portals))]["cen"]
        pos = tuple(c[k] + rng.uniform(-6, 6) for k in range(3))
        if r.cluster_at(B, pos) < 0:
            continue
        out.append((pos, rng.uniform(-math.pi, math.pi), rng.uniform(-0.4, 0.4)))
    return out


class LevelWiring(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.src = (ROOT / "src/level.c").read_text(encoding="utf-8")

    def order(self):
        start = self.src.index("static void build_chunk_order(void) {")
        return self.src[start:self.src.index("\n}\n", start)]

    def test_own_box_frustum_is_tested_after_the_group_box(self):
        o = self.order()
        group = o.index("if (!group_visible)")
        own = o.index("chunk_in_view(c, i, 1)")
        self.assertLess(group, own)
        self.assertLess(own, o.index("door_leak_chunks += leak"))
        self.assertIn("c->lo[0] != group_box[g][0]", o)   # the own-box test only runs when the chunk box differs from the group box (no libc memcmp)
        self.assertIn("box_d2 > flash_sample_sq", o, "a chunk within the flashlight sample reach keeps the old path: flashlight_sample would lose its vertices")
        self.assertIn("group_leak = group_gate && door_gate_seen", o)
        self.assertIn("frustum half only", o, "leak = 1: the portal rectangle is the group's, the replay shows the chunk's own owners are not pixel exact")

    def test_the_chunk_list_stays_nearest_first_and_the_cone_test_is_unchanged(self):
        o = self.order()
        self.assertIn("qsort(chunk_order", o)
        self.assertLess(o.index("prof_cone_skipped++"), o.index("chunk_group_first)"))


class ExactOnData(unittest.TestCase):
    def test_every_chunk_vertex_is_inside_its_box(self):
        import bsp_replay as r
        for root, name, _, _, _ in MAPS:
            if not have(root, name):
                continue
            B = r.load(str(ROOT / "assets_build" / root / "bsp") + "/", name)
            for i, ch in enumerate(B.chunks):
                V = B.verts[ch["fv"]:ch["fv"] + ch["vc"], :3].astype(float)
                self.assertTrue((V >= ch["lo"] - 1e-3).all() and (V <= ch["hi"] + 1e-3).all(), (name, i))

    def test_the_own_box_drops_only_chunks_that_cannot_reach_pixels(self):
        import bsp_replay as r
        count = int(os.environ.get("HALO_CULL_POSES", "40"))
        dropped_total = 0
        kept_total = 0
        for root, name, pos, yaw, pit in MAPS:
            if not have(root, name):
                continue
            B = r.load(str(ROOT / "assets_build" / root / "bsp") + "/", name)
            for pose in poses_for(B, r, count, 1234, (pos, yaw, pit)):
                C = r.camera(pose[1], pose[2], pose[0], xsq=0.75)
                V = r.visibility(B, C)
                base = r.chunk_order(B, C, V)
                # the C code skips the own test when the chunk's box equals its group's
                new = [i for i in base if ((B.chunks[i]["lo"] == B.gbox[B.gfirst[i]][0]).all() and (B.chunks[i]["hi"] == B.gbox[B.gfirst[i]][1]).all()) or
                       not frustum_outside(C, B.chunks[i]["lo"], B.chunks[i]["hi"])]
                gone = [i for i in base if i not in new]
                dropped_total += len(gone)
                kept_total += len(new)
                for i in gone:
                    self.assertEqual(surviving_triangles(B, C, i), 0, (name, pose, i))
                if gone:
                    scene_old = r.chunk_scene(B, base)
                    scene_new = r.chunk_scene(B, new)
                    a = far_image(C, scene_old, 128, 96)
                    b = far_image(C, scene_new, 128, 96)
                    self.assertEqual(int(r.image_difference(a, b).sum()), 0, (name, pose, gone))
        if dropped_total == 0 and kept_total == 0:
            self.skipTest("no converted BSP data")
        self.assertGreater(dropped_total, 0, "the test has power: the own box drops chunks")


if __name__ == "__main__":
    unittest.main()

"""#383: a flying actor (sentinel, monitor) asks its path questions as OpenCE's 3D ray (ai/path.c:695 path_3d_available: one collision_bsp_test_vector, open at t >= 1
or under sqrt(0.1) wu left; actor_firing_position.c:597-621 post_evaluator_global; actor_moving.c:1960-1970), never the biped walk probe.

  * tests/flyer_ray_test.c   the real d40c BSP: the old walk answer against coll_path_3d from hover spots, the rule re-derived from coll_trace_structure, host microseconds
  * source pins: ai.c body_reach keeps both z for a flyer and never starts an async walk job for it; level.c answers a flyer before the memo and the walk
"""
import collections
import re
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from test_actor_mover import MAPS, ROOT, build

sys.path.insert(0, str(ROOT / "tools/assets"))

LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
AI = (ROOT / "src/ai.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
COLL = (ROOT / "src/collision.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
GAMEPLAY_H = (ROOT / "src/gameplay.h").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(text, start, end):
    i = text.index(start)
    return text[i:text.index(end, i)]


class FlyerRaySource(unittest.TestCase):
    def test_flying_kinds(self):
        self.assertIn("static inline int gp_kind_flies(unsigned kind) { return kind == GP_SENTINEL_K || kind == GP_MONITOR; }", GAMEPLAY_H)

    def test_ray_is_path_3d_available(self):
        ray = body(COLL, "float coll_path_3d(const float a[3], const float b[3]) {", "\n}\n")
        self.assertIn("ai/path.c:695 path_3d_available", COLL)
        self.assertIn("#define PATH_3D_REST_SQR 0.1f", COLL)
        self.assertIn("trace_tree(a, b, 0.0f, &t)", ray)   # the level BSP only, no objects (collision_bsp_test_vector)
        self.assertIn("len2 * rest * rest < PATH_3D_REST_SQR ? 1.0f : t.fraction", ray)

    def test_ai_keeps_z_and_asks_now(self):
        reach = body(AI, "static float body_reach(", "static int body_walk(")
        self.assertIn("const int fly = gp_kind_flies(a->kind);", reach)
        self.assertIn("fly ? from[2] : a->pos[2] + AI_PATH_LIFT", reach)
        self.assertIn("fly ? to[2] : a->pos[2] + AI_PATH_LIFT", reach)
        start = body(AI, "static int body_reach_start(", "\n}\n")
        self.assertIn("gp_kind_flies(a->kind)) return -1;", start)   # -1: the caller asks body_reach now (one ray), no walk job

    def test_level_answers_before_the_walk(self):
        steer = body(LEVEL, "static float ai_body_trace_for(", "static float ai_body_trace(void *user")
        fly = steer.index("if(actor && gp_kind_flies(actor->kind)) {")
        self.assertLess(fly, steer.index("probe_memo_key(a,b,mk);"))
        self.assertLess(fly, steer.index("bip_probe(&who,pos,delta,&reach);"))
        self.assertIn("const float reach=coll_path_3d(a,b);", steer)
        self.assertIn("PHYS_ENTER(PS_PROBE,t0);", steer[fly:steer.index("probe_flyer_rays++;")])   # still the probe's share of PHYSDIAG / HITCHC
        self.assertIn("flyer rays %lu", LEVEL)


class FlyerRayHost(unittest.TestCase):
    def test_ray_against_the_walk_on_d40c(self):
        bsp = ROOT / "assets_build/d40/bsp"
        dcc, dcm = bsp / "d40c.dcc", bsp / "d40c.dcm"
        if not (dcc.exists() and dcm.exists()):
            raise unittest.SkipTest("built d40 assets (bsp/d40c.dcc and .dcm) missing")
        with tempfile.TemporaryDirectory() as temp:
            exe, env = build(temp, "tests/flyer_ray_test.c", ["src/campaign.c"])
            run = subprocess.run([str(exe), str(dcc), str(dcm), "-60", "-25", "-30", "0", "20", "-20", "2"], cwd=ROOT, env=env, capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        m = re.search(r"FLYER n (\d+) walk_open (\d+) ray_open (\d+) both_open (\d+) bad (\d+) walk_us ([\d.]+) ray_us ([\d.]+)", run.stdout)
        self.assertTrue(m, run.stdout)
        n, walk_open, ray_open, both_open, bad = (int(m.group(i)) for i in range(1, 6))
        walk_us, ray_us = float(m.group(6)), float(m.group(7))
        self.assertGreater(n, 100)
        self.assertEqual(bad, 0)                       # every answer is the path_3d_available rule over coll_trace_structure
        self.assertEqual(both_open, walk_open)         # here every way the old walk found open the ray finds open too (measured: 33 of 33)
        self.assertGreater(ray_open, walk_open)        # and more: the walk's drop rule blocked a hovering body over the d40 pits (measured 89 against 33 of 360)
        self.assertLess(ray_us * 20.0, walk_us)        # host: about 1.1 us against 95-110 us


class FlyerRayFacing(unittest.TestCase):
    """Parity 2026-11-15: OpenCE's ray passes _collision_test_front_facing_surfaces_bit (collision_bsp.c:2222-2250). Why the hull plus both-face sheets is that answer."""

    def test_every_two_sided_face_is_two_opposite_surfaces(self):
        import convert_collision as cc
        seen = 0
        for m in MAPS:
            d = ROOT / "assets_build" / m
            if not ((d / "tags.pak").exists() and (d / "tagindex.bin").exists()):
                continue
            pak = cc.read_pak(d)
            for _, (cls, blob) in sorted(pak.items()):
                if cls != "sbsp":
                    continue
                cnt, off, _ = struct.unpack_from("<III", blob, cc.SBSP_COLL_BSP)
                if cnt < 1:
                    continue
                sn, so, _ = struct.unpack_from("<III", blob, off + 60)
                tables = cc.edge_tables(blob, off)
                faces = collections.defaultdict(list)
                for s in range(sn):
                    plane, first, flags, _, _ = struct.unpack_from("<IIBBh", blob, so + s * 12)
                    if flags & 1:   # two-sided
                        faces[frozenset(tuple(round(x, 3) for x in v) for v in cc.surface_ring(blob, tables, s, first))].append(plane)
                for planes in faces.values():   # the same polygon twice, designators differing only in the sign bit: a front-facing ray meets one from either side
                    self.assertEqual(len(planes), 2, m)
                    self.assertEqual(planes[0] ^ planes[1], 0x80000000, m)
                seen += len(faces)
        if not seen:
            raise unittest.SkipTest("no map tags.pak / tagindex.bin built")

    def test_a_solid_exit_is_no_hit(self):
        bsp = ROOT / "assets_build/d40/bsp"
        dcc, dcm = bsp / "d40c.dcc", bsp / "d40c.dcm"
        if not (dcc.exists() and dcm.exists()):
            raise unittest.SkipTest("built d40 assets (bsp/d40c.dcc and .dcm) missing")
        with tempfile.TemporaryDirectory() as temp:
            exe, env = build(temp, "tests/flyer_ray_test.c", ["src/campaign.c"])
            run = subprocess.run([str(exe), str(dcc), str(dcm), "solid"], cwd=ROOT, env=env, capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        m = re.search(r"SOLID exits (\d+) hit (\d+) entries (\d+) hit (\d+)", run.stdout)
        self.assertTrue(m, run.stdout)
        exits, exit_hits, entries, entry_hits = (int(m.group(i)) for i in range(1, 5))
        self.assertGreater(exits, 20)
        self.assertEqual(exit_hits, 0)          # from inside a solid out into the room: the way is open (OpenCE counts no back face)
        self.assertEqual(entry_hits, entries)   # the same ray the other way: blocked at the wall


if __name__ == "__main__":
    unittest.main()

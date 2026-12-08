"""Box collision (tools/assets/box_collision.py, tools/assets/simple_collision.json, convert_object_collision.bake): a model whose full hull BSP costs milliseconds per move on the SH-4
(the a30 crashed lifepod: 865 nodes, 187 features per player move inside it) is baked as a few oriented boxes. This checks the synthesiser (every box goes through the real DCCB and
DCMF encoders and decodes back to a closed convex solid), the bake wiring, and, with the built a30 data, the replay on the real BSP (tests/box_walk_test.c): the player stands on the
pod floor, walks out of the hatch, cannot enter the seat pockets, projectiles still stop on the hull, and a move costs a tenth of the full hull's."""
import json
import math
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools/assets"
import sys

sys.path.insert(0, str(TOOLS))
import box_collision as bc  # noqa: E402

A30 = ROOT / "assets_build/a30"
BUILT = all((A30 / p).exists() for p in ("bsp/a30_a.dcc", "bsp/a30_a.dcm", "campaign/objcoll.pak", "campaign/objfeat.pak", "placements.json"))


def pod_is_simplified():
    """True when the built a30 objcoll.pak already carries the boxes (junior's rebake): its model 29 has the config's parts and no 865 node hull."""
    if not BUILT:
        return False
    import convert_object_collision as oc
    cfg = json.loads((TOOLS / "simple_collision.json").read_text())["a30"]["29"]
    for tag, _, _, parts in oc.read_pak((A30 / "campaign/objcoll.pak").read_bytes()):
        if tag == 29:
            return len(parts) == len(cfg["boxes"]) and max(len(p[1]) for p in parts) < 1000
    return False


ALREADY_SIMPLIFIED = pod_is_simplified()


def classify(blob, points):
    """True where a point (node space) is inside the solid of a DCCB v3 blob: the bsp3d walk, a leaf is empty, NONE solid."""
    import numpy as np
    nn, pn = struct.unpack_from("<II", blob, 8)
    nodes = np.frombuffer(blob, dtype="<u4", count=nn * 3, offset=16).reshape(-1, 3)
    planes = np.frombuffer(blob, dtype="<f4", count=pn * 4, offset=16 + nn * 12 + (-nn * 12) % 16).reshape(-1, 4)
    out = []
    for p in points:
        cur = 0
        while True:
            pl = planes[nodes[cur][0]]
            child = int(nodes[cur][2] if pl[0] * p[0] + pl[1] * p[1] + pl[2] * p[2] - pl[3] >= 0 else nodes[cur][1])
            if child & 0x80000000:
                out.append(child == 0xFFFFFFFF)
                break
            cur = child
    return out


class Synthesiser(unittest.TestCase):
    def test_axis_box_decodes_to_a_closed_convex_solid(self):
        import numpy as np
        import collision_features as cf
        box = {"center": [0.5, 0.2, 0.3], "half": [0.4, 0.3, 0.2]}
        to_node, blob, corners, dcm = bc.box_part(box)
        self.assertEqual(to_node, [[1.0, 0.0, 0.0, 0.0], [0.0, 1.0, 0.0, 0.0], [0.0, 0.0, 1.0, 0.0]])
        self.assertEqual((len(blob), len(dcm)), (208, 244))   # six planes and nodes; six quads, eight vertices, six one-surface leaves
        d = cf.Dcm(dcm)
        self.assertEqual((d.ns, d.nv, d.nl), (6, 8, 6))
        nn, pn = struct.unpack_from("<II", blob, 8)
        planes = np.frombuffer(blob, dtype="<f4", count=pn * 4, offset=16 + nn * 12 + (-nn * 12) % 16).reshape(-1, 4)
        for s in range(d.ns):
            des, flags, n, _, verts, owners = d.surface(s)
            pts = np.array([d.vertex(v) for v in verts])
            normal = planes[des & 0x7fffffff][:3] * (-1 if des & 0x80000000 else 1)
            ring = sum(np.cross(pts[i], pts[(i + 1) % n]) for i in range(n))
            self.assertGreater(float(ring @ normal), 0.0, f"face {s}: the ring runs counter clockwise seen from outside")
            self.assertTrue(all(valid for valid, _ in owners), f"face {s}: every edge of a convex box is a cylinder feature")
            for p in pts:
                self.assertAlmostEqual(float(planes[des & 0x7fffffff][:3] @ p - planes[des & 0x7fffffff][3]), 0.0, places=5)
            self.assertEqual(d.leaf(s), [s])
        inside = classify(blob, [box["center"], [0.89, 0.2, 0.3], [0.5, 0.49, 0.3], [0.5, 0.2, 0.101], [0.5, 0.2, 0.499]])
        outside = classify(blob, [[0.91, 0.2, 0.3], [0.5, 0.51, 0.3], [0.5, 0.2, 0.501], [0.5, 0.2, 0.099], [5, 5, 5]])
        self.assertEqual(inside, [True] * 5)
        self.assertEqual(outside, [False] * 5)

    def test_rotated_box_corners_and_solid(self):
        c, s = math.cos(0.6), math.sin(0.6)
        box = {"center": [1.0, -2.0, 0.5], "half": [0.5, 0.25, 0.1], "rot": [[c, -s, 0], [s, c, 0], [0, 0, 1]]}
        _, blob, corners, dcm = bc.box_part(box)
        axis = [c, s, 0.0]
        self.assertEqual(classify(blob, [[1.0 + 0.45 * axis[0], -2.0 + 0.45 * axis[1], 0.5], [1.0 + 0.55 * axis[0], -2.0 + 0.55 * axis[1], 0.5]]), [True, False])
        self.assertEqual(len(corners), 8)

    def test_override_replaces_the_parts_of_the_named_model_only(self):
        parts = [([[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0]], b"x" * 4000, b"y" * 2000), ([[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0]], b"x" * 300, b"y" * 300)]
        models = [(29, parts, [-1, -1, -1], [1, 1, 1]), (30, parts, [-1, -1, -1], [1, 1, 1])]
        cfg = {"a30": {"29": {"name": "pod", "boxes": [{"center": [0, 0, 0.5], "half": [0.5, 0.5, 0.5]}, {"center": [2, 0, 0.5], "half": [0.5, 0.5, 0.5]}]}}}
        out, notes = bc.apply_overrides(models, "a30", cfg)
        self.assertEqual([len(m[1]) for m in out], [2, 2])
        self.assertEqual(out[1], models[1])                                   # another model of the map keeps its parts
        self.assertEqual(out[0][2], [-0.5, -0.5, 0.0])                         # the bounds follow the boxes
        self.assertEqual(out[0][3], [2.5, 0.5, 1.0])
        self.assertEqual(len(notes), 1)
        self.assertEqual(bc.apply_overrides(models, "a10", cfg)[0], models)    # another map: untouched

    def test_config_is_small_and_names_its_reason(self):
        cfg = bc.load_config()
        self.assertIn("a30", cfg)
        for tag, row in cfg["a30"].items():
            self.assertTrue(row["reason"])
            self.assertLessEqual(len(row["boxes"]), 8, f"model {tag}: a handful of boxes, each is a part the mover may gather")
            for box in row["boxes"]:
                self.assertTrue(all(h > 0 for h in box["half"]))

    def test_the_bake_applies_the_override_before_writing_the_paks(self):
        text = (TOOLS / "convert_object_collision.py").read_text(encoding="utf-8")
        self.assertIn("models, simplified = box_collision.apply_overrides(models, directory.name)", text)
        self.assertLess(text.index("box_collision.apply_overrides("), text.index("data = build_pak(models, scripted)"))
        self.assertIn("simplified collision (boxes)", text)

    def test_rebuilt_paks_keep_the_script_created_placements_and_other_models(self):
        if not BUILT:
            self.skipTest("built a30 object collision missing")
        import convert_object_collision as oc
        old_oc, old_of = (A30 / "campaign/objcoll.pak").read_bytes(), (A30 / "campaign/objfeat.pak").read_bytes()
        new_oc, new_of, notes = bc.simplify_paks(old_oc, old_of, "a30")
        self.assertEqual(oc.read_scripted(new_oc), oc.read_scripted(old_oc))
        if ALREADY_SIMPLIFIED:   # the a30 paks were rebaked with the boxes: applying the override again changes nothing
            self.assertEqual(len(new_oc), len(old_oc))
            self.assertEqual(len(new_of), len(old_of))
            return
        before, after = oc.read_pak(old_oc), oc.read_pak(new_oc)
        self.assertEqual([m[0] for m in before], [m[0] for m in after])
        for b, a in zip(before, after):
            if b[0] != 29:
                self.assertEqual(b[3], a[3])
        self.assertEqual(len(oc.read_feature_pak(new_of)), sum(len(m[3]) for m in after))
        self.assertLess(len(new_oc) + len(new_of), len(old_oc) + len(old_of) - 20000)   # the 26 KB pod became about 2 KB


def build_harness(tmp):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc and Path("C:/msys64/mingw64/bin/gcc.exe").exists():
        cc = "C:/msys64/mingw64/bin/gcc.exe"
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    exe = Path(tmp) / "box_walk_test.exe"
    subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                    str(ROOT / "tests/box_walk_test.c"), *(str(ROOT / "src" / f) for f in ("collision.c", "actor_mover.c", "bipmove.c", "objcoll.c")), "-lm", "-o", str(exe)],
                   check=True, capture_output=True)
    return exe


def run_harness(exe, tmp, objcoll, objfeat, scenery_rows, script):
    scen, scr = Path(tmp) / "scenery.txt", Path(tmp) / "script.txt"
    scen.write_text("".join(scenery_rows))
    scr.write_text("\n".join(script) + "\n")
    env = dict(os.environ)
    env["PATH"] = str(Path(exe).parent) + os.pathsep + "C:/msys64/mingw64/bin" + os.pathsep + env.get("PATH", "")
    r = subprocess.run([str(exe), str(A30 / "bsp/a30_a.dcc"), str(A30 / "bsp/a30_a.dcm"), str(objcoll), str(objfeat), str(scen), str(scr)], capture_output=True, text=True, env=env)
    assert r.returncode == 0, r.stderr
    return [line.split() for line in r.stdout.strip().splitlines()[1:]]


@unittest.skipUnless(BUILT, "built a30 data missing (assets_build/a30)")
class OnTheRealBsp(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import numpy as np
        cls.np = np
        cls.tmp = tempfile.mkdtemp()
        cls.exe = build_harness(cls.tmp)
        rows = json.loads((A30 / "placements.json").read_text())
        pod = next(e for e in rows if e.get("name") == "pod_of_death")
        cls.pos = np.array(pod["pos"])
        yaw, pitch, roll = pod["rot"]
        cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
        cls.R = np.array([[cy * cp, cy * sp * sr - sy * cr, cy * sp * cr + sy * sr], [sy * cp, sy * sp * sr + cy * cr, sy * sp * cr - cy * sr], [-sp, cp * sr, cp * cr]])
        # the replay places the pod itself even when her saved profile removes it (pod_of_death scenery:172 disabled + Draw: off, F-A30A-POD-HIDE, 2026-11-20 / 11-22): the boxes are what a
        # profile that puts the pod back plays, and a disabled row has no "bsps", so the pod is taken as a30_a by name (the start lies in its hull)
        cls.scenery = [("%d %f %f %f %f %f %f\n" % (e["model_tag"], *e["pos"], *e["rot"])) for e in rows
                       if ("a30_a" in e["bsps"] or e is pod) and e["model_tag"] is not None and (not e.get("pl_disabled") or e is pod) and e["kind_id"] in (0, 6, 7)]
        old_oc, old_of = A30 / "campaign/objcoll.pak", A30 / "campaign/objfeat.pak"
        new_oc, new_of, _ = bc.simplify_paks(old_oc.read_bytes(), old_of.read_bytes(), "a30")
        cls.box_paks = (Path(cls.tmp) / "box_oc.pak", Path(cls.tmp) / "box_of.pak")
        cls.box_paks[0].write_bytes(new_oc)
        cls.box_paks[1].write_bytes(new_of)
        cls.old_paks = (old_oc, old_of)
        cls.start = cls.w((-0.04, -0.04, 0.40))

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    @classmethod
    def w(cls, m):
        return cls.pos + cls.R @ cls.np.array(m, float)

    @classmethod
    def m(cls, w):
        return cls.R.T @ (cls.np.array(w, float) - cls.pos)

    def feet_in_model(self, row):
        return self.m([float(row[1]), float(row[2]), float(row[3])])

    def walk(self, paks, direction, steps, step=0.04):
        d = self.R @ self.np.array([direction[0], direction[1], 0.0]) * step
        s = self.start
        out = run_harness(self.exe, self.tmp, *paks, self.scenery, ["walk %f %f %f %f %f %d" % (s[0], s[1], s[2], d[0], d[1], steps)])[0]
        return self.feet_in_model(out), out

    def test_the_player_stands_on_the_floor_and_walks_out_of_the_hatch(self):
        feet, row = self.walk(self.box_paks, (-1, 0), 80)
        self.assertEqual(row[4:], ["1", "0"])      # grounded, never blocked
        self.assertLess(feet[0], -1.6)             # out of the -x end, past the hull
        self.assertTrue(-0.3 < feet[2] < 0.1)      # on the BSP floor outside (model z -0.08 measured), not fallen through the world
        stand = run_harness(self.exe, self.tmp, *self.box_paks, self.scenery, ["settle %f %f %f 60" % tuple(self.start)])[0]
        self.assertEqual(stand[4], "1")
        self.assertAlmostEqual(float(self.feet_in_model(stand)[2]), 0.35, delta=0.02)   # the floor top (model z 0.15) plus the pill radius

    def test_the_seat_pockets_and_the_nose_stay_blocked(self):
        for direction in ((0, 1), (0, -1)):
            feet, row = self.walk(self.box_paks, direction, 20)
            self.assertLess(abs(feet[1]), 0.1, f"direction {direction}: the walls are at |y| 0.25, the body is 0.2 wide each side")
            self.assertGreater(int(row[5]), 10)
        feet, row = self.walk(self.box_paks, (1, 0), 80)
        self.assertLess(feet[0], 1.25)
        self.assertGreater(int(row[5]), 10)

    def test_the_boxes_behave_like_the_full_hull_inside(self):
        if ALREADY_SIMPLIFIED:
            self.skipTest("the built a30 paks are already the boxes (no full hull to compare with)")
        for direction, steps in (((0, 1), 20), ((0, -1), 20), ((1, 0), 80)):
            full, _ = self.walk(self.old_paks, direction, steps)
            box, _ = self.walk(self.box_paks, direction, steps)
            self.assertLess(abs(full[1] - box[1]) if direction[0] == 0 else abs(full[0] - box[0]), 0.2, f"direction {direction}")

    def test_projectiles_still_stop_on_the_hull(self):
        if ALREADY_SIMPLIFIED:
            self.skipTest("the built a30 paks are already the boxes (no full hull to compare with)")
        np = self.np
        import random
        rnd = random.Random(7)
        lines, rays = [], []
        for _ in range(200):
            u = np.array([rnd.gauss(0, 1) for _ in range(3)])
            u /= np.linalg.norm(u)
            a = np.array([0.4, 0, 0.5]) + u * 3.0
            b = np.array([rnd.uniform(-1.2, 1.8), rnd.uniform(-0.6, 0.6), rnd.uniform(0.0, 1.1)])
            lines.append("ray %f %f %f %f %f %f 0" % (*self.w(a), *self.w(b)))
            rays.append((a, b))
        full = run_harness(self.exe, self.tmp, *self.old_paks, self.scenery, lines)
        box = run_harness(self.exe, self.tmp, *self.box_paks, self.scenery, lines)
        hit_full = [i for i, r in enumerate(full) if float(r[1]) < 1.0]
        hit_both = [i for i in hit_full if float(box[i][1]) < 1.0]
        self.assertGreater(len(hit_full), 100)
        self.assertGreaterEqual(len(hit_both), int(len(hit_full) * 0.97), "a ray the hull stops, the boxes stop")
        early = [(float(full[i][1]) - float(box[i][1])) * float(np.linalg.norm(self.w(rays[i][1]) - self.w(rays[i][0]))) for i in hit_both]
        self.assertLess(sum(early) / len(early), 0.25, "the boxes stop a ray on average no more than 0.25 wu before the hull")

    def test_a_move_in_the_pod_costs_a_tenth(self):
        cost = ["cost %f %f %f 300" % tuple(self.start)]
        box = run_harness(self.exe, self.tmp, *self.box_paks, self.scenery, cost)[0]
        if not ALREADY_SIMPLIFIED:
            full = float(run_harness(self.exe, self.tmp, *self.old_paks, self.scenery, cost)[0][1])
            self.assertLess(float(box[1]), full / 5.0, "5 times cheaper at the very least (measured 14 times on the host)")
        self.assertLessEqual(float(box[2]), 12.0)                  # features a move
        self.assertLessEqual(float(box[3]), 6.0)                   # object parts a move


if __name__ == "__main__":
    unittest.main()

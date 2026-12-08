"""The actors' collision meshes (tools/assets/body_mesh.py, src/body_mesh.c): the per-shot material test of docs/archive/feature/ENEMY_BEHAVIOUR.md J0 / J1 / H1.

The C harness (tests/body_mesh_test.c) runs body_mesh_ray over the real b30 Jackal and Hunter meshes posed at the bind pose; a numpy oracle
casts the same rays at the same triangles (OpenCE collision_model_test_vector: the first surface of the region's current permutation)."""
import os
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
sys.path.insert(0, str(ROOT / "tools" / "assets"))

import body_mesh as bm  # noqa: E402


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
def compile_harness(tmp):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    exe = Path(tmp) / "bm.exe"
    subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                    str(ROOT / "tests/body_mesh_test.c"), str(ROOT / "src/body_mesh.c"), "-lm", "-o", str(exe)], check=True)
    return exe


@unittest.skipUnless(XISO, xiso_config.REASON)
class Synthetic(unittest.TestCase):
    def test_harness(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = subprocess.run([str(compile_harness(tmp))], capture_output=True, text=True).stdout
        self.assertIn("body_mesh ok", out, out)

    def test_ceiling_is_the_tripwire(self):
        text = (ROOT / "tests/test_anims_alpha_maps.py").read_text(encoding="utf-8")
        value = float(re.search(r"FLOOR_CEILING = int\(([\d.]+) \* 1048576\)", text).group(1))
        self.assertEqual(bm.FLOOR_CEILING, int(value * 1048576))


def bind_world(unit):
    """Render node -> model space bind matrix (3 x 4 rows), as export_weapons.bind_triangles poses the collision model."""
    import collision_parts as cp
    world = []
    for n in unit["model"].tag.node["nodes"]:
        local = cp.local_matrix(n["default rotation"], n["default translation"])
        parent = n["parent node index"]
        world.append(local if parent < 0 else cp.matmul(world[parent], local))
    return world


@unittest.skipUnless(XISO, xiso_config.REASON)
class B30(unittest.TestCase):
    """Real meshes. The rays come from one side across a grid over the whole body (1 wu wide, the model's height)."""

    @classmethod
    def setUpClass(cls):
        try:
            import halotags as ht
            cls.m = ht.load_map("b30")
        except Exception as e:  # noqa: BLE001
            raise unittest.SkipTest(f"b30 tags unavailable: {e}")
        cls.tmp = tempfile.TemporaryDirectory()
        cls.exe = compile_harness(cls.tmp.name)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def body(self, path):
        unit = next(t for t in self.m.find("bipd") if t.path == path)
        block, info = bm.body_block(unit.node, unit.node["collision model"])
        self.assertIsNotNone(block, info)
        coll = unit.node["collision model"].tag.node
        return unit.node, block, coll

    def cast(self, path, origin_x, direction, shield_down, reps=0, head_drop=0.0):
        """(C materials, oracle materials, coll node, ns per ray or None, ray heights as fractions of the standing height) over a 32 x 40
        grid of rays along +-x (x is the unit's forward: +x stands in front of it)."""
        unit, block, coll = self.body(path)
        world = bind_world(unit)
        for i, n in enumerate(unit["model"].tag.node["nodes"]):   # a posed head: the head nodes lowered (a Jackal ducking behind its shield)
            if head_drop and ("head" in n["name"] or "ponytail" in n["name"]):
                world[i] = [row[:] for row in world[i]]
                world[i][2][3] -= head_drop
        standing = float(unit["standing collision height"])
        ys, zs = np.linspace(-0.6, 0.6, 32), np.linspace(0.01, standing * 1.4, 40)
        rays = [(origin_x, y, z, direction, 0.0, 0.0, 6.0) for z in zs for y in ys]
        d = Path(self.tmp.name)
        (d / "mesh.bin").write_bytes(bm.pack([block]))
        mats = [float(len(world))] + [x for w in world for x in (w[0][0], w[1][0], w[2][0], w[0][1], w[1][1], w[2][1], w[0][2], w[1][2], w[2][2], w[0][3], w[1][3], w[2][3])]
        (d / "mats.bin").write_bytes(struct.pack("<%df" % len(mats), *mats))
        flat = [float(len(rays))] + [x for r in rays for x in r]
        (d / "rays.bin").write_bytes(struct.pack("<%df" % len(flat), *flat))
        args = [str(self.exe), "rays", str(d / "mesh.bin"), "0", str(d / "mats.bin"), str(d / "rays.bin"), "1" if shield_down else "0"] + ([str(reps)] if reps else [])
        lines = subprocess.run(args, capture_output=True, text=True, check=True).stdout.split()
        ns = None
        if reps:
            ns = float(lines[lines.index("ns_per_ray") + 1])
            lines = lines[:lines.index("ns_per_ray")]
        got = [int(x) for x in lines]
        return got, self.oracle(unit, coll, world, rays, shield_down), coll, ns, [r[2] / standing for r in rays]

    def oracle(self, unit, coll, world, rays, shield_down):
        """First triangle per ray, numpy, over each node's bsp of the region's chosen permutation (perm 0, the shield swap to 1)."""
        names = [n["name"] for n in unit["model"].tag.node["nodes"]]
        tris, mats = [], []
        for cn in coll["nodes"]:
            region = cn["region"]
            if region < 0 or not len(cn["bsps"]) or cn["name"] not in names:
                continue
            reg = coll["regions"][region]
            perm = 1 if shield_down and int(reg["flags"]) & 16 and len(reg["permutations"]) > 1 else 0
            if perm >= len(cn["bsps"]):
                continue
            bsp = cn["bsps"][perm]
            w = world[names.index(cn["name"])]
            pts = [[sum(w[i][k] * p["point"][k] for k in range(3)) + w[i][3] for i in range(3)] for p in bsp["vertices"]]
            edges = list(bsp["edges"])
            for s, surface in enumerate(bsp["surfaces"]):
                if not 0 <= surface["material"] < len(coll["materials"]):
                    continue
                ring = bm.surface_ring(edges, list(range(len(pts))), s, surface["first edge"])
                for i in range(1, len(ring) - 1):
                    tris.append((pts[ring[0]], pts[ring[i]], pts[ring[i + 1]]))
                    mats.append(surface["material"])
        T = np.array(tris, dtype=np.float64)
        a, e1, e2 = T[:, 0], T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]
        out = []
        for r in rays:
            o, d = np.array(r[:3]), np.array(r[3:6])
            p = np.cross(d, e2)
            det = np.einsum("ij,ij->i", e1, p)
            ok = np.abs(det) > 1e-12
            inv = np.where(ok, 1.0 / np.where(ok, det, 1.0), 0.0)
            s = o - a
            u = np.einsum("ij,ij->i", s, p) * inv
            q = np.cross(s, e1)
            v = (q @ d) * inv
            t = np.einsum("ij,ij->i", e2, q) * inv
            hit = ok & (u >= 0) & (u <= 1) & (v >= 0) & (u + v <= 1) & (t > 0) & (t < r[6])
            out.append(int(mats[int(np.argmin(np.where(hit, t, np.inf)))]) if hit.any() else -1)
        return out

    def assert_matches_oracle(self, got, want):
        diff = sum(1 for g, w in zip(got, want) if g != w)
        self.assertLessEqual(diff, 2, f"{diff} of {len(got)} rays differ from the oracle (edge rounding allows 2)")

    def front_bands(self, unit_path):
        """[(from z fraction, material)] of the unit's front view in the built b30 weapons.json (export_weapons.height_bands), [] when absent."""
        import json
        path = ROOT / "assets_build/b30/weapons.json"
        if not path.exists():
            return []
        body = next((b for b in json.loads(path.read_text(encoding="utf-8"))["bodies"] if b["unit_path"] == unit_path), None)
        return [(b["from_z"], b["material"]) for b in body["bands"]["front"]] if body else []

    def material(self, coll, name):
        return next(i for i, m in enumerate(coll["materials"]) if m["name"] == name)

    def test_j1_jackal_head_from_the_front(self):
        got, want, coll, ns, z = self.cast("characters\\jackal\\jackal", 3.0, -1.0, False, reps=50)
        self.assert_matches_oracle(got, want)
        head = self.material(coll, "head")
        self.assertTrue(int(coll["materials"][head]["flags"]) & 1)
        heights = [h for g, h in zip(got, z) if g == head]
        self.assertGreaterEqual(len(heights), 3, "frontal rays strike the head material (a narrow head: 5 of the 32 columns 1.2 wu wide)")
        print(f"\n  jackal frontal grid, bind pose: {len(heights)} head ({min(heights):.2f}-{max(heights):.2f} of the standing height), "
              f"{got.count(self.material(coll, 'shield'))} shield of {len(got)} rays; host {ns:.0f} ns per ray")
        # the test follows the pose: the head ducked 0.15 wu is still struck, at heights the bind pose bands give to another material
        ducked, want, _, _, z = self.cast("characters\\jackal\\jackal", 3.0, -1.0, False, head_drop=0.15)
        self.assert_matches_oracle(ducked, want)
        low = [h for g, h in zip(ducked, z) if g == head]
        self.assertGreaterEqual(len(low), 3, "the ducked head is struck")
        self.assertLess(max(low), min(heights), "lower than the bind pose head")
        bands = self.front_bands("characters\\jackal\\jackal")
        if bands:   # weapons.json built: what the height band of the front view says for the same rays
            said = [next(m for z0, m in reversed(bands) if h >= z0) for h in low]
            self.assertTrue(all(m != head for m in said), f"the front bands call every ducked head hit another material ({said})")

    def test_j0_broken_jackal_shield_stops_blocking(self):
        """J0 regression: OpenCE damage.c:2659-2687 swaps the `shield` region to `~shield_off` at 0 shield; collision follows (collision_models.c:106)."""
        up, want_up, coll, _, _ = self.cast("characters\\jackal\\jackal", 3.0, -1.0, False)
        down, want_down, _, _, _ = self.cast("characters\\jackal\\jackal", 3.0, -1.0, True)
        self.assert_matches_oracle(up, want_up)
        self.assert_matches_oracle(down, want_down)
        shield = self.material(coll, "shield")
        self.assertGreater(up.count(shield), 30, "a raised shield blocks a large frontal area")
        self.assertLess(down.count(shield), up.count(shield) * 0.1, "a broken shield keeps only its small emitter")
        stopped = [d for u, d in zip(up, down) if u == shield]
        self.assertGreater(sum(1 for d in stopped if d != shield), len(stopped) * 0.9,
                           "the rays the raised shield stopped pass it once it is down (the bind pose holds it beside the body: they reach what is behind)")

    def swaps(self, path, index=0, model_tag=None):
        unit, block, coll = self.body(path)
        d = Path(self.tmp.name)
        data = bm.pack([block])
        (d / "swap.bin").write_bytes(data)
        if model_tag is None:   # the block's own render model tag (body header @4)
            model_tag = struct.unpack_from("<I", data, struct.unpack_from("<I", data, 8)[0] + 4)[0]
        out = subprocess.run([str(self.exe), "swaps", str(d / "swap.bin"), str(index), str(model_tag)], capture_output=True, text=True, check=True).stdout.split()
        n = int(out[1])
        return [(int(out[2 + 2 * i]), int(out[3 + 2 * i])) for i in range(n)], unit, coll, model_tag

    def test_jackal_shield_drawn_broken(self):
        """Jackal shield on screen: at 0 shield the renderer shows the `shield` region's `~shield_off` (OpenCE damage.c:2660-2688 sets the object's
        region_permutations, which the model draw reads). level.c shield_swap_prepare takes these pairs from body_mesh_shield_swaps."""
        pairs, unit, coll, tag = self.swaps("characters\\jackal\\jackal")
        regions = unit["model"].tag.node["regions"]
        self.assertEqual(len(pairs), 1, pairs)
        region, perm = pairs[0]
        self.assertEqual(regions[region]["name"], "shield")
        self.assertEqual(regions[region]["permutations"][perm]["name"], "~shield_off")
        self.assertEqual(self.swaps("characters\\jackal\\jackal", -1, tag)[0], pairs, "a body (corpse) finds it by its render model")
        self.assertEqual(self.swaps("characters\\jackal\\jackal", 0, tag + 1)[0], [], "another render model swaps nothing")
        hunter, _, hcoll, _ = self.swaps("characters\\hunter\\hunter")
        flagged = [r for r in hcoll["regions"] if int(r["flags"]) & 16 and len(r["permutations"]) > 1]
        self.assertEqual(len(hunter), len(flagged), "only regions flagged missing when shield is zero swap")

    def test_h1_hunter_skin_weak_spots(self):
        back, want, coll, _, zb = self.cast("characters\\hunter\\hunter", -3.0, 1.0, False)
        self.assert_matches_oracle(back, want)
        front, want, _, _, zf = self.cast("characters\\hunter\\hunter", 3.0, -1.0, False)
        self.assert_matches_oracle(front, want)
        skin = self.material(coll, "skin")
        self.assertTrue(int(coll["materials"][skin]["flags"]) & 1, "the skin is head-flagged (the headshot rule's weak spot)")
        belly = [h for g, h in zip(front, zf) if g == skin]
        neck = [h for g, h in zip(back, zb) if g == skin]
        self.assertGreaterEqual(len(belly), 5, "from the front the rays find the skin between the armour plates (no height band ever had it)")
        self.assertGreaterEqual(len(neck), 2, "from behind, the back of the neck")
        self.assertGreater(min(neck), max(belly), "the neck sits above the belly gap")
        print(f"\n  hunter skin: front {len(belly)} rays at {min(belly):.2f}-{max(belly):.2f}, back {len(neck)} at {min(neck):.2f}-{max(neck):.2f} of the standing height")


if __name__ == "__main__":
    unittest.main()

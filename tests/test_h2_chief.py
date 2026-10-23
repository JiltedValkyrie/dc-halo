"""tools/assets/h2_chief.py: the Halo 2 Master Chief's DREAMCAST MAGIC entry (the visible row with its three pose clips, the hidden rows). Synthetic parts
always run; the parts on real data skip without the user's Halo 2 maps (single_player_shared.map + mainmenu.map in export/h2/maps or DCE_H2_MAPS).
The pose check runs the entry through the runtime's own animation code (tests/h2_chief_test.c: src/anim.c anim_orient_base / anim_world / rig_skin and
gallery_anim.h gallery_clip_list) and compares every vertex with the pose it was built from."""
import os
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
import h2_chief as hc  # noqa: E402
import h2map  # noqa: E402

HAVE_MAPS = all(h2map.find_map(n) for n in hc.NEEDED)


def nodes_of(parents, translations, rotations):
    return [dict(name="n%d" % i, parent=p, translation=t, rotation=q) for i, (p, t, q) in enumerate(zip(parents, translations, rotations))]


class Synthetic(unittest.TestCase):
    def test_two_bones_keep_the_largest_pair_renormalised(self):
        bones = np.array([[3, 5, 7], [2, 0, 0], [4, 6, 1]])
        weights = np.array([[0.2, 0.7, 0.1], [1.0, 0.0, 0.0], [0.5, 0.5, 0.0]])
        n0, n1, w, dropped = hc.two_bones(bones, weights)
        self.assertEqual((n0.tolist(), n1.tolist()), ([5, 2, 4], [3, 2, 6]))
        self.assertEqual(w[0], round(0.7 / 0.9 * 32767))
        self.assertEqual(w[1], 32767)
        self.assertAlmostEqual(dropped, 0.1)

    def test_node_rows_store_the_conjugate_and_link_children(self):
        q = (0.0, 0.0, np.sin(0.3), np.cos(0.3))
        rows = hc.node_rows(nodes_of([-1, 0, 0], [(0, 0, 0), (1, 0, 0), (0, 2, 0)], [(0, 0, 0, 1), q, (0, 0, 0, 1)]))
        self.assertEqual(len(rows), 3 * 44)
        parent, child, sibling, _z, tx, ty, tz, qx, qy, qz, qw, dist = struct.unpack_from("<hhhh3f4ff", rows, 44)
        self.assertEqual((parent, child, sibling), (0, -1, 2))
        self.assertAlmostEqual(qz, -np.sin(0.3), places=6)
        self.assertAlmostEqual(dist, 1.0)
        self.assertEqual(struct.unpack_from("<hh", rows, 2), (1, -1))   # the root's first child, no sibling

    def test_clip_of_the_bind_pose_gives_the_bind_locals(self):
        q = (0.1, 0.2, 0.3, 0.9273618495495703)
        nodes = nodes_of([-1, 0], [(0, 0, 1), (0.5, 0, 0)], [(0, 0, 0, 1), q])
        clip = hc.clip_of("BIND", hc.bind_worlds(nodes), [-1, 0])
        self.assertTrue(np.allclose(clip.pos[0, 1], (0.5, 0, 0), atol=1e-6))
        self.assertTrue(np.allclose(np.abs(clip.rot[0, 1]), np.abs(hc.stored(q)), atol=1e-5))

    def test_graph_layout(self):
        clips = [hc.Clip(n, np.tile(np.array([0, 0, 0, 1.0], np.float32), (2, 1)), np.zeros((2, 3), np.float32)) for n in hc.CLIP_NAMES]
        g = hc.bake_graph(["a", "b"], [-1, 0], clips)
        self.assertEqual(g[:4], b"DCN2")
        self.assertEqual(struct.unpack_from("<HH", g, 4), (2, 3))
        names = [g[68 + 48 * i:68 + 48 * i + 32].split(b"\0")[0].decode() for i in range(3)]
        self.assertEqual(names, list(hc.CLIP_NAMES))
        self.assertEqual(hc.rig_row(0x7D0001, 3)[:12], b"DCAR" + struct.pack("<IHH", 0x7D0001, 3, 0))

    def test_poses_file(self):
        poses = hc.load_poses()
        self.assertEqual([p["name"] for p in poses["poses"]], list(hc.CLIP_NAMES))
        self.assertEqual(len(poses["nodes"]), 33)
        for p in poses["poses"]:
            self.assertEqual(len(p["frames"]), 33)
            for f in p["frames"]:
                self.assertAlmostEqual(float(np.linalg.norm(f["rotation"])), 1.0, places=4)   # 7 decimals stored


@unittest.skipUnless(HAVE_MAPS, "needs single_player_shared.map and mainmenu.map from the user's Halo 2 disc")
class Entry(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.items = hc.build_items()

    def test_rows(self):
        labels = [it[0]["label"] for it in self.items]
        self.assertEqual(labels[0], "MASTER CHIEF (HALO 2)")
        self.assertEqual(labels[1:], ["H2 CHIEF L1", "H2 CHIEF L2", "H2 CHIEF L3", "H2 CHIEF L4", "H2 CHIEF FP ARMS", "H2 CHIEF FP BODY",
                                      "H2 SMG L1", "H2 SMG L2"])
        import build_gallery as bg
        self.assertEqual(self.items[0][4]["row_flags"], bg.ROW_ANIMS | bg.ROW_START_FIRST | bg.ROW_BUMP)
        self.assertTrue(all(it[4]["row_flags"] == bg.ROW_HIDDEN and it[0]["index"] == 0xFFFF for it in self.items[1:]))
        self.assertEqual(self.items[0][4]["triangles"], 3086 - 44 + 2 * 690)   # the emblem left out, two SMGs
        total = sum(len(it[3]) + sum(len(e[8]) for e in it[5].values()) + sum(len(b) for _, b in it[4]["anims"]) for it in self.items)
        self.assertEqual(self.items[0][6], {})   # no raw 16 bit upgrade: every base map VQ (the viewer's VRAM pool, lead 2026-10-22)
        import convert_bitmaps as cbm
        for key in (hc.ID_DIFFUSE, hc.ID_SMG):
            self.assertTrue(self.items[0][5][key][6] & cbm.F_VQ)
        self.assertEqual(self.items[0][5][hc.ID_DIFFUSE][3], 512)   # the 512 side kept
        self.assertLess(total, 2 * 1048576)

    def test_model_blob(self):
        blob = self.items[0][3]
        self.assertEqual(blob[:4], b"DCMD")
        nodes, markers, regions, perms, shaders, geoms, parts, version = struct.unpack_from("<8H", blob, 4)
        self.assertEqual((nodes, markers, regions, perms, shaders, geoms, version), (33, 0, 1, 1, 3, 1, 2))
        self.assertEqual(parts, 4 + 2)   # armour, visor, two SMGs, the visor's 4x and 16x alternatives
        env_off, env_count = struct.unpack_from("<II", blob, 80)
        self.assertEqual(env_count, 3)
        self.assertLess(self.items[0][4]["dropped_third_weight"], 0.11)

    def test_every_pose_through_the_runtime(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        entry = self.items[0]
        blob, anims = entry[3], dict(entry[4]["anims"])
        poses = hc.load_poses()
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            exe = tmp / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/h2_chief_test.c"), str(ROOT / "src/anim.c"), str(ROOT / "third_party/sh4zam/source/sw/shz_xmtrx_sw.c"),
                            "-lm", "-o", str(exe)], check=True)
            for name, data in (("m", blob), ("g", anims["graph"]), ("r", anims["rig"])):
                (tmp / name).write_bytes(data)
            out = subprocess.run([str(exe), str(tmp / "m"), str(tmp / "g"), str(tmp / "r"), str(tmp / "o")], capture_output=True, text=True, check=True).stdout
            self.assertIn("h2_chief_test: ok", out)
            raw = (tmp / "o").read_bytes()
        count = struct.unpack_from("<i", raw)[0]
        names = [raw[4 + 32 * i:36 + 32 * i].split(b"\0")[0].decode() for i in range(count)]
        self.assertEqual(names, list(hc.CLIP_NAMES))   # the viewer's list, ICONIC first
        vcount = struct.unpack_from("<I", blob, 20)[0]
        got = np.frombuffer(raw, "<f4", offset=4 + 32 * count).reshape(count, vcount, 3)
        voff = struct.unpack_from("<9I", blob, 36)[7]
        import convert_models as cm
        v = np.frombuffer(blob, cm.VOUT, vcount, voff)
        W = hc.bind_worlds(hc.model_levels(hc.open_maps(), hc.CHIEF)["nodes"])
        s = (v["w"] / 32767.0)[:, None]
        p = v["p"].astype(np.float64)
        for k, pose in enumerate(poses["poses"]):
            F = hc.pose_frames(pose)
            skin = F @ np.linalg.inv(W)
            a = np.einsum("nij,nj->ni", skin[v["n0"]][:, :3, :3], p) + skin[v["n0"]][:, :3, 3]
            b = np.einsum("nij,nj->ni", skin[v["n1"]][:, :3, :3], p) + skin[v["n1"]][:, :3, 3]
            want = s * a + (1 - s) * b
            err = np.linalg.norm(got[k] - want, axis=1).max()
            self.assertLess(err, 0.002, f"{pose['name']}: a vertex lands {err:.4f} wu from the pose")


if __name__ == "__main__":
    unittest.main()

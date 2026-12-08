"""Impostor cards: the offline baker on a synthetic model, the pose convention against anim.c, and src/impostor.c on the
host (synthetic blobs, plus every blob of assets_build/a10/impostors.pak when it is there)."""
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import bake_impostors as bi  # noqa: E402

PAK = ROOT / "assets_build" / "a10" / "impostors.pak"


def cube_model(size=0.5, kind=0):
    """A textured cube as parse_dcmd returns it, 12 triangles of one shader."""
    corners = np.array([[x, y, z] for x in (-size, size) for y in (-size, size) for z in (0, 2 * size)], np.float64)
    quads = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    tris = np.array([t for a, b, c, d in quads for t in ((a, b, c), (a, c, d))], np.int64)
    verts = np.zeros(len(corners), bi.VDT)
    verts["p"] = corners
    verts["n"] = np.clip(np.round(corners / np.linalg.norm(corners, axis=1, keepdims=True).clip(1e-9) * 127), -127, 127)
    verts["uv"] = 0
    return {"shaders": [(kind, 7)], "pieces": [(0, 0, tris)], "uscale": 1.0, "vscale": 1.0, "verts": verts, "nodes": [],
            "p": corners, "n": verts["n"].astype(np.float64), "radius": float(np.linalg.norm(corners, axis=1).max())}


class BakeTests(unittest.TestCase):
    def test_views_cover_above_and_below(self):
        vs = bi.views()
        self.assertEqual(len(vs), 58)
        self.assertLessEqual(len(vs), bi.GRID * bi.GRID)
        dirs = np.array([d for d, _, _ in vs])
        self.assertTrue(np.allclose(np.linalg.norm(dirs, axis=1), 1))
        self.assertAlmostEqual(dirs[:, 2].max(), 1)
        self.assertAlmostEqual(dirs[:, 2].min(), -1)
        for d, r, u in vs:   # camera basis: right x up = toward camera
            self.assertTrue(np.allclose(np.cross(r, u), d, atol=1e-9))

    def test_cube_bake(self):
        model = cube_model()
        red = np.zeros((4, 4, 4))
        red[..., 0] = 255
        red[..., 3] = 255
        blob, image = bi.bake(model, {7: red}, 3.0)
        head = bi.HEADER.unpack_from(blob)
        self.assertEqual(head[0], b"DCIM")
        self.assertEqual(bi.HEADER.size, 48)
        cels, side, grid = head[2], head[3], head[4]
        self.assertEqual((cels, side, grid), (58, 512, 8))
        half, cutoff, centre = head[9], head[11], head[12:15]
        self.assertAlmostEqual(cutoff, 3.0)
        self.assertTrue(np.allclose(centre, (0, 0, 0.5), atol=1e-6))   # card centred on the bounds, not the origin
        self.assertAlmostEqual(half, np.sqrt(0.75) * 64 / 60, places=5)
        tex_offset, tex_size = head[15], head[16]
        self.assertEqual(tex_offset % 32, 0)
        self.assertEqual(len(blob), tex_offset + tex_size)
        a = np.asarray(image)
        cell = side // grid
        side_view = a[3 * cell:4 * cell, 0:cell]   # first view of the side ring
        self.assertEqual(side_view[cell // 2, cell // 2, 3], 255)
        self.assertEqual(side_view[0, 0, 3], 0)
        self.assertGreater(side_view[cell // 2, cell // 2, 0], 100)   # lit red
        self.assertTrue((a[:, :, 3] == 0).sum() > 0)
        empty = a[7 * cell:, 2 * cell:]   # past the 58th view
        self.assertFalse(empty[..., 3].any())

    def test_additive_only_model_has_no_card(self):
        tex = np.full((4, 4, 4), 255.0)
        self.assertIsNone(bi.bake(cube_model(kind=2), {7: tex}, 0.0))

    def test_alpha_tested_cut(self):
        clear = np.zeros((4, 4, 4))
        self.assertIsNone(bi.bake(cube_model(kind=3), {7: clear}, 0.0))

    def test_pack_round_trip(self):
        rows = [(5, b"a" * 40), (9, b"b" * 70)]
        data = bi.pack(rows)
        self.assertEqual(bi.read_pak(data), rows)
        for i in range(2):
            self.assertEqual(struct.unpack_from("<III", data, 8 + 12 * i)[1] % 32, 0)

    def test_mat_from_is_conjugate_rotation(self):
        """anim.c mat_from: the standard matrix of the conjugate quaternion (anim.h)."""
        import anim_lib as al
        q = np.array([0.1, -0.4, 0.3, 0.85])
        m = bi.mat_from(q, (1, 2, 3))
        conj = q.copy()
        conj[:3] = -conj[:3]
        self.assertTrue(np.allclose(m[:3, :3], al.quat_matrix(conj)))
        self.assertTrue(np.allclose(m[:3, 3], (1, 2, 3)))


ENEMY_SHIPS = ("vehicles\\banshee\\banshee", "vehicles\\ghost\\ghost", "vehicles\\wraith\\wraith", "vehicles\\c_dropship\\c_dropship")


class EnemyShipCards(unittest.TestCase):
    """Far cards of the enemy ships (user ruling 2026-10-21, docs/archive/graphics/IMPOSTORS.md "Enemy ship far cards"): the bake keeps them, with
    the full 58 view sphere (a Banshee or dropship that pitches and banks is seen from above and below), on every built map."""

    def test_ships_are_not_excluded(self):
        for path in ENEMY_SHIPS:
            self.assertFalse(any(e in path for e in bi.EXCLUDE), path)

    def test_built_maps_carry_ship_cards(self):
        checked = 0
        for out in sorted((ROOT / "assets_build").iterdir()):
            info_path, pak_path = out / "impostors.json", out / "impostors.pak"
            if not info_path.exists() or not pak_path.exists():
                continue
            rows ={r["name"]: r for r in json.loads(info_path.read_text())}
            blobs = dict(bi.read_pak(pak_path.read_bytes()))
            for path in ENEMY_SHIPS:
                if path not in rows:   # the map's models.pak has no such model
                    continue
                with self.subTest(map=out.name, model=path):
                    row = rows[path]
                    self.assertNotIn("skipped", row)
                    self.assertIn(row["tag"], blobs)
                    head = bi.HEADER.unpack_from(blobs[row["tag"]])
                    self.assertEqual(head[0], b"DCIM")
                    self.assertEqual((head[2], head[3]), (58, 512))   # 58 views, 512 atlas (64 px cells): about 87 KB of VRAM
                    dirs = [bi.CEL.unpack_from(blobs[row["tag"]], bi.HEADER.size + 36 * i)[:3] for i in range(head[2])]
                    self.assertAlmostEqual(max(d[2] for d in dirs), 1.0, places=5)    # straight above
                    self.assertAlmostEqual(min(d[2] for d in dirs), -1.0, places=5)   # straight below
                    checked += 1
        if not checked:
            self.skipTest("no built map with an enemy ship")


class RuntimeTests(unittest.TestCase):
    def test_impostor_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "impostor_test.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/impostor_test.c"), str(ROOT / "src/impostor.c"), "-o", str(exe), "-lm"],
                           check=True)
            args = [str(exe)] + ([str(PAK)] if PAK.exists() else [])
            motion_pak = ROOT / "assets_build/a10/campaign/scripted_impostors.pak"
            if PAK.exists() and motion_pak.exists():
                args.append(str(motion_pak))
            result = subprocess.run(args, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("impostor ok", result.stdout)


if __name__ == "__main__":
    unittest.main()

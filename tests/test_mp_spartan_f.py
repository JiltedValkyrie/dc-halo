"""MULTIPLAYER female Spartan (F-MP-SPARTAN-FEMALE): tools/assets/mp_spartan_f.py builds a gameplay-slice DCMD from the cyborg blob. A synthetic cyborg-shaped blob
(19 nodes on outpost_bodies.CYB_PARENTS, lod0 / lod1 / one tier geometry, a tier table) checks the layout the loader parses; the real Blood Gulch blob is checked
too when the MP bake is present (assets_build/bloodgulch)."""
import json
import struct
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import mp_spartan_f as m  # noqa: E402


def grid(x0, y0, y1, z0, z1, ny, nz, n0):
    """A vertical quad grid at x = x0 (ny x nz vertices), rigid on node n0. -> (vertices, triangles)."""
    v = np.zeros(ny * nz, m.VDT)
    k = 0
    for j, z in enumerate(np.linspace(z0, z1, nz)):
        for i, y in enumerate(np.linspace(y0, y1, ny)):
            v[k]["p"] = (x0, y, z)
            v[k]["n"] = (-127 if x0 < 0 else 127, 0, 0)
            v[k]["uv"] = (i * 1000, j * 1000)
            v[k]["n0"] = v[k]["n1"] = n0
            v[k]["w"] = 32767
            v[k]["pad"] = 7
            k += 1
    t = []
    for j in range(nz - 1):
        for i in range(ny - 1):
            a = j * ny + i
            t += [(a, a + 1, a + ny), (a + 1, a + ny + 1, a + ny)]
    return v, np.array(t)


def synthetic():
    """A cyborg-shaped DCMD v2: 19 nodes, 1 region, 1 perm (lod0 0, lod1 1), 2 shaders, geometries 0 (parts 0-1), 1 (part 2), 2 (part 3, a tier geometry),
    a detail table and a HALO_LODS tier table (ladder head, one row of 3 words)."""
    pos = {"bip01 pelvis": (0, 0, 0.3), "bip01 l thigh": (0, 0.05, 0.3), "bip01 r thigh": (0, -0.05, 0.3), "bip01 l calf": (0, 0.05, 0.16),
           "bip01 r calf": (0, -0.05, 0.16), "bip01 l foot": (0, 0.05, 0.02), "bip01 r foot": (0, -0.05, 0.02)}
    nodes_b, world = b"", {}
    for k, name in enumerate(m.NAMES):
        p = m.PARENTS[k]
        w = np.array(pos.get(name, (0, 0, 0.3 + 0.05 * k)), float)
        t = w - (world[p] if p >= 0 else 0)
        world[k] = w
        nodes_b += struct.pack("<hhhh3f4ff4x", p, -1, -1, 0, *t, 0, 0, 0, 1, 0)
    meshes = [grid(-0.05, -0.08, 0.08, 0.22, 0.36, 5, 4, 0), grid(0.02, -0.035, 0.035, 0.26, 0.34, 3, 3, 0),
              grid(-0.05, -0.08, 0.08, 0.22, 0.36, 3, 3, 0), grid(0.0, 0, 0.1, 0, 0.1, 2, 2, 3)]
    verts, idx, parts = b"", b"", b""
    fv = fi = 0
    for k, (v, t) in enumerate(meshes):
        parts += struct.pack("<hHIIII3f8x", k % 2, 0, fv, len(v), fi, t.size, 0, 0, 0)
        verts += v.tobytes()
        idx += t.astype("<u2").tobytes()
        fv += len(v)
        fi += t.size
    sec = {"nodes": nodes_b, "regions": b"r".ljust(32, b"\0") + struct.pack("<HH4x", 0, 1),
           "perms": b"p".ljust(32, b"\0") + struct.pack("<hhHHIh2x", 0, 1, 0, 0, 0, 0), "markers": b"",
           "shaders": struct.pack("<IHHII", 1, 0, 0, 2, 0) + struct.pack("<IHHII", 3, 0, 0, 4, 0),
           "geoms": struct.pack("<HH4x", 0, 2) + struct.pack("<HH4x", 2, 1) + struct.pack("<HH4x", 3, 1), "parts": parts, "vertices": verts, "indices": idx,
           "detail": bytes(range(40)), "tier": struct.pack("<5f", 50, 0.42, 1, 2, 3) + struct.pack("<3h", 2, 2, 2)}
    order = ("nodes", "regions", "perms", "markers", "shaders", "geoms", "parts", "vertices", "indices", "detail", "tier")
    at, offs = 96, []
    for k in order:
        at = (at + 31) & ~31
        offs.append(at)
        at += len(sec[k])
    out = bytearray(m.HEAD.pack(b"DCMD", len(m.NAMES), 0, 1, 1, 2, 3, 4, 2, fv, fi, 1.0, 1.0, *offs[:9], offs[9], 2, 0, 0, offs[10], 1 | (3 | 0x100) << 16))
    for k, o in zip(order, offs):
        out += b"\0" * (o - len(out)) + sec[k]
    return bytes(out)


def parse(blob):
    """The loader's view: header, section offsets, geometries, parts."""
    h = m.HEAD.unpack_from(blob, 0)
    off = h[13:22]
    geoms = [struct.unpack_from("<HH", blob, off[5] + 8 * g) for g in range(h[6])]
    parts = [struct.unpack_from("<hHIIII", blob, off[6] + 40 * p) for p in range(h[7])]
    return h, off, geoms, parts


class Layout(unittest.TestCase):
    def setUp(self):
        self.src = synthetic()
        self.blob, self.rep = m.build_blob(self.src)

    def test_deterministic(self):
        self.assertEqual(m.build_blob(self.src)[0], self.blob)

    def test_header_and_tables(self):
        h, off, geoms, parts = parse(self.blob)
        sh, soff, gs, _ = parse(self.src)
        self.assertEqual(h[:9], sh[:9])                                         # magic + counts
        self.assertEqual(off[:7], soff[:7])
        self.assertEqual(self.blob[off[0]:off[5]], self.src[off[0]:off[5]])     # nodes, regions, perms, markers, shaders byte for byte
        self.assertEqual(geoms[:2], gs[:2])
        self.assertEqual(geoms[2], (0, 0))                                      # the tier geometry is emptied
        self.assertEqual(parts[3][2:], (0, 0, 0, 0))
        self.assertEqual(h[9], sum(p[3] for p in parts))
        self.assertEqual(h[10], sum(p[5] for p in parts))
        self.assertLessEqual(off[7] + 24 * h[9], off[8])
        self.assertLessEqual(off[8] + 2 * h[10], h[22])
        for o in (off[7], off[8], h[22], h[26]):
            self.assertEqual(o % 32, 0)
        self.assertLessEqual(h[26] + 26, len(self.blob))

    def test_tail_moved_tier_rows_none(self):
        h = m.HEAD.unpack_from(self.blob, 0)
        sh = m.HEAD.unpack_from(self.src, 0)
        self.assertEqual(self.blob[h[22]:h[22] + 40], self.src[sh[22]:sh[22] + 40])       # detail table as is
        self.assertEqual(self.blob[h[26]:h[26] + 20], self.src[sh[26]:sh[26] + 20])       # ladder head as is
        self.assertEqual(struct.unpack_from("<3h", self.blob, h[26] + 20), (-1, -1, -1))  # rows none (model_slim_build)
        self.assertEqual(h[27], sh[27])

    def test_splits_and_ranges(self):
        _, off, _, parts = parse(self.blob)
        _, _, _, sp = parse(self.src)
        lod0, lod1 = self.rep["lod0"], self.rep["lod1"]
        self.assertGreater(lod0["splits"], 0)
        self.assertEqual(lod0["vertices"], sp[0][3] + sp[1][3] + lod0["splits"])
        self.assertEqual(lod0["triangles"], (sp[0][5] + sp[1][5]) // 3 + 2 * lod0["splits"])
        self.assertEqual(lod1["triangles"], sp[2][5] // 3 + 2 * lod1["splits"])
        for p in parts[:3]:   # every index inside its own part
            idx = np.frombuffer(self.blob, "<u2", p[5], off[8] + 2 * p[4])
            self.assertLess(int(idx.max()), p[3])
        self.assertEqual(parts[2][2], parts[0][3] + parts[1][3])               # lod1's vertices after lod0's

    def test_old_vertices_keep_uv_skin_pad(self):
        _, off, _, parts = parse(self.blob)
        _, soff, _, sp = parse(self.src)
        for a, b in zip(sp[:3], parts[:3]):
            x = np.frombuffer(self.src, m.VDT, a[3], soff[7] + 24 * a[2])
            y = np.frombuffer(self.blob, m.VDT, a[3], off[7] + 24 * b[2])
            for k in ("uv", "pad", "n0", "n1", "w", "n"):
                self.assertTrue((x[k] == y[k]).all(), k)

    def test_seat_out_groin_on_plate(self):
        _, off, _, parts = parse(self.blob)
        _, soff, _, sp = parse(self.src)
        x = np.frombuffer(self.src, m.VDT, sp[0][3], soff[7])["p"]
        y = np.frombuffer(self.blob, m.VDT, sp[0][3], off[7])["p"]
        self.assertLess(float((y[:, 0] - x[:, 0]).min()), -0.005)               # the seat grows back (-x)
        g = np.frombuffer(self.blob, m.VDT, sp[1][3], off[7] + 24 * parts[1][2])["p"]
        s = np.frombuffer(self.src, m.VDT, sp[1][3], soff[7] + 24 * sp[1][2])["p"]
        zone = (s[:, 2] > m.PLATE["zr"][0]) & (np.abs(s[:, 1]) < m.PLATE["y"])
        self.assertTrue(zone.any())
        self.assertTrue((g[zone, 0] >= m.PLATE["x"][0] - 1e-4).all())          # the groin front centre on the plate (the V fold gone)
        self.assertLess(float(np.linalg.norm(y - x, axis=1).max()), 0.1)

    def test_rig_mismatch_stops(self):
        bad = bytearray(self.src)
        struct.pack_into("<h", bad, m.HEAD.unpack_from(bad, 0)[13] + 44 * 4, 2)   # node 4's parent
        with self.assertRaises(SystemExit):
            m.build_blob(bytes(bad))

    def test_knobs(self):   # her look, 2026-11-03
        self.assertEqual((m.LEG_SCALE, m.BUTT_AMP, m.FOOT_Y), (1.0, 0.022, 0.85))
        self.assertEqual(self.rep["knobs"], dict(leg_scale=1.0, butt_amp=0.022, foot_y=0.85))

    def test_no_mp_xfar_import(self):   # XFAR is parked (Senior 11-03)
        self.assertNotIn("import mp_xfar", (ROOT / "tools" / "assets" / "mp_spartan_f.py").read_text(encoding="utf-8"))


BG = ROOT / "assets_build" / "bloodgulch"


@unittest.skipUnless((BG / "models.pak").exists() and (BG / "models.json").exists(), "no Blood Gulch MP bake")
class BloodGulch(unittest.TestCase):
    def test_counts_and_size(self):   # her approved shape: lod0 673 t / 646 v, lod1 321 t / 511 v (2026-11-03)
        stats = json.loads((BG / "models.json").read_text(encoding="utf-8"))
        tag = [s["tag"] for s in stats if s.get("name") == m.CYBORG][0]
        blob, rep = m.build_blob(m.models_pak_blob((BG / "models.pak").read_bytes(), tag))
        self.assertEqual((rep["lod0"]["triangles"], rep["lod0"]["vertices"]), (673, 646))
        self.assertEqual((rep["lod1"]["triangles"], rep["lod1"]["vertices"]), (321, 511))
        self.assertLess(len(blob), 40 * 1024)
        _, _, geoms, parts = parse(blob)
        self.assertEqual(geoms[2:], [(0, 0)] * (len(geoms) - 2))
        lod0_end = sum(parts[q][3] for q in range(geoms[0][0], geoms[0][0] + geoms[0][1]))
        for p in range(geoms[1][0], geoms[1][0] + geoms[1][1]):
            self.assertGreaterEqual(parts[p][2], lod0_end)


if __name__ == "__main__":
    unittest.main()

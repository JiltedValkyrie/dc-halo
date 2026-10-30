"""Baked chunk visibility (src/chunkvis.h, tools/assets/export_chunk_vis.py; PERF_NOTES 2026-10-30 "a50 outdoors visibility").

  - the runtime reader: parse / damage / lookup (tests/chunkvis_test.c);
  - the bake on a synthetic outdoor scene: a wall hides a chunk, and NO culled chunk is visible from independent random eyes inside its cell (the lead's soundness test);
  - level.c wiring pins (campaign gameplay only, never a cutscene, no data = draw everything, the VERBOSE toggle)."""
import os
import random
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
import export_chunk_vis as ev  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


def build(exe_name, sources):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    tmp = tempfile.mkdtemp()
    exe = Path(tmp) / exe_name
    subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), *[str(ROOT / s) for s in sources], "-lm", "-o", str(exe)], check=True)
    return tmp, exe


def run(exe, lines, *args):
    out = subprocess.run([str(exe), *map(str, args)], input="\n".join(lines) + "\n", capture_output=True, text=True, check=True).stdout
    return out.strip().splitlines()


class RuntimeReader(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp, cls.exe = build("chunkvis_test.exe", ["tests/chunkvis_test.c", "src/chunkvis.c"])

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def blob(self, nchunks=40):
        # 2 x 2 columns of 3 wu from (10, 20); column 0 has two cells (bands 0..4 and 8..12), column 3 one; chunk i drawn in cell k when (i + k) % 3 != 0
        cells = [(0, 0.0, 4.0), (0, 8.0, 12.0), (3, 1.0, 5.0)]
        rows = [[(i + k) % 3 != 0 for i in range(nchunks)] for k in range(3)]
        return ev.pack_vis(nchunks, 3.0, 10.0, 20.0, 2, 2, cells, rows)

    def write(self, name, data):
        p = Path(self.tmp) / name
        p.write_bytes(data)
        return p

    def test_load_and_lookup(self):
        p = self.write("a.vis", self.blob())
        out = run(self.exe, ["E 11 21 2", "E 11 21 10", "E 11 21 6", "E 14 24 3", "E 9.9 21 2", "E 16.1 21 2", "E 11 20.5 -1"], p, 40)
        self.assertEqual(out[0], "load 0 3 2 2")
        self.assertEqual(out[1:], ["cell 0", "cell 1", "none", "cell 2", "none", "none", "none"])   # between the bands, outside the grid, below the band: no cell

    def test_bits(self):
        p = self.write("b.vis", self.blob())
        lines = [f"D 11 21 2 {i}" for i in range(40)] + ["D 11 21 10 5", "D 14 24 3 4", "D 0 0 0 1"]
        out = run(self.exe, lines, p, 40)
        self.assertEqual(out[1:41], ["1" if i % 3 != 0 else "0" for i in range(40)])
        self.assertEqual(out[41], "1" if (5 + 1) % 3 != 0 else "0")
        self.assertEqual(out[42], "1" if (4 + 2) % 3 != 0 else "0")
        self.assertEqual(out[43], "none")

    def test_damage_and_mismatch_draw_everything(self):
        good = self.blob()
        cases = {"magic": b"XXXX" + good[4:], "version": good[:4] + struct.pack("<I", 9) + good[8:], "short": good[:-4], "long": good + b"\0\0\0\0", "empty": b""}
        for name, data in cases.items():
            self.assertTrue(run(self.exe, [], self.write(f"{name}.vis", data), 40)[0].startswith("load -"), name)
        self.assertTrue(run(self.exe, [], self.write("c.vis", good), 41)[0].startswith("load -"))   # built for another chunk count
        bad_band = bytearray(good)
        o = 40 + (2 * 2 + 1) * 4   # the first band: z_lo >= z_hi
        bad_band[o:o + 8] = struct.pack("<2f", 5.0, 4.0)
        self.assertTrue(run(self.exe, [], self.write("d.vis", bytes(bad_band)), 40)[0].startswith("load -"))
        bad_col = bytearray(good)
        bad_col[40 + 4:40 + 8] = struct.pack("<I", 99)   # a column offset past the cells
        self.assertTrue(run(self.exe, [], self.write("e.vis", bytes(bad_col)), 40)[0].startswith("load -"))
        self.assertTrue(run(self.exe, [], Path(self.tmp) / "missing.vis", 40)[0].startswith("load -"))

    def test_an_empty_table_draws_everything(self):
        empty = ev.HEADER.pack(b"DCVS", 1, 40, 8.0, 0.0, 0.0, 1, 1, 0) + struct.pack("<2I", 0, 0)   # what export_chunk_vis.py writes over a stale table
        out = run(self.exe, ["E 1 1 1"], self.write("f.vis", empty), 40)
        self.assertEqual(out, ["load 0 0 1 1", "none"])


def box(lo, hi):
    """The 12 triangles of an axis aligned box -> (12, 3, 3)."""
    x0, y0, z0 = lo
    x1, y1, z1 = hi
    c = np.array([[x0, y0, z0], [x1, y0, z0], [x1, y1, z0], [x0, y1, z0], [x0, y0, z1], [x1, y0, z1], [x1, y1, z1], [x0, y1, z1]], float)
    f = [(0, 1, 2), (0, 2, 3), (4, 6, 5), (4, 7, 6), (0, 5, 1), (0, 4, 5), (1, 6, 2), (1, 5, 6), (2, 7, 3), (2, 6, 7), (3, 4, 0), (3, 7, 4)]
    return c[np.array(f)]


def quad(x0, y0, x1, y1, z):
    return np.array([[[x0, y0, z], [x1, y0, z], [x1, y1, z]], [[x0, y0, z], [x1, y1, z], [x0, y1, z]]], float)


def synthetic():
    """A 36 x 18 wu ground in 4 chunks (x -18..-6, -6..0, 0..6 (right of the wall), 6..18), a 12 high wall at x = 0 spanning y -9..9, a platform chunk behind the wall and a
    chunk in the open. A chunk tuple is (cluster, material, first_index, index_count, first_vertex, vertex_count, lo[3], hi[3])."""
    parts = [("ground L", quad(-18, -9, -6, 9, 0.0)), ("ground ML", quad(-6, -9, -0.25, 9, 0.0)), ("ground MR", quad(0.25, -9, 6, 9, 0.0)), ("ground R", quad(6, -9, 18, 9, 0.0)),
             ("wall", box((-0.25, -9, 0.0), (0.25, 9, 12.0))), ("platform behind", box((9, -2, 0.0), (11, 2, 0.6))), ("crate in the open", box((-12, -2, 0.0), (-10, 2, 0.6)))]
    chs, tris, opaque = [], [], []
    for name, t in parts:
        chs.append((0, 0, 0, 0, 0, 0, *t.reshape(-1, 3).min(0), *t.reshape(-1, 3).max(0)))
        tris.append(t)
        opaque.append(True)
    return {"chunks": chs, "tris": tris, "opaque": opaque, "outdoor": 40}, [p[0] for p in parts]


def sees(T, bvh, k, eye, point):
    d = point - eye
    L = float(np.linalg.norm(d))
    if L < 0.3:
        return True
    t, _ = k["trace"](np.asarray(eye, float), d / L, L - (0.15 + 0.002 * L), True, *bvh, T)
    return t < 0.0


class Bake(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        try:
            import numba  # noqa: F401
        except ImportError:
            raise unittest.SkipTest("numba (the build Python) is not available")
        cls.bsp, cls.names = synthetic()
        cls.blob, cls.info = ev.bake_bsp(cls.bsp)

    def read(self):
        d = self.blob
        _, ver, nch, cell, ox, oy, nx, ny, ncell = struct.unpack_from("<4sIIfffIII", d, 0)
        p = 40
        col = np.frombuffer(d, "<u4", nx * ny + 1, p)
        p += (nx * ny + 1) * 4
        band = np.frombuffer(d, "<f4", ncell * 2, p).reshape(-1, 2)
        p += ncell * 8
        words = (nch + 31) // 32
        bits = np.frombuffer(d, "<u4", ncell * words, p).reshape(ncell, words)
        drawn = np.array([[(bits[c, i >> 5] >> (i & 31)) & 1 for i in range(nch)] for c in range(ncell)], bool)
        return nch, cell, ox, oy, nx, ny, col, band, drawn

    def cell_x(self, col, nx, ox, cell, ci):
        c = int(np.searchsorted(col, ci, side="right") - 1)
        return ox + (c % nx) * cell

    def test_a_blob_is_made_and_the_wall_hides_the_platform(self):
        self.assertIsNotNone(self.blob, self.info)
        nch, cell, ox, oy, nx, ny, col, band, drawn = self.read()
        self.assertEqual(nch, 7)
        platform, crate, wall = self.names.index("platform behind"), self.names.index("crate in the open"), self.names.index("wall")
        left = [c for c in range(len(drawn)) if self.cell_x(col, nx, ox, cell, c) + cell < -4.0]
        right = [c for c in range(len(drawn)) if self.cell_x(col, nx, ox, cell, c) > 3.0]
        self.assertTrue(left and right)
        self.assertTrue(all(not drawn[c][platform] for c in left), "the platform behind the 12 wu wall is culled for the cells left of it")
        self.assertTrue(all(drawn[c][platform] for c in right), "and drawn for the cells right of the wall")
        self.assertTrue(all(drawn[c][wall] for c in left), "the wall itself is seen")
        self.assertTrue(any(drawn[c][crate] for c in left))
        self.assertGreater(self.info["culled_share"], 0.05)

    def test_no_culled_chunk_is_visible_from_independent_eyes_inside_its_cell(self):
        """The soundness test: random eyes (not the baked samples) inside each cell, every surface point of every culled chunk, all behind the opaque triangles."""
        nch, cell, ox, oy, nx, ny, col, band, drawn = self.read()
        occ = np.concatenate([t for t in self.bsp["tris"]])
        bvh = ev.build_bvh(occ)
        k = ev._kernels()
        rng = random.Random(11)
        colof = np.zeros(len(drawn), int)
        for c in range(nx * ny):
            colof[col[c]:col[c + 1]] = c
        checked = 0
        for ci in range(len(drawn)):
            ix, iy = colof[ci] % nx, colof[ci] // nx
            culled = [i for i in range(nch) if not drawn[ci][i]]
            if not culled:
                continue
            for _ in range(10):
                eye = np.array([ox + (ix + rng.random()) * cell, oy + (iy + rng.random()) * cell, 0.0])
                eye[2] = rng.uniform(max(band[ci][0], 0.5), min(band[ci][1], 4.0))
                t, _ = k["trace"](eye, np.array([0.0, 0.0, 1.0]), 0.5, True, *bvh, occ)
                if t >= 0.0:   # inside a solid (never happens on this ground, but the test must not assume it)
                    continue
                for i in culled:
                    tr = self.bsp["tris"][i]
                    for q in np.concatenate([tr.reshape(-1, 3), tr.mean(1)]):
                        self.assertFalse(sees(occ, bvh, k, eye, q), f"chunk {self.names[i]} culled in cell {ci} but visible from {eye} to {q}")
                checked += 1
        self.assertGreater(checked, 50)

    def test_a_tiny_or_indoor_bsp_gets_no_file(self):
        small = dict(self.bsp, outdoor=3)
        self.assertIsNone(ev.bake_bsp(small)[0])
        self.assertIn("outdoor chunks", ev.bake_bsp(small)[1])

    def test_only_the_measured_outdoor_bsps_are_baked(self):
        self.assertEqual(ev.OUTDOOR_BSPS, ("a50_exterior", "d20_exterior", "d40g", "a30_b", "b40_b", "c40_c"))
        self.assertFalse([n for n in ev.OUTDOOR_BSPS if n.startswith("a10") or "hangar" in n])   # a10 stays as it was; interiors gain 3 %

    def test_a_huge_plan_gets_no_file(self):
        big = dict(self.bsp)
        big["chunks"] = list(big["chunks"])
        c = list(big["chunks"][0])
        c[6], c[7], c[9], c[10] = -5000.0, -5000.0, 5000.0, 5000.0   # a 10 km square: the grid would need a cell over MAX_CELL
        big["chunks"][0] = tuple(c)
        blob, why = ev.bake_bsp(big)
        self.assertIsNone(blob)
        self.assertIn("cell over", why)


class Wiring(unittest.TestCase):
    def test_level_uses_it_only_in_campaign_gameplay(self):
        self.assertIn("chunk_vis_cell = (chunk_vis.bits && campaign_mode && walk_mode && !cinema_mode && !firefight_mode && !(dbg_bits & MENU_DBG_VIS_OFF))", LEVEL)
        self.assertIn("chunkvis_cell(&chunk_vis, cam) : NULL;", LEVEL)
        self.assertIn("if (chunk_vis_cell && !leak && !chunkvis_drawn(chunk_vis_cell, i)) { prof_vis_culled++; continue; }", LEVEL)
        self.assertIn("chunkvis_load(&chunk_vis, path, counts[2])", LEVEL)   # the BSP's own chunk count: a table for another build is rejected
        self.assertIn("chunkvis_free(&chunk_vis);", LEVEL)
        self.assertIn("if (chunk_vis_validated(name) && chunkvis_load(", LEVEL)
        self.assertIn('static const char *const ok[] = { "a50_exterior", "d20_exterior", "d40g", "a30_b", "b40_b" };', LEVEL)   # only the BSPs validated on real data

    def test_the_toggle_is_a_session_only_tools_row(self):
        menu_h = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        settings = (ROOT / "src/settings.c").read_text(encoding="utf-8")
        self.assertIn("MENU_DBG_VIS_OFF = 1024u", menu_h)
        self.assertIn("VROW_TOOL_VIS", menu_h)
        self.assertEqual(settings.count("MENU_DBG_VIS_OFF"), 2)   # excluded from what is saved, like GODMODE and FREEZE AI
        self.assertIn("SHOW HIDDEN WALLS", (ROOT / "src/menu_draw.c").read_text(encoding="utf-8"))

    def test_the_build_knows_the_sidecar(self):
        bm = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        self.assertIn('"chunk-vis": [T + "export_chunk_vis.py", *m]', bm)
        self.assertIn('"chunk-vis": ["tools/assets/export_chunk_vis.py"]', bm)
        self.assertEqual(bm.count('".vis"'), 3)   # the stage lists
        self.assertIn('".vis"', (ROOT / "tools/disc_sort.py").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()

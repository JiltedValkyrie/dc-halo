"""F-BSP-VPACK (#138, her go 2026-11-08; DEPARTURE for RAM): the disc copy of a50_muster / a50_hangar keeps 20 B render vertices (tools/assets/pack_bsp.py),
src/level.c unpacks a chunk at a time (src/bsp_vpack.h). Pinned here: the pack round trip (error bound, no crack: a position shared by two chunks decodes to the
same bits in both, a chunk wider than 64 wu included), the sections after the vertices unchanged, the host C unpack equal to the Python one byte for byte,
the stage hook (a50 interiors only, never a10) and the level.c sites (every vertex read goes through bsp_chunk_src or bsp_argb_at)."""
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
import pack_bsp  # noqa: E402
import convert_bsp  # noqa: E402

A50 = ROOT / "assets_build" / "a50" / "bsp"


def synthetic(texanim=False):
    """A small float DCBS: chunk 0 narrow, chunk 1 120 wu wide (a shifted grid), chunk 2 narrow; 0 and 2 share positions with 1."""
    rng = np.random.default_rng(7)
    parts = [rng.uniform([-3, 2, 0], [4, 9, 3], (40, 3)), rng.uniform([-60, -50, -2], [60, 40, 5], (60, 3)), rng.uniform([10, -5, 1], [18, 2, 4], (30, 3))]
    parts[0][:6] = parts[1][:6] = np.clip(parts[1][:6], [-3, 2, 0], [4, 9, 3])   # shared corners: chunk 0 <-> wide chunk 1
    parts[2][:5] = parts[1][10:15] = np.clip(parts[1][10:15], [10, -5, 1], [18, 2, 4])
    verts, chunks, first = [], b"", 0
    for i, p in enumerate(parts):
        p = p.astype(np.float32)
        v = np.zeros((len(p), 8), np.float32)
        v[:, :3] = p
        v[:, 3:5] = rng.uniform(-6, 9, (len(p), 2))
        n = rng.normal(size=(len(p), 2)); v[:, 5:7] = np.clip(n / np.abs(n).sum(1, keepdims=True), -1, 1)
        v.view(np.uint32)[:, 7] = rng.integers(0, 2**32, len(p), dtype=np.uint64).astype(np.uint32)
        lo, hi = p.min(0), p.max(0)
        chunks += struct.pack("<HHIIII6fI", 0, 0, 0, 3, first, len(p), *lo, *hi, 0)
        verts.append(v); first += len(p)
    V = np.concatenate(verts)
    blobs = {k: b"" for k in convert_bsp.DCBS_ORDER}
    blobs["materials"] = bytes(16); blobs["clusters"] = bytes(32); blobs["chunks"] = chunks
    blobs["vertices"] = V.tobytes(); blobs["indices"] = struct.pack("<4H", 3, 0, 1, 2); blobs["portals"] = b"\x11" * 40
    counts = [1, 1, 3, len(V), 4, 1, 0]
    ta = bytes(convert_bsp.ta.RECORD.size) if texanim else b""
    return bytes(convert_bsp.pack_dcbs(blobs, counts, V[:, :3].min(0), V[:, :3].max(0), 0, (0, 0, 0, 0), texanim=ta)), V


class Pack(unittest.TestCase):
    def check(self, d, V):
        packed, r = pack_bsp.pack(d)
        self.assertEqual(r["seam_breaks"], 0)                     # no crack
        self.assertGreater(r["shared_positions"], 0)
        self.assertLessEqual(r["worst_uv"], 2.0 ** -12)
        dec = pack_bsp.unpack_file(packed)
        err = np.abs(dec[:, :3].astype(np.float64) - V[:, :3])
        self.assertLessEqual(err.max(), 2.0 ** (r["max_shift"] - 11) + 1e-7)
        self.assertTrue((dec.view(np.uint32)[:, 7] == V.view(np.uint32)[:, 7]).all())   # the baked colour as is
        _, counts, offs, _ = pack_bsp.parse(d)
        _, counts2, offs2, _ = pack_bsp.parse(packed)
        self.assertEqual(counts, counts2)
        for k in (0, 1, 2, 4, 5):   # every other section, byte for byte
            size = (offs[k + 1] if k + 1 < 7 and offs[k + 1] else len(d)) - offs[k]
            self.assertEqual(packed[offs2[k]:offs2[k] + min(size, 64)], d[offs[k]:offs[k] + min(size, 64)], k)
        self.assertEqual(struct.unpack_from("<I", packed, 4)[0], 8)
        self.assertEqual(len(d) - len(packed), r["saved"])
        return packed, r

    def test_synthetic_round_trip_and_seams(self):
        d, V = synthetic()
        packed, r = self.check(d, V)
        self.assertEqual(r["wide_chunks"], 1)                    # the 120 wu chunk takes a coarser step...
        self.assertEqual(struct.unpack_from("<II", packed, 128), (0, 0))   # v6 in: no texanim

    def test_texanim_offset_moves(self):
        d, V = synthetic(texanim=True)
        packed, _ = self.check(d, V)
        off, n = struct.unpack_from("<II", packed, 128)
        o0, _ = struct.unpack_from("<II", d, 128)
        self.assertEqual(n, 1)
        self.assertEqual(packed[off:off + convert_bsp.ta.RECORD.size], d[o0:o0 + convert_bsp.ta.RECORD.size])

    def test_real_a50_interiors(self):
        for name, saved, worst in (("a50_muster", 1_100_000, 0.0005), ("a50_hangar", 930_000, 0.002)):
            p = A50 / f"{name}.dcb"
            if not p.exists():
                self.skipTest("no built a50 BSPs")
            d = p.read_bytes()
            packed, r = pack_bsp.pack(d)
            print(f"  {name}: {r['bytes_before']:,} -> {r['bytes_after']:,} B, worst {r['worst_xyz_wu']:.6f} wu, {r['shared_positions']:,} shared, {r['seam_breaks']} seam breaks")
            self.assertEqual(r["seam_breaks"], 0)
            self.assertGreaterEqual(r["saved"], saved)
            self.assertLessEqual(r["worst_xyz_wu"], worst)


def find_cc():
    cc = os.environ.get("CC")
    if cc and shutil.which(cc):
        return shutil.which(cc)
    p = Path("C:/msys64/mingw64/bin/gcc.exe")
    return str(p) if p.exists() else shutil.which("gcc")


class HostUnpack(unittest.TestCase):
    def test_c_unpack_equals_python(self):
        cc = find_cc()
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as work:
            exe = Path(work) / "bsp_vpack_test.exe"
            env = dict(os.environ)
            env["PATH"] = os.pathsep.join([str(Path(cc).parent), env.get("PATH", "")])
            build = subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/sh4zam/include", "-Ithird_party/sh4der-core/include", "-Ithird_party/sh4dow-dc/include",
                                    "tests/bsp_vpack_test.c", "-lm", "-o", str(exe)], cwd=ROOT, capture_output=True, text=True, env=env)
            self.assertEqual(build.returncode, 0, build.stderr[-3000:])
            files = [synthetic()[0]]
            if (A50 / "a50_muster.dcb").exists():
                files.append((A50 / "a50_muster.dcb").read_bytes())
            for i, d in enumerate(files):
                packed, _ = pack_bsp.pack(d)
                src, out = Path(work) / f"in{i}.dcb", Path(work) / f"out{i}.bin"
                src.write_bytes(packed)
                run = subprocess.run([str(exe), str(src), str(out)], capture_output=True, text=True, timeout=600, env=env)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertEqual(out.read_bytes(), pack_bsp.unpack_file(packed).tobytes(), i)   # bit for bit


class Wiring(unittest.TestCase):
    def test_stage_and_reader(self):
        self.assertEqual(pack_bsp.PACKED_BSPS, {"a50_muster", "a50_hangar"})   # her go: the two interiors; a10 never (F78 / F82)
        bm = (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8")
        self.assertIn('if f.suffix == ".dcb" and f.stem in pack_bsp.PACKED_BSPS:', bm)
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        self.assertIn("*(uint32_t *)(bsp + 4) > BSP_VPACK_VERSION", level)
        self.assertIn("const bsp_vertex *src = bsp_chunk_src(c);", level)
        self.assertEqual(len(re.findall(r"(?<![\w])vertices\[", level)), 3)   # bsp_chunk_src, bsp_argb_at, bsp_vertex_get (a float BSP's own): no other site reads the array
        self.assertIn("vunpack_chunk = NULL;   /* the packed colours changed under the unpacked chunk */", level)
        # movca (shz_dcache_alloc_line) allocates a 32 B line unfetched: only on a 32 B aligned output, and every one-vertex temp is aligned
        self.assertEqual(len(re.findall(r"bsp_vertex tmp\b", level)), len(re.findall(r"bsp_vertex tmp __attribute__\(\(aligned\(32\)\)\)", level)))
        self.assertEqual(level.count("bsp_vertex_get("), 6)   # the definition + ng_draw_shell + camdiag + the ocean shore field (3 calls on one line, 60e81d41: its t0-t2 are not aligned(32), bsp_unpack takes the plain form there)
        vp = (ROOT / "src" / "bsp_vpack.h").read_text(encoding="utf-8")
        self.assertIn("const int alloc = !((uintptr_t)o & 31u);", vp)
        self.assertIn("if (alloc) shz_dcache_alloc_line(o);", vp)
        self.assertEqual(vp.count("shz_dcache_alloc_line("), 1)


class DceUnpack(unittest.TestCase):
    """bsp_unpack runs SH4ZAM-DCE's shz_dce_vertex20_unpack (lord-sh4zam; bit-identical to the plain loop; MOVCA on a 32 aligned output): the host test above runs the routine's software form against the Python
    reference over both packed a50 interiors; these pins keep the wiring and the alignment proof (the input is read by 32 bit words: level.c refuses a packed file whose vertex section is not on a multiple of 4)."""

    def test_wiring_and_the_loader_alignment_proof(self):
        vp = (ROOT / "src" / "bsp_vpack.h").read_text(encoding="utf-8")
        self.assertIn("#define BSP_UNPACK_DCE 1", vp)   # BSP_UNPACK_DCE 0 = the plain loop (rollback)
        self.assertIn("shz_dce_vertex20_unpack((shz_dce_vertex32_t *)o, (const shz_dce_vertex20_t *)s, n, &grid);", vp)
        self.assertIn("_Static_assert(sizeof(bsp_vpack_t) == sizeof(shz_dce_vertex20_t) && sizeof(bsp_vertex) == sizeof(shz_dce_vertex32_t)", vp)
        self.assertIn("(uint32_t)sx, 1.0f / 1024.0f, bsp_vpack_pow2(-(int)r->eu), r->u0, bsp_vpack_pow2(-(int)r->ev), r->v0, 1.0f / 32767.0f", vp)   # the grid in the routine's field order
        level = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        self.assertIn("((uintptr_t)(bsp + offsets[3]) & 3) ||", level)   # alignment: the packed vertex section is on a multiple of 4, else LOAD FAILED
        self.assertIn("} SHZ_ALIASING shz_dce_vertex32_t;", (ROOT / "third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_vertex.h").read_text(encoding="utf-8"))   # the output may be read back through bsp_vertex at -O2 strict aliasing


if __name__ == "__main__":
    unittest.main()

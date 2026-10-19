"""Chief visor reflection (tools/assets/env_reflect.py, convert_bitmaps / convert_models hooks, src/env_reflect.h, src/level.c env pass).

Synthetic fixtures for everything but the last class, which reads the real a10 tags (read only, skipped without the game data).  Behaviour per
OpenCE rasterizer_xbox_models.c (reflection constants :1748-1800, pixel shader set_environment_shader_pixel_shader) and vertex program 9
(rasterizer_xbox_vertex_shaders_data.inc table offset 0x0918, decoded with port/linux/src/nv2a_vsh.c); the cube map memory layout and the
port's raw oT3 lookup are xbox_textures.c:760-766 and nv2a_psh.c:391."""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tests"))
import convert_models as cm  # noqa: E402
import env_reflect as er  # noqa: E402
from test_model_detail import bitmap, soso, convert  # noqa: E402

NONE = 0xFFFFFFFF


def face_direction(face, s, t):
    """Independent inverse of the cube table (OpenGL 4.6 table 8.19): a direction on the cube surface for face texel coordinates s, t in 0..1."""
    a, b = 2 * s - 1, 2 * t - 1
    return {0: (1, -b, -a), 1: (-1, -b, a), 2: (a, 1, b), 3: (a, -1, -b), 4: (a, -b, 1), 5: (-a, -b, -1)}[face]


def analytic_cube(n=32, fn=None):
    """6 faces (6, n, n, 3) of a smooth environment fn(direction unit vectors) -> rgb 0..1 (continuous across every edge by construction)."""
    fn = fn or (lambda d: 0.5 + 0.4 * np.stack([d[:, 0], d[:, 1] * 0.5 + d[:, 2] * 0.5, d[:, 2] - 0.3 * d[:, 0]], -1))
    faces = np.zeros((6, n, n, 3), np.float32)
    ij = (np.arange(n) + 0.5) / n
    for f in range(6):
        d = np.array([[face_direction(f, s, t) for s in ij] for t in ij], np.float64).reshape(-1, 3)
        d /= np.linalg.norm(d, axis=1)[:, None]
        faces[f] = fn(d).reshape(n, n, 3)
    return faces


def visor_soso(path="characters\\cyborg\\shaders\\visor", cube=222, multipurpose=None, index=3):
    base = soso(None, index=index)
    base.path = path
    node = base.tag.node
    node.update({"reflection cube map": SimpleNamespace(tag=SimpleNamespace(index=cube) if cube else None),
                 "multipurpose map": SimpleNamespace(tag=multipurpose) if multipurpose else None,
                 "perpendicular tint color": (1.0, 1.0, 1.0), "perpendicular brightness": 1.0,
                 "parallel tint color": (0.447059, 0.439216, 0.560784), "parallel brightness": 1.0,
                 "reflection falloff distance": 0.0, "reflection cutoff distance": 0.0})
    return base


class CubeOracleTests(unittest.TestCase):
    def test_face_table_matches_its_inverse(self):
        rng = np.random.default_rng(1)
        for f in range(6):
            for s, t in rng.random((50, 2)) * 0.98 + 0.01:
                d = np.array([face_direction(f, s, t)], np.float64)
                face, ss, tt = er.face_select(d * 3.7)   # the length does not matter
                self.assertEqual(face[0], f)
                self.assertAlmostEqual(ss[0], s, places=9)
                self.assertAlmostEqual(tt[0], t, places=9)
        axes = np.array([[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1]], np.float64)
        face, s, t = er.face_select(axes)
        self.assertEqual(face.tolist(), [0, 1, 2, 3, 4, 5])   # D3DCUBEMAP_FACE_POSITIVE_X .. NEGATIVE_Z
        np.testing.assert_allclose(s, 0.5)
        np.testing.assert_allclose(t, 0.5)

    def test_face_stride_is_native_xbox_layout(self):
        # 64x64 DXT1 with 6 more mips: 2048 + 512 + 128 + 32 + 8 + 8 + 8 = 2744, padded to 128 -> 2816 (xgpu_texture_face_size); 6 faces = 16896
        self.assertEqual(er.face_stride(64, 6), 2816)
        self.assertEqual(6 * er.face_stride(64, 6), 16896)
        self.assertEqual(er.face_stride(8, 0), 128)
        with self.assertRaises(er.EnvError):
            er.face_stride(64, 6, "a8r8g8b8")

    def test_seam_error_tells_the_convention(self):
        faces = analytic_cube(32)
        good, _ = er.seam_error(faces)
        self.assertLess(good, 0.01)
        for name, fn in (("halo bitmap order", er.variant_lookup(order=(0, 2, 1, 3, 4, 5))), ("t flipped", er.variant_lookup(flip_t=True)),
                         ("s flipped", er.variant_lookup(flip_s=True)), ("transposed", er.variant_lookup(swap=True))):
            with self.subTest(name):
                self.assertGreater(er.seam_error(faces, fn)[0], 4 * good + 0.02)

    def test_sphere_map_round_trip(self):
        rng = np.random.default_rng(2)
        d = rng.normal(size=(5000, 3))
        d /= np.linalg.norm(d, axis=1)[:, None]
        d = d[d[:, 2] > -0.995]
        uv = er.sphere_uv(d * 2.3)   # any length
        np.testing.assert_allclose(er.sphere_dir(uv), d, atol=1e-6)
        centre = er.sphere_uv(np.array([[0.0, 0.0, 1.0]]))
        np.testing.assert_allclose(centre, [[0.5, 0.5]])
        self.assertTrue(((uv >= 0) & (uv <= 1)).all())
        rim = er.sphere_uv(np.array([[1e-3, 0.0, -1.0]]))   # near the pole: on the rim of the unit circle
        self.assertAlmostEqual(float(np.hypot(*(rim[0] - 0.5))), 0.5, places=2)

    def test_bake_error_on_a_smooth_environment(self):
        faces = analytic_cube(32)
        tex = er.bake_sphere(faces, 128)
        self.assertEqual(tex.shape, (128, 128, 3))
        rng = np.random.default_rng(3)
        d = rng.normal(size=(4000, 3))
        d /= np.linalg.norm(d, axis=1)[:, None]
        ref = er.cube_sample(faces, d) * 255
        got = er.sphere_sample(tex, er.sphere_uv(d)) * 255
        err = np.abs(got - ref).max(1)
        self.assertLess(np.sqrt((err ** 2).mean()), 2.0)
        self.assertLess(err.max(), 12.0)

    def test_vertex_program_9(self):
        perp, para = np.array([1, 1, 1, 0.5]), np.array([0.4, 0.4, 0.5, 0.25])
        world = np.hstack([np.eye(3), np.zeros((3, 1))])
        rng = np.random.default_rng(4)
        pos = rng.normal(size=(200, 3))
        nrm = rng.normal(size=(200, 3))
        nrm /= np.linalg.norm(nrm, axis=1)[:, None]
        camera = np.array([2.0, -1.0, 3.0])
        t3, d1, cos = er.vertex_program_9(pos, nrm, world, camera, 1.0, perp, para)
        e = camera - pos
        np.testing.assert_allclose(np.linalg.norm(t3, axis=1), np.linalg.norm(e, axis=1), rtol=1e-9)   # |R| = |E| for a unit normal
        # the reflection law: R makes the same angle with N as E, in the plane of both
        np.testing.assert_allclose((t3 * nrm).sum(1), (e * nrm).sum(1), atol=1e-9)
        np.testing.assert_allclose(cos, (e * nrm).sum(1) / np.linalg.norm(e, axis=1), atol=1e-9)
        face_on = er.vertex_program_9(np.zeros((1, 3)), np.array([[0, 0, 1.0]]), world, np.array([0, 0, 2.0]), 1.0, perp, para)
        np.testing.assert_allclose(face_on[1][0], perp)   # facing the camera -> perpendicular
        graze = er.vertex_program_9(np.zeros((1, 3)), np.array([[1.0, 0, 0]]), world, np.array([0, 0, 2.0]), 1.0, perp, para)
        np.testing.assert_allclose(graze[1][0], para)     # grazing -> parallel
        self.assertTrue(((d1 >= 0) & (d1 <= 1)).all())    # xD1 is clamped

    def test_reflection_vectors_multiply_like_opence(self):
        s = visor_soso().tag.node
        perp, para = er.reflection_vectors(s, fraction=0.5, light=(0.5, 0.5, 1.0, 0.25))
        # rasterizer_xbox_models.c:1748-1761: rgb = tint x lighting rgb, alpha = fraction x brightness x lighting alpha
        np.testing.assert_allclose(perp, [0.5, 1.0, 0.25, 0.25])
        np.testing.assert_allclose(para, [0.447059 * 0.5, 0.439216, 0.560784 * 0.25, 0.25], rtol=1e-6)


class CompiledMathTests(unittest.TestCase):
    def build(self, tmp):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        exe = Path(tmp) / "env_reflect_test.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                        str(ROOT / "tests/env_reflect_test.c"), "-lm", "-o", str(exe)], check=True)
        return exe

    def test_self_checks(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = subprocess.run([str(self.build(tmp))], capture_output=True, text=True, check=True).stdout
        self.assertIn("env_reflect_test: ok", out)
        self.assertNotIn("FAIL", out)

    def test_matches_the_numpy_oracle(self):
        rng = np.random.default_rng(5)
        rows, expect, pole = [], [], []
        for _ in range(3000):
            n = rng.normal(size=3)
            n /= np.linalg.norm(n)
            e = rng.normal(size=3) * rng.uniform(0.3, 6.0)
            q, _ = np.linalg.qr(rng.normal(size=(3, 3)))   # a rotation (or reflection) as the view's axes
            axes = q.T   # row k = where the space's axis k points in the world
            mask = int(rng.integers(0, 256))
            perp_t, para_t = rng.uniform(0.2, 1.2, 3), rng.uniform(0.1, 1.0, 3)
            pb, qb, frac = rng.uniform(0.3, 2.0), rng.uniform(0.1, 1.5), rng.uniform(0.0, 1.0)
            la, lr, ms = rng.uniform(0.2, 1.0), rng.uniform(0.4, 1.0), rng.uniform(0.5, 1.5)
            rows.append(list(n) + list(e) + list(axes.reshape(-1)) + [mask] + list(perp_t) + [pb] + list(para_t) + [qb, frac, la, lr, ms])
            # oracle: the same vertex in the world (n, e rotated by the axes), vertex program 9, sphere uv, colour
            nw, ew = axes.T @ n, axes.T @ e
            perp = np.array([*(perp_t * lr), frac * pb * la])
            para = np.array([*(para_t * lr), frac * qb * la])
            t3, d1, _ = er.vertex_program_9(np.zeros((1, 3)), nw[None], np.hstack([np.eye(3), np.zeros((3, 1))]), ew, 1.0, perp, para)
            uv = er.sphere_uv(t3)[0]
            pole.append(bool(t3[0, 2] < -0.9995 * np.linalg.norm(t3[0])))
            col = d1[0, :3] * (d1[0, 3] * mask / 255.0 * ms) * er.pole_fade(t3)[0]   # + the port's -Z cap fade
            expect.append([uv[0], uv[1], *col])
        with tempfile.TemporaryDirectory() as tmp:
            exe = self.build(tmp)
            data = Path(tmp) / "rows.txt"
            data.write_text("\n".join(" ".join(f"{v:.9g}" for v in r) for r in rows) + "\n")
            out = subprocess.run([str(exe), str(data)], capture_output=True, text=True, check=True).stdout
        got = np.array([[float(x) for x in line.split()] for line in out.splitlines()])
        expect = np.array(expect)
        self.assertEqual(got.shape, expect.shape)
        err = np.abs(got - expect)
        self.assertLess(err[:, 2:].max(), 2e-4)   # colour: float32 against float64
        # the uv is ill conditioned only next to the -Z pole (|d| -> 0 under the square root): there the two may differ, nowhere else
        cap = np.array(pole)
        self.assertLess(cap.mean(), 0.01)
        self.assertLess(err[~cap, :2].max(), 5e-4)


def env_blob(version, rows, env_off=None, count=None, size=None):
    """A DCMD header (80 B + the 16 zero bytes) with only what load_model_env reads; the table at env_off (default 96)."""
    off = 96 if env_off is None else env_off
    head = bytearray(b"DCMD" + struct.pack("<8H", 0, 0, 0, 0, len(rows), 0, 0, version) + bytes(96 - 20))
    if rows:
        struct.pack_into("<II", head, 80, off, len(rows) if count is None else count)
    data = bytes(head) + bytes(max(0, off - 96)) + b"".join(er.ENV_ENTRY.pack(*r) for r in rows)
    return data if size is None else data[:size]


def env_row(tag=1000, flags=1, mapping=1, mask_scale=1.0):
    return (tag, flags, mapping, 1.0, 1.0, 1.0, 1.0, 0.447, 0.439, 0.561, 1.0, 0.0, 0.0, mask_scale, 0)


class RecordTests(unittest.TestCase):
    def test_record_layout(self):
        self.assertEqual(er.ENV_ENTRY.size, 56)
        row = er.env_entry(visor_soso().tag.node, SimpleNamespace(index=222))
        self.assertEqual(row[:3], (222, er.ENV_ELIGIBLE, er.ENV_MAPPING_SPHERE_NEG_Z))
        self.assertAlmostEqual(row[7], 0.447059, places=5)
        self.assertEqual(row[13], 1.0)

    def test_converter_writes_the_table_and_vertex_masks(self):
        shaders = [soso(bitmap(5), index=1), visor_soso(index=2)]
        blob, stats, _ = convert(shaders)
        self.assertEqual(struct.unpack_from("<H", blob, 18)[0], 2)   # the version stays 2: old readers keep working
        detail_off, detail_count = struct.unpack_from("<II", blob, 72)
        env_off, env_count = struct.unpack_from("<II", blob, 80)
        self.assertEqual((detail_count, env_count), (2, 2))
        self.assertEqual(env_off % 32, 0)
        self.assertGreaterEqual(env_off, detail_off + cm.DETAIL_ENTRY.size * detail_count)
        self.assertEqual(len(blob), env_off + er.ENV_ENTRY.size * env_count)
        rows = [er.ENV_ENTRY.unpack_from(blob, env_off + er.ENV_ENTRY.size * i) for i in range(env_count)]
        self.assertEqual(rows[0], er.ENV_EMPTY)
        self.assertEqual(rows[1][:3], (222, 1, 1))
        self.assertEqual(stats["env"], [{"shader": shaders[1].path, "cube": 222}])
        # vertices of the eligible shader's part carry the mask in the pad byte (no multipurpose map in the fixture: 255); the other part keeps 0
        offs = struct.unpack_from("<9I", blob, 36)
        nverts = struct.unpack_from("<I", blob, 20)[0]
        vertices = np.frombuffer(blob, dtype=cm.VOUT, count=nverts, offset=offs[7])
        parts = [struct.unpack_from("<hHIIII", blob, offs[6] + 40 * k) for k in range(2)]
        pads = {sh: set(vertices["pad"][fv:fv + nv].tolist()) for sh, _, fv, nv, _, _ in parts}
        self.assertEqual(pads, {0: {0}, 1: {255}})

    def test_models_without_a_reflection_stay_byte_compatible(self):
        blob, stats, _ = convert([soso(bitmap(5), index=1), soso(None, index=2)])
        self.assertEqual(blob[80:96], bytes(16))   # the old header padding
        detail_off, detail_count = struct.unpack_from("<II", blob, 72)
        self.assertEqual(len(blob), detail_off + cm.DETAIL_ENTRY.size * detail_count)   # no table appended
        self.assertEqual(stats["env"], [])

    def test_only_the_listed_shaders_and_opaque_ones_qualify(self):
        other = visor_soso(path="characters\\cyborg\\shaders\\armor", index=3)
        self.assertIsNone(er.shader_env_source(other))
        self.assertIsNone(er.shader_env_source(visor_soso(cube=0)))
        self.assertIsNone(er.shader_env_source(None))
        blob, stats, _ = convert([visor_soso(index=2)], kind=1)   # a blended visor is not drawn in the opaque pass: no pass
        self.assertEqual(struct.unpack_from("<II", blob, 80), (0, 0))


class LevelTests(unittest.TestCase):
    def level(self):
        return (ROOT / "src/level.c").read_text(encoding="utf8")

    def body(self, text, signature):
        start = text.index(signature)
        depth, i = 0, text.index("{", start)
        while True:
            depth += {"{": 1, "}": -1}.get(text[i], 0)
            i += 1
            if depth == 0:
                return text[start:i]

    def test_loader_parses_and_refuses(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        src = self.level()
        parts = [re.search(r"^typedef struct \{ int tex; float perp_tint\[3\].*?\} model_env_t;", src, re.M | re.S).group(),
                 re.search(r"^static model_env_t \*load_model_env\(.*?^\}", src, re.M | re.S).group()]
        good = env_row(1005)
        cases = {   # name: (blob, shader kinds, base textures)
            "old": (env_blob(2, []), [0, 0], [1, 1]),
            "v1": (env_blob(1, [good, good]), [0, 0], [1, 1]),
            "ok": (env_blob(2, [env_row(1005), env_row(NONE, flags=0)]), [0, 0], [3, 3]),
            "blended": (env_blob(2, [good, good]), [1, 0], [3, 3]),
            "nobase": (env_blob(2, [good, good]), [0, 0], [-1, 3]),
            "unflagged": (env_blob(2, [env_row(1005, flags=0), env_row(1006, flags=0)]), [0, 0], [3, 3]),
            "mapping": (env_blob(2, [env_row(1005, mapping=7), env_row(1006, mapping=0)]), [0, 0], [3, 3]),
            "missing": (env_blob(2, [env_row(5), env_row(6)]), [0, 0], [3, 3]),
            "count": (env_blob(2, [good, good], count=1), [0, 0], [3, 3]),
            "short": (env_blob(2, [good, good], size=96 + 56 + 20), [0, 0], [3, 3]),
            "low": (env_blob(2, [good, good], env_off=40), [0, 0], [3, 3]),
            "unaligned": (env_blob(2, [good, good], env_off=98), [0, 0], [3, 3]),
            "scale": (env_blob(2, [env_row(1005, mask_scale=99.0), env_row(1006, mask_scale=-1.0)]), [0, 0], [3, 3]),
            "stale": (env_blob(2, [env_row(1007), env_row(1005)]), [0, 0], [3, 3]),      # entry 7 is an old pak's 64 px cube face
            "wrongfmt": (env_blob(2, [env_row(1008), env_row(1009)]), [0, 0], [3, 3]),   # VQ, mipped
            "wrongfmt2": (env_blob(2, [env_row(1010), env_row(1011)]), [0, 0], [3, 3]),  # ARGB1555, a rectangle
        }
        c = ["#include <stdint.h>", "#include <stdio.h>", "#include <stdlib.h>", "#include <string.h>",
             "#define ENV_ENTRY_BYTES 56", "#define ENV_FLAG_ELIGIBLE 1", "#define ENV_MAPPING_SPHERE_NEG_Z 1",
             "#define ENV_SPHERE_SIDE 128", "#define ENV_SPHERE_FMT_565 1", "#define ENV_SPHERE_BAD_FLAGS 6",
             "typedef struct { uint16_t side, height; uint8_t fmt, flags; } pak_texture;",
             # entries 5, 6: the baked sphere map (128, RGB565, twiddled); 7 an old pak's 64 px cube face; 8 VQ; 9 mipped; 10 ARGB1555; 11 a rectangle
             "static pak_texture entries[16] = { [5] = {128, 0, 1, 1}, [6] = {128, 0, 1, 1}, [7] = {64, 0, 1, 1}, [8] = {128, 0, 1, 3}, [9] = {128, 0, 1, 5}, [10] = {128, 0, 0, 1}, [11] = {128, 64, 1, 1} };",
             "static int find_entry(uint32_t tag, int data_index) { return data_index == 0 && tag >= 1000 ? (int)(tag - 1000) : -1; }"]
        c += parts
        main = ["int main(void) {"]
        for name, (data, kinds, base) in cases.items():
            c.append(f"static const uint8_t blob_{name}[] = {{{','.join(str(b) for b in data)}}};")
            c.append(f"static const uint8_t kind_{name}[] = {{{','.join(str(k) for k in kinds)}}};")
            c.append(f"static const int base_{name}[] = {{{','.join(str(b) for b in base)}}};")
            version = struct.unpack_from("<H", data, 18)[0]
            main.append(f"  {{ model_env_t *e = load_model_env(blob_{name}, sizeof(blob_{name}), {version}, {len(kinds)}, kind_{name}, base_{name});")
            main.append(f'    printf("{name}");')
            main.append(f'    for (unsigned i = 0; e && i < {len(kinds)}; i++) printf(" %d:%g:%g:%g", e[i].tex, e[i].perp_tint[0], e[i].para_tint[2], e[i].mask_scale);')
            main.append('    printf(e ? "\\n" : " NULL\\n"); free(e); }')
        main.append("  return 0;\n}")
        with tempfile.TemporaryDirectory() as tmp:
            path, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
            path.write_text("\n".join(c + main) + "\n", encoding="utf-8")
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", str(path), "-o", str(exe)], check=True)
            out = dict(line.split(" ", 1) for line in subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.splitlines())
        self.assertEqual(out["old"], "NULL")          # an old pak (zero header words) loads as before
        self.assertEqual(out["v1"], "NULL")
        self.assertEqual(out["ok"].split()[0], "5:1:0.561:1")   # pak entry of tag 1005, perpendicular red tint, parallel blue tint, mask scale
        self.assertEqual(out["ok"].split()[1].split(":")[0], "-1")
        self.assertEqual(out["blended"].split()[0].split(":")[0], "-1")   # kind != 0: the opaque pass does not draw it
        self.assertEqual(out["blended"].split()[1].split(":")[0], "5")
        self.assertEqual(out["nobase"].split()[0].split(":")[0], "-1")    # the opaque pass skipped a part without its base map
        for name in ("unflagged", "mapping", "missing", "count", "short", "low", "unaligned", "scale", "wrongfmt", "wrongfmt2"):
            self.assertEqual(out[name], "NULL", name)
        # a bitmaps.pak older than the models.pak: only the stale entry is refused, the real sphere map beside it still loads
        self.assertEqual([x.split(":")[0] for x in out["stale"].split()], ["-1", "5"])

    def test_draw_wiring(self):
        text = self.level()
        regions = self.body(text, "static void draw_regions(const model_t *m, int lod")
        hook = regions.index("draw_env_part(m, part, (unsigned)shader);")
        self.assertLess(hook, regions.index("(m->kind[shader] != 0) != translucent"))   # before the pass filter (an opaque shader is skipped there)
        self.assertRegex(regions[:hook], r"translucent && m->env && !detail_mode && draw_fade <= 0\.0f")
        self.assertIn("m->kind[shader] == 0", regions[:hook])
        self.assertIn("(cinema_mode || !(part_flags & PART_CINEMATIC_ONLY))", regions[:hook])   # the same part filter as the opaque pass
        env = self.body(text, "static void draw_env_part(")
        self.assertIn("!textures[m->tex[shader]].mem", env)                    # only over a part whose base pass was drawn (resident base map)
        self.assertNotIn("TEXCAP_SCOPE", env)                                  # never decides a texture's cap scope
        self.assertIn("env_header(t, &entries[ev->tex], &header);", env)
        self.assertIn("env_mode = 1;", env)
        self.assertIn("draw_part(m, part, 0, m->cull[shader]);", env)         # use_nrm 0: the flat position loop of the base pass
        self.assertIn("env_reflection_fraction(draw_env_distance, ev->falloff, ev->cutoff)", env)
        header = self.body(text, "static void env_header(")
        for needle in ("PVR_LIST_TR_POLY", "PVR_DEPTHWRITE_DISABLE", "PVR_DEPTHCMP_GEQUAL", "PVR_TXRENV_MODULATE", "PVR_UVCLAMP_UV", "PVR_FOG_DISABLE",
                       "c.blend.src = PVR_BLEND_ONE;", "c.blend.dst = PVR_BLEND_ONE;", "PVR_MIPMAP_DISABLE"):
            self.assertIn(needle, header)
        part = self.body(text, "static __attribute__((noinline)) void draw_part(")
        self.assertLess(part.index("if (env_mode)"), part.index("} else\n    for (uint32_t i = 0; i < vertex_count; i++) {"))
        verts = self.body(text, "static __attribute__((noinline)) void env_vertices(")
        for needle in ("env_vertex(normal, shz_vec3_init(-o[0], -o[1], -o[2]), axes, &env_shade, vb[15])", "shz_xmtrx_transform_vec3", "ENV_Z_BIAS"):
            self.assertIn(needle, verts)
        models = self.body(text, "static void draw_models(int translucent) {")
        self.assertIn("m->has_translucent || m->has_env", models)
        self.assertIn("draw_env_distance = shz_vec3_dot(", models)

    def test_env_vertices_in_world_space(self):
        """level.c's own env_vertices, placement_matrix and the view matrix lines of set_camera, compiled on the host, against the numpy oracle:
        a placed model (rotation, scale, position) seen by a random camera must give the uv and colour of the world space vertex program 9.
        This is the check of the matrix layouts (view_mat rows, node = view x place) that env_reflect_test.c cannot make."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        src = self.level()

        def grab(pattern):
            m = re.search(pattern, src, re.M | re.S)
            self.assertIsNotNone(m, pattern)
            return m.group()

        view_lines = grab(r"    /\* view = rows right, up, forward.*?e\[11\] = shift\.z;")
        pieces = [grab(r"^typedef struct \{\n    anim_mat_t node\[ANIM_MAX_NODES\];.*?\} draw_ctx_t;"),
                  grab(r"^static inline __attribute__\(\(always_inline\)\) uint32_t pack_rgb\(.*?^\}"),
                  grab(r"^static void placement_matrix\(const placement_t \*pl, anim_mat_t \*place\) \{.*?^\}"),
                  grab(r"^static __attribute__\(\(noinline\)\) void env_vertices\(.*?^\}")]
        harness = r"""
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#include "env_reflect.h"
#define XF_STRIDE 8
#define OUT_NEAR 1
#define OUT_GUARD 64
typedef struct { float pos[3], r[9], scale; } placement_t;
typedef struct { unsigned nodes; } model_t;
static shz_mat3x4_t view_mat;
static float *xf, *xf_scr;
static uint8_t *xf_out;
static uint32_t *xf_argb;
static uint8_t draw_alpha = 255;
static env_shade_t env_shade;
""" + "\n".join(pieces[:1]) + "\nstatic draw_ctx_t draw_ctx;\n" + "\n".join(pieces[1:]) + r"""
static void build_view(shz_vec3_t vr, shz_vec3_t vu, shz_vec3_t vf, shz_vec3_t eye) {
""" + view_lines + r"""
}
int main(void) {
    float in[40];
    xf = calloc(8, sizeof(float)); xf_scr = calloc(4, sizeof(float)); xf_out = calloc(1, 1); xf_argb = calloc(1, 4);
    for (;;) {
        int n = 0;
        while (n < 40 && scanf("%f", &in[n]) == 1) n++;
        if (n < 40) break;
        /* vr(3) vu(3) vf(3) eye(3) place.r(9) place.pos(3) scale vertex(3) normal(3) mask  shade: perp rgb brightness para rgb brightness light alpha */
        build_view(shz_vec3_init(in[0], in[1], in[2]), shz_vec3_init(in[3], in[4], in[5]), shz_vec3_init(in[6], in[7], in[8]), shz_vec3_init(in[9], in[10], in[11]));
        placement_t pl; memcpy(pl.r, &in[12], 36); memcpy(pl.pos, &in[21], 12); pl.scale = in[24];
        anim_mat_t place, base;
        placement_matrix(&pl, &place);
        anim_mat_mul(&view_mat, &place, &base);
        draw_ctx.node[0] = base; draw_ctx.skinned = 0;
        shz_xmtrx_load_3x4(&base);
        shz_vec3_t p = shz_xmtrx_transform_point3(shz_vec3_init(in[25], in[26], in[27]));
        xf[0] = p.x; xf[1] = p.y; xf[2] = p.z; xf_out[0] = 0; xf_scr[2] = 1.0f;
        uint8_t vb[24] = {0};
        vb[12] = (uint8_t)(int8_t)in[28]; vb[13] = (uint8_t)(int8_t)in[29]; vb[14] = (uint8_t)(int8_t)in[30]; vb[15] = (uint8_t)in[31];
        const float perp[3] = { in[32], in[33], in[34] }, para[3] = { in[36], in[37], in[38] };
        env_shade_init(&env_shade, perp, in[35], para, in[39], 1.0f, ENV_LIGHT_ALPHA, ENV_LIGHT_RGB, 1.0f);
        model_t m = { 1 };
        env_vertices(&m, vb, 1);
        printf("%.7f %.7f %.7f %.7f %.7f\n", xf[3], xf[4], xf[5], xf[6], xf[7]);
    }
    return 0;
}
"""
        rng = np.random.default_rng(11)
        rows, expect = [], []
        for _ in range(400):
            q, _ = np.linalg.qr(rng.normal(size=(3, 3)))
            if np.linalg.det(q) < 0:
                q[:, 0] *= -1
            vr, vu, vf = q[:, 0], q[:, 1], q[:, 2]            # the camera axes in the world
            eye = rng.uniform(-4, 4, 3)
            r, _ = np.linalg.qr(rng.normal(size=(3, 3)))      # the placement's rotation (row major in the struct)
            scale = rng.uniform(0.7, 1.4)
            pos_w = rng.uniform(-3, 3, 3)
            vertex = rng.uniform(-0.5, 0.5, 3)
            normal_i = rng.integers(-127, 128, 3)
            if not normal_i.any():
                normal_i[0] = 90
            mask = int(rng.integers(0, 256))
            perp_t, para_t = [1.0, 1.0, 1.0], [0.447059, 0.439216, 0.560784]
            rows.append([*vr, *vu, *vf, *eye, *r.reshape(-1), *pos_w, scale, *vertex, *normal_i, mask, *perp_t, 1.0, *para_t, 1.0])
            world_pos = r @ (vertex * scale) + pos_w
            world_n = r @ (normal_i / np.linalg.norm(normal_i))
            perp, para = er.reflection_vectors({"perpendicular tint color": perp_t, "perpendicular brightness": 1.0,
                                                "parallel tint color": para_t, "parallel brightness": 1.0})
            wr = np.hstack([np.eye(3), np.zeros((3, 1))])
            t3, d1, _ = er.vertex_program_9(world_pos[None], world_n[None], wr, eye, 1.0, perp, para)
            uv = er.sphere_uv(t3)[0]
            expect.append([uv[0], uv[1], *(d1[0, :3] * (d1[0, 3] * mask / 255.0) * er.pole_fade(t3)[0])])
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
            c.write_text(harness, encoding="utf-8")
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"), str(c),
                            str(ROOT / "src/anim.c"), str(ROOT / "third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], input="\n".join(" ".join(f"{v:.9g}" for v in row) for row in rows) + "\n", capture_output=True,
                                 text=True, check=True).stdout
        got = np.array([[float(x) for x in line.split()] for line in out.splitlines()])
        expect = np.array(expect)
        self.assertEqual(got.shape, expect.shape)
        self.assertLess(np.abs(got[:, 2:] - expect[:, 2:]).max(), 2e-3)   # colour (int8 normal quantised the same way in both)
        self.assertLess(np.abs(got[:, :2] - expect[:, :2]).max(), 2e-3)

    def test_residency(self):
        text = self.level()
        self.assertIn("models[j].env[k].tex == (int)i", self.body(text, "static void trim_scene_textures(void) {"))
        preload = self.body(text, "static void preload_model_textures(int heroes_only) {")
        self.assertIn("models[i].env[shader].tex", preload)
        self.assertIn("slot<3u*models[i].shaders", preload)
        self.assertIn("free(m->env);", self.body(text, "static void free_model(model_t *m) {"))
        self.assertIn("m->env = load_model_env(d, size, h[7], m->shaders, m->kind, m->tex);", self.body(text, "static int load_model(model_t *m"))


GAME = ROOT / "config" / "config.local"


class RealDataTests(unittest.TestCase):
    """Read only use of the real a10 tags: the evidence numbers quoted in docs/CAMPAIGN_PRESENTATION.md."""

    @classmethod
    def setUpClass(cls):
        try:
            import halotags as ht
            cls.m = ht.load_map("a10")
            cls.tag = [t for t in cls.m.tags if t.index == 222][0]
            cls.model, cls.src, cls.v, cls.tris = er._load_visor(cls.m)
        except Exception as e:  # noqa: BLE001
            raise unittest.SkipTest(f"a10 tags unavailable: {e!r}")

    def test_face_convention_evidence(self):
        bd = self.tag.node["bitmap data"][0]
        self.assertEqual((bd["width"], bd["height"], bd["format"], bd["mipmap count"], bd["pixel data size"]), (64, 64, "dxt1", 6, 16896))
        faces = er.read_cube(self.m, bd)
        good = er.seam_error(faces)[0]
        self.assertLess(good, 0.03)
        rows = {name: mean for name, mean, _ in er.convention_report(faces)}
        for name, mean in rows.items():
            if "z mirrored" in name or name.startswith("D3D order +X"):
                continue   # a mirror keeps every edge continuous: only OpenCE's raw world vector decides it (documented)
            if "random" in name:
                continue
            self.assertGreater(mean, 4 * good, name)

    def test_sphere_error_bound(self):
        faces = er.read_cube(self.m, self.tag.node["bitmap data"][0])
        e = er.sphere_oracle_error(faces, 128)
        self.assertLess(e["rms"], 4.5)      # 0..255, measured 3.4
        self.assertLess(e["p99"], 16.0)

    def test_env_cube_tags_and_bitmap_entry(self):
        import convert_bitmaps as cbm
        self.assertEqual(list(er.env_cube_tags(self.m)), [222])
        with mock.patch.dict(cbm.ENV_CUBES, er.env_cube_tags(self.m), clear=True):
            info, entries = cbm.convert_tag(self.m, self.tag)
        idx, ow, oh, side, height, fmt, flags, mips, blob, _ = entries[0]
        self.assertEqual((idx, side, height, fmt, flags, mips, len(blob), info["data"][0]["cat"]), (222, 128, 0, cbm.FMT_565, cbm.F_TWIDDLE, 1, 32768, "env"))
        with mock.patch.dict(cbm.ENV_CUBES, {}, clear=True):   # every other cube map keeps its old conversion
            _, plain = cbm.convert_tag(self.m, self.tag)
        self.assertEqual(plain[0][3], 64)

    def test_model_record_of_the_chief(self):
        tag = [t for t in self.m.tags if t.index == 1386][0]
        blob, stats, _ = cm.convert(self.m, tag)
        env_off, env_count = struct.unpack_from("<II", blob, 80)
        self.assertEqual(env_count, 4)
        rows = [er.ENV_ENTRY.unpack_from(blob, env_off + 56 * i) for i in range(4)]
        self.assertEqual([r[0] for r in rows], [NONE, NONE, NONE, 222])   # the visor is shader 3 of the Chief
        self.assertAlmostEqual(rows[3][7], 0.447059, places=5)
        self.assertEqual(len(blob), env_off + 4 * 56)

    def test_budgeted_chief_keeps_only_the_visor_whole(self):
        """Review follow-up: the seated Chief rides in the a30 Warthog (test_vehicle_draw A30BudgetTests triangle gate), so only the visor part is
        exempt from the 1200 budget.  Undecimated he is 2176 triangles; budgeted with a whole visor 1423 (measured)."""
        tag = [t for t in self.m.tags if t.index == 1386][0]
        with mock.patch.dict(cm.BUDGETS, {1386: 1200, -1: 0}, clear=True):
            blob, stats, _ = cm.convert(self.m, tag)
        self.assertLess(stats["triangles"], 1500)
        self.assertGreater(stats["triangles"], 1200 + 40)   # 1200 for the rest, plus the visor's 44 triangles above its share
        n_parts = struct.unpack_from("<H", blob, 16)[0]
        parts_off = struct.unpack_from("<9I", blob, 36)[6]
        rows = [struct.unpack_from("<hHIIII3f", blob, parts_off + 40 * i) for i in range(n_parts)]   # convert(): "<hHIIII3f8x"
        env_off = struct.unpack_from("<I", blob, 80)[0]
        visor_shader = [i for i in range(4) if er.ENV_ENTRY.unpack_from(blob, env_off + 56 * i)[0] != NONE][0]
        visor = [r for r in rows if r[0] == visor_shader]
        self.assertEqual([r[5] // 3 for r in visor], [104])   # the whole super high visor, not its share of the budget (60)
        self.assertEqual(len(self.tris) // 3, 104)

    def test_pole_fade_removes_the_sphere_map_streaks(self):
        """Review 1, defect 1: the real 104 triangle visor from cameras all around and up to 80 degrees above.  A pixel's uv from the linear
        interpolation of the vertex uvs against the uv of the pixel's own reflection vector, times the interpolated fade weight: the worst
        error was 0.64 of the map without the fade; with it every camera stays under 0.1."""
        P = self.v["p"].astype(np.float64)
        N = self.v["n"].astype(np.float64)
        N /= np.linalg.norm(N, axis=1)[:, None]
        T = np.array(self.tris).reshape(-1, 3)
        centre = P.mean(0)
        bary = np.array([(1/3, 1/3, 1/3), (.6, .2, .2), (.2, .6, .2), (.2, .2, .6), (.5, .5, 0), (0, .5, .5), (.5, 0, .5)])

        def worst(fade):
            top = 0.0
            for dist in (0.6, 1.0, 2.0, 4.0):
                for el in (-30, 0, 30, 60, 80):
                    for az in range(0, 360, 45):
                        a, e = np.radians(az), np.radians(el)
                        E = centre + dist * np.array([np.cos(e) * np.cos(a), np.cos(e) * np.sin(a), np.sin(e)]) - P
                        R = 2 * (N * E).sum(1)[:, None] * N - E
                        uv, w = er.sphere_uv(R), (er.pole_fade(R) if fade else np.ones(len(P)))
                        front = ((N * E).sum(1) / np.linalg.norm(E, axis=1))[T].mean(1) > 0.05
                        for t in T[front]:
                            iuv, iw = bary @ uv[t], bary @ w[t]
                            true = er.sphere_uv(bary @ R[t])
                            top = max(top, float((np.abs(iuv - true).max(1) * iw).max()))
            return top

        self.assertGreater(worst(False), 0.3)   # the defect is real (measured 0.64)
        self.assertLess(worst(True), 0.1)       # fixed (measured 0.044)

    def test_vertex_mask_beats_a_constant(self):
        soso_node = self.src[0]
        red = er.reflection_mask(self.m, soso_node)
        uv = self.v["uv"].astype(np.float64) / 32767.0
        vm = er.fit_vertex_mask(red, uv, self.tris)
        rms, _, const_rms, texels = er.mask_fit_error(red, uv, self.tris, vm)
        self.assertGreater(texels, 1000)
        self.assertLess(rms, 0.5 * const_rms)   # measured 36.8 against 97.5 (0..255)


if __name__ == "__main__":
    unittest.main()

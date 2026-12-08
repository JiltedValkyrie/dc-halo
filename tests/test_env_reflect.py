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


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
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


@unittest.skipUnless(XISO, xiso_config.REASON)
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
        # a10 environment cube maps are raw Xbox x8r8g8b8: 64^2*4 + ... + 1^2*4 = 21844, padded -> 21888.
        self.assertEqual(er.face_stride(64, 6, "a8r8g8b8"), 21888)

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


@unittest.skipUnless(XISO, xiso_config.REASON)
class CompiledMathTests(unittest.TestCase):
    def build(self, tmp):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        exe = Path(tmp) / "env_reflect_test.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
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
            mesh = int(rng.integers(0, 3))   # which mesh's pole fade (the part itself or one of its tessellations)
            rows.append(list(n) + list(e) + list(axes.reshape(-1)) + [mask] + list(perp_t) + [pb] + list(para_t) + [qb, frac, la, lr, ms, mesh])
            # oracle: the same vertex in the world (n, e rotated by the axes), vertex program 9, sphere uv, colour
            nw, ew = axes.T @ n, axes.T @ e
            perp = np.array([*(perp_t * lr), frac * pb * la])
            para = np.array([*(para_t * lr), frac * qb * la])
            t3, d1, _ = er.vertex_program_9(np.zeros((1, 3)), nw[None], np.hstack([np.eye(3), np.zeros((3, 1))]), ew, 1.0, perp, para)
            uv = er.sphere_uv(t3)[0]
            pole.append(bool(t3[0, 2] < -0.9995 * np.linalg.norm(t3[0])))
            col = d1[0, :3] * (d1[0, 3] * mask / 255.0 * ms) * er.pole_fade_with(t3, *er.POLE_PARAMS[mesh])[0]   # + the port's -Z cap fade of that mesh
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


def env_row(tag=1000, flags=1, mapping=1, mask_scale=1.0, ext=0):
    return (tag, flags, mapping, 1.0, 1.0, 1.0, 1.0, 0.447, 0.439, 0.561, 1.0, 0.0, 0.0, mask_scale, ext)


def armor_soso(index=4, cube=43):
    return visor_soso(path=er.ARMOR, cube=cube, index=index)


def part_rows(blob):
    """(shader, flags, first_vertex, vertex_count, first_index, index_count, alt1 + 1, alt2 + 1) of every part record."""
    nparts = struct.unpack_from("<H", blob, 16)[0]
    offs = struct.unpack_from("<9I", blob, 36)
    out = []
    for k in range(nparts):
        sh, fl, fv, nv, fi, ni = struct.unpack_from("<hHIIII", blob, offs[6] + 40 * k)
        alt1, alt2 = struct.unpack_from("<HH", blob, offs[6] + 40 * k + 32)
        out.append((sh, fl, fv, nv, fi, ni, alt1, alt2))
    return out


@unittest.skipUnless(XISO, xiso_config.REASON)
class RecordTests(unittest.TestCase):
    def test_record_layout(self):
        self.assertEqual(er.ENV_ENTRY.size, 56)
        row = er.env_entry(visor_soso().tag.node, SimpleNamespace(index=222))
        self.assertEqual(row[:3], (222, er.ENV_ELIGIBLE, er.ENV_MAPPING_SPHERE_NEG_Z))
        self.assertAlmostEqual(row[7], 0.447059, places=5)
        self.assertEqual(row[13], 1.0)
        self.assertEqual(row[14], 1)    # ext: the visor draws from quality level 1
        armor = er.env_entry(armor_soso().tag.node, SimpleNamespace(index=43), er.ENV_SPECS[er.ARMOR])
        self.assertEqual((armor[0], armor[14]), (43, 3))    # the armor only at the full level (src/env_levels.h)

    def test_specs(self):
        self.assertEqual(er.ENV_SHADERS, (er.VISOR, er.ARMOR))
        self.assertEqual(er.ENV_SPECS[er.VISOR], er.EnvSpec(1, True, True, None))     # the visor: level 1, tessellated, exempt from the triangle budget, any model
        # the armor: level 3, the base mesh only, in the budget like the rest of the body, the Chief's own model only (not the cryotube's baked copy)
        self.assertEqual(er.ENV_SPECS[er.ARMOR], er.EnvSpec(3, False, False, ("characters\\cyborg\\cyborg",)))
        self.assertEqual(er.TESS_LEVELS, (1,))   # the 4x only: the 16x is no longer baked (her order 2026-12-07, F-VISOR-4X-CAP)
        self.assertEqual(er.spec_for(visor_soso()), er.ENV_SPECS[er.VISOR])
        self.assertIsNone(er.spec_for(None))

    def test_converter_writes_the_table_and_vertex_masks(self):
        shaders = [soso(bitmap(5), index=1), visor_soso(index=2)]
        blob, stats, _ = convert(shaders)
        self.assertEqual(struct.unpack_from("<H", blob, 18)[0], 2)   # the version stays 2: old readers keep working
        detail_off, detail_count = struct.unpack_from("<II", blob, 72)
        env_off, env_count = struct.unpack_from("<II", blob, 80)
        self.assertEqual((detail_count, env_count), (2, 2))
        self.assertEqual(env_off % 32, 0)
        self.assertGreaterEqual(env_off, detail_off + cm.DETAIL_ENTRY.size * detail_count)
        self.assertEqual(len(blob), env_off + er.ENV_ENTRY.size * env_count)   # the table is still the last section: the alternatives sit in vertices / indices / parts
        rows = [er.ENV_ENTRY.unpack_from(blob, env_off + er.ENV_ENTRY.size * i) for i in range(env_count)]
        self.assertEqual(rows[0], er.ENV_EMPTY)
        self.assertEqual(rows[1][:3], (222, 1, 1))
        self.assertEqual(rows[1][14], 1)
        self.assertEqual(stats["env"], [{"shader": shaders[1].path, "cube": 222}])
        # vertices of the eligible shader's part carry the mask in the pad byte (no multipurpose map in the fixture: 255); the other part keeps 0
        offs = struct.unpack_from("<9I", blob, 36)
        nverts = struct.unpack_from("<I", blob, 20)[0]
        vertices = np.frombuffer(blob, dtype=cm.VOUT, count=nverts, offset=offs[7])
        parts = part_rows(blob)[:2]
        pads = {sh: set(vertices["pad"][fv:fv + nv].tolist()) for sh, _, fv, nv, _, _, _, _ in parts}
        self.assertEqual(pads, {0: {0}, 1: {255}})

    def test_visor_gets_one_tessellated_alternative_no_geometry_lists(self):
        blob, stats, _ = convert([soso(bitmap(5), index=1), visor_soso(index=2)])
        parts = part_rows(blob)
        self.assertEqual(len(parts), 3)    # the two shader parts of the geometry + the visor's 4x alternative, at the end of the table (F-VISOR-4X-CAP: no 16x)
        self.assertEqual(struct.unpack_from("<HH", blob, struct.unpack_from("<9I", blob, 36)[5]), (0, 2))   # the geometry still lists 2 parts
        self.assertEqual((parts[0][6], parts[0][7]), (0, 0))         # the plain shader has none
        self.assertEqual((parts[1][6], parts[1][7]), (3, 0))         # index + 1 of the 4x alternative; the 16x slot stays 0
        self.assertEqual([p[0] for p in parts], [0, 1, 1])           # the same shader as the part it replaces
        self.assertEqual([p[5] // 3 for p in parts], [2, 2, 8])      # the fixture's quad is 2 triangles; 4x
        self.assertEqual(stats["triangles"], 4)                      # the geometry only: test_vehicle_draw's seated Chief gate reads this
        self.assertEqual(stats["vertices"], 8)
        self.assertEqual(stats["env_extra_triangles"], 8)                # the 4x only (F-VISOR-4X-CAP)
        self.assertEqual([(t["level"], t["triangles"]) for t in stats["env_tess"]], [(1, 8)])
        offs = struct.unpack_from("<9I", blob, 36)
        nverts = struct.unpack_from("<I", blob, 20)[0]
        nindex = struct.unpack_from("<I", blob, 24)[0]
        self.assertEqual(nindex, sum(p[5] for p in parts))
        vertices = np.frombuffer(blob, dtype=cm.VOUT, count=nverts, offset=offs[7])
        indices = np.frombuffer(blob, dtype="<u2", count=nindex, offset=offs[8])
        for p in parts[2:]:
            alt = vertices[p[2]:p[2] + p[3]]
            self.assertEqual(set(alt["pad"].tolist()), {255})        # the masks were fitted for the new vertices too
            self.assertLess(int(indices[p[4]:p[4] + p[5]].max()), p[3])
        # the alternative is the same surface: every new vertex lies on the unit quad's plane inside its bounds
        for p in parts[2:]:
            pos = vertices[p[2]:p[2] + p[3]]["p"]
            self.assertTrue(np.allclose(pos[:, 2], 0.0) and pos[:, :2].min() >= 0 and pos[:, :2].max() <= 2)

    def test_armor_record_has_its_own_minimum_level_and_no_alternatives(self):
        shaders = [visor_soso(index=2), armor_soso(index=3)]
        with mock.patch.dict(er.ENV_SPECS, {er.ARMOR: er.ENV_SPECS[er.ARMOR]._replace(models=None)}):   # the fixture is not the Chief's model
            blob, stats, _ = convert(shaders)
        env_off, env_count = struct.unpack_from("<II", blob, 80)
        rows = [er.ENV_ENTRY.unpack_from(blob, env_off + er.ENV_ENTRY.size * i) for i in range(env_count)]
        self.assertEqual([(r[0], r[14]) for r in rows], [(222, 1), (43, 3)])
        parts = part_rows(blob)
        self.assertEqual(len(parts), 3)                              # the visor's 4x alternative only
        self.assertEqual((parts[1][6], parts[1][7]), (0, 0))         # the armor part: base mesh
        self.assertEqual({p[0] for p in parts[2:]}, {0})
        self.assertEqual(sorted(e["cube"] for e in stats["env"]), [43, 222])

    def test_the_armor_reflection_is_the_chiefs_own_model_only(self):
        """The a10 cryotube carries a baked Chief (armor shader, cinematic-only part, 1105 vertices a tube, eight tubes in the cryo room): no pass for it."""
        blob, stats, _ = convert([armor_soso(index=3)])      # the fixture's model path is not the Chief's
        self.assertEqual(struct.unpack_from("<II", blob, 80), (0, 0))
        self.assertEqual(stats["env"], [])
        self.assertTrue(all(p[6] == 0 and p[7] == 0 for p in part_rows(blob)))

    def test_the_chief_is_never_decimated(self):
        """User ruling 2026-10-21 (convert_models HALO_LODS): the Chief is Halo's own levels of detail, so armor and visor are whole in every
        geometry; the old visor-only exemption from the 1200 budget (FULL_DETAIL_MODELS) is gone."""
        self.assertEqual(cm.halo_lods_of("characters\cyborg\cyborg"), ("low", "super low", ("medium", "high", "super high")))
        src = (ROOT / "tools/assets/convert_models.py").read_text(encoding="utf8")
        self.assertNotIn("FULL_DETAIL_MODELS", src)

    def test_models_without_a_reflection_stay_byte_compatible(self):
        blob, stats, _ = convert([soso(bitmap(5), index=1), soso(None, index=2)])
        self.assertEqual(blob[80:96], bytes(16))   # the old header padding
        detail_off, detail_count = struct.unpack_from("<II", blob, 72)
        self.assertEqual(len(blob), detail_off + cm.DETAIL_ENTRY.size * detail_count)   # no table appended
        self.assertEqual(stats["env"], [])
        self.assertEqual(stats["env_tess"], [])
        self.assertTrue(all(p[6] == 0 and p[7] == 0 for p in part_rows(blob)))     # the part pad stays zero

    def test_only_the_listed_shaders_and_opaque_ones_qualify(self):
        other = visor_soso(path="characters\\cyborg\\shaders\\other", index=3)
        self.assertIsNone(er.shader_env_source(other))
        self.assertIsNotNone(er.shader_env_source(armor_soso()))     # the armor qualifies since the upgrade
        self.assertIsNone(er.shader_env_source(visor_soso(cube=0)))
        self.assertIsNone(er.shader_env_source(None))
        blob, stats, _ = convert([visor_soso(index=2)], kind=1)   # a blended visor is not drawn in the opaque pass: no pass
        self.assertEqual(struct.unpack_from("<II", blob, 80), (0, 0))


@unittest.skipUnless(XISO, xiso_config.REASON)
class SubdivideTests(unittest.TestCase):
    """er.subdivide and the sparse mask fit on synthetic meshes."""

    @staticmethod
    def grid(n=3):
        """A curved n x n quad grid (2 triangles per quad), unit normals bending with x, uv 0..1 over the grid, two skin nodes."""
        idx = lambda i, j: i * (n + 1) + j  # noqa: E731
        v = np.zeros((n + 1) ** 2, dtype=cm.VOUT)
        for i in range(n + 1):
            for j in range(n + 1):
                k = idx(i, j)
                x, y = j / n, i / n
                v["p"][k] = (x, y, 0.2 * np.sin(2 * x))
                nrm = np.array([-0.4 * np.cos(2 * x), 0.0, 1.0])
                nrm /= np.linalg.norm(nrm)
                v["n"][k] = np.rint(nrm * 127).astype(np.int8)
                v["uv"][k] = (int(x * 32767), int(y * 32767))
                v["n0"][k], v["n1"][k], v["w"][k] = (1, 2, 20000 + 100 * k) if j > n // 2 else (1, 2, 10000)
        tris = []
        for i in range(n):
            for j in range(n):
                a, b, c, d = idx(i, j), idx(i, j + 1), idx(i + 1, j + 1), idx(i + 1, j)
                tris += [a, b, c, a, c, d]
        return v, tris

    def test_counts_and_euler_characteristic(self):
        v, tris = self.grid(3)
        for level in (1, 2):
            v2, t2 = er.subdivide(v, tris, level)
            self.assertEqual(len(t2) // 3, (len(tris) // 3) * 4 ** level)
            edges = {tuple(sorted(e)) for a, b, c in np.array(t2).reshape(-1, 3) for e in ((a, b), (b, c), (c, a))}
            faces = len(t2) // 3
            self.assertEqual(len(v2) - len(edges) + faces, 1)    # a disc: V - E + F = 1, so no vertex was duplicated or dropped
            self.assertEqual(max(t2), len(v2) - 1)
        v1, t1 = er.subdivide(v, tris, 1)
        v12, t12 = er.subdivide(v1, t1, 1)
        v2, t2 = er.subdivide(v, tris, 2)
        self.assertEqual((len(v12), len(t12)), (len(v2), len(t2)))      # level 2 is level 1 twice
        self.assertEqual(er.subdivide(v, tris, 0)[1], tris)

    def test_surface_area_and_winding_are_kept(self):
        v, tris = self.grid(2)
        v2, t2 = er.subdivide(v, tris, 2)

        def area_and_sign(vv, tt):
            p = vv["p"].astype(np.float64)
            t = np.array(tt).reshape(-1, 3)
            cr = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
            return 0.5 * np.linalg.norm(cr, axis=1).sum(), np.sign(cr[:, 2])
        a0, s0 = area_and_sign(v, tris)
        a2, s2 = area_and_sign(v2, t2)
        self.assertAlmostEqual(a0, a2, places=5)         # flat triangles stay the same flat triangles: the pass stays coplanar with its base pass
        self.assertTrue((s0 > 0).all() and (s2 > 0).all())

    def test_attributes_interpolate(self):
        v, tris = self.grid(2)
        v2, t2 = er.subdivide(v, tris, 1)
        new = v2[len(v):]
        self.assertEqual(len(new), len({tuple(sorted(e)) for a, b, c in np.array(tris).reshape(-1, 3) for e in ((a, b), (b, c), (c, a))}))
        norms = np.linalg.norm(new["n"].astype(np.float64), axis=1)
        self.assertTrue(((norms > 125.5) & (norms < 128.5)).all())    # renormalised to the int8 unit vector, not the shorter mean
        self.assertTrue(((new["uv"] >= 0).all()))
        self.assertTrue((new["n0"] == 1).all() and (new["n1"] == 2).all())
        # a midpoint's uv is the mean of its ends; weights: same nodes -> the mean
        ends = {}
        for a, b, c in np.array(tris).reshape(-1, 3):
            for e in ((a, b), (b, c), (c, a)):
                ends.setdefault(tuple(sorted(e)), None)
        for k, (ia, ib) in enumerate(sorted(ends)):
            self.assertLessEqual(abs(int(new["uv"][k][0]) - (int(v["uv"][ia][0]) + int(v["uv"][ib][0])) // 2), 1)
            self.assertAlmostEqual(float(new["p"][k][0]), (float(v["p"][ia][0]) + float(v["p"][ib][0])) / 2, places=5)
            self.assertLessEqual(abs(int(new["w"][k]) - (int(v["w"][ia]) + int(v["w"][ib])) // 2), 1)

    def test_different_skin_nodes_keep_a_valid_node(self):
        v, tris = self.grid(1)
        v["n0"][0], v["n0"][3] = 4, 7
        v2, _ = er.subdivide(v, tris, 1)
        self.assertTrue(set(v2["n0"].tolist()) <= {1, 4, 7})

    def test_sparse_fit_matches_the_dense_least_squares(self):
        """fit_vertex_mask is the bounded least squares of the old dense solver, now on a sparse system: same answer on a small mesh."""
        v, tris = self.grid(3)
        uv = v["uv"].astype(np.float64) / 32767.0
        red = (np.linspace(0, 255, 64)[None, :] * np.ones((64, 1))).astype(np.uint8)    # a horizontal ramp
        red[:, 40:44] = 255
        fit = er.fit_vertex_mask(red, uv, tris, size=64)
        corners, weights, values = er.triangle_texels(uv, tris, red, size=64)
        a = np.zeros((len(values), len(uv)))
        for k in range(3):
            np.add.at(a, (np.arange(len(values)), corners[:, k]), weights[:, k])
        # dense bounded projected gradient from the unconstrained solution, the old implementation
        x, *_ = np.linalg.lstsq(a, values, rcond=None)
        x = np.clip(x, 0, 255)
        lip = float(np.linalg.norm(a, 2) ** 2)
        for _ in range(300):
            x = np.clip(x - (a.T @ (a @ x - values)) / lip, 0, 255)
        got = np.sqrt(((a @ fit.astype(np.float64) - values) ** 2).mean())
        want = np.sqrt(((a @ np.rint(x) - values) ** 2).mean())
        self.assertLess(got, want * 1.1 + 0.5)
        self.assertEqual(fit.dtype, np.uint8)

    def test_tessellation_follows_a_banded_mask_better(self):
        v, tris = self.grid(2)
        x = np.linspace(0, 1, 128)
        red = np.tile((127.5 * (1 + np.sin(2 * np.pi * 2.0 * x))).astype(np.uint8)[None, :], (128, 1))   # bands as wide as the grid's cells: only a finer mesh follows them
        errs = []
        for level in (0, 1, 2):
            vl, tl = (v, tris) if level == 0 else er.subdivide(v, tris, level)
            uv = vl["uv"].astype(np.float64) / 32767.0
            vm = er.fit_vertex_mask(red, uv, tl, size=128)
            errs.append(er.mask_fit_error(red, uv, tl, vm, size=128)[0])
        self.assertGreater(errs[0], errs[1])
        self.assertGreater(errs[1], errs[2])
        self.assertLess(errs[2], 0.35 * errs[0])      # measured 81.8, 71.4, 17.9

    def test_a_vertex_no_texel_sees_keeps_the_sampled_value(self):
        uv = np.array([[0.1, 0.1], [0.9, 0.1], [0.5, 0.9], [0.3, 0.3]], np.float64)
        red = np.full((64, 64), 77, np.uint8)
        fit = er.fit_vertex_mask(red, uv, [0, 1, 2], size=64)
        self.assertEqual(int(fit[3]), 77)   # vertex 3 is in no triangle
        self.assertTrue((np.abs(fit.astype(int) - 77) <= 1).all())


@unittest.skipUnless(XISO, xiso_config.REASON)
class LevelTests(unittest.TestCase):
    def level(self):
        return (ROOT / "src/level.c").read_text(encoding="utf8")

    def test_vq_chrome_budget(self):
        """#186: a VQ sphere is a chrome sphere map again; #189: glass takes it too, only a screen pane on one refuses it (F78 / F82), and the reflection pass of any model but the Chief shares
        MATCAP_MODEL_BUDGET in gameplay (b30's c_storage crates at CHARACTER SHINE FULL had no cap); a baked scene draws as before."""
        src = self.level()
        self.assertIn("s->fmt != ENV_SPHERE_FMT_565)", src)
        self.assertIn("if (shader_screen_name(m, i) && m->env[i].tex >= 0 && (entries[m->env[i].tex].flags & ENV_SPHERE_BAD_FLAGS))\n                m->env[i].tex = -1;", src.replace("\r\n", "\n"))
        body = self.body(src, "static void draw_env_part(")
        self.assertIn("const int budgeted = !cinema_mode && !m->chief;", body)
        self.assertIn("if (budgeted && (vertex_count > matcap_model_left || verts_left <= FX_VERTEX_RESERVE + vertex_count))", body)
        self.assertLess(body.index("if (budgeted && (vertex_count"), body.index("pvr_prim(&header"))   # refused before the header goes to the list
        self.assertIn("if (budgeted) matcap_model_left -= vertex_count;", body)
        self.assertLess(src.index("static uint32_t matcap_model_left;"), src.index("static void draw_env_part("))

    def test_glass_sphere_in_lazy_reserve(self):
        """#189 (Parity): a glass record's VQ sphere uploads on first sight in play only at the real-map glass level, so lazy_reserve_decide counts it then (any placed model, vehicles too); a screen pane's stays out (F78 / F82)."""
        body = self.body(self.level(), "static uint32_t env_lazy_bytes(void) {")
        self.assertIn("drawn[placements[k].model] |= placements[k].vehicle ? 2u : 1u;", body)
        self.assertIn("const int screen = s < 32 && (m->screen_glass >> s & 1u);", body)
        self.assertIn("const int glass_map = glass_refl_mode(glass_refl, 2, 1) == GLASS_REFL_SPHERE;", body)   # the default matcap reserves 0 B
        self.assertIn("const int t = ev->glass ? (screen || !glass_map || ev->tex < 0 || !(entries[ev->tex].flags & ENV_SPHERE_BAD_FLAGS) ? -1 : ev->tex) : !body ? -1 :", body)   # VQ glass only
        self.assertNotIn("ev->glass ? -1 : env_texture", body)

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
        parts = [re.search(r"^typedef struct \{ int tex, mask; float perp_tint\[3\].*?\} model_env_t;", src, re.M | re.S).group(),
                 re.search(r"^#define ARMOUR_REFLECTION_BAKED 1$", src, re.M).group(),
                 re.search(r"^static inline int env_texture_baked_away\(.*?\}", src, re.M | re.S).group(),
                 re.search(r"^static inline int env_texture\(.*?\}", src, re.M | re.S).group(),
                 re.search(r"^static model_env_t \*load_model_env\(.*?^\}", src, re.M | re.S).group()]
        good = env_row(1005)
        cases = {   # name: (blob, shader kinds, base textures)
            "old": (env_blob(2, []), [0, 0], [1, 1]),
            "v1": (env_blob(2 - 1, [good, good]), [0, 0], [1, 1]),
            "ok": (env_blob(2, [env_row(1005), env_row(NONE, flags=0)]), [0, 0], [3, 3]),     # entry 5: an older bitmaps.pak's plain 128 px sphere map, still fine
            "mipped": (env_blob(2, [env_row(1006), env_row(1012)]), [0, 0], [3, 3]),            # 128 with the chain, and a 256 (a rebuild with SPHERE_SIDE 256)
            "armor": (env_blob(2, [env_row(1006, ext=1), env_row(1006, ext=3)]), [0, 0], [3, 3]),
            "extbad": (env_blob(2, [env_row(1006, ext=9), env_row(1006, ext=0x103)]), [0, 0], [3, 3]),   # level 9 does not exist; the bits above 7 are not the level
            "big": (env_blob(2, [env_row(1013), env_row(1006)]), [0, 0], [3, 3]),               # 512 px: refused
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
            "vq": (env_blob(2, [env_row(1008), env_row(1009)]), [0, 0], [3, 3]),   # VQ, VQ and mipped: chrome takes them (#186, ENV_VQ since 2026-10-27)
            "wrongfmt2": (env_blob(2, [env_row(1010), env_row(1011)]), [0, 0], [3, 3]),  # ARGB1555, a rectangle
            "ring": (env_blob(2, [env_row(1006, ext=5 | 2001 << 8), env_row(1006, ext=5 | 2002 << 8)]), [0, 0], [3, 3]),   # x10 ring: its mask found / absent
        }
        c = ["#include <stdint.h>", "#include <stdio.h>", "#include <stdlib.h>", "#include <string.h>", '#include "env_levels.h"',
             "#define ENV_ENTRY_BYTES 56", "#define ENV_FLAG_ELIGIBLE 1", "#define ENV_MAPPING_SPHERE_NEG_Z 1",
             "#define ENV_SPHERE_SIDE 128", "#define ENV_SPHERE_SIDE_MAX 256", "#define ENV_SPHERE_FMT_565 1", "#define ENV_SPHERE_BAD_FLAGS 2",
             "typedef struct { uint16_t side, height; uint8_t fmt, flags; } pak_texture;",
             # entries 5: the plain baked sphere map; 6: with the chain; 7 an old pak's 64 px cube face; 8 VQ; 9 VQ and mipped; 10 ARGB1555; 11 a rectangle; 12 a 256 with the chain; 13 a 512
             "static pak_texture entries[16] = { [5] = {128, 0, 1, 1}, [6] = {128, 0, 1, 5}, [7] = {64, 0, 1, 1}, [8] = {128, 0, 1, 3}, [9] = {128, 0, 1, 7}, [10] = {128, 0, 0, 1}, "
             "[11] = {128, 64, 1, 1}, [12] = {256, 0, 1, 5}, [13] = {512, 0, 1, 5} };",
             "static int gallery_baked_entry = 0;   /* the viewer's entry is the baked Chief (F77): 0 here, as the old pak */",
             "static int gallery_on = 0;   /* a baked scene: the armour sphere record is dropped in every mode (baked into the colour map); cutscenes redraw it as the mask pass, tests/test_armour_reflect.py */",
             "static int find_entry(uint32_t tag, int data_index) { return data_index == ENV_MASK_DATA_INDEX ? (tag == 2001 ? 14 : -1) : data_index == 0 && tag >= 1000 ? (int)(tag - 1000) : -1; }"]
        c += parts
        main = ["int main(void) {"]
        for name, (data, kinds, base) in cases.items():
            c.append(f"static const uint8_t blob_{name}[] = {{{','.join(str(b) for b in data)}}};")
            c.append(f"static const uint8_t kind_{name}[] = {{{','.join(str(k) for k in kinds)}}};")
            c.append(f"static const int base_{name}[] = {{{','.join(str(b) for b in base)}}};")
            version = struct.unpack_from("<H", data, 18)[0]
            main.append(f"  {{ model_env_t *e = load_model_env(blob_{name}, sizeof(blob_{name}), {version}, {len(kinds)}, kind_{name}, base_{name});")
            main.append(f'    printf("{name}");')
            main.append(f'    for (unsigned i = 0; e && i < {len(kinds)}; i++) printf(" %d:%g:%g:%g:%u:%d", e[i].tex, e[i].perp_tint[0], e[i].para_tint[2], e[i].mask_scale, e[i].min_level, env_texture(&e[i], ENV_LEVEL_TESS));')
            main.append('    printf(e ? "\\n" : " NULL\\n"); free(e); }')
        main.append("  return 0;\n}")
        with tempfile.TemporaryDirectory() as tmp:
            path, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
            path.write_text("\n".join(c + main) + "\n", encoding="utf-8")
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(path), "-o", str(exe)], check=True)
            out = dict(line.split(" ", 1) for line in subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.splitlines())

        def fields(name):
            return [x.split(":") for x in out[name].split()]
        self.assertEqual(out["old"], "NULL")          # an old pak (zero header words) loads as before
        self.assertEqual(out["v1"], "NULL")
        self.assertEqual(fields("ok")[0], ["5", "1", "0.561", "1", "1", "5"])   # pak entry of tag 1005, perpendicular red tint, parallel blue tint, mask scale, min level 1 (ext 0), drawn at level 2
        self.assertEqual(fields("ok")[1][0], "-1")
        self.assertEqual([f[0] for f in fields("mipped")], ["6", "12"])         # the chain, and 256 px, are sphere maps now
        self.assertEqual([(f[4], f[5]) for f in fields("armor")], [("1", "6"), ("3", "-1")])   # the armor's texture is withheld below level 3 (env_texture)
        self.assertEqual([f[0] for f in fields("extbad")], ["-1", "6"])
        self.assertEqual(fields("big")[0][0], "-1")
        self.assertEqual(out["blended"].split()[0].split(":")[0], "-1")   # kind != 0: the opaque pass does not draw it
        self.assertEqual(out["blended"].split()[1].split(":")[0], "5")
        self.assertEqual(out["nobase"].split()[0].split(":")[0], "-1")    # the opaque pass skipped a part without its base map
        for name in ("unflagged", "mapping", "missing", "count", "short", "low", "unaligned", "scale", "wrongfmt2"):
            self.assertEqual(out[name], "NULL", name)
        self.assertEqual([f[0] for f in fields("vq")], ["8", "9"])   # #186: the model chrome on a VQ sphere map draws again
        # a bitmaps.pak older than the models.pak: only the stale entry is refused, the real sphere map beside it still loads
        self.assertEqual([x.split(":")[0] for x in out["stale"].split()], ["-1", "5"])
        # the x10 ring sheen (ring_sheen.py): level 5, never the reflection pass (env_texture), and nothing without its mask entry
        self.assertEqual([(f[0], f[4], f[5]) for f in fields("ring")], [("6", "5", "-1"), ("-1", "5", "-1")])

    def test_alternative_part_lookup(self):
        """level.c env_alt_part on a synthetic part table: the alternative is found by the part record's bytes 32..35 (index + 1), refused when absent, out of range
        or a different shader (a damaged pak must not draw another shader's vertices)."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        func = re.search(r"^static const uint8_t \*env_alt_part\(.*?^\}", self.level(), re.M | re.S).group()
        c = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct { uint8_t *data; uint16_t parts; uint32_t off[9]; } model_t;
""" + func + r"""
int main(void) {
    static uint8_t blob[40 * 6];
    memset(blob, 0, sizeof(blob));
    model_t m = { blob, 6, { 0 } };
    /* part 1 (shader 3) lists parts 3 (shader 3) and 4 (shader 3); part 2 (shader 3) lists part 5 (shader 9: wrong) and 99 (out of range) */
    int16_t sh[6] = { 0, 3, 3, 3, 3, 9 };
    for (int i = 0; i < 6; i++) memcpy(blob + 40 * i, &sh[i], 2);
    uint16_t a = 4, b = 5; memcpy(blob + 40 + 32, &a, 2); memcpy(blob + 40 + 34, &b, 2);
    a = 6; b = 100; memcpy(blob + 80 + 32, &a, 2); memcpy(blob + 80 + 34, &b, 2);
    const uint8_t *part1 = blob + 40, *part2 = blob + 80, *part0 = blob;
    printf("%d %d %d %d %d %d %d\n", env_alt_part(&m, part1, 1) == blob + 120, env_alt_part(&m, part1, 2) == blob + 160, env_alt_part(&m, part2, 1) == NULL,
           env_alt_part(&m, part2, 2) == NULL, env_alt_part(&m, part0, 1) == NULL, env_alt_part(&m, part0, 2) == NULL, m.parts == 6);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            path, exe = Path(tmp) / "t.c", Path(tmp) / "t.exe"
            path.write_text(c, encoding="utf-8")
            subprocess.run([cc, "-std=gnu11", "-Wall", "-Wextra", "-Werror", str(path), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split()
        self.assertEqual(out, ["1"] * 7)

    def test_draw_wiring(self):
        text = self.level()
        regions = self.body(text, "static void draw_regions(const model_t *m, int lod")
        hook = regions.index("draw_env_part(m, part, (unsigned)shader, draw_env_level);")
        self.assertLess(hook, regions.index("(m->kind[shader] != 0) != translucent"))   # before the pass filter (an opaque shader is skipped there)
        self.assertRegex(regions[:hook], r"translucent && m->env && !lod && !detail_mode && draw_fade <= 0\.0f")   # the far mesh, the detail pass and a fading body have none
        self.assertIn("env_texture(&m->env[shader], draw_env_level) >= 0", regions[:hook])   # the level decides (the armor below level 3 falls through)
        self.assertIn("m->kind[shader] == 0", regions[:hook])
        self.assertIn("(cinema_mode || !(part_flags & PART_CINEMATIC_ONLY))", regions[:hook])   # the same part filter as the opaque pass
        env = self.body(text, "static void draw_env_part(")
        self.assertIn("!textures[m->tex[shader]].mem", env)                    # only over a part whose base pass was drawn (resident base map)
        self.assertNotIn("TEXCAP_SCOPE", env)                                  # never decides a texture's cap scope
        self.assertIn("texture_for(env_texture(ev, level))", env)
        self.assertIn("env_alt_part(m, part, 1)", env)
        self.assertNotIn("env_alt_part(m, part, 2)", env)                   # the 16x is never read (F-VISOR-4X-CAP)
        self.assertIn("env_mesh_for_level(level, alt1 != NULL)", env)
        self.assertIn("env_shade_pole(&env_shade, mesh);", env)               # the mesh's own pole fade
        self.assertIn("env_header(t, &entries[ev->tex], &header);", env)
        self.assertIn("env_mode = 1;", env)
        self.assertIn("part = alt1;", env)
        self.assertIn("draw_part(m, part, 0, m->cull[shader], NULL);", env)         # use_nrm 0: the flat position loop of the base pass
        self.assertIn("env_reflection_fraction(draw_env_distance, ev->falloff, ev->cutoff)", env)
        alt = self.body(text, "static const uint8_t *env_alt_part(")
        self.assertIn("memcmp(a, part, 2) == 0", alt)                          # the same shader
        self.assertIn("alt > m->parts", alt)
        header = self.body(text, "static void env_header(")
        for needle in ("PVR_LIST_TR_POLY", "PVR_DEPTHWRITE_DISABLE", "PVR_DEPTHCMP_GEQUAL", "PVR_TXRENV_MODULATE", "PVR_UVCLAMP_UV", "PVR_FOG_DISABLE",
                       "c.blend.src = PVR_BLEND_ONE;", "c.blend.dst = PVR_BLEND_ONE;", "(e->flags & 4) ? PVR_MIPMAP_ENABLE : PVR_MIPMAP_DISABLE"):
            self.assertIn(needle, header)
        part = self.body(text, "static __attribute__((noinline)) void draw_part(")
        self.assertLess(part.index("if (env_mode)"), part.index("} else\n    for (uint32_t i = 0; i < vertex_count; i++) {"))
        verts = self.body(text, "static __attribute__((noinline)) void env_vertices(")
        for needle in ("env_vertex(normal, shz_vec3_init(-o[0], -o[1], -o[2]), axes, &env_shade, pad_red(vb[15]))", "shz_xmtrx_transform_vec3", "ENV_Z_BIAS"):
            self.assertIn(needle, verts)
        models = self.body(text, "static void draw_models(int translucent) {")
        self.assertIn("m->has_translucent || m->has_env", models)
        self.assertIn("draw_env_distance = shz_vec3_dot(", models)
        self.assertIn("draw_env_level = draw_env_vehicle ? ENV_LEVEL_FULL : env_level_for(env_level, cinema_mode, pl->seated);", models)
        self.assertIn("draw_env_on = draw_env_vehicle", models)   # VEHICLE / ARMOUR REFLECTIONS decide whether the pass exists
        self.assertIn("if (draw_env_on &&", regions[:hook])
        options = self.body(text, "static void video_apply_options(const video_t *video) {")
        self.assertIn("env_level = armour_refl == VIDEO_REFL_OFF ? ENV_LEVEL_VISOR : (unsigned)armour_refl;", options)   # ARMOUR REFLECTIONS is the mesh level

    def test_env_vertices_in_world_space(self):
        """level.c's own env_vertices, placement_matrix and the view matrix lines of set_camera, compiled on the host, against the numpy oracle:
        a placed model (rotation, scale, position) seen by a random camera must give the uv and colour of the world space vertex program 9.
        This is the check of the matrix layouts (view_mat rows, node = view x place) that env_reflect_test.c cannot make."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        src = self.level()
        xform_h = (ROOT / "src/bsp_xform.h").read_text(encoding="utf8")   # pack_rgb lives here since the BSP vertex merge

        def grab(pattern):
            m = re.search(pattern, src, re.M | re.S) or re.search(pattern, xform_h, re.M | re.S)
            self.assertIsNotNone(m, pattern)
            return m.group()

        view_lines = grab(r"    /\* view = rows right, up, forward.*?e\[11\] = shift\.z;")
        pieces = [grab(r"^typedef struct \{\n    anim_mat_t node\[ANIM_MAX_NODES\];.*?\} draw_ctx_t;"),
                  grab(r"^static inline __attribute__\(\(always_inline\)\) uint32_t pack_rgb\(.*?^\}"),
                  grab(r"^static float cine_world_base\[CINEMATIC_MAX_ACTORS\]\[3\];.*?^static void cine_world_shift\(.*?^\}"),   # #288: placement_matrix ends in it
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
#define BODY_SOFT_GROUPS 3   /* body_motion.h: draw_ctx_t carries the soft group springs */
#define OUT_NEAR 1
#define OUT_GUARD 64
typedef struct { int16_t anim; } animator_stub_t;
typedef struct { float pos[3], r[9], scale; uint16_t model; uint8_t cinema_anim; animator_stub_t anim; } placement_t;   /* #288: placement_matrix reads the clip of a world relative idle */
typedef struct { unsigned nodes; struct { anim_set_t set; } *graph; } model_t;
static model_t *models;
static placement_t *placements;
static unsigned static_placement_count, placement_count;
static int cinema_mode;
#define CINEMATIC_MAX_ACTORS 128   /* cinematic.h: cine_world_shift's table (no cutscene here: cinema_mode 0, a no-op) */
static shz_mat3x4_t view_mat;
static float *xf, *xf_scr;
static uint8_t *xf_out;
static uint32_t *xf_argb;
static uint8_t draw_alpha = 255;
static env_shade_t env_shade;
static inline uint8_t pad_red(uint8_t b) { return b; }   /* level.c: a part that does not pack its pad byte */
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
        placement_t pl = { .anim = { -1 } }; memcpy(pl.r, &in[12], 36); memcpy(pl.pos, &in[21], 12); pl.scale = in[24];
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
            build = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(c),
                            str(ROOT / "src/anim.c"), str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], capture_output=True, text=True)
            if build.returncode:
                self.fail("host gcc failed:\n" + build.stderr[-2500:])   # the compiler's words, not just 'exit status 1' (the night's gate: a new symbol in level.c)
            out = subprocess.run([str(exe)], input="\n".join(" ".join(f"{v:.9g}" for v in row) for row in rows) + "\n", capture_output=True,
                                 text=True, check=True).stdout
        got = np.array([[float(x) for x in line.split()] for line in out.splitlines()])
        expect = np.array(expect)
        self.assertEqual(got.shape, expect.shape)
        self.assertLess(np.abs(got[:, 2:] - expect[:, 2:]).max(), 2e-3)   # colour (int8 normal quantised the same way in both)
        self.assertLess(np.abs(got[:, :2] - expect[:, :2]).max(), 2e-3)

    def test_residency(self):
        text = self.level()
        self.assertIn("env_texture(&models[j].env[k], env_resident_level()) == (int)i", self.body(text, "static void trim_scene_textures(void) {"))
        preload = self.body(text, "static void preload_model_textures(int heroes_only) {")
        self.assertIn("env_texture(&models[i].env[shader], env_resident_level())", preload)
        self.assertIn("slot<3u*models[i].shaders", preload)
        self.assertIn("return env_level_for(env_level, cinema_mode, 1);", self.body(text, "static unsigned env_resident_level(void) {"))
        self.assertIn("free(m->env);", self.body(text, "static void free_model(model_t *m) {"))
        self.assertIn("m->env = load_model_env(d, size, h[7], m->shaders, m->kind, m->tex);", self.body(text, "static int load_model(model_t *m"))

    def test_header_and_python_constants_agree(self):
        header = (ROOT / "src/env_reflect.h").read_text(encoding="utf8")
        levels = (ROOT / "src/env_levels.h").read_text(encoding="utf8")

        def macro(text, name):
            m = re.search(r"#define %s\s+\(?([0-9.]+)f?" % name, text)
            self.assertIsNotNone(m, name)
            return float(m.group(1))
        self.assertEqual(macro(header, "ENV_ENTRY_BYTES"), er.ENV_ENTRY.size)
        self.assertEqual([macro(header, "ENV_POLE_START"), macro(header, "ENV_POLE_START_TESS1"), macro(header, "ENV_POLE_START_TESS2")], [p[0] for p in er.POLE_PARAMS])
        widths = [re.search(r"#define %s \(1\.0f / ([0-9.]+)f\)" % n, header).group(1) for n in ("ENV_POLE_SLOPE", "ENV_POLE_SLOPE_TESS1", "ENV_POLE_SLOPE_TESS2")]
        self.assertEqual([float(w) for w in widths], [p[1] for p in er.POLE_PARAMS])
        self.assertEqual(macro(header, "ENV_SPHERE_SIDE"), er.SPHERE_SIDE)
        self.assertEqual(macro(levels, "ENV_LEVEL_VISOR"), er.ENV_SPECS[er.VISOR].min_level)
        self.assertEqual(macro(levels, "ENV_LEVEL_FULL"), er.ENV_SPECS[er.ARMOR].min_level)
        self.assertEqual(macro(levels, "ENV_LEVELS"), 3)
        self.assertEqual(len(er.TESS_LEVELS) + 2, macro(levels, "ENV_LEVELS"))   # the part itself + the 4x for levels 2 and 3 (F-VISOR-4X-CAP: no 16x)


GAME = ROOT / "config" / "config.local"


@unittest.skipUnless(XISO, xiso_config.REASON)
class RealDataTests(unittest.TestCase):
    """Read only use of the real a10 tags: the evidence numbers quoted in docs/archive/campaign/CAMPAIGN_PRESENTATION.md."""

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
        cubes = er.env_cube_tags(self.m)
        self.assertTrue({43, 222, 143, 2310}.issubset(cubes))  # Chief plus the steel/panel and hazard-light OpenCE senv cubes
        armor_tag = [t for t in self.m.tags if t.index == 43][0]
        with mock.patch.dict(cbm.ENV_CUBES, er.env_cube_tags(self.m), clear=True):
            for tag in (self.tag, armor_tag):
                info, entries = cbm.convert_tag(self.m, tag)
                idx, ow, oh, side, height, fmt, flags, mips, blob, _ = entries[0]
                # RGB565, twiddled, with the whole box filtered mip chain (128 .. 1, 8 levels): 2 * (128^2 + 64^2 + ... + 1) + the 6 byte pad = 43,696
                self.assertEqual((idx, side, height, fmt, flags, mips, len(blob), info["data"][0]["cat"]),
                                 (tag.index, 128, 0, cbm.FMT_565, cbm.F_TWIDDLE | cbm.F_MIPS, 8, 43696, "env"))
        with mock.patch.dict(cbm.ENV_CUBES, {}, clear=True):   # every other cube map keeps its old conversion
            _, plain = cbm.convert_tag(self.m, self.tag)
        self.assertEqual(plain[0][3], 64)

    def test_the_sphere_map_mip_chain_is_the_box_filter_of_the_base(self):
        import convert_bitmaps as cbm
        img = er.sphere_for_tag(self.m, self.tag)
        levels = cbm.mip_chain(img, 128)
        self.assertEqual([l.size[0] for l in levels], [128, 64, 32, 16, 8, 4, 2, 1])
        self.assertAlmostEqual(np.asarray(levels[-1], np.float64)[..., :3].mean(), np.asarray(levels[0], np.float64)[..., :3].mean(), delta=5.0)   # the 1x1 is the map's mean (8 bit rounding drifts the chain a little: measured +3.1)

    def test_model_record_of_the_chief(self):
        tag = [t for t in self.m.tags if t.index == 1386][0]
        blob, stats, _ = cm.convert(self.m, tag)
        env_off, env_count = struct.unpack_from("<II", blob, 80)
        self.assertEqual(env_count, 4)
        rows = [er.ENV_ENTRY.unpack_from(blob, env_off + 56 * i) for i in range(4)]
        self.assertEqual([r[0] for r in rows], [NONE, NONE, 43, 222])   # the armor is shader 2 of the Chief, the visor shader 3
        self.assertEqual([r[14] & 255 for r in rows], [0, 0, 3, 1])
        self.assertGreater(rows[2][14] >> 8, 0)   # the armour record names its multipurpose RED mask (cutscene mask pass)
        self.assertEqual(rows[3][14] >> 8, 0)           # armor: full level only; visor: from level 1
        self.assertAlmostEqual(rows[3][7], 0.447059, places=5)
        self.assertEqual([round(x, 3) for x in rows[2][3:11]], [1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0])   # armor: perpendicular = parallel = white, brightness 1: flat
        tier_off, tier_count = struct.unpack_from("<II", blob, 88)   # the Halo LOD tiers (test_model_tier) follow the env table and end the blob
        self.assertLessEqual(env_off + 4 * 56, tier_off)
        flags = tier_count >> 16   # geometries per row, plus the ladder flag (model_tier.h MODEL_TIER_LADDER: a 20 B head)
        self.assertEqual(len(blob), tier_off + (20 if flags & 0x100 else 8) + 2 * (flags & 0xFF) * (tier_count & 0xFFFF))
        parts = part_rows(blob)
        visor = [i for i, p in enumerate(parts) if p[0] == 3 and p[6]]
        self.assertEqual(len({parts[i][2:] for i in visor}), 4)   # every near geometry (low, medium, high, super high) has its own visor
        base = [parts[i] for i in visor if parts[i][5] // 3 == 104][0]   # the super high visor (Xtreme)
        alt1 = parts[base[6] - 1]
        self.assertEqual((alt1[0], base[7]), (3, 0))   # the 4x; the 16x slot is 0 (F-VISOR-4X-CAP: no longer baked)
        self.assertEqual((base[5] // 3, alt1[5] // 3), (104, 416))
        self.assertEqual((base[3], alt1[3]), (69, 241))
        self.assertTrue(all(p[6] == 0 and p[7] == 0 for i, p in enumerate(parts) if i not in visor))   # nothing else has alternatives (the armor's base mesh is the pass)
        self.assertEqual([(t["part"], t["level"]) for t in stats["env_tess"]], [(i, 1) for i in visor])
        self.assertEqual([t["triangles"] for t in stats["env_tess"]], [32, 128, 160, 416])   # 4x of the 8, 32, 40, 104 visors

    def test_chief_is_halo_lods_whatever_the_budget(self):
        """User ruling 2026-10-21 (convert_models HALO_LODS): no budget decimates the Chief. lod0 is Halo's low geometry (644 triangles, 653 with the
        weakly wound ones doubled), lod1 its super low (310 / 313); the stats triangles / vertices are those two, the seated Chief gate of
        test_vehicle_draw (was 1423 decimated). The tessellated alternatives and the tier geometries are not part of that count."""
        tag = [t for t in self.m.tags if t.index == 1386][0]
        with mock.patch.dict(cm.BUDGETS, {1386: 1200, -1: 0}, clear=True):
            blob, stats, _ = cm.convert(self.m, tag)
        self.assertEqual((stats["triangles"], stats["vertices"]), (653 + 313, 636 + 507))
        self.assertEqual((stats["env_extra_vertices"], stats["env_extra_triangles"]), (30 + 79 + 103 + 241, 32 + 128 + 160 + 416))   # the 4x only (F-VISOR-4X-CAP)
        rows = part_rows(blob)
        env_off = struct.unpack_from("<I", blob, 80)[0]
        visor_shader = [i for i in range(4) if er.ENV_ENTRY.unpack_from(blob, env_off + 56 * i)[0] == 222][0]
        armor_shader = [i for i in range(4) if er.ENV_ENTRY.unpack_from(blob, env_off + 56 * i)[0] == 43][0]
        visor = [r for r in rows[:5] if r[0] == visor_shader]
        self.assertEqual([r[5] // 3 for r in visor], [8])        # the low geometry's own visor
        armor = [r[5] // 3 for r in rows[:5] if r[0] == armor_shader]
        self.assertEqual(armor, [613, 313])                      # near (low) and far (super low), whole
        self.assertEqual(len(self.tris) // 3, 104)
        self.assertEqual(len(rows), 5 + 1 + 3 * (4 + 1))   # low + super low, its visor's 4x alternative, then medium / high / super high: 4 parts + 1 each (F-VISOR-4X-CAP)

    def test_pole_fade_removes_the_sphere_map_streaks(self):
        """Review 1, defect 1, extended to the tessellations: the real visor meshes from cameras all around and up to 80 degrees above.  A pixel's uv from the
        linear interpolation of the vertex uvs against the uv of the pixel's own reflection vector, times the interpolated fade weight.  The base mesh's worst
        error was 0.64 of the map without the fade, 0.043 with 0.97 / 0.17; each tessellation uses its own narrower fade (POLE_PARAMS) and must stay under the
        acceptance 0.1: measured 0.027 (first) and 0.014 (second)."""
        bary = np.array([(1/3, 1/3, 1/3), (.6, .2, .2), (.2, .6, .2), (.2, .2, .6), (.5, .5, 0), (0, .5, .5), (.5, 0, .5)])
        centre = self.v["p"].astype(np.float64).mean(0)

        def worst(vl, tl, params):
            P = vl["p"].astype(np.float64)
            N = vl["n"].astype(np.float64)
            N /= np.linalg.norm(N, axis=1)[:, None]
            T = np.array(tl).reshape(-1, 3)
            top = 0.0
            for dist in (0.6, 2.0):
                for el in (-30, 30, 60, 80):
                    for az in range(0, 360, 90):
                        a, e = np.radians(az), np.radians(el)
                        E = centre + dist * np.array([np.cos(e) * np.cos(a), np.cos(e) * np.sin(a), np.sin(e)]) - P
                        R = 2 * (N * E).sum(1)[:, None] * N - E
                        uv = er.sphere_uv(R)
                        w = er.pole_fade_with(R, *params) if params else np.ones(len(P))
                        Tf = T[((N * E).sum(1) / np.linalg.norm(E, axis=1))[T].mean(1) > 0.05]
                        iuv = np.einsum("bj,kjc->kbc", bary, uv[Tf])
                        iw = w[Tf] @ bary.T
                        true = er.sphere_uv((np.einsum("bj,kjc->kbc", bary, R[Tf])).reshape(-1, 3)).reshape(len(Tf), len(bary), 2)
                        top = max(top, float((np.abs(iuv - true).max(2) * iw).max())) if len(Tf) else top
            return top
        for level in (0, 1, 2):
            vl, tl = (self.v, self.tris) if level == 0 else er.subdivide(self.v, self.tris, level)
            with self.subTest(mesh=level):
                self.assertGreater(worst(vl, tl, None), 0.3)                          # the defect is real on every mesh (measured 0.64, 0.61, 0.65)
                self.assertLess(worst(vl, tl, er.POLE_PARAMS[level]), 0.1)           # fixed with that mesh's fade

    def test_vertex_mask_beats_a_constant(self):
        soso_node = self.src[0]
        red = er.reflection_mask(self.m, soso_node)
        uv = self.v["uv"].astype(np.float64) / 32767.0
        vm = er.fit_vertex_mask(red, uv, self.tris)
        rms, _, const_rms, texels = er.mask_fit_error(red, uv, self.tris, vm)
        self.assertGreater(texels, 1000)
        self.assertLess(rms, 0.5 * const_rms)   # measured 36.8 against 97.5 (0..255)
        self.assertEqual(int(texels), 1830)

    def test_tessellation_follows_the_visor_mask_and_the_whole_pass(self):
        """The oracle numbers of the upgrade (env_reflect.py upgrade prints the full sweep; this is a third of it): the mask fit and the whole pass error,
        OpenCE's per pixel result on the base mesh against this port on each mesh.  Measured on the full sweep: mask fit rms 36.8 / 20.7 / 13.5, whole pass
        rms 10.44 / 4.90 / 3.18."""
        soso_node, cube = self.src
        faces = er.read_cube(self.m, cube.node["bitmap data"][0])
        red = er.reflection_mask(self.m, soso_node)
        us, vs = self.model.node["base map u scale"] or 1.0, self.model.node["base map v scale"] or 1.0
        centre = self.v["p"].astype(np.float64).mean(0)
        cams = er.camera_sweep(centre, (0.4, 1.6), (-30, 30, 80), (0, 120, 240))
        base = er.mesh_arrays(self.v, us, vs, soso_node)
        refs = [er.reference_image(faces, soso_node, base, self.tris, red, c, t) for c, t in cams]
        tex = er.bake_sphere(faces, 128)
        rms, fit = [], []
        for level in (0, 1, 2):
            vl, tl = (self.v, self.tris) if level == 0 else er.subdivide(self.v, self.tris, level)
            uv = vl["uv"].astype(np.float64) / 32767.0 * np.array([us * soso_node["map u scale"], vs * soso_node["map v scale"]])
            vm = er.fit_vertex_mask(red, uv, tl)
            fit.append(er.mask_fit_error(red, uv, tl, vm)[0])
            mesh = er.mesh_arrays(vl, us, vs, soso_node)
            res = er.error_summary([(ref, er.port_image(tex, soso_node, mesh, tl, vm, c, t, pole="fade", fade=er.POLE_PARAMS[level])[0], cover)
                                    for (c, t), (ref, cover) in zip(cams, refs)])
            rms.append(res["rms"])
        self.assertLess(fit[1], 0.7 * fit[0])
        self.assertLess(fit[2], 0.8 * fit[1])
        self.assertGreater(rms[0], 7.0)
        self.assertLess(rms[1], 0.65 * rms[0])      # the first tessellation halves the error
        self.assertLess(rms[2], rms[1])
        self.assertLess(rms[2], 5.0)

    def test_armor_mask_and_whole_pass(self):
        """The armor reflection on the Chief's lod0 (Halo's low geometry since 2026-10-21; the numbers below were measured on the 1200 budget version): the soso values, the per vertex mask, and the whole pass against OpenCE's per pixel result on the same
        mesh.  Measured on the full sweep (48 cameras): mask fit rms 29.9 (sampled at the vertex 48.8, best constant 58.6), whole pass rms 12.1 against
        22.0 for a constant mask; the mapping alone (exact mask) 7.1."""
        tag = [t for t in self.m.tags if t.index == 1386][0]
        with mock.patch.dict(cm.BUDGETS, {1386: 1200, -1: 0}, clear=True):
            _, _, (Va, Ia, parts) = cm.convert(self.m, tag)
        shader = tag.node["shaders"][2]["shader"]
        self.assertEqual(shader.path, er.ARMOR)
        soso_node, cube = er.shader_env_source(shader)
        self.assertEqual((cube.index, soso_node["perpendicular brightness"], soso_node["parallel brightness"]), (43, 1.0, 1.0))
        self.assertEqual(tuple(soso_node["perpendicular tint color"]), tuple(soso_node["parallel tint color"]))   # no fresnel term: the colour is flat
        part = [p for p in parts if p[0] == 2][0]
        v = Va[part[2]:part[2] + part[3]]
        tris = Ia[part[4]:part[4] + part[5]].astype(np.int64).tolist()
        self.assertEqual(len(tris) // 3, 613)   # Halo's low armor part, whole
        red = er.reflection_mask(self.m, soso_node)
        us, vs = tag.node["base map u scale"] or 1.0, tag.node["base map v scale"] or 1.0
        uv = v["uv"].astype(np.float64) / 32767.0 * np.array([us * soso_node["map u scale"], vs * soso_node["map v scale"]])
        stored = v["pad"]                       # the converter's own bytes
        self.assertGreater(len(set(stored.tolist())), 20)    # a real mask, not a flat 255
        rms, _, const_rms, texels = er.mask_fit_error(red, uv, tris, stored)
        self.assertGreater(texels, 100000)
        self.assertLess(rms, 0.65 * const_rms)   # Halo's low armor (636 vertices): 37.3 against 59.3; the 1200 budget mesh was 29.9 against 58.6
        faces = er.read_cube(self.m, cube.node["bitmap data"][0])
        tex = er.bake_sphere(faces, 128)
        centre = (v["p"].min(0) + v["p"].max(0)) / 2
        cams = er.camera_sweep(centre, (0.8, 1.6), (10, 40), (0, 120, 240))
        mesh = er.mesh_arrays(v, us, vs, soso_node)
        const_value = int(round(er.triangle_texels(uv, tris, red)[2].mean()))
        got, const = [], []
        for c, t in cams:
            ref, cover = er.reference_image(faces, soso_node, mesh, tris, red, c, t)
            got.append((ref, er.port_image(tex, soso_node, mesh, tris, stored, c, t)[0], cover))
            const.append((ref, er.port_image(tex, soso_node, mesh, tris, np.full(len(stored), const_value, np.uint8), c, t)[0], cover))
        a, b = er.error_summary(got, 200), er.error_summary(const, 200)
        self.assertLess(a["rms"], 16.0)
        self.assertLess(a["rms"], 0.75 * b["rms"])

    def test_vram_of_the_sphere_maps(self):
        """VRAM per map the runtime uploads: the 128 px sphere with its chain (docs "VRAM"): 43,696 B each; a 256 px one would be 174,768 B."""
        import convert_bitmaps as cbm

        def chain_bytes(side):
            return 2 * sum((side >> k) ** 2 for k in range(side.bit_length())) + 6
        self.assertEqual(chain_bytes(128), 43696)
        self.assertEqual(chain_bytes(256), 174768)
        self.assertEqual(chain_bytes(128), len(cbm.raw_encode([cbm.pack_pixels(np.asarray(l), cbm.FMT_565) for l in
                                                               cbm.mip_chain(er.sphere_for_tag(self.m, self.tag), 128)])))


if __name__ == "__main__":
    unittest.main()

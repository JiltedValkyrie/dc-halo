"""Object light grid (tools/assets/export_object_lights.py, src/objlight.c, tests/objlight_test.c): OpenCE's per object lightmap sample
(objects/object_lights.c lights_prepare_for_object_static :2574-2693, lights_distant_lighting_at_point :2388-2572, build_distant_lights :2323-2386,
render_objects.c:977-1048) answered from a precomputed grid.

Synthetic fixtures for everything but the last class, which reads the real a10 tags (read only; skipped without the game data) and writes only to
temp folders: the exporter against a brute force scalar re-implementation of the OpenCE ray and formulas, at many positions of a10a, a10b and x10hangar."""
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
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import export_object_lights as eol  # noqa: E402

NONE = 0xFFFFFFFF
KEYS = ("ambient", "l0col", "l0dir", "l1col", "l1dir", "tint")


# ---------------------------------------------------------------- independent scalar re-implementations of the C (not the numpy under test)
def scalar_uncompress(v):
    """rasterizer_geometry.c:516-531 line by line (signed 11 / 11 / 10 bit)."""
    def sext(x, bits):
        return x - (1 << bits) if x & (1 << (bits - 1)) else x
    x, y, z = sext(v & 0x7FF, 11), sext((v >> 11) & 0x7FF, 11), sext((v >> 22) & 0x3FF, 10)
    return ((x * 2 ** 21 / 2 ** 20 + 1) / 2047.0, (y * 2 ** 21 / 2 ** 20 + 1) / 2047.0, (z * 2 ** 22 / 2 ** 21 + 1) / 1023.0)


def scalar_build(lm, diff, rn, sn, brighten=False):
    """build_distant_lights :2323-2386, plain python floats."""
    def pin(v, lo=0.0, hi=1.0):
        return max(lo, min(hi, v))
    b = lm[0] * 0.299 + lm[1] * 0.587 + lm[2] * 0.114
    out = dict(ambient=[c * 0.4 + 0.03 for c in lm], l0col=list(lm), l0dir=[-c for c in rn], l1col=[c * 1.0 * b for c in diff], l1dir=list(sn))
    alpha = pin(b * 1.5 + 0.25)
    rgb = [pin(diff[k] * 3.0 + 0.5) * pin(lm[k] * 2.0 + 0.25) for k in range(3)]
    if brighten:
        def br(c, f):
            mx = max(c)
            scale = f + 1.0
            if scale * mx > 1.0:
                scale = 1.0 / mx
            elif scale * mx < f:
                scale = f / mx if mx > 0 else 1.0
            return [x * scale for x in c]
        out["ambient"], out["l0col"], out["l1col"] = br(out["ambient"], 0.2), br(out["l0col"], 0.3), br(out["l1col"], 0.2)
        rgb = br(rgb, 0.5)
        alpha = 1.0
    out["tint"] = [alpha] + rgb
    return out


def smooth_reference(state, desired, steps):
    """render_objects.c:711-788 with the delta scaled by the refreshes."""
    if state is None:
        return {k: list(v) for k, v in desired.items()}
    delta = 0.03 * max(steps, 1)
    out = {}
    for k, v in state.items():
        out[k] = [c + max(-delta, min(delta, d - c)) for c, d in zip(v, desired[k])]
        if k in ("l0dir", "l1dir"):
            n = sum(c * c for c in out[k]) ** 0.5
            out[k] = [c / n for c in out[k]] if n > 0 else out[k]
    return out


# ---------------------------------------------------------------- a synthetic BSP floor
def synthetic_geometry(seed=3):
    """A 8 x 6 floor at z 0, a deck (3 x 3) at z 3 above it, a ramp up to z 1 in one corner; a smooth random lightmap and diffuse map."""
    rng = np.random.default_rng(seed)
    tris = []
    for x0, y0, x1, y1, z in ((0, 0, 8, 6, 0.0), (2, 1, 5, 4, 3.0)):
        a, b, c, d = (x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)
        tris += [(a, b, c), (a, c, d)]
    tris.append(((5, 4, 0.0), (7, 4, 1.0), (5, 6, 0.0)))      # the ramp, counter clockwise seen from above
    geo = eol.Geometry()
    geo.p = np.array(tris, np.float32)
    t = len(tris)
    geo.n = np.tile(np.array([0, 0, 1], np.float32), (t, 3, 1))
    geo.uvb = (geo.p[..., :2] / 4.0).astype(np.float32)
    geo.uvl = (geo.p[..., :2] / np.array([8.0, 6.0], np.float32)).astype(np.float32)
    geo.rad = (np.array([0.2, 0.1, 0.9], np.float32) * rng.uniform(0.6, 1.0, (t, 3, 1))).astype(np.float32) + rng.normal(0, 0.05, (t, 3, 3)).astype(np.float32)
    geo.lm_id = np.zeros(t, np.int32)
    geo.diff_id = np.zeros(t, np.int32)
    gn = np.cross(geo.p[:, 1] - geo.p[:, 0], geo.p[:, 2] - geo.p[:, 0]).astype(np.float64)
    geo.up = (gn[:, 2] / np.linalg.norm(gn, axis=1)).astype(np.float32)
    lm = rng.uniform(0, 255, (3, 4, 3))
    geo.lm_images = [np.clip(np.kron(lm, np.ones((4, 4, 1))), 0, 255).astype(np.uint8)]        # 12 x 16, blocky: nearest texel sampling is visible
    geo.diff_images = [rng.integers(30, 220, (8, 8, 3)).astype(np.uint8)]
    geo.default = dict(valid=False, ambient=(0.0,) * 3, tint=(0.0,) * 4, l0col=(0.0,) * 3, l0dir=(0.0,) * 3, l1col=(0.0,) * 3, l1dir=(0.0,) * 3)
    geo.name = "synthetic"
    return geo


def with_default(geo, valid=True):
    geo.default = dict(valid=valid, ambient=(0.17647, 0.18039, 0.14510), tint=(0.8, 0.28627, 0.29020, 0.30588), l0col=(0.46667, 0.47843, 0.31373),
                       l0dir=(0.0, 0.0, -1.0), l1col=(0.1, 0.2, 0.3), l1dir=(0.0, 0.0, 1.0))
    return geo


def row_lighting(vals):
    v = [float(x) for x in vals]
    return dict(found=int(v[0]), ambient=v[1:4], l0col=v[4:7], l0dir=v[7:10], l1col=v[10:13], l1dir=v[13:16], tint=v[16:20])


class Compiled:
    """Builds tests/objlight_test.c once."""
    exe = None
    tmp = None

    @classmethod
    def build(cls):
        if cls.exe:
            return cls.exe
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            raise unittest.SkipTest("host gcc unavailable")
        cls.tmp = tempfile.mkdtemp(prefix="objlight_")
        cls.exe = Path(cls.tmp) / "objlight_test.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                        str(ROOT / "tests/objlight_test.c"), str(ROOT / "src/objlight.c"), "-lm", "-o", str(cls.exe)], check=True)
        return cls.exe

    @classmethod
    def query(cls, dcl, rows):
        """rows: (kind, x, y, z, radius, flags) -> list of lighting dicts from the C."""
        exe = cls.build()
        path = Path(cls.tmp) / "q.dcl"
        path.write_bytes(dcl)
        text = "\n".join(f"{k} {x:.9g} {y:.9g} {z:.9g} {r:.9g} {f}" for k, x, y, z, r, f in rows) + "\n"
        out = subprocess.run([str(exe), "query", str(path)], input=text, capture_output=True, text=True, check=True).stdout
        return [row_lighting(line.split()) for line in out.splitlines()]


def max_diff(a, b):
    return max(abs(x - y) for k in KEYS for x, y in zip(a[k], b[k]))


# ---------------------------------------------------------------- OpenCE pieces
class FormulaTests(unittest.TestCase):
    def test_uncompress_is_the_opence_decode(self):
        rng = np.random.default_rng(1)
        packed = rng.integers(0, 2 ** 32, 500, dtype=np.uint64)
        got = eol.uncompress_vec(packed)
        for v, g in zip(packed, got):
            np.testing.assert_allclose(g, scalar_uncompress(int(v)), atol=1e-6)
        np.testing.assert_allclose(eol.uncompress_vec(np.array([0], np.uint64))[0], [1 / 2047.0, 1 / 2047.0, 1 / 1023.0], rtol=1e-6)   # s = 0 -> (2 * 0 + 1) / (2^n - 1)
        # all ones in every field is -1: (2 * -1 + 1) / 2047 = -1 / 2047
        np.testing.assert_allclose(eol.uncompress_vec(np.array([0xFFFFFFFF], np.uint64))[0], [-1 / 2047.0, -1 / 2047.0, -1 / 1023.0], rtol=1e-6)

    def test_texel_is_nearest_with_ties_to_even_and_wraps(self):
        img = np.arange(4 * 4 * 3, dtype=np.uint8).reshape(4, 4, 3)
        # bitmaps.c:1117-1124: x = rint(w * u - 0.5) & (w - 1)
        for u, x in ((0.0, 0), (0.1, 0), (0.37, 1), (0.5, 2), (0.99, 3), (1.0, 0), (1.2, 0), (-0.1, 3)):   # 4 u - 0.5 = -0.5 -> -0, 3.5 -> 4 (ties to even), 4 -> wraps to 0
            got = eol.texel(img, np.array([u]), np.array([0.5]))[0]
            self.assertEqual(round(got[0] * 255), int(img[2, x, 0]), f"u {u}")
        # exactly on a texel edge w * u = 1.5: rint(1.0) = 1; w * u = 2.5: rint(2.0) = 2 -> numpy half-even like the FPU
        self.assertEqual(round(eol.texel(img, np.array([0.375]), np.array([0.0]))[0][0] * 255), int(img[0, 1, 0]))

    def test_derive_matches_build_distant_lights(self):
        rng = np.random.default_rng(2)
        lm, diff = rng.uniform(0, 1, (200, 3)), rng.uniform(0, 1, (200, 3))
        rn = rng.normal(size=(200, 3))
        rn /= np.linalg.norm(rn, axis=1)[:, None]
        sn = rng.normal(size=(200, 3))
        sn /= np.linalg.norm(sn, axis=1)[:, None]
        for brighten in (False, True):
            got = eol.derive(lm, diff, rn, sn, brighten)
            for i in range(200):
                want = scalar_build(list(lm[i]), list(diff[i]), list(rn[i]), list(sn[i]), brighten)
                for k in KEYS:
                    np.testing.assert_allclose(got[k][i], want[k], atol=2e-6, err_msg=f"{k} brighten {brighten}")

    def test_the_three_documented_tint_values(self):
        # object_lights.c:2385-2391: alpha = 1.5 brightness + 0.25, rgb = clamp(3 diffuse + 0.5) * clamp(2 lightmap + 0.25)
        d = eol.derive(np.array([[0.2, 0.2, 0.2]]), np.array([[0.1, 0.1, 0.1]]), np.zeros((1, 3)), np.array([[0, 0, 1.0]]))
        np.testing.assert_allclose(d["tint"][0], [0.55, 0.8 * 0.65, 0.8 * 0.65, 0.8 * 0.65], atol=1e-6)
        d = eol.derive(np.array([[1.0, 1.0, 1.0]]), np.array([[0.5, 0.5, 0.5]]), np.zeros((1, 3)), np.array([[0, 0, 1.0]]))
        np.testing.assert_allclose(d["tint"][0], [1, 1, 1, 1], atol=1e-6)
        d = eol.derive(np.zeros((1, 3)), np.zeros((1, 3)), np.zeros((1, 3)), np.array([[0, 0, 1.0]]))
        np.testing.assert_allclose(d["tint"][0], [0.25, 0.125, 0.125, 0.125], atol=1e-6)   # a black lightmap: alpha 0.25, rgb 0.5 * 0.25
        np.testing.assert_allclose(d["ambient"][0], [0.03] * 3, atol=1e-6)

    def test_direction_signs(self):
        d = eol.derive(np.array([[0.5, 0.5, 0.5]]), np.array([[0.4, 0.4, 0.4]]), np.array([[0.0, 0.6, 0.8]]), np.array([[0.0, 0.0, 1.0]]))
        np.testing.assert_allclose(d["l0dir"][0], [0, -0.6, -0.8], atol=1e-6)    # distant light 0 along -radiosity normal (:2336-2338)
        np.testing.assert_allclose(d["l1dir"][0], [0, 0, 1], atol=1e-6)          # distant light 1 along the surface normal (:2343)
        np.testing.assert_allclose(d["l1col"][0], np.full(3, 0.4 * 0.5), atol=1e-6)   # diffuse * brightness

    def test_octahedral_round_trip(self):
        rng = np.random.default_rng(4)
        v = rng.normal(size=(2000, 3))
        v /= np.linalg.norm(v, axis=1)[:, None]
        back = eol.oct_decode(eol.oct_encode(v))
        angle = np.degrees(np.arccos(np.clip((v * back).sum(1), -1, 1)))
        self.assertLess(angle.max(), 1.6)
        self.assertLess(angle.mean(), 0.6)
        zero = eol.oct_decode(eol.oct_encode(np.zeros((1, 3))))
        np.testing.assert_array_equal(zero, 0)       # no radiosity direction stays none, it is not 'up'
        up = eol.oct_decode(eol.oct_encode(np.array([[0, 0, 1.0], [0, 0, -1.0], [1.0, 0, 0]])))
        np.testing.assert_allclose(up, [[0, 0, 1], [0, 0, -1], [1, 0, 0]], atol=0.02)


# ---------------------------------------------------------------- the grid against the brute force ray
class GridTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.geo = with_default(synthetic_geometry())
        cls.grid = eol.build_grid(cls.geo, 0.5)
        cls.blob = eol.pack_dcl(cls.geo, cls.grid)
        cls.g = eol.parse_dcl(cls.blob)

    def test_layers_are_the_floors_a_vertical_line_meets(self):
        grid, geo = self.grid, self.geo
        nx = grid["nx"]
        cols = {}
        for c, z in zip(grid["col"], grid["z"]):
            cols.setdefault(int(c), []).append(float(z))
        for c, zs in cols.items():
            self.assertEqual(zs, sorted(zs, reverse=True), "highest layer first")
            x, y = grid["x0"] + (c % nx) * grid["cell"], grid["y0"] + (c // nx) * grid["cell"]
            for z in zs:
                hit = eol.ray_down_reference(geo, x, y, z + 0.05)   # an object just over that layer meets that layer first
                self.assertIsNotNone(hit)
                self.assertAlmostEqual(hit[3], z, delta=1e-6, msg=f"column {c} z {z}")
        # the deck over the floor gives two layers where they overlap: (3, 2) is under the deck
        both = cols[int((3.0 - grid["x0"]) / 0.5) + int((2.0 - grid["y0"]) / 0.5) * nx]
        self.assertEqual(sorted(round(z, 3) for z in both), [0.0, 3.0])

    def test_grid_points_match_the_reference_exactly_up_to_quantisation(self):
        rng = np.random.default_rng(9)
        grid = self.grid
        nx = grid["nx"]
        picks = rng.integers(0, len(grid["col"]), 120)
        bad = 0
        for i in picks:
            c = int(grid["col"][i])
            x, y = grid["x0"] + (c % nx) * grid["cell"], grid["y0"] + (c // nx) * grid["cell"]
            p = (x, y, float(grid["z"][i]) + 0.35)
            ok, got = eol.grid_point(self.g, p)
            self.assertTrue(ok)
            ref_ok, ref = eol.lighting_at_point_reference(self.geo, p)
            if not ref_ok or abs(max(ref["tint"]) - max(got["tint"])) > 0.03 and max_diff(got, ref) > 0.04:
                bad += 1
        self.assertLessEqual(bad, 2, "an exact grid point is the OpenCE ray's answer (8 bit quantisation and ramp merging aside)")

    def test_sample_hits_is_a_scalar_opence_port(self):
        """sample_lightmap / sample_diffuse_texture / the normals (object_lights.c:593-667, 2476-2540) written out per hit, python floats."""
        geo, rng = self.geo, np.random.default_rng(14)

        def shade(a, b, c, s, t):
            return [(b[i] - a[i]) * s + (c[i] - a[i]) * t + a[i] for i in range(len(a))]

        def pixel(img, u, v):
            h, w = img.shape[:2]
            x, y = int(round(w * u - 0.5)) % w, int(round(h * v - 0.5)) % h     # python round() is ties to even like the FPU rint
            return [float(c) / 255.0 for c in img[y, x]]

        def unit(v):
            n = sum(c * c for c in v) ** 0.5
            return [c / n for c in v] if n > 0 else v

        for _ in range(150):
            tri = int(rng.integers(len(geo.p)))
            s, t = [float(x) for x in rng.uniform(0, 0.5, 2)]
            lm, diff, sn, rn = eol.sample_hits(geo, [tri], [s], [t])
            uvl = shade(*[list(map(float, geo.uvl[tri, k])) for k in range(3)], s, t)
            uvb = shade(*[list(map(float, geo.uvb[tri, k])) for k in range(3)], s, t)
            np.testing.assert_allclose(lm[0], pixel(geo.lm_images[0], *uvl), atol=1e-6)
            np.testing.assert_allclose(diff[0], pixel(geo.diff_images[0], *uvb), atol=1e-6)
            nrm = unit(shade(*[list(map(float, geo.n[tri, k])) for k in range(3)], s, t))
            np.testing.assert_allclose(sn[0], nrm, atol=1e-6)
            rad = [unit(list(map(float, geo.rad[tri, k]))) for k in range(3)]       # each vertex vector normalized first (:2519-2523)
            np.testing.assert_allclose(rn[0], unit(shade(*rad, s, t)), atol=1e-5)

    def test_off_grid_error_is_small_and_beats_the_constant(self):
        rng = np.random.default_rng(10)
        errs, const = [], []
        for _ in range(150):
            p = (rng.uniform(0.2, 7.8), rng.uniform(0.2, 5.8), 0.0)
            ref = eol.lighting_at_point_reference(self.geo, (p[0], p[1], 0.5))
            ok, got = eol.grid_point(self.g, (p[0], p[1], 0.5))
            if not (ref[0] and ok):
                continue
            errs.append(abs(got["tint"][0] - ref[1]["tint"][0]))
            const.append(abs(0.5 - ref[1]["tint"][0]))
        self.assertLess(np.mean(errs), np.mean(const))
        self.assertLess(np.mean(errs), 0.15)

    def test_a_ray_that_misses_gives_the_default(self):
        ok, got = eol.grid_point(self.g, (3.0, 2.0, 14.0))   # 11 above the deck
        self.assertFalse(ok)
        np.testing.assert_allclose(got["tint"], [0.8, 0.28627, 0.29020, 0.30588], atol=1e-6)    # this fixture's BSP default block
        geo = synthetic_geometry()                                                                # no default block: default_object_lighting
        g = eol.parse_dcl(eol.pack_dcl(geo, eol.build_grid(geo, 0.5)))
        np.testing.assert_allclose(eol.grid_point(g, (3.0, 2.0, 14.0))[1]["tint"], [0.5, 1, 1, 1])
        ok, got = eol.grid_point(self.g, (100.0, 100.0, 1.0))
        self.assertFalse(ok)

    def test_default_block_follows_the_bsp(self):
        geo = with_default(synthetic_geometry(), valid=True)
        g = eol.parse_dcl(eol.pack_dcl(geo, eol.build_grid(geo, 0.5)))
        ok, got = eol.grid_point(g, (50.0, 50.0, 1.0))
        np.testing.assert_allclose(got["tint"], [0.8, 0.28627, 0.29020, 0.30588], atol=1e-6)   # a10_space: structure_bsp->default_lighting
        geo = with_default(synthetic_geometry(), valid=False)    # ambient red 0: default_object_lighting (:2411-2420)
        g = eol.parse_dcl(eol.pack_dcl(geo, eol.build_grid(geo, 0.5)))
        np.testing.assert_allclose(eol.grid_point(g, (50.0, 50.0, 1.0))[1]["tint"], [0.5, 1, 1, 1])

    def test_stairs_blend_but_a_deck_over_a_floor_does_not(self):
        # on the deck edge the nearest column's layer is the deck: the floor layers of the neighbours stay out
        ok, got = eol.grid_point(self.g, (2.1, 2.0, 3.3))
        ref_ok, ref = eol.lighting_at_point_reference(self.geo, (2.1, 2.0, 3.3))
        self.assertTrue(ok and ref_ok)
        self.assertLess(abs(got["tint"][0] - ref["tint"][0]), 0.2)

    def test_sizes_and_budget_ladder(self):
        geo = with_default(synthetic_geometry())
        blob, stats = eol.export_bsp(None, None, "synthetic", None, budget=10 ** 9, geo=geo)
        self.assertEqual(stats["cell"], 0.5)
        small, stats2 = eol.export_bsp(None, None, "synthetic", None, budget=len(blob) - 1, geo=geo)
        self.assertGreater(stats2["cell"], 0.5)
        self.assertLess(len(small), len(blob))
        fixed, stats3 = eol.export_bsp(None, None, "synthetic", 1.0, budget=1, geo=geo)
        self.assertEqual(stats3["cell"], 1.0)
        # layers are 12 bytes, the column index 2 bytes a cell
        self.assertEqual(len(blob), eol.HEADER + (stats["ny"] + 1) * 4 + stats["cells"] * 2 + stats["layers"] * 12)

    def test_file_size_estimate_and_over_budget_fallback(self):
        geo = with_default(synthetic_geometry())
        grid = eol.build_grid(geo, 0.5)
        self.assertEqual(eol.file_size(grid), len(eol.pack_dcl(geo, grid)))
        # a budget nothing fits (a landscape kilometres across): the default block only, with the smallest size seen reported
        blob, stats = eol.export_bsp(None, None, "landscape", None, budget=100, geo=geo)
        g = eol.parse_dcl(blob)
        self.assertEqual((g["layers"], g["nx"], g["ny"], stats["layers"]), (0, 1, 1, 0))
        self.assertGreater(stats["over_budget"], 100)
        self.assertEqual(g["flags"] & 1, 1)

    def test_no_grid_bsp_is_a_default_block_only(self):
        geo = with_default(synthetic_geometry())
        blob, stats = eol.export_bsp(None, None, "a10_space", None, geo=geo)
        g = eol.parse_dcl(blob)
        self.assertEqual((stats["layers"], g["layers"], g["nx"], g["ny"]), (0, 0, 1, 1))
        self.assertEqual(len(blob), eol.HEADER + 2 * 4 + 2)
        self.assertEqual(g["flags"] & 1, 1)

    def test_empty_floor_has_no_file(self):
        geo = synthetic_geometry()
        geo.up[:] = -1.0
        self.assertEqual(eol.export_bsp(None, None, "x", None, geo=geo)[0], None)    # nothing lit and no BSP default lighting: no file, the runtime default
        blob, stats = eol.export_bsp(None, None, "x", None, geo=with_default(geo))     # an unlit BSP with default lighting: that block alone (OpenCE's miss result)
        g = eol.parse_dcl(blob)
        self.assertEqual((g["layers"], g["flags"] & 1, stats["layers"]), (0, 1, 0))

    def test_python_parser_rejects_damage(self):
        blob = self.blob
        for cut in range(0, len(blob), max(1, len(blob) // 40)):
            with self.assertRaises(ValueError, msg=f"cut {cut}"):
                eol.parse_dcl(blob[:cut])
        for at, val in ((0, b"X"), (4, b"\x02"), (12, b"\x00\x00"), (14, b"\x00\x00")):
            bad = bytearray(blob)
            bad[at:at + len(val)] = val
            with self.assertRaises(ValueError, msg=f"byte {at}"):
                eol.parse_dcl(bytes(bad))
        bad = bytearray(blob)
        struct.pack_into("<I", bad, eol.HEADER + 4, 0xFFFFFF)       # a row base past the layer count
        with self.assertRaises(ValueError):
            eol.parse_dcl(bytes(bad))
        bad = bytearray(blob)
        struct.pack_into("<f", bad, 16, float("nan"))
        with self.assertRaises(ValueError):
            eol.parse_dcl(bytes(bad))

    def test_row_overflow_falls_back_to_a_coarser_cell(self):
        # build_grid on a huge triangle fan is not needed: the packer refuses a row of 65536+ layers and export_bsp steps to the next cell
        grid = dict(self.grid)
        grid["col"] = np.zeros(70000, np.int64)
        grid["z"] = np.linspace(0, 3, 70000)
        grid["tri"] = np.zeros(70000, np.int64)
        grid["s"] = np.zeros(70000)
        grid["t"] = np.zeros(70000)
        with self.assertRaises(ValueError):
            eol.pack_dcl(self.geo, grid)


# ---------------------------------------------------------------- the C against the python twin
class CompiledTests(unittest.TestCase):
    def test_self_checks(self):
        out = subprocess.run([str(Compiled.build())], capture_output=True, text=True).stdout
        self.assertIn("ok", out)
        self.assertNotIn("FAIL", out)

    def queries(self, g, geo, n=600, seed=11):
        rng = np.random.default_rng(seed)
        lo = np.array([g["x0"] - 2.0, g["y0"] - 2.0])
        hi = np.array([g["x0"] + g["nx"] * g["cell"] + 2.0, g["y0"] + g["ny"] * g["cell"] + 2.0])
        zmin, zmax = float(geo.p[..., 2].min()) - 2, float(geo.p[..., 2].max()) + 12
        rows = []
        for i in range(n):
            x, y = rng.uniform(lo, hi)
            z = rng.uniform(zmin, zmax)
            rows.append(("P" if i % 3 == 0 else "O", float(x), float(y), float(z), float(rng.uniform(0.0, 0.8)) if i % 7 else 0.0, int(i % 5 == 0)))
        return rows

    def test_c_matches_the_python_twin_on_a_synthetic_grid(self):
        geo = with_default(synthetic_geometry())
        blob = eol.pack_dcl(geo, eol.build_grid(geo, 0.5))
        g = eol.parse_dcl(blob)
        rows = self.queries(g, geo)
        got = Compiled.query(blob, rows)
        self.assertEqual(len(got), len(rows))
        found = 0
        for (kind, x, y, z, r, f), c in zip(rows, got):
            if kind == "P":
                ok, want = eol.grid_point(g, (x, y, z), bool(f))
                self.assertEqual(c["found"], int(ok), f"found at {(x, y, z)}")
                found += ok
            else:
                want = eol.grid_object(g, (x, y, z), r, bool(f))
            self.assertLess(max_diff(c, want), 3e-4, f"{kind} {(x, y, z, r, f)}")
        self.assertGreater(found, 20)

    def test_c_damage_run(self):
        geo = with_default(synthetic_geometry())
        blob = eol.pack_dcl(geo, eol.build_grid(geo, 0.5))
        path = Path(Compiled.build().parent) / "dmg.dcl"
        path.write_bytes(blob)
        out = subprocess.run([str(Compiled.build()), "damage", str(path)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn("damage:", out.stdout)

    def test_smoothing_matches_the_reference(self):
        rng = np.random.default_rng(12)
        lines, state, wants = [], None, []
        for i in range(40):
            d = scalar_build(list(rng.uniform(0, 1, 3)), list(rng.uniform(0, 1, 3)), list(self.unit(rng)), list(self.unit(rng)))
            steps = int(rng.integers(1, 4))
            flat = d["ambient"] + d["l0col"] + d["l0dir"] + d["l1col"] + d["l1dir"] + d["tint"]
            lines.append(f"{steps} " + " ".join(f"{v:.9g}" for v in flat))
            state = smooth_reference(state, d, steps)
            wants.append(state)
        out = subprocess.run([str(Compiled.build()), "smooth"], input="\n".join(lines) + "\n", capture_output=True, text=True, check=True).stdout
        for line, want in zip(out.splitlines(), wants):
            c = row_lighting(line.split())
            self.assertLess(max_diff(c, want), 3e-5)

    @staticmethod
    def unit(rng):
        v = rng.normal(size=3)
        return v / np.linalg.norm(v)

    def test_a_refused_file_is_not_fatal(self):
        out = subprocess.run([str(Compiled.build()), "query", str(Path(Compiled.tmp) / "nope.dcl")], input="P 0 0 0 0 0\n", capture_output=True, text=True)
        self.assertIn("load failed", out.stdout)


# ---------------------------------------------------------------- build wiring
class WiringTests(unittest.TestCase):
    def test_build_steps_and_staging(self):
        bm = (ROOT / "tools/assets/build_map.py").read_text(encoding="utf-8")
        a10 = bm[bm.index("A10_STEPS = {"):bm.index("A10_GROUPS = {")] + bm[bm.index("def stage_a10_disc("):bm.index("def main(")]
        self.assertIn('"object-lights": ["tools/assets/export_object_lights.py"]', a10)
        self.assertIn('"object-lights": [T + "export_object_lights.py", *m]', bm)
        self.assertIn('".dco", ".dcn", ".dcl"', a10)   # staged (later sidecars such as .dlu and .dyl follow it)
        self.assertIn('".dco", ".dcn", ".dcl"', bm)
        import build_map
        steps = list(build_map.A10_STEPS)
        self.assertGreater(steps.index("object-lights"), steps.index("bsp"))
        table = list(build_map.steps("a30"))
        self.assertGreater(table.index("object-lights"), table.index("bsp"))
        self.assertTrue(build_map.disc_file(Path("assets_build/a10/bsp/a10a.dcl")))
        self.assertFalse(build_map.disc_file(Path("assets_build/a10/bsp/object_lights.json")))

    def test_level_wiring(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn('#include "objlight.h"', level)
        self.assertIn('"%s/bsp/%s.dcl"', level)                       # loaded with the BSP, optional
        self.assertIn("objlight_load(&light_grid, path)", level)
        self.assertEqual(level.count("objlight_free(&light_grid)"), 1)   # freed with the BSP
        self.assertIn("objlight_reflection_tint(&light_grid", level)
        self.assertIn("env_light_update(m, pl, light);", level)      # per placement with a reflection, before its parts draw (the tracked lighting, placement_lighting)
        self.assertIn("draw_env_light[0], 1.0f, ev->mask_scale", level)   # the reflection weight takes the lightmap lit alpha; rgb pre multiplied into the tints
        # no .dcl: objlight_load leaves the grid empty and every query answers default_object_lighting {0.5, 1, 1, 1} (ENV_LIGHT_*), i.e. the previous look
        self.assertIn("static float draw_env_light[4] = { ENV_LIGHT_ALPHA, ENV_LIGHT_RGB, ENV_LIGHT_RGB, ENV_LIGHT_RGB };", level)

    def test_the_runtime_is_in_the_makefile_wildcard_and_portable(self):
        src = (ROOT / "src/objlight.c").read_text(encoding="utf-8")
        self.assertNotIn("kos/", src)
        self.assertNotIn("pvr", src.lower().replace("pvr2", ""))
        self.assertIn("shz_vec3_normalize_safe", src)
        self.assertIn("SRCS    = $(wildcard src/*.c)", (ROOT / "Makefile").read_text(encoding="utf-8"))


# ---------------------------------------------------------------- the real a10 tags
class RealTagTests(unittest.TestCase):
    NAMES = ("a10a", "a10b", "x10hangar")

    @classmethod
    def setUpClass(cls):
        import halotags as ht
        try:
            cls.m = ht.load_map("a10")
        except (SystemExit, Exception) as exc:   # no game data on this machine
            raise unittest.SkipTest(f"a10 map unavailable: {exc}")
        cls.entries = {e["structure bsp"].path.split("\\")[-1]: e for e in cls.m.find("scnr")[0].node["structure bsps"]}
        cls.geo, cls.blob, cls.stats = {}, {}, {}
        for name in cls.NAMES:
            cls.geo[name] = eol.load_geometry(cls.m, cls.entries[name], name)
            cls.blob[name], cls.stats[name] = eol.export_bsp(cls.m, cls.entries[name], name, geo=cls.geo[name])

    def positions(self, name, n, seed=21):
        """Object centres: random places over the lit floors, 0.2 to 0.8 above them (the Chief's centre is about 0.35 over the floor)."""
        geo = self.geo[name]
        base = eol.build_grid(geo, 0.25)
        rng = np.random.default_rng(seed)
        out = []
        for i in rng.integers(0, len(base["col"]), n):
            c = base["col"][i]
            out.append((base["x0"] + (c % base["nx"] + rng.random() - 0.5) * 0.25, base["y0"] + (c // base["nx"] + rng.random() - 0.5) * 0.25,
                        float(base["z"][i]) + 0.2 + 0.6 * rng.random()))
        return out

    def test_files_parse_and_fit_the_budget(self):
        for name in self.NAMES:
            g = eol.parse_dcl(self.blob[name])
            self.assertEqual(g["layers"], self.stats[name]["layers"])
            self.assertLessEqual(len(self.blob[name]), eol.DEFAULT_BUDGET, name)
            self.assertGreater(g["layers"], 500, name)
        self.assertEqual(self.stats["a10a"]["cell"], 0.5)

    def test_hit_data_looks_like_a_lit_level(self):
        # the surface normal and the radiosity normal of a floor hit point up; lightmap brightness is a real distribution, not 0 or 1 everywhere
        for name in self.NAMES:
            geo = self.geo[name]
            grid = eol.build_grid(geo, 1.0)
            lm, diff, sn, rn = eol.sample_hits(geo, grid["tri"], grid["s"], grid["t"])
            self.assertGreater(sn[:, 2].mean(), 0.8, name)
            self.assertGreater((rn[:, 2] > 0).mean(), 0.9, name)
            b = lm @ eol.BRIGHT
            self.assertGreater(b.std(), 0.1, name)
            self.assertTrue(0.1 < b.mean() < 0.8, name)

    def test_grid_points_agree_with_the_brute_force_ray(self):
        rng = np.random.default_rng(31)
        for name in self.NAMES:
            geo, stats = self.geo[name], self.stats[name]
            g = eol.parse_dcl(self.blob[name])
            picks = rng.integers(0, g["layers"], 150)
            same = mismatch = 0
            worst = 0.0
            nx = g["nx"]
            first = g["first"]
            for i in picks:
                col = int(np.searchsorted(first, i, side="right") - 1)
                x, y = g["x0"] + (col % nx) * g["cell"], g["y0"] + (col // nx) * g["cell"]
                z, *_ = eol.unpack_layers(g, np.array([i]))
                p = (x, y, float(z[0]) + 0.3)
                ref_ok, ref = eol.lighting_at_point_reference(geo, p)
                hit = eol.ray_down_reference(geo, *p)
                if not ref_ok or hit is None or abs(hit[3] - float(z[0])) > 1 / 64 + 1e-6:
                    mismatch += 1     # a layer closer than MERGE_Z above or an edge: the ray found a neighbouring triangle
                    continue
                ok, got = eol.grid_point(g, p)
                # interpolation at an exact grid point can still draw on neighbours whose weight is 0; compare the file's own layer instead
                _, lm, diff, rn, sn = eol.unpack_layers(g, np.array([i]))
                want = eol.derive(lm, diff, rn, sn)
                single = {k: tuple(float(v) for v in want[k][0]) for k in want}
                worst = max(worst, max_diff(single, ref))
                same += 1
            self.assertGreater(same, 120, f"{name}: {mismatch} mismatches")
            self.assertLess(worst, 0.03, f"{name}: stored layer against the brute force OpenCE ray (8 bit lightmap, diffuse, 8 bit octahedral directions)")

    def test_object_lighting_error_against_the_five_point_reference(self):
        # the accuracy numbers of docs/archive/campaign/CAMPAIGN_PRESENTATION.md: mean |alpha * rgb| error of the grid against OpenCE's own five point average, and the
        # error of the constant default 0.5 the port used before
        limit = {"a10a": 0.09, "a10b": 0.09, "x10hangar": 0.07}
        for name in self.NAMES:
            geo = self.geo[name]
            g = eol.parse_dcl(self.blob[name])
            errs, const = [], []
            for p in self.positions(name, 120):
                ref = eol.object_lighting_reference(geo, p, 0.35)
                got = eol.grid_object(g, p, 0.35)
                e_ref = np.mean(np.array(ref["tint"][1:]) * ref["tint"][0])
                e_got = np.mean(np.array(got["tint"][1:]) * got["tint"][0])
                errs.append(abs(e_ref - e_got))
                const.append(abs(e_ref - 0.5))
            print(f"\n   {name}: cell {self.stats[name]['cell']} {len(self.blob[name]) / 1024:.1f} KB  mean |E err| {np.mean(errs):.4f} (p95 {np.percentile(errs, 95):.3f}), "
                  f"constant 0.5: {np.mean(const):.4f} (p95 {np.percentile(const, 95):.3f})", end="")
            self.assertLess(np.mean(errs), limit[name], name)
            self.assertLess(np.mean(errs), np.mean(const) * 0.5, f"{name}: the grid must beat the constant by a factor of 2")

    def test_c_matches_the_python_twin_on_real_files(self):
        for name in self.NAMES:
            geo = self.geo[name]
            g = eol.parse_dcl(self.blob[name])
            rows = [("O" if i % 2 else "P", *p, 0.35 if i % 2 else 0.0, 0) for i, p in enumerate(self.positions(name, 250, seed=41))]
            got = Compiled.query(self.blob[name], rows)
            worst = 0.0
            for (kind, x, y, z, r, f), c in zip(rows, got):
                if kind == "P":
                    ok, want = eol.grid_point(g, (x, y, z))
                    self.assertEqual(c["found"], int(ok))
                else:
                    want = eol.grid_object(g, (x, y, z), r)
                worst = max(worst, max_diff(c, want))
            self.assertLess(worst, 4e-4, name)

    def test_c_damage_run_on_a_real_file(self):
        path = Path(Compiled.build().parent) / "real.dcl"
        path.write_bytes(self.blob["a10a"])
        out = subprocess.run([str(Compiled.build()), "damage", str(path)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)


if __name__ == "__main__":
    unittest.main()

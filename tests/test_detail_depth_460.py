"""#460 DETAIL DEPTH (DEBUG > TOOLS, dev images) and the layer 1 step, on the real BSP stream (tests/bsp_stream_test.c, DETAIL_DEPTH_TEST).

The driver draws the world detail loop as draw_detail runs it (detail_depth_layer, draw_chunk_ranked, the spread on) after the opaque pass, on real
converted BSPs and random poses. Every detail vertex is matched to the opaque pass's vertex at the same screen x / y (bit for bit), and its z is read
against that base z:
  OLD     git HEAD's level.c (no DETAIL DEPTH): its layer 0 stream is NEW NORMAL's, word for word; its layer 1 sat at layer 0's depth.
  NORMAL  layer 0 over the base; layer 1 exactly one rung (1.2e-6 of its 1/w) over layer 0, every other word as OLD.
  SAME Z  every matched detail z IS the base z (the corners the chip gets are the base pass's).
  x4/x16  the lift over the base is 4 / 16 x NORMAL's (less where the far-vertex clamp holds it), never under NORMAL's.
  ALWAYS  NORMAL's vertices, the detail headers' depth compare 7 (ALWAYS).
Bump layers (the driver's layer 1 in a bump frame) keep one lift: no step, as water and NORMAL MAP layers."""
import os
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_bsp_stream as bs   # noqa: E402

MAPS = ("a30_a", "b30a", "a10a")
FRAMES = 30
SEED = 11
EXTRA_NEW = ("draw_chunk_ranked", "detail_depth_layer", "detail_depth_hdr", "detail_depth_mode", "detail_spread_on")
EXTRA_OLD = ("draw_chunk_ranked", "detail_spread_on")


def units(data):
    return [data[i:i + 32] for i in range(0, len(data) - 31, 32)]


def is_vertex(u):
    return struct.unpack_from("<I", u)[0] >> 29 == 7


def xyz(u):
    return struct.unpack_from("<3f", u, 4)


def key(u):
    return u[4:12]   # x, y bits


def zbits(u):
    return struct.unpack_from("<f", u, 12)[0]


class Run:
    """One build: a frame's dumped stream, split in the three phases by the driver's P byte counts."""
    def __init__(self, exe, base, env):
        self.exe, self.base, self.env = exe, base, env

    def frame(self, idx, workdir):
        out = Path(workdir) / ("dump_%d.bin" % os.getpid())
        old = dict(os.environ)
        os.environ.update(self.env)
        try:
            text = bs.run_exe(self.exe, self.base, ["--seed", SEED, "--first", idx, "--frames", 1, "--dump-frame", idx, out])
        finally:
            os.environ.clear(); os.environ.update(old)
        _, frames = bs.parse_frames(text)
        f = frames[idx]
        data = out.read_bytes()
        lens = [int(p[0]) for p in f["P"]]
        assert sum(lens) == len(data), (lens, len(data))
        return f["cfg"], data[:lens[0]], data[lens[0] + lens[1]:]


def layers(detail):
    """The detail phase as (layer, header, [vertex units]) runs: the driver sends layer 0 then 1 for each chunk, each after its header."""
    runs, cur = [], None
    for u in units(detail):
        if is_vertex(u):
            cur[2].append(u)
        else:
            cur = [len(runs) % 2, u, []]
            runs.append(cur)
    return runs


@unittest.skipUnless(bs.find_cc(), "host compiler unavailable")
class DetailDepth(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        maps = [m for m in MAPS if bs.bsp_base(m)]
        if not maps:
            raise unittest.SkipTest("assets_build BSPs unavailable")
        w = cls.tmp.name
        cls.exe_new, _, _ = bs.build(bs.read_level("src/level.c"), w, "dd_new", extra=EXTRA_NEW, cflags=("-DDETAIL_DEPTH_TEST=1",))
        cls.exe_old, _, _ = bs.build(bs.read_level("git:HEAD"), w, "dd_old", extra=EXTRA_OLD, cflags=("-DDETAIL_DEPTH_OLD=1",))
        cls.data = {}   # (map, frame) -> {mode: (cfg, base, detail)}
        for m in maps:
            base = bs.bsp_base(m)
            listing = bs.parse_frames(bs.run_exe(cls.exe_old, base, ["--seed", SEED, "--frames", FRAMES]))[1]
            picked = [i for i, f in listing.items() if " detail=1 " in f["cfg"] and int(f["P"][2][2]) > 0][:12]
            for i in picked:
                row = {"old": Run(cls.exe_old, base, {}).frame(i, w)}
                for mode in range(5):
                    row[mode] = Run(cls.exe_new, base, {"DETAIL_DEPTH_MODE": str(mode)}).frame(i, w)
                cls.data[(m, i)] = row
        if not cls.data:
            raise unittest.SkipTest("no frame drew the detail pass")

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def base_z(self, opaque):
        z = {}
        for u in units(opaque):
            if is_vertex(u):
                z.setdefault(key(u), []).append(zbits(u))
        return z

    def test_normal_layer0_is_old_and_layer1_steps_over_it(self):
        steps = 0
        for (m, i), row in self.data.items():
            cfg, opaque, old = row["old"]
            _, opaque_n, new = row[0]
            self.assertEqual(opaque, opaque_n, "%s frame %d: the opaque pass moved" % (m, i))
            ro, rn = layers(old), layers(new)
            self.assertEqual([len(r[2]) for r in ro], [len(r[2]) for r in rn], "%s frame %d" % (m, i))
            bump = " bump=1 " in cfg
            for a, b in zip(ro, rn):
                self.assertEqual(a[1], b[1], "%s frame %d: a NORMAL header changed" % (m, i))
                for ua, ub in zip(a[2], b[2]):
                    self.assertEqual(ua[:12] + ua[16:], ub[:12] + ub[16:], "%s frame %d: only z may move" % (m, i))
                    if a[0] == 0 or bump:
                        self.assertEqual(ua, ub, "%s frame %d layer %d: NORMAL is the old stream" % (m, i, a[0]))
            for l0, l1 in zip(rn[0::2], rn[1::2]):   # layer 1 one lift over layer 0, vertex for vertex (the same chunk, the same corners)
                if bump:
                    continue
                for u0, u1 in zip(l0[2], l1[2]):
                    self.assertEqual(u0[4:12], u1[4:12])
                    z0, z1 = zbits(u0), zbits(u1)
                    self.assertGreater(z1, z0, "%s frame %d: layer 1 must sit over layer 0" % (m, i))
                    self.assertAlmostEqual((z1 - z0) / z0 / RUNG, 1.0, delta=0.2, msg="%s frame %d: layer 1 is one rung over layer 0, not more" % (m, i))   # the spread is layer 0's
                    steps += 1
        self.assertGreater(steps, 1000, "too few layer 1 vertices checked")

    def test_same_z_is_the_base_bit_for_bit(self):
        matched = same = 0
        for (m, i), row in self.data.items():
            cfg, opaque, detail = row[1]
            bz = self.base_z(opaque)
            for layer, _, verts in layers(detail):
                if layer == 1 and " bump=1 " in cfg:
                    continue   # a bump layer keeps its one lift
                for u in verts:
                    if key(u) in bz:
                        matched += 1
                        same += zbits(u) in bz[key(u)]
        self.assertGreater(matched, 2000)
        self.assertEqual(same, matched, "SAME Z: %d of %d detail vertices off their base z" % (matched - same, matched))

    def lift_ratio(self, mode):
        """(min, median) of (z_mode - z_base) / (z_NORMAL - z_base) over the layer 0 vertices that match a base vertex."""
        ratios = []
        for (m, i), row in self.data.items():
            _, opaque, normal = row[0]
            _, opaque_k, scaled = row[mode]
            self.assertEqual(opaque, opaque_k)
            bz = self.base_z(opaque)
            rn, rk = layers(normal), layers(scaled)
            self.assertEqual([len(r[2]) for r in rn], [len(r[2]) for r in rk])
            for a, b in zip(rn[0::2], rk[0::2]):
                for un, uk in zip(a[2], b[2]):
                    self.assertEqual(un[:12] + un[16:], uk[:12] + uk[16:])
                    zs = bz.get(key(un))
                    if not zs or len(set(zs)) != 1:
                        continue
                    zb = zs[0]
                    dn, dk = zbits(un) - zb, zbits(uk) - zb
                    self.assertGreater(dn, 0.0, "NORMAL must sit over the base")
                    if dn > zb * 4e-6:   # well over float32's step at that depth: the ratio is readable
                        ratios.append(dk / dn)
        ratios.sort()
        self.assertGreater(len(ratios), 500)
        return ratios[0], ratios[len(ratios) // 2], ratios[-1]

    def test_x4_and_x16_scale_the_lift(self):
        for mode, k in ((2, 4.0), (3, 16.0)):
            lo, med, hi = self.lift_ratio(mode)
            self.assertGreaterEqual(lo, 0.999, "mode %d: under NORMAL's lift" % mode)
            self.assertLessEqual(hi, k * 1.2, "mode %d: over %gx" % (mode, k))   # float32 rounding of a lift of 8+ steps
            self.assertGreater(med, k * 0.75, "mode %d: median lift %.2fx, expected about %gx" % (mode, med, k))

    def test_always_sends_normal_vertices_under_always_headers(self):
        for (m, i), row in self.data.items():
            cfg, _, normal = row[0]
            _, _, always = row[4]
            rn, ra = layers(normal), layers(always)
            bump = " bump=1 " in cfg
            for a, b in zip(rn, ra):
                self.assertEqual(a[2], b[2], "%s frame %d: ALWAYS keeps NORMAL's vertices" % (m, i))
                mode1_n, mode1_a = struct.unpack_from("<I", a[1], 4)[0], struct.unpack_from("<I", b[1], 4)[0]
                if bump and a[0] == 1:
                    self.assertEqual(mode1_a, mode1_n)   # a bump layer keeps its own compare
                else:
                    self.assertEqual(mode1_a >> 29, 7, "%s frame %d: depth compare ALWAYS" % (m, i))
                    self.assertEqual(mode1_a & 0x1fffffff, mode1_n & 0x1fffffff, "only the depth compare bits change")


ROOT = Path(__file__).resolve().parents[1]
RUNG = 1.0000012 - 1.0   # BSP_LAYER_Z_BIAS over 1 (float32: 10 steps of 1.19e-7)


def const(name):
    import re
    m = re.search(r"#define " + name + r" ([0-9.eE+-]+)f", (ROOT / "src/env_reflect.h").read_text(encoding="utf-8"))
    return float(m.group(1))


class Wiring(unittest.TestCase):
    LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")

    def test_release_is_normal_and_the_row_is_dev_only(self):
        menu_c = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertIn("m->video.detail_depth = menu_dev_image && m->video.detail_depth <= 4 ? m->video.detail_depth : 0;", menu_c)   # a release image keeps NORMAL
        self.assertIn("const uint8_t mode = video && menu_dev_image && !mp_mode && video->detail_depth < 5 ? video->detail_depth : 0;", self.LEVEL)
        self.assertIn('printf("DETAIL DEPTH: %s (#460)\\n", name[mode]);', self.LEVEL)   # one serial row a change, never a frame
        self.assertNotIn("detail_depth", (ROOT / "src/settings.c").read_text(encoding="utf-8"))   # never saved
        self.assertIn('*label = "DETAIL DEPTH";', (ROOT / "src/menu_draw.c").read_text(encoding="utf-8"))

    def test_draw_detail_sends_the_layer_header_through_it(self):
        i = self.LEVEL.index("static void draw_detail(void) {")
        body = self.LEVEL[i:self.LEVEL.index(chr(10) + "}" + chr(10), i)]
        self.assertIn("header = detail_depth_layer(header, &detail_depth_hdr, l == 1 && drawn0, is_bump || wrow != NULL);", body)   # a layer 1 alone keeps one lift
        self.assertIn("drawn0 |= l == 0;", body)
        self.assertLess(body.index("header = detail_depth_layer("), body.index("if (header) pvr_prim(header, sizeof(*header));"))
        self.assertIn("static pvr_poly_hdr_t detail_depth_hdr __attribute__((aligned(32)));", self.LEVEL)   # sq_fast_cpy reads its source 8 bytes at a time

    def test_total_lift_over_r(self):
        """The whole lift a vertex gets, as a share of its own 1/w, against r = the chunk's nearest 1/w over the vertex's (detail_zextra: rung + spread x (r - 1),
        the spread part clamped at BSP_DETAIL_SPREAD_MAX). Layer 1 (a rung of 2) crosses one rank step at r = 3.17, layer 0 at r = 4.17 (as HEAD); layer 1 sits one rung over
        layer 0 at every r; the clamp holds both under 8 rank steps."""
        import numpy as np
        rung, spread, cap, step = const("BSP_LAYER_Z_BIAS") - 1.0, const("BSP_DETAIL_SPREAD"), const("BSP_DETAIL_SPREAD_MAX"), const("BSP_RANK_STEP")
        r = np.linspace(1.0, 60.0, 59001)
        lift0 = rung + np.minimum(spread * (r - 1.0), cap)
        lift1 = 2.0 * rung + np.minimum(spread * (r - 1.0), cap)
        self.assertTrue(np.allclose(lift1 - lift0, rung))
        cross0, cross1 = r[np.argmax(lift0 >= step)], r[np.argmax(lift1 >= step)]
        self.assertAlmostEqual(cross1, 3.17, delta=0.01)
        self.assertAlmostEqual(cross0, 4.17, delta=0.01)
        self.assertLess(lift1.max(), 9 * step)
        self.assertLess(4.0 * rung, step)   # x4's rung alone (debug) under one rank step


if __name__ == "__main__":
    unittest.main()

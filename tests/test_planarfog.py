"""Planar fog (src/planarfog.h, tools/assets/export_planar_fog.py): the DCPF file, OpenCE's designator selection and the per vertex density and
colour against the OpenCE formulas (structures.c structure_get_planar_fog, rasterizer_xbox.c _rasterizer_window_set_fog,
rasterizer_xbox_environment_fog.c; g(t) = sin^2(pi t / 2) is the globals' planar fog density bitmap), and the a10a smoke export."""
import math
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import export_planar_fog as epf  # noqa: E402

# a10a's smoke: plane (0, 1, 0, -23.346), region 0 -> fog 0 (colour, maximum density 0.5, opaque distance 6, opaque depth 5, flags 0)
SMOKE = (0.345098, 0.356863, 0.25098, 0.5, 6.0, 5.0, 0)
PLANE = (0.0, 1.0, 0.0, -23.346, 0)


from tests import xiso_config   # HALO_XISO: a named skip on each class; the module imports without the disc
XISO = xiso_config.present()
def g(t):
    t = min(max(t, 0.0), 1.0)
    return math.sin(t * math.pi / 2) ** 2


def oracle(p, cam, view_depth, pmax=0.5, D=6.0, H=5.0, n=(0.0, 1.0, 0.0), d=-23.346):
    s = sum(a * b for a, b in zip(n, p)) - d
    s_cam = sum(a * b for a, b in zip(n, cam)) - d
    pe = min(max(-s_cam / H, 0.0), 1.0)
    u, v = view_depth / D, -s / H
    return pmax * ((1 - pe) * g(u) * g(v) + pe * g(u))


@unittest.skipUnless(XISO, xiso_config.REASON)
class PlanarFogTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            raise unittest.SkipTest("host gcc unavailable")
        cls.tmp = tempfile.mkdtemp()
        cls.exe = Path(cls.tmp) / "planarfog_test.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                        str(ROOT / "tests/planarfog_test.c"), "-lm", "-o", str(cls.exe)], check=True)

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def run_lines(self, blob, lines):
        path = Path(self.tmp) / "f.dcf"
        path.write_bytes(blob)
        out = subprocess.run([str(self.exe), str(path)], input="\n".join(lines) + "\n", capture_output=True, text=True, check=True).stdout
        return out.splitlines()

    def test_parse_and_damage(self):
        blob = epf.pack([PLANE], [0], [SMOKE])
        self.assertEqual(len(blob), 32 + 20 + 4 + 32)
        self.assertEqual(self.run_lines(blob, [])[0], "parse 0 1 1 1")
        self.assertTrue(self.run_lines(blob[:60], [])[0].startswith("parse -3"))
        bad = epf.pack([(0.0, 1.0, 0.0, 0.0, 5)], [0], [SMOKE])   # a plane's region past the regions
        self.assertTrue(self.run_lines(bad, [])[0].startswith("parse -4"))
        self.assertTrue(self.run_lines(b"XXXX" + blob[4:], [])[0].startswith("parse -1"))

    def test_designators(self):
        blob = epf.pack([PLANE], [0], [SMOKE])
        out = self.run_lines(blob, ["S -1 0 0 0 1 120 1", "S -32768 -40 0 0.5 1 120 1", "S 0 -40 0 0.5 1 120 1", "S -32767 0 0 0 1 120 1"])
        self.assertEqual(out[1].split()[:2], ["0", "0"])            # NONE: no fog
        self.assertEqual(out[2].split()[:2], ["1", "1"])            # bit 15: the fog plane
        self.assertEqual(out[3].split()[:2], ["1", "2"])            # a region alone: fully fogged
        self.assertEqual(out[4].split()[:2], ["0", "0"])            # a plane index past the planes
        screen = epf.pack([PLANE], [0], [SMOKE[:6] + (4,)])        # 'fog screen only': no planar fog
        self.assertEqual(self.run_lines(screen, ["S -32768 0 0 0 1 120 1"])[1].split()[0], "0")

    def test_density_matches_opence(self):
        blob = epf.pack([PLANE], [0], [SMOKE])
        for cam in ((-40.0, 0.0, 0.5), (-40.0, -25.0, 0.5), (-40.0, -30.0, 0.5)):   # clear side, 1.65 wu in, 6.65 wu in (Pe = 1)
            lines = [f"S -32768 {cam[0]} {cam[1]} {cam[2]} 1 120 1"]
            pts = [((-40.0, -20.0, 0.5), 3.0), ((-40.0, -24.0, 0.5), 4.0), ((-40.0, -26.0, 0.5), 2.0), ((-40.0, -35.0, 0.5), 9.0), ((-40.0, -24.0, 0.5), 0.0)]
            lines += [f"D {p[0]} {p[1]} {p[2]} {z}" for p, z in pts]
            out = self.run_lines(blob, lines)
            for (p, z), got in zip(pts, out[2:]):
                with self.subTest(cam=cam, p=p, z=z):
                    self.assertAlmostEqual(float(got), oracle(p, cam, z), places=4)
        out = self.run_lines(blob, ["S -32768 -40 -35 0.5 1 120 1", "D -40 -35 0.5 100"])
        self.assertAlmostEqual(float(out[2]), 0.5, places=4)            # deep in, far away: the maximum density, never more

    def test_view_space_matches_world_space(self):
        """The models' fog (view space through planarfog_view) equals the world pass's at the same point, for a turned, pitched camera."""
        blob = epf.pack([PLANE], [0], [SMOKE])
        eye = (-40.0, -21.0, 0.6)
        yaw, pitch = -1.4, -0.2   # facing -y, into the smoke
        fwd = (math.cos(yaw) * math.cos(pitch), math.sin(yaw) * math.cos(pitch), math.sin(pitch))
        right = (math.sin(yaw), -math.cos(yaw), 0.0)
        up = (right[1] * fwd[2] - right[2] * fwd[1], right[2] * fwd[0] - right[0] * fwd[2], right[0] * fwd[1] - right[1] * fwd[0])
        dot = lambda a, b: sum(x * y for x, y in zip(a, b))   # noqa: E731
        m = [right[0], up[0], fwd[0], right[1], up[1], fwd[1], right[2], up[2], fwd[2], -dot(eye, right), -dot(eye, up), -dot(eye, fwd)]
        pts = [(-40.0, -26.0, 0.5), (-38.0, -30.0, 1.2), (-43.0, -25.0, 0.1), (-41.0, -24.5, 1.4)]
        lines = [f"S -32768 {eye[0]} {eye[1]} {eye[2]} 1 120 1", "V " + " ".join(str(x) for x in m)]
        for p in pts:
            rel = tuple(a - b for a, b in zip(p, eye))
            pv = (dot(rel, right), dot(rel, up), dot(rel, fwd))
            lines += [f"D {p[0]} {p[1]} {p[2]} {pv[2]}", f"W {pv[0]} {pv[1]} {pv[2]}"]
        out = self.run_lines(blob, lines)[3:]
        for k in range(len(pts)):
            with self.subTest(p=pts[k]):
                self.assertAlmostEqual(float(out[2 * k]), float(out[2 * k + 1]), places=4)
                self.assertGreater(float(out[2 * k]) + float(out[2 * k + 1]), 0.0)

    def test_colour_with_the_atmospheric_fog(self):
        blob = epf.pack([PLANE], [0], [SMOKE])
        out = self.run_lines(blob, ["S -32768 -40 60 0.5 1 120 1", "C 0", "C 60.5"])   # camera 83.3 wu on the clear side: Ae = 83.3 / 120
        ae = (60 + 23.346) / 120
        self.assertAlmostEqual(float(out[1].split()[4]), ae, places=4)
        r0 = [float(v) for v in out[2].split()]
        r1 = [float(v) for v in out[3].split()]
        for k in range(3):
            self.assertAlmostEqual(r0[k], SMOKE[k], places=5)                       # a = 0 at the atmospheric start
            self.assertAlmostEqual(r1[k], SMOKE[k] * (1 - ae * 0.5), places=4)      # half way: a = 0.5


@unittest.skipUnless(XISO, xiso_config.REASON)
class LevelWiringTest(unittest.TestCase):
    def test_level_draws_the_camera_clusters_fog(self):
        """level.c: the .dcf loads with the BSP, the camera cluster's designator picks the fog each frame, draw_planar_fog re-draws the opaque
        chunks through draw_chunk's detail path (equal z) with pfog_fill's density as the vertex alpha, after the surfaces' passes."""
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn('snprintf(path, sizeof(path), "%s/bsp/%s.dcf", map_root(), name);', text)
        self.assertIn("planarfog_select(&pfog_set, clusters[sky_cluster].fog, cam,", text)
        self.assertIn("if (pfog_mode) pfog_fill(c, src);", text)
        self.assertIn("return pack_rgb((uint32_t)(a * 255.0f + 0.5f) << 24, v[5], v[6], v[7]);", text)
        draw_list = text[text.index("static void draw_list(int translucent) {"):]
        self.assertLess(draw_list.index("draw_self_illum());"), draw_list.index("draw_planar_fog());"))
        body = text[text.index("static void draw_planar_fog(void) {"):text.index("static void draw_list(int translucent) {")]
        self.assertIn("cx.depth.comparison = PVR_DEPTHCMP_GEQUAL;", body)
        self.assertIn("cx.blend.src = PVR_BLEND_SRCALPHA;", body)
        self.assertIn("cx.gen.fog_type = PVR_FOG_DISABLE;", body)
        self.assertIn("k < op_world_end", body)   # only what the opaque pass drew
        # the models in the fog: queued by the opaque model pass with their pose, LOD and tier, drawn again in view space
        self.assertIn("draw_regions(m, q->lod, 0, pl_variant_key(pl));", body)
        self.assertIn("build_ctx(m, pl, q->skin ? pfog_skin[q->skin - 1] : NULL, NULL);", body)
        self.assertIn("memcpy(pfog_skin[pfog_skin_used], skin,", text)
        self.assertIn("planarfog_view(&pfog_frame, view_mat.elem);", text)
        self.assertIn("o[3] = planarfog_density_view(&pfog_frame, p.x, p.y, p.z);", text)

    def test_only_the_approved_maps_export(self):
        self.assertEqual(epf.ENABLED_MAPS, ())   # her ruling 2026-10-25: no planar fog on any map

    def test_the_pass_is_off_at_run_time(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf8")
        self.assertIn("#define PLANAR_FOG_ENABLED 0", text)
        self.assertIn("const int has = PLANAR_FOG_ENABLED && sky_cluster >= 0", text)   # pfog_on stays 0: no fog pass, no model fog queue


@unittest.skipUnless(XISO, xiso_config.REASON)
class ExportTest(unittest.TestCase):
    def test_a10a_smoke(self):
        try:
            import halotags as ht
            m = ht.load_map("a10")
        except Exception as e:  # noqa: BLE001
            self.skipTest(f"a10 tags unavailable: {e!r}")
        scn = m.find("scnr")[0].node
        entry = [e for e in scn["structure bsps"] if e["structure bsp"].tag.path.endswith("a10a")][0]
        planes, regions, fogs, report = epf.bsp_fog(m, entry)
        self.assertEqual(len(planes), 1)
        self.assertEqual(planes[0][:3], (0.0, 1.0, 0.0))
        self.assertAlmostEqual(planes[0][3], -23.346, places=3)
        self.assertEqual(regions, [0])
        self.assertEqual([round(x, 4) for x in fogs[0][3:6]], [0.5, 6.0, 5.0])     # maximum density, opaque distance, opaque depth
        self.assertEqual(fogs[0][6], 0)
        self.assertEqual(report["designators"], [-32768, -1])
        self.assertEqual(report["fogged_clusters"], 15)
        other = [e for e in scn["structure bsps"] if e["structure bsp"].tag.path.endswith("a10b")][0]
        self.assertIsNone(epf.bsp_fog(m, other))   # no fog palette: no file


if __name__ == "__main__":
    unittest.main()

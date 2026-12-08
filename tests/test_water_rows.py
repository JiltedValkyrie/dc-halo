"""WATER RIPPLES, GRASS and SNOW were removed 2026-12-02 (F-WATER-RIPPLES / F-NEAR-GROUND: the rows, the preset column, the save bytes and the draw code; src/water_rows.h and
src/near_ground.h stay on disk, the bake still writes the water rows). Their tests are retired (skipped, not deleted): tests/water_rows_test.c, tests/near_ground_test.c.
Kept: the SHADERS_TEST=1 build of menu_test.c and settings_test.c (the test image still has FORCE DETAIL / DETAIL FADE)."""
from pathlib import Path
import subprocess
import tempfile
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))

# the tag rows, read 2026-11-01: (contribution, angle, velocity, repeats, offset)
def rows(c, v, a=(0.0, 2.0943952, 1.5707964, -1.5707964), repeats=(1, 1, 1, 1)):
    off = ((0.0, 0.0), (0.0, 0.5), (0.5, 0.0), (0.0, 0.0))
    return [(c[i], a[i], v[i], repeats[i], off[i]) for i in range(4)]


SHADERS = {
    "a30 water dusk": (rows((.3, .3, .3, .3), (.03, .02, .05, .025)), (0, 2)),
    "a30 river_fronta": (rows((.2, .2, .3, .3), (.01, .01, .05, .06), (0.0, 2.0943952, 0.5235988, 4.8869219), (2, 1, 1, 1)), (1, 2)),
    "b30 water": (rows((.3, .3, .3, .3), (.03, .02, .05, .025)), (0, 2)),
    "c10 swamp": (rows((1., 1., 1., 1.), (.08, .12, .15, .1)), (0, 2)),
    "d20 coolant": (rows((.5, .3, .3, .3), (0., .02, .05, .025)), (0, 2)),
}


RETIRED = "F-WATER-RIPPLES / F-NEAR-GROUND removed 2026-12-02"


class WaterRows(unittest.TestCase):
    @unittest.skip(RETIRED)
    def test_rows(self):
        with tempfile.TemporaryDirectory() as d:
            exe = str(Path(d) / "water_rows_test.exe")
            subprocess.run(["gcc", "-std=gnu11", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/water_rows_test.c"), "-o", exe, "-lm"], check=True, capture_output=True)
            self.assertEqual(subprocess.run([exe], capture_output=True).returncode, 0)

    @unittest.skip(RETIRED)
    def test_picks_and_pack(self):
        import convert_bsp as cb
        for name, (r, pick) in SHADERS.items():
            self.assertEqual(cb.water_row_pick(r), pick, name)
            raw = cb.water_rows_pack(r)
            words = struct.unpack("<5I", raw)
            self.assertEqual(words[0], 0xFFFFFFFF, name)   # the tag stays none: no other pass reads the layer
            self.assertTrue(words[4] & cb.WATER_ROWS_FLAG and not words[4] & 0xC0000000, name)   # not the lightmap or bump bit
            a, b = pick
            self.assertAlmostEqual(((words[4] >> 8) & 255) / 255, r[a][0] / (r[a][0] + r[b][0]), delta=0.003)
        fronta = struct.unpack("<5I", cb.water_rows_pack(SHADERS["a30 river_fronta"][0]))
        self.assertEqual((fronta[4] & 15, (fronta[4] >> 4) & 15), (1, 1))   # rows 1 + 2, not row 0's repeats 2

    @unittest.skip(RETIRED)
    def test_bad_rows_fail_the_bake(self):
        import convert_bsp as cb
        with self.assertRaises(ValueError):
            cb.water_rows_pack(rows((.3, .3, .3, .3), (-.03, .02, .05, .025)))
        with self.assertRaises(ValueError):
            cb.water_rows_pack(rows((.3, .3, .3, .3), (.03, .02, .05, .025), repeats=(16, 1, 1, 1)))
        self.assertIsNone(cb.water_rows_pack([]))

    @unittest.skip(RETIRED)
    def test_other_shaders_keep_their_bytes(self):
        import convert_bsp as cb
        self.assertIsNone(cb.water_rows_of(None))
        class S:
            cls = "senv"
            tag = object()
        self.assertIsNone(cb.water_rows_of(S()))

    @unittest.skip(RETIRED)
    def test_near_ground(self):
        with tempfile.TemporaryDirectory() as d:
            exe = str(Path(d) / "near_ground_test.exe")
            subprocess.run(["gcc", "-std=gnu11", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "third_party/SH4DER-PVR/include"), str(ROOT / "tests/near_ground_test.c"), "-o", exe, "-lm"], check=True, capture_output=True)
            self.assertEqual(subprocess.run([exe], capture_output=True).returncode, 0)
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("if ((ng_grass || ng_snow) && verts_left > 12) draw_near_ground();", level)   # OFF: one test
        self.assertIn('video->shader_grass == NG_GRASS_PT && strstr(map_root(), "a30")', level)   # OFF, and every other map: the PT bin stays closed, pvr_init as before
        self.assertIn("if (!ng_pt_bin) return;", level)
        # #302 (her pick): dense inner 84 tufts + 120 in the SOFT ring to 8 wu, the fade 3 to 8 (OpenCE rasterizer_xbox_detail_objects.c:603); GRASS PT keeps its 3 wu reach
        self.assertIn("#define NG_TUFTS_INNER 84", level)
        # #302 texture: the Xbox grass_small sheet through the pak (texture_for), under the SOFT picture's VRAM floor; the 16x16 blade stays the fallback
        self.assertIn("pvr_mem_available() < bytes + LAZY_RESERVE_MAX - NG_UNDER_RESERVE", level)
        self.assertIn("if (xb) ng_draw_tufts_xb(xb,", level)
        self.assertIn("else ng_draw_tufts(ng_picture(NG_PIC_SOFT), 0);", level)
        self.assertIn("pvr_prim(GPU_TEXTURE_HDR(gt, tr), sizeof(pvr_poly_hdr_t));", level)   # the normal translucent header, the fade in the vertex alpha
        self.assertIn("clip_floats = XF_STRIDE;", level[level.index("static void ng_draw_tufts_xb"):])   # the nine float clip record is put back
        self.assertIn("#define NG_TUFTS_OUTER 120", level)
        self.assertIn("#define NG_TUFT_BUILD 9.0f", level)
        self.assertIn("#define NG_TUFT_FADE_NEAR 3.0f", level)
        self.assertIn("#define NG_TUFT_FADE_FAR 8.0f", level)
        self.assertIn("const int total = ng_tuft_count + (lit ? 0 : ng_tuft_outer);", level)   # PT: no outer ring
        self.assertIn("detail_fade_init(NG_TUFT_REACH)   /* PT: as before */", level)
        for name in ("cell01_ground", "cell01_ground_highland", "shaders\\\\riverbed", "cell02_ground", "cell02_riverbed"):   # a30_a and a30_b have their own ground shaders
            self.assertIn(name, level)
        self.assertIn("ng_lists_free();   /* before the next BSP's hold", level)
        self.assertIn('heap_leak_row("swap exit"); heap_new_row("swap exit"); heap_walk_row(); heap_census_row("swap exit");', level)
        menu_h = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        self.assertEqual(menu_h.count("int shader_grass;"), 1)   # one value: the two blades cannot be on together

    def test_the_test_image_builds_pass(self):
        """SHADERS_TEST=1: the menu and the save of the test image (FORCE DETAIL, DETAIL FADE rows)."""
        for test, sources in (("menu_test.c", ["menu.c", "lang.c", "controls.c", "map.c"]), ("settings_test.c", ["settings.c", "menu.c", "lang.c", "controls.c", "map.c"])):
            with tempfile.TemporaryDirectory() as d:
                exe = str(Path(d) / "t.exe")
                subprocess.run(["gcc", "-std=c11", "-fasm", "-DSHADERS_TEST=1", "-include", str(ROOT / "tests/host_no_dialogs.h"), "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-I", str(ROOT / "third_party/SH4DER-PVR/include"), str(ROOT / "tests" / test), *[str(ROOT / "src" / s) for s in sources], "-o", exe], check=True, capture_output=True)
                self.assertEqual(subprocess.run([exe], capture_output=True, cwd=ROOT, timeout=60).returncode, 0, test)

    @unittest.skip(RETIRED)
    def test_release_has_no_grass(self):
        for path in ("src/level.c", "src/menu.c", "src/menu_draw.c", "src/settings.c"):
            source = (ROOT / path).read_text(encoding="utf-8")
            self.assertGreaterEqual(source.count("#if SHADERS_TEST"), 1, path)
        self.assertIn("SHADERS_TEST ?= 0", (ROOT / "Makefile").read_text(encoding="utf-8"))
        loaded = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")
        self.assertEqual(loaded.count("ng_pictures_load();\n#endif\n"), 2)   # both level loads
        self.assertEqual(loaded.count("ng_pictures_load();\n#endif\n        load_cards();") + loaded.count("ng_pictures_load();\n#endif\n    load_cards();"), 2)   # before the cards take VRAM
        settings = (ROOT / "src/settings.c").read_text(encoding="utf-8")
        self.assertNotIn("shader_water_z", settings)   # WATER DEPTH TEST: session only, no save byte

    @unittest.skip(RETIRED)
    def test_off_means_no_new_path(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("if (l == 0 && !is_bump && water_ripple_step && wrow && !(wrow->flags & FLOW_ROW) && water_rows_read(", level)
        self.assertIn("water_ripple_step = video ? video->shader_water : 0;", level)
        menu_c = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertIn("p->shader_water", menu_c)   # HALOCFG v43: a QUALITY knob (OFF / OFF / 100 % / 100 %)


if __name__ == "__main__":
    unittest.main()

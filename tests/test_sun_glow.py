"""Sun corona: sky-light direction, 20 degree cutoff, one additive card (src/sun_glow.c, level.c draw_sun)."""
import json
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class SunGlowTests(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "sun_glow_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/sun_glow_test.c"), str(ROOT / "src/sun_glow.c"),
                            "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout
        self.assertIn("sun_glow_test: ok", out)

    def test_ray_reads_the_a30_sky_box(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        dcc = ROOT / "assets_build/a30/bsp/a30_a.dcc"
        if not cc or not dcc.exists():
            self.skipTest("host gcc or baked a30 unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "sun_ray_test.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-w", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/sun_ray_test.c"), str(ROOT / "src/sun_glow.c"), "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe), str(dcc)], capture_output=True, text=True, check=True).stdout
        self.assertIn("sun_ray_test: ok", out)

    def test_flare_tag_is_flares_generic(self):
        header = (ROOT / "src/sun_glow.h").read_text(encoding="utf-8")
        for name in ("a10", "a30", "b30", "d40"):
            with self.subTest(name):
                path = ROOT / f"assets_build/{name}/bitmaps.json"
                if not path.exists():
                    self.skipTest(f"baked {name} unavailable")
                rows = json.loads(path.read_text(encoding="utf-8"))
                rows = rows if isinstance(rows, list) else rows["bitmaps"]
                tag = int(re.search(rf"SUN_FLARE_TAG_{name.upper()} (\d+)u", header).group(1))
                row = next(r for r in rows if r["name"].replace("\\", "/").split("/")[-1] == "flares_generic")
                self.assertEqual(row["tag"], tag)
                self.assertEqual(len(row["data"]), 7)

    def test_cutscene_runs_the_rays_and_says_its_vram(self):
        # Lead 11-05 option A (her x10 sun through the hull): a cutscene traces the same 12 rays against the scene BSP; a camera cut fires all 12 at once
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        here = level[level.index("static int sun_occl_here(void) {"):]
        self.assertIn("((campaign_mode && walk_mode) || cinema_mode || cinematic_on) && !gallery_on && coll_loaded()", here[:here.index("\n}\n")])
        draw = level[level.index("static void draw_sun(void) {"):]
        draw = draw[:draw.index("/* WORLD SERIES, first person")]
        self.assertIn("const int cut = occl && sun_in_cine && (sun_cam_cut() | sun_was_reset);", draw)   # gameplay: never a cut, two rays a frame as before; the camera check every cutscene frame (| not ||)
        self.assertIn("sun_occ_last_ms = 0; sun_was_reset = 1; return; }", draw)   # off screen: the pan back is a cut
        self.assertIn("""            sun_was_reset = 0;
            sun_occl_update(cut ? SUN_OCC_POINTS : 2);""", draw)   # a cut's 12 rays go through the same frame_profile FP_PHYSICS wrap as the two
        self.assertNotIn("sun_occ.visibility =", draw)   # gameplay's fade does not start from a cutscene's full
        self.assertIn("if (sun_in_cine != (uint8_t)(cinema_mode || cinematic_on)) {", draw)   # Lead 11-05: the cutscene's own state, swapped in and out
        self.assertIn("sun_occ = sun_occ_away; sun_occ_away = o;", draw)
        self.assertEqual(level.count("SUN FLARE on:"), 1)

    def test_lens_chain_alone_has_its_own_fraction(self):
        # #457 (her 2026-11-20): the corona and the god rays keep `visibility` as before; only the lens chain reads the lens fraction, the pin point read every frame
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        draw = level[level.index("static void draw_sun(void) {"):]
        draw = draw[:draw.index("/* WORLD SERIES, first person")]
        self.assertIn("const float shown = occl ? alpha * (float)sun_occ.visibility * (1.0f / 255.0f) : alpha;", draw)
        self.assertNotIn("expo_add(", draw)   # #218 removed 2026-12-02
        self.assertEqual(draw.count("sun_occ.lens"), 1)
        update = level[level.index("static void sun_occl_update(int rays) {"):]
        update = update[:update.index("\n}\n")]
        self.assertIn("if (!centre_read) sun_occ.centre = (uint8_t)sun_ray_clear(0);", update)
        self.assertIn("sun_occ.lens = sun_lens_smooth(sun_occ.lens, sun_lens_latest(&sun_occ), ticks);", update)
        self.assertIn("sun_occ.visibility = sun_occl_smooth(sun_occ.visibility, latest, ticks);", update)   # the corona's smoothing is untouched

    def test_draw_sits_on_the_translucent_list(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        detail = level.index("draw_space_detail();")
        sun = level.index("draw_sun();", detail)
        world = level.index("draw_list(1);", detail)
        self.assertLess(sun, world)


if __name__ == "__main__":
    unittest.main()

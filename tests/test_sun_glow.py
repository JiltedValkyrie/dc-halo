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
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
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
            subprocess.run([cc, "-std=gnu17", "-O2", "-w", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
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

    def test_cutscene_runs_no_rays_and_says_its_vram(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        draw = level[level.index("static void draw_sun(void) {"):]
        draw = draw[:draw.index("/* CALIBUR")]
        self.assertIn("else if (!pause_active) sun_occl_update();", draw)
        self.assertNotIn("sun_occ.visibility =", draw)   # gameplay's fade does not start from a cutscene's full
        self.assertEqual(level.count("SUN FLARE on:"), 1)

    def test_draw_sits_on_the_translucent_list(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        detail = level.index("draw_space_detail();")
        sun = level.index("draw_sun();", detail)
        world = level.index("draw_list(1);", detail)
        self.assertLess(sun, world)


if __name__ == "__main__":
    unittest.main()

"""F-MENU-BANNERS: the level banner pack (tools/assets/build_menu_banners.py) and its C reader (src/menu_banner_pack.h, tests/menu_banner_test.c), the crop
table, the menu wiring (frame sink, scene, page) and the docs. No disc needed: the tool's pure helpers run on synthetic art. Run: python tests/test_menu_banners.py"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_menu_banners as bmb  # noqa: E402
import build_credits_art as bca  # noqa: E402

SH4ZAM = Path(os.environ.get("SH4ZAM", str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam"))) / "include"


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


def art_with_window(colour=(200, 120, 40)):
    img = Image.new("RGB", (140, 114), (0, 0, 0))
    img.paste(colour, (0, 17, 140, 17 + 79))
    return img


class Tool(unittest.TestCase):
    def test_crop_table_is_the_one_she_and_cortana_set(self):
        self.assertEqual(bmb.CAMPAIGN, ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"))
        self.assertEqual(bmb.CAMPAIGN_CROP_Y, {"a10": 17, "a30": 17, "a50": 6, "b30": 17, "b40": 17, "c10": 17, "c20": 35, "c40": 17, "d20": 8, "d40": 17})
        self.assertEqual(len(bmb.MULTIPLAYER), 14)
        self.assertEqual(bmb.MULTIPLAYER[-1], "midship")
        self.assertEqual(bmb.MULTIPLAYER_CROP_Y["sidewinder"], 12)
        self.assertEqual(bmb.MULTIPLAYER_CROP_Y["putput"], 22)
        self.assertEqual(bmb.MULTIPLAYER_CROP_Y["boardingaction"], 24)
        self.assertEqual(bmb.MULTIPLAYER_CROP_Y["bloodgulch"], 24)
        self.assertEqual(bmb.MULTIPLAYER_CROP_Y["midship"], 26)
        self.assertEqual(bmb.DEFAULT_CROP_Y, 17)
        self.assertEqual(bmb.MIDSHIP_WINDOW, (220, 124, 41))

    def test_banner_is_256_by_128_rgb565_twiddled(self):
        blob = bmb.banner_from_art(art_with_window(), 17)
        self.assertEqual(len(blob), 65536)
        rgb = bca.rgb_of(bca.raw_decode(blob, 256, 128))
        self.assertEqual(rgb.shape, (128, 256, 3))
        for got, want in zip(rgb[64, 128], (200, 120, 40)):
            self.assertLessEqual(abs(int(got) - want), 8)   # one RGB565 step

    def test_banner_refuses_an_art_without_its_window(self):
        with self.assertRaises(ValueError):
            bmb.banner_from_art(Image.new("RGB", (140, 60)), 17)

    def test_midship_is_bgra_linear_with_224_row_padding(self):
        raw = bytearray(224 * 207 * 4)
        raw[0:4] = bytes((30, 20, 10, 255))          # B, G, R, A at texel (0, 0)
        art = bmb.midship_art(bytes(raw))
        self.assertEqual(art.size, (220, 207))
        self.assertEqual(art.getpixel((0, 0)), (10, 20, 30))
        self.assertEqual(len(bmb.midship_banner(bytes(raw))), 65536)
        with self.assertRaises(ValueError):
            bmb.midship_art(b"\0" * 100)

    def test_pack_round_trip(self):
        rows = [(name, bmb.banner_from_art(art_with_window(), 17)) for name in bmb.CAMPAIGN]
        data = bmb.pack(rows)
        self.assertEqual(len(data), 352 + 10 * 65536)   # 16 + 10 x 32 = 336, first texture at 352
        parsed = bmb.parse(data)
        self.assertEqual([r["name"] for r in parsed], list(bmb.CAMPAIGN))
        self.assertEqual(parsed[0]["offset"], 352)
        self.assertTrue(all(r["offset"] % 32 == 0 and r["length"] == 65536 for r in parsed))
        self.assertEqual(data[:4], b"DCBN")

    def test_c20_crop_and_gamma_are_cortanas(self):
        self.assertEqual(bmb.CAMPAIGN_CROP_Y["c20"], 35)
        self.assertEqual(bmb.CAMPAIGN_GAMMA, {"c20": 0.80})

    def test_gamma_table_is_the_formula(self):
        lut = bmb.gamma_lut(1.0)
        self.assertEqual(lut.tolist(), list(range(256)))   # 1.0 is the identity
        self.assertEqual(int(bmb.gamma_lut(0.80)[100]), 121)   # round(255 * (100 / 255) ** 0.8) = 121
        self.assertTrue(np.all(np.diff(bmb.gamma_lut(0.80).astype(int)) >= 0))   # monotone
        self.assertEqual(int(bmb.gamma_lut(0.80)[255]), 255)

    def test_only_c20_takes_the_gamma(self):
        rng = np.random.default_rng(11)
        art = Image.fromarray(rng.integers(0, 256, (114, 140, 3), dtype=np.uint8), "RGB")
        for name in bmb.CAMPAIGN:
            y0 = bmb.crop_y(bmb.CAMPAIGN_CROP_Y, name)
            plain = bmb.banner_from_art(art, y0)
            graded = bmb.banner_from_art(art, y0, bmb.CAMPAIGN_GAMMA.get(name, 1.0))
            if name == "c20":
                self.assertNotEqual(plain, graded)
                mean = lambda blob: bca.rgb_of(bca.raw_decode(blob, 256, 128)).mean()
                self.assertGreater(mean(graded), mean(plain))   # brighter, as Cortana asked
            else:
                self.assertEqual(plain, graded, name)           # byte-identical: no gamma step

    def test_row_limit_is_the_readers(self):
        self.assertEqual(bmb.MAX_ROWS, 16)
        self.assertIn("#define MENU_BANNER_MAX 16", read("src/menu_banner_pack.h"))

    def test_more_than_the_reader_takes_is_refused_both_ways(self):
        blob = bmb.banner_from_art(art_with_window(), 17)
        with self.assertRaises(ValueError):
            bmb.pack([("x", blob)] * 17)
        data = bytearray(bmb.pack([("a", blob)] * 10))
        data[8:12] = (17).to_bytes(4, "little")   # the count field of a pack that claims seventeen rows
        with self.assertRaises(ValueError):
            bmb.parse(bytes(data))

    def test_c_reader_takes_the_tool_pack_and_the_menu_host_test_passes(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))   # on PATH (the host test PATH: the MinGW bin folder first)
        if not cc:
            self.skipTest("host gcc unavailable")
        if not SH4ZAM.is_dir():
            self.skipTest("third_party/SH4DER-PVR/third_party/sh4zam is not in this tree (the frame sink includes it)")
        rows = [(name, bmb.banner_from_art(art_with_window(), 17)) for name in bmb.CAMPAIGN]
        with tempfile.TemporaryDirectory() as tmp:
            pak = Path(tmp) / "menu_banners_sp.pak"
            pak.write_bytes(bmb.pack(rows))
            exe = Path(tmp) / "menu_banner_test.exe"
            env = dict(os.environ, PATH=str(Path(cc).parent) + os.pathsep + os.environ.get("PATH", ""))
            sources = ("menu_draw.c", "menu_widgets.c", "menu_sink_frame.c", "font.c", "menu.c", "lang.c", "controls.c", "map.c", "video_costs.c")
            subprocess.run([cc, "-std=c11", "-fasm", "-include", str(ROOT / "tests/host_no_dialogs.h"), "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(SH4ZAM), str(ROOT / "tests" / "menu_banner_test.c"), *[str(ROOT / "src" / s) for s in sources], "-o", str(exe), "-lm"],
                           check=True, env=env)
            result = subprocess.run([str(exe), str(pak)], capture_output=True, text=True, env=env, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("menu_banner_test: ok", result.stdout)


class Wiring(unittest.TestCase):
    def test_frame_sink_records_and_the_hud_sink_has_no_pictures(self):
        frame = read("src/menu_sink_frame.c")
        self.assertIn("sink->image = frame_image;", frame)
        self.assertIn("if (set == MW_IMAGE_END) {", frame)
        self.assertIn("banners->free();", frame)
        hud = read("src/menu_sink_hud.c")
        self.assertIn("sink->image = NULL;", hud)   # the resident pause: no pictures (VRAM for the game)

    def test_scene_registers_draws_and_frees(self):
        scene = read("src/scene.c")
        self.assertIn('#include "menu_banner.h"', scene)
        self.assertIn("menu_frame_set_banners(&banner_owner);", scene)
        self.assertIn("static int banner_load(int set) { return scene_ready() ? menu_banner_load(set) : 0; }", scene)
        self.assertIn("menu_frame_banner(&set,&id,&bx,&by,&bw,&bh)", scene)
        self.assertIn("quad(picture,SX(bx),(float)by,bw*x_squeeze,(float)bh,1,1,1050,0xffffffff);", scene)
        shutdown = scene[scene.index("void scene_shutdown(void) {"):]
        self.assertIn("banner_free();", shutdown[:600])
        self.assertIn("menu_frame_banner_forget();", scene)

    def test_page_asks_only_on_the_title_level_select(self):
        draw = read("src/menu_draw.c")
        self.assertIn("#define BANNER_X 336", draw)   # UI-11: the picture on the art side, right of the panel
        self.assertIn("#define BANNER_W 288", draw)   # UI-11: 288 wide on both themes
        self.assertIn("#define BANNER_H ((BANNER_W * 152 + 135) / 270)", draw)
        self.assertIn("#define BANNER_CARD_TOP 208", draw)
        self.assertIn("s->image(s->user, MW_IMAGE_SP, level, BANNER_X, BANNER_Y, BANNER_W, BANNER_H)", draw)
        self.assertIn("if (!active && !p->info->level_paused && page_banner(p, m->level)) p->card_top = BANNER_CARD_TOP;", draw)
        self.assertIn("if (s->image) s->image(s->user, MW_IMAGE_BEGIN", draw)
        self.assertIn("if (s->image) s->image(s->user, MW_IMAGE_END", draw)

    def test_start_point_row_is_gone_from_the_release_menu(self):
        # her 11-03 order: no START POINT for players; F-DEBUG-START-POINTS (Lead 11-07): a dev image (menu_dev_image) only, menu_test.c drives both
        draw = read("src/menu_draw.c")
        self.assertIn("section_row = dev ? diff_row + 1 : -1;", draw)
        self.assertIn("const int rows = (active ? 6 : 3) + dev;", draw)
        menu = read("src/menu.c")
        self.assertIn("const int dev=menu_dev_image!=0;", menu)
        self.assertIn("section_row=dev?difficulty_row+1:-1;", menu)
        self.assertIn("if(!dev || m->start_section<0 || m->start_section>=sections) m->start_section=0;", menu)
        self.assertIn("level_set_start_section(menu.start_section);", read("src/main.c"))   # 0 on a release image

    def test_makefile_builds_the_banner_object(self):
        self.assertIn("build/menu_banner.o", read("Makefile"))

    def test_verify_knows_the_pack(self):
        self.assertIn("menu_banners_sp.pak", read("tools/verify_build_inputs.py"))

    def test_docs_say_the_row_is_gone_and_track_the_banner(self):
        controls = read("docs/CONTROLS.md")
        self.assertIn("Removed 2026-11-03", controls)
        self.assertNotIn("DIFFICULTY (left/right, Easy through Legendary) and START POINT", controls)
        tracker = read("docs/plans/FEATURE_GAPS.md")
        self.assertIn("| F-MENU-BANNERS |", tracker)
        self.assertIn("PARKED 11-03", tracker)


if __name__ == "__main__":
    unittest.main()

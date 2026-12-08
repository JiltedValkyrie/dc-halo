"""The difficulty badge (src/menu_icons.h): Halo CE's difficulty icons at the top right of the OUTPOST contract cards (the contract's fixed rating) and the FIREFIGHT
card (the player's DIFFICULTY). tests/menu_icons_test.c (the file check, the mapping, the blend, the frame blit, the pages, the squares without icons) and the pins
that keep the converter, the disc and the loader in step."""
import importlib.util
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "assets_build" / "menu" / "fonts.pak"
MSYS_GCC = Path("C:/msys64/mingw64/bin/gcc.exe")
SOURCES = ("menu_draw.c", "menu_widgets.c", "menu_sink_frame.c", "font.c", "menu.c", "lang.c", "controls.c", "map.c", "video_costs.c")


def host_cc():
    return shutil.which(os.environ.get("CC", "gcc")) or (str(MSYS_GCC) if MSYS_GCC.exists() else None)


def host_env(cc):
    env = dict(os.environ)
    env["PATH"] = str(Path(cc).parent) + os.pathsep + env.get("PATH", "")
    return env


def extractor():
    spec = importlib.util.spec_from_file_location("extract_menu_graphics", ROOT / "tools" / "extract-menu-graphics.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class MenuIcons(unittest.TestCase):
    def test_host_checks(self):
        cc = host_cc()
        if not cc or not PACK.exists():
            self.skipTest("needs compiler and fonts.pak")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "menu_icons_test.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/menu_icons_test.c"),
                            *[str(ROOT / "src" / s) for s in SOURCES], "-o", str(exe), "-lm"], check=True, env=host_env(cc))
            result = subprocess.run([str(exe), str(PACK)], capture_output=True, text=True, env=host_env(cc))
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("menu_icons_test: ok", result.stdout)

    def test_converter_matches_the_header(self):
        header = (ROOT / "src" / "menu_icons.h").read_text(encoding="utf-8")
        w = int(re.search(r"#define MENU_ICON_W (\d+)", header).group(1))
        h = int(re.search(r"#define MENU_ICON_H (\d+)", header).group(1))
        tool = extractor()
        self.assertEqual((tool.ICON_W, tool.ICON_H), (w, h))
        self.assertEqual(tool.DIFFICULTY_TAG, r"ui\shell\main_menu\difficulty_select\difficulty_options")   # Halo CE's own four icons, not a drawing of ours

    def test_built_file_when_present(self):
        built = ROOT / "assets_build" / "menu" / "difficulty.argb"
        if not built.exists():
            self.skipTest("run python tools/extract-menu-graphics.py")
        data = built.read_bytes()
        self.assertEqual(data[:4], b"DIF1")
        self.assertEqual(len(data), 12 + 4 * 32 * 35 * 2)

    def test_disc_and_loader(self):
        sort = (ROOT / "tools" / "disc_sort.py").read_text(encoding="utf-8")
        self.assertRegex(sort, r'ROOT_FILES = \([^)]*"difficulty\.argb"')   # a boot file: read with the fonts
        main = (ROOT / "src" / "main.c").read_text(encoding="utf-8")
        self.assertIn('disc_fopen("/cd/difficulty.argb", "rb")', main)
        self.assertIn("menu_draw_set_icon_hook(menu_frame_icon);", main)
        boot = main[main.index('font_load("/cd/fonts.pak");'):]
        self.assertLess(boot.index('font_load("/cd/fonts.pak");'), boot.index("difficulty_icons_load();"))
        draw = (ROOT / "src" / "menu_draw.c").read_text(encoding="utf-8")
        self.assertNotIn("star_row", draw)   # the squares are only the fallback of badge_draw
        self.assertEqual(draw.count("c.badge = contract_badge(k->stars);"), 3)   # CONTINUE, CONTRACTS, the briefing
        self.assertIn("c.badge = best < 0 ? 0 : (int)menu_icon_of_level((unsigned)best) + 1;", draw)   # FIREFIGHT: the hardest DIFFICULTY beaten (pass 2)
        self.assertIn("c.badge_slate = 1;", draw)                                                     # small slate squares right of the title


if __name__ == "__main__":
    unittest.main()

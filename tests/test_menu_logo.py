"""The menu logo: tracked source, baked by tools/extract-menu-graphics.py in any format; a missing source is a loud error."""
import importlib.util
import re
import struct
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("extract_menu_graphics", ROOT / "tools" / "extract-menu-graphics.py")
tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tool)
WHITE = ROOT / "tools/assets/data/menu_logo_white.png"


class Logo(unittest.TestCase):
    def test_source_tracked_not_editable(self):
        text = (ROOT / "tools/extract-menu-graphics.py").read_text(encoding="utf-8")
        self.assertNotIn("assets_editable", text)
        self.assertEqual(tool.LOGOS[0][1], WHITE)
        self.assertTrue(WHITE.is_file())

    def test_title_logo(self):
        """F-MENU-LOGO option B: the title page's own art, 800 x 120 on a 1024 x 128 PAL4 canvas, white; the menu's logo stays the white one."""
        row = tool.LOGOS[1]
        self.assertEqual((row[0], row[2], row[3]), ("logo_title.argb", (1024, 128), "PAL4"))
        b = tool.bake_logo(row[1], row[2], row[3])
        self.assertEqual(b[:4], b"DCLG")
        self.assertEqual(struct.unpack_from("<4H", b, 4), (1024, 128, 800, 120))
        self.assertEqual(len(b), 16 + 32 + 65536)
        self.assertEqual({w & 0xfff for w in struct.unpack_from("<16H", b, 16)}, {0xfff})

    def test_title_lockup_height_is_the_art(self):
        """F-TITLE-LOCKUP: menu_draw.c sets the word line under MW_TITLE_LOGO_H, scene.c draws the art's own height at 576 wide: they must agree."""
        h = (ROOT / "src/menu_widgets.h").read_text(encoding="utf-8")
        w, lh = (int(re.search(r"#define %s (\d+)" % n, h).group(1)) for n in ("MW_TITLE_LOGO_W", "MW_TITLE_LOGO_H"))
        self.assertEqual(lh, 120 * w // 800)   # logo_title.argb's 800 x 120 art (test_title_logo)

    def test_sizes_per_format(self):
        for fmt, size in (("PAL4", 16384 + 32), ("PAL8", 32768 + 512), ("ARGB4444", 65536)):
            b = tool.bake_logo(WHITE, (512, 64), fmt)
            self.assertEqual(b[:4], b"DCLG")
            self.assertEqual(struct.unpack_from("<4H", b, 4), (512, 64, 320, 48))
            self.assertEqual(len(b), 16 + size, fmt)

    def test_pal4_keeps_the_alpha(self):
        from PIL import Image
        art = Image.open(WHITE).convert("RGBA")
        b = tool.bake_logo(WHITE, (512, 64), "PAL4")
        palette = struct.unpack_from("<16H", b, 16)
        texels = b[48:]
        for x, y in ((0, 0), (17, 3), (160, 24), (319, 47), (101, 30)):
            at = tool.twiddle_index(x, y, 512, 64)
            word = palette[(texels[at >> 1] >> (4 * (at & 1))) & 15]
            self.assertEqual(word >> 12, art.getpixel((x, y))[3] >> 4)

    def test_twiddle_is_a_permutation(self):
        seen = {tool.twiddle_index(x, y, 512, 64) for y in range(64) for x in range(512)}
        self.assertEqual(seen, set(range(512 * 64)))

    def test_missing_source_is_loud(self):
        with tempfile.TemporaryDirectory() as d, self.assertRaises(ValueError):
            tool.bake_logo(Path(d) / "none.png", (512, 64), "PAL4")


if __name__ == "__main__":
    unittest.main()

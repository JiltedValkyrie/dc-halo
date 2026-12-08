"""#522: Greek and Japanese in the pause. The pause uploads three 4-bit atlases into 40 KB of VRAM (menu_sink_hud.c DOSSIER_VRAM_MAX) and reads the pak whole into 48 KB of RAM
(DOSSIER_PAK_RAM); a pak that needs more is refused and the pause draws English in the HUD fonts. The Greek pak packed 125 + 98 + 66 rows (48 KB): refused every pause."""
import re
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
HUD = (ROOT / "src" / "menu_sink_hud.c").read_text(encoding="utf-8")
LANG_C = (ROOT / "src" / "lang.c").read_text(encoding="utf-8")
LANG_H = (ROOT / "src" / "lang.h").read_text(encoding="utf-8")
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


def atlas_vram(blobs):
    """What dossier_upload takes of VRAM for three font blobs: width x (height padded to a power of two) / 2 (a width under that height is refused there: counted as is)."""
    total = 0
    for blob in blobs:
        w, h = struct.unpack_from("<2H", blob, 8)
        th = 8
        while th < h:
            th *= 2
        total += w * th // 2
    return total


class GreekPak(unittest.TestCase):
    def test_the_greek_atlases_fit_the_pause_vram(self):
        import convert_fonts as cf
        blobs = cf.build_el_pak()
        self.assertEqual(len(blobs), 3)
        self.assertLessEqual(atlas_vram(blobs), 40 * 1024)   # DOSSIER_VRAM_MAX; the loose pack made 49,152
        self.assertLessEqual(sum(len(b) for b in blobs) + 8 + 36, 48 * 1024)   # DOSSIER_PAK_RAM

    def test_dense_packing_places_every_glyph_once_and_inside_the_atlas(self):
        import convert_fonts as cf
        glyphs = [(w, h, None) for w, h in ((9, 12), (5, 7), (12, 12), (3, 4), (8, 9), (200, 5), (60, 12), (60, 12), (30, 3))]
        pos, height = cf.pack(glyphs, True)
        self.assertEqual(len(pos), len(glyphs))
        boxes = [(x, y, x + g[0], y + g[1]) for (x, y), g in zip(pos, glyphs)]
        for (_, _, x1, y1) in boxes:
            self.assertLessEqual(x1, cf.ATLAS_W)
            self.assertLessEqual(y1, height)
        for i, a in enumerate(boxes):
            for b in boxes[i + 1:]:
                self.assertTrue(a[2] <= b[0] or b[2] <= a[0] or a[3] <= b[1] or b[3] <= a[1], (a, b))
        self.assertLess(cf.pack(glyphs, True)[1], cf.pack(glyphs)[1] + 1)

    def test_the_other_paks_keep_the_loose_pack(self):
        """Latin, Russian and the whole Japanese pak bytes are pinned elsewhere: only the Greek menu pak and the Japanese pause pak ask for dense packing."""
        text = (ROOT / "tools" / "assets" / "convert_fonts.py").read_text(encoding="utf-8")
        self.assertEqual(text.count("dense=True"), 2)   # the Greek menu pak and the Japanese pause pak
        self.assertIn("exo_track=EXO2_TRACK, dense=True) for row, em in enumerate(JA_EM)]", text)


class PauseGates(unittest.TestCase):
    def test_a_big_pak_is_refused_before_it_is_read(self):
        gate = HUD.index("const size_t pak = font_pak_size(pak_path);")
        self.assertLess(gate, HUD.index("font_dossier_load(pak_path)"))
        self.assertIn("if (pak > DOSSIER_PAK_RAM) {", HUD)
        self.assertIn('printf("DOSSIER: pause keeps the HUD fonts (%s is %lu KB, the pause takes %lu KB)\\n"', HUD)

    def test_the_serial_rows_stay(self):
        self.assertIn('printf("DOSSIER: pause keeps the HUD fonts (RAM %lu KB free, %lu KB needed)\\n"', HUD)
        self.assertIn('printf("DOSSIER: pause keeps the HUD fonts (VRAM %lu KB free)\\n"', HUD)
        self.assertIn('printf("LANG: %s not loaded (%s, RAM %lu KB free): English text\\n"', LANG_C)

    def test_the_japanese_pak_does_not_fit_the_pause(self):
        """617 KB of pak and 768 KB of atlas against 48 KB and 40 KB: the whole Japanese pak never fits the pause (its first page has a small pak of its own, tests/test_ja_pause_pak.py); it is only sized, never read, there."""
        pak = ROOT / "assets_build" / "menu" / "dossier_fonts_ja.pak"
        if not pak.is_file():
            self.skipTest("no ja pak built")
        data = pak.read_bytes()
        self.assertGreater(len(data), 48 * 1024)
        blobs = [data[struct.unpack_from("<I", data, 8 + i * 12 + 4)[0]:][:struct.unpack_from("<I", data, 8 + i * 12 + 8)[0]] for i in range(3)]
        self.assertGreater(atlas_vram(blobs), 40 * 1024)


class PauseFloor(unittest.TestCase):
    def test_the_pause_table_has_its_own_floor_a_match_does_not(self):
        self.assertIn("#define LANG_PAUSE_FLOOR (LANG_RAM_FLOOR - 128u * 1024u)", LANG_H)
        self.assertLess(LANG_H.index("#define LANG_RAM_FLOOR"), LANG_H.index("#define LANG_PAUSE_FLOOR"))
        self.assertIn("int lang_table_open(void) { return table_open_floor(LANG_RAM_FLOOR); }", LANG_C)
        self.assertIn("int lang_table_open_paused(void) { return table_open_floor(LANG_PAUSE_FLOOR); }", LANG_C)
        self.assertIn("{ if (mp_mode) lang_table_open(); else lang_table_open_paused(); }", LEVEL)   # a match runs on behind its pause
        self.assertEqual(len(re.findall(r"lang_table_open\(\)", (ROOT / "src" / "main.c").read_text(encoding="utf-8", errors="replace"))), 1)   # the title menu: the full floor

    def test_the_pause_floor_leaves_the_pak_and_its_gate_whole(self):
        """The pak gate asks DOSSIER_PAK_RAM (48 KB) + the upload buffer (16 KB) over the floor; the table (a 64 KB table at most) then asks size + floor - 128 KB: always met after the pak."""
        self.assertIn("DOSSIER_PAK_RAM + DOSSIER_UPLOAD_RAM + DOSSIER_RAM_FLOOR", HUD)
        for name in ("lang_el.bin", "lang_ja.bin", "lang_fr.bin"):
            f = ROOT / "assets_build" / "disc" / name
            if f.is_file():
                self.assertLessEqual(f.stat().st_size, 64 * 1024)


if __name__ == "__main__":
    unittest.main()

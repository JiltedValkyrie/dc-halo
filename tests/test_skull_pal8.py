"""#474 (her pick 2026-11-24): the held skull's map is 32 x 32, 8 bit palette (pak fmt 4), no mips: 1,024 B of VRAM, 2,048 B on the disc.

Bake side: skull_model.build_bitmap. Runtime side: level.c puts the palette in PVR palette RAM bank 0 (pak flag TEX_F_PAL0 = 16, entries 0..255) and only the texels in VRAM, no mip
chain, one size. The banks every other level user takes stay clear: sun ramp bank 2, volume light bank 3, HUD / JG / subtitles 4 bit bank 29 (entries 464..479), DOSSIER 4 bit bank 30
(entries 480..495)."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import skull_model as K  # noqa: E402

LEVEL = (ROOT / "src/level.c").read_text(encoding="latin-1")


def define(path, name):
    m = re.search(r"#define\s+" + name + r"\s+(\d+)", (ROOT / path).read_text(encoding="latin-1"))
    return int(m.group(1))


class Bake(unittest.TestCase):
    def test_the_sizes(self):
        self.assertEqual(K.OWN_SIDE, 32)
        self.assertEqual(K.PAL8_HEAD, 1024)
        self.assertEqual((K.F_TWIDDLE, K.F_PAL0), (1, 16))

    def test_the_bitmap_is_one_level_pal8_on_bank_0(self):
        try:
            row, data, _img = K.build_bitmap()
        except (SystemExit, OSError, KeyError) as error:
            self.skipTest(f"the Xbox map is not reachable: {error}")
        self.assertEqual((row[4], row[5], row[6], row[7]), (32, 4, 17, 1))   # side, fmt 4, twiddled + bank 0, one level
        self.assertEqual(len(row[8]), 1024 + 32 * 32)
        self.assertEqual((data["format"], data["mips"], data["bytes"]), ("pal8", 1, 2048))
        self.assertEqual(row[6] & 4, 0)   # no mip flag: texcap / the VRAM fit never see a shrinkable picture


class Runtime(unittest.TestCase):
    def test_flag_16_is_the_bank_0_flag_and_unused_elsewhere(self):
        self.assertIn("#define TEX_F_PAL0 16u", LEVEL)
        self.assertIn("(e->flags & TEX_F_PAL0) ? 0u : TEX_PAL8_BANK", LEVEL)
        self.assertNotRegex(LEVEL, r"->flags\s*&\s*16u?\b")
        self.assertEqual(len(re.findall(r"\btex_pal8_bank\(e\)", LEVEL)), 2)   # the palette upload and the pvr format, both through the one helper
        self.assertNotIn("TEX_PAL8_BANK * 256u", LEVEL)

    def test_palette_ram_users_in_a_level_stay_clear_of_entries_0_to_255(self):
        self.assertEqual(define("src/level.c", "TEX_PAL8_BANK"), 3)
        self.assertEqual(define("src/sun_glow.h", "SUN_GLOW_PAL_BANK"), 2)
        for path, name, bank in (("src/hud.c", "HUD_PAL_BANK", 29), ("src/ja_glyphs.c", "JG_PAL_BANK", 29), ("src/subtitles.c", "SUBS_PAL_BANK", 29),
                                 ("src/menu_sink_hud.c", "DOSSIER_PAL_BANK", 30)):
            self.assertEqual(define(path, name), bank, name)   # 4 bit bank n = entries 16n..16n+15: 464..479 and 480..495, over 8 bit banks 1
        for path in ("src/hud.c", "src/menu_sink_hud.c", "src/level.c"):
            text = (ROOT / path).read_text(encoding="latin-1")
            for m in re.finditer(r"pvr_set_pal_entry\(([^;]*)\);", text):
                self.assertNotRegex(m.group(1), r"^\s*(\d|1[0-9]\d|2[0-4]\d|25[0-5])\s*[,+]", path)   # no literal entry under 256

    def test_the_upload_sets_the_level_format_and_resyncs_the_4_bit_entries(self):
        body = LEVEL[LEVEL.index("static pvr_ptr_t upload_texture("):]
        body = body[:body.index("    free(tmp);\n#if DCE_MULTIPLAYER")]   # the upload-once branch (5db13719) frees tmp earlier, so the slice ends at the function's own free
        self.assertIn("pvr_set_pal_format(PVR_PAL_ARGB8888);", body)
        self.assertIn("menu_hud_dossier_palette();", body)
        self.assertIn("pvr_txr_load((uint8_t *)tmp + TEX_PAL8_HEAD, mem, texels);", body)   # texels only: the palette is not in VRAM
        self.assertIn("memalign(32,", LEVEL[LEVEL.index("static pvr_ptr_t upload_texture("):][:200])   # 4 B palette reads from a 32 aligned buffer


if __name__ == "__main__":
    unittest.main()

"""#405 (her b40 report: the volume light shaft draws in hard steps; her GO 2026-11-15, Gouache: palette, 64 px). The bitmap is baked as an 8 bit palette texture
(pak fmt 4: 256 ARGB8888 entries, then one twiddled index byte a texel, one level) so its alpha ramp has 8 bits, not ARGB4444's 16 steps. OpenCE's draw (alpha blend) stays.
Pins: the blob's layout and what it decodes to, the one bitmap that takes it, the game's upload (palette to bank 3, texels alone to VRAM), the format word, and that the
bank is free of the other palette users (the sun ramp, the HUD's and the DOSSIER's 4 bit banks)."""
import re
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cbm  # noqa: E402


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace(chr(13) + chr(10), chr(10))


def ramp(side=64):
    """A shaft like the tag's: a blue-white colour, alpha rising smoothly down the picture with a little streak across."""
    y, x = np.mgrid[0:side, 0:side].astype(np.float32)
    a = np.clip(200.0 * (y / (side - 1)) ** 1.5 + 6.0 * np.sin(x * 0.7), 0, 255)
    return np.stack([np.full_like(a, 150.0) + 40.0 * y / side, np.full_like(a, 190.0), np.full_like(a, 235.0), a], -1).astype(np.uint8)


class Pal8Blob(unittest.TestCase):
    def test_layout_and_round_trip(self):
        src = ramp()
        blob = cbm.pal8_encode(src)
        self.assertEqual(len(blob), cbm.PAL8_HEAD + 64 * 64)                       # 1,024 B of palette, one byte a texel, one level
        self.assertEqual(cbm.PAL8_HEAD, 256 * 4)
        dec = cbm.pal8_decode(blob, 64)
        err = dec.astype(np.float32) - src.astype(np.float32)
        self.assertLess(float(np.abs(err[..., 3]).max()), 4.0)                     # the alpha: within a few 8 bit levels everywhere (4444 truncation is up to 16)
        self.assertLess(float(np.sqrt((err ** 2).mean())), 2.0)
        self.assertGreater(len(np.unique(dec[..., 3])), 60)                        # far more alpha steps than ARGB4444's 16
        self.assertEqual(blob, cbm.pal8_encode(src))                               # the same bytes every bake (seeded)

    def test_the_index_is_twiddled_as_the_pvr_reads_it(self):
        src = np.zeros((8, 8, 4), np.uint8)
        src[..., 3] = 255
        src[2, 5] = (255, 0, 0, 255)                                               # x 5, y 2
        blob = cbm.pal8_encode(src)
        index = np.frombuffer(blob, np.uint8, 64, cbm.PAL8_HEAD)
        argb = np.frombuffer(blob, "<u4", 256)
        t = (cbm.spread(np.array([5])) << 1 | cbm.spread(np.array([2])))[0]        # x on the odd bits, y on the even (twiddle_order)
        self.assertEqual(int(argb[index[t]]), 0xFFFF0000)                          # ARGB, as pvr_set_pal_entry takes it in PVR_PAL_ARGB8888
        self.assertTrue(np.array_equal(cbm.pal8_decode(blob, 8), src))

    def test_one_bitmap_takes_it(self):
        self.assertEqual(cbm.PAL8_BITMAPS, {"levels\\b40\\bitmaps\\b40_volumelight": 64})   # one a map: the game has one free 8 bit bank in a level
        self.assertEqual(cbm.FMT_PAL8, 4)
        text = read("tools/assets/convert_bitmaps.py")
        self.assertIn("pal8 = tag.path.lower() in PAL8_BITMAPS and bi == 0 and not cc and not height and fmt == FMT_4444", text)
        self.assertIn("            levels = levels[:1]   # one level:", text)       # no chain: texcap.h and the fit ladder leave the entry alone
        self.assertIn("            fmt, blob = FMT_PAL8, pal8_encode(np.asarray(levels[0]).astype(np.uint8))\n        elif use_vq:", text)
        self.assertIn("        return min(side_for(w, h, limit), PAL8_BITMAPS[path.lower()]), 0   # #405", text)


class Game(unittest.TestCase):
    def setUp(self):
        self.level = read("src/level.c")

    def test_format_word(self):
        self.assertIn("#define TEX_FMT_PAL8 4\n#define TEX_PAL8_BANK 3u\n#define TEX_PAL8_HEAD 1024u\n", self.level)
        self.assertIn("    if (e->fmt == TEX_FMT_PAL8) return PVR_TXRFMT_PAL8BPP | PVR_TXRFMT_8BPP_PAL(tex_pal8_bank(e)) | PVR_TXRFMT_TWIDDLED;   /* #405 */", self.level)
        # the skull ball on a TORCH_C image (NM final, 5db13719): 16 bit ARGB4444 expanded at upload, bank 0 free for b40's normal map palette; other images keep it on bank 0
        self.assertIn("if (e->fmt == TEX_FMT_PAL8 && (e->flags & TEX_F_PAL0)) return PVR_TXRFMT_ARGB4444 | PVR_TXRFMT_TWIDDLED;", self.level)

    def test_upload_splits_palette_and_texels(self):
        up = self.level[self.level.index("static pvr_ptr_t upload_texture(const pak_texture *e) {"):self.level.index("static uint32_t pvr_format(const pak_texture *e) {")]
        self.assertIn("if (read_ok && e->fmt == TEX_FMT_PAL8) {", up)
        self.assertIn("const uint32_t texels = e->size > TEX_PAL8_HEAD ? (e->size - TEX_PAL8_HEAD + 31) & ~31u : 0u;", up)   # a short entry uploads nothing
        self.assertIn("if (texels && (mem = pvr_mem_malloc(texels))) {", up)                                                 # VRAM holds the texels only
        self.assertIn("pvr_set_pal_format(PVR_PAL_ARGB8888);", up)
        self.assertIn("for (unsigned i = 0; i < 256u; i++) pvr_set_pal_entry(tex_pal8_bank(e) * 256u + i, ((const uint32_t *)tmp)[i]);", up)   # bank 3 (the volume light), bank 0 for the skull (flag 16)
        self.assertIn("menu_hud_dossier_palette();", up)                                                                      # as the sun ramp does after the format change
        self.assertIn("pvr_txr_load((uint8_t *)tmp + TEX_PAL8_HEAD, mem, texels);", up)
        self.assertLess(up.index("if (read_ok && e->fmt == TEX_FMT_PAL8) {"), up.index("if (read_ok && (mem = pvr_mem_malloc((e->size + 31) & ~31u)))"))
        self.assertIn("    } else\n    if (read_ok && (mem = pvr_mem_malloc((e->size + 31) & ~31u)))", up)                    # every other format: the upload as it was

    def test_the_bank_is_free(self):
        lo, hi = 3 * 256, 4 * 256 - 1
        sun = int(re.search(r"#define SUN_GLOW_PAL_BANK (\d+)", read("src/sun_glow.h")).group(1))
        hud = int(re.search(r"#define HUD_PAL_BANK (\d+)", read("src/hud.c")).group(1))
        dossier = int(re.search(r"#define DOSSIER_PAL_BANK (\d+)", read("src/menu_sink_hud.c")).group(1))
        subs = int(re.search(r"#define SUBS_PAL_BANK (\d+)", read("src/subtitles.c")).group(1))
        self.assertNotEqual(sun, 3)
        for bank4 in (hud, dossier, subs):
            self.assertFalse(lo <= bank4 * 16 <= hi, bank4)                        # the 4 bit banks in a level sit in 8 bit bank 1
        self.assertIn("bank 3 (768..1023) the one pak texture of fmt 4 a map may hold (#405", read("src/sun_glow.h"))
        self.assertEqual(len(re.findall(r"8BPP_PAL\(", self.level)), 3)            # the sun ramp, this, and the NORMAL MAPS multi-pass's one palette (b27, bank 3 on a10 / c20 only: no volume light there; tests/test_torch_c_palette.py pins it)


if __name__ == "__main__":
    unittest.main()

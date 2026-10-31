"""tools/assets/texture_audit.py (read only): the measures and the quantisers on a synthetic smooth ramp, no retail data needed."""
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_bitmaps as cbm  # noqa: E402
import texture_audit as ta  # noqa: E402


def ramp(n=64):
    x = np.linspace(0, 1, n, dtype=np.float32)
    g = np.tile((20 + 40 * x)[None, :], (n, 1))          # a slow dark ramp: 40 grey levels over 64 texels
    rgba = np.stack([g * 1.0, g * 0.8, g * 1.2, np.full_like(g, 255)], -1)
    return np.clip(rgba, 0, 255).astype(np.uint8)


class Audit(unittest.TestCase):
    def test_dither_removes_the_bands_of_a_ramp(self):
        src = ramp()
        mask = ta.smooth_mask(src)
        plain = ta.unpack_rgba(ta.dither_pack(src, cbm.FMT_4444, False), cbm.FMT_4444)
        dith = ta.unpack_rgba(ta.dither_pack(src, cbm.FMT_4444, True), cbm.FMT_4444)
        a, b = ta.measure(src, plain, mask), ta.measure(src, dith, mask)
        self.assertLess(b["smooth_rms"], a["smooth_rms"] * 0.6)   # the staircase keeps its half step error, the dither averages out
        self.assertLess(b["run"], a["run"])                        # long runs of one colour are the bands

    def test_the_pak_decoder_reads_what_the_encoder_wrote(self):
        rng = np.random.default_rng(5)
        src = rng.integers(0, 256, (64, 64, 4), dtype=np.uint8)
        src[..., 3] = 255
        px = [cbm.pack_pixels(src, cbm.FMT_565)]
        raw = cbm.twiddled_bytes(px[0])
        dec = ta.decode_blob(raw, 64, 0, cbm.FMT_565, cbm.F_TWIDDLE, 1)
        self.assertTrue(np.array_equal(dec[..., :3] >> 3, src[..., :3] >> 3) or (np.abs(dec[..., :3].astype(int) - src[..., :3]) <= 8).all())

    def test_mip_bytes_match_the_known_blobs(self):
        self.assertEqual(ta.mip_bytes(128, 0, 8, 2.0), 43690)   # the raw 565 figure of docs/archive/graphics/PALETTE_TEXTURES.md
        self.assertEqual(ta.mip_bytes(256, 0, 9, 1.0) + 1024, 88405)   # PAL8 256 px with the 1 KB palette

    def test_read_only_refuses_assets_build(self):
        with self.assertRaises(SystemExit):
            ta.main(["--map", "a10", "--out", str(ROOT / "assets_build" / "x")])


if __name__ == "__main__":
    unittest.main()

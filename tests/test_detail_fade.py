"""Detail map grey fade (OpenCE bitmaps/bitmap_extract.c detail map usage + bitmap_utilities.c bitmap_fade) in
convert_bitmaps. Synthetic fixtures only; no game data."""
import importlib.util
import unittest
from pathlib import Path
from types import SimpleNamespace

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent


def load(name):
    spec = importlib.util.spec_from_file_location(name, ROOT / "tools" / "assets" / f"{name}.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


bitmaps = load("convert_bitmaps")
GREY = (0x7F, 0x7F, 0x7F, 0xFF)


def noise_chain(side=128, seed=3):
    rng = np.random.default_rng(seed)
    rgba = rng.integers(0, 256, (side, side, 4), dtype=np.uint8)
    return bitmaps.mip_chain(Image.fromarray(rgba, "RGBA"), side)


def is_grey(img):
    return (np.asarray(img) == np.array(GREY, np.uint8)).all()


def xbox_fade(f):
    """Reference: OpenCE bitmap_fade on one channel value with fade colour c."""
    a = int(np.floor(min(max(f, 0.0), 1.0) * 256 + 0.5))
    return lambda v, c: (v * (256 - a) + c * a + 0x7F) >> 8


class DetailFadeTests(unittest.TestCase):
    def test_mip0_untouched_at_fade0_shift0(self):
        levels = noise_chain()
        out = bitmaps.detail_fade(levels, 7, 0.0, 0)
        self.assertTrue((np.asarray(out[0]) == np.asarray(levels[0])).all())
        self.assertEqual(len(out), len(levels))

    def test_last_mip_exact_grey(self):
        levels = noise_chain()   # 8 levels, 128 .. 1
        out = bitmaps.detail_fade(levels, len(levels) - 1, 0.0, 0)
        self.assertTrue(is_grey(out[-1]))
        self.assertFalse(is_grey(out[-2]))

    def test_middle_mip_matches_formula(self):
        levels = noise_chain()
        out = bitmaps.detail_fade(levels, 7, 0.3, 0)
        f = 3 / (7 * 0.7 + 0.3)
        fade = xbox_fade(f)
        src = np.asarray(levels[3]).astype(np.int64)
        want = np.stack([fade(src[..., c], GREY[c]) for c in range(4)], -1)
        self.assertTrue((np.asarray(out[3]) == want).all())

    def test_fade1_every_mip_past_base_grey(self):
        levels = noise_chain()
        out = bitmaps.detail_fade(levels, 7, 1.0, 0)
        self.assertTrue((np.asarray(out[0]) == np.asarray(levels[0])).all())
        for img in out[1:]:
            self.assertTrue(is_grey(img))

    def test_shift_offsets_index(self):
        levels = noise_chain()
        # Xbox 256 px source (8 mips past base) stored at 128: our mip 0 is Xbox mip 1, already part grey
        shifted = bitmaps.detail_fade(levels, 8, 0.0, 1)
        self.assertFalse((np.asarray(shifted[0]) == np.asarray(levels[0])).all())
        ref = bitmaps.detail_fade([levels[0]] * 2, 8, 0.0, 0)[1]
        self.assertTrue((np.asarray(shifted[0]) == np.asarray(ref)).all())
        self.assertTrue(is_grey(shifted[-1]))      # Xbox mip 8 = 8/8
        self.assertFalse(is_grey(shifted[-2]))

    def test_zero_mip_source(self):
        levels = noise_chain(8)
        out = bitmaps.detail_fade(levels, 0, 0.0, 0)
        self.assertTrue((np.asarray(out[0]) == np.asarray(levels[0])).all())
        for img in out[1:]:
            self.assertTrue(is_grey(img))


def fake_detail(side=256, fade=0.0, seed=5):
    rng = np.random.default_rng(seed)
    bgra = rng.integers(0, 256, (side, side, 4), dtype=np.uint8)
    bgra[..., 3] = rng.integers(0, 256, (side, side), dtype=np.uint8)   # alpha present: still 565
    data = bgra.tobytes()
    bd = {"width": side, "height": side, "format": "a8r8g8b8", "flags": 0, "type": "2d texture",
          "pixel data offset": 0, "pixel data size": len(data), "mipmap count": side.bit_length() - 1}
    node = {"type": "2d textures", "usage": "detail map", "bitmap group sequence": [], "bitmap data": [bd],
            "detail fade factor": fade}
    tag = SimpleNamespace(index=7, path="levels\\test\\detail\\rock micro", node=node)
    return SimpleNamespace(data=data), tag


def vq_texels(blob, side, mips):
    """Decode a VQ mip chain (smallest first, 1x1 stored as one 2x2 block) to a list of codebook-index arrays,
    largest first, plus the codebook."""
    cb = np.frombuffer(blob[:2048], "<u2").reshape(256, 4)
    pos, sizes = 2048, []
    for k in range(mips - 1, -1, -1):
        s = max((side >> k) // 2, 1)
        sizes.append(s)
    levels = []
    for s in sizes:
        levels.append(np.frombuffer(blob[pos:pos + s * s], np.uint8))
        pos += s * s
    return cb, levels[::-1], pos


class DetailConvertTests(unittest.TestCase):
    def test_detail_565_128_vq_grey_entry(self):
        m, tag = fake_detail()
        info, entries = bitmaps.convert_tag(m, tag)
        idx, ow, oh, side, height, fmt, flags, mips, blob, img = entries[0]
        self.assertEqual(fmt, bitmaps.FMT_565)
        self.assertEqual(side, 128)
        self.assertEqual(info["data"][0]["cat"], "detail")
        self.assertTrue(flags & bitmaps.F_VQ and flags & bitmaps.F_MIPS)
        grey = ((0x7F >> 3) << 11) | ((0x7F >> 2) << 5) | (0x7F >> 3)
        cb, levels, end = vq_texels(blob, side, mips)
        self.assertEqual(end, len(blob))
        self.assertTrue((cb[0] == grey).all())
        # 256 px source, fade 0: Xbox mips 0..8, ours 1..8; the 1x1 (Xbox mip 8) is fully grey -> entry 0
        self.assertTrue((levels[-1] == 0).all())
        self.assertTrue((cb[levels[0]] != grey).any())

    def test_fade1_far_mips_all_grey_entry(self):
        m, tag = fake_detail(fade=1.0)
        _, entries = bitmaps.convert_tag(m, tag)
        _, _, _, side, _, fmt, _, mips, blob, _ = entries[0]
        cb, levels, _ = vq_texels(blob, side, mips)
        for lv in levels:   # shift 1: even our mip 0 is Xbox mip 1, fully grey
            self.assertTrue((lv == 0).all())


if __name__ == "__main__":
    unittest.main()

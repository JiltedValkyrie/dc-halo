"""F-MP-BLENDED-GROUND (Lead 2026-11-04, her Battle Creek grass): tools/assets/mp_bitmaps.py resizes the base map of a blended shader environment with the colour
un-premultiplied and the alpha on its own (PIL premultiplies RGBA, so alpha < 0.25 texels baked dark into the 4444 mips). MP maps only, convert_bitmaps.py untouched.
No ISO: a stub map and a stub convert_bitmaps."""
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest import mock

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import build_map  # noqa: E402
import convert_bitmaps  # noqa: E402
import mp_bitmaps  # noqa: E402
import mp_maps  # noqa: E402


def senv(base_index, kind):
    node = {"shader environment type": kind, "base map": SimpleNamespace(tag=SimpleNamespace(index=base_index)) if base_index is not None else None}
    return SimpleNamespace(node=node)


class FakeMap:
    def __init__(self, *shaders):
        self.shaders = shaders

    def find(self, cls):
        return list(self.shaders) if cls == "senv" else []


def holed_image():
    """4x4 RGBA, left half bright grass with alpha 0, right half dark opaque: the dark spot case."""
    a = np.zeros((4, 4, 4), np.uint8)
    a[:, :2] = (200, 220, 40, 0)
    a[:, 2:] = (60, 80, 20, 255)
    return Image.fromarray(a, "RGBA")


class StraightResize(unittest.TestCase):
    def test_colour_is_not_premultiplied(self):
        img = holed_image()
        straight = np.asarray(mp_bitmaps.straight_resize(img, (1, 1), Image.BOX))[0, 0]
        plain = np.asarray(img.resize((1, 1), Image.BOX))[0, 0]
        self.assertEqual(tuple(straight[:3]), (130, 150, 30))   # the mean of the 16 texels' own RGB, alpha 0 ones included
        self.assertLess(int(plain[1]), int(straight[1]), "PIL's RGBA resize premultiplies (the bug this module avoids)")
        self.assertLess(int(plain[0]), 100)

    def test_alpha_is_the_plain_resize(self):
        img = holed_image()
        for size in ((2, 2), (1, 1)):
            self.assertTrue((np.asarray(mp_bitmaps.straight_resize(img, size, Image.BOX))[..., 3] == np.asarray(img.resize(size, Image.BOX))[..., 3]).all())

    def test_non_rgba_is_the_plain_resize(self):
        img = Image.new("RGB", (4, 4), (1, 2, 3))
        self.assertEqual(mp_bitmaps.straight_resize(img, (2, 2), Image.BOX).tobytes(), img.resize((2, 2), Image.BOX).tobytes())

    def test_chain_shape_matches_mip_chain(self):
        img = Image.fromarray(np.random.default_rng(1).integers(0, 255, (64, 64, 4), dtype=np.uint8), "RGBA")
        mine, theirs = mp_bitmaps.straight_mip_chain(img, 32), convert_bitmaps.mip_chain(img, 32)
        self.assertEqual([l.size for l in mine], [l.size for l in theirs])
        self.assertEqual([l.mode for l in mine], ["RGBA"] * len(mine))
        rect_mine, rect_theirs = mp_bitmaps.straight_mip_chain(img, 64, 16), convert_bitmaps.mip_chain(img, 64, 16)
        self.assertEqual([l.size for l in rect_mine], [l.size for l in rect_theirs])   # a rectangle is one level
        # an opaque texture comes out the same either way
        solid = Image.fromarray(np.random.default_rng(2).integers(0, 255, (64, 64, 4), dtype=np.uint8), "RGBA")
        solid.putalpha(255)
        for a, b in zip(mp_bitmaps.straight_mip_chain(solid, 32), convert_bitmaps.mip_chain(solid, 32)):
            self.assertEqual(a.tobytes(), b.tobytes())


class Gate(unittest.TestCase):
    def test_senv_bases(self):
        m = FakeMap(senv(10, "blended"), senv(11, "normal"), senv(12, "blended base specular"), senv(None, "blended"))
        self.assertEqual(mp_bitmaps.senv_bases(m), {10, 11, 12})   # every kind; a shader with no base map adds none

    def test_only_a_senv_base_gets_the_straight_chain(self):
        seen = []
        cb = SimpleNamespace(convert_tag=lambda m, tag, cc=None: seen.append(("tag", tag.index, cb.mip_chain(None, 4))) or ("info", []),
                             mip_chain=lambda img, side, height=None: "premultiplied")
        orig_tag, orig_chain = cb.convert_tag, cb.mip_chain
        m = FakeMap(senv(10, "normal"))
        with mock.patch.object(mp_bitmaps, "straight_mip_chain", lambda img, side, height=None: "straight"):
            undo = mp_bitmaps.patch_senv_straight(cb)
            cb.convert_tag(m, SimpleNamespace(index=10))
            cb.convert_tag(m, SimpleNamespace(index=11))
            cb.convert_tag(m, SimpleNamespace(index=10), (1, 2))
            self.assertEqual(cb.mip_chain(None, 4), "premultiplied")   # outside convert_tag: the original
            undo()
        self.assertEqual([s[2] for s in seen], ["straight", "premultiplied", "straight"])
        self.assertIs(cb.convert_tag, orig_tag)
        self.assertIs(cb.mip_chain, orig_chain)

    def test_main_patches_around_the_campaign_converter_and_undoes(self):
        calls = []
        with mock.patch.object(convert_bitmaps, "main", lambda argv: calls.append((convert_bitmaps.convert_tag, convert_bitmaps.mip_chain))):
            before = convert_bitmaps.convert_tag, convert_bitmaps.mip_chain
            mp_bitmaps.main(["--map", "beavercreek"])
            after = convert_bitmaps.convert_tag, convert_bitmaps.mip_chain
        self.assertEqual(after, before)
        self.assertNotEqual(calls[0][1], before[1])
        self.assertNotEqual(calls[0][0], before[0])

    def test_failure_still_undoes(self):
        before = convert_bitmaps.convert_tag, convert_bitmaps.mip_chain
        with mock.patch.object(convert_bitmaps, "main", side_effect=RuntimeError("x")):
            with self.assertRaises(RuntimeError):
                mp_bitmaps.main(["--map", "beavercreek"])
        self.assertEqual((convert_bitmaps.convert_tag, convert_bitmaps.mip_chain), before)


class Scope(unittest.TestCase):
    def test_mp_maps_run_the_wrapper_campaign_maps_do_not(self):
        for name in mp_maps.MP_MAPS:
            self.assertEqual(build_map.steps(name)["bitmaps"][0], "tools/assets/mp_bitmaps.py", name)
        for name in ("a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"):
            self.assertEqual(build_map.steps(name)["bitmaps"][0], "tools/assets/convert_bitmaps.py", name)

    def test_convert_bitmaps_is_untouched(self):
        text = (ROOT / "tools/assets/convert_bitmaps.py").read_text(encoding="utf-8")
        for word in ("straight_resize", "senv_bases", "patch_senv_straight"):   # the MP ground blend lives in mp_bitmaps.py only
            self.assertNotIn(word, text)
        # #315 sharding 2: convert_bitmaps names the wrapper in a comment (its --chunk children run the same entry script, so the wrapper's patches apply there) but never imports it
        for stmt in ("import mp_bitmaps", "from mp_bitmaps", "__import__(\"mp_bitmaps\")"):
            self.assertNotIn(stmt, text)


if __name__ == "__main__":
    unittest.main()

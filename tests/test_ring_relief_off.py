"""F-RING-RELIEF off: scene.bin stays byte-identical to the export before the feature. Needs the game source (HALO_XISO), else that test skips."""
import hashlib
import importlib.util
import math
import os
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GOLDEN = "c51d2ed19aecb759696ad7f29c1556316f3a58e2831d384d8880a9526962e334"
spec = importlib.util.spec_from_file_location("extract_menu_graphics", ROOT / "tools" / "extract-menu-graphics.py")
emg = importlib.util.module_from_spec(spec)
spec.loader.exec_module(emg)


class Off(unittest.TestCase):
    def test_flags(self):
        saved = {k: os.environ.pop(k, None) for k in ("RING_RELIEF", "RING_GLINT")}
        try:
            if not (emg.disc_profile.config_value("RING_RELIEF") or "").strip(): self.assertTrue(emg.ring_flag("RING_RELIEF"))   # unset ships on
            if not (emg.disc_profile.config_value("RING_GLINT") or "").strip(): self.assertFalse(emg.ring_flag("RING_GLINT"))
            os.environ["RING_RELIEF"] = "0"
            self.assertFalse(emg.ring_flag("RING_RELIEF"))
            os.environ["RING_RELIEF"] = "1"
            self.assertTrue(emg.ring_flag("RING_RELIEF"))
        finally:
            os.environ.pop("RING_RELIEF", None)
            for k, v in saved.items():
                if v is not None: os.environ[k] = v

    def test_glint_block(self):
        b = emg.glint_block()
        self.assertEqual(len(b), 4 + 12 + 32 + 512)
        self.assertEqual(b[:4], b"DCGL")
        self.assertEqual(struct.unpack_from("<H", b, 16)[0], 0xf000)

    def test_rgb565_rounds(self):
        from PIL import Image
        im = Image.new("RGB", (2, 1), (255, 128, 0))
        im.putpixel((1, 0), (4, 2, 3))
        self.assertEqual(struct.unpack("<2H", emg.rgb565(im)), ((31 << 11) | (32 << 5), 0))

    def test_on_formats(self):
        source = emg.audio.load().get("HALO_XISO")
        if not source or not Path(source).exists(): self.skipTest("no game source")
        os.environ["RING_SKY"] = "1"
        os.environ["RING_SUN"] = "0"
        os.environ["RING_SHEEN"] = "0"
        try:
            scene = emg.Scene(emg.audio.XboxMap(emg.audio.read_ui(Path(source))))
            scene.export()
        finally:
            os.environ.pop("RING_SKY", None)
            os.environ.pop("RING_SUN", None)
            os.environ.pop("RING_SHEEN", None)
        self.assertEqual([t[0] >> 16 for t in scene.textures], [1, 0, 0, 1, 1, 1, 1])   # only the two gas giants read alpha
        for t in scene.textures:
            self.assertEqual(len(t[2]), (t[0] & 0xffff) * t[1] * 2)

    def test_sun_block(self):
        """F-TITLE-SUN: the tag's rows, resolved as src/scene.c draws them; 7 RGB565 bitmaps, 23,552 B."""
        source = emg.audio.load().get("HALO_XISO")
        if not source or not Path(source).exists(): self.skipTest("no game source")
        os.environ["RING_SUN"] = "1"
        os.environ["RING_SHEEN"] = "0"
        try:
            scene = emg.Scene(emg.audio.XboxMap(emg.audio.read_ui(Path(source))))
            data = bytes(scene.export())
        finally:
            os.environ.pop("RING_SUN", None)
            os.environ.pop("RING_SHEEN", None)
        at = len(data) - (4 + 16 + 14 * 16)
        self.assertEqual(data[at:at + 4], b"DCFL")
        first, *direction = struct.unpack_from("<I3f", data, at + 4)
        self.assertEqual(first + 7, len(scene.textures))
        flare = scene.textures[first:]
        self.assertEqual([(t[0] >> 16, t[0] & 0xffff, t[1]) for t in flare], [(1, s, s) for s in (64, 32, 16, 32, 32, 16, 64)])
        self.assertEqual(sum(len(t[2]) for t in flare), 23552)
        self.assertAlmostEqual(direction[2], math.sin(math.radians(70)), places=5)
        rows = [struct.unpack_from("<3fI", data, at + 20 + i * 16) for i in range(14)]
        self.assertEqual([r[3] >> 24 for r in rows], [0, 1, 2, 2, 1, 4, 1, 1, 2, 5, 6, 4, 3, 0])
        self.assertAlmostEqual(rows[0][2], 0.8, places=5)
        self.assertAlmostEqual(rows[1][2], 0.16, places=5)     # reflection 0's brightness multiplies the others
        self.assertEqual(rows[10][3] & 0xffffff, 0xffffff)     # no tint: white
        self.assertAlmostEqual(rows[13][1], 0.25 * 0.3, places=5)   # the T^6 centre
        self.assertEqual(rows[13][3] & 0xffffff, 0xc1d466)     # 1 - tint

    def test_sheen_block(self):
        """F-RING-SHEEN: the hull's part, unit normals, tail of the export."""
        source = emg.audio.load().get("HALO_XISO")
        if not source or not Path(source).exists(): self.skipTest("no game source")
        os.environ["RING_SHEEN"] = "1"
        try:
            scene = emg.Scene(emg.audio.XboxMap(emg.audio.read_ui(Path(source))))
            data = bytes(scene.export())
        finally:
            os.environ.pop("RING_SHEEN", None)
        at = len(data) - (8 + 870 * 12)
        self.assertEqual(data[at:at + 4], b"DCSH")
        part = struct.unpack_from("<I", data, at + 4)[0]
        self.assertEqual((len(scene.parts[part][2]), len(scene.parts[part][3]), scene.parts[part][1]), (870, 4320, 0))
        for i in range(870):
            n = struct.unpack_from("<3f", data, at + 8 + i * 12)
            self.assertAlmostEqual(sum(c * c for c in n), 1.0, places=4)

    def test_off_export_byte_identical(self):
        source = emg.audio.load().get("HALO_XISO")
        if not source or not Path(source).exists(): self.skipTest("no game source")
        os.environ["RING_RELIEF"] = "0"
        os.environ["RING_SKY"] = "0"
        os.environ["RING_SUN"] = "0"
        os.environ["RING_SHEEN"] = "0"
        try:
            data = emg.Scene(emg.audio.XboxMap(emg.audio.read_ui(Path(source)))).export()
        finally:
            os.environ.pop("RING_RELIEF", None)
            os.environ.pop("RING_SKY", None)
            os.environ.pop("RING_SUN", None)
            os.environ.pop("RING_SHEEN", None)
        self.assertEqual(hashlib.sha256(bytes(data)).hexdigest(), GOLDEN)


if __name__ == "__main__":
    unittest.main()

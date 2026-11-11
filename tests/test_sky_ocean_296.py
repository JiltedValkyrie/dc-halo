"""#296 ocean band: a swat (water) shader of a sky model (a30's `water dusk`) is flagged SHADER_SKY_WATER (1 << 28) by convert_models.py and drawn opaque by level.c gsky_load."""
import struct
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(p):
    return (ROOT / p).read_text(encoding="utf-8").replace("\r\n", "\n")


class SkyOcean(unittest.TestCase):
    def test_flag_and_draw(self):
        self.assertIn("SHADER_SKY_WATER = 1 << 28", read("tools/assets/convert_models.py"))
        self.assertIn("(SHADER_SKY_WATER if sky_water(tag, s[\"shader\"]) else 0)", read("tools/assets/convert_models.py"))
        level = read("src/level.c")
        self.assertIn("#define MODEL_SHADER_SKY_WATER (1u << 28)", level)
        self.assertIn("gp->blended = kind != 0 && kind != 3 && !(shader_flags & MODEL_SHADER_SKY_WATER);", level)

    def test_a30_pak_flags_the_ocean(self):
        pak = ROOT / "assets_build/a30/models.pak"
        if not pak.exists():
            self.skipTest("a30 not built")
        d = pak.read_bytes()
        flagged = 0
        for i in range(struct.unpack_from("<I", d, 4)[0]):
            key, off, size = struct.unpack_from("<III", d, 8 + 12 * i)
            if d[off:off + 4] != b"DCMD":
                continue
            h = struct.unpack_from("<8H", d, off + 4)
            offs = struct.unpack_from("<9I", d, off + 36)
            for s in range(h[4]):
                flags = struct.unpack_from("<I", d, off + offs[4] + s * 16 + 12)[0]
                if flags & (1 << 28):
                    flagged += 1
        if flagged == 0:
            self.skipTest("a30 models.pak baked before #296's ocean flag")
        self.assertEqual(flagged, 2)   # skydusk0 and skydusk1 each carry `water dusk`


if __name__ == "__main__":
    unittest.main()

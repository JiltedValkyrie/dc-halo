"""Placement glow wire format: cutscene_profiles.halo_bytes() (the .pl writer) against a pure-Python mirror of src/level.c
unpack_placement_halo (the loader). The mirror is hand-copied from level.c, so both sides must be kept in sync by hand: when
either changes, change the other and this test. level.c itself is KOS-only and is not compiled here."""
from pathlib import Path
import re
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import cutscene_profiles as cp  # noqa: E402

LEVEL_C = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")


def decode_like_level_c(r: bytes) -> dict:
    """Mirror of src/level.c unpack_placement_halo: r is .pl bytes 32-47. brightness byte 0 means no halo (all fields zero).
    x/y/z are little-endian int16 at bytes 10, 12, 14 (the C code memcpy's them, the Dreamcast is little-endian)."""
    if not r[0]:
        return {"brightness": 0.0, "size": 0.0, "feather": 0.0, "depth": 0.0, "hue": 0.0, "x": 0.0, "y": 0.0, "z": 0.0,
                "top": False}
    x, y, z = struct.unpack_from("<hhh", r, 10)
    return {"brightness": r[0] * (2.0 / 255.0),      # PL_HALO_BRIGHT_MAX / 255
            "size": r[1] * (6.0 / 255.0),            # PL_HALO_SIZE_MAX / 255
            "feather": r[2] * (1.0 / 255.0),
            "depth": r[3] * (12.0 / 255.0),          # PL_HALO_DEPTH_MAX / 255
            "hue": r[4] * (360.0 / 255.0),
            "top": bool(r[5] & 1),
            "x": x * 0.1, "y": y * 0.1, "z": z * 0.1}   # tenths of a wu, OFFSET_UNIT


SAMPLES = (
    {"brightness": 1.5, "size": 2.5, "feather": 0.25, "depth": 3.0, "hue": 90.0, "x": 0.5, "y": -1.0, "z": 2.0, "top": True},
    {"brightness": 0.5},                                                          # every other field at its default
    {"brightness": cp.HALO_BRIGHT_MAX, "size": cp.HALO_SIZE_MAX, "feather": 1.0, "depth": cp.HALO_DEPTH_MAX,
     "hue": 359.0, "x": -cp.HALO_OFFSET_MAX, "y": cp.HALO_OFFSET_MAX, "z": -3.3, "top": False},
    {"brightness": 0.01, "size": 0.0, "feather": 0.0, "depth": 0.0, "hue": 0.0, "x": 12.34, "y": -0.05, "z": 0.0, "top": False},
)
STEP = {"brightness": cp.HALO_BRIGHT_MAX / 255, "size": cp.HALO_SIZE_MAX / 255, "feather": 1 / 255,
        "depth": cp.HALO_DEPTH_MAX / 255, "hue": 360.0 / 255, "x": cp.OFFSET_UNIT, "y": cp.OFFSET_UNIT, "z": cp.OFFSET_UNIT}


class PlacementHaloWireFormatTests(unittest.TestCase):
    def test_python_bytes_decode_like_level_c_within_quantization(self):
        for sample in SAMPLES:
            halo = cp.normalize_halo(sample)
            decoded = decode_like_level_c(cp.halo_bytes(halo))
            for key, step in STEP.items():
                self.assertAlmostEqual(decoded[key], halo[key], delta=step, msg=f"{key} of {sample}")
            self.assertEqual(decoded["top"], halo["top"], sample)

    def test_no_halo_is_all_zero_and_decodes_to_no_halo(self):
        self.assertEqual(cp.halo_bytes(None), bytes(16))
        self.assertEqual(decode_like_level_c(bytes(16))["brightness"], 0.0)
        self.assertEqual(decode_like_level_c(cp.halo_bytes(None))["brightness"], 0.0)

    def test_top_flag_is_bit_zero_of_byte_five(self):
        on = cp.halo_bytes(cp.normalize_halo({"brightness": 1.0, "top": True}))
        off = cp.halo_bytes(cp.normalize_halo({"brightness": 1.0, "top": False}))
        self.assertEqual((on[5], off[5]), (1, 0))
        self.assertTrue(decode_like_level_c(on)["top"])
        self.assertFalse(decode_like_level_c(off)["top"])

    def test_offsets_are_signed_little_endian_at_bytes_10_12_14(self):
        packed = cp.halo_bytes(cp.normalize_halo({"brightness": 1.0, "x": -12.5, "y": 7.0, "z": -0.1}))
        self.assertEqual(struct.unpack_from("<hhh", packed, 10), (-125, 70, -1))

    def test_constants_match_level_c_defines(self):
        """The scales and the row size in level.c's #defines must equal the Python constants (a hand-kept pair)."""
        defines = {name: float(value) for name, value in re.findall(r"#define (PL_HALO_(?:BRIGHT|SIZE|DEPTH)_MAX) ([0-9.]+)f",
                                                                    LEVEL_C)}
        self.assertEqual(defines, {"PL_HALO_BRIGHT_MAX": cp.HALO_BRIGHT_MAX, "PL_HALO_SIZE_MAX": cp.HALO_SIZE_MAX,
                                   "PL_HALO_DEPTH_MAX": cp.HALO_DEPTH_MAX})
        row_bytes = re.search(r"#define PL_ROW_BYTES (\d+)", LEVEL_C)
        self.assertIsNotNone(row_bytes)
        self.assertEqual(int(row_bytes.group(1)), 32 + cp.HALO_STRUCT.size)   # the 32-byte base row + the 16-byte halo block
        self.assertEqual(cp.HALO_STRUCT.size, 16)


if __name__ == "__main__":
    unittest.main()

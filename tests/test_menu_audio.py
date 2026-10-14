"""Small synthetic fixtures; no copyrighted game data in tests."""
import importlib.util
from pathlib import Path
import struct
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parent.parent
spec = importlib.util.spec_from_file_location("extract_menu_audio", ROOT / "tools/extract-menu-audio.py")
extractor = importlib.util.module_from_spec(spec)
spec.loader.exec_module(extractor)


def fixture():
    data = bytearray(4096)
    def put(offset, fmt, *values):
        struct.pack_into(fmt, data, offset, *values)
    bias = 0x803A6000 - 2048
    put(0, "<4sIIIII", b"daeh", 5, len(data), 0, 2048, 1024)
    put(2048, "<4I", 2084 + bias, 0, 0, 1)
    put(2084, "<6I", int.from_bytes(b"snd!", "big"), 0, 0, 0, 2120 + bias, 2200 + bias)
    data[2120:2126] = b"theme\0"
    put(2206, "<H", 1)
    put(2308, "<HH", 1, 1)
    put(2352, "<II", 1, 2400 + bias)
    put(2444, "<H", 1)
    put(2460, "<II", 2, 2500 + bias)
    for off, nxt, location in [(2500, 1, 3000), (2624, -1, 3072)]:
        data[off:off+6] = b"theme\0"
        put(off + 40, "<Hh", 1, nxt)
        put(off + 64, "<III", 72, 0, location)
    data[3000:3072] = b"a" * 72
    data[3072:3144] = b"b" * 72
    return data


class ExtractionTests(unittest.TestCase):
    def test_chained_permutations(self):
        game = extractor.XboxMap(fixture())
        self.assertEqual(game.sound("theme", "theme"), (b"a"*72 + b"b"*72, 44100, 2))

    def test_compressed_map(self):
        data = fixture()
        game = extractor.XboxMap(data[:2048] + zlib.compress(data[2048:]))
        self.assertEqual(len(game.sound("theme")[0]), 144)

    def test_cycle_rejected(self):
        data = fixture()
        struct.pack_into("<h", data, 2624 + 42, 0)
        with self.assertRaisesRegex(ValueError, "cyclic"):
            extractor.XboxMap(data).sound("theme")

    def test_out_of_bounds_sample_rejected(self):
        data = fixture()
        struct.pack_into("<I", data, 2500 + 72, len(data))
        with self.assertRaisesRegex(ValueError, "out-of-range"):
            extractor.XboxMap(data).sound("theme")

    def test_bad_compressed_size_rejected(self):
        data = fixture()
        with self.assertRaises(ValueError):
            extractor.XboxMap(data[:2048] + zlib.compress(data[2048:] + b"extra"))

    def test_xiso_directory(self):
        image = bytearray(40 * 2048)
        image[32*2048:32*2048+20] = b"MICROSOFT*XBOX*MEDIA"
        struct.pack_into("<II", image, 32*2048+20, 33, 2048)
        struct.pack_into("<HHIIBB4s", image, 33*2048, 0, 0, 34, 2048, 16, 4, b"maps")
        struct.pack_into("<HHIIBB6s", image, 34*2048, 0, 0, 35, 4096, 32, 6, b"ui.map")
        image[35*2048:37*2048] = fixture()
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "disc.iso"
            path.write_bytes(image)
            self.assertEqual(extractor.read_ui(path), fixture())


if __name__ == "__main__":
    unittest.main()

"""tools/assets/build_credits_art.py: the pack, its encoders and decoders (no disc needed), and src/credits_art.c against a synthetic pack."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_credits_art as bca  # noqa: E402


def gradient(seed=1, noise=0.0):
    y, x = np.mgrid[0:480, 0:640].astype(np.float32)
    a = np.stack([x / 640 * 255, y / 480 * 200, 60 + 80 * np.sin(x / 90.0)], -1)
    if noise:
        a += np.random.default_rng(seed).normal(0, noise, a.shape)
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), "RGB")


def blocks():
    """Eight flat colour blocks: a VQ codebook holds them exactly."""
    a = np.zeros((480, 640, 3), np.uint8)
    for i in range(8):
        a[:, i * 80:(i + 1) * 80] = (30 * i, 255 - 30 * i, 90 + 10 * i)
    return Image.fromarray(a, "RGB")


def rows():
    out = []
    for i, (name, img) in enumerate((("flat", blocks()), ("noisy", gradient(2, 40.0)), ("third", gradient(3, 2.0)))):
        fmt, blob, p = bca.choose_format(name, img, forced=bca.FMT_RAW if i == 1 else None)
        out.append(dict(name=name, fmt=fmt, blob=blob, zoom0=256, zoom1=282, drift=(-12 + i, 6 - i)))
    return out


class PackTests(unittest.TestCase):
    def test_helpers(self):
        img = Image.new("RGB", (1000, 400), (0, 0, 0))
        img.paste((200, 100, 50), (100, 50, 900, 350))
        self.assertEqual(bca.black_bars(img).size, (800, 300))
        self.assertEqual(bca.cover(img).size, bca.SCREEN)
        framed = bca.framed(img.crop((100, 50, 900, 350)), (320, 120))
        self.assertEqual(framed.size, bca.SCREEN)
        self.assertEqual(bca.vignette(framed).size, bca.SCREEN)
        self.assertEqual(bca.grain(framed).size, bca.SCREEN)
        self.assertEqual(len(PICTURES_NAMES), len(set(PICTURES_NAMES)))   # a name once
        self.assertTrue(all(len(n) <= 10 for n in PICTURES_NAMES))

    def test_encoders_round_trip(self):
        img = bca.squeeze(gradient())
        ref = np.asarray(img)
        raw = bca.encode(img, bca.FMT_RAW)
        self.assertEqual(len(raw), 512 * 512 * 2)
        self.assertGreater(bca.psnr(bca.rgb_of(bca.raw_decode(raw)), ref), 38.0)   # only the 565 quantisation
        vq = bca.encode(img, bca.FMT_VQ)
        self.assertEqual(len(vq), 2048 + 256 * 256)
        self.assertGreater(bca.psnr(bca.rgb_of(bca.vq_decode(vq)), ref), 30.0)

    def test_format_choice(self):
        fmt, blob, p = bca.choose_format("smooth", gradient())
        self.assertIn(fmt, (bca.FMT_VQ, bca.FMT_RAW))
        fmt, blob, p = bca.choose_format("sky_thres", gradient())   # named: raw from the start
        self.assertEqual((fmt, len(blob)), (bca.FMT_RAW, 512 * 512 * 2))
        fmt, blob, p = bca.choose_format("noise", gradient(5, 60.0))   # VQ cannot hold noise: raw
        self.assertEqual(fmt, bca.FMT_RAW)
        self.assertGreater(p, bca.VQ_MIN_PSNR)

    def test_pack_parse(self):
        data = bca.pack(rows())
        parsed = bca.parse(data)
        self.assertEqual([r["name"] for r in parsed], ["flat", "noisy", "third"])
        self.assertTrue(all(r["offset"] % 32 == 0 for r in parsed))
        self.assertEqual(parsed[0]["drift"], (-12, 6))
        with self.assertRaises(ValueError):
            bca.parse(b"XXXX" + data[4:])
        with self.assertRaises(ValueError):
            bca.parse(data[:-100])

    def test_c_reader_against_python_decoder(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as directory:
            d = Path(directory)
            made = rows()
            self.assertEqual({r["fmt"] for r in made}, {bca.FMT_VQ, bca.FMT_RAW})
            pack = bca.pack(made)
            (d / "test.pak").write_bytes(pack)
            for i, r in enumerate(bca.parse(pack)):
                blob = pack[r["offset"]:r["offset"] + r["length"]]
                (d / f"ref_{i}.rgb565").write_bytes(bca.decode(blob, r["fmt"]).astype("<u2").tobytes())
            exe = d / "credits_art_test.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/credits_art_test.c"),
                            str(ROOT / "src/credits_art.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe), str(d / "test.pak"), str(d)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("credits_art_test: ok", result.stdout)

    def test_draw_timeline_and_column(self):
        """src/credits_draw.c with the real fonts and the real credits text: the pictures never show an edge, the column keeps its width and the strip its place."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        pack = ROOT / "assets_build" / "menu" / "fonts.pak"
        if not cc or not pack.exists():
            self.skipTest("needs compiler and fonts.pak")
        with tempfile.TemporaryDirectory() as directory:
            exe = Path(directory) / "credits_draw_test.exe"
            subprocess.run([cc, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/credits_draw_test.c"), *[str(ROOT / "src" / f) for f in ("credits_draw.c", "credits.c", "credits_text.c", "menu_widgets.c", "font.c")],
                            "-o", str(exe)], check=True)
            result = subprocess.run([str(exe), str(pack)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("credits_draw_test: ok", result.stdout)

    def test_built_pack_when_present(self):
        pack = ROOT / "assets_build" / "d40" / "credits_art.pak"
        if not pack.exists():
            self.skipTest("run python tools/assets/build_credits_art.py first")
        parsed = bca.parse(pack.read_bytes())
        self.assertEqual([r["name"] for r in parsed], PICTURES_NAMES)


PICTURES_NAMES = [p["name"] for p in bca.PICTURES]

if __name__ == "__main__":
    unittest.main()

"""tools/assets/build_credits_art.py: the pack, its windows, encoders and decoders (no disc needed), src/credits_art.c against a synthetic pack, src/credits_draw.c."""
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


def gradient(w=640, h=480, seed=1, noise=0.0):
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    a = np.stack([x / w * 255, y / h * 200, 60 + 80 * np.sin(x / 90.0)], -1)
    if noise:
        a += np.random.default_rng(seed).normal(0, noise, a.shape)
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8), "RGB")


def blocks(w=512, h=512):
    """Eight flat colour blocks: a VQ codebook holds them exactly."""
    a = np.zeros((h, w, 3), np.uint8)
    for i in range(8):
        a[:, i * w // 8:(i + 1) * w // 8] = (30 * i, 255 - 30 * i, 90 + 10 * i)
    return Image.fromarray(a, "RGB")


def rows():
    """Three small textures (the real pack's 512 x 512, 1024 x 512 and 1024 x 256 need memory a loaded suite may not have): a square VQ one, a wide raw one and a tall VQ one."""
    out = []
    for name, tex, fmt in (("flat", blocks(256, 256), None), ("noisy", gradient(512, 128, 2, 40.0), bca.FMT_RAW), ("tall", blocks(128, 256), None)):
        f, blob, p = bca.choose_format(name, tex, forced=fmt)
        crop = tex.size
        s, e = bca.windows(crop, "pan_lr" if crop[0] > crop[1] else "zoom_in")
        out.append(dict(name=name, fmt=f, blob=blob, size=tex.size, start=bca.fixed(s), end=bca.fixed(e)))
    return out


class WindowTests(unittest.TestCase):
    CROPS = ((628, 360), (640, 350), (628, 480), (560, 456), (1024, 256), (480, 480), (512, 512), (300, 600))

    def test_every_window_covers_the_screen_inside_the_texture(self):
        for crop in self.CROPS:
            for motion in ("pan_lr", "pan_rl", "zoom_in", "zoom_out"):
                for focus in ((0.5, 0.5), (0.1, 0.9), (0.95, 0.05)):
                    for w in (bca.windows(crop, motion, focus)):
                        x, y, ww, hh = w
                        self.assertGreaterEqual(min(x, y), -1e-9, (crop, motion))
                        self.assertLessEqual(x + ww, 1.0 + 1e-9, (crop, motion))
                        self.assertLessEqual(y + hh, 1.0 + 1e-9, (crop, motion))
                        self.assertAlmostEqual(ww * crop[0] / (hh * crop[1]), 4.0 / 3.0, places=6, msg=(crop, motion))   # the screen's shape in the crop's own pixels
                        f = bca.fixed(w)
                        self.assertTrue(bca.window_ok(f), (crop, motion, f))
                        self.assertAlmostEqual(bca.window_shape(f, crop) / (4.0 / 3.0), 1.0, delta=0.01)

    def test_pans_and_zooms_move_the_right_way(self):
        s, e = bca.windows((628, 360), "pan_lr")
        self.assertEqual(s[0], 0.0)
        self.assertAlmostEqual(e[0] + e[2], 1.0)
        self.assertEqual(s[2:], e[2:])                      # a pan keeps its size
        s, e = bca.windows((628, 360), "pan_rl")
        self.assertAlmostEqual(s[0] + s[2], 1.0)
        self.assertEqual(e[0], 0.0)
        s, e = bca.windows((628, 480), "pan_lr")            # nothing to pan over a 4:3 crop: it zooms instead
        self.assertLess(e[2], s[2])
        s, e = bca.windows((560, 456), "zoom_in")
        self.assertAlmostEqual(e[2] / s[2], bca.ZOOM)
        s2, e2 = bca.windows((560, 456), "zoom_out")
        self.assertEqual((s2, e2), (e, s))
        s, e = bca.windows((560, 456), "zoom_in", focus=(0.9, 0.9))   # a focus near the edge keeps the window inside
        self.assertLessEqual(e[0] + e[2], 1.0 + 1e-9)

    def test_window_image_is_the_screen(self):
        img = gradient(1024, 512)
        shown = bca.window_image(img, bca.fixed((0.0, 0.0, 0.5, 0.5)))
        self.assertEqual(shown.size, bca.SCREEN)
        a, b = np.asarray(shown), np.asarray(img)   # the window's corners are the texture's: (0, 0) and the middle
        self.assertLess(abs(int(a[0, 0, 0]) - int(b[0, 0, 0])), 12)
        self.assertLess(abs(int(a[-1, -1, 1]) - int(b[255, 511, 1])), 12)

    def test_the_story_is_planned(self):
        names = [p["name"] for p in bca.PICTURES]
        self.assertEqual(len(names), len(set(names)))
        self.assertTrue(all(len(n) <= 10 for n in names))
        self.assertEqual(len(names), 20)
        for p in bca.PICTURES:
            self.assertIn(p["tex"][0], bca.TEXTURES)
            self.assertIn(p["tex"][1], bca.TEXTURES)
            self.assertIn(p["motion"], ("pan_lr", "pan_rl", "zoom_in", "zoom_out"))
        # alternation: no three of the same motion in a row (the carousel must not feel mechanical)
        kinds = [p["motion"].split("_")[0] for p in bca.PICTURES]
        for i in range(len(kinds) - 2):
            self.assertFalse(kinds[i] == kinds[i + 1] == kinds[i + 2] and kinds[i] == "pan")
        zooms = [p["motion"] for p in bca.PICTURES if p["motion"].startswith("zoom")]
        self.assertTrue("zoom_in" in zooms and "zoom_out" in zooms)
        self.assertEqual({p["motion"] for p in bca.PICTURES if p["kind"] == "strip"}, {"pan_lr"})
        self.assertTrue(all(p["motion"].startswith("zoom") for p in bca.PICTURES if p["kind"] == "sp"))   # the 140 x 114 screenshots zoom, never a long pan


class PackTests(unittest.TestCase):
    def test_helpers(self):
        img = Image.new("RGB", (1000, 400), (0, 0, 0))
        img.paste((200, 100, 50), (100, 50, 900, 350))
        self.assertEqual(bca.black_bars(img).size, (800, 300))
        self.assertEqual(bca.vignette(img).size, img.size)
        self.assertEqual(bca.grain(img).size, img.size)
        self.assertEqual(bca.texture_of(img, (512, 512)).size, (512, 512))

    def test_encoders_round_trip_square_and_rectangular(self):
        for size in ((256, 256), (512, 128), (128, 256)):
            img = gradient(*size)
            ref = np.asarray(img)
            raw = bca.encode(img, bca.FMT_RAW)
            self.assertEqual(len(raw), bca.blob_bytes(bca.FMT_RAW, *size))
            self.assertGreater(bca.psnr(bca.rgb_of(bca.raw_decode(raw, *size)), ref), 38.0, size)   # only the 565 quantisation
            vq = bca.encode(img, bca.FMT_VQ)
            self.assertEqual(len(vq), bca.blob_bytes(bca.FMT_VQ, *size))
            self.assertGreater(bca.psnr(bca.rgb_of(bca.vq_decode(vq, *size)), ref), 30.0, size)

    def test_format_choice(self):
        fmt, blob, p = bca.choose_format("flat", blocks())
        self.assertEqual(fmt, bca.FMT_VQ)
        fmt, blob, p = bca.choose_format("sky_thres", blocks())   # named: raw from the start
        self.assertEqual((fmt, len(blob)), (bca.FMT_RAW, 512 * 512 * 2))
        fmt, blob, p = bca.choose_format("noise", gradient(512, 512, 5, 60.0))   # VQ cannot hold noise: raw
        self.assertEqual(fmt, bca.FMT_RAW)
        self.assertGreater(p, bca.VQ_MIN_PSNR)

    def test_pack_parse(self):
        data = bca.pack(rows())
        parsed = bca.parse(data)
        self.assertEqual([r["name"] for r in parsed], ["flat", "noisy", "tall"])
        self.assertEqual([(r["w"], r["h"]) for r in parsed], [(256, 256), (512, 128), (128, 256)])
        self.assertTrue(all(r["offset"] % 32 == 0 for r in parsed))
        self.assertEqual(parsed[1]["start"][0], 0)                       # a wide texture pans from its left edge
        self.assertEqual(parsed[1]["end"][0] + parsed[1]["end"][2], bca.UNIT)   # to its right edge
        with self.assertRaises(ValueError):
            bca.parse(b"XXXX" + data[4:])
        with self.assertRaises(ValueError):
            bca.parse(data[:-100])
        bad = bytearray(data)
        bad[16 + 18:16 + 20] = b"\0\0"   # a window 0 wide
        with self.assertRaises(ValueError):
            bca.parse(bytes(bad))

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
                (d / f"ref_{i}.rgb565").write_bytes(bca.decode(blob, r["fmt"], r["w"], r["h"]).astype("<u2").tobytes())
            exe = d / "credits_art_test.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(ROOT / "tests/credits_art_test.c"),
                            str(ROOT / "src/credits_art.c"), "-o", str(exe)], check=True)
            result = subprocess.run([str(exe), str(d / "test.pak"), str(d)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn("credits_art_test: ok", result.stdout)

    def test_draw_timeline_and_column(self):
        """src/credits_draw.c with the real fonts and the real credits text: the windows stay inside the textures, the fade curve is smooth, the column keeps its width."""
        cc = shutil.which(os.environ.get("CC", "gcc"))
        pack = ROOT / "assets_build" / "menu" / "fonts.pak"
        if not cc or not pack.exists():
            self.skipTest("needs compiler and fonts.pak")
        for flags in ((), ("-DDCE_MULTIPLAYER=1", "-DMP_CHUPATHINGY=1", "-DDCE_LICENSES_TXT=1")):   # the Licences block (#74) in the narrowest and the fullest shape: every line inside the 266 px column
            with self.subTest(flags=flags), tempfile.TemporaryDirectory() as directory:
                exe = Path(directory) / "credits_draw_test.exe"
                subprocess.run([cc, "-std=c11", "-fasm", "-Wall", "-Wextra", "-Werror", *flags, "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                                str(ROOT / "tests/credits_draw_test.c"), *[str(ROOT / "src" / f) for f in ("credits_draw.c", "credits.c", "credits_text.c", "menu_widgets.c", "lang.c", "font.c")],
                                "-o", str(exe)], check=True)
                result = subprocess.run([str(exe), str(pack)], capture_output=True, text=True)
                self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                self.assertIn("credits_draw_test: ok", result.stdout)

    def test_built_pack_when_present(self):
        pack = ROOT / "assets_build" / "d40" / "credits_art.pak"
        if not pack.exists():
            self.skipTest("run python tools/assets/build_credits_art.py first")
        parsed = bca.parse(pack.read_bytes())
        self.assertEqual([r["name"] for r in parsed], [p["name"] for p in bca.PICTURES])
        for r, p in zip(parsed, bca.PICTURES):
            self.assertEqual((r["w"], r["h"]), p["tex"])
            for w in (r["start"], r["end"]):
                self.assertTrue(bca.window_ok(w))


if __name__ == "__main__":
    unittest.main()

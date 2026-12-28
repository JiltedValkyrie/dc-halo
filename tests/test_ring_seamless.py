"""Unit tests for the optional RING_SEAMLESS=1 main menu Halo ring delta patch and fallback filter.

Run: python -m unittest tests.test_ring_seamless
"""
from __future__ import annotations

import hashlib
import importlib.util
import os
import subprocess
import sys
import unittest
from pathlib import Path
from unittest import mock

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import disc_profile  # noqa: E402
import ring_seamless  # noqa: E402

UPSTREAM_SCENE_SHA256 = "e2d78b4cf11e66001af51655c092eba81ce37c7cc71f81cc375e48d42b3901a2"
SEAMLESS_SCENE_SHA256 = "0499455cabd885e8a6426bcce8438968d55a333ccc5bf49148129da5dccdf7a1"
SCENE_BYTES = 3110092


def _load_menu_extractor():
    spec = importlib.util.spec_from_file_location(
        "extract_menu_graphics_test",
        ROOT / "tools" / "extract-menu-graphics.py",
    )
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


class RingSeamlessFlagTest(unittest.TestCase):
    def test_ring_seamless_defaults_off(self):
        mod = _load_menu_extractor()
        with mock.patch.object(disc_profile, "config_value", return_value=""):
            self.assertFalse(mod.ring_flag("RING_SEAMLESS"))
        with mock.patch.object(disc_profile, "config_value", return_value="0"):
            self.assertFalse(mod.ring_flag("RING_SEAMLESS"))
        with mock.patch.object(disc_profile, "config_value", return_value="1"):
            self.assertTrue(mod.ring_flag("RING_SEAMLESS"))
        with mock.patch.object(disc_profile, "config_value", return_value="ON"):
            self.assertTrue(mod.ring_flag("RING_SEAMLESS"))


class RingSeamlessPatchFormatTest(unittest.TestCase):
    def test_dcp1_patch_structure_and_source_hash_guard(self):
        self.assertTrue(ring_seamless.PATCH_PATH.is_file(), "ring_seamless.dcp missing")
        raw = ring_seamless.PATCH_PATH.read_bytes()
        self.assertEqual(raw[:4], b"DCP1")
        entries = ring_seamless.load_patch(ring_seamless.PATCH_PATH)
        self.assertEqual(set(entries.keys()), {"outer", "inner"})
        self.assertEqual((entries["outer"]["width"], entries["outer"]["height"]), (1024, 512))
        self.assertEqual((entries["inner"]["width"], entries["inner"]["height"]), (1024, 64))
        for entry in entries.values():
            self.assertEqual(len(entry["src_sha256"]), 32)
            self.assertEqual(len(entry["dst_sha256"]), 32)
            self.assertNotEqual(entry["src_sha256"], b"\x00" * 32)
            self.assertNotEqual(entry["dst_sha256"], b"\x00" * 32)

        # Must refuse to apply delta against non-retail / synthetic source images
        fake_outer = Image.new("RGBA", (1024, 512), (90, 95, 100, 255))
        fake_inner = Image.new("RGBA", (1024, 64), (40, 80, 60, 255))
        self.assertIsNone(ring_seamless.apply_patch(fake_outer, "outer"))
        self.assertIsNone(ring_seamless.apply_patch(fake_inner, "inner"))


class RingSeamlessProceduralFallbackTest(unittest.TestCase):
    def _synthetic_hull(self) -> Image.Image:
        h, w = 512, 1024
        y = np.linspace(0.0, 1.0, h, dtype=np.float32)[:, None]
        x = np.linspace(0.0, 1.0, w, dtype=np.float32)[None, :]
        base = 0.28 + 0.40 * x + 0.14 * np.sin(np.pi * y) + 0.08 * y
        r = np.clip(base, 0.0, 1.0)
        g = np.clip(base, 0.0, 1.0)
        b = np.clip(base, 0.0, 1.0)
        g[:, -96:] = np.clip(g[:, -96:] + 0.24, 0.0, 1.0)
        a = np.full((h, w), 0.75, dtype=np.float32)
        rgba = np.floor(np.stack((r, g, b, a), axis=-1) * 255.0 + 0.5).astype(np.uint8)
        return Image.fromarray(rgba, "RGBA")

    def _synthetic_land(self) -> Image.Image:
        h, w = 128, 2048
        x = np.linspace(0.0, 1.0, w, dtype=np.float32)[None, :]
        r = np.broadcast_to(np.clip(0.18 + 0.36 * x, 0.0, 1.0), (h, w))
        g = np.broadcast_to(np.clip(0.32 + 0.34 * x, 0.0, 1.0), (h, w))
        b = np.broadcast_to(np.clip(0.24 + 0.22 * x, 0.0, 1.0), (h, w))
        a = np.full((h, w), 1.0, dtype=np.float32)
        rgba = np.floor(np.stack((r, g, b, a), axis=-1) * 255.0 + 0.5).astype(np.uint8)
        return Image.fromarray(rgba, "RGBA")

    def test_outer_hull_fallback_seam_green_and_determinism(self):
        src = self._synthetic_hull()
        with mock.patch.object(ring_seamless, "OVERRIDE_OUTER", Path("/nonexistent/outer.png")):
            out1 = ring_seamless.apply(src, inner=False)
            out2 = ring_seamless.apply(src, inner=False)

        self.assertEqual(out1.size, (1024, 512))
        self.assertEqual(out1.mode, "RGBA")
        self.assertEqual(out1.tobytes(), out2.tobytes())

        s = np.asarray(src, np.float32) / 255.0
        o = np.asarray(out1, np.float32) / 255.0
        self.assertTrue(np.array_equal(np.asarray(src)[..., 3], np.asarray(out1)[..., 3]))

        src_h_seam = float(np.abs(s[:, 0, :3] - s[:, -1, :3]).mean())
        out_h_seam = float(np.abs(o[:, 0, :3] - o[:, -1, :3]).mean())
        src_v_seam = float(np.abs(s[0, :, :3] - s[-1, :, :3]).mean())
        out_v_seam = float(np.abs(o[0, :, :3] - o[-1, :, :3]).mean())
        self.assertLess(out_h_seam, src_h_seam * 0.15)
        self.assertLess(out_v_seam, src_v_seam * 0.25)

        src_g_exc = float(np.maximum(0.0, s[:, -96:, 1] - np.maximum(s[:, -96:, 0], s[:, -96:, 2])).mean())
        out_g_exc = float(np.maximum(0.0, o[:, -96:, 1] - np.maximum(o[:, -96:, 0], o[:, -96:, 2])).mean())
        self.assertLess(out_g_exc, src_g_exc * 0.25)

        src_luma = float((s[..., :3] @ ring_seamless.LUMA).mean())
        out_luma = float((o[..., :3] @ ring_seamless.LUMA).mean())
        self.assertAlmostEqual(out_luma, src_luma, delta=src_luma * 0.05)

    def test_inner_land_fallback_resizes_and_seams_horizontally(self):
        src = self._synthetic_land()
        with mock.patch.object(ring_seamless, "OVERRIDE_INNER", Path("/nonexistent/inner.png")):
            out = ring_seamless.apply(src, inner=True)

        self.assertEqual(out.size, (1024, 64))
        self.assertEqual(out.mode, "RGBA")
        s = np.asarray(src.resize((1024, 64), Image.Resampling.LANCZOS), np.float32) / 255.0
        o = np.asarray(out, np.float32) / 255.0
        src_h_seam = float(np.abs(s[:, 0, :3] - s[:, -1, :3]).mean())
        out_h_seam = float(np.abs(o[:, 0, :3] - o[:, -1, :3]).mean())
        self.assertLess(out_h_seam, src_h_seam * 0.15)

    def test_unrelated_texture_size_unchanged(self):
        other = Image.new("RGBA", (256, 256), (40, 80, 120, 255))
        with mock.patch.object(ring_seamless, "OVERRIDE_OUTER", Path("/nonexistent/outer.png")):
            out = ring_seamless.apply(other, inner=False)
        self.assertEqual(out.tobytes(), other.tobytes())


class RingSeamlessSceneExportTest(unittest.TestCase):
    def _export_scene(self, seamless: str) -> bytes:
        halo_xiso = disc_profile.config_value("HALO_XISO")
        if not halo_xiso or not Path(halo_xiso).exists():
            self.skipTest("HALO_XISO not configured locally")
        env = dict(os.environ)
        env["RING_SEAMLESS"] = seamless
        subprocess.run(
            [sys.executable, str(ROOT / "tools" / "extract-menu-graphics.py")],
            cwd=str(ROOT),
            env=env,
            check=True,
            capture_output=True,
            text=True,
        )
        return (ROOT / "assets_build" / "menu" / "scene.bin").read_bytes()

    def test_default_off_matches_upstream_scene_bin(self):
        blob = self._export_scene("0")
        self.assertEqual(len(blob), SCENE_BYTES)
        self.assertEqual(hashlib.sha256(blob).hexdigest(), UPSTREAM_SCENE_SHA256)

    def test_enabled_matches_exact_seamless_scene_bin(self):
        blob = self._export_scene("1")
        self.assertEqual(len(blob), SCENE_BYTES)
        self.assertEqual(hashlib.sha256(blob).hexdigest(), SEAMLESS_SCENE_SHA256)
        self.assertIn(b"DCS1", blob)
        self.assertIn(b"DCFL", blob)
        self.assertIn(b"DCSH", blob)


if __name__ == "__main__":
    unittest.main()

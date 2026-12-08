"""Scope pictures (src/hud_scope.c): host geometry test, the draw hook, and the window numbers against the original masks when the map is readable."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class PipCacheFreed(unittest.TestCase):
    def test_pip_buffers_go_with_the_hud(self):
        """F-HEAP-GATE: 8 slots of up to 27 KB each stayed across levels; freed, cap 0, so the next level grows them again."""
        text = (Path(__file__).resolve().parents[1] / "src" / "hud_game.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("free(pip_cache[s].out); pip_cache[s].out = NULL; pip_cache[s].cap = 0;", text)
        self.assertIn("if (pip_cache[oldest].cap < n) {", text)


class ScopeTests(unittest.TestCase):
    def test_geometry(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/hud_scope_test.c"), str(ROOT / "src/hud_scope.c"),
                            "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout
        self.assertIn("hud_scope_test: ok", out)

    def test_hook_is_sniper_and_pistol_zoomed_only_and_texture_free(self):
        src = (ROOT / "src/hud_game.c").read_text(encoding="utf-8")
        self.assertRegex(src, r"\(f->weapon_kind == WPN_SNIPER \|\| f->weapon_kind == WPN_PISTOL\) && f->zoom_level >= 0")
        body = src[src.index("static void draw_scope"):src.index("static void hud_game_frame_inner(const hud_frame_t *f);")]
        self.assertIn("blend_header()", body)       # untextured header
        self.assertNotIn("level_hud_texture", body)
        self.assertIn("night_vision ? g->fill_count : 0", body)   # the green only for the sniper (the pistol's effect has no tint)

    def test_windows_match_the_original_masks(self):
        """Each mask's black window (RGB) read from the real tag: the sniper's rounded box texels 63,8 .. 449,248 of 512x256, the pistol's disc radius 119
        of 256x256, centred 1:1 on 320,240, the 2 px white ring outside it: the shape table holds the ring's outer edge."""
        sys.path.insert(0, str(ROOT / "tools/assets"))
        try:
            import numpy as np
            import convert_bitmaps as cb
            import halotags as ht
            cb.MAP_ID, cb.USE_IMPORT = "a30", True
            m = ht.load_map("a30")
            masks = {}
            for leaf in ("sniper_scope_mask2", "pistol_scope_mask"):
                tag = next(t for t in m.find("bitm") if t.path.lower().endswith(leaf))
                masks[leaf] = np.asarray(cb.convert_tag(m, tag)[1][0][9].convert("RGBA"))[..., :3].astype(int)
        except BaseException as e:   # no ISO / config: the numbers were read once from the real tags (docs/archive/feature/HUD.md)
            self.skipTest(f"map not readable here: {type(e).__name__}")
        defs = (ROOT / "src/hud_scope.c").read_text(encoding="utf-8")
        for leaf, expect_bbox, expect_size, row in (("sniper_scope_mask2", (63, 8, 449, 248), (512, 256), "125.0f, 118.0f, 515.0f, 362.0f, 16.0f, 2.0f"),
                                                    ("pistol_scope_mask", (9, 9, 247, 247), (256, 256), "199.0f, 119.0f, 441.0f, 361.0f, 121.0f, 2.0f")):
            rgb = masks[leaf]
            self.assertEqual((rgb.shape[1], rgb.shape[0]), expect_size)
            ys, xs = np.where(rgb.max(-1) < 40)
            self.assertEqual((xs.min(), ys.min(), xs.max() + 1, ys.max() + 1), expect_bbox)
            self.assertIn(row, defs)
            w, h = expect_size
            x0, y0, x1, y1 = expect_bbox
            self.assertTrue(row.startswith(f"{320 + x0 - w // 2 - 2}.0f, {240 + y0 - h // 2 - 2}.0f, {320 + x1 - w // 2 + 2}.0f, {240 + y1 - h // 2 + 2}.0f"))


if __name__ == "__main__":
    unittest.main()

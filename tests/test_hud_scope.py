"""Sniper scope picture (src/hud_scope.c): host geometry test, the draw hook, and the box numbers against the original mask when the map is readable."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class ScopeTests(unittest.TestCase):
    def test_geometry(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party/sh4zam/include"), str(ROOT / "tests/hud_scope_test.c"), str(ROOT / "src/hud_scope.c"),
                            "-lm", "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout
        self.assertIn("hud_scope_test: ok", out)

    def test_hook_is_sniper_zoomed_only_and_texture_free(self):
        src = (ROOT / "src/hud_game.c").read_text(encoding="utf-8")
        self.assertRegex(src, r"f->weapon_kind == WPN_SNIPER && f->zoom_level >= 0")
        body = src[src.index("static void draw_scope"):src.index("static void hud_game_frame_inner(const hud_frame_t *f);")]
        self.assertIn("blend_header()", body)       # untextured header
        self.assertNotIn("level_hud_texture", body)

    def test_box_matches_the_original_mask(self):
        """The mask's black box (RGB) is the numbers in hud_scope.h: texels 63,8 .. 449,248, radius 14, outline 2, centred 1:1 on 320,240."""
        sys.path.insert(0, str(ROOT / "tools/assets"))
        try:
            import numpy as np
            import convert_bitmaps as cb
            import halotags as ht
            cb.MAP_ID, cb.USE_IMPORT = "a30", True
            m = ht.load_map("a30")
            tag = next(t for t in m.find("bitm") if t.path.lower().endswith("sniper_scope_mask2"))
            img = cb.convert_tag(m, tag)[1][0][9].convert("RGBA")
        except BaseException as e:   # no ISO / config: the numbers were read once from the real tag (docs/HUD.md)
            self.skipTest(f"map not readable here: {type(e).__name__}")
        rgb = np.asarray(img)[..., :3].astype(int)
        ys, xs = np.where(rgb.max(-1) < 40)
        h = (rgb.shape[0], rgb.shape[1])
        self.assertEqual(h, (256, 512))
        self.assertEqual((xs.min(), ys.min(), xs.max() + 1, ys.max() + 1), (63, 8, 449, 248))
        defs = (ROOT / "src/hud_scope.h").read_text(encoding="utf-8")
        for name, value in (("X0", 320 + 63 - 256), ("Y0", 240 + 8 - 128), ("X1", 320 + 449 - 256), ("Y1", 240 + 248 - 128)):
            self.assertIn(f"HUD_SCOPE_{name} {value}.0f", defs)


if __name__ == "__main__":
    unittest.main()

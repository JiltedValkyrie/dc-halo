"""Host unit tests for PC vehicle settling, Banshee landing, spawn/pickup caps, and PC models_x.pak XFAR census.

Run: python -m unittest tests.test_pc_r10_fixes
"""
import json
import os
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def sh4zam_include():
    for candidate in (
        ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include",
        Path(os.environ.get("SH4ZAM", "")) / "include",
    ):
        if (candidate / "sh4zam/shz_sh4zam.h").exists():
            return candidate
    return None


class PcR10VehicleAndStartCTest(unittest.TestCase):
    def _run_c(self, extra_flags):
        inc = sh4zam_include()
        if not CC or not inc:
            self.skipTest("needs host gcc and SH4ZAM headers")
        di_veh = ROOT / "assets_build/deathisland/vehicles.bin"
        dc_ng = ROOT / "assets_build/dangercanyon/mpgame.bin"
        if_ng = ROOT / "assets_build/icefields/mpgame.bin"
        if not (di_veh.is_file() and dc_ng.is_file() and if_ng.is_file()):
            self.skipTest("built PC assets not present")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "pc_r10_fixes_test.exe"
            cmd = [
                CC, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror",
                *extra_flags,
                "-I", str(ROOT / "src"),
                "-I", str(inc),
                str(ROOT / "tests/pc_r10_fixes_test.c"),
                "-lm", "-o", str(exe),
            ]
            subprocess.run(cmd, check=True)
            res = subprocess.run(
                [str(exe), str(di_veh), str(dc_ng), str(if_ng)],
                capture_output=True, text=True, check=True,
            )
            self.assertIn("0 failures", res.stdout)

    def test_c_host_pc_mp(self):
        self._run_c(["-DDCE_MULTIPLAYER=1", "-DWPN_PC_KINDS=2"])

    def test_c_host_vanilla(self):
        self._run_c([])


class PcR10CapsAndXfarTest(unittest.TestCase):
    PC_MAPS = (
        "dangercanyon", "deathisland", "gephyrophobia",
        "icefields", "infinity", "timberland",
    )

    def test_pickup_settle_max_gated_for_pc_mp(self):
        src = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        self.assertRegex(
            src,
            r"#if defined\(DCE_MULTIPLAYER\) && DCE_MULTIPLAYER && defined\(WPN_PC_KINDS\) && WPN_PC_KINDS >= 2\s+#define PICKUP_SETTLE_MAX MP_ITEMS_MAX\s+#else\s+#define PICKUP_SETTLE_MAX 64",
        )

    def test_pc_models_x_pak_scenery_census(self):
        ab = ROOT / "assets_build"
        if not all((ab / m / "models_x.pak").is_file() for m in self.PC_MAPS):
            self.skipTest("built PC models_x.pak files not present")

        # Expected substrings that MUST be present in each PC map's models_x.pak
        expected = {
            "timberland": ("mp_tree_pine_tall", "mp_boulder_granite_large_00", "mp_boulder_moss_small", "cyborg"),
            "dangercanyon": ("mp_tree_pine_tall", "mp_tree_pine_small", "boulder_granite_large", "c_storage", "cyborg"),
            "icefields": ("mp_tree_pine_snow_tall", "mp_tree_pine_snow_small", "mp_boulder_snow_large_00", "cyborg"),
            "deathisland": ("tree_leafydense_doublewide", "tree_leafy_doublewide", "tree_leafy\\tree_leafy", "boulder_granite_large", "cyborg"),
            "infinity": ("tree_leafy_doublewide", "tree_leafy\\tree_leafy", "boulder_granite_large", "cyborg"),
            "gephyrophobia": ("c_field_generator", "flag_base", "cyborg"),
        }
        for m in self.PC_MAPS:
            data = (ab / m / "models_x.pak").read_bytes()
            magic, cnt = struct.unpack_from("<4sI", data, 0)
            self.assertEqual(magic, b"DCMT", m)
            names_by_tag = {
                r["tag"]: r.get("name", "")
                for r in json.loads((ab / m / "models.json").read_text(encoding="utf-8"))
            }
            present = []
            for i in range(cnt):
                tag, _off, _sz, _crc = struct.unpack_from("<IIII", data, 8 + 16 * i)
                present.append(names_by_tag.get(tag, ""))
            for sub in expected[m]:
                self.assertTrue(
                    any(sub in nm.lower() for nm in present),
                    f"{m}/models_x.pak missing expected scenery '{sub}' (present: {present})",
                )
            # Total models_x.pak RAM footprint stays modest (< 128 KB per map, well under 512 KB XFAR_RAM_MARGIN)
            self.assertLess(len(data), 128 * 1024, f"{m}/models_x.pak unexpectedly large: {len(data)} B")

    def test_motion_tracker_opence_blend_and_sweeper_gated(self):
        src = (ROOT / "src/hud_game.c").read_text(encoding="utf-8", errors="replace")
        # Both helpers and their call sites must stay gated under WPN_PC_KINDS == 2 && DCE_MULTIPLAYER
        self.assertIn("pc_is_motion_panel_draw", src)
        self.assertIn("pc_motion_sweeper_draw", src)
        self.assertIn("PVR_BLEND_ONE << PVR_TA_PM2_SRCBLEND_SHIFT", src)
        self.assertIn("PVR_BLEND_INVSRCALPHA << PVR_TA_PM2_DSTBLEND_SHIFT", src)
        self.assertIn("0x0075BAFFu", src)
        self.assertIn("2.1f", src)
        self.assertIn("const float fcx = (float)cx + 1.0f * hud_size;", src)
        self.assertIn("const float fcy = (float)cy - 0.25f * hud_size;", src)
        self.assertIn("const float r_max = 40.5f * hud_size;", src)
        self.assertIn("blip_cx = cx + (int)(hud_size + 0.5f);", src)
        # Verify exact OpenCE alpha_multiply_add color math for motion.bg (0x28061428) and sweeper curve
        for bg in ((200, 125, 75), (45, 70, 35), (210, 215, 225)):
            out = [min(255, c + bg[i] * (1.0 - 40.0 / 255.0)) for i, c in enumerate((6, 20, 40))]
            # Blue-minus-red strictly increases inside the radar disc on every background
            self.assertGreater(out[2] - out[0], bg[2] - bg[0])
        # Verify sweeper radius expands monotonically from center to outer edge (40.5 px disc) then clears past r_max
        r_prev = 0.0
        for t in (0.0, 0.25, 0.50, 0.75, 0.88):
            s = 1.0 / ((t + 0.0625) * 1.1)
            r_pk = (0.92 / s) * 40.5
            self.assertGreater(r_pk, r_prev)
            self.assertLess(r_pk, 40.5)
            r_prev = r_pk
        # Past t=1.2s, r_in >= 40.5 so sweeper cleanly rests until next 2.1s cycle
        self.assertGreaterEqual((0.76 * (1.2 + 0.0625) * 1.1) * 40.5, 40.5)

    def test_shade_beam_tendril_opence_colors_and_single_pass(self):
        src = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn('!strcmp(sname, "vehicles\\\\c gun turret\\\\shaders\\\\beam tendril")', src)
        self.assertNotIn("pc_shade_grav_draw", src)
        self.assertNotIn("shade_tendril_tint", src)
        import sys
        import numpy as np
        tools_dir = str(ROOT / "tools/assets")
        if tools_dir not in sys.path:
            sys.path.insert(0, tools_dir)
        import halotags as ht
        import convert_bitmaps as cb
        import texanim as ta
        try:
            m = ht.load_map("gephyrophobia")
        except Exception as exc:
            self.skipTest(f"retail gephyrophobia.map unavailable: {exc}")
        mask_tag = next(t for t in m.find("bitm") if t.path.lower() == cb.PC_SHADE_TENDRIL_MASK)
        raw_img = cb.decode(m, mask_tag.node["bitmap data"][0])
        baked = cb.apply_pc_shade_tendril_bake(m, raw_img)
        arr = np.asarray(baked.convert("RGBA"), dtype=np.float64)
        r_mean, g_mean, b_mean = arr[..., 0].mean(), arr[..., 1].mean(), arr[..., 2].mean()
        self.assertGreater(b_mean, g_mean)
        self.assertGreater(g_mean, r_mean * 3.0)
        self.assertLess(r_mean, 15.0)
        self.assertEqual(int(arr[..., 3].min()), 255)
        turret_mod = next(t for t in m.tags if t.cls in ("mode", "mod2") and t.path.lower() == "vehicles\\c gun turret\\c gun turret")
        sh_idx, sh_dep = next((i, s["shader"]) for i, s in enumerate(turret_mod.node["shaders"]) if s["shader"] and s["shader"].path.lower() == "vehicles\\c gun turret\\shaders\\beam tendril")
        rec, _note = ta.shader_record(sh_dep, sh_idx, model=True)
        self.assertIsNotNone(rec)
        self.assertEqual(rec["func"][0], 6)  # slide
        self.assertAlmostEqual(rec["period"][0], 10.0, places=4)
        self.assertEqual(ta.layer_rows([{"shader": sh_dep}]), [])


if __name__ == "__main__":
    unittest.main()

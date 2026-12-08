"""#379 phase 1, placed decals: the scenario's floor paint / signage and scorches (tools/assets/decals.py -> <map>/decals.pak 'DCDL', src/placed_decals.h, level.c placed_decals_*).
The pure reader / pick is tested on the host (tests/placed_decals_test.c); level.c cannot be built here, so its wiring is source rules (the SH-4 check is sh-elf-gcc -fsyntax-only of
src/level.c); the baker's output is read back with its Python mirror when assets_build has a decals.pak (skipped without)."""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
CC = shutil.which(os.environ.get("CC", "gcc"))


def body(sig):
    start = LEVEL.index(sig + " {")
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class Host(unittest.TestCase):
    def test_pure_reader_and_pick(self):
        if not CC:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "pd.exe"
            subprocess.run([CC, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam" / "include"), str(ROOT / "tests" / "placed_decals_test.c"), "-lm", "-o", str(exe)], check=True,
                           creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            out = subprocess.run([str(exe)], check=True, capture_output=True, text=True, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0)).stdout
        self.assertIn("placed_decals_test: ok", out)


class Baker(unittest.TestCase):
    def test_kinds_and_paths(self):
        import decals
        self.assertEqual(decals.tag_path("Dep(deca:effects\\decals\\bullet holes\\grenade char)"), "effects\\decals\\bullet holes\\grenade char")
        self.assertEqual(decals.kind_of("burn", "effects\\decals\\bullet holes\\grenade char"), decals.KIND_SCORCH)
        self.assertEqual(decals.kind_of("painted sign", "levels\\a10\\decals-environment\\decal floor cryo b"), decals.KIND_SIGN)
        self.assertIsNone(decals.kind_of("scratch", "effects\\decals\\blood splats\\blood splat"))   # blood: not phase 1
        self.assertIsNone(decals.kind_of("scratch", "effects\\decals\\bullet holes\\metal"))        # bullet holes: not phase 1
        self.assertEqual(decals.MAX_TEX, 10)
        self.assertEqual(decals.ROW.size, 20)
        self.assertEqual(decals.TEXROW.size, 32)

    def test_built_paks_read_back(self):
        import decals
        seen = 0
        for pak in sorted((ROOT / "assets_build").glob("*/decals.pak")):
            seen += 1
            info = decals.read_pak(pak.read_bytes())
            self.assertLessEqual(len(info["rows"]), 512, pak)
            self.assertLessEqual(len(info["textures"]), 10, pak)
            self.assertLessEqual(info["vram"], 180 * 1024, pak)   # a10 120 KB, d40 129 KB, c10 162 KB measured
            data = pak.read_bytes()
            for off, size, side, fmt, flags, mips in info["textures"]:
                self.assertEqual((fmt, flags, mips), (2, 3, 0), pak)          # ARGB4444, twiddled + VQ, no mips
                self.assertEqual(side & (side - 1), 0, pak)
                self.assertLessEqual(off + size, len(data), pak)
                self.assertEqual(size, side * side // 4 + 2048, pak)           # 2 bpp index + the 2 KB codebook
            for x, y, z, yaw, pitch, kind, tex, radius, flags in info["rows"]:
                self.assertIn(kind, (0, 1), pak)
                self.assertTrue(20 <= radius <= 4000, pak)
                if kind == 1:
                    self.assertLess(tex, len(info["textures"]), pak)
        if not seen:
            self.skipTest("no decals.pak built")


class Wiring(unittest.TestCase):
    def test_load_after_the_cards_and_free_with_the_level(self):
        self.assertIn("load_cards();\n        resolve_card_requests();\n        placed_decals_load();", LEVEL)
        self.assertIn("placed_decals_free();   /* #379: the table and the sign textures go with the level */\n    cryo_choreo_reset();", LEVEL)
        self.assertIn("placed_decals_forget();", body("static void level_pvr_start(const video_t *video)"))
        self.assertIn("FX_TIMED(1, draw_decals()));\n        PROFILE_JOB(FP_FX, FX_TIMED(1, placed_decals_draw()));", LEVEL)

    def test_gates(self):
        load = body("static void placed_decals_load(void)")
        for gate in ("!campaign_mode", "firefight_mode", "cinema_mode", "gallery_on", "decal_quality < 1", "!coll_loaded()", "mp_mode"):
            self.assertIn(gate, load, gate)
        draw = body("static void placed_decals_draw(void)")
        for gate in ("!campaign_mode", "firefight_mode", "cinema_mode", "decal_quality < 1", "PD_DRAW_CAP"):
            self.assertIn(gate, draw, gate)

    def test_vram_reserve_and_ray(self):
        load = body("static void placed_decals_load(void)")
        self.assertIn("pvr_mem_available() < (size_t)bytes + lazy_reserve + 32u * 1024u", load)   # beyond the lazy reserve (her logs: 653 KB free includes a 448 KB reserve)
        self.assertIn("PD_RAY_WU", load)                                                          # OpenCE decal_new: a ray of 1 wu onto the BSP
        self.assertIn("coll_trace(from, to, 0.0f, &tr)", load)
        self.assertIn("front facing", load)

    def test_one_quad_a_decal_and_the_cap(self):
        draw = body("static void placed_decals_draw(void)")
        self.assertIn("frame_vertices += 4;", draw)
        self.assertIn("pd_pick(pd.rows, pd.count, cam, fwd_axis, PD_DRAW_CAP, idx, d2)", draw)

    def test_constants_and_the_cap_values(self):
        h = (ROOT / "src" / "placed_decals.h").read_text(encoding="utf-8")
        self.assertRegex(h, r"#define PD_DRAW_CAP 48u")
        self.assertRegex(h, r"#define PD_FADE_WU 20\.0f")
        self.assertRegex(h, r"#define PD_MAX_TEX 10u")
        self.assertRegex(h, r"#define PD_SIGN_OPACITY 0\.85f")   # Gouache 2026-11-15
        self.assertRegex(h, r"#define PD_SIGN_LIGHT 0\.78f")
        self.assertRegex(h, r"#define PD_SCORCH_OPACITY 0\.6f")
        draw = body("static void placed_decals_draw(void)")
        self.assertIn("PD_SIGN_OPACITY", draw)
        self.assertIn("PD_SCORCH_OPACITY", draw)

    def test_build_registration(self):
        import build_map
        self.assertEqual(build_map.steps("a10")["decals"][:2], ["tools/assets/decals.py", "--map"])
        self.assertIn("decals.pak", (ROOT / "tools" / "assets" / "build_map.py").read_text(encoding="utf-8"))
        self.assertIn('"decals.pak"', (ROOT / "tools" / "disc_sort.py").read_text(encoding="utf-8"))
        self.assertIn('"decals.pak"', (ROOT / "tools" / "verify_build_inputs.py").read_text(encoding="utf-8"))
        import mp_maps
        for name in sorted(mp_maps.MP_MAPS)[:3]:
            self.assertNotIn("decals", build_map.steps(name), name)   # campaign only


if __name__ == "__main__":
    unittest.main()

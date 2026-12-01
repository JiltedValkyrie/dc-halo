"""F-TORCH-C NORMAL MAPS multi-pass, release path (b27): ONE palette, never the held skull's bank 0 (Lead 2026-11-30, Option A: the negative half of a cross is the one palette read through the
inverted map). Host run of tests/torch_c_palette_test.c plus source pins on level.c."""
import re
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


def block(start, end):
    i = LEVEL.index(start)
    return LEVEL[i:LEVEL.index(end, i)]


class Palette(unittest.TestCase):
    def test_inverted_map_equals_the_retired_second_palette(self):
        with tempfile.TemporaryDirectory() as d:
            exe = Path(d) / "pal.exe"
            c = subprocess.run(["gcc", "-std=c11", "-O1", "-Wall", "-Werror", "-I", str(ROOT / "third_party/sh4zam/include"), str(ROOT / "tests" / "torch_c_palette_test.c"), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(c.returncode, 0, c.stderr)
            r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(r.returncode, 0, r.stdout)

    def test_the_skull_palette_bank_is_never_written(self):
        bake = block("static int torch_c_bake(", "\n#endif\nstatic pvr_ptr_t upload_texture(")
        self.assertNotIn("bank_q", LEVEL)
        writes = re.findall(r"pvr_set_pal_entry\(([^;]*)\);", bake)
        self.assertEqual(len(writes), 1, writes)
        self.assertIn("lst->bank_p * 256u + q", writes[0])
        for m in re.finditer(r"\{ MAP_\w+, (\d+)u, \{", block("static const torch_c_list_t torch_c_list[] = {", "};")):
            self.assertEqual(int(m.group(1)), 3)   # bank 3 only: 0 is the skull (#474), 1 the HUD / dossier 4 bit palettes, 2 the sun ramp
        self.assertEqual(len(re.findall(r"8BPP_PAL\(bank\)", bake)), 1)
        self.assertIn("bank = lst->bank_p", bake)

    def test_cross_negative_half_reads_the_inverted_map(self):
        self.assertIn("#define TORCH_C_VMAPS 8u", LEVEL)
        self.assertIn("#define TORCH_C_HDRS 16u", LEVEL)
        cell = block("static void __attribute__((noinline)) torch_c_cell(", "\n}\n")
        self.assertIn("hdr[n++] = (uint8_t)((TORCH_C_MAPS + j - 2u) * 2u + (t[j] > 0.0f ? 1u : 0u));", cell)
        self.assertIn("(uint8_t)(255u - g[j * TORCH_C_BYTES + t])", LEVEL)
        # Cortana 2026-11-30: the inverted map is 255 - k of the SAME stored byte (a second bake from -v differs by 1 level at 3 to 7 texels): it is made from g[] after the grey bake, never re-baked
        self.assertIn("g[(TORCH_C_MAPS + j - 2u) * TORCH_C_BYTES + t] = (uint8_t)(255u - g[j * TORCH_C_BYTES + t]);", LEVEL)
        self.assertEqual(LEVEL.count("0.5f + v[j] * k[j]"), 1)   # the grey bake runs once; the inverted maps do not call it

    def test_the_engine_is_in_the_release_tier_and_the_row_stays_debug(self):
        fx = (ROOT / "src" / "pvr_fx.h").read_text(encoding="utf-8")
        self.assertIn("#define TORCH_C (TORCH_BUMP && PVR_FX_SUBSET)", fx)
        self.assertIn("#define TORCH_C_DEBUG (TORCH_BUMP && PVR_FX_LIVE)", fx)
        self.assertIn("const int nm_mode = MENU_NM_MULTI_DEFAULT;", LEVEL)   # a release image: ON = BEST 4
        lst = block("static const torch_c_list_t torch_c_list[] = {", "};")
        self.assertEqual(sorted(re.findall(r"MAP_\w+", lst)), ["MAP_C20"])   # b27: c20 only (her order 2026-11-30: a10 stays dot3; b40 has no free palette bank, the volume light's bank 3)

    def test_unlisted_bump_layers_keep_their_dot3_pass(self):   # her order 2026-11-30: nothing goes flat while NORMAL MAPS is on
        self.assertNotIn("torch_c_map && c_slot < 0", LEVEL)
        self.assertIn("const int c_baked = torch_c_map && material_c_slot[i * 2u + (unsigned)l] >= 0;", LEVEL)
        self.assertIn("const int screen = a10_screen || (bump_layer && torch_bump_map && !c_baked);", LEVEL)


if __name__ == "__main__":
    unittest.main()

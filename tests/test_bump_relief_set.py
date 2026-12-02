"""F-BUMP-RELIEF-SET (her order 2026-11-23: "Bump" is one regular dot3 pass; the C grey-term pass is retired, #455 closes as a DEPARTURE): Balanced and Performance (Bump OFF) draw the ORIGINAL baked relief,
Fidelity (Bump ON) the soft b21 relief with the dot3 pass on top. The listed campaign maps bake every relief base twice: the soft picture (data index 0) and the original one as a second entry of the same tag
(RELIEF_LEGACY_DATA_INDEX 0xB4); level.c takes the second while the Bump row is OFF. Each pin is a function of the source text, mutations at the end.
Run: python -m unittest tests.test_bump_relief_set"""
import re
import sys
import unittest
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import metal_relief as mr  # noqa: E402
import torch_bump  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
CONVERT = (ROOT / "tools" / "assets" / "convert_bitmaps.py").read_text(encoding="utf-8")


def swap_pin(level):
    """The material base map takes the original relief entry while the Bump row is OFF, on a listed map only, never a missing entry."""
    i = level.index("material_texture[i] = materials[i].base == 0xFFFFFFFFu ? -1 : find_entry(materials[i].base, 0);")
    body = level[i:i + 1400]
    return all(x in body for x in ("#if TORCH_BUMP", "torch_bump_listed(map_current())", "find_entry(materials[i].base, RELIEF_LEGACY_DATA_INDEX)", "if (original >= 0 && !torch_normal) material_texture[i] = original;"))


class DataIndex(unittest.TestCase):
    def test_one_value_in_the_tool_and_the_game(self):
        self.assertIn("RELIEF_LEGACY_DATA_INDEX = 0xB4", CONVERT)
        self.assertIn("#define RELIEF_LEGACY_DATA_INDEX 0xB4", LEVEL)

    def test_no_other_derived_entry_takes_it(self):
        taken = re.findall(r"^[A-Z_]*DATA_INDEX\s*=\s*(0x[0-9A-Fa-f]+)", CONVERT, re.M)
        self.assertEqual(1, [t.lower() for t in taken].count("0xb4"), taken)   # the 0xB0 .. 0xB3 and 0xC0 .. rows are the others
        self.assertEqual(1, len(re.findall(r"#define \w+ 0xB4\b", LEVEL)))


class Game(unittest.TestCase):
    def test_bump_off_draws_the_original_relief(self):
        self.assertTrue(swap_pin(LEVEL))

    def test_the_swap_follows_the_row_not_the_map_alone(self):
        self.assertFalse(swap_pin(LEVEL.replace(" && !torch_normal)", ")")))   # mutation: Bump ON would draw the original too
        self.assertFalse(swap_pin(LEVEL.replace("torch_bump_listed(map_current())", "1")))   # mutation: every map would look the entry up
        self.assertFalse(swap_pin(LEVEL.replace("if (original >= 0 && !torch_normal)", "if (!torch_normal)")))   # mutation: a missing entry would zero the texture

    def test_one_regular_dot3_pass_c_is_gone(self):
        # b27: the multi-pass engine is back (F-TORCH-C-DEBUG, her order 2026-11-30: the release NORMAL MAPS list, c20), only under TORCH_C; the old demo names stay gone
        for gone in ("NM_AZIMUTH_DOWN", "NM_SLOT_FLIP"):
            self.assertNotIn(gone, LEVEL, gone)
        self.assertIn("#define TORCH_C_VMAPS 8u", LEVEL)   # tests/test_torch_c.py and test_torch_c_palette.py pin the engine itself
        self.assertIn("bump_parameters", LEVEL)   # the PVR bump overlay (TEX_FMT_BUMP textures, the cell light) is the pass
        self.assertIn("torch_cell_leaf(const float *a, const float *b, const float *c, uint8_t out)", LEVEL)

    def test_the_release_cone_is_area_75_fade_50(self):
        self.assertIn("#define TORCH_BUMP_COS2_OUTER 0.844177f", LEVEL)
        self.assertIn("#define TORCH_BUMP_COS2_INNER 0.959396f", LEVEL)


class Bake(unittest.TestCase):
    def test_second_entry_only_where_the_soft_relief_is_baked(self):
        self.assertIn("if torch_bump.listed(MAP_ID) and torch_bump.keeps_relief(MAP_ID) and mrel.campaign(MAP_ID):", CONVERT)
        self.assertIn("RELIEF_LEGACY.update({b: (old_pairs.get(b), old_scales.get(b, 1.0)) for b in RELIEF_FROM_BUMP})", CONVERT)
        self.assertIn("if t.index in RELIEF_LEGACY:", CONVERT)
        self.assertIn("out_ents.append((t.index, RELIEF_LEGACY_DATA_INDEX, blob, ow, oh, side, height, fmt, flags, mips))", CONVERT)
        self.assertIn('info["relief_legacy"]', CONVERT)

    def test_the_second_entry_is_the_old_bake(self):
        i = CONVERT.index("if bi == 0 and legacy:")
        body = CONVERT[i:i + 700]
        self.assertIn("RELIEF_LEGACY[tag.index]", body)
        self.assertIn("morton_unswizzle, old_scale, None), None)", body)   # map id None = metal_relief's old bake (old key light, LANCZOS, round(w / scale) tile)
        self.assertIn("elif bi == 0 and tag.index in RELIEF_FROM_BUMP:", CONVERT)   # the soft bake stays the data index 0 picture

    def test_the_two_bakes_differ_on_the_same_normals(self):
        n = np.zeros((8, 8, 3), np.float32)
        n[..., 2] = 1.0
        n[:, :4, 0], n[:, :4, 2] = 0.6, 0.8
        soft = mr.relief_intensity(n, "a10")
        old = mr.relief_intensity(n, None)
        self.assertFalse(np.allclose(soft, old))   # a different light and strength: the two entries are not the same picture
        self.assertEqual(mr.LEGACY_STRENGTH, 1.0)
        self.assertTrue(mr.campaign("a10") and not mr.campaign(None) and not mr.campaign("c40"))

    def test_every_listed_map_keeps_the_relief_and_is_a_campaign_map(self):
        self.assertEqual(set(torch_bump.MAPS), set(mr.CAMPAIGN_MAPS))
        self.assertTrue(all(m == "layers" for m in torch_bump.MODES.values()))   # #490 step 1 undone (her 2026-12-01: the b23 soft relief under the live map)


class NmapRow(unittest.TestCase):
    """#490: one NMAP load row a load (bases clean / relief-only / mode), the per base rows FULL only and capped."""

    def test_load_row(self):
        self.assertIn('printf("NMAP load: bases clean %u, relief-only %u, mode %s\\n", nmap_clean, nmap_relief, !torch_bump_map ? "off" : nmap_multi ? "multipass" : "dot3");', LEVEL)
        self.assertIn("if (serial_verbose && nmap_rows < NMAP_BASE_ROWS) { nmap_rows++;", LEVEL)   # FULL only twice over: the guard and serial_tier.h
        self.assertIn("#define NMAP_BASE_ROWS 40u", LEVEL)
        tier = (ROOT / "src" / "serial_tier.h").read_text(encoding="utf-8")
        self.assertIn('"NMAP base"', tier)
        self.assertNotIn('"NMAP load', tier)   # the load row stays on the cable in QUIET

    def test_z_step_under_one_rung(self):
        step = float(re.search(r"#define TORCH_C_Z_STEP ([0-9.e-]+)f", LEVEL).group(1))
        env = (ROOT / "src" / "env_reflect.h").read_text(encoding="utf-8")
        rung = float(re.search(r"#define BSP_LAYER_Z_BIAS ([0-9.]+)f", env).group(1)) - 1.0
        self.assertLess(7 * step, rung)   # eight passes: seven steps from the first, under one rung (1.2e-6)


if __name__ == "__main__":
    unittest.main()

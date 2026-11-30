"""F-TORCH-C (#455) RETIRED (her order 2026-11-23: live normal mapping is retired; one regular dot3 pass, named "Bump"; #455 closes as a DEPARTURE). The grey-term passes (torch_c_lut / torch_c_terms /
torch_c_bake / torch_c_cell, the 20 / 32 KB grey maps per material, the five-grey-map list) are gone from level.c; this file only keeps them gone. The pass that stays and its second baked relief set:
tests/test_bump_relief_set.py, tests/test_torch_cells.py, tests/test_torch_bump_rollout.py, tests/test_pvr_bump.py, tests/test_nm_debug_rows.py.
Run: python -m unittest tests.test_torch_c"""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


class Retired(unittest.TestCase):
    def test_the_c_pass_is_in_level_c_only_under_torch_c(self):   # b27: the engine is back (F-TORCH-C-DEBUG, release tier since the NORMAL MAPS list); only these old names stay gone
        for name in ("torch_c_lut", "torch_c_terms", "torch_c_bake", "torch_c_cell", "torch_c_list[]", "TORCH_C_SIDE", "TORCH_C_AZIMUTH_DOWN"):
            a = LEVEL.index(name)
            self.assertTrue(LEVEL.rfind("#if TORCH_C\n", 0, a) > LEVEL.rfind("#endif", 0, a), name)   # the first sight is inside an open #if TORCH_C
        for gone in ("TORCH_C_ONE_BANK", "torch_c_reach", "bank_q"):
            self.assertNotIn(gone, LEVEL, gone)

    def test_the_dot3_overlay_is_the_pass(self):
        self.assertIn("is_bump", LEVEL)
        self.assertIn("bump_setup(", LEVEL)
        self.assertIn("TEX_FMT_BUMP", LEVEL)


if __name__ == "__main__":
    unittest.main()

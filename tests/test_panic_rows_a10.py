"""F-GRUNT-PANIC on a10 (her order 2026-11-05: a10 gets the fixes): no map is left on the Jackal-only weapons.bin rows. Host test, no bake."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import export_weapons as ew


class PanicRowsA10(unittest.TestCase):
    def test_no_map_off(self):
        self.assertNotIn("a10", ew.PANIC_ROWS_OFF_MAPS)
        self.assertEqual((), tuple(ew.PANIC_ROWS_OFF_MAPS))

    def test_grunt_and_elite_rows_kept(self):
        self.assertEqual(("grunt", "elite"), tuple(ew.PANIC_ACTRS))


if __name__ == "__main__":
    unittest.main()

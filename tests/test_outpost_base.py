"""OUTPOST O9 (Halo: DCE DEPARTURE): the base (src/outpost_base.h, tests/outpost_base_test.c) and its level.c wiring: level_outpost_base takes HALOPOST's six levels,
the ARMOURY loadout replaces the fixed one (level 0 = today's), the MED BAY level reaches the bots' skills and the player's revive."""
import unittest

import test_firefight
from test_firefight import read


class BaseHost(unittest.TestCase):
    run_c = test_firefight.FirefightHost.run_c

    def test_base(self):
        self.assertIn("outpost_base_test: ok", self.run_c(["tests/outpost_base_test.c"]))


class BaseWiring(unittest.TestCase):
    def test_level(self):
        level = read("src/level.c")
        self.assertIn("void level_outpost_base(const uint8_t levels[6], unsigned armoury_pick);", read("src/level.h"))
        fn = level[level.index("void level_outpost_base(const uint8_t levels[6], unsigned armoury_pick) {"):]
        fn = fn[:fn.index("\n}\n")]
        self.assertIn("if (!OUTPOST_RELEASE || !levels) return;", fn)   # without OUTPOST: every level 0, today's FIREFIGHT
        self.assertIn("const oba_loadout_t kit = obase_loadout(ff_base, ff_armoury_pick);", level)
        self.assertIn("gameplay.player.grenades = kit.frags;", level)
        self.assertNotIn("gameplay.player.grenades = 2;", level)
        self.assertLess(level.index("ff_base_medbay = (uint8_t)obase_medbay(ff_base);"), level.index("        firefight_resolve_bots();\n"))

    def test_facility_order_is_halopost(self):
        h = read("src/outpost_base.h")
        self.assertIn("enum { OBA_ARMOURY, OBA_BARRACKS, OBA_MOTOR_POOL, OBA_MED_BAY, OBA_COMMS, OBA_RANGE, OBA_FACILITIES };", h)


if __name__ == "__main__":
    unittest.main()

"""The squads' major upgrade (OpenCE ai/ai.c :586-624, ai/encounters.c :3216-3228): ai.bin carries each squad's `major upgrade` in the squad pad (enum + 1), level.c rolls it per spawn row."""
import struct
import sys
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_ai as ca  # noqa: E402

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


class MajorUpgrade(unittest.TestCase):
    def test_enum_matches_the_header(self):   # ai_scenario_definitions.h actor_major_upgrade
        self.assertEqual({"normal": 0, "few": 1, "many": 2, "none": 3, "all": 4}, ca.MAJOR_UPGRADES)

    def test_a10_squads_carry_it(self):
        path = ROOT / "assets_build/a10/campaign/ai.bin"
        if not path.exists(): self.skipTest("a10 ai.bin not built")
        d = path.read_bytes()
        h = struct.unpack_from(ca.HEADER, d, 0)
        lc, ac, pc, ec, sc = h[2:7]
        off = struct.calcsize(ca.HEADER) + lc * struct.calcsize(ca.LIST_ROW) + ac * struct.calcsize(ca.ATOM_ROW) + pc * struct.calcsize(ca.POINT_ROW) + ec * struct.calcsize(ca.ENCOUNTER_ROW)
        got = Counter(struct.unpack_from(ca.SQUAD_ROW, d, off + i * struct.calcsize(ca.SQUAD_ROW))[6] for i in range(sc))
        self.assertEqual({1: 115, 4: 18, 2: 8, 5: 3}, dict(got))   # a10: 115 normal, 18 none, 8 few, 3 all (+ 1)

    def test_the_level_rolls_per_spawn(self):
        self.assertIn("static uint32_t spawn_variant_tag(const campaign_spawn_t *s) {", LEVEL)
        self.assertIn("const uint32_t vtag=spawn_variant_tag(s);", LEVEL)
        self.assertIn("gameplay_set_actor_variant_tag(&gameplay,slot,vtag);", LEVEL)
        self.assertIn("mode-1==1 ? WPN_DIFF_MAJOR_UPGRADE_1 : mode-1==2 ? WPN_DIFF_MAJOR_UPGRADE_2 : WPN_DIFF_MAJOR_UPGRADE", LEVEL)


if __name__ == "__main__":
    unittest.main()

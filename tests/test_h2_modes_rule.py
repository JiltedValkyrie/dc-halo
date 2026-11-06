"""F-MP-H2-MODES: the lobby's inline rule stays the same as mp_type_on_map (mp_lobby.h stays free of the engine header). Build 15's Halo 2 modes replace both."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class H2ModesRule(unittest.TestCase):
    def test_same_rule(self):
        types = (ROOT / "src/mp_types.h").read_text(encoding="utf-8")
        lobby = (ROOT / "src/mp_lobby.h").read_text(encoding="utf-8")
        self.assertIn("mp_h2_types[map - MP_H2_FIRST_MAP] >> type & 1u", types)   # both read the table written from the map rows
        self.assertIn("mp_h2_types[m->map - MP_H2_FIRST_MAP] >> m->gametype & 1u", lobby)
        self.assertNotIn("mp_types.h", lobby.split("mp_lobby_rules_valid")[0].split("#include")[-1].split("\n")[0])


if __name__ == "__main__":
    unittest.main()

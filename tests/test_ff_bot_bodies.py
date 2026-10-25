"""FIREFIGHT's bots wear the Halo 1 Chief (so their armour colour copies) whatever the player's own body is, and the bots say Spartan, not Chief (source pins; the behaviour needs a boot)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Pins(unittest.TestCase):
    def test_alternate_player_body_leaves_the_bots_the_halo_1_chief(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf-8")
        body = text.split("static void ff_bodies_load(FILE *pakf, const uint32_t *table, uint32_t mcount) {")[1].split("static const gallery_row_t *gallery_row_of")[0]
        self.assertIn("if (alt_chief_size && alt_chief_owner == entries && pakf && table) {", body)
        self.assertIn("alt_chief_size = 0;   /* model_row: the map's own row, not the alternate blob */", body)
        self.assertIn("model_row(pakf, table, row_slot, 1, &row);", body)
        self.assertIn("ff_body_model[slot - 1] = ce;", body)
        self.assertLess(body.index("alt_chief_size = kept;"), body.index("load_model(m, &row)"))   # restored before anything else reads it
        self.assertIn("ff_bodies_load(pakf, table, mcount);", text)

    def test_the_player_is_spartan_not_chief_in_the_chat(self):
        text = (ROOT / "src/level.c").read_text(encoding="utf-8")
        self.assertIn("ff.chat.spartan = 1;", text)
        self.assertIn("t->name = ffc_who_name_c(&ff.chat, 0);", text)
        chat = (ROOT / "src/firefight_chat.h").read_text(encoding="utf-8")
        self.assertIn('swap = c->tag[0] ? c->tag : "Spartan";', chat)
        self.assertNotIn('ff.chat.tag[0] ? ff.chat.tag : "CHIEF"', text)


if __name__ == "__main__":
    unittest.main()

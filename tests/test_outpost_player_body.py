"""OUTPOST earned armour, the player's third person body (Halo: DCE DEPARTURE, not OpenCE; docs/plans/OUTPOST.md 3.7): src/level.c level_set_outpost_player, ff_bodies_prepare / ff_bodies_load
slot 0, firefight_player_body, cc_colour_prepare (the swatch row), alt_chief_prepare (the campaign MASTER CHIEF setting is not read in OUTPOST). Wiring pins; the tier logic is
tests/outpost_armour_test.c."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


def body(signature):
    start = LEVEL.index(signature)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class Wiring(unittest.TestCase):
    def test_the_entry_point_is_declared_and_defined(self):
        header = (ROOT / "src/level.h").read_text(encoding="utf-8")
        self.assertIn("void level_set_outpost_player(int active, unsigned shown_tier, int female, const char tag[3], int swatch);", header)
        fn = body("void level_set_outpost_player(")
        self.assertIn("outpost_pl_body = oa_body(shown_tier, female != 0, tag);", fn)
        self.assertIn("active && oa_takes_colour(&outpost_pl_body) && swatch >= 0 ? ob_player_row((unsigned)swatch) : (uint8_t)OB_NO_CC_ROW;", fn)

    def test_only_a_firefight_run_with_the_switch_changes_anything(self):
        self.assertIn("static inline int outpost_player_active(void) { return outpost_pl_on && firefight_mode; }", LEVEL)
        draw = body("static void firefight_player_body(void) {")
        self.assertIn("static inline int player_drawn_body(void) { return ff_player_model >= 0 && outpost_player_active() ? ff_player_model : player_body; }", LEVEL)
        self.assertIn("p->model = (uint16_t)player_drawn_body();", draw)
        self.assertIn("p->outpost_pl = (uint8_t)outpost_player_active();", draw)

    def test_the_players_body_row_is_prepared_and_loaded_like_a_bots(self):
        prep = body("static void ff_bodies_prepare(void) {")
        self.assertIn("for (unsigned slot = outpost_player_active() ? 0u : 1u; slot <= bots; slot++)", prep)
        self.assertIn("slot ? ff_slot[slot - 1].body : outpost_pl_body.body", prep)
        load = body("static void ff_bodies_load(FILE *pakf, const uint32_t *table, uint32_t mcount) {")
        self.assertIn("ff_player_model = -1;", load)
        self.assertIn("if (slot) ff_body_model[slot - 1] = of_body[body]; else ff_player_model = of_body[body];", load)

    def test_the_swatch_is_a_recruit_copy_row(self):
        fn = body("static void cc_colour_prepare(const model_t *m, const placement_t *pl) {")
        self.assertIn("pl->outpost_pl && ff_player_cc_row >= OB_RECRUIT_ROW0 && ff_player_cc_row < OB_RECRUIT_ROW0 + OB_RECRUIT_COLOURS", fn)
        self.assertIn("cc_colour.row[c] = ff_player_cc_row;", fn)
        self.assertLess(fn.index("if (pl->bot) {"), fn.index("pl->outpost_pl"))   # the bots' rule first, the player's next, the actors' after

    def test_every_seat_draws_the_players_own_body(self):
        """Her boot 2026-10-25: "Player turns into Master Chief when in the driver seat, turret, and probably passenger seat". Every vehicle (Warthog driver / gunner / passenger,
        Scorpion, Ghost, Banshee, turrets) draws its riders in this one seat loop, with no per-type branch: the player's rider takes the same body and swatch as on foot."""
        fn = body("static void sync_vehicle_placements(void) {")
        self.assertEqual(fn.count("placement_t *c = &placements[placement_count++];"), 1)   # one rider placement for every seat of every vehicle type
        self.assertIn("else { c->model = (uint16_t)player_drawn_body(); c->outpost_pl = (uint8_t)outpost_player_active(); }", fn)
        self.assertLess(fn.index("if (bot >= 0) { c->model"), fn.index("else { c->model = (uint16_t)player_drawn_body();"))
        self.assertNotIn("v->type ==", fn)   # no vehicle type is special-cased
        # the seat clips come from the Chief's graph, which every body row shares (ff_bodies_load: load_anims_graph(m, chief->tag, chief->graph->tag))
        self.assertIn("const anim_set_t *cset = &models[player_body].graph->set;", fn)
        self.assertIn("load_anims_graph(m, chief->tag, chief->graph->tag);", body("static void ff_bodies_load(FILE *pakf, const uint32_t *table, uint32_t mcount) {"))

    def test_the_campaign_setting_is_ignored_in_outpost(self):
        fn = body("static void alt_chief_prepare(void) {")
        self.assertIn("!(outpost_player_active() ? outpost_pl_body.alt_body : alt_chief_want && !alt_chief_block)", fn)   # chief2_menu_ram: a campaign load that failed with the Halo 2 Chief keeps the Halo 1 Chief until the next launch


if __name__ == "__main__":
    unittest.main()

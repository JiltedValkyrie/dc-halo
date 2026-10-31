"""OUTPOST earned armour, the player's third person body (Halo: DCE DEPARTURE, not OpenCE; docs/archive/outpost/OUTPOST.md 3.7): src/level.c level_set_outpost_player, ff_bodies_prepare / ff_bodies_load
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
        self.assertIn("void level_set_outpost_player(int active, unsigned shown_tier, int female, const char tag[4], int swatch);", header)
        fn = body("void level_set_outpost_player(")
        self.assertIn("outpost_pl_body = oa_body(shown_tier, female != 0, tag);", fn)
        self.assertIn("active && oa_takes_colour(&outpost_pl_body) && swatch >= 0 ? ob_player_row((unsigned)swatch) : (uint8_t)OB_NO_CC_ROW;", fn)

    def test_only_a_firefight_run_with_the_switch_changes_anything(self):
        self.assertIn("static inline int outpost_player_active(void) { return outpost_pl_on && firefight_mode; }", LEVEL)
        draw = body("static void firefight_player_body(void) {")
        self.assertIn("static inline int player_drawn_body(void) { return ff_player_model >= 0 && outpost_player_active() ? ff_player_model : player_body; }", LEVEL)
        self.assertIn("p->model = (uint16_t)player_drawn_body();", draw)
        self.assertIn("p->outpost_pl = (uint8_t)outpost_player_active();", draw)

    def test_the_bots_call_the_player_by_her_callsign(self):
        self.assertIn("static char outpost_pl_tag[5];", LEVEL)
        start = body("static void firefight_allies_start(void) {")
        self.assertIn("if (outpost_player_active() && outpost_pl_tag[0]) ffc_set_player(&ff.chat, outpost_pl_tag, outpost_pl_female);", start)
        self.assertIn("ff.chat.spartan = 1;", start)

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


class Grunt(unittest.TestCase):
    """A refused callsign (banned or reserved, LOSR included) is the pink Covenant grunt at its real size (Halo: DCE DEPARTURE; docs/archive/outpost/OUTPOST.md "GRUNT"): the decision is
    oa_body's (tests/outpost_armour_test.c); here the scale reaches every placement of the player body, and nothing writes the tag."""

    def test_scale_is_set_from_the_body(self):
        fn = body("void level_set_outpost_player(")
        self.assertIn("outpost_pl_scale = ob_body_scale(outpost_pl_body.body);", fn)
        self.assertLess(fn.index("outpost_pl_body = oa_body("), fn.index("outpost_pl_scale = ob_body_scale("))
        self.assertIn("static float outpost_pl_scale = 1.0f;", LEVEL)
        self.assertIn("static inline float player_drawn_scale(void) { return ff_player_model >= 0 && outpost_player_active() ? outpost_pl_scale : 1.0f; }", LEVEL)

    def test_the_tag_is_read_never_written(self):
        fn = body("void level_set_outpost_player(").split("{", 1)[1]   # past the signature (const char tag[4])
        self.assertNotIn("tag[", fn)
        self.assertNotIn("memcpy(tag", fn)
        self.assertNotIn("tag =", fn)
        self.assertIn('snprintf(outpost_pl_tag, sizeof(outpost_pl_tag), "%s", oc_label(real));', fn)   # the chat says LOSR; the saved callsign is untouched
        self.assertIn("oa_body(shown_tier, female != 0, tag)", fn)

    def test_every_player_body_placement_takes_the_scale(self):
        alive = body("static void firefight_player_body(void) {")
        self.assertIn("p->scale = player_drawn_scale();", alive)
        self.assertLess(alive.index("p->model = (uint16_t)player_drawn_body();"), alive.index("p->scale = player_drawn_scale();"))   # after the model line sets scale 1
        seat = body("static void sync_vehicle_placements(void) {")
        self.assertIn("if (bot < 0) c->scale = player_drawn_scale();", seat)
        self.assertLess(seat.index("else { c->model = (uint16_t)player_drawn_body();"), seat.index("if (bot < 0) c->scale = player_drawn_scale();"))   # a statement of its own, not inside the pinned else
        self.assertEqual(LEVEL.count("if(c->is_player) p->scale=player_drawn_scale();"), 1)   # the corpse, after the MAYHEM row scale of the actors
        self.assertLess(LEVEL.index("p->scale=ff.row_scale[c->actor_id];"), LEVEL.index("if(c->is_player) p->scale=player_drawn_scale();"))
        self.assertEqual(LEVEL.count("player_drawn_scale()"), 3)   # exactly the three placement sites (the definition is player_drawn_scale(void))


if __name__ == "__main__":
    unittest.main()

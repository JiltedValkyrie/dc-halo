"""No automatic vehicle / character / held-weapon cards (her ruling 2026-10-29 after c40 UPFAILS 'card vehicles wraith / ghost: VRAM below the card reserve').

Cards load only where she placed one in the map editor for a cutscene (a profile actor row with representation 'card' -> OP_REPRESENTATION -> cinematic_card_requested).
Gameplay, FIREFIGHT, OUTPOST and the viewer load none; the far tier of a ship is its far mesh. XFAR cross-quads (rocks, trees, plants) are another system and stay.
"""
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


def body(sig):
    i = LEVEL.index(sig)
    return LEVEL[i:LEVEL.index("\n}\n", i)]


class NoAutoCards(unittest.TestCase):
    def test_card_loader_takes_only_editor_requests(self):
        load = body("static void load_cards(void) {")
        self.assertIn("int ship = 0;", load)        # no automatic ship far card
        self.assertIn("int held = 0;", load)        # no held weapon card
        self.assertIn("int requested = model_card_requested(&models[i]);", load)

    def test_requested_is_an_editor_override_in_a_cutscene_only(self):
        self.assertIn("(m->cinematic_card_requested || (m->placement_card && cinema_mode))", LEVEL)
        self.assertIn("if (!cinema_mode) return 0;", body("static int placement_may_card("))

    def test_gameplay_vehicle_models_never_try_a_card(self):
        self.assertIn("m->card_tried = 1;", body("static void vehicle_models_load("))

    def test_ship_far_tier_is_the_far_mesh(self):
        models = body("static void draw_models(")
        self.assertIn("else if (ship && mode == IMPOSTOR_DRAW_NONE && !m->card_mem && verts_left > floor + 60)", models)

    def test_cutscene_held_weapons_are_meshes(self):
        self.assertIn("#define CINE_HELD_CARDS 1", LEVEL)   # her ruling 2026-10-30: x10 = b10, held guns are cards again in a baked scene (cine_held_card_test is cinema only)
        self.assertIn("if (!CINE_HELD_CARDS) return 0;", body("static int cine_held_card_test("))

    def test_impostors_are_deprecated_and_never_opened(self):
        # her ruling 2026-10-29: no impostors.pak / scripted_impostors.pak read in the load path, cutscene editor cards fall back to the mesh (NO_PAK degrade)
        self.assertIn("#define IMPOSTORS_DEPRECATED 1", LEVEL)
        # her ruling 2026-10-30: a baked scene's card rows read their atlases again (cutscene_cards.pak, the clip cards); gameplay never opens a card pak
        self.assertIn('FILE *f = IMPOSTORS_DEPRECATED && !cinema_mode ? NULL : fopen(map_file(IMPOSTORS_DEPRECATED ? "cutscene_cards.pak" : "impostors.pak"), "rb");', body("static void load_cards(void) {"))
        motion = body("static void load_motion_cards(void) {")
        self.assertLess(motion.index("if (IMPOSTORS_DEPRECATED && !cinema_mode) return;"), motion.index('fopen(map_file("campaign/scripted_impostors.pak")'))
        import re
        opens = re.findall(r'fopen\(map_file\([^;]*impostors\.pak"', LEVEL)
        self.assertEqual(len(opens), 2)   # the two guarded opens above are the only ones in the whole file

    def test_build_neither_bakes_nor_stages_impostors(self):
        bm = (Path(__file__).resolve().parents[1] / "tools/assets/build_map.py").read_text(encoding="utf-8")
        self.assertIn("IMPOSTORS_DEPRECATED = True", bm)
        # #315a (2026-11-12): the full bake runs the impostors step for the cutscene card rows only (--only-model), never the whole pak; --bake-impostors bakes all
        self.assertIn("card_only = IMPOSTORS_DEPRECATED and step in IMPOSTOR_STEPS and not rebake_impostors", bm)
        self.assertIn("card_only = IMPOSTORS_DEPRECATED and step in IMPOSTOR_STEPS and not bake_impostors", bm)   # a10's own steps (run_a10_step)
        self.assertNotIn('"impostors.pak", ', bm)   # never staged
        self.assertIn('"scripted_impostors.pak"', bm)   # the scenes' clip cards are staged again (her ruling 2026-10-30)

    def test_cross_quads_stay(self):
        self.assertIn("static void xfar_load_cross_quads(void) {", LEVEL)
        self.assertIn("xfar_load_cross_quads();", LEVEL)


if __name__ == "__main__":
    unittest.main()

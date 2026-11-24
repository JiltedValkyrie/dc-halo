"""#331 (her b7: the pickup works; the held skull is very tiny, sits a little high, and she could switch to weapons nobody sees): source pins of the three changes. The look numbers are
Gouache's to judge on the test image; the switch rule is the gate: while a skull is held the weapon switch does nothing (SKULL_NO_FIRE: campaign, on foot)."""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8")


class HeldSkull(unittest.TestCase):
    def test_the_weapon_switch_waits_while_a_skull_is_held(self):
        line = next(l for l in LEVEL.splitlines() if "co.pressed>>ACT_SWITCH_WEAPON" in l and "weapon_switch(&weapon)" in l)
        self.assertIn("!SKULL_NO_FIRE()", line)
        self.assertLess(line.index("!SKULL_NO_FIRE()"), line.index("weapon_switch(&weapon)"))   # before the switch runs, so it never cycles
        self.assertIn("#define SKULL_NO_FIRE() (skull_held && skull_world_ok() && skull_art_model >= 0 && player_vehicle < 0)", LEVEL)

    def test_the_campaign_skull_throws_grenades_the_oddball_ball_does_not(self):
        line = next(l for l in LEVEL.splitlines() if "co.pressed>>ACT_GRENADE" in l and "player_throw_begin()" in l)
        self.assertNotIn("SKULL_NO_FIRE()", line)         # her design 2026-11-14 (Lead ruling): DEPARTURE over weapons\ball\ball weapon flags 216 (prevents grenade throwing, items/weapon_definitions.h:34)
        self.assertLess(line.index("!MP_CARRYING()"), line.index("player_throw_begin()"))   # the Oddball ball in a match keeps OpenCE's block

    def test_the_skull_is_bigger_and_sits_lower_in_the_hands(self):
        span = float(re.search(r"#define SKULL_HAND_SPAN ([0-9.]+)f", LEVEL).group(1))
        drop = float(re.search(r"#define SKULL_HAND_DROP ([0-9.]+)f", LEVEL).group(1))
        self.assertGreater(span, 140.0)         # #396: 2.3x of the 140 px of Gouache's 2026-11-14 size (her b2: 'still really small')
        self.assertLessEqual(span, 322.0)       # Gouache KEEP 2026-11-15 at 322 px: the face seen is about 234 x 256 px, not the 40 % of the very first cut
        x = float(re.search(r"#define SKULL_HAND_X ([0-9.]+)f", LEVEL).group(1))
        y = -float(re.search(r"#define SKULL_HAND_Y \(-([0-9.]+)f\)", LEVEL).group(1))
        wide, tall = span * 0.0592 / 0.0819, span * 0.0647 / 0.0819   # the model's face seen from the player: width y, height z, of its longest extent x (the depth) the span measures
        self.assertLessEqual(x + wide / 2, 320.0)       # the screen spot stays on a 640 x 480 screen: right edge
        self.assertGreaterEqual(y - tall / 2, -240.0)   # bottom edge
        self.assertTrue(x - wide / 2 > 32.0 or y + tall / 2 < -32.0)   # the face keeps clear of the screen centre (no reticle while held: seat_no_crosshair)
        self.assertTrue(0.0 < drop <= 0.3)
        at = LEVEL[LEVEL.index("static void skull_hand_at("):]
        at = at[:at.index("\n}\n")]
        self.assertIn("SKULL_HAND_DROP * SKULL_HAND_SPAN * k", at)   # the posed grip only: the screen spot (no arms) keeps its place
        place = LEVEL[LEVEL.index("static void skull_hand_place("):]
        self.assertNotIn("SKULL_HAND_DROP", place[:place.index("\n}\n")])


def body(name):
    at = LEVEL[LEVEL.index(name):]
    return at[:at.index("\n}\n")]


class BallArms(unittest.TestCase):   # #331 runtime: the oddball arm set Junior baked (04cd92ea, tools/assets/skull_model.py)
    def test_the_keys_are_the_bake_s(self):
        import sys
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "assets"))
        import skull_model
        self.assertIn("#define BALL_GUN_KEY 0x%08Xu" % skull_model.BALL_GUN_KEY, LEVEL)
        self.assertIn("#define BALL_ARMS_KEY 0x%08Xu" % skull_model.BALL_ARMS_KEY, LEVEL)

    def test_the_pair_loads_after_the_hands_and_shares_the_meshes(self):
        load = body("static void skull_ball_load(void) {")
        self.assertIn("skull_ball_copy(skull, BALL_GUN_KEY | skull_art_tag)", load)
        self.assertIn("skull_ball_copy(hands, BALL_ARMS_KEY | skull_art_tag)", load)
        self.assertIn("if (g && !h) model_slot_failed(g);", load)   # both or neither
        copy = body("static model_t *skull_ball_copy(")
        self.assertIn("c->shared_mesh = 1;", copy)
        self.assertIn("c->proxy_row = NULL;", copy)   # free_model frees proxy_row even on a shared copy
        vm = LEVEL.index("load_viewmodel(pakf, table, mcount);   /* a resident")
        self.assertLess(vm, LEVEL.index("skull_ball_load();", vm))
        self.assertIn("(skull_art_wanted() ? 2u : 0u)", LEVEL)   # two slots only where a skull can be held
        self.assertIn("keep_mark_ptr(ball_gun); keep_mark_ptr(ball_hands);", LEVEL)
        self.assertIn("ball_gun = ball_hands = NULL;", body("static void unload_models(void) {"))

    def test_viewmodel_init_takes_the_pair_only_while_a_skull_is_held(self):
        self.assertIn("static inline int skull_ball_view(void) { return skull_held && skull_world_ok() && skull_art_model >= 0 && ball_gun && ball_hands; }", LEVEL)
        init = body("static void viewmodel_init(void) {")
        self.assertIn("viewmodel = fp_ball ? ball_gun : gun_models[weapon.kind]; armsmodel = fp_ball ? ball_hands : hand_models[weapon.kind];", init)
        self.assertIn("fp_message(&fp, FP_MSG_READY);", init)
        upd = body("static void viewmodel_update(float dt, int ev, int mag_before, int drew) {")
        self.assertLess(upd.index("if (skull_ball_view() != fp_ball) viewmodel_init();"), upd.index("if (fp_ready && fp_ball)"))   # a drop / revert gives the gun back with its ready clip
        ball = upd[upd.index("if (fp_ready && fp_ball)"):upd.index("return;", upd.index("if (fp_ready && fp_ball)"))]
        for msg in ("FP_MSG_FIRE", "FP_MSG_RELOAD", "FP_MSG_OVERHEATING", "sfx_play"):
            self.assertNotIn(msg, ball)   # the ball fires, reloads and overheats nothing
        self.assertIn("fp_update(&fp, dt,", ball)

    def test_the_skull_rides_frame_skull(self):   # ball_gun has one node and no marker: skull_hand_grip falls to its root, the graph's `frame skull`
        grip = body("static int skull_hand_grip(float local[3]) {")
        self.assertIn("else if (viewmodel->rig->map[0] < ANIM_MAX_NODES) at = &fp_world[viewmodel->rig->map[0]];", grip)


if __name__ == "__main__":
    unittest.main()

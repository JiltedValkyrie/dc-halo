"""#214 (Lead GO 2026-11-09): the Oddball ball in the carrier's hand (first person + bot / remote hand marker), and the held campaign skull's model on every BSP of its map. Source pins, not gameplay proof."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


def body(head):
    fn = LEVEL[LEVEL.index(head):]
    return fn[:fn.index("\n}")]


class OddballBallHand(unittest.TestCase):
    def test_first_person_hand_takes_the_ball_in_mp_only(self):
        block = LEVEL[LEVEL.index("#define SKULL_HAND_MODEL() (skull_held"):]
        self.assertIn("|| mp_level_ball_hand() >= 0; }", LEVEL)
        self.assertIn("#define SKULL_HAND_MODEL() skull_art_model", block)   # the campaign ELF: the skull model as before
        self.assertIn("&models[SKULL_HAND_MODEL()]", LEVEL)

    def test_ball_hand_needs_the_bound_model_and_a_normal_ball(self):
        self.assertIn("r->art_bound && r->art_model[1] >= 0 && mp_level_carrying_ball()", body("static int mp_level_ball_hand(void) {"))
        act = body("static int mp_level_actor_ball(int slot) {")
        self.assertIn("MP_BALL_NORMAL", act)
        self.assertIn("mp_level_bot_slot(p) == slot", act)

    def test_hud_hides_ammo_and_grenades_with_the_ball(self):
        self.assertIn("if (mp_level_ball_hand() >= 0) { f.weapon_kind = -1; f.grenade_hidden = 1; }", LEVEL)

    def test_bot_hand_holds_the_ball_and_no_double_draw(self):
        self.assertIn("if (ball >= 0) { w = ball; mp_ball_hand_seen = 1; }", LEVEL)
        self.assertIn("if (ball >= 0) return;   /* the ball fires nothing: no muzzle */", LEVEL)
        self.assertTrue(re.search(r"in_hand && o->owner\[i\] != MP_NONE\)\) continue;", LEVEL))

    def test_mp_code_stays_out_of_the_campaign_elf(self):
        for needle in ("const int ball = mp_mode ? mp_level_actor_ball(pl->actor) : -1;", "if (mp_level_ball_hand() >= 0) { f.weapon_kind"):
            at = LEVEL.index(needle)
            self.assertEqual(LEVEL.rfind("#if DCE_MULTIPLAYER", 0, at), LEVEL.rfind("#if", 0, at), needle)

    def test_carried_skull_keeps_its_model_on_another_bsp(self):
        self.assertIn("|| (skull_held && (int)skull_carry_map == (int)map_current())", body("static int skull_art_wanted(void) {"))


if __name__ == "__main__":
    unittest.main()

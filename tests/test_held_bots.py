"""Held weapons piece a: the OUTPOST / FIREFIGHT bots (the Chief's rig, placement_t.bot) hold their weapon at the class hand marker like every other armed body
(OpenCE units.c:7639 unit_ready_desired_weapon -> objects.c:3969 object_attach_to_marker), and the muzzle of it starts their shots. Source pins: a boot cannot run on the host."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


def function(name):
    m = re.search(r"^static [^\n]*\b" + name + r"\([^\n]*\) \{.*?^\}", LEVEL, re.M | re.S)
    assert m, name
    return m.group()


class BotHeldWeapon(unittest.TestCase):
    def test_a_live_unseated_bot_of_this_row_holds_its_weapon(self):
        body = function("capture_bot_held")
        self.assertIn("firefight_mode", body)
        self.assertIn("b->state != FFA_ALIVE", body)             # downed / dead: nothing in the hand
        self.assertIn("a->id != FF_BOT_ROW0 + (unsigned)pl->bot - 1u", body)   # still this bot's logic row
        self.assertIn("GP_AI_SEATED", body)                      # a seated bot is drawn by sync_vehicle_placements
        self.assertIn("a->weapon >= WPN_TYPES", body)            # unarmed: nothing
        self.assertIn('model_hand_lazy(m, "right hand")', body)  # the class hand marker, as the marines'
        self.assertIn("held_models[a->weapon]", body)
        self.assertIn("anim_mat_mul(&skin[m->hand_node], &m->hand_local, &local)", body)   # place * skin[hand] * bind[hand] * marker
        self.assertIn("gameplay_set_actor_muzzle(&gameplay, b->actor, muzzle, a->weapon)", body)

    def test_lazy_hand_looks_up_once_and_says_when_missing(self):
        body = function("model_hand_lazy")
        self.assertIn("!m->hand_tried", body)
        self.assertIn("model_marker(m, name, 0, &node, &marker)", body)
        self.assertIn("Hand marker %s missing", body)

    def test_both_draw_paths_capture_the_bot(self):
        self.assertEqual(len(re.findall(r"capture_bot_held\(&models\[pl->model\], pl, ", LEVEL)), 2)   # the card path (bind pose) and the posed mesh path
        self.assertIn("capture_bot_held(&models[pl->model], pl, posed ? skin : NULL)", LEVEL)

    def test_actor_path_is_not_changed_and_counts_for_the_console_row(self):
        body = function("capture_held")
        self.assertIn("held_armed++", body)
        self.assertIn("held_no_hand++", body)
        self.assertIn("held_no_model++", body)
        self.assertIn("held_diag_frame();", LEVEL)               # once per frame, before the list is emptied
        self.assertIn("HELD armed bodies drawn", function("held_diag_frame"))


if __name__ == "__main__":
    unittest.main()

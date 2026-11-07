"""Held weapons piece a: the OUTPOST / FIREFIGHT bots (the Chief's rig, placement_t.bot) hold their weapon at the class hand marker like every other armed body
(OpenCE units.c:7675 unit_ready_desired_weapon -> objects.c:4126 object_attach_to_marker), and the muzzle of it starts their shots. Source pins: a boot cannot run on the host."""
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
        self.assertIn("held_muzzle_capture(&models[w], &world, skin != NULL, b->actor, a->weapon)", body)

    def test_lazy_hand_looks_up_once_and_says_when_missing(self):
        body = function("model_hand_lazy")
        self.assertIn("!m->hand_tried", body)
        self.assertIn("model_marker(m, name, 0, &node, &marker)", body)
        self.assertIn("Hand marker %s missing", body)

    def test_a_body_without_the_marker_borrows_the_chief_rig_hand(self):
        # her boot 2026-10-26 ("if there is no socket for the weapon, make one in the hand"): Dreamcast port fallback, the cyborg's own marker on a body of the same rig, no invented offset
        body = function("model_hand_lazy")
        self.assertIn("models[player_body].nodes == m->nodes && !memcmp(models[player_body].data + models[player_body].off[0], m->data + m->off[0], (size_t)m->nodes * 44u)", body)   # the same rig: node table bytes, not only the count
        self.assertIn("model_marker(&models[player_body], name, 0, &node, &marker)", body)
        self.assertIn("Halo: DCE DEPARTURE / Dreamcast port fallback", body)
        self.assertIn("outpost_bodies.py", body)
        self.assertIn("&models[player_body] != m", body)
        self.assertIn("units.c:7675", body)
        self.assertIn("the Chief rig's marker is used", body)

    def test_the_third_person_player_holds_his_weapon(self):
        # the OUTPOST / FIREFIGHT player's body on foot (firefight_player_body) holds weapon.kind as the bots and the seat do
        body = function("capture_player_held")
        self.assertIn('model_hand_lazy(m, "right hand")', body)
        self.assertIn("held_models[weapon.kind]", body)
        self.assertIn("anim_mat_mul(&skin[m->hand_node], &m->hand_local, &local)", body)
        tp = function("firefight_player_body")
        self.assertIn("player_foot_placement = -1;", tp.splitlines()[1])   # reset before any early return
        self.assertIn("if (!gameplay.player.dead) player_foot_placement = (int)(placement_count - 1);", tp)
        self.assertEqual(LEVEL.count("placement_count = 0; player_foot_placement = -1;"), 3)   # no stale index after a BSP load
        self.assertIn("capture_player_held(&models[pl->model], pl, posed ? skin : NULL, 0);", LEVEL)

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

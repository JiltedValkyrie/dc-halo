"""FIREFIGHT's Chief bots and the third person Chief take the aiming screen (src/level.c pose_aim_placement, firefight_bot_bodies, firefight_player_body; Halo: DCE DEPARTURE for the mode,
the overlay is OpenCE's units.c :11481-11556). Piece 3b of her second playtest's item 2. Their lean graph gets the aim clips from ffbody.bin (03_aim1_data); without them (an older
ffbody.bin) aim_layer finds no clip and the pose is the plain one."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


def body(signature):
    start = LEVEL.index(signature)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class Wiring(unittest.TestCase):
    def test_the_placement_carries_the_aim_and_the_draw_uses_it(self):
        self.assertIn("animator_t anim; uint8_t aim_on, aim_moving; uint16_t emotion1; int16_t aim_idle; uint8_t no_dynlight, perm_seed; float aim[3], aim_yaw; uint8_t outpost_pl, ff_terminal, portal_door, card_far; } placement_t;", LEVEL)
        fn = body("static void pose_aim_placement(")
        self.assertIn("pose_layers_t l = { pl->anim.anim, pl->anim.t, -1, 0, -1, 0, -1, 0.0f, 1.0f, .aim_on = 0 };", fn)
        self.assertIn("aim_layer(m, pl->aim_idle, pl->aim_moving, pl->aim_yaw, pl->aim, &l);", fn)
        self.assertIn("else if (posed && pl->aim_on && !cinema_mode)\n            PROFILE_JOB(FP_ANIMATION, pose_aim_placement(m, pl, skin));", LEVEL)
        self.assertLess(LEVEL.index("pose_aim_placement(m, pl, skin));"), LEVEL.index("pose_placement_b(m, &pl->anim, pl->cinema_anim, pl->mouth_aperture, pl->emotion1, cine_blend_of(pl), skin));", LEVEL.index("pose_aim_placement(m, pl, skin));")))   # before the plain pose

    def test_the_bots_aim_at_their_target_in_their_weapon_class(self):
        fn = body("static void firefight_bot_bodies(void) {")
        self.assertIn("actor_aim_vector(a, aim_vec);", fn)
        self.assertIn("((a->dcrouch & GP_DCROUCH_DOWN) || b->crouched) && m->stance_crouch[k] >= 0 ? m->stance_crouch[k] : idle;", fn)
        self.assertIn("if (aim_idle >= 0) { p->aim_on = 1;", fn)
        # a downed or dead bot is posed by its fall clip alone: aim_idle stays -1 on that branch
        down = fn[fn.index("if (down) {"):fn.index("} else {", fn.index("if (down) {"))]
        self.assertNotIn("aim_idle =", down)

    def test_the_third_person_chief_aims_with_the_camera_unless_an_action_runs(self):
        fn = body("static void firefight_player_body(void) {")
        self.assertIn("int aim_ok = 1;", fn)
        self.assertIn("looping = 0; t_fixed = (float)el; aim_ok = 0; }", fn)
        self.assertIn("if (aim_ok && seat && seat->idle >= 0) {", fn)
        self.assertIn("memcpy(p->aim, aim_fwd, sizeof(p->aim));", fn)
        self.assertIn("p->aim_moving = fftp_move_slot_dz(ff_tp_stick[0], ff_tp_stick[1], FFTP_STICK_DEAD) != -2;", fn)


if __name__ == "__main__":
    unittest.main()

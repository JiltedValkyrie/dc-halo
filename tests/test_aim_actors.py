import re
"""FIREFIGHT enemy actors take the aiming screen (src/level.c actor_aim_layer, pose_actor; Halo: DCE DEPARTURE for the mode, the overlay is OpenCE's units.c :11481-11556).
Piece 3a of her second playtest's item 2 (everyone fires from the hip): the enemies, whose graphs already carry the aim-still / aim-move clips."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


def body(signature):
    start = LEVEL.index(signature)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class Wiring(unittest.TestCase):
    def test_pose_actor_takes_the_actor_and_both_call_sites_pass_it(self):
        self.assertIn("static void pose_actor(const model_t *m, const gameplay_animator_t *an, const actor_fire_t *fire, const gameplay_actor_t *actor, anim_mat_t skin[]) {", LEVEL)
        self.assertEqual(len(re.findall(r"\bpose_actor\(", LEVEL)), 3)   # the definition and the two call sites (the hit test pose and the drawn pose must be the same pose)
        self.assertIn("NULL, a, skin);", body("static int body_test_slot(void *user, int slot, unsigned body, const float origin[3], const float dir[3], float length) {"))
        self.assertIn("&gameplay.actors[pl->actor], skin));", LEVEL)

    def test_the_layer_is_firefight_only_and_skips_the_dead_and_the_seated(self):
        fn = body("static void actor_aim_layer(")
        self.assertIn("if (!firefight_mode || !a || a->state == GP_DEAD || (a->ai_flags & GP_AI_SEATED) || !m->graph || !m->graph->aim_blob) return;", fn)
        self.assertIn("aim_layer(m, idle, a->state == GP_MOVE || a->moving, a->yaw, aim, l);", fn)
        self.assertIn("m->stance_crouch[k]", fn)    # the crouch idle while it crouches (J2a defensive crouch)
        self.assertLess(body("static void pose_actor(").index("actor_aim_layer(m, actor, &l);"), body("static void pose_actor(").index("pose_layers(m, &l, skin);"))

    def test_the_aim_vector_is_the_target_or_the_facing(self):
        fn = body("static void actor_aim_vector(")
        self.assertIn("a->target == -1", fn)
        self.assertIn("gameplay.player_pos", fn)
        self.assertIn("shz_sincosf(a->yaw)", fn)   # no target: straight ahead (SH4ZAM)


if __name__ == "__main__":
    unittest.main()

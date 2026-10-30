"""Bodies fade out at the object reach instead of popping at MODEL_FAR (her b10 boot report 2026-10-29: corpses still pop out beyond a threshold).

Text pins of src/level.c object_reach_rule: a corpse_pool placement (corpse set, no actor row) takes the reach rule with a fade, not the last-return hard cull.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


def body(name):
    i = LEVEL.index(name)
    j = LEVEL.index("\n}\n", i)
    return LEVEL[i:j]


class CorpseReachTests(unittest.TestCase):
    def test_body_fades_by_its_death_timer_only(self):
        # her ruling 2026-10-30: a body is drawn out to the far plane and fades only on corpse_fade_alpha, never by distance
        rule = body("static float object_reach_rule(")
        pin = "if (pl->corpse && pl->actor < 0) return far_gameplay;"
        self.assertIn(pin, rule)
        self.assertNotIn("if (pl->corpse && pl->actor < 0) { *fades = 1;", rule)
        # before the vehicle-rider / actor / prop branches that would otherwise fall to the MODEL_FAR hard cull
        self.assertLess(rule.index(pin), rule.index("if (pl->actor >= 0) {"))
        self.assertLess(rule.index(pin), rule.index("if (far_scenery(pl)) {"))

    def test_fading_reach_is_drawn_in_the_translucent_pass(self):
        # a body inside its reach fade is drawn whole on the translucent list (reach_fades), like a prop
        self.assertRegex(LEVEL, r"translucent \? m->has_translucent \|\| m->has_env \|\| reach_fades")


class CorpseNoDistanceVeil(unittest.TestCase):
    def test_veil_never_fades_a_body_by_distance(self):
        # her ruling 2026-10-30: a body's alpha is corpse_fade_alpha alone
        i = LEVEL.index("static void actor_veil_frame(float dt) {")
        fn = LEVEL[i:LEVEL.index(chr(10) + "}" + chr(10), i)]
        loop = fn[fn.index("for (int c = 0; c < CORPSE_MAX; c++) {"):]
        self.assertIn("veil[s].alpha = 1.0f;", loop)
        self.assertNotIn("d2 <= reach2", loop)
        j = LEVEL.index("static void actor_veil_body(")
        body_fn = LEVEL[j:LEVEL.index(chr(10) + "}" + chr(10), j)]
        self.assertNotIn("veil[i].alpha", body_fn)   # a new body does not inherit its hidden enemy's alpha

    def test_pool_has_spare_slots_so_a_burst_fades(self):
        h = (ROOT / "src/corpse.h").read_text(encoding="utf-8")
        self.assertIn("#define CORPSE_MAX 20 ", h)
        self.assertIn("#define AMOVE_CORPSES 20", (ROOT / "src/actor_mover.h").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()

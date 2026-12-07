"""Held weapons piece b: an armed actor's shot starts at the weapon's `primary trigger` marker (OpenCE items/weapons.c:2452 trigger_create_projectiles),
composed on the hand matrix (src/held_muzzle.h), used by gameplay.c actor fire while fresh and near the body. Seated actors and vehicles keep their own paths."""
import importlib.util
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location("held_weapons_helpers", ROOT / "tests/test_held_weapons.py")
_helpers = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_helpers)
compile_run = _helpers.compile_run

C = r"""
#include <stdio.h>
#include "held_muzzle.h"
static void rot_z(anim_mat_t *m, float yaw, float x, float y, float z) {
    float c = cosf(yaw), s = sinf(yaw);
    float e[12] = { c, s, 0, -s, c, 0, 0, 0, 1, x, y, z };   /* column major: forward, left, up, position */
    memcpy(m->elem, e, sizeof(e));
}
int main(void) {
    anim_mat_t hand, trig;
    float p[3];
    /* the weapon's world matrix: a hand at (10, 20, 1) facing +y (yaw 90 degrees); the trigger marker 0.5 forward of the weapon origin, 0.1 up */
    rot_z(&hand, 1.57079632679f, 10.0f, 20.0f, 1.0f);
    rot_z(&trig, 0.0f, 0.5f, 0.0f, 0.1f);
    held_muzzle_world(&hand, &trig, p);
    printf("%.3f %.3f %.3f\n", p[0], p[1], p[2]);   /* the barrel tip: 0.5 along the weapon's forward (+y), 0.1 up */
    float eye[3] = { 10.0f, 20.0f, 1.2f }, near_m[3] = { 10.0f, 20.5f, 1.1f }, far_m[3] = { 10.0f, 23.0f, 1.1f };
    printf("%d %d %d %d %d %d %d\n",
           held_muzzle_usable(100, 98, 3, 3, near_m, eye),    /* fresh, same weapon, near: used */
           held_muzzle_usable(100, 0, 3, 3, near_m, eye),     /* never captured */
           held_muzzle_usable(100, 90, 3, 3, near_m, eye),    /* older than HELD_MUZZLE_MAX_AGE ticks (the body is not drawn) */
           held_muzzle_usable(100, 98, 2, 3, near_m, eye),    /* captured for another weapon (a swap since) */
           held_muzzle_usable(100, 98, 3, 3, far_m, eye),     /* 3 wu from the old fire point: a bad pose */
           held_muzzle_usable(100, 100, 3, 3, near_m, eye),   /* this very tick */
           held_muzzle_usable(100, 101, 3, 3, near_m, eye));  /* stamp from the future (tick counter reset) */
    float feet[3] = { 0, 0, 0 }, aim[3] = { 10.0f, 0, 0.48f };
    held_ready_point(feet, 0.6f, aim, 0.0f, p);
    printf("%.3f %.3f %.3f\n", p[0], p[1], p[2]);   /* the fallback: 0.8 of the height, 0.3 ahead along the aim, not the hip */
    return 0;
}
"""


class MuzzleMath(unittest.TestCase):
    def test_marker_is_composed_on_the_hand_matrix_and_the_freshness_gate(self):
        out = compile_run(C, extra_sources=("anim.c",)).split("\n")
        self.assertEqual(out[0], "10.000 20.500 1.100")
        self.assertEqual(out[1], "1 0 0 0 0 1 0")
        self.assertEqual(out[2], "0.300 0.000 0.480")


class Wiring(unittest.TestCase):
    """Source pins: what a boot would show cannot be run on the host."""

    def test_actor_fire_starts_at_the_muzzle_unless_seated(self):
        src = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        i = src.index("if (ai_fire_step(&a->fire")
        block = src[i:i + 1800]   # #518 added the stale-muzzle refresh
        self.assertIn("!seated &&", block)   # a seat keeps its own hand (9c P2)
        self.assertIn("held_muzzle_usable(g->tick", block)
        self.assertIn("held_ready_point(a->pos, actor_height_now(a), aim, a->yaw, muzzle)", block)   # no marker: past the hands, never the hip (2026-10-27)
        self.assertIn("actor_shoot(g, a, slot, muzzle, aim, t, world)", block)
        self.assertIn("fire_line_t line = { g, slot, { from[0], from[1], from[2] } };", src)   # the sight ray stays at the eye

    def test_capture_held_hands_the_muzzle_to_gameplay(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        m = re.search(r"^static void capture_held\(.*?^\}", level, re.M | re.S)
        self.assertIsNotNone(m)
        self.assertIn("held_muzzle_capture(&models[w], &world, skin != NULL, pl->actor, a->weapon)", m.group())
        cap = re.search(r"^static void held_muzzle_capture\(.*?^\}", level, re.M | re.S).group()
        self.assertIn("if (ally && !posed) return;", cap)   # a bind-pose hand (a card: arms down) never gives the muzzle
        self.assertIn("held_muzzle_world(weapon_world, trigger, muzzle)", cap)
        marker = re.search(r"^static const anim_mat_t \*weapon_muzzle_local\(.*?^\}", level, re.M | re.S).group()
        self.assertIn('"primary trigger"', marker)   # OpenCE weapons.c:2452 trigger_marker_names[0]
        seat = re.search(r"^static void capture_player_held\(.*?^\}", level, re.M | re.S).group()   # renamed 2026-10-26: the seat and the third person player on foot
        self.assertIn("if (skin && !seated)", seat)   # third person on foot only: the seated Chief and the vehicle paths are unchanged

    def test_muzzle_is_transient_not_saved(self):
        header = (ROOT / "src/gameplay.h").read_text(encoding="utf-8")
        self.assertIn("actor_muzzle[GP_MAX_ACTORS][3]", header)
        gp = (ROOT / "src/gameplay.c").read_text(encoding="utf-8")
        self.assertIn("_Static_assert(sizeof(gameplay_actor_t) == 424", gp)   # the actor record did not grow


if __name__ == "__main__":
    unittest.main()

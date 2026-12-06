"""OUTPOST FIREFIGHT: every object fades in (and out) at the far edge of its reach, the reach is further than the arena is wide, and the world's draw distance is fixed at 30%
(src/level.c object_reach_rule, video_apply_options; Halo: DCE DEPARTURE, OpenCE has no object draw distance and fades nothing but shadows: level.c "OBJECT DISTANCE" comment).
Her second playtest, items 11 and 22: "object distance should be further and fade in, not draw distance. Draw distance should be 30% cap regardless" and "fade objects in instead of popping
them (props, enemies, vehicles)". The fade is the existing one: REACH_FADE 15% of the reach on the translucent list (reach_fade), so no new pass and no new vertices; PERF_PLAN.md Phase 5
(culling) and its object vertex budget (OBJECT_VERTEX_BUDGET, the placement order by distance drops the far ones first) stand."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8").replace("\r\n", "\n")


def body(signature):
    start = LEVEL.index(signature)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class Reach(unittest.TestCase):
    def test_the_reach_is_further_than_an_arena_is_wide(self):
        reach = float(re.search(r"#define FF_OBJECT_REACH ([0-9.]+)f", LEVEL).group(1))
        self.assertEqual(reach, 40.0)   # an arena is 28-36 wu across (the comment above the define)
        self.assertGreaterEqual(reach, 36.0)
        self.assertIn("#define FF_DRAW_SCALE 0.30f", LEVEL)

    def test_the_draw_distance_is_fixed_at_30_percent_in_firefight_only(self):
        apply = body("static void video_apply_options(const video_t *video) {")
        cap = "if (firefight_mode && video_draw_scale[scenery_option] > FF_DRAW_SCALE) scenery_option = 0;"
        self.assertIn(cap, apply)
        self.assertLess(apply.index(cap), apply.index("draw_scale = video_draw_scale[scenery_option];"))
        self.assertLess(apply.index("draw_scale = video_draw_scale[scenery_option];"), apply.index("far_gameplay = map_far * draw_scale;"))
        # the floor that keeps the fade's share inside the far plane stays after it
        self.assertLess(apply.index("far_gameplay = map_far * draw_scale;"), apply.index("if (far_gameplay < FF_OBJECT_REACH * (1.0f + REACH_FADE))"))

    def test_everything_in_the_arena_fades(self):
        rule = body("static float object_reach_rule(const model_t *m, const placement_t *pl, int *fades) {")
        self.assertIn("if (firefight_mode && pl->bot) { *fades = 1; return object_reach(); }", rule)                       # a Chief bot
        self.assertIn("(!firefight_mode && (actor_shooter(pl->actor) || faction_hostile_to_player(gameplay.actors[pl->actor].faction)))", rule)   # an enemy: the campaign keeps its exemption
        self.assertIn("firefight_mode ? vehicle_player_aboard(pl->vehicle - 1) : vehicle_reach_exempt(pl->vehicle - 1)", rule)    # a vehicle, a shooting one too
        self.assertIn("firefight_mode ? vehicle_player_aboard(veh - 1) : vehicle_reach_exempt(veh - 1)", rule)                     # its crew
        self.assertIn("if (pl->seated) return far_gameplay;", rule)                                                                # the Chief in his seat stays whole
        aboard = body("static int vehicle_player_aboard(int slot) {")
        self.assertIn("slot == player_vehicle || v->driver == 0 || v->gunner == 0", aboard)
        self.assertIn("v->rider[s] == 1", aboard)
        # the campaign rule is unchanged: the shooters stay exempt through vehicle_reach_exempt
        exempt = body("static int vehicle_reach_exempt(int slot) {")
        self.assertIn("vehicle_player_aboard(slot)", exempt)
        self.assertIn("actor_shooter(v->driver - 1)", exempt)

    def test_the_fade_is_the_existing_ramp(self):
        self.assertIn("#define REACH_FADE 0.15f", LEVEL)
        self.assertIn("fade = handoff ? handoff_fade(object_reach_wu, dist2) : reach_fade(object_reach_wu, dist2);", LEVEL)


class ReviewFixes(unittest.TestCase):
    """The review of the QUARANTINE and pop-in patches (2026-10-27)."""

    def test_heavy_cap_never_makes_a_special(self):
        self.assertIn("while (ri > 0 && (ff_ros.heavy[ri] || (ff_mix_ready && ri < ff_mix_n && ffm_is_special(ff_mix_e[ri].kind)))) ri--;", LEVEL)

    def test_a_pl_cull_reach_is_not_capped_at_model_far(self):   # 2026-10-28: the editor's Visible up to may pass 15 wu (the a30 bridge)
        self.assertIn("return (float)pl->cull * CULL_UNIT;", LEVEL)
        self.assertNotIn("shz_fminf((float)pl->cull * CULL_UNIT, MODEL_FAR)", LEVEL)

    def test_no_stale_dropped_flag(self):
        self.assertIn("enum { KEPT_DROPPED = 1, KEPT_LOW = 2, KEPT_SEEN = 4, KEPT_DOOR = 8 };", LEVEL)   # KEPT_DOOR: the far blast door hysteresis (door_far_model)
        self.assertIn("placement_kept[i] = (uint8_t)(placement_kept[i] & KEPT_SEEN ? placement_kept[i] & ~KEPT_SEEN : 0);", LEVEL)   # not reached last frame: cleared
        # each opaque pass rewrites KEPT_DROPPED from this frame's choice; only KEPT_DOOR is carried over
        self.assertIn("*kept = (uint8_t)(KEPT_SEEN | (*kept & KEPT_DOOR) | (mode == IMPOSTOR_DRAW_NONE && choice.list_full ? KEPT_DROPPED : 0)", LEVEL)


if __name__ == "__main__":
    unittest.main()

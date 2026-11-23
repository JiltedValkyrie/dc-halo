"""AI dive and evade (FEATURE_GAPS F-PARITY-EVADE; OpenCE ai/actions.c:3495 actor_action_try_to_dive, units/units.c:8558-8594, :8678): the logic is host tested where it
lives (tests/gameplay_test.c ai_dive, tests/anim_test.c synthetic_dive, tools test_anim_damage for the bake); level.c needs the KOS and the models, so its wiring is pinned
here as source: the clip names agree across the bake, the enum and the lookup, and the level gives gameplay.c the ops, the event, the unit state and the pose."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
from tests import invader_defs   # the invader schema: skipped, named, when the definitions are absent (no KeyError)
INVADER = invader_defs.present()
if INVADER:
    import convert_anims as ca   # noqa: E402
else:
    ca = None

LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8").replace("\r\n", "\n")
ANIM_C = (ROOT / "src" / "anim.c").read_text(encoding="utf-8").replace("\r\n", "\n")
GAMEPLAY_H = (ROOT / "src" / "gameplay.h").read_text(encoding="utf-8").replace("\r\n", "\n")


def function(source, signature):
    start = source.index(signature)
    return source[start:source.index("\n}\n", start)]


@unittest.skipUnless(INVADER, invader_defs.REASON)
class Dive(unittest.TestCase):
    def test_kinds_names_and_bake_slots_agree(self):
        enum = re.search(r"enum \{ (GP_DIVE_FRONT.*?) \};", GAMEPLAY_H, re.S).group(1)
        kinds = [k.strip() for k in enum.split(",")]
        self.assertEqual(kinds, ["GP_DIVE_FRONT", "GP_DIVE_BACK", "GP_DIVE_LEFT", "GP_DIVE_RIGHT", "GP_DIVE_EVADE_LEFT", "GP_DIVE_EVADE_RIGHT", "GP_DIVE_KINDS"])
        names = re.search(r"names\[\] = \{ (.*?) \};", function(ANIM_C, "const char *anim_dive_action"), re.S).group(1)
        self.assertEqual(re.findall(r'"([a-z-]+)"', names), ["dive-front", "dive-back", "dive-left", "dive-right", "evade-left", "evade-right"])
        # units.c:8578-8594: impulses 8 9 10 11 -> weapon class slots 4 5 6 7 (diving front back left right), 6 7 -> 30 31 (evade left right): the bake's slot order is the enum's
        self.assertEqual(ca.DIVE_SLOTS, (4, 5, 6, 7, 30, 31))

    def test_level_wires_the_ops_the_event_the_unit_state_and_the_pose(self):
        self.assertIn("gameplay_set_dive_ops(&level_dive_ops);", LEVEL)
        self.assertIn("static const gameplay_dive_ops_t level_dive_ops = { level_dive_ticks, level_dive_motion, NULL };", LEVEL)
        event = function(LEVEL, "    if(kind==GP_EVENT_ACTOR_DIVE) {")
        self.assertIn("actor_melee[i].pending=1", event)
        animate = function(LEVEL, "static void actor_animate(int slot")
        self.assertIn("gameplay_actor_diving(&gameplay, a) >= 0", animate)
        self.assertIn("if (dive) actor_dive_start(slot, a, m); else actor_melee_start(slot, a, m, perm);", animate)
        self.assertIn("mg->dive ? actor_dive_time(a, m) : actor_melee_time(a, m)", animate)
        state = function(LEVEL, "static int actor_unit_state(int slot")
        self.assertLess(state.index("ANIM_UNIT_AI_IMPULSE"), state.index("ANIM_UNIT_MELEE_ATTACK"))   # the dive refuses a weapon overlay (units.c:3565-3578)

    def test_a_clip_without_baked_frame_info_cannot_dive(self):
        """the per-actor clip test the AI keys on (P4) is the baked pak: no clip by name, a clip of under 3 frames, or no frame info = ticks 0, so a10's grunts and b30's sword class keep the walk-off"""
        clip = function(LEVEL, "static int actor_dive_clip(")
        self.assertIn("anim_find_related(&m->graph->set, idle, action)", clip)
        self.assertIn("anim_damage_frame_info(&m->graph->damage, clip, 0, info) == ANIM_INFO_NONE", clip)
        self.assertIn("!anim_dive_ticks(anim_frame_count(&m->graph->set, clip))", clip)
        self.assertIn("!m->graph->has_damage", clip)
        motion = function(LEVEL, "static int level_dive_motion(")
        self.assertIn("(int)frame >= anim_frame_count(&m->graph->set, clip) - 1", motion)   # the last frame's info is never applied (units.c:10432)
        self.assertIn("out[0] = info[0]; out[1] = info[1]; out[2] = info[3];", motion)       # dx forward, dy left, dyaw: the corpse_motion convention

    def test_the_bake_adds_no_clip_to_a_trimmed_graph(self):
        """convert_anims.py bakes frame info only for the dive clips the pak keeps (a10 pays no clip bytes), so the actor_keep rule is unchanged"""
        source = (ROOT / "tools" / "assets" / "convert_anims.py").read_text(encoding="utf-8")
        self.assertIn("[h for h in dive_heads(node, actor_labels[at]) if h in index]", source)


if __name__ == "__main__":
    unittest.main()

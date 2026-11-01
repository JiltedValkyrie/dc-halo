"""a30 torpedo bridge machine drawn out to the far clip (her ruling 2026-10-30), src/level.c: model_t.bridge_always, object_reach_rule.

level.c cannot be built on the host, so these are source rules (as test_vehcoll LevelGlueTests); the SH-4 check is `sh-elf-gcc -fsyntax-only` of src/level.c with the Makefile's KOS flags.
* the flag is set only for a machine (kind 5) whose tag path holds torpedo_bridge\torpedo_bridge, in the same block as the door flags;
* object_reach_rule returns the bridge's reach (far clip, at least 50 wu) BEFORE the cinema_mode / distant early return, so a baked scene gets it too;
* the draw loop (draw_models) never distance-culls in cinema_mode, so the bridge is not dropped by range there; in gameplay the reach is the cull distance (placement_reach).
"""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def function(name):
    start = LEVEL.index(f"static float {name}(")
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class BridgeAlwaysTests(unittest.TestCase):
    def test_flag_is_set_for_the_torpedo_bridge_machine_only(self):
        self.assertIn("uint8_t bridge_always;", LEVEL)
        block = re.search(r"if \(p->kind == 5\) \{   /\* door_open_hidden.*?\n        \}", LEVEL, re.S).group(0)
        self.assertIn('models[p->model].bridge_always = dn && strstr(dn, "torpedo_bridge' + chr(92)*2 + 'torpedo_bridge") != NULL;', block)

    def test_reach_rule_answers_before_the_cinema_return(self):
        body = function("object_reach_rule")
        bridge = body.index("m->bridge_always && pl->kind == 5")
        self.assertLess(bridge, body.index("if (cinema_mode || m->distant) return 0.0f;"))
        self.assertIn("far_gameplay > 50.0f ? far_gameplay : 50.0f", body)
        self.assertLess(body.index("*fades = 0;"), bridge)   # no fade: it never ramps out

    def test_a_baked_scene_binds_the_bridge_to_its_device(self):
        """F122: the scene's load binds no device; the bridge row takes its named device (bound by the gameplay load), so cinema_devices poses it; a10 and every other row untouched."""
        at = LEVEL.index("if(campaign_mode && cinema_mode && map_current()!=MAP_A10)")
        block = LEVEL[at:LEVEL.index("if(campaign_mode && !cinema_mode) {", at)]
        self.assertIn("models[p->model].bridge_always", block)
        self.assertIn("devices.dev[p->script_name].valid && devices.dev[p->script_name].bound", block)
        self.assertIn("p->device=p->script_name;", block)
        self.assertNotIn("devices_bind", block)   # the gameplay frame and state are kept
        self.assertIn("int posed_device = (!cinema_mode || cinema_devices) && device_posed(m, pl);", LEVEL)

    def test_cinema_mode_never_distance_culls(self):
        self.assertIn("if (!cinema_mode && !m->distant && !shooter && dist2 > reach * reach) {", LEVEL)
        self.assertIn("float reach = placement_reach(m, pl, translucent);", LEVEL)


if __name__ == "__main__":
    unittest.main()

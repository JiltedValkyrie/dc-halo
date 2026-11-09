"""#154 (her b8; DEPARTURE F-MUZZLE-LIGHT: a code table, the weapon ligh is not exported): the weapon's muzzle light. OpenCE weapons.c:1044-1060 drives the ligh
"weapons\\<w>\\muzzle flash" (objects.c:3472 -> object_lights.c:853) with the trigger's firing function: on the shot's tick and the next. Scholar's tag values:
radius 2.0 wu (sniper 3.0); warm .96 .91 .69 (AR, pistol, shotgun, rocket launcher, Warthog gun), plasma pistol green, plasma rifle cyan, needler pink. OBJECT LIGHTING
LIGHTS and up only, 4 a frame, campaign ELF only."""
import re
import unittest

from test_depth_cues import LEVEL, function


class MuzzleLightTests(unittest.TestCase):
    def test_tag_table(self):
        i = LEVEL.index("muzzle_light_def[WPN_TYPES] = {")
        body = LEVEL[i:LEVEL.index("};", i)]
        rows = {k: (tuple(float(x.strip().rstrip("f")) for x in rgb.split(",")), float(r))
                for k, rgb, r in re.findall(r"\[(WPN_\w+)\] = \{ \{ ([^}]*) \}, ([\d.]+)f \}", body)}
        warm = (0.96, 0.91, 0.69)
        for k in ("WPN_PISTOL", "WPN_RIFLE", "WPN_SHOTGUN", "WPN_ROCKET"):
            self.assertEqual(rows[k], (warm, 2.0), k)
        self.assertEqual(rows["WPN_SNIPER"], (warm, 3.0))
        self.assertEqual(rows["WPN_PLASMA_PISTOL"], ((0.08, 1.0, 0.06), 2.0))
        self.assertEqual(rows["WPN_PLASMA_RIFLE"], ((0.5, 1.0, 1.0), 2.0))
        self.assertEqual(rows["WPN_NEEDLER"], ((1.0, 0.22, 1.0), 2.0))

    def test_on_for_the_shot_tick_and_the_next(self):
        push = function("muzzle_lights_push")
        self.assertIn("if (gameplay.tick - m->tick > 1u) { m->live = 0; continue; }", push)   # weapons.c:1054
        self.assertIn("DYNLIGHT_F_DYNAMIC | DYNLIGHT_F_DONT_FADE_CAMO | DYNLIGHT_F_PORT_HELD", push)   # the ligh's flags 33; never the main shadow cone
        self.assertIn("dynlight_frame_push(&dyn_frame, &l, cam);", push)

    def test_gates(self):
        note = function("muzzle_light_note")
        self.assertIn("if (kind >= WPN_TYPES || object_lighting_mode < VIDEO_LIGHTING_LIGHTS || cinema_mode) return;", note)
        self.assertIn("#define MUZZLE_LIGHTS_MAX 4", LEVEL)
        finish = function("dyn_frame_finish")
        self.assertLess(finish.index("if (live) {"), finish.index("muzzle_lights_push();"))   # LIGHTS and up
        i = LEVEL.index("#define MUZZLE_LIGHTS_MAX 4")
        self.assertEqual(LEVEL.rfind("#if !DCE_MULTIPLAYER", 0, i), LEVEL.rfind("#if", 0, i))   # the MP ELF: stubs

    def test_shooters(self):
        self.assertIn("muzzle_light_note(-1, muzzle, weapon.kind);", LEVEL)   # the player's hands
        self.assertIn("muzzle_light_note(i,pos,ga->weapon);", LEVEL)   # an actor: the shot's origin
        self.assertIn("if (s[i].hitscan) muzzle_light_note(owner, s[i].origin, WPN_RIFLE);", function("vehicle_gun_shots"))   # the Warthog gun: the AR's light
        self.assertIn("muzzle_lights_forget();", LEVEL)


if __name__ == "__main__":
    unittest.main()

"""#154 (her b8; DEPARTURE F-MUZZLE-LIGHT: a code table, the weapon ligh is not exported): the weapon's muzzle light. OpenCE weapons.c:1044-1060 drives the ligh
"weapons\\<w>\\muzzle flash" (objects.c:3472 -> object_lights.c:853) with the trigger's firing function: on the shot's tick and the next. Scholar's tag values:
radius 2.0 wu (sniper 3.0); warm .96 .91 .69 (AR, pistol, shotgun, rocket launcher, Warthog gun), plasma pistol green, plasma rifle cyan, needler pink. OBJECT LIGHTING
LIGHTS and up only, 4 a frame, campaign ELF only."""
import re
import unittest

from test_depth_cues import LEVEL, function
from test_grenade_lights_470 import campaign_only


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
        self.assertEqual(rows["WPN_NEEDLER"], ((0.9, 0.35, 0.9), 2.0))   # Gouache b9 (tag 1 .22 1)

    def test_on_for_the_shot_tick_and_the_next(self):
        push = function("muzzle_lights_push")
        self.assertIn("if (gameplay.tick - m->tick > 1u) { m->live = 0; continue; }", push)   # weapons.c:1054
        self.assertIn("DYNLIGHT_F_DYNAMIC | DYNLIGHT_F_DONT_FADE_CAMO | DYNLIGHT_F_PORT_HELD", push)   # the ligh's flags 33; never the main shadow cone
        self.assertIn("dynlight_frame_push(&dyn_frame, &l, cam);", push)

    def test_gates(self):
        note = function("muzzle_light_note")
        self.assertIn("if (kind >= WPN_TYPES || cinema_mode) return;", note)   # #182: SIMPLE folds it (#282: no FIXED SUN test, never held)
        self.assertIn("#if DCE_MULTIPLAYER\n    if (owner != -1) return;", note)   # F-PLAYER-FIRE-QUAD-MP: the MP ELF keeps the local player's shot only
        self.assertIn("#define MUZZLE_LIGHTS_MAX 4", LEVEL)
        finish = function("dyn_frame_finish")
        self.assertLess(finish.index("if (live) {"), finish.index("muzzle_lights_push();"))   # LIGHTS and up
        i = LEVEL.index("#define MUZZLE_LIGHTS_MAX 4")
        # F-PLAYER-FIRE-QUAD-MP: the table and the note are in the MP ELF (the player's gunfire floor quad); the frame lights and the object folds are the campaign's: stubs in the MP ELF
        self.assertGreater(LEVEL.index("#if !DCE_MULTIPLAYER", i), i)
        j = LEVEL.index("static void muzzle_lights_push(void) {")
        self.assertTrue(campaign_only(LEVEL, j))   # (the #if may hold inner #if TORCH_BUMP blocks: a stack read, not the last #if)

    def test_shooters(self):
        self.assertIn("muzzle_light_note(-1, muzzle, weapon.kind);", LEVEL)   # the player's hands
        self.assertIn("muzzle_light_note(i,pos,ga->weapon);", LEVEL)   # an actor: the shot's origin
        self.assertIn("if (s[i].hitscan) muzzle_light_note(owner, s[i].origin, WPN_RIFLE);", function("vehicle_gun_shots"))   # the Warthog gun: the AR's light
        self.assertIn("muzzle_lights_forget();", LEVEL)


    def test_room_light_fold(self):   # #182 (scan R3): ROOM LIGHT (the default) folds the shot into the ambient, the first person gun at every level but SIMPLE
        glow = function("muzzle_glow_object")
        self.assertIn("if (!m->live || gameplay.tick - m->tick > 1u) continue;", glow)   # the shot's tick and the next only
        self.assertIn("L->ambient[j] = shz_fmaf(gain * muzzle_light_def[m->kind].rgb[j], a, L->ambient[j]);", glow)
        self.assertIn("#define MUZZLE_GLOW_K 0.5f", LEVEL)   # sword_glow_object's weight
        self.assertEqual(function("placement_lighting").count("muzzle_glow_object(c, r, &L->desired, MUZZLE_GLOW_K);"), 2)   # both queries
        self.assertIn("if (object_lighting_mode != VIDEO_LIGHTING_LIGHTMAP) return 0;", function("muzzle_reaches"))
        self.assertIn("const int sword = sword_reaches(c, r) || muzzle_reaches(c, r);", function("placement_lighting"))   # the query follows the shot
        self.assertIn("muzzle_glow_object(cam, 0.25f, &fp_lit, MUZZLE_GLOW_K);", LEVEL)   # the gun and arms at every level but SIMPLE


if __name__ == "__main__":
    unittest.main()

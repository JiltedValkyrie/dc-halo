"""The campaign skull bundle (her design 2026-11-14 via Lead; Halo: DCE DEPARTURE, OpenCE has no skulls): while a campaign skull is held on foot (SKULL_NO_FIRE) the player takes
half damage, swings skull_melee (100, recovery 11 ticks, reach 1.2 wu), runs 20 % faster, a skull melee kill of an enemy fills the shield and gives back 15 % health, a pickup fills the
shield and runs the 5 s shield rush (once in 30 s), grenades throw, and holding it never blocks achievements. The Oddball ball in a match keeps OpenCE's ball (80, 0.8 wu, no grenades).
Behaviour of the gameplay.c side: tests/gameplay_test.c held_skull_item (run by test_weapons.HostTests.test_gameplay); the level.c wiring is pinned here (the loop runs on a boot)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")
GAMEPLAY = (ROOT / "src/gameplay.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(name, text=LEVEL):
    at = text[text.index(name):]
    return at[:at.index("\n}\n")]


def swing(fp_ticks, key_frame):   # src/weapon.c melee_begin: a quarter of the animation is cut; -> (ticks to the blow, recovery ticks after it)
    speedup = fp_ticks >> 2
    total, attack = fp_ticks - speedup, fp_ticks - key_frame - speedup
    return total - attack, attack


def melee(name):
    m = re.search(r"static const wpn_melee_t " + name + r" = \{(.*?)\};", LEVEL, re.S)
    return {k: float(v) for k, v in re.findall(r"\.(\w+) = ([0-9.]+)f?\b", m.group(1))}


class Melee(unittest.TestCase):
    def test_the_skull_blow_and_the_ball_blow(self):
        skull, ball = melee("skull_melee"), melee("ball_melee")
        self.assertEqual((skull["damage_min"], skull["damage_lo"], skull["damage_hi"]), (100.0, 100.0, 100.0))   # her number
        self.assertEqual((ball["damage_min"], ball["damage_lo"], ball["damage_hi"]), (80.0, 80.0, 80.0))         # the Oddball ball: OpenCE weapons ball melee
        self.assertEqual(swing(int(ball["fp_ticks"]), int(ball["key_frame"])), (6, 15))
        blow, recovery = swing(int(skull["fp_ticks"]), int(skull["key_frame"]))
        self.assertEqual(blow, 6)                                  # the blow lands as soon as the ball's
        self.assertTrue(0.65 <= recovery / 15 <= 0.75, recovery)   # about -30 % recovery (11 of 15)

    def test_the_campaign_skull_alone_takes_it(self):
        self.assertIn("#define SKULL_IN_HAND() (skull_held && skull_world_ok() && skull_art_model >= 0)", LEVEL)
        self.assertIn("SKULL_IN_HAND() ? &skull_melee : &ball_melee", LEVEL)
        self.assertIn("const wpn_melee_t *m=SKULL_IN_HAND() ? &skull_melee : BALL_IN_HAND() ? &ball_melee : weapon_melee(weapon.kind);", body("static void player_melee_blow(void) {"))

    def test_the_reach(self):
        self.assertIn("#define SKULL_MELEE_REACH 1.2f", LEVEL)
        self.assertIn("#define GP_PLAYER_MELEE_REACH 0.8f", GAMEPLAY)
        self.assertIn("shz_vec3_scale(facing, reach)", GAMEPLAY)
        self.assertNotIn("shz_vec3_scale(facing, 0.8f)", GAMEPLAY)
        self.assertIn("const float reach = owner < 0 ? player_melee_reach : GP_PLAYER_MELEE_REACH;", GAMEPLAY)   # MULTIPLAYER: a bot keeps OpenCE's fan

    def test_a_melee_kill_restores(self):
        blow = body("static void player_melee_blow(void) {")
        self.assertIn("skull_held_apply();", blow[:blow.index("gameplay_melee(")])   # the reach is this tick's
        self.assertIn("if(m==&skull_melee && r.actor>=0 && gameplay.actors[r.actor].state==GP_DEAD && !gameplay.player.dead &&", blow)
        self.assertIn("gameplay_factions_hostile(&gameplay,GP_PLAYER_FACTION,gameplay.actors[r.actor].faction)", blow)   # an enemy, never a marine
        self.assertIn("gameplay.player.health=shz_fminf(gameplay.player.health+SKULL_KILL_HEALTH,100.0f);", blow)
        self.assertIn("#define SKULL_KILL_HEALTH 15.0f", LEVEL)


class Held(unittest.TestCase):
    def test_damage_taken_and_the_rush_follow_skull_held(self):
        self.assertIn("#define SKULL_DAMAGE_TAKEN 0.5f", LEVEL)
        apply = body("static void skull_held_apply(void) {")
        self.assertIn("const int held = SKULL_NO_FIRE();", apply)
        self.assertIn("gameplay_set_player_held_item(held ? SKULL_DAMAGE_TAKEN : 1.0f, held ? SKULL_MELEE_REACH : 0.0f, held && (int32_t)(skull_rush_end - gameplay.tick) > 0);", apply)
        self.assertIn("skull_held_apply();", body("static void skull_frame(void) {"))   # every tick before gameplay_update, and at the level start
        self.assertIn("skull_held_apply();", body("static void player_fall_damage(float impact) {"))
        self.assertIn("if (body < 0) total *= player_held_taken;", GAMEPLAY)
        self.assertIn("held_skull_item();", (ROOT / "tests/gameplay_test.c").read_text(encoding="utf-8"))

    def test_a_revert_and_a_load_stay_consistent(self):
        # x0.5 and the reach are worked from skull_held each tick (the checkpoint keeps skull_held); the rush is not saved: a revert, a load and a new game end it
        self.assertIn("skull_rush_end=gameplay.tick;skull_rush_last=0;", LEVEL)
        self.assertIn("skull_rush_end=skull_rush_last=0;   /* the skull bundle: a load ends the pickup rush", LEVEL)
        self.assertIn("skull_held=0;skull_two=0;skull_carry_map=-1;skull_rush_end=skull_rush_last=0;", LEVEL)

    def test_the_run(self):
        self.assertIn("if (SKULL_NO_FIRE()) { des_f *= SKULL_MOVE_SCALE; des_s *= SKULL_MOVE_SCALE; }", LEVEL)
        self.assertIn("#define SKULL_MOVE_SCALE 1.2f", LEVEL)

    def test_the_pickup_buff(self):
        taken = body("static void skull_taken(unsigned skull) {")
        self.assertIn("gameplay.tick - skull_rush_last >= SKULL_RUSH_GAP_TICKS", taken)   # no drop-and-take refill
        self.assertIn("gameplay.player.shield = shz_fmaxf(gameplay.player.shield, 100.0f);", taken)
        self.assertIn("#define SKULL_RUSH_TICKS 150u", LEVEL)
        self.assertIn("#define SKULL_RUSH_GAP_TICKS 900u", LEVEL)
        self.assertIn("if (p->shield_stun && !player_shield_rush) p->shield_stun--;", GAMEPLAY)

    def test_grenades(self):
        line = next(l for l in LEVEL.splitlines() if "co.pressed>>ACT_GRENADE" in l and "player_throw_begin()" in l)
        self.assertNotIn("SKULL_NO_FIRE()", line)
        self.assertIn("!MP_CARRYING()", line)


class Achievements(unittest.TestCase):
    def test_holding_a_skull_never_blocks_them(self):
        # only a skull turned ON in the menu (skulls_selected) or a real cheat (prf_cheat) stops an earn; the held skull touches neither
        profile = (ROOT / "src/profile.h").read_text(encoding="utf-8")
        self.assertIn("static inline int profile_may_earn(void) { return (profile.p.skulls_selected & ~(uint32_t)PRF_SKULL_COSMETIC) == 0u; }", profile)
        for name in ("static void skull_taken(unsigned skull) {", "static void skull_held_apply(void) {", "static void player_melee_blow(void) {"):
            text = body(name)
            self.assertNotIn("prf_cheat", text, name)
            self.assertNotIn("prf_select", text, name)
            self.assertNotIn("debug_cheating", text, name)
        self.assertEqual(1, len(re.findall(r"prf_select\(", (ROOT / "src/menu.c").read_text(encoding="utf-8"))))   # the menu's SKULLS row is the one selector
        self.assertNotIn("prf_select(", LEVEL)


if __name__ == "__main__":
    unittest.main()

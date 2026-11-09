"""#211 B follow-up: an MP hit rumbles the player from the damage of the projectile that hit (OpenCE objects/damage.c :1655-1690 -> effects/player_effects.c :1235-1280).
Source pins; the table is read at the match load, never in play. Not gameplay proof."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def text(name):
    return (ROOT / "src" / name).read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(src, sig):
    start = src.index(sig)
    return src[start:src.index("\n}\n", start)]


class MpHitRumble(unittest.TestCase):
    rumble = text("rumble.c")

    def test_table_from_the_projectile(self):
        load = body(self.rumble, "void rumble_mp_weapons(void) {")
        self.assertIn("weapon_projectile(t->projectile_def)", load)
        self.assertLess(load.index("PROJECTILE_IMPACT_DAMAGE"), load.index("PROJECTILE_ATTACHED_DAMAGE"))   # the campaign walk's order
        init = body(self.rumble, "void rumble_init(void) {")
        self.assertIn("memset(mp_proj, 0xFF, sizeof(mp_proj));", init)   # never 0: tag 0 is the scenario (the 2 x 158 ms read)

    def test_campaign_line_kept(self):
        hurt = body(self.rumble, "void rumble_player_damage(uint32_t source, float effect_scale) {")
        mp, campaign = hurt.split("#else\n", 1)
        self.assertIn("if (source == mp_proj[k]) damage_tag = mp_damage[k];", mp)
        self.assertIn("uint32_t damage_tag = source == GP_DAMAGE_SOURCE_FRAG_GRENADE ? frag_explosion_tag : damage_tag_for_variant(source);\n#endif", campaign)

    def test_match_hit_carries_the_projectile(self):
        cause = body(text("gameplay.c"), "static void cause_damage(gameplay_t *g, int body, const dmg_t *d, const gameplay_hit_t *hit, const float source[3],\n                         uint32_t rumble_source, const gameplay_world_t *world) {")
        self.assertRegex(cause, r"#if DCE_MULTIPLAYER\n(?:\s*/\*[^\n]*\*/\n)?\s*if \(mp_match && rumble_source == GP_INVALID_ID && d->proj\) rumble_source = d->proj->tag;\n#endif")

    def test_read_at_the_load_after_init(self):
        level = text("level.c")
        self.assertIn("rumble_mp_weapons();", body(level, "static void mp_level_sounds_load(void) {"))
        view = level[level.index("rumble_init();"):]
        self.assertIn("if (mp_mode) mp_level_sounds_load();", view[:20000])   # after rumble_init: the table is not wiped by it


if __name__ == "__main__":
    unittest.main()

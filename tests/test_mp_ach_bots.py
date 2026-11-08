"""F-MP-ACHIEVEMENTS (#51): the 11 MULTIPLAYER rows count against bots, so an offline match with bots earns them (the release notes' claim; Lead 11-07 asked for a
pin). The hooks in src/level.c: a kill (every death, a bot's too, goes through mp_level_died -> mp_level_kill_feed; the human is player 0, the victim any player),
the end of a match (a win against bots, by mode and map; a Halo 2 map) and src/profile_save.h prf_mp_win (no human count). Nothing tests a bot / human kind."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8", errors="replace")
SAVE = (ROOT / "src/profile_save.h").read_text(encoding="utf-8", errors="replace")


def code(text):
    return re.sub(r"/\*.*?\*/", "", text, flags=re.S)


def body(text, signature):
    start = text.index(signature)
    depth, i = 0, text.index("{", start)
    while True:
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
        if depth == 0:
            return text[start:i]


class MpAchievementsCountBots(unittest.TestCase):
    def test_every_death_reaches_the_kill_hook(self):
        died = body(LEVEL, "static void mp_level_died(mp_run_t *r, int p) {")
        self.assertIn("mp_level_kill_feed(r, &msgs, p, credited);", died)
        self.assertNotRegex(died[:died.index("mp_level_kill_feed(")], r"if \(p (==|!=|>|<)[^)]*\)\s*mp_level_kill_feed")   # no gate on who died

    def test_kill_rows_need_only_the_human_killer(self):
        feed = body(LEVEL, "static void mp_level_kill_feed(mp_run_t *r, const mp_kill_msgs_t *msgs, int dead, int killer) {")
        gate = "if (killer == 0 && msgs->to_killer != MP_MSG_NONE && msgs->to_killer != MP_MSG_KILLED_FRIENDLY) {"
        self.assertIn(gate, feed)
        block = feed[feed.index(gate):]
        block = block[:block.index("\n    }")]
        self.assertIn("prf_unlock2(&profile, profile_may_earn(), PRF_A2_MP_KILLTACULAR);", block)
        self.assertIn("prf_unlock2(&profile, profile_may_earn(), PRF_A2_MP_RIOT);", block)
        self.assertNotRegex(code(block), r"bot|human")   # the victim's kind is never asked

    def test_match_end_rows_count_a_win_against_bots(self):
        at = LEVEL.index("{   /* #51 the MULTIPLAYER rows that follow the end of a match")
        end = LEVEL[at:at + 1200]
        self.assertIn("const int win = lead != MP_NONE && (m->game.v.teams ? lead == (m->game.p[0].team & 1) : lead == 0);", end)
        self.assertIn("if (win) prf_mp_win(&profile, profile_may_earn(), m->game.v.mode, mp_ach_map);", end)
        self.assertIn("prf_unlock2(&profile, profile_may_earn(), PRF_A2_MP_H2);", end)
        self.assertNotRegex(code(end[:end.index("prf_unlock2(&profile, profile_may_earn(), PRF_A2_MP_H2);")]), r"bot|human")

    def test_win_mask_has_no_player_count(self):
        win = body(SAVE, "static inline int prf_mp_win(prf_state_t *s, int allowed, unsigned mode, unsigned map) {")
        self.assertNotRegex(code(win), r"bot|human|\.count")
        for row in ("PRF_A2_MP_WIN", "PRF_A2_MP_FULLHOUSE", "PRF_A2_MP_GRAND"):
            self.assertIn(row, win)

    def test_the_only_earn_lock_is_a_skull(self):
        self.assertIn("static inline int profile_may_earn(void) { return (profile.p.skulls_selected & ~(uint32_t)PRF_SKULL_COSMETIC) == 0u; }", (ROOT / "src/profile.h").read_text(encoding="utf-8"))

    def test_eleven_hooked_rows(self):
        hooked = set(re.findall(r"PRF_A2_MP_[A-Z0-9]+", body(LEVEL, "static void mp_level_kill_feed(mp_run_t *r, const mp_kill_msgs_t *msgs, int dead, int killer) {")))
        hooked |= {"PRF_A2_MP_H2"}
        win = body(SAVE, "static inline int prf_mp_win(prf_state_t *s, int allowed, unsigned mode, unsigned map) {")
        hooked |= set(re.findall(r"PRF_A2_MP_[A-Z0-9]+", win))
        modes = re.search(r"mode_row\[PRF_MP_MODES\] = \{([^}]*)\}", win).group(1).count("PRF_A2_MP0")
        self.assertEqual(len(hooked) + modes, 11)   # win, full house, grand tour, Halo 2 map, killtacular, riot + the five mode wins


if __name__ == "__main__":
    unittest.main()

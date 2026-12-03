"""QUEUE 3.8 (Scholar's OpenCE check of the MULTIPLAYER announcer, Junior's numbers 2026-12-03): the three gaps, MP only, every sound already resident (0 KB).
(1) the Slayer start (rows 21 / 35) and the game over (row 1) have a play site in every type, host and guest; (2) the timer / hill calls (26, 28, 30, 42) are not spoken lines and cannot cut a
queued one; (3) a queued line is as long as the LONGEST permutation, as OpenCE. Source pins, not a boot proof (the boot check is in docs/plans/QUEUE_BOOT_CHECKLIST.md)."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SFX = (ROOT / "src" / "sfx.c").read_text(encoding="utf-8")
SFXH = (ROOT / "src" / "sfx.h").read_text(encoding="utf-8")
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
GUARD = "#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER"


def body(text, head):
    fn = text[text.index(head):]
    return fn[:fn.index("\n}")]


class LongestPermutation(unittest.TestCase):
    def test_the_length_is_the_longest_packed_permutation_and_mp_only(self):
        head = "uint32_t sfx_duration_longest_ms(uint32_t tag_index) {"
        b = body(SFX, head)
        self.assertIn("for (uint32_t i = 0; i < t->count && t->first + i < entry_count; i++) {", b)
        self.assertIn("if (e->tag != tag_index || !e->rate) continue;", b)
        self.assertIn("(uint32_t)((uint64_t)e->samples * 1000u / e->rate)", b)
        self.assertIn("if (ms > best) best = ms;", b)
        at = SFX.index(head)
        self.assertEqual(SFX.rfind(GUARD, 0, at), SFX.rfind("#if", 0, at))   # campaign carries 0 B of it
        at = SFXH.index("uint32_t sfx_duration_longest_ms(")
        self.assertEqual(SFXH.rfind(GUARD, 0, at), SFXH.rfind("#if", 0, at))

    def test_the_first_permutation_length_is_untouched(self):
        b = body(SFX, "uint32_t sfx_duration_ms(uint32_t tag_index) {")
        self.assertIn("entries[t->first].samples * 1000u / entries[t->first].rate", b)

    def test_the_queue_entry_uses_it(self):
        b = body(LEVEL, "static void mp_level_sound(mp_run_t *r, int sound) {")
        self.assertIn("sfx_duration_longest_ms(t) * MP_TICKS_PER_SECOND / 1000u", b)
        self.assertNotIn("sfx_duration_ms(t)", b)


class SpokenLines(unittest.TestCase):
    def test_spoken_is_exactly_the_queued_lines(self):
        """sound_is_queueable (OpenCE game_engine_multiplayer_sounds.c): 26..31 and 42 are played at once, the rest wait their turn on the announcer's channel."""
        self.assertIn("#define MP_SOUND_SPOKEN(s) mp_sound_queueable(s)\n", LEVEL)
        hud = (ROOT / "src" / "mp_hud.h").read_text(encoding="utf-8")
        self.assertIn("return sound >= 0 && sound < MP_SOUND_TING && !(sound >= 26 && sound <= 31) && sound != 42;", hud)
        self.assertIn("the countdown timer 26, the teleporter 27, the flag failure 28, the respawn countdown 29, the hill move 30", LEVEL)   # the four the old macro let onto the announcer's channel: 26 28 30 42

    def test_the_channel_users_are_unchanged(self):
        start = body(LEVEL, "static void mp_level_sound_start(mp_run_t *r, int sound) {")
        self.assertEqual(len(re.findall(r"MP_SOUND_SPOKEN\(sound\) \? sfx_play_voice\(t, 255, 128\) : sfx_play\(t, 255, 128\)", start)), 2)


class GameLines(unittest.TestCase):
    def lines(self):
        return body(LEVEL, "static void mp_level_game_lines(mp_run_t *r) {")

    def test_slayer_start_says_the_type_once(self):
        b = self.lines()
        self.assertIn("if (!r->start_said && g->tick >= 1 && g->v.mode == MP_MODE_SLAYER) {", b)
        self.assertIn("r->start_said = 1;", b)
        self.assertIn("mp_level_sound(r, g->v.teams ? MP_SOUND_TEAM_SLAYER : MP_SOUND_SLAYER);", b)

    def test_game_over_asks_and_the_sound_function_drops_the_second_ask(self):
        self.assertIn("if (g->over) mp_level_sound(r, MP_SOUND_GAME_OVER);", self.lines())
        s = body(LEVEL, "static void mp_level_sound(mp_run_t *r, int sound) {")
        self.assertIn("if (sound == MP_SOUND_GAME_OVER) {", s)
        self.assertIn("if (r->over_said) return;", s)
        self.assertIn("r->over_said = 1;", s)
        self.assertLess(s.index("r->over_said = 1;"), s.index("mp_sound_queue_play("))

    def test_no_serial_row_of_its_own(self):
        self.assertNotIn("printf", self.lines())   # a once-an-event line, no new row (the existing "sound N not played" row covers a line with no room)

    def test_state_is_per_match(self):
        self.assertIn("uint8_t over_said, start_said;", LEVEL)
        self.assertIn("mp_sound_queue_init(&r->sq); r->sound_said = 0; r->over_said = r->start_said = 0;", LEVEL)

    def test_every_console_runs_it_after_the_queue_update(self):
        step = body(LEVEL, "static void mp_level_step(mp_run_t *r) {")
        guest = step[:step.index("mp_match_t *m = &r->match;")]
        self.assertIn("mp_level_sound_start(r, mp_sound_queue_update(&r->sq));\n        mp_level_game_lines(r);", guest)
        host = step[step.index("mp_match_t *m = &r->match;"):]
        self.assertEqual(host.count("mp_level_game_lines(r);"), 1)
        self.assertLess(host.index("mp_sound_queue_update(&r->sq)"), host.index("mp_level_game_lines(r);"))
        self.assertLess(host.index("mp_level_game_lines(r);"), host.index("if (m->game.over) {"))   # before the postgame branch returns

    def test_the_lines_are_resident_in_every_type(self):
        """The slayer set holds 21 / 35 and 1; King, CTF, Oddball and Race hold 1 (mp_level_sounds_load); 0 KB new."""
        for needle in ("set_slayer[] = { 14, 15, 16, 17, 18, 21, 1 }", "set_slayer_team[] = { 14, 15, 16, 17, 18, 35, 1 }", "set_king[] = { 36, 40, 39, 30, 42, 1, 2, 3 }",
                       "set_ctf[] = { 22, 11, 8, 13, 10, 12, 9, 1, 28 }", "set_oddball[] = { 19, 0, 42, 1, 30, 2, 3 }", "set_race[] = { 20, 26, 42, 1 }"):
            self.assertIn(needle, LEVEL)


if __name__ == "__main__":
    unittest.main()

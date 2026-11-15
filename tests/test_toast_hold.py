"""#261 (her b12: an achievement popped up on the loading screen): a mission's unlock is made and written at the level end as before (profile_map_won), but its
toasts are HELD until the next level's gameplay runs (a game tick passes between two drawn frames, no cutscene, no pause). Every other unlock keeps its toast at
once, over a cutscene too (#134). Source pins."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(sig):
    start = LEVEL.index(sig)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class ToastHoldTests(unittest.TestCase):
    def test_unlock_and_write_stay_at_the_level_end(self):
        won = body("static void profile_map_won(unsigned map, int difficulty) {")
        self.assertIn("prf_unlock(&profile, allowed, PRF_A_MISSION0 + map);", won)
        self.assertIn("(void)prf_save_point(&profile, 1);", won)
        self.assertIn("profile_flush();", won)
        self.assertLess(won.index("const unsigned queued = profile.toast_n;"), won.index("prf_unlock("))
        self.assertIn("if (profile.toast_n != queued) { profile_toast_hold = 1; profile_toast_tick = UINT32_MAX; }", won)   # only when this win queued a toast
        self.assertLess(won.index("profile_toast_hold = 1;"), won.index("profile_flush();"))

    def test_held_toast_waits_for_running_gameplay(self):
        draw = body("static void profile_overlay_draw(void) {")
        self.assertIn("if (profile_toast_tick != UINT32_MAX && (uint32_t)gameplay.tick != profile_toast_tick && !cinema_mode && !cinematic_on && !pause_active && gameplay.tick >= PROFILE_TOAST_HOLD_TICKS) profile_toast_hold = 0;", draw)   # Parity: tick >= 2, past gameplay_init's zero
        self.assertIn("if (!toast_code && profile.toast_n && !profile_toast_hold) {", draw)
        self.assertLess(draw.index("profile_toast_hold = 0;"), draw.index("prf_toast_pop(&profile)"))   # released before the pop of the same frame

    def test_release_needs_three_seconds_of_play_369(self):
        self.assertIn("#define PROFILE_TOAST_HOLD_TICKS 90u", LEVEL)   # 30 Hz ticks since gameplay_init: an intro scene or load a moment after play begins gets no toast just before it
        self.assertNotIn("gameplay.tick >= 2u", body("static void profile_overlay_draw(void) {"))

    def test_hold_set_only_by_the_mission_win(self):
        self.assertEqual(LEVEL.count("profile_toast_hold = 1;"), 1)
        self.assertEqual(LEVEL.count("profile_toast_hold = 0;"), 1)


if __name__ == "__main__":
    unittest.main()

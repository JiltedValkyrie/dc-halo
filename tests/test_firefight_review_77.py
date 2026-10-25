"""FIREFIGHT second review (77, 2026-10-25): chat keys never act on the VICTORY screen or the report, the pad can close an open chat line, no player input behind the report, the bots' slots stay 0 .. made - 1,
a bot body never borrows a reused actor slot, a RETRY keeps the live music setting, the run's song ends with the run. Source pins: the game loop runs on a boot."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")


class Review77(unittest.TestCase):
    def test_chat_keys_are_not_the_screens(self):
        self.assertIn("if(ff_chat_owns) ff_chat_latch=1; else if(!ff_ab) ff_chat_latch=0;", LEVEL)
        self.assertIn("const int ff_pad=ffo_player_input(&ff_overlay) && !ff_chat_latch;", LEVEL)
        report = LEVEL[LEVEL.index("static void firefight_report_open(int victory, int a_held, int b_held) {"):]
        self.assertIn("ff.chat.typing = 0; ff.chat.len = 0; ff.chat.text[0] = 0; ff.chat.wheel_open = 0;", report[:400])

    def test_the_pad_closes_a_line(self):
        chat = LEVEL[LEVEL.index("static int firefight_chat_input("):LEVEL.index("static void firefight_overlay_start(void) {")]
        self.assertIn("const int closed = ff_allies_ready && c->typing && ((((in->pad & ~pad_prev) >> PAD_B) & 1u) || (in->start && !was));", chat)
        self.assertIn("if (press && !typing && !closed && !c->wheel_open) *start_tap = 1;", chat)   # the START that closed it is not the overlay's
        self.assertIn("consumed = (uint8_t)(typing || busy || closed);", chat)

    def test_nothing_behind_the_report(self):
        self.assertIn("if(firefight_mode && (ff.report_on || !ffo_player_input(&ff_overlay) || ff_chat_owns)) memset(&co,0,sizeof(co));", LEVEL)

    def test_bot_slots_and_bodies(self):
        bots = LEVEL[LEVEL.index("static unsigned firefight_resolve_bots(void) {"):]
        self.assertIn("for (unsigned i = 0; n && i < FFA_BOTS; i++) if (!ff_bot_ros.ok[i])", bots[:3000])
        self.assertIn("gameplay.actors[b->actor].id == FF_BOT_ROW0 + i ? &gameplay.actors[b->actor] : NULL;", LEVEL)

    def test_music_per_run(self):
        run = LEVEL[LEVEL.index("int level_firefight("):]
        self.assertIn("dialogue_set_volumes(255, pause_menu ? (pause_menu->music_enabled ? pause_menu->music_volume * 255 / 10 : 0) : music_volume);", run)
        view = run.index('const int status = level_view(bsp_arena ? bsp_arena->bsp : "ff", controls, run_video, 1);')
        self.assertIn("dialogue_stop(); dialogue_music_kill();", run[view:view + 300])


if __name__ == "__main__":
    unittest.main()

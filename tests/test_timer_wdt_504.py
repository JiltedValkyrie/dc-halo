"""#504: her b35 matches on Lamb's v41 server went silent with no WD, HANG or vblank row; a once-a-boot row from the primary timer interrupt (MP only)."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class TimerWdt504(unittest.TestCase):
    def test_chained_mp_only(self):
        cs = (ROOT / "src/crash_screen.c").read_text(encoding="utf-8")
        i = cs.index("void crash_screen_init(void) {")
        init = cs[i:cs.index("}", cs.index("vblank_handler_add(cs_vbl, NULL);", i))]
        self.assertIn("cs_tp_next = timer_primary_set_callback(cs_tp);", init)
        self.assertLess(init.index("#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER"), init.index("cs_tp_next"))   # the campaign object stays byte-identical

    def test_row_once_and_scheduler_kept(self):
        cs = (ROOT / "src/crash_screen.c").read_text(encoding="utf-8")
        body = cs[cs.index("static void cs_tp(irq_context_t *c) {"):cs.index("static void cs_dmte0(")]
        self.assertIn("if (cs_tp_next) cs_tp_next(c);", body)   # KOS's scheduler callback still runs at each wakeup
        self.assertIn("else if (!said && now - since >= 2000u) {", body)
        self.assertIn('dbgio_printf("WDT vblank stopped %lums step=%s pc=%08lx pr=%08lx sr=%08lx thread=%s', body)
        self.assertLess(body.index('"WDT vblank stopped'), body.index('g2_read_8('))   # the stop row prints before any G2 read
        vbl = cs[cs.index("static void cs_vbl("):]
        self.assertLess(vbl.index("cs_vbl_seen++;"), vbl.index("if (pvr_get_stats(&s) < 0)"))   # a PVR-off video change is not a stop


if __name__ == "__main__":
    unittest.main()

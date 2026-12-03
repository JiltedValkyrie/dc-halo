"""#494: a native match that freezes names where (test images), a crash names its class (every image), a LAN scan says what it heard.
Run: python3 -m unittest tests.test_hang_watch_494"""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


def body(text, head):
    start = text.index(head)
    return text[start:text.index("\n}\n", start)]


class HangWatch(unittest.TestCase):
    def test_native_branch_starts_the_watch(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        online = body(level, "int level_multiplayer_online(const controls_t *controls")
        native = online[online.index("if (native) {"):online.index("mp_net_native_probe_finish(native);")]
        self.assertIn("mp_hang_watch_start();", native)   # was: returned before the heartbeat and the watchdog started
        self.assertIn("mp_hang_watch_start();", online[online.index("mp_net_take_load(&ticket)"):])
        start = body(level, "static void mp_hang_watch_start(void) {")
        self.assertIn("#if SERIAL_VERBOSE", start)          # release images: nothing
        self.assertIn("vblank_handler_add(mp_wd_vblank, NULL);", start)

    def test_watchdog_watches_native_matches(self):
        level = (ROOT / "src/level.c").read_text(encoding="utf-8")
        wd = body(level, "static void mp_wd_vblank(uint32_t code, void *data) {")
        self.assertIn("(mp_mode != 2 && mp_mode != 3)", wd)

    def test_native_frame_names_its_steps(self):
        tick = (ROOT / "src/net/opence_level_tick.inc").read_text(encoding="utf-8")
        frame = body(tick, "static int mp_native_frame(const controls_t *ctl,float dt) {")
        steps = ["native frame begin", "native ticks", "native render", "native frame end"]
        at = [frame.index('MP_CRUMB("%s")' % s) for s in steps]
        self.assertEqual(at, sorted(at))
        self.assertLess(frame.index('MP_CRUMB("native render")'), frame.index("render();"))
        self.assertLess(frame.index("render();"), frame.index('MP_CRUMB("native frame end")'))
        self.assertIn('MP_CRUMB("native bound")', (ROOT / "src/level.c").read_text(encoding="utf-8"))


class CrashLine(unittest.TestCase):
    def test_raw_line_before_the_page(self):
        cs = (ROOT / "src/crash_screen.c").read_text(encoding="utf-8")
        page = body(cs, "static void cs_page(int hang, uint32_t evt, const irq_context_t *ctx, uint32_t tea) {")
        self.assertLess(page.index('dbgio_printf("CRASH expevt='), page.index("dbglog_set_level(DBG_DEAD);"))
        self.assertLess(page.index('dbgio_printf("HANG no page flip'), page.index("dbglog_set_level(DBG_DEAD);"))
        self.assertNotIn("printf(\"CRASH", page.replace("dbgio_printf(\"CRASH", ""))   # never the stdout lock
        cls = body(cs, "static const char *cs_class(uint32_t evt) {")
        for code, name in (("0x0e0u", "address error read/fetch"), ("0x100u", "address error write"), ("0x180u", "illegal instruction")):
            self.assertIn('case %s: return "%s";' % (code, name), cls)
        exc = body(cs, "static void cs_exc(irq_t code, irq_context_t *ctx, void *data) {")
        self.assertIn("code == EXC_DOUBLE_FAULT ? *(volatile uint32_t *)0xff000024u", exc)   # a fault inside an interrupt names its real class


class LanList(unittest.TestCase):
    def test_one_row_a_scan(self):
        net = (ROOT / "src/net/menu_net.c").read_text(encoding="utf-8")
        tick = body(net, "static void lan_list_tick(menu_t *m) {")
        self.assertIn("const int scan_ended = !scanning && !u->scanned;", tick)
        row = tick.index('printf("LANLIST scan heard=')
        self.assertLess(tick.index("if (scan_ended)"), row)
        self.assertIn("u->heard++", tick)
        refresh = body(net, "static void lan_list_refresh(menu_t *m) {")
        self.assertIn("u->heard = u->decoded = 0;", refresh)


if __name__ == "__main__":
    unittest.main()

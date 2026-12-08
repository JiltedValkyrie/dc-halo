"""#483 (b25 Flycast: HOST did nothing, no reason, no serial row). The held host START waits for the last link's workers, not for the link to go DOWN (the connect-first
link stays UP); a list fetched earlier is freed before host_open checks it; every HOST press logs one MPHOST row in every image; FIND MATCH and LOCAL (LAN) with CROSSPLAY PC have
no HOST row (Gouache 2026-11-30). The wait runs in a host harness (tests/mp_host_wait_test.c, real menu.c); the rest is pinned as text.
Run: python -m unittest tests.test_mp_host_483"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def read(p):
    return (ROOT / p).read_text(encoding="utf-8")


def block(text, start, end):
    a = text.index(start)
    return text[a:text.index(end, a)]


def open_conditions(text, at):
    """The #if conditions still open at offset at (a small preprocessor stack)."""
    stack = []
    for line in text[:at].splitlines():
        t = line.strip()
        if t.startswith("#if"):
            stack.append(t)
        elif t.startswith("#endif") and stack:
            stack.pop()
    return stack


class HeldStart(unittest.TestCase):
    @unittest.skipIf(CC is None, "no host C compiler")
    def test_held_start_presses_again_with_the_link_up_and_gives_up_with_a_reason(self):
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "mp_host_wait.exe"
            subprocess.run([CC, "-std=c11", "-fasm", "-O2", "-DDCE_MULTIPLAYER=1", "-Wundef", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                            "-I", str(ROOT / "third_party" / "SH4DER-PVR" / "third_party" / "sh4zam" / "include"), str(ROOT / "tests" / "mp_host_wait_test.c"),
                            *(str(ROOT / "src" / n) for n in ("menu.c", "lang.c", "controls.c", "map.c")), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("mp_host_wait: 0 failures", run.stdout)


class Wiring(unittest.TestCase):
    def test_host_open_frees_a_fetched_list_before_it_checks(self):
        host = block(read("src/net/menu_net.c"), "static int host_open(menu_t *m) {", "\n}\n")
        self.assertIn("directory_runtime_cancel();directory_runtime_poll();", host)
        self.assertLess(host.index("directory_runtime_poll()"), host.index("directory_runtime_drained()"))

    def test_every_refusal_and_start_logs_one_row_in_every_image(self):
        net = read("src/net/menu_net.c")
        refused = block(net, "static int host_refused(", "\n")
        self.assertIn('printf("MPHOST refused kind=%s why=%s\\n"', refused)
        start = net.index("int menu_net_host(menu_t *m) {")
        host = net[start:net.index("\n}\n", net.index("static int host_open(menu_t *m) {"))]
        for why in ("pc_hosting", "preparing", "workers", "closing", "setup", "native", "lobby"):
            self.assertIn(f'"{why}"', host, why)
        self.assertIn('printf("MPHOST start kind=%s', host)
        # release images too: neither row sits inside a SERIAL_VERBOSE block
        for marker in ("static int host_refused(", 'printf("MPHOST start kind=%s'):
            self.assertFalse(any("SERIAL_VERBOSE" in c for c in open_conditions(net, net.index(marker))), marker)
        menu = read("src/menu.c")
        self.assertIn('menu_net_host_refused(m, "pc_hosting"); return MENU_SILENT; }', menu)
        self.assertIn('menu_net_host_refused(m, "workers_timeout")', menu)

    def test_the_held_start_does_not_wait_for_the_link_to_go_down(self):
        menu = read("src/menu.c")
        wait = block(menu, "if (m->mp_start_wait == 3 && menu_net_host_ready) {", "    if (m->mp_start_wait && m->mp_start_wait != 3 && !m->mp_net.busy) {")
        self.assertNotIn("busy", wait.split("\n", 1)[1])
        self.assertIn("MP_HOST_WAIT_MS", wait)
        self.assertIn("#define MP_HOST_WAIT_MS NET_CLOSE_WAIT_MS", menu)

    def test_no_host_row_where_this_build_cannot_host(self):   # Gouache 11-30: row gone, not faint (FIND MATCH, and LOCAL (LAN) with CROSSPLAY PC)
        head = read("src/menu.h")
        last = block(head, "static inline int menu_mp_kind_last(const menu_t *m) {", "\n}\n")
        self.assertIn("return menu_mp_crossplay_on(m) ? MP_KIND_JOIN : MP_KIND_HOST;", last)
        draw = read("src/menu_draw.c")
        kind = block(draw, "static void page_mp_kind(page_t *p, const menu_t *m) {", "\n}\n")
        self.assertIn('if (last == MP_KIND_HOST) list_row_ex(p, MP_KIND_HOST - first, "HOST"', kind)
        self.assertNotIn("PC hosting: not in this build.", draw)
        menu = read("src/menu.c")
        self.assertIn("kind_rows = kind_last + 1 - kind_first;", menu)
        self.assertIn("m->mp_kind_row = (uint8_t)menu_mp_kind_last(m); }", menu)


if __name__ == "__main__":
    unittest.main()

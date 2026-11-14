"""Networking review C5 / E-2 (2026-11-09): a running ONLINE SETUP closes the link it opened on cancel and on failure; a finished setup hands it on.

The real link block of src/net/directory_console_kos.c (open_link, close_opened_link, release, directory_console_cancel) is compiled against stubs of
net_link_open / net_link_close and the console object. A cancel or a failed setup closes the link the console opened; a finished setup hands
it on: no later B or d-pad cancel from the list, the lobby or the setup page closes it (networking review 21, 2026-11-10). Source gates pin the
poll wiring."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))

HARNESS = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct { void *thread; volatile int cancel, done; } console_t;
static console_t *c;
static int open_result, opens, closes;
int net_link_open(uint16_t port, const void *ip) { (void)port; (void)ip; opens++; return open_result; }
void net_link_close(void) { closes++; }
static void thd_join(void *t, void **r) { (void)t; (void)r; }
static void mbedtls_platform_zeroize(void *p, size_t n) { memset(p, 0, n); }
BLOCK
#define CHECK(x) do { if (!(x)) { printf("failed line %d: %s\n", __LINE__, #x); return 1; } } while (0)
static void new_console(void) { c = calloc(1, sizeof *c); }
/* poll(): the setup's worker ended (done); the same rule as directory_console_poll: a finished setup hands its link on */
static void poll_done(int result, int cancelled) { release(); if (cancelled || result) close_opened_link(); else link_opened = 0; }
/* menu_online_cancel(): what a B or any d-pad press on a menu screen does to the console (menu.c line 906) */
static void menu_cancel(void) { directory_console_cancel(); }
int main(void) {
    /* 1. the console opens the link; B (cancel) with no worker closes it */
    open_result = 0; new_console();
    CHECK(open_link() == 0 && opens == 1 && link_opened == 1 && closes == 0);
    directory_console_cancel();
    CHECK(closes == 1 && link_opened == 0 && c == NULL);
    /* 2. the open refused: nothing opened, nothing to close */
    open_result = -1; new_console();
    CHECK(open_link() == -1 && link_opened == 0);
    directory_console_cancel();
    CHECK(closes == 1);
    /* 3. a setup that succeeded: the link is handed on; a later B or d-pad cancel does not close it */
    open_result = 0; new_console();
    CHECK(open_link() == 0);
    poll_done(0, 0);
    CHECK(closes == 1 && link_opened == 0 && c == NULL);
    menu_cancel();
    CHECK(closes == 1);
    /* 4. no link opened by the console (already up from another flow): B leaves it alone */
    new_console();
    menu_cancel();
    CHECK(closes == 1);
    /* 5. a worker still running at B: nothing closes until the worker is joined; the poll then closes it */
    open_result = 0; new_console();
    CHECK(open_link() == 0);
    c->thread = (void *)c;
    directory_console_cancel();
    CHECK(c != NULL && c->cancel == 1 && closes == 1 && link_opened == 1);
    c->thread = NULL;
    poll_done(0, 1);
    CHECK(closes == 2 && link_opened == 0);
    /* 6. a setup that fails after the open: the link goes with it */
    open_result = 0; new_console();
    CHECK(open_link() == 0);
    poll_done(-1, 0);
    CHECK(closes == 3 && link_opened == 0);
    /* 7. FIND MATCH (the browse screen): the console's setup handed its link on, then d-pad presses and B on the list: the list keeps its link */
    open_result = 0; new_console();
    CHECK(open_link() == 0);
    poll_done(0, 0);
    for (int press = 0; press < 5; press++) menu_cancel();
    CHECK(closes == 3 && link_opened == 0);
    /* 8. host lobby: the link is already up from the lobby (open not called by the console), a setup run and B / d-pad cancels: the lobby keeps it */
    new_console();
    poll_done(0, 0);
    for (int press = 0; press < 5; press++) menu_cancel();
    CHECK(closes == 3 && link_opened == 0);
    /* 9. a second setup on the page after a finished one: its own open closes on its own cancel only */
    open_result = 0; new_console();
    CHECK(open_link() == 0);
    menu_cancel();
    CHECK(closes == 4 && link_opened == 0);
    puts("console link close: PASS");
    return 0;
}
'''


class ConsoleLinkClose(unittest.TestCase):
    def test_poll_wiring(self):
        source = (ROOT / "src/net/directory_console_kos.c").read_text(encoding="utf-8")
        self.assertIn("if(net_link_state()==NET_L_DOWN){if(open_link()<0)fail(DWHY_NO_NETWORK,\"link-open\");return 0;}", source)
        self.assertIn("if(cancelled||result)close_opened_link();", source)
        self.assertIn("else link_opened=0;", source)
        self.assertIn("static void fail(uint8_t why,const char *step){try_row(step,-1);release();close_opened_link();directory_setup_fail(DSET_SETUP_FAILED,why);}", source)   # #339: the reason is held
        self.assertIn("if(!c)return;", source)
        self.assertNotIn("net_link_open(0,NULL)<0)fail", source)

    def test_link_block_behaviour(self):
        if not CC:
            self.skipTest("requires host C compiler")
        source = (ROOT / "src/net/directory_console_kos.c").read_text(encoding="utf-8")
        begin = source.index("static uint8_t link_opened;")
        end = source.index("static void passive_step(void) {", begin)
        block = source[begin:end]
        harness = HARNESS.replace("BLOCK", block)
        with tempfile.TemporaryDirectory(prefix="console-link-close-") as tmp:
            src = Path(tmp) / "test.c"
            src.write_text(harness, encoding="utf-8")
            exe = Path(tmp) / "test.exe"
            build = subprocess.run([CC, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", str(src), "-o", str(exe)],
                                   text=True, capture_output=True, timeout=60)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], text=True, capture_output=True, timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("console link close: PASS", run.stdout)


if __name__ == "__main__":
    unittest.main()

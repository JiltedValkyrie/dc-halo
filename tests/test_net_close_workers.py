"""Security review S2-1 (2026-11-09): the link close never frees the KOS stack while a worker thread is inside a socket call.

The real close code of src/net/net_kos.c (net struct, the close section, net_link_state, net_link_close) is compiled against KOS stubs. Workers are
real threads blocked inside a mocked call; net_shutdown / ppp_shutdown fail the run if a worker is inside one when they run.
"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def _section(source, begin_marker, end_marker):
    begin = source.index(begin_marker)
    end = source.index(end_marker, begin)
    return source[begin:end]


def _function(source, signature):
    begin = source.index(signature)
    end = source.index("\n}\n", begin) + 3
    return source[begin:end]


HARNESS = r'''
#define _DEFAULT_SOURCE
#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "dce_mem.h"
enum { NET_L_DOWN, NET_L_STARTING, NET_L_UP, NET_L_FAILED, NET_L_CLOSING };
enum { NET_E_NONE, NET_E_NO_ADAPTER, NET_E_LINK_LOST = 8, NET_E_NOMEM = 9 };
enum { NET_LINK_NONE, NET_LINK_BBA, NET_LINK_MODEM };
enum { PPP_PHASE_DEAD = 1 };
#define NET_PORT_CLIENT 5151
#define PRIO_DEFAULT 10
#define NET_WORK_STACK (16 * 1024)
#define NET_WORK_PRIO (PRIO_DEFAULT + 1)
#define NET_OPEN_MIN_FREE (192 * 1024)
typedef int tid_t;
typedef struct { int dummy; } kthread_t;
typedef struct { bool create_detached; size_t stack_size; int prio; const char *label; } kthread_attr_t;
typedef struct { uint32_t ip, netmask, gateway; } net_static_t;
typedef struct netif { int (*if_tx)(struct netif *, const uint8_t *, int, int); } netif_t;
static netif_t *net_bba_tx_dev;
static int (*net_bba_tx_real)(netif_t *, const uint8_t *, int, int);
static kthread_t *net_game_thread, game_thread, a_thread;
static kthread_t *thd_get_current(void) { return &game_thread; }

/* ---- workers: real threads; "inside" while blocked in a mocked socket call ---- */
static pthread_mutex_t wm = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wc = PTHREAD_COND_INITIALIZER;
static volatile int inside, alive[2], release_call[2], entered[2];
static pthread_t worker_thread[2];
static void *worker(void *arg) {
    const int i = (int)(intptr_t)arg;
    pthread_mutex_lock(&wm);
    inside++; entered[i] = 1; pthread_cond_broadcast(&wc);
    while (!release_call[i]) pthread_cond_wait(&wc, &wm);   /* blocked in recv / DNS / TLS */
    inside--;
    pthread_mutex_unlock(&wm);
    __sync_synchronize();
    alive[i] = 0;   /* the thread is ending: nothing of it touches the stack any more */
    return NULL;
}
static void start_worker(int i) {
    alive[i] = 1; release_call[i] = 0; entered[i] = 0;
    pthread_create(&worker_thread[i], NULL, worker, (void *)(intptr_t)i);
    pthread_mutex_lock(&wm); while (!entered[i]) pthread_cond_wait(&wc, &wm); pthread_mutex_unlock(&wm);
}
static void end_worker(int i) {
    pthread_mutex_lock(&wm); release_call[i] = 1; pthread_cond_broadcast(&wc); pthread_mutex_unlock(&wm);
    pthread_join(worker_thread[i], NULL);
}
static int inside_now(void) { pthread_mutex_lock(&wm); const int n = inside; pthread_mutex_unlock(&wm); return n; }
/* ---- KOS stubs ---- */
static int violations, net_shutdowns, ppp_shutdowns, drops, hangups, closes, ppp_dead;
static int modem_connected, modem_connecting, defer_up, up_type;
static void *(*pending_fn)(void *);
static void net_shutdown(void) { net_shutdowns++; if (inside_now()) { violations++; printf("net_shutdown with %d worker(s) inside a call\n", inside_now()); } }
static void ppp_shutdown(void) { ppp_shutdowns++; if (inside_now()) { violations++; printf("ppp_shutdown with a worker inside a call\n"); } }
static int _ppp_enter_phase(int p) { (void)p; ppp_dead++; return 0; }
static int modem_is_connected(void) { return modem_connected; }
static int modem_is_connecting(void) { return modem_connecting; }
static int tx_pending, tx_rate, hangup_pending = -1;   /* the modem's send ring: bytes left, bytes the line takes in 10 ms */
static void modem_disconnect(void) { hangups++; hangup_pending = tx_pending; modem_connected = 0; }
static void modem_shutdown(void) {}
void modemDropLine(void) { drops++; modem_connected = modem_connecting = 0; }
static int close_fd(int fd) { (void)fd; closes++; return 0; }
#define close close_fd
static uint32_t clock_ms = 1000;
uint32_t net_link_ms(void) { return clock_ms; }
static size_t net_free_ram(void) { return 4u << 20; }
void net_aux_close(void) {}
void net_lan_close(void) {}
static void thd_join(kthread_t *t, void **r) { (void)t; if (r) *r = NULL; }
static int net_modem_tx_pending(void) { return tx_pending; }
static void thd_sleep(int ms) { clock_ms += (uint32_t)ms; tx_pending = tx_pending > tx_rate ? tx_pending - tx_rate : 0; }
static void *net_up_main(void *arg);
static kthread_t *thd_create_ex(const kthread_attr_t *a, void *(*fn)(void *), void *arg) {
    if (defer_up && !strcmp(a->label, "net-up")) { pending_fn = fn; return &a_thread; }
    fn(arg);   /* the work thread, run to its end at once */
    return &a_thread;
}

NET_STRUCT

static void *net_up_main(void *arg) {
    (void)arg;
    net.type = up_type; net.net_on = 1; net.sock = 7; net.t_up = clock_ms; net.free_up = net_free_ram();
    if (up_type == NET_LINK_MODEM) { net.modem_on = 1; net.ppp_on = 1; modem_connected = 1; }
    net.state = NET_L_UP; net.work_done = 1;
    return NULL;
}

CLOSE_SECTION
CLOSE_FN

/* drained = no thread (as the modules' own tests: job freed after its join) */
int directory_runtime_drained(void) { return !alive[0]; }
int xp_route_drained(void) { return !alive[1]; }
int directory_publish_drained(void) { return 1; }
int directory_setup_drained(void) { return 1; }
int directory_relay_drained(void) { return 1; }
int crossplay_provider_drained(void) { return 1; }
int directory_console_active(void) { return 0; }

#define CHECK(x) do { if(!(x)) { printf("failed line %d: %s\n", __LINE__, #x); return 1; } } while (0)
static int poll_until_down(void) { int st = NET_L_CLOSING; for (int i = 0; i < 8 && st != NET_L_DOWN; i++) st = net_link_state(); return st; }
static int open_up(int type) {
    up_type = type;
    if (net_link_open(0, NULL) != 0) return -1;
    return net_link_state();
}

int main(void) {
    /* 1. BBA, a list worker blocked in a call at DISCONNECT: the player sees DOWN at once, the stack waits for the worker. */
    CHECK(open_up(NET_LINK_BBA) == NET_L_UP);
    start_worker(0);
    net_link_close();
    CHECK(violations == 0 && net_shutdowns == 0);
    CHECK(net_link_state() == NET_L_CLOSING);   /* parked: CLOSING, not DOWN (networking C11) */
    CHECK(net_link_open(0, NULL) == -1);        /* the old stack is not freed yet */
    for (int i = 0; i < 100; i++) { clock_ms += 100; CHECK(net_link_state() == NET_L_CLOSING); }
    CHECK(net_shutdowns == 0 && violations == 0);
    end_worker(0);
    CHECK(poll_until_down() == NET_L_DOWN);
    CHECK(net_shutdowns == 1 && violations == 0);
    /* reopens after the free */
    CHECK(open_up(NET_LINK_BBA) == NET_L_UP);
    net_link_close();
    CHECK(poll_until_down() == NET_L_DOWN && net_shutdowns == 2 && violations == 0);   /* no worker: the close frees at once, as before */

    /* 2. Modem, the route worker inside a call: the line drops at once (the owner's "it never hung up"), libppp and the stack wait. */
    CHECK(open_up(NET_LINK_MODEM) == NET_L_UP);
    start_worker(1);
    const int sd = net_shutdowns, pd = ppp_shutdowns;
    net_link_close();
    CHECK(drops == 1 && !modem_connected);
    CHECK(net_shutdowns == sd && ppp_shutdowns == pd && violations == 0);
    CHECK(net_link_state() == NET_L_CLOSING);
    end_worker(1);
    CHECK(poll_until_down() == NET_L_DOWN);
    CHECK(net_shutdowns == sd + 1 && ppp_shutdowns == pd + 1 && violations == 0);

    /* 3. A close asked during the bring-up, two workers alive when it completes: parked until both have ended. */
    defer_up = 1; up_type = NET_LINK_BBA;
    CHECK(net_link_open(0, NULL) == 0 && net_link_state() == NET_L_STARTING);
    start_worker(0); start_worker(1);
    net_link_close();
    pending_fn(NULL);   /* the bring-up ends */
    CHECK(net_link_state() == NET_L_CLOSING);
    CHECK(net_shutdowns == sd + 1 && violations == 0);
    end_worker(0);
    CHECK(net_link_state() == NET_L_CLOSING && net_shutdowns == sd + 1 && violations == 0);   /* one still inside */
    end_worker(1);
    CHECK(poll_until_down() == NET_L_DOWN && net_shutdowns == sd + 2 && violations == 0);
    defer_up = 0;
    CHECK(open_up(NET_LINK_BBA) == NET_L_UP);
    net_link_close(); CHECK(poll_until_down() == NET_L_DOWN && violations == 0);
    /* 4. F-XP-POSTGAME-EXIT (hardware 11-09): an orderly modem close puts what is in the send ring (the tunnel's BYE) on the line before the
     * hang-up; a ring that stops moving waits at most NET_MODEM_DRAIN_MS; the BBA never waits. */
    {
        CHECK(open_up(NET_LINK_MODEM) == NET_L_UP);
        tx_pending = 300; tx_rate = 30;
        uint32_t t0 = clock_ms; int h = hangups;
        net_link_close(); CHECK(poll_until_down() == NET_L_DOWN && violations == 0);
        CHECK(hangups == h + 1 && hangup_pending == 0 && clock_ms - t0 < NET_MODEM_DRAIN_MS);
        CHECK(open_up(NET_LINK_MODEM) == NET_L_UP);
        tx_pending = 300; tx_rate = 0;
        t0 = clock_ms; h = hangups;
        net_link_close(); CHECK(poll_until_down() == NET_L_DOWN && violations == 0);
        CHECK(hangups == h + 1 && hangup_pending == 300);
        CHECK(clock_ms - t0 >= NET_MODEM_DRAIN_MS && clock_ms - t0 <= NET_MODEM_DRAIN_MS + NET_MODEM_DRAIN_TAIL_MS + 10u);
        tx_pending = 0;
        CHECK(open_up(NET_LINK_BBA) == NET_L_UP);
        t0 = clock_ms; net_link_close(); CHECK(poll_until_down() == NET_L_DOWN && clock_ms == t0);
    }
    puts("net close workers: PASS");
    return 0;
}
'''


class NetCloseWorkers(unittest.TestCase):
    def test_source_gates_every_close(self):
        source = (ROOT / "src/net/net_kos.c").read_text(encoding="utf-8")
        state = _function(source, "int net_link_state(void) {")
        close = _function(source, "void net_link_close(void) {")
        # every close path goes through the worker gate; the stack free (net_close_start) runs only when idle
        self.assertIn("net_close_or_park();", close)
        self.assertIn("net_close_or_park();", state)
        self.assertIn("if (net_workers_idle()) { net.parked = 0; net_close_start(); return net.state; }", state)
        self.assertIn("return NET_L_CLOSING;", state)   # parked reads CLOSING, never DOWN (C11)
        self.assertIn("return net.parked ? NET_L_CLOSING : net.state;", state)
        self.assertIn("if (net.state != NET_L_DOWN || net.parked) return -1;", source)
        for name in ("directory_runtime_drained", "directory_publish_drained", "directory_setup_drained", "directory_relay_drained",
                     "crossplay_provider_drained", "xp_route_drained", "directory_console_active"):
            self.assertIn("extern int %s(void) __attribute__((weak));" % name, source)

    def test_no_stack_free_while_a_worker_is_inside_a_call(self):
        if not CC:
            self.skipTest("requires host compiler")
        source = (ROOT / "src/net/net_kos.c").read_text(encoding="utf-8")
        struct = _section(source, "static struct {\n    volatile int state;", "uint32_t net_link_ms(void)")
        close_section = _section(source, "/* ---- Close (work thread) ---- */", "#if NET_MODEM_DIAG\nconst char *net_link_modem_row")
        close_fn = _function(source, "void net_link_close(void) {")
        harness = HARNESS.replace("NET_STRUCT", struct).replace("CLOSE_SECTION", close_section).replace("CLOSE_FN", close_fn)
        with tempfile.TemporaryDirectory(prefix="net-close-workers-") as tmp:
            c = Path(tmp) / "test.c"
            c.write_text(harness, encoding="utf-8")
            exe = Path(tmp) / "test.exe"
            build = subprocess.run([CC, "-std=c11", "-O1", "-Wall", "-Wno-unused-function", "-pthread", "-I", str(ROOT / "src"), str(c), "-o", str(exe)],
                                   text=True, capture_output=True, timeout=60)
            self.assertEqual(build.returncode, 0, build.stderr)
            run = subprocess.run([str(exe)], text=True, capture_output=True, timeout=30)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("net close workers: PASS", run.stdout)


if __name__ == "__main__":
    unittest.main()

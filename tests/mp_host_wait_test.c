/* #483 (b25: HOST did nothing): a host START held for the last link's workers (mp_start_wait 3) presses again once menu_net_host_ready says the workers are done, with
 * the link still UP (F-NET-CONNECT-FIRST holds it, so mp_net.busy never clears), and gives up with a reason after the bound. Real menu.c, the network side stubbed.
 * Built with -DDCE_MULTIPLAYER=1 by tests/test_mp_host_483.py. */
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "map_mp.h"
#include "menu_mp_opt.h"
#include "exec_hop.h"

static int failures, hosts, ready, host_result, refusals;
static char last_why[32];
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

void menu_net_tick(menu_t *m) { m->mp_net.busy = 1; m->mp_net.held = 1; }   /* the held UP link: busy every frame */
int menu_net_host(menu_t *m) { (void)m; hosts++; return ready ? host_result : -1; }
int menu_net_host_ready(void) { return ready; }
void menu_net_host_refused(const menu_t *m, const char *why) { (void)m; refusals++; snprintf(last_why, sizeof last_why, "%s", why); }

static uint64_t now = 1000;
static void frame(menu_t *m, unsigned key, unsigned ms) { menu_update(m, key, now += ms); }
static void press(menu_t *m, unsigned key) { frame(m, 0, 20); frame(m, key, 20); }

static void set_up(menu_t *m) {
    menu_init(m);
    m->page = PAGE_MP; m->mp_kind = MP_KIND_LAN; m->mp_row = MP_ROW_START;
    hosts = refusals = 0; ready = 0; host_result = 0; last_why[0] = 0; m->load_error[0] = 0;
}

int main(void) {
    static menu_t m;
    set_up(&m);
    CHECK(menu_mp_net_rules(&m));   /* the default match is one the network carries: START goes to menu_net_host */
    press(&m, INPUT_ACCEPT);
    CHECK(hosts == 1 && m.mp_start_wait == 3 && m.page == PAGE_MP && !m.load_error[0]);   /* workers not done: held, no popup */
    for (int i = 0; i < 50; i++) frame(&m, 0, 20);   /* 1 s, the link UP all along */
    CHECK(hosts == 1 && m.mp_start_wait == 3);
    ready = 1;
    frame(&m, 0, 20);
    CHECK(hosts == 2 && m.mp_start_wait == 0 && m.page == PAGE_MP_HOST);   /* the workers are done: the START presses again with the link still UP (b25 waited for DOWN, forever) */

    set_up(&m);
    press(&m, INPUT_ACCEPT);
    CHECK(m.mp_start_wait == 3);
    for (int i = 0; i < 380; i++) frame(&m, 0, 20);   /* 7.6 s: inside the bound */
    CHECK(m.mp_start_wait == 3 && !m.load_error[0] && refusals == 0);
    for (int i = 0; i < 30; i++) frame(&m, 0, 20);    /* past 8 s */
    CHECK(m.mp_start_wait == 0 && m.load_error[0] && refusals == 1 && !strcmp(last_why, "workers_timeout") && m.page == PAGE_MP);   /* a reason, and one MPHOST row */

    set_up(&m);
    press(&m, INPUT_ACCEPT);
    CHECK(m.mp_start_wait == 3);
    press(&m, INPUT_BACK);   /* B on SET UP MATCH: the held START is off */
    ready = 1;
    frame(&m, 0, 20);
    CHECK(m.mp_start_wait == 0 && hosts == 1 && m.page != PAGE_MP_HOST);

    printf("mp_host_wait: %d failures\n", failures);
    return failures != 0;
}

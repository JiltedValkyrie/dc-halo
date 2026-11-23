/* Networking review E-1 (2026-11-09): RENEW NOW on a READY card (MULTIPLAYER > ONLINE SETUP's one row) runs the signed-time sync, as a DSET_RENEW card
 * does. It was a silent re-check: the session disarmed, the check read READY again, no sync ran. Built with the real src/net/menu_net.c over the
 * directory mock (tests/test_online_renew.py): the menu's own key path is not used, so this pins menu_online_act itself. */
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "net/directory_setup.h"
#include "net_mock.h"
#include "mp_data.h"

extern void directory_mock_setup(unsigned state, unsigned delay);
extern int directory_mock_console_begun[2], directory_mock_console_hosting, directory_mock_disarmed;
void menu_online_open(menu_t *m);
void menu_online_act(menu_t *m);
void menu_online_cancel(void);
void menu_net_tick(menu_t *m);

static int failures;
int mp_data_begin(int map) { (void)map; return 0; }
int mp_data_poll(mp_data_result_t *out) { (void)out; return 0; }
void mp_data_cancel(void) {}
uint32_t mp_data_build(void) { return 1u; }   /* menu_net.c's LOCAL (LAN) list reads them (F-DC-HOST-BBA-LIST) */
uint32_t mp_data_map_crc(int map) { (void)map; return 1u; }
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static menu_t m;
static void tick(unsigned n) { for (unsigned i = 0; i < n; i++) menu_net_tick(&m); }

int main(void) {
    /* a READY card (set up): the page opens, then the row's action */
    directory_mock_setup(DSET_READY, 0);
    menu_online_open(&m);
    tick(20);
    CHECK(menu_online_view()->state == DSET_READY);
    const int started = directory_mock_console_begun[0];
    const int disarmed = directory_mock_disarmed;
    menu_online_act(&m);
    CHECK(directory_mock_console_begun[0] == started + 1);      /* the sync starts: no gather */
    CHECK(directory_mock_console_hosting == 0);
    CHECK(directory_mock_disarmed == disarmed + 1);             /* the session is disarmed first: the sync runs */
    CHECK(menu_online_view()->state == DSET_CONNECTING);
    tick(20);                                                   /* the mock's sync finishes; the check reads the card again */
    CHECK(menu_online_view()->state == DSET_READY);
    /* a second press while the sync runs does not start another one */
    menu_online_act(&m);
    const int once = directory_mock_console_begun[0];
    menu_online_act(&m);
    CHECK(directory_mock_console_begun[0] == once);
    tick(20);
    menu_online_cancel();
    if (!failures) printf("online renew: PASS\n");
    printf("online renew: %d failures\n", failures);
    return failures != 0;
}

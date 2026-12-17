/* src/net_limits.h: who fits a match. User rule 2026-11-05: any modem in the match applies the dial-up limits, 4 players no vehicles or 2 with; bots count. */
#include <stdio.h>
#include "net_limits.h"
static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
enum { B = NET_LINK_BBA, M = NET_LINK_MODEM, D = NET_LIMIT_DIALUP, V = NET_LIMIT_VEHICLES, O = NET_LIMIT_ONE_V_ONE };
int main(void) {
    /* totals */
    CHECK(net_limit_total(0) == NET_MAX_PLAYERS && net_limit_total(V) == NET_MAX_PLAYERS);
    CHECK(net_limit_total(D) == 4 && net_limit_total(D | V) == 2);
    /* consoles */
    CHECK(net_limit_humans(B, 0) == NET_MAX_HUMANS);
    CHECK(net_limit_humans(B, D) == 4 && net_limit_humans(B, D | V) == 2);
    CHECK(net_limit_humans(M, D) == 2 && net_limit_humans(M, D | V) == 2);
    /* one modem anywhere is the mode */
    CHECK(net_limit_flags(B, 0, 0) == 0 && net_limit_flags(B, 0, 1) == V);
    for (int set = 0; set < 5; set++) { const unsigned f = net_limit_flags(M, 1, 1 + set); CHECK((f & NET_LIMIT_LISTING_MASK) == (D | V) && net_limit_vehicle_set(f) == (unsigned)set && net_limit_total(f) == 2u); }   /* bit 5 never leaks into the set or the listing */
    CHECK(net_limit_flags(B, 1, 0) == D && net_limit_flags(M, 0, 0) == (D | O) && net_limit_flags(M, 1, 1) == (D | V | O));
    /* BBA lobby: a modem joiner with room gets in and the mode applies */
    CHECK(net_limit_admit(B, 1, M, 0) && net_limit_admit(B, 2, M, 0) && net_limit_admit(B, 3, M, 0));
    CHECK(!net_limit_admit(B, 4, B, 0) && !net_limit_admit(B, 4, M, 0));
    /* vehicles on: with 2 consoles here a modem joiner is refused, a broadband one is not */
    CHECK(!net_limit_admit(B, 2, M, V) && net_limit_admit(B, 2, B, V) && net_limit_admit(B, 1, M, V));
    /* the mode is on: a broadband joiner meets the same limit */
    CHECK(net_limit_admit(B, 3, B, D) && !net_limit_admit(B, 4, B, D) && !net_limit_admit(B, 2, B, D | V));
    /* a modem host takes one guest, whoever it is */
    CHECK(net_limit_admit(M, 1, B, D) && net_limit_admit(M, 1, M, D) && !net_limit_admit(M, 2, B, D) && !net_limit_admit(M, 2, M, D));
    /* F-DC-HOST-BBA-LIST: a modem host's room is 1 vs 1: two players of any kind, no bots, even without vehicles */
    CHECK(net_limit_total(D | O) == 2 && net_limit_total(O) == 2 && net_limit_humans(M, D | O) == 2);
    CHECK(net_limit_bots(6, 1, D | O) == 1 && net_limit_bots(6, 2, D | O) == 0 && net_limit_bots(0, 1, D | O) == 0);   /* the menu asks for 0 bots; the cap still holds if it did not */
    CHECK(net_limit_vehicle_set(D | V | O) == 0u && net_limit_vehicle_set(O) == 0u);
    CHECK((NET_LIMIT_LISTING_MASK & O) == 0);
    /* a BBA host takes a modem player only with ALLOW MODEM; a modem host takes whoever it is */
    CHECK(net_limit_modem_ok(B, B, 0) && net_limit_modem_ok(B, M, 1) && !net_limit_modem_ok(B, M, 0));
    CHECK(net_limit_modem_ok(M, M, 0) && net_limit_modem_ok(M, B, 0));
    /* ALLOW MODEM on: the dial-up limits from the start, with the host's own count (4 players, none of them vehicles) */
    CHECK(net_limit_total(net_limit_flags(B, 1, 0)) == 4 && net_limit_humans(B, net_limit_flags(B, 1, 0)) == 4 && net_limit_bots(6, 2, net_limit_flags(B, 1, 0)) == 2);
    /* bots are trimmed so the total stays inside; they count */
    CHECK(net_limit_bots(6, 2, 0) == 6 && net_limit_bots(7, 4, 0) == 4 && net_limit_bots(0, 4, 0) == 0);
    CHECK(net_limit_bots(6, 2, D) == 2 && net_limit_bots(1, 2, D) == 1 && net_limit_bots(6, 4, D) == 0);
    CHECK(net_limit_bots(6, 2, D | V) == 0 && net_limit_bots(6, 1, D | V) == 1);
    /* what a modem client sees in the listing */
    CHECK(net_limit_row_open(1, 4, 0, B) && net_limit_row_open(3, 4, 0, B) && !net_limit_row_open(4, 4, 0, B));
    CHECK(net_limit_row_open(3, 4, 0, M) && !net_limit_row_open(4, 4, 0, M));
    CHECK(net_limit_row_open(1, 2, D, M) && !net_limit_row_open(2, 2, D, M));
    CHECK(net_limit_row_open(1, 4, V, M) && !net_limit_row_open(2, 4, V, M) && net_limit_row_open(2, 4, V, B));
    /* every case that gets in stays inside the rule, at every size */
    for (int host = B; host <= M; host++) for (unsigned f = 0; f < 4; f++) {
        if (host == M && !(f & D)) continue;
        for (unsigned h = 1; h <= NET_MAX_HUMANS; h++) for (int joiner = B; joiner <= M; joiner++) {
            if (!net_limit_admit(host, h, joiner, f)) continue;
            const unsigned after = f | (joiner == M ? D : 0u), humans = h + 1u;
            CHECK(humans <= net_limit_humans(host, after));
            CHECK(humans + net_limit_bots(NET_MAX_PLAYERS, humans, after) <= net_limit_total(after));
        }
    }
    /* a W5500 host: 8 players at most; a W5500 client: rooms of 16 at most; a BBA keeps its limits */
    CHECK(net_limit_w5500_host(32, 1) == 8 && net_limit_w5500_host(6, 1) == 6 && net_limit_w5500_host(32, 0) == 32);
    CHECK(net_limit_w5500_room_ok(16, 1) && !net_limit_w5500_room_ok(17, 1) && net_limit_w5500_room_ok(32, 0));
    printf("net_limits: %d failures\n", failures);
    return failures != 0;
}

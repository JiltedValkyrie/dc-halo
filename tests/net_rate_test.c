/* Cadence/budget policy only. A mock modem is not physical DreamPi evidence. */
#include <stdio.h>
#include "net_rate.h"
static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)

static void rates(int local, int peer, unsigned hosts, unsigned guests) {
    net_rate_t h, g; net_rate_reset(&h); net_rate_reset(&g);
    unsigned nh = 0, ng = 0;
    for (uint32_t tick = 0; tick < 300; tick++) {
        nh += (unsigned)net_rate_due(&h, NET_ROLE_HOST, local, peer, tick);
        ng += (unsigned)net_rate_due(&g, NET_ROLE_GUEST, local, peer, tick);
        CHECK(!net_rate_due(&h, NET_ROLE_HOST, local, peer, tick));
        CHECK(!net_rate_due(&g, NET_ROLE_GUEST, local, peer, tick));
    }
    CHECK(nh == hosts && ng == guests);
    if (local != NET_LINK_BBA || peer != NET_LINK_BBA) {
        CHECK((nh * 88 + ng * 38) / 10 == 1450); /* bytes/s, codecs + session headers */
        CHECK((nh * 116 + ng * 66) / 10 == 2150); /* adds IPv4/UDP, excludes PPP/control/events */
    }
}

int main(void) {
    rates(NET_LINK_BBA, NET_LINK_BBA, 300, 300);
    rates(NET_LINK_MODEM, NET_LINK_MODEM, 100, 150);
    rates(NET_LINK_BBA, NET_LINK_MODEM, 100, 150);
    rates(NET_LINK_MODEM, NET_LINK_BBA, 100, 150);
    rates(NET_LINK_BBA, NET_LINK_NONE, 100, 150);
    net_rate_t r; net_rate_reset(&r);
    CHECK(net_rate_due(&r, NET_ROLE_HOST, NET_LINK_MODEM, NET_LINK_BBA, 0xFFFFFFFEu));
    CHECK(!net_rate_due(&r, NET_ROLE_HOST, NET_LINK_MODEM, NET_LINK_BBA, 0));
    CHECK(net_rate_due(&r, NET_ROLE_HOST, NET_LINK_MODEM, NET_LINK_BBA, 1));
    CHECK(!net_rate_due(&r, NET_ROLE_HOST, NET_LINK_MODEM, NET_LINK_BBA, 0)); /* stale tick */
    CHECK(net_rate_due(&r, NET_ROLE_HOST, NET_LINK_MODEM, NET_LINK_BBA, 300)); /* long stall: one send */
    CHECK(!net_rate_due(&r, NET_ROLE_HOST, NET_LINK_MODEM, NET_LINK_BBA, 300));
    net_rate_reset(&r);
    CHECK(net_rate_due(&r, NET_ROLE_HOST, NET_LINK_MODEM, NET_LINK_BBA, 0)); /* new match */
    CHECK(!net_rate_due(&r, 0, NET_LINK_BBA, NET_LINK_BBA, 1));
    printf("net_rate: %d failures\n", failures);
    return failures != 0;
}

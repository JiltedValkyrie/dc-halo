/* Parser fuzz: truncated packets, flipped length and count fields, random bytes. Each parser must refuse or succeed, never read past the buffer
 * (ASAN + UBSAN in tests/test_net_parse_fuzz.py). Fixed seed: a failure repeats. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "net/copyleft/opence_distributed.h"
#include "net_proto.h"
#include "net_snap.h"
#include "net_input.h"
#include "net_roster.h"

static uint32_t seed = 0x1234abcd;
static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }

/* An exact-size heap copy, so ASAN sees any read past the end. */
static uint8_t *copy(const uint8_t *b, size_t n) { uint8_t *c = malloc(n ? n : 1); memcpy(c, b, n); return c; }

static void dist_walk(const uint8_t *b, size_t n, int transport, int direction) {
    opence_dist_iter_t it; opence_dist_view_t v;
    if (opence_dist_init(&it, b, n, (enum opence_dist_transport)transport, (enum opence_dist_direction)direction) != OPENCE_DIST_OK) return;
    for (int guard = 0; guard < 256 && opence_dist_next(&it, &v) == OPENCE_DIST_OK; guard++) {
        size_t off = 0;
        for (size_t i = 0; i < v.count && i < 512; i++) {
            opence_object_change_t o; opence_unit_state_t u; opence_inventory_t inv; opence_player_statistics_t st; opence_object_state_t os;
            opence_damage_event_t d; opence_player_ping_t p; opence_pickup_t pk; opence_relayed_action_t a;
            (void)opence_dist_object(&v, i, &o); (void)opence_dist_inventory(&v, i, &inv); (void)opence_dist_statistics(&v, i, &st);
            (void)opence_dist_object_state(&v, i, &os); (void)opence_dist_damage(&v, i, &d); (void)opence_dist_ping(&v, i, &p); (void)opence_dist_pickup(&v, i, &pk);
            size_t o2 = off; (void)opence_dist_unit(&v, &o2, &u); size_t o3 = off; (void)opence_dist_action(&v, &o3, &a);
            off = o2 > o3 ? o2 : o3;
        }
        opence_host_notice_t note; (void)opence_dist_notice(&v, &note);
    }
}

static void peer_parsers(const uint8_t *b, unsigned n) {
    net_input_t in; net_roster_t r; net_snap_player_t sp; uint8_t life;
    memset(&r, 0, sizeof r);
    (void)net_input_get(&in, b, n);
    (void)net_roster_take(&r, 1u, 1u, b, n);
    if (n >= NET_SNAP_HEAD_BYTES + NET_SNAP_PLAYER_BYTES) (void)net_snap_get_player(&sp, b, 0);
    if (n >= 25u) (void)net_snap_compact_get(&sp, &life, b);
}

int main(void) {
    static uint8_t buf[4096];
    for (unsigned round = 0; round < 40000; round++) {
        unsigned n = rnd() % 1500u;
        for (unsigned i = 0; i < n; i++) buf[i] = (uint8_t)rnd();
        if (n > 4 && round % 2) { buf[0] = (uint8_t)(rnd() % 16); buf[1] = (uint8_t)(rnd() % 8); buf[2] = (uint8_t)(rnd() % 4); }   /* near-valid headers reach deeper */
        if (n > 8 && round % 3 == 0) memset(buf + 2, round % 2 ? 0xff : 0, 4);   /* length and count extremes */
        uint8_t *c = copy(buf, n);
        dist_walk(c, n, (int)(round % 2), (int)((round >> 1) % 2));
        peer_parsers(c, n);
        for (unsigned cut = 0; cut < 4 && n; cut++) {   /* the same bytes truncated */
            unsigned k = rnd() % n;
            uint8_t *t = copy(buf, k);
            dist_walk(t, k, (int)(round % 2), (int)((round >> 1) % 2));
            peer_parsers(t, k);
            free(t);
        }
        free(c);
    }
    puts("fuzz ok");
    return 0;
}

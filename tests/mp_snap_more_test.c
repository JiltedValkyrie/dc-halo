/* SNAP, RULES and ROSTER splits (MP_LARGE_MATCH). Built twice: without the switch it checks
 * that a match of 4 and 8 sends the same bytes as the one-packet layouts; with it, that 32
 * players split into a SNAP plus two SNAP_MORE, a RULES plus a RULES_MORE and a ROSTER plus a
 * ROSTER_MORE, each under NET_MAX_PAYLOAD; that a guest rebuilds every player, drops a late part
 * and keeps the last pose for a lost one. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mp_snapshot.h"
#include "mp_authority.h"
#include "net_roster.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
    exit(1); } } while (0)

#define TAG 0x5150u
#define POS_STEP 2.0f

static net_snap_player_t pose[NET_MAX_PLAYERS];
static mp_authority_t host;

/* Every player alive, standing at x = 2 * slot, holding nothing. */
static void fill(unsigned n, uint32_t tick) {
    memset(pose, 0, sizeof pose);
    memset(&host, 0, sizeof host);
    host.rules_tick = (int32_t)tick;
    for (unsigned i = 0; i < n; i++) {
        pose[i].player = (uint8_t)i;
        pose[i].flags = NET_SNAP_ALIVE | NET_SNAP_PLACED;
        pose[i].pos[0] = POS_STEP * (float)i;
        pose[i].weapon = -1;
        pose[i].kind = NET_SNAP_NO_KIND;
        pose[i].killer = NET_SNAP_NO_PLAYER;
        host.player[i].life = 1u;
        host.player[i].speed = 1.0f;
        host.player[i].weapon[0].kind = WPN_TYPES;
        host.player[i].weapon[1].kind = WPN_TYPES;
    }
}

/* The one-packet layout as it was before the split: every other player in slot order. */
static unsigned old_put(uint8_t *out, uint32_t tick, unsigned n, unsigned me) {
    /* the head and own block are unchanged code; the compact loop below is the old one */
    CHECK(mp_authority_put(out, tick, pose, n, &host, me, TAG));
    uint8_t *e = out + MP_AUTH_HEAD_BYTES + MP_AUTH_OWN_BYTES + NET_SNAP_PLAYER_BYTES;
    for (unsigned i = 0; i < n; i++) {
        if (i == me)
            continue;
        net_snap_compact_put(e, &pose[i], (uint8_t)host.player[i].life);
        e += NET_SNAP_COMPACT_BYTES;
    }
    return MP_AUTH_SNAP_BYTES(n);
}

static void same_as_old(unsigned n) {
    uint8_t now[NET_MAX_PAYLOAD];
    uint8_t was[NET_MAX_PAYLOAD];
    fill(n, 10u);
    for (unsigned me = 1; me < n; me++) {
        const unsigned len = mp_authority_put(now, 10u, pose, n, &host, me, TAG);
        CHECK(len == old_put(was, 10u, n, me));
        CHECK(!memcmp(now, was, len));
        CHECK(mp_more_parts(n) == 0u);
    }
}

/* The one-packet RULES as it was: every player's row. */
static unsigned old_rules_put(uint8_t *out, unsigned n, uint32_t tick) {
    net_put32(out, TAG);
    net_put32(out + 4, tick);
    out[8] = host.in_game;
    out[9] = (uint8_t)n;
    net_put32(out + 10, (uint32_t)host.team_score[0]);
    net_put32(out + 14, (uint32_t)host.team_score[1]);
    for (unsigned i = 0; i < n; i++)
        mp_rules_row_put(out + MP_RULES_HEAD_BYTES + i * MP_RULES_PLAYER_BYTES, &host.player[i]);
    return MP_RULES_BYTES(n);
}

static void rules_same_as_old(unsigned n) {
    uint8_t now[NET_MAX_PAYLOAD];
    uint8_t was[NET_MAX_PAYLOAD];
    fill(n, 30u);
    for (unsigned i = 0; i < n; i++)
        host.player[i].score = (int32_t)(10u + i);
    const unsigned len = mp_rules_put(now, &host, n, 30u, TAG);
    CHECK(len == old_rules_put(was, n, 30u));
    CHECK(!memcmp(now, was, len));
    CHECK(!mp_rules_more_put(now, &host, n, 30u, TAG));
}

#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
static void rules_32(void) {
    const unsigned n = 32u;
    uint8_t rules[NET_MAX_PAYLOAD];
    uint8_t more[NET_MAX_PAYLOAD];
    mp_authority_t guest;
    memset(&guest, 0, sizeof guest);
    fill(n, 40u);
    for (unsigned i = 0; i < n; i++)
        host.player[i].score = (int32_t)(100u + i);
    const unsigned len = mp_rules_put(rules, &host, n, 40u, TAG);
    const unsigned more_len = mp_rules_more_put(more, &host, n, 40u, TAG);
    CHECK(len && len <= NET_MAX_PAYLOAD && more_len && more_len <= NET_MAX_PAYLOAD);
    CHECK(!mp_rules_more_take(&guest, n, TAG, more, more_len));   /* before its RULES */
    CHECK(mp_rules_take(&guest, n, TAG, rules, len));
    CHECK(mp_rules_more_take(&guest, n, TAG, more, more_len));
    for (unsigned i = 0; i < n; i++)
        CHECK(guest.player[i].score == (int32_t)(100u + i));
}

static void roster_32(void) {
    net_roster_t host_list;
    net_roster_t guest_list;
    uint8_t list[NET_MAX_PAYLOAD];
    uint8_t more[NET_MAX_PAYLOAD];
    memset(&host_list, 0, sizeof host_list);
    memset(&guest_list, 0, sizeof guest_list);
    host_list.version = 3u;
    host_list.humans = 32u;
    host_list.capacity = 32u;
    for (unsigned i = 0; i < 32u; i++) {
        host_list.p[i].colour = (uint8_t)(i % NET_COLOUR_ROWS);
        host_list.p[i].name[0] = (char)('A' + i % 26u);
    }
    const unsigned len = net_roster_put(list, &host_list, 5u, 0x11u, 0x22u);
    const unsigned more_len = net_roster_more_put(more, &host_list, 0x11u, 0x22u);
    CHECK(len <= NET_MAX_PAYLOAD && more_len && more_len <= NET_MAX_PAYLOAD);
    CHECK(!net_roster_more_take(&guest_list, 0x11u, 0x22u, more, more_len));
    CHECK(net_roster_take(&guest_list, 0x11u, 0x22u, list, len));
    CHECK(net_roster_more_take(&guest_list, 0x11u, 0x22u, more, more_len));
    for (unsigned i = 0; i < 32u; i++) {
        CHECK(guest_list.p[i].colour == host_list.p[i].colour);
        CHECK(guest_list.p[i].name[0] == host_list.p[i].name[0]);
    }
    /* a repeat of the ROSTER keeps the ROSTER_MORE entries */
    CHECK(net_roster_take(&guest_list, 0x11u, 0x22u, list, len));
    CHECK(guest_list.p[31].name[0] == host_list.p[31].name[0]);
}

static void split_32(void) {
    const unsigned n = 32u;
    const unsigned me = 5u;
    uint8_t snap[NET_MAX_PAYLOAD];
    uint8_t more[2][NET_MAX_PAYLOAD];
    unsigned more_len[2];
    mp_snapshot_t guest_pose;
    mp_authority_t guest;
    memset(&guest_pose, 0, sizeof guest_pose);
    memset(&guest, 0, sizeof guest);

    fill(n, 20u);
    const unsigned len = mp_authority_put(snap, 20u, pose, n, &host, me, TAG);
    CHECK(len == MP_AUTH_SNAP_BYTES(8u) && len <= NET_MAX_PAYLOAD);
    CHECK(mp_more_parts(n) == 2u);
    for (unsigned part = 0; part < 2u; part++) {
        more_len[part] = mp_more_put(more[part], 20u, TAG, pose, n, &host, me, part);
        CHECK(more_len[part] && more_len[part] <= NET_MAX_PAYLOAD);
    }
    CHECK(!mp_more_put(more[0], 20u, TAG, pose, n, &host, me, 2u));

    /* a part before its SNAP is dropped */
    CHECK(!mp_more_take(&guest_pose, &guest, me, n, TAG, more[0], more_len[0]));
    CHECK(mp_authority_take(&guest_pose, &guest, me, n, TAG, snap, len));
    for (unsigned part = 0; part < 2u; part++)
        CHECK(mp_more_take(&guest_pose, &guest, me, n, TAG, more[part], more_len[part]));
    for (unsigned i = 0; i < n; i++) {
        CHECK(guest_pose.wire[i].player == i);
        CHECK(shz_fabsf(guest_pose.wire[i].pos[0] - POS_STEP * (float)i) < 0.01f);
    }

    /* next tick: everyone moves; part 1 is lost, part 0 arrives, an old part comes late */
    uint8_t old_part[NET_MAX_PAYLOAD];
    memcpy(old_part, more[0], more_len[0]);
    fill(n, 21u);
    for (unsigned i = 0; i < n; i++)
        pose[i].pos[0] += 1.0f;
    const unsigned len2 = mp_authority_put(snap, 21u, pose, n, &host, me, TAG);
    more_len[0] = mp_more_put(more[0], 21u, TAG, pose, n, &host, me, 0u);
    CHECK(mp_authority_take(&guest_pose, &guest, me, n, TAG, snap, len2));
    CHECK(!mp_more_take(&guest_pose, &guest, me, n, TAG, old_part, more_len[0]));
    CHECK(mp_more_take(&guest_pose, &guest, me, n, TAG, more[0], more_len[0]));
    const unsigned in_part1 = mp_auth_other(me, 7u + MP_MORE_MAX_ENTRIES);
    const unsigned in_part0 = mp_auth_other(me, 7u);
    CHECK(shz_fabsf(guest_pose.wire[in_part0].pos[0] - (POS_STEP * in_part0 + 1.0f)) < 0.01f);
    CHECK(shz_fabsf(guest_pose.wire[in_part1].pos[0] - POS_STEP * in_part1) < 0.01f);
    CHECK(guest_pose.wire[in_part1].player == in_part1);
}
#endif

int main(void) {
    same_as_old(4u);
    same_as_old(8u);
    rules_same_as_old(4u);
    rules_same_as_old(8u);
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
    split_32();
    rules_32();
    roster_32();
#endif
    printf("mp_snap_more: 0 failures\n");
    return 0;
}

/* Two-player match pose inbox. The v1/v2 SNAP and the v3 pose prefix stay unchanged.
 * A bad or incomplete pair must not advance the clock or replace either body.
 * OpenCE network_distributed.c distributed_state_from_player / distributed_handle_unit_state
 * use host unit identity and separate local prediction from remote presentation.
 * This pose inbox does not apply lifecycle, damage, inventory or prediction.
 * v3 adds the unit generation and current state in mp_authority.h; a legacy
 * alive->alive pose alone cannot prove the same life.
 * 120 B in the match's existing bot-nav union; no allocation/VRAM/AICA. */
#ifndef DCE_MP_SNAPSHOT_H
#define DCE_MP_SNAPSHOT_H
#include "net_snap.h"
#include "net_rate.h"

typedef struct {
    net_snap_guest_t clock;
    net_snap_player_t wire[NET_MAX_PLAYERS];
} mp_snapshot_t;
_Static_assert(NET_MAX_PLAYERS == 2, "match snapshot requires two players");
_Static_assert(sizeof(mp_snapshot_t) == 120, "snapshot inbox budget");

static inline void mp_snapshot_reset(mp_snapshot_t *s) { memset(s, 0, sizeof *s); }

/* Whole-pair commit; even a bad second entry leaves the old pair/tick intact.
 * Stage in wire order, independent of packet entry order. Borrowed packet bytes
 * are never retained. Equal/old/half-range ticks are rejected by net_snap_take. */
static inline int mp_snapshot_take(mp_snapshot_t *s, const uint8_t *data, unsigned len) {
    if (!data || len != NET_SNAP_HEAD_BYTES + NET_MAX_PLAYERS * NET_SNAP_PLAYER_BYTES) return 0;
    mp_snapshot_t next;
    memset(&next, 0, sizeof next);
    next.clock = s->clock;
    uint32_t tick;
    if (net_snap_take(&next.clock, data, len, &tick) != NET_MAX_PLAYERS) return 0;
    unsigned seen = 0;
    for (unsigned i = 0; i < NET_MAX_PLAYERS; i++) {
        net_snap_player_t p;
        memset(&p, 0, sizeof p);
        if (!net_snap_get_player(&p, data, i) || (seen & (1u << p.player))) return 0;
        seen |= 1u << p.player;
        next.wire[p.player] = p;
    }
    if (seen != (1u << NET_MAX_PLAYERS) - 1u) return 0;
    *s = next;
    return 1;
}

/* Local match slot 0 is always this machine's human; slot 1 its remote actor.
 * Wire IDs are always host 0 / guest 1, including killer references. The mapping
 * is its own inverse; NONE/foreign IDs remain invalid rather than becoming 0. */
static inline int mp_snapshot_slot(int role, unsigned player) {
    if (player >= NET_MAX_PLAYERS || (role != NET_ROLE_HOST && role != NET_ROLE_GUEST)) return -1;
    return role == NET_ROLE_HOST ? (int)player : (int)(1u - player);
}

static inline const net_snap_player_t *mp_snapshot_local(const mp_snapshot_t *s, int role, unsigned local) {
    const int wire = mp_snapshot_slot(role, local);
    return s->clock.valid && wire >= 0 ? &s->wire[wire] : NULL;
}
#endif

/* CTF, Oddball, King, Crazy King and Race on the wire (2026-11-05, F-NET-MODES). Pure, host tested by tests/test_net_modes.py. Table: docs/archive/multiplayer/NET_PROTOCOL.md "v7".
 * The host alone runs mp_ctf / mp_oddball. A guest gets:
 * - who carries: NET_SNAP_CARRIER, a spare unit flag bit in every SNAP (0 B). A CTF carrier holds the other team's flag; online plays one ball.
 * - where a flag or ball lies, and what the announcer and HUD say: a trailer on RULES, these modes only. Slayer's RULES bytes do not change.
 * - King: current hill and who stands on it, 2 B of that trailer. The guest finds the hill's area from its own map data.
 * - Race: nothing more. RULES score is laps * 33 + flags this lap, and a retail Race takes flags in order, so a guest rebuilds laps and flags from the score.
 * An event repeats in RULES until MP_MODE_EV_MS old, so a lost RULES loses nothing; the guest plays each sequence number once.
 * OpenCE: game_engine_ctf.c, game_engine_oddball.c run on every machine under lockstep; DEPARTURE as F-NET-SNAPSHOT: here only the host decides. */
#ifndef DCE_MP_NET_MODES_H
#define DCE_MP_NET_MODES_H
#include "mp_authority.h"
#include "mp_modes.h"
#include "dce_mem.h"

#define MP_MODE_OBJECTS 2u        /* two flags, or the ball in slot 0 */
#define MP_MODE_HEAD_BYTES 2u     /* events | lying << 4, away */
#define MP_MODE_POS_BYTES 6u
#define MP_MODE_EV_BYTES 6u       /* sequence, sound, string, a, b (s16: a lap time in hundredths) */
#define MP_MODE_EXTRA_MAX 2u      /* King: hill index, on-hill mask */
#define MP_MODE_KING_EXTRA 2u
#define MP_MODE_EV_WIRE 6u        /* newest, per guest */
#define MP_MODE_EV_RING 8u
#define MP_MODE_EV_MS 3000u
#define MP_MODE_NO_SOUND 0xFFu
#define MP_MODE_POS_SCALE 32.0f   /* s16: +-1023 wu at 1/32 wu; it draws a lying object, the host owns the touch */
#define MP_MODE_MAX_BYTES (MP_MODE_HEAD_BYTES + MP_MODE_OBJECTS * MP_MODE_POS_BYTES + MP_MODE_EXTRA_MAX + MP_MODE_EV_WIRE * MP_MODE_EV_BYTES)
_Static_assert(MP_RULES_BYTES(MP_RULES_SHOWN_MAX) + MP_MODE_MAX_BYTES <= NET_MAX_PAYLOAD,
               "RULES with its trailer fits one packet");

typedef struct { uint8_t seq, sound, str; int8_t a; int16_t b; } mp_mode_ev_t;   /* a, b: as the mode's message: wire slot, a score, a lap and its hundredths */
typedef struct { mp_mode_ev_t ev; uint8_t to; uint32_t ms; } mp_mode_tx_ev_t;
typedef struct { mp_mode_tx_ev_t ring[MP_MODE_EV_RING]; uint8_t seq, count; } mp_mode_tx_t;   /* host */
typedef struct {
    uint8_t away, lying;          /* bit i: flag handled or ball out; it lies free and pos[i] holds where */
    float pos[MP_MODE_OBJECTS][3];
    uint8_t extra[MP_MODE_EXTRA_MAX], nextra;
} mp_mode_state_wire_t;
typedef struct {                  /* guest */
    mp_mode_state_wire_t state;
    mp_mode_ev_t pending[MP_MODE_EV_RING];
    uint8_t seen, npending, valid, seen_any;   /* seen_any: a late joiner meets the host mid sequence, its first event sets the start */
} mp_mode_rx_t;

/* the seq byte: 1, 2, .. wrapping; a guest starts at 0 */
static inline void mp_mode_note(mp_mode_tx_t *t, unsigned sound, unsigned str, unsigned to, int a, int b, uint32_t now) {
    if (t->count == MP_MODE_EV_RING) { dce_memmove(&t->ring[0], &t->ring[1], sizeof(t->ring[0]) * (MP_MODE_EV_RING - 1u)); t->count--; }
    mp_mode_tx_ev_t *e = &t->ring[t->count++];
    e->ev.seq = ++t->seq; e->ev.sound = (uint8_t)sound; e->ev.str = (uint8_t)str; e->to = (uint8_t)to; e->ms = now;
    e->ev.a = (int8_t)(a > 127 ? 127 : a < -127 ? -127 : a); e->ev.b = (int16_t)(b > 32767 ? 32767 : b < -32767 ? -32767 : b);
}

/* The trailer for the guest at wire slot g: only its events, only those still young. */
static inline unsigned mp_mode_put(uint8_t *o, const mp_mode_state_wire_t *s, const mp_mode_tx_t *t, unsigned g, uint32_t now) {
    const mp_mode_tx_ev_t *use[MP_MODE_EV_WIRE];
    unsigned n = 0;
    for (unsigned i = t->count; i-- > 0 && n < MP_MODE_EV_WIRE;)
        if ((t->ring[i].to >> g & 1u) && now - t->ring[i].ms < MP_MODE_EV_MS) use[n++] = &t->ring[i];
    o[0] = (uint8_t)(n | (unsigned)s->lying << 4); o[1] = s->away;
    uint8_t *b = o + MP_MODE_HEAD_BYTES;
    for (unsigned i = 0; i < MP_MODE_OBJECTS; i++) {
        if (!(s->lying >> i & 1u)) continue;
        for (unsigned k = 0; k < 3; k++, b += 2) net_put16(b, (uint16_t)(int16_t)net_snap_round(net_input_pin(net_f32_or_zero(&s->pos[i][k]), -1023.0f, 1023.0f) * MP_MODE_POS_SCALE));
    }
    for (unsigned i = 0; i < s->nextra; i++) *b++ = s->extra[i];
    while (n-- > 0) { const mp_mode_ev_t *e = &use[n]->ev; b[0] = e->seq; b[1] = e->sound; b[2] = e->str; b[3] = (uint8_t)e->a; net_put16(b + 4, (uint16_t)e->b); b += MP_MODE_EV_BYTES; }
    return (unsigned)(b - o);
}

/* RULES with its trailer, whole or not at all. extra: the mode's own bytes, MP_MODE_KING_EXTRA or 0. */
static inline int mp_mode_rules_take(mp_authority_t *a, mp_mode_rx_t *rx, unsigned n, uint32_t tag, const uint8_t *data, unsigned len, unsigned extra) {
    const unsigned base = MP_RULES_BYTES(mp_rules_shown(n));
    if (!data || n > NET_MAX_PLAYERS || extra > MP_MODE_EXTRA_MAX ||
            len < base + MP_MODE_HEAD_BYTES)
        return 0;
    const uint8_t *o = data + base;
    const unsigned events = o[0] & 15u, lying = o[0] >> 4, away = o[1];
    if (events > MP_MODE_EV_WIRE || lying > 3u || away > 3u || (lying & ~away)) return 0;
    const unsigned objects = (lying & 1u) + (lying >> 1);
    if (len != base + MP_MODE_HEAD_BYTES + objects * MP_MODE_POS_BYTES + extra + events * MP_MODE_EV_BYTES) return 0;
    if (!mp_rules_take(a, n, tag, data, base)) return 0;
    const uint8_t *b = o + MP_MODE_HEAD_BYTES;
    rx->state.away = (uint8_t)away; rx->state.lying = (uint8_t)lying; rx->valid = 1;
    for (unsigned i = 0; i < MP_MODE_OBJECTS; i++) {
        if (!(lying >> i & 1u)) continue;
        for (unsigned k = 0; k < 3; k++, b += 2) rx->state.pos[i][k] = (float)(int16_t)net_get16(b) / MP_MODE_POS_SCALE;
    }
    rx->state.nextra = (uint8_t)extra;
    for (unsigned i = 0; i < extra; i++) rx->state.extra[i] = *b++;
    for (unsigned i = 0; i < events; i++, b += MP_MODE_EV_BYTES) {
        if (!rx->seen_any) { rx->seen = (uint8_t)(b[0] - 1u); rx->seen_any = 1; }   /* else from sequence 128 on a late joiner would skip every event for a long while */
        const uint8_t age = (uint8_t)(b[0] - rx->seen);
        if (!age || age >= 128u || rx->npending >= MP_MODE_EV_RING) continue;   /* seen, or older than seen; a full queue repeats later */
        rx->seen = b[0];
        mp_mode_ev_t *e = &rx->pending[rx->npending++];
        e->seq = b[0]; e->sound = b[1]; e->str = b[2]; e->a = (int8_t)b[3]; e->b = (int16_t)net_get16(b + 4);
    }
    return 1;
}

/* Host: the hill as its place in the map's list (usage ids need not fit a byte), and who is on it. Slot order on the host is wire order. */
static inline void mp_mode_king_put(mp_mode_state_wire_t *s, const mp_king_t *k) {
    unsigned i = 0;
    while (i < k->hill_count && k->hill[i] != k->hill_id) i++;
    s->extra[0] = (uint8_t)i; s->extra[1] = (uint8_t)k->on_hill; s->nextra = MP_MODE_KING_EXTRA;
}
/* Guest: the same hill from its own copy of the map; on_hill in local slots. An index off the list keeps the last hill. */
static inline void mp_mode_king_take(mp_king_t *k, const mp_netgame_t *ng, const mp_mode_state_wire_t *s, unsigned me, unsigned count) {
    if (s->nextra != MP_MODE_KING_EXTRA) return;
    if (s->extra[0] < k->hill_count && k->hill[s->extra[0]] != k->hill_id) { k->hill_id = k->hill[s->extra[0]]; mp_king_find_hill(k, ng); }
    k->on_hill = 0;
    for (unsigned p = 0; p < count && p < NET_MAX_PLAYERS; p++) if (s->extra[1] >> (unsigned)mp_snapshot_slot(me, p) & 1u) k->on_hill |= (mp_player_mask_t)(1u << p);
}
/* Guest: laps and this lap's flags from the score the host sent (mp_race_mirror, retail Race: free for all, in order, so the flags touched are the lowest ones). */
static inline void mp_mode_race_take(mp_race_t *r, mp_game_t *g) {
    for (int p = 0; p < g->count; p++) {
        const int32_t score = g->p[p].score < 0 ? 0 : g->p[p].score;
        const unsigned flags = (unsigned)(score % MP_RACE_LAP_POINTS);
        r->laps[p] = (uint16_t)(score / MP_RACE_LAP_POINTS);
        r->bits[p] = (flags >= 32u ? 0xFFFFFFFFu : (1u << flags) - 1u) & r->done_mask;
        g->team_score[p] = r->laps[p];   /* the host's mirror: laps; mp_guest_rules wrote the score */
    }
}
#endif

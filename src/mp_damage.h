/* Reliable host damage reactions, separate from authoritative health/score.
 * OpenCE port/linux/game/network_damage.c:network_damage_handle_events replays
 * aftermath beside unit state. DCE uses bounded retries over its single UDP
 * link instead of OpenCE's separate reliable connection. No allocation.
 * The consumer must apply (or retire an obsolete life) before advancing/ACK.
 * This transport does not itself run damage or claim gameplay acceptance. */
#ifndef DCE_MP_DAMAGE_H
#define DCE_MP_DAMAGE_H
#include "net_proto.h"
#include "net_snap.h"
#include "weapon.h"
#include "dce_mem.h"

#define MP_DAMAGE_QUEUE 32u
#define MP_DAMAGE_BATCH 3u
#define MP_DAMAGE_RECORD_BYTES 48u
#define MP_DAMAGE_HEADER_BYTES 16u
#define MP_DAMAGE_BYTES (MP_DAMAGE_HEADER_BYTES + MP_DAMAGE_BATCH * MP_DAMAGE_RECORD_BYTES)
#define MP_DAMAGE_ACK_BYTES 16u
#define MP_DAMAGE_OWNERLESS 1u
#define MP_DAMAGE_KILLED 2u
#define MP_DAMAGE_FLAGS (MP_DAMAGE_OWNERLESS | MP_DAMAGE_KILLED)
_Static_assert(MP_DAMAGE_BYTES <= NET_MAX_PAYLOAD, "damage packet ceiling");

typedef struct {
    uint32_t life, tick, effect; /* current guest unit life, host match tick, rumble source */
    float source[3], impulse[3]; /* source in wu, additive impulse in wu/s */
    float stun, scale;          /* resulting host body stun, player effect scale */
    uint16_t stun_ticks, flags;
} mp_damage_event_t;
_Static_assert(sizeof(mp_damage_event_t) == MP_DAMAGE_RECORD_BYTES, "damage event storage");

typedef struct {
    mp_damage_event_t event[MP_DAMAGE_QUEUE];
    uint32_t ack, written, sent, cursor, send_ms, guest_tick;
    uint8_t rate_valid, guest_tick_valid;
} mp_damage_tx_t;
typedef struct {
    mp_damage_event_t event[MP_DAMAGE_QUEUE];
    uint32_t applied, ready, applied_tick, ack_ms;
    uint8_t applied_any, ack_pending, rate_valid;
} mp_damage_rx_t;
/* Host and guest never own each other's queue; embed this union in online work. */
typedef union { mp_damage_tx_t tx; mp_damage_rx_t rx; } mp_damage_channel_t;
_Static_assert(sizeof(mp_damage_channel_t) == 1564, "bounded damage channel budget");

/* Inspect float bits before arithmetic: also correct under -ffast-math. */
static inline int mp_damage_float_bound(float x, uint32_t bound, int signed_value) {
    uint32_t bits; dce_memcpy(&bits, &x, 4);
    return net_finite_bits(bits) && (signed_value || !(bits & UINT32_C(0x80000000))) &&
        (bits & UINT32_C(0x7fffffff)) <= bound;
}
static inline int mp_damage_event_valid(const mp_damage_event_t *e) {
    if (!e->life || (e->flags & ~MP_DAMAGE_FLAGS) || e->stun_ticks > 300u ||
        !mp_damage_float_bound(e->stun, UINT32_C(0x3f800000), 0) || /* 1 */
        !mp_damage_float_bound(e->scale, UINT32_C(0x47800000), 0)) return 0; /* 65536 */
    for (unsigned k = 0; k < 3; k++) {
        uint32_t world; const float limit = NET_SNAP_WORLD_BOUND; dce_memcpy(&world, &limit, 4);
        if (!mp_damage_float_bound(e->source[k], world, 1) ||
            !mp_damage_float_bound(e->impulse[k], UINT32_C(0x44800000), 1)) return 0; /* 1024 wu/s */
    }
    return 1;
}
static inline void mp_damage_event_put(uint8_t *p, const mp_damage_event_t *e) {
    net_put32(p, e->life); net_put32(p + 4, e->tick); net_put32(p + 8, e->effect);
    for (unsigned k = 0; k < 3; k++) {
        net_put_f32(p + 12 + 4*k, e->source[k]); net_put_f32(p + 24 + 4*k, e->impulse[k]);
    }
    net_put_f32(p + 36, e->stun); net_put_f32(p + 40, e->scale);
    net_put16(p + 44, e->stun_ticks); net_put16(p + 46, e->flags);
}
static inline int mp_damage_event_get(mp_damage_event_t *e, const uint8_t *p) {
    e->life = net_get32(p); e->tick = net_get32(p + 4); e->effect = net_get32(p + 8);
    for (unsigned k = 0; k < 3; k++) {
        /* memcpy avoids a floating conversion/canonicalisation of bad wire bits. */
        uint32_t source = net_get32(p + 12 + 4*k), impulse = net_get32(p + 24 + 4*k);
        dce_memcpy(&e->source[k], &source, 4); dce_memcpy(&e->impulse[k], &impulse, 4);
    }
    uint32_t stun = net_get32(p + 36), scale = net_get32(p + 40);
    dce_memcpy(&e->stun, &stun, 4); dce_memcpy(&e->scale, &scale, 4);
    e->stun_ticks = net_get16(p + 44); e->flags = net_get16(p + 46);
    return mp_damage_event_valid(e);
}

/* Full queue is an explicit failure. Never evict an unacknowledged reaction. */
static inline int mp_damage_push(mp_damage_tx_t *t, const mp_damage_event_t *e) {
    if (!mp_damage_event_valid(e) || t->written - t->ack >= MP_DAMAGE_QUEUE) return 0;
    t->event[++t->written & (MP_DAMAGE_QUEUE - 1u)] = *e;
    return 1;
}
/* Controls still run while an aftermath is in flight, but a position reported
 * before its application cannot replace the host's motion. ACK and INPUT may
 * arrive in either order. Equality is pre-application within the same tick. */
static inline int mp_damage_prediction_allowed(const mp_damage_tx_t *t, uint32_t tick) {
    const uint32_t age = tick - t->guest_tick;
    return t->ack == t->written && (!t->guest_tick_valid || (age && age < UINT32_C(0x80000000)));
}
/* Modem host, full frames (PPP+IP+UDP+header 46 B): SNAP 246 x 10 = 2460 B/s, DAMAGE 206 x 2.5 = 515,
 * PING/PONG about 100: 3075 B/s of 3360 at 33.6k. At 200 ms it was 3590, over the line. */
static inline unsigned mp_damage_interval(int modem) { return modem ? 400u : 100u; }
static inline int mp_damage_due(uint32_t last, int valid, uint32_t now, int modem) {
    return !valid || (now - last < UINT32_C(0x80000000) && now - last >= mp_damage_interval(modem));
}
/* At most one batch per call/interval, including failed UDP sends. A fresh
 * outer packet sequence is required for every retry. Rotate outstanding batches
 * so a missing ACK does not stop later reactions from entering the window. */
static inline unsigned mp_damage_send(mp_damage_tx_t *t, uint32_t nonce, uint32_t seed,
        uint32_t now, int modem, uint8_t out[MP_DAMAGE_BYTES]) {
    if (t->written == t->ack || !mp_damage_due(t->send_ms, t->rate_valid, now, modem)) return 0;
    const uint32_t count = t->written - t->ack;
    if (t->cursor - t->ack >= count) t->cursor = t->ack;
    unsigned n = t->written - t->cursor;
    if (n > MP_DAMAGE_BATCH) n = MP_DAMAGE_BATCH;
    net_put32(out, nonce); net_put32(out + 4, seed); net_put32(out + 8, t->cursor + 1u);
    out[12] = (uint8_t)n; out[13] = out[14] = out[15] = 0;
    for (unsigned k = 0; k < n; k++)
        mp_damage_event_put(out + MP_DAMAGE_HEADER_BYTES + k * MP_DAMAGE_RECORD_BYTES,
            &t->event[(t->cursor + 1u + k) & (MP_DAMAGE_QUEUE - 1u)]);
    t->cursor += n;
    if (t->cursor - t->ack > t->sent - t->ack) t->sent = t->cursor;
    t->send_ms = now; t->rate_valid = 1;
    return MP_DAMAGE_HEADER_BYTES + n * MP_DAMAGE_RECORD_BYTES;
}
/* Whole datagram validates before the first state write. Out-of-order records
 * wait for the gap; duplicates cannot replace accepted payloads or run twice. */
static inline int mp_damage_receive(mp_damage_rx_t *r, uint32_t nonce, uint32_t seed,
        const uint8_t *data, unsigned len) {
    if (len < MP_DAMAGE_HEADER_BYTES || net_get32(data) != nonce || net_get32(data + 4) != seed ||
        data[13] || data[14] || data[15] || !data[12] || data[12] > MP_DAMAGE_BATCH ||
        len != MP_DAMAGE_HEADER_BYTES + data[12] * MP_DAMAGE_RECORD_BYTES) return 0;
    const uint32_t first = net_get32(data + 8);
    mp_damage_event_t next[MP_DAMAGE_BATCH];
    for (unsigned k = 0; k < data[12]; k++) {
        if (!mp_damage_event_get(&next[k], data + MP_DAMAGE_HEADER_BYTES + k * MP_DAMAGE_RECORD_BYTES)) return 0;
        const uint32_t seq = first + k, ahead = seq - r->applied;
        if (ahead && ahead < UINT32_C(0x80000000)) {
            if (ahead > MP_DAMAGE_QUEUE) return 0;
            const unsigned slot = seq & (MP_DAMAGE_QUEUE - 1u);
            if ((r->ready & (UINT32_C(1) << slot)) && memcmp(&r->event[slot], &next[k], sizeof next[k])) return 0;
        }
    }
    for (unsigned k = 0; k < data[12]; k++) {
        const uint32_t seq = first + k, ahead = seq - r->applied;
        if (ahead && ahead < UINT32_C(0x80000000)) {
            const unsigned slot = seq & (MP_DAMAGE_QUEUE - 1u);
            r->event[slot] = next[k]; r->ready |= UINT32_C(1) << slot;
        }
    }
    if (r->applied_any) r->ack_pending = 1; /* retry the ACK when the host repeats old data */
    return 1;
}
static inline const mp_damage_event_t *mp_damage_peek(const mp_damage_rx_t *r) {
    const unsigned slot = (r->applied + 1u) & (MP_DAMAGE_QUEUE - 1u);
    return (r->ready & (UINT32_C(1) << slot)) ? &r->event[slot] : NULL;
}
static inline int mp_damage_applied(mp_damage_rx_t *r, uint32_t guest_tick) {
    if (!mp_damage_peek(r)) return 0;
    r->ready &= ~(UINT32_C(1) << (++r->applied & (MP_DAMAGE_QUEUE - 1u)));
    r->applied_tick = guest_tick; r->applied_any = r->ack_pending = 1;
    return 1;
}
static inline unsigned mp_damage_ack_send(mp_damage_rx_t *r, uint32_t nonce, uint32_t seed,
        uint32_t now, int modem, uint8_t out[MP_DAMAGE_ACK_BYTES]) {
    if (!r->ack_pending || !mp_damage_due(r->ack_ms, r->rate_valid, now, modem)) return 0;
    net_put32(out, nonce); net_put32(out + 4, seed);
    net_put32(out + 8, r->applied); net_put32(out + 12, r->applied_tick);
    r->ack_pending = 0; r->ack_ms = now; r->rate_valid = 1;
    return MP_DAMAGE_ACK_BYTES;
}
/* ITEMS (v4, host to guest): which netgame spots show. Whole state, repeated, so
 * loss heals at the next send; no ACK. OpenCE: item objects replicate from the host.
 * v10 (#569): three mask words. Bit s is spot s (up to MP_ITEMS_MAX, 72: Zanzibar has 65),
 * bit MP_ITEM_SYNC_GATE_BIT is Zanzibar's gate, opened (mp_gate.h).
 * v11 (#580): a fourth word. Bit MP_ITEM_SYNC_PROP_BIT + n is explosive prop n of the arena
 * destroyed. The host owns the prop's health and sets the bit; a guest plays the blast when
 * the bit goes from 0 to 1 (mp_item_sync_prop_rose) and hides the prop at once when it joins
 * with the bit already set. */
#define MP_ITEM_SYNC_WORDS 4u
#define MP_ITEM_SYNC_BYTES (12u + 4u * MP_ITEM_SYNC_WORDS)
#define MP_ITEM_SYNC_GATE_BIT 72u
#define MP_ITEM_SYNC_PROP_BIT 73u
#define MP_ITEM_SYNC_PROP_MAX (32u * MP_ITEM_SYNC_WORDS - MP_ITEM_SYNC_PROP_BIT)
#if defined(WPN_PC_KINDS) && WPN_PC_KINDS >= 2
/* Halo PC maps (icefields 104, infinity 77): keep words 0..3 100% wire-compatible with
 * vanilla (spots 0..71, gate bit 72, props 73..127) and carry extra PC spots 72..111 in
 * optional words 4..5 (bits 128..167), sent only when item count > 72. */
#define MP_ITEM_SYNC_MAX_WORDS 6u
#define MP_ITEM_SYNC_MAX_BYTES (12u + 4u * MP_ITEM_SYNC_MAX_WORDS)
#define MP_ITEM_SYNC_PC_EXTRA_BIT 128u
#else
#define MP_ITEM_SYNC_MAX_WORDS MP_ITEM_SYNC_WORDS
#define MP_ITEM_SYNC_MAX_BYTES MP_ITEM_SYNC_BYTES
#endif
#define MP_ITEM_SYNC_REPEAT_MS 1000u
#define MP_ITEM_SYNC_MIN_MS 250u
#define MP_ITEM_SYNC_PROP_MIN_MS 100u
static inline unsigned mp_item_sync_spot_bit(unsigned s) {
#if defined(WPN_PC_KINDS) && WPN_PC_KINDS >= 2
    return s < MP_ITEM_SYNC_GATE_BIT ? s : (MP_ITEM_SYNC_PC_EXTRA_BIT + (s - MP_ITEM_SYNC_GATE_BIT));
#else
    return s;
#endif
}
static inline int mp_item_sync_due(int valid, int changed, uint32_t last, uint32_t now) {
    const uint32_t age = now - last;
    return !valid || age >= MP_ITEM_SYNC_REPEAT_MS || (changed && age >= MP_ITEM_SYNC_MIN_MS);
}
/* A prop bit that changed goes out after MP_ITEM_SYNC_PROP_MIN_MS, not MP_ITEM_SYNC_MIN_MS. */
static inline int mp_item_sync_due_props(int valid, int changed, int props_changed, uint32_t last,
        uint32_t now) {
    const uint32_t age = now - last;
    if (props_changed && age >= MP_ITEM_SYNC_PROP_MIN_MS)
        return 1;
    return mp_item_sync_due(valid, changed, last, now);
}
static inline void mp_item_sync_put_n(uint8_t *out, uint32_t nonce, uint32_t seed, uint32_t tick,
        const uint32_t *mask, unsigned words) {
    net_put32(out, nonce); net_put32(out + 4, seed); net_put32(out + 8, tick);
    for (unsigned w = 0; w < words; w++) net_put32(out + 12 + 4 * w, mask[w]);
}
static inline void mp_item_sync_put(uint8_t out[MP_ITEM_SYNC_BYTES], uint32_t nonce, uint32_t seed, uint32_t tick, const uint32_t mask[MP_ITEM_SYNC_WORDS]) {
    mp_item_sync_put_n(out, nonce, seed, tick, mask, MP_ITEM_SYNC_WORDS);
}
/* Accepts vanilla 4-word (28 B) frames and, when max_words >= 6, PC 6-word (36 B) frames. */
static inline int mp_item_sync_take_n(uint32_t *mask, unsigned max_words, uint32_t *newest,
        uint32_t nonce, uint32_t seed, const uint8_t *data, unsigned len) {
    unsigned words = 0u;
    if (len == MP_ITEM_SYNC_BYTES) words = MP_ITEM_SYNC_WORDS;
    else if (max_words >= MP_ITEM_SYNC_MAX_WORDS && len == MP_ITEM_SYNC_MAX_BYTES)
        words = MP_ITEM_SYNC_MAX_WORDS;
    else return 0;
    if (net_get32(data) != nonce || net_get32(data + 4) != seed) return 0;
    const uint32_t tick = net_get32(data + 8);
    if (tick - *newest >= UINT32_C(0x80000000)) return 0;
    *newest = tick;
    for (unsigned w = 0; w < words; w++) mask[w] = net_get32(data + 12 + 4 * w);
    for (unsigned w = words; w < max_words; w++) mask[w] = 0u;
    return 1;
}
/* Rejects wrong size, session or an older tick; *newest keeps order under reordering. */
static inline int mp_item_sync_take(uint32_t mask[MP_ITEM_SYNC_WORDS], uint32_t *newest, uint32_t nonce, uint32_t seed, const uint8_t *data, unsigned len) {
    return mp_item_sync_take_n(mask, MP_ITEM_SYNC_WORDS, newest, nonce, seed, data, len);
}
static inline int mp_item_sync_bit_n(const uint32_t *mask, unsigned words, unsigned bit) {
    return bit < 32u * words && (mask[bit >> 5] >> (bit & 31u) & 1u);
}
static inline int mp_item_sync_bit(const uint32_t mask[MP_ITEM_SYNC_WORDS], unsigned bit) {
    return mp_item_sync_bit_n(mask, MP_ITEM_SYNC_WORDS, bit);
}
/* Explosive prop n (0 .. MP_ITEM_SYNC_PROP_MAX - 1) of the mask. */
static inline int mp_item_sync_prop(const uint32_t mask[MP_ITEM_SYNC_WORDS], unsigned n) {
    return n < MP_ITEM_SYNC_PROP_MAX && mp_item_sync_bit(mask, MP_ITEM_SYNC_PROP_BIT + n);
}
static inline void mp_item_sync_prop_set(uint32_t mask[MP_ITEM_SYNC_WORDS], unsigned n) {
    if (n >= MP_ITEM_SYNC_PROP_MAX)
        return;
    const unsigned bit = MP_ITEM_SYNC_PROP_BIT + n;
    mask[bit >> 5] |= UINT32_C(1) << (bit & 31u);
}
/* 1 when prop n is destroyed in `now` and was not in `before`: play its blast. */
static inline int mp_item_sync_prop_rose(const uint32_t before[MP_ITEM_SYNC_WORDS],
        const uint32_t now[MP_ITEM_SYNC_WORDS], unsigned n) {
    return mp_item_sync_prop(now, n) && !mp_item_sync_prop(before, n);
}
/* 1 when any prop bit differs. */
static inline int mp_item_sync_props_differ(const uint32_t a[MP_ITEM_SYNC_WORDS],
        const uint32_t b[MP_ITEM_SYNC_WORDS]) {
    for (unsigned n = 0; n < MP_ITEM_SYNC_PROP_MAX; n++)
        if (mp_item_sync_prop(a, n) != mp_item_sync_prop(b, n))
            return 1;
    return 0;
}
static inline int mp_damage_ack_receive(mp_damage_tx_t *t, uint32_t nonce, uint32_t seed,
        const uint8_t *data, unsigned len) {
    if (len != MP_DAMAGE_ACK_BYTES || net_get32(data) != nonce || net_get32(data + 4) != seed) return 0;
    const uint32_t ack = net_get32(data + 8), n = ack - t->ack;
    if (n >= UINT32_C(0x80000000)) return 1; /* old ACK cannot rewind or advance the guest fence */
    if (n > t->sent - t->ack) return 0; /* never accept an unsent/future ACK */
    if (n) {
        t->ack = ack; t->guest_tick = net_get32(data + 12); t->guest_tick_valid = 1;
    }
    return 1;
}
#endif

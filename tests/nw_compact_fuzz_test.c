/* Compact codec fuzz (issue #240 A8): the version 42 decoders (dce_*_decode, dce_object_peek, dce_action_decode) and the client wrappers
 * (opence_dist_compact_begin / _object / _state / _unit / _object_index / _object_state, kinds 96, 98, 99, 100) on valid streams that the
 * full codec wrote, then mutated: bit flips, byte sets, truncation, tail duplication, random bytes, forced kinds, odd counts, NULL chains.
 * Every read must stay inside its buffer (ASan + UBSan, tests/test_nw_compact_fuzz.py). Fixed seed: a failure repeats.
 * Prints "compact fuzz ok" and per-path counts (the decoders must reach their OK paths, not only refuse). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dce_compact.h"
#include "net/opence_distributed.h"

#define ROUNDS 40000u
#define CORPUS_MAX 4096

static uint32_t seed = 0x5eed1240u;
static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }

/* an exact-size heap copy, so ASan sees any read past the end */
static uint8_t *copy(const uint8_t *b, size_t n) { uint8_t *c = malloc(n ? n : 1); memcpy(c, b, n); return c; }

struct stream { uint8_t *b; size_t n; unsigned count; };
static struct stream corpus[5];      /* 0: kind 96, 1: kind 98, 2: kind 99, 3: kind 100, 4: kind 101 */
static unsigned ok_begin, ok_object, ok_state, ok_unit, ok_object_state, ok_action, ok_change, ok_object_decode, ok_unit_decode, ok_varint;

static void build_corpus(void) {
    static uint8_t buf[CORPUS_MAX];
    size_t n, at;
    unsigned i;

    /* kind 96: generation byte, then object change records (a create per slot, then a delete) */
    {
        struct dce_change_context ctx; struct dce_change c; uint8_t one[DCE_CHANGE_MAX_BYTES];
        dce_change_context_reset(&ctx);
        at = 0; buf[at++] = 7;
        for (i = 0; i < 6; i++) {
            memset(&c, 0, sizeof c);
            c.change = (i == 5); c.flags = 2; c.owner_player = (uint8_t)(i % 4); c.object_index = (int32_t)(0x00010000u + i);
            c.definition_index = (int32_t)(i % 3); c.owner_team = (int16_t)(i - 1); c.variant = 0;
            c.position[0] = (float)i * 1.25f; c.position[1] = -3.5f; c.position[2] = 16.0f; c.forward[0] = 1.0f; c.up[2] = 1.0f;
            c.colors[0][0] = 0.25f; c.regions[0] = (uint8_t)i;
            n = dce_change_encode(&ctx, &c, one, sizeof one);
            if (!n || at + n > CORPUS_MAX) break;
            memcpy(buf + at, one, n); at += n;
        }
        corpus[0].b = copy(buf, at); corpus[0].n = at; corpus[0].count = i;
    }
    /* kind 98: generation byte, then a whole game state (200 B) */
    {
        uint8_t state[200], out[400];
        for (i = 0; i < sizeof state; i++) state[i] = (uint8_t)(i * 7 + 1);
        n = dce_state_encode(NULL, 0, state, sizeof state, out, sizeof out);
        at = 0; buf[at++] = 7; memcpy(buf + at, out, n); at += n;
        corpus[1].b = copy(buf, at); corpus[1].n = at; corpus[1].count = 0;
    }
    /* kind 99: unit key, delta and unchanged delta for two players */
    {
        struct dce_unit_chain enc[2]; struct dce_unit u; uint8_t one[DCE_UNIT_MAX_BYTES];
        unsigned count = 0;
        memset(enc, 0, sizeof enc);
        at = 0;
        for (i = 0; i < 6; i++) {
            memset(&u, 0, sizeof u);
            u.player = (uint8_t)(i & 1); u.flags = DCE_UNIT_ALIVE | DCE_UNIT_PLACED; u.parts = DCE_PART_UP;
            u.unit_index = 0x20000u + (uint32_t)i; u.body = 16384; u.shield = 8192; u.forward[0] = 32767; u.up[2] = 32767;
            u.position[0] = (int32_t)(i * 300); u.position[2] = 77; u.velocity[0] = (int16_t)(i * 3);
            n = dce_unit_encode(&enc[u.player], (i < 2), &u, one, sizeof one);
            if (!n || at + n > CORPUS_MAX) break;
            memcpy(buf + at, one, n); at += n; count++;
        }
        corpus[2].b = copy(buf, at); corpus[2].n = at; corpus[2].count = count;
    }
    /* kind 100: object key and delta for three slots */
    {
        struct dce_object_chain enc[3]; struct dce_object o; uint8_t one[DCE_OBJECT_MAX_BYTES];
        unsigned count = 0;
        memset(enc, 0, sizeof enc);
        at = 0;
        for (i = 0; i < 9; i++) {
            memset(&o, 0, sizeof o);
            o.object_index = 0x00010000u * (i / 3 + 1) + (i % 3) + 1; o.flags = 1; o.time = (int16_t)i;
            o.position[0] = (int32_t)(i * 512); o.position[1] = -256; o.position[2] = 1024;
            o.axes = 0x00000000u; o.velocity[0] = (int16_t)i;
            n = dce_object_encode(&enc[i % 3], (i < 3), &o, one, sizeof one);
            if (!n || at + n > CORPUS_MAX) break;
            memcpy(buf + at, one, n); at += n; count++;
        }
        corpus[3].b = copy(buf, at); corpus[3].n = at; corpus[3].count = count;
    }
    /* kind 101: relayed actions (whole records) */
    {
        struct dce_action a; uint8_t one[DCE_ACTION_MAX_BYTES]; unsigned count = 0;
        at = 0;
        for (i = 0; i < 4; i++) {
            memset(&a, 0, sizeof a);
            a.player = (uint8_t)i; a.weapon = 1; a.trigger = 1; a.yaw = (int16_t)(i * 100); a.pitch = -40; a.flags[0] = 5;
            n = dce_action_encode(&a, one, sizeof one);
            if (!n || at + n > CORPUS_MAX) break;
            memcpy(buf + at, one, n); at += n; count++;
        }
        corpus[4].b = copy(buf, at); corpus[4].n = at; corpus[4].count = count;
    }
}

/* one mutation of the stream in place (buf sized n + 64 by the caller): returns the new length */
static size_t mutate(uint8_t *buf, size_t n, size_t cap) {
    unsigned op = rnd() % 8u, k;
    if (!n) return 0;
    switch (op) {
    case 0: /* flip 1..16 bits */
        for (k = 1 + rnd() % 16u; k; k--) buf[rnd() % n] ^= (uint8_t)(1u << (rnd() % 8u));
        return n;
    case 1: /* set random bytes */
        for (k = 1 + rnd() % 8u; k; k--) buf[rnd() % n] = (uint8_t)rnd();
        return n;
    case 2: /* truncate */
        return rnd() % (n + 1u);
    case 3: /* duplicate the tail */
        if (n * 2u > cap) return n;
        memcpy(buf + n, buf + n / 2u, n - n / 2u);
        return n + (n - n / 2u);
    case 4: /* 5-byte varint runs and length-like bytes at a random place */
        for (k = 0; k < 5 && rnd() % 2; k++) buf[rnd() % n] = (uint8_t)(0x80 | (rnd() & 0x7f));
        return n;
    case 5: /* 0xff runs (cut the 24-bit and 16-bit reads at their top bits) */
        { size_t at = rnd() % n; for (k = 0; k < 4 && at + k < n; k++) buf[at + k] = 0xff; }
        return n;
    case 6: /* random bytes, short */
        for (k = 0; k < n && k < cap; k++) buf[k] = (uint8_t)rnd();
        return n < cap ? n : cap;
    default: /* keep: the valid stream reaches the OK paths */
        return n;
    }
}

static void run_96(const uint8_t *b, size_t n, unsigned count) {
    static opence_compact_t c;
    opence_dist_view_t v; size_t off = 0; opence_object_change_t out;
    memset(&v, 0, sizeof v);
    v.entries = b; v.size = n; v.count = (uint8_t)count; v.kind = OPENCE_DIST_COMPACT_OBJECTS;
    if (rnd() % 4u == 0) opence_compact_reset(&c);
    if (opence_dist_compact_begin(&v, &c) == OPENCE_DIST_OK) ok_begin++;
    for (unsigned i = 0; i < count + 1u; i++) {
        int r = opence_dist_compact_object(&v, &off, &c, &out);
        if (r == OPENCE_DIST_OK) ok_object++;
        if (r == OPENCE_DIST_INVALID) break;
    }
}

static void run_98(const uint8_t *b, size_t n) {
    static opence_compact_t c;
    opence_dist_view_t v;
    memset(&v, 0, sizeof v);
    v.entries = b; v.size = n; v.count = 0; v.kind = OPENCE_DIST_COMPACT_STATE;
    if (rnd() % 4u == 0) opence_compact_reset(&c);
    if (opence_dist_compact_state(&v, &c) == OPENCE_DIST_OK) ok_state++;
}

static void run_99(const uint8_t *b, size_t n, unsigned count) {
    static struct dce_unit_chain chains[OPENCE_COMPACT_UNIT_CHAINS];
    opence_dist_view_t v; size_t off = 0; uint8_t one[OPENCE_COMPACT_UNIT_LEGACY_MAX]; size_t one_size; uint8_t need = 0;
    memset(&v, 0, sizeof v);
    v.entries = b; v.size = n; v.count = (uint8_t)count; v.kind = OPENCE_DIST_COMPACT_UNITS;
    if (rnd() % 8u == 0) memset(chains, 0, sizeof chains);
    for (unsigned i = 0; i < count + 1u; i++) {
        int r = opence_dist_compact_unit(&v, &off, chains, one, &one_size, &need);
        if (r == OPENCE_DIST_OK && one_size) ok_unit++;
        if (r == OPENCE_DIST_INVALID) break;
    }
}

static void run_100(const uint8_t *b, size_t n, unsigned count) {
    static struct dce_object_chain chains[128];
    opence_dist_view_t v; size_t off = 0; uint8_t one[OPENCE_COMPACT_OBJECT_LEGACY]; size_t one_size; uint8_t need = 0;
    memset(&v, 0, sizeof v);
    v.entries = b; v.size = n; v.count = (uint8_t)count; v.kind = OPENCE_DIST_COMPACT_OBJECT_STATES;
    if (rnd() % 8u == 0) memset(chains, 0, sizeof chains);
    for (unsigned i = 0; i < count + 1u; i++) {
        uint16_t index = 0; struct dce_object_chain *chain;
        if (opence_dist_compact_object_index(&v, off, &index) != OPENCE_DIST_OK) break;
        chain = (rnd() % 5u == 0) ? NULL : &chains[index & 127u];
        int r = opence_dist_compact_object_state(&v, &off, chain, one, &one_size, &need);
        if (r == OPENCE_DIST_OK && one_size) ok_object_state++;
        if (r == OPENCE_DIST_INVALID) break;
    }
}

static void run_direct(const uint8_t *b, size_t n) {
    struct dce_change_context ctx; struct dce_change ch; struct dce_unit_chain uc[128]; struct dce_unit u; int status;
    struct dce_object_chain oc[4]; struct dce_object o; struct dce_action a; uint8_t st[2048]; size_t size = 0, used; uint32_t value;
    dce_change_context_reset(&ctx);
    if (dce_change_decode(&ctx, b, n, &ch)) ok_change++;
    memset(uc, 0, sizeof uc); status = -1;
    if (dce_unit_decode(uc, 128, b, n, &u, &status)) ok_unit_decode++;
    memset(oc, 0, sizeof oc); status = -1;
    if (dce_object_decode(&oc[0], b, n, &o, &status)) ok_object_decode++;
    if (dce_state_decode(st, &size, sizeof st, b, n)) ok_state++;
    used = dce_action_decode(b, n, &a); if (used) ok_action++;
    if (dce_get_varint(b, n, &value)) ok_varint++;
    { uint16_t idx; (void)dce_object_peek(b, n, &idx); }
}

int main(void) {
    unsigned round, k;
    build_corpus();
    for (k = 0; k < 5; k++) if (!corpus[k].b || !corpus[k].n) { printf("corpus %u empty\n", k); return 1; }
    for (round = 0; round < ROUNDS; round++) {
        const unsigned which = rnd() % 5u;
        const struct stream *s = &corpus[which];
        uint8_t *work = malloc(CORPUS_MAX * 2u);
        size_t n;
        unsigned count;
        if (rnd() % 6u == 0) { /* random bytes of random length */
            n = rnd() % 300u;
            for (k = 0; k < n; k++) work[k] = (uint8_t)rnd();
            count = rnd() % 6u;
        } else {
            n = s->n;
            memcpy(work, s->b, n);
            n = mutate(work, n, CORPUS_MAX * 2u - 1u);
            count = s->count + (rnd() % 3u) - (rnd() % 2u) * (s->count ? 1u : 0u);   /* off by one now and then */
        }
        uint8_t *exact = copy(work, n);
        switch (which) {
        case 0: run_96(exact, n, count); break;
        case 1: run_98(exact, n); break;
        case 2: run_99(exact, n, count); break;
        case 3: run_100(exact, n, count); break;
        default: run_direct(exact, n); break;
        }
        run_direct(exact, n);
        free(exact);
        free(work);
    }
    printf("compact fuzz ok: rounds=%u begin=%u object=%u state=%u unit=%u object_state=%u action=%u change=%u unit_decode=%u object_decode=%u varint=%u\n",
           (unsigned)ROUNDS, ok_begin, ok_object, ok_state, ok_unit, ok_object_state, ok_action, ok_change, ok_unit_decode, ok_object_decode, ok_varint);
    for (k = 0; k < 5; k++) free(corpus[k].b);
    return 0;
}

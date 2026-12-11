/* The FOGGY HILL soft limbs' pack cache and vertex runs (level.c head_ss_node_pack / head_ss_part_vertices; tests/head_ss_cache_test.c drives the same code
 * on the host). Plain C, no KOS: the cache maps a key (a node, or a blended pair of nodes) to one of HEAD_SS_PACKS slots; level.c owns the packs themselves.
 *   - a node n's slot is found through node_slot[n] (no scan); a pair (n0, n1) through a direct-mapped table of HEAD_SS_PAIR_HASH entries (a collision
 *     overwrites the older mapping: that pack is lost to lookups, never wrong). owner[] says whose pack a slot holds, and every lookup checks it.
 *   - a miss takes the next slot round robin (FIFO: the replay of tests/head_ss_cache_test.c measured LRU no better at 32 slots).
 * Runs: the vertices come grouped by node; a run is a stretch of one node's single-bone vertices, at most HEAD_SS_RUN, that one sh4dow_strength_packed_n
 * call shades. A vertex is blended (its pair's capsule pack) by part_vertices' rule: node 1 differs, is valid, and the weight is under 0.999 (32735 / 32767). */
#ifndef HEAD_SS_CACHE_H
#define HEAD_SS_CACHE_H

#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

#ifndef HEAD_SS_PACKS
#define HEAD_SS_PACKS 32          /* slots (528 B each at SH4DOW_COLUMN_MAX 16); a drawn character needs 33 keys on average (tests/head_ss_cache_test.c) */
#endif
#define HEAD_SS_RUN 64            /* vertices a sh4dow_strength_packed_n call shades at most (level.c head_ss_dark's size) */
#define HEAD_SS_NODE_MAX 64       /* = anim.h ANIM_MAX_NODES: node ids the table covers (level.c: lists only when nodes <= ANIM_MAX_NODES) */
#define HEAD_SS_PAIR_HASH 64      /* pair table entries, a power of two */
#define HEAD_SS_NO_SLOT 0xFFu
#define HEAD_SS_NODE_KEY 0xFFu    /* n1 of a node's own key */
#define HEAD_SS_FREE 0xFFFFu
#define HEAD_SS_BLEND_W 32735u
_Static_assert(HEAD_SS_PACKS >= 1 && HEAD_SS_PACKS < HEAD_SS_NO_SLOT, "a slot index fits the uint8 tables and never reads as HEAD_SS_NO_SLOT");

typedef struct {
    uint16_t owner[HEAD_SS_PACKS];               /* the slot's key: node n is n << 8 | 0xFF, the pair (n0, n1) n0 << 8 | n1; HEAD_SS_FREE none */
    uint8_t node_slot[HEAD_SS_NODE_MAX];         /* node n's slot, or HEAD_SS_NO_SLOT */
    uint16_t pair_key[HEAD_SS_PAIR_HASH];        /* the pair a table entry maps, HEAD_SS_FREE none */
    uint8_t pair_slot[HEAD_SS_PAIR_HASH];
    uint8_t next;                                /* the slot the next miss takes */
} head_ss_cache_t;

static inline void head_ss_cache_reset(head_ss_cache_t *c) {
    dce_memset(c->owner, 0xFF, sizeof c->owner);
    dce_memset(c->node_slot, 0xFF, sizeof c->node_slot);
    dce_memset(c->pair_key, 0xFF, sizeof c->pair_key);
    c->next = 0;
}
static inline unsigned head_ss_pair_hash(unsigned n0, unsigned n1) { return (n0 * 7u + n1) & (HEAD_SS_PAIR_HASH - 1u); }

/* The slot holding key (n, n1) (n1 HEAD_SS_NODE_KEY: node n's own), or -1. n < HEAD_SS_NODE_MAX, n1 < HEAD_SS_NODE_MAX or HEAD_SS_NODE_KEY. */
static inline int head_ss_cache_find(const head_ss_cache_t *c, unsigned n, unsigned n1) {
    const uint16_t key = (uint16_t)(n << 8 | n1);
    unsigned s;
    if (n1 == HEAD_SS_NODE_KEY) s = c->node_slot[n];
    else {
        const unsigned h = head_ss_pair_hash(n, n1);
        if (c->pair_key[h] != key) return -1;
        s = c->pair_slot[h];
    }
    return s < HEAD_SS_PACKS && c->owner[s] == key ? (int)s : -1;
}
/* A miss: the slot key (n, n1) now owns (its old owner's mapping dropped); the caller builds the pack into it. */
static inline unsigned head_ss_cache_take(head_ss_cache_t *c, unsigned n, unsigned n1) {
    const uint16_t key = (uint16_t)(n << 8 | n1);
    const unsigned s = c->next;
    const uint16_t old = c->owner[s];
    c->next = (uint8_t)((s + 1u) % HEAD_SS_PACKS);
    if (old != HEAD_SS_FREE) {
        const unsigned o0 = old >> 8, o1 = old & 0xFFu;
        if (o1 == HEAD_SS_NODE_KEY) { if (c->node_slot[o0] == s) c->node_slot[o0] = HEAD_SS_NO_SLOT; }
        else {
            const unsigned h = head_ss_pair_hash(o0, o1);
            if (c->pair_key[h] == old) c->pair_key[h] = HEAD_SS_FREE;
        }
    }
    c->owner[s] = key;
    if (n1 == HEAD_SS_NODE_KEY) c->node_slot[n] = (uint8_t)s;
    else {
        const unsigned h = head_ss_pair_hash(n, n1);
        c->pair_key[h] = key;
        c->pair_slot[h] = (uint8_t)s;
    }
    return s;
}

/* A vertex record (24 bytes: node 0 at +20, node 1 at +21, node 0's weight at +22) is a two-bone blend. */
static inline int head_ss_blended(const uint8_t *vb, unsigned nodes) {
    uint16_t w;
    dce_memcpy(&w, vb + 22, 2);
    return vb[21] != vb[20] && vb[21] < nodes && w < HEAD_SS_BLEND_W;
}
/* The end of the run of node n0's single-bone vertices starting at i (src[i] is one): at most HEAD_SS_RUN, stops at another node or a blend. */
static inline uint32_t head_ss_run_end(const uint8_t *src, uint32_t i, uint32_t count, unsigned nodes, unsigned n0) {
    uint32_t j = i + 1;
    while (j < count && j - i < HEAD_SS_RUN) {
        const uint8_t *wb = src + j * 24;
        if (wb[20] != n0 || head_ss_blended(wb, nodes)) break;
        j++;
    }
    return j;
}

#endif

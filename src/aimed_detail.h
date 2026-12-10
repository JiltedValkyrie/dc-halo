/* AIMED DETAIL (2026-11-15, Lead GO; Halo: DCE DEPARTURE, SH-4 vertex budget): at OBJECT DETAIL DYNAMIC the enemy the aim assist has is drawn at the Fidelity near model
 * (models_f.pak), every other character stays on the Performance blobs. OpenCE picks a character's LOD by its pixel size (models.c:1059-1063); here one enemy is forced to the best
 * near mesh, the smallest adaptation that spends the vertices only where the player looks.
 *
 * This header is the pure rule (host tested, tests/aimed_detail_test.c): which actor holds the detail, the two blob slots, the chunked read and the RAM guard. level.c owns the
 * pak, the blobs and the draw-time substitution (aimf_*), the same shape as SUPER XFAR (m->xfar: a second mesh of the same nodes drawn with the placement's own skin).
 *
 * Cost, ESTIMATE until a boot: one aimed enemy +1.2-1.9 ms (Elite with its sheen pass up to about 2.6); RAM 0 at the load, at most AIMD_SLOTS blobs (an Elite 109 KB, a Sentinel 86 KB)
 * while the level runs, freed at unload; VRAM 0 (the same textures), AICA 0. */
#ifndef DCE_AIMED_DETAIL_H
#define DCE_AIMED_DETAIL_H

#include <stddef.h>
#include <stdint.h>
#include "ram_floor.h"

#define AIMD_HOLD_TICKS 30u               /* the aimed enemy keeps the detail 1 s (30 Hz ticks) after the aim leaves it: a flick between two enemies never flickers a mesh */
#define AIMD_SLOTS 2                      /* LRU: an Elite / Grunt fight alternates two kinds */
#define AIMD_CHUNK_BYTES (8u * 1024u)     /* one disc read a frame: 109 KB in one read is about 60-110 ms (ESTIMATE), 8 KB about 5 ms */
#define AIMD_RAM_MIN RAM_FLOOR            /* free RAM AFTER the blob's allocation (ram_floor.h): a50_control-class maps end their load tight, they keep the Performance mesh */
#define AIMD_BLOB_MAX (160u * 1024u)      /* the biggest F blob of any map is 211 KB (marine_armored, an ally never aimed at); hostile ones are 19-109 KB */

typedef struct { int actor; uint32_t until; } aimd_target_t;   /* actor -1: none */

static inline void aimd_target_reset(aimd_target_t *t) { t->actor = -1; t->until = 0; }

/* One frame: `aimed` the actor the aim assist has (a hostile, -1 none), `tick` gameplay.tick. Returns the actor that holds the detail now, -1 none. A new aimed actor takes it at once; the
 * last one keeps it AIMD_HOLD_TICKS after the aim is lost. */
static inline int aimd_target_update(aimd_target_t *t, int aimed, uint32_t tick) {
    if (aimed >= 0) { t->actor = aimed; t->until = tick + AIMD_HOLD_TICKS; return t->actor; }
    if (t->actor >= 0 && (int32_t)(tick - t->until) >= 0) t->actor = -1;
    return t->actor;
}

static inline int aimd_ram_ok(size_t free_ram, uint32_t blob_bytes) { return blob_bytes && blob_bytes <= AIMD_BLOB_MAX && free_ram >= (size_t)AIMD_RAM_MIN + blob_bytes; }

enum { AIMD_FREE = 0, AIMD_LOADING = 1, AIMD_READY = 2, AIMD_REFUSED = 3 };   /* REFUSED: this kind of model is not asked again this level */
typedef struct { uint32_t tag; uint32_t stamp; uint32_t done, size; uint8_t state; } aimd_slot_t;

static inline int aimd_find(const aimd_slot_t *s, uint32_t tag) {
    for (int i = 0; i < AIMD_SLOTS; i++) if (s[i].state != AIMD_FREE && s[i].tag == tag) return i;
    return -1;
}

/* The slot a new kind takes: a free one, else the least recently used READY one; never one that is LOADING (one blob loads at a time). -1: none to take. */
static inline int aimd_victim(const aimd_slot_t *s) {
    int best = -1;
    for (int i = 0; i < AIMD_SLOTS; i++) {
        if (s[i].state == AIMD_LOADING) return -1;
        if (s[i].state == AIMD_FREE) return i;
    }
    for (int i = 0; i < AIMD_SLOTS; i++)
        if ((s[i].state == AIMD_READY || s[i].state == AIMD_REFUSED) && (best < 0 || (int32_t)(s[i].stamp - s[best].stamp) < 0)) best = i;
    return best;
}

/* The bytes to read this frame for a LOADING slot: AIMD_CHUNK_BYTES, or what is left. 0: done. */
static inline uint32_t aimd_chunk(const aimd_slot_t *s) {
    const uint32_t left = s->size > s->done ? s->size - s->done : 0u;
    return left < AIMD_CHUNK_BYTES ? left : AIMD_CHUNK_BYTES;
}

#endif

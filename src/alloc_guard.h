/* Retry guard for a heap request that failed once (level.c detail_store: the 131,072 B detail pool). Without it a level on a full heap malloc'd, failed and freed the pool's three
 * blocks again on every chunk of every frame. After a failure the same request is tried again only when free RAM has grown by at least the request since the failure, i.e. when
 * something big was freed; level.c resets it at every level load (unload_bsp). Pure C, no KOS: tests/alloc_guard_test.c runs it on the host.
 * Halo: DCE port memory management, not an OpenCE behaviour. */
#ifndef HALO_ALLOC_GUARD_H
#define HALO_ALLOC_GUARD_H
#include <stddef.h>

typedef struct { size_t request, free_at_fail; unsigned failures; } alloc_guard_t;

/* 1 while a retry would be pointless: a request failed and free RAM has not grown by that request since. */
static inline int alloc_guard_blocked(const alloc_guard_t *g, size_t free_now) {
    return g->request != 0 && free_now < g->free_at_fail + g->request;
}

/* The request of `bytes` failed with `free_now` bytes free. */
static inline void alloc_guard_fail(alloc_guard_t *g, size_t bytes, size_t free_now) {
    g->request = bytes;
    g->free_at_fail = free_now;
    g->failures++;
}

/* The request succeeded: no retry is held back any more (the failure count stays for the VERBOSE row). */
static inline void alloc_guard_ok(alloc_guard_t *g) { g->request = 0; g->free_at_fail = 0; }

/* A new level: nothing is remembered, the count restarts. */
static inline void alloc_guard_reset(alloc_guard_t *g) { g->request = 0; g->free_at_fail = 0; g->failures = 0; }

#endif

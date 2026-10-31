/* Buffers the menu and the credits own only while their screen is up (docs/archive/campaign/RAM_DEGRADE_LADDER.md "F1-F4"). They used to be static arrays in the image .bss
 * (scene.c upload 1,048,576 B, credits_play.c pcm 131,072 B, audio.c samples 65,536 B, credits_art_load.c chunk 65,536 B: 1,310,720 B in all), so every campaign BSP, every
 * FIREFIGHT host and every cutscene started with a heap that much smaller. Now each is a mb_slot_t: taken on screen entry, freed on screen exit, NULL in between.
 *
 * release_menu_buffers() (level.c, one place) walks the owners below and frees whatever they still hold; every load path calls it first (level_view, level_campaign,
 * level_firefight, level_outpost_range, level_gallery, level_credits, level_outpost_intro, level_outpost_reader*, and main.c's launch before the menu is torn down). It is
 * idempotent: a second call finds every slot NULL and frees nothing. Pure C, no KOS: tests/menu_buffers_test.c runs it on the host.
 *
 * Halo: DCE port memory management, not an OpenCE behaviour: OpenCE main_setup_connection disposes the UI map before main_new_map, which is the same ordering. */
#ifndef HALO_MENU_BUFFERS_H
#define HALO_MENU_BUFFERS_H
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct { void *p; size_t bytes; } mb_slot_t;

/* 1 when the slot holds `bytes` now (taken, or already held), 0 when the allocator said no (the slot stays NULL: the caller skips the effect, never dereferences). */
static inline int mb_slot_acquire(mb_slot_t *s, size_t bytes, void *(*alloc)(size_t)) {
    if (s->p) return s->bytes == bytes;
    s->p = alloc(bytes);
    s->bytes = s->p ? bytes : 0;
    return s->p != NULL;
}

/* Frees the slot; the bytes returned (0 when it was already free). The slot is NULL afterwards, so a second call is a no-op. */
static inline size_t mb_slot_release(mb_slot_t *s) {
    const size_t n = s->p ? s->bytes : 0;
    free(s->p);
    s->p = NULL;
    s->bytes = 0;
    return n;
}

/* One owner of menu buffers: release() frees what the owner holds NOW and returns the bytes; it must keep what a live stream still reads (returns 0 then). */
typedef size_t (*mb_release_fn)(void);
typedef struct { const char *name; mb_release_fn release; } mb_owner_t;

typedef struct { size_t before, after, released; } mb_report_t;

/* Calls every owner once. free_ram: the same number as level.c's LOADRAM rows (sys_free_ram), before and after; NULL reports 0. */
static inline mb_report_t mb_release_all(const mb_owner_t *owners, unsigned count, size_t (*free_ram)(void)) {
    mb_report_t r = { free_ram ? free_ram() : 0, 0, 0 };
    for (unsigned i = 0; i < count; i++) r.released += owners[i].release();
    r.after = free_ram ? free_ram() : 0;
    return r;
}

/* The serial row: HEAP menu buffers: free before N KB, after M KB (released B bytes) */
static inline int mb_format_row(char *out, size_t size, const mb_report_t *r) {
    return snprintf(out, size, "HEAP menu buffers: free before %lu KB, after %lu KB (released %lu B)", (unsigned long)(r->before / 1024), (unsigned long)(r->after / 1024), (unsigned long)r->released);
}

#endif

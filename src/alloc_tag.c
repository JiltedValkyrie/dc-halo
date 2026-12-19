/* HEAP GATE (docs/plans/FEATURE_GAPS.md F-HEAP-GATE, test images only; empty in a release object). The link wraps malloc, calloc, realloc, aligned_alloc, memalign and free (Makefile).
 * SHADERS_TEST=1: names the caller of the 27,152 B chunks that pile up over plays (b3 log, HEAPCENSUS: 1, 2, 6). One serial row per call in the size window, at most
 * ALLOC_TAG_LOAD_ROWS a load and ALLOC_TAG_ROWS for the whole boot; the address goes through sh-elf-addr2line with the image's ELF.
 * SERIAL_VERBOSE=1 (a PARITYTEST image; b40_a heap census, Lead 2026-11-07): every live chunk of ALLOC_OWNER_MIN bytes or more remembers the loading screen asset it was taken
 * for and its caller (alloc_owner_stage, loading.c loading_show), and alloc_owner_rows prints the owners at the HEAP after load row: once per load, ALLOC_OWNER_PRINT rows at most. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "dce_mem.h"
#if defined(_arch_dreamcast)
#include <kos/irq.h>
#endif

#if SHADERS_TEST || SERIAL_VERBOSE
void *__real_malloc(size_t n);
void *__real_calloc(size_t count, size_t size);
void *__real_memalign(size_t align, size_t n);
void *__real_realloc(void *old, size_t n);
void *__real_aligned_alloc(size_t align, size_t n);
void __real_free(void *p);

static int tag_busy;   /* printf may allocate */

#if SHADERS_TEST
#define ALLOC_TAG_LO 27000u
#define ALLOC_TAG_HI 27200u
#define ALLOC_TAG_ROWS 40u
#define ALLOC_TAG_LOAD_ROWS 8u
static unsigned tag_rows, tag_load, tag_load_rows;

static void tag(const char *kind, size_t n, void *caller, void *p) {
    if (n < ALLOC_TAG_LO || n > ALLOC_TAG_HI || tag_rows >= ALLOC_TAG_ROWS || tag_load_rows >= ALLOC_TAG_LOAD_ROWS || tag_busy) return;
    tag_busy = 1;
    tag_rows++;
    tag_load_rows++;
    printf("ALLOCTAG load %u %s %lu B caller %p got %p\n", tag_load, kind, (unsigned long)n, caller, p);
    tag_busy = 0;
}
#else
#define tag(kind, n, caller, p) ((void)0)
#endif

#if SERIAL_VERBOSE
#define ALLOC_OWNER_MIN 16384u    /* the chunks the gate is about; smaller ones are counted in HEAPCLASS */
#define ALLOC_OWNER_CHUNKS 320u
#define ALLOC_OWNER_LABELS 128u   /* a ring: a chunk whose stage text was overwritten prints as an older load's */
#define ALLOC_OWNER_TEXT 64u
#define ALLOC_OWNER_PRINT 24u
typedef struct { uintptr_t p, caller; uint32_t size; uint16_t label, gen; } owner_chunk_t;
static owner_chunk_t owner_chunk[ALLOC_OWNER_CHUNKS];
static unsigned owner_n;
static char owner_text[ALLOC_OWNER_LABELS][ALLOC_OWNER_TEXT];
static uint16_t owner_text_gen[ALLOC_OWNER_LABELS], owner_gen;
static unsigned owner_label = ALLOC_OWNER_LABELS;   /* none yet: "before the first stage" */
static char owner_pending[ALLOC_OWNER_TEXT];   /* the asset loading now; it takes a ring label only when a chunk of ALLOC_OWNER_MIN lands under it (most assets take none) */
static int owner_pending_set;
static uintptr_t owner_lo = UINTPTR_MAX, owner_hi;

/* The owner table changes from threads and from frees made inside an interrupt: each change
 * runs with interrupts off. */
#if defined(_arch_dreamcast)
typedef irq_mask_t owner_mask_t;

static owner_mask_t owner_lock(void) {
    return irq_disable();
}

static void owner_unlock(owner_mask_t old) {
    irq_restore(old);
}
#else
typedef unsigned owner_mask_t;

static owner_mask_t owner_lock(void) {
    return 0u;
}

static void owner_unlock(owner_mask_t old) {
    (void)old;
}
#endif

void alloc_owner_stage(const char *stage, const char *asset) {   /* loading.c loading_show: every asset */
    const size_t room = ALLOC_OWNER_TEXT - 1, need = strlen(stage) + 2 + strlen(asset);
    if (need > room) asset += need - room < strlen(asset) ? need - room : strlen(asset);   /* a long path keeps its end: the tag name */
    snprintf(owner_pending, ALLOC_OWNER_TEXT, "%s: %s", stage, asset);
    owner_pending_set = 1;
}

static void owner_add(void *p, size_t n, void *caller) {
    if (!p || n < ALLOC_OWNER_MIN)
        return;
    const owner_mask_t old = owner_lock();
    if (owner_n >= ALLOC_OWNER_CHUNKS) {
        owner_unlock(old);
        return;
    }
    if (owner_pending_set) {
        owner_pending_set = 0;
        owner_label = (owner_label + 1) % ALLOC_OWNER_LABELS;
        owner_text_gen[owner_label] = ++owner_gen;
        dce_memcpy(owner_text[owner_label], owner_pending, ALLOC_OWNER_TEXT);
    }
    owner_chunk[owner_n++] = (owner_chunk_t){ (uintptr_t)p, (uintptr_t)caller, (uint32_t)n, (uint16_t)owner_label, owner_label < ALLOC_OWNER_LABELS ? owner_text_gen[owner_label] : 0 };
    if ((uintptr_t)p < owner_lo) owner_lo = (uintptr_t)p;
    if ((uintptr_t)p > owner_hi) owner_hi = (uintptr_t)p;
    owner_unlock(old);
}

static void owner_drop(void *p) {
    const uintptr_t a = (uintptr_t)p;
    if (!p || a < owner_lo || a > owner_hi) return;   /* most frees are small chunks outside the tracked span's ends: no scan */
    const owner_mask_t old = owner_lock();
    for (unsigned i = 0; i < owner_n; i++) {
        if (owner_chunk[i].p == a) {
            owner_chunk[i] = owner_chunk[--owner_n];
            break;
        }
    }
    owner_unlock(old);
}

/* HEAPOWNER rows: the live chunks of ALLOC_OWNER_MIN bytes or more summed by the asset that took them, largest first, with the largest chunk's caller (sh-elf-addr2line with the
 * image's ELF names the function), then the chunks with no asset one by one (taken before the first loading screen, or under an older load's text), then a total row. */
#define ALLOC_OWNER_LOOSE 12u
void alloc_owner_rows(const char *where) {
    static uint32_t sum[ALLOC_OWNER_LABELS + 1], big[ALLOC_OWNER_LABELS + 1];
    static uintptr_t big_caller[ALLOC_OWNER_LABELS + 1];
    static uint16_t count[ALLOC_OWNER_LABELS + 1];
    dce_memset(sum, 0, sizeof sum); dce_memset(big, 0, sizeof big); dce_memset(count, 0,
        sizeof count);
    uint32_t total = 0;
    for (unsigned i = 0; i < owner_n; i++) {
        const owner_chunk_t *c = &owner_chunk[i];
        const unsigned k = c->label < ALLOC_OWNER_LABELS && owner_text_gen[c->label] == c->gen ? c->label : ALLOC_OWNER_LABELS;
        sum[k] += c->size; count[k]++; total += c->size;
        if (c->size > big[k]) { big[k] = c->size; big_caller[k] = c->caller; }
    }
    tag_busy = 1;
    for (unsigned row = 0; row < ALLOC_OWNER_PRINT; row++) {
        unsigned best = ALLOC_OWNER_LABELS + 1;
        for (unsigned k = 0; k <= ALLOC_OWNER_LABELS; k++)
            if (sum[k] && (best > ALLOC_OWNER_LABELS || sum[k] > sum[best])) best = k;
        if (best > ALLOC_OWNER_LABELS) break;
        printf("HEAPOWNER %s: %lu KB in %u chunks, %s, largest %lu KB from %08lx\n", where, (unsigned long)(sum[best] / 1024), (unsigned)count[best],
               best < ALLOC_OWNER_LABELS ? owner_text[best] : "before the first stage or an older load", (unsigned long)(big[best] / 1024), (unsigned long)big_caller[best]);
        sum[best] = 0;
    }
    unsigned loose = 0;
    for (unsigned i = 0; i < owner_n && loose < ALLOC_OWNER_LOOSE; i++) {
        const owner_chunk_t *c = &owner_chunk[i];
        if (c->label < ALLOC_OWNER_LABELS && owner_text_gen[c->label] == c->gen) continue;
        printf("HEAPOWNER %s: no asset: %lu KB from %08lx\n", where, (unsigned long)(c->size / 1024), (unsigned long)c->caller);
        loose++;
    }
    printf("HEAPOWNER %s: %lu KB in %u chunks of %u B or more%s\n", where, (unsigned long)(total / 1024), owner_n, ALLOC_OWNER_MIN, owner_n >= ALLOC_OWNER_CHUNKS ? " (table full)" : "");
    tag_busy = 0;
}
#else
#define owner_add(p, n, caller) ((void)0)
#define owner_drop(p) ((void)0)
#endif

#if SERIAL_VERBOSE && defined(_arch_dreamcast)   /* the host test (tests/test_alloc_owner.py) builds this file without KOS */
/* #340 VRAM MAP (PARITYTEST only: the link wraps pvr_mem_malloc when SERIAL_VERBOSE=1,
 * Makefile; every link wraps pvr_mem_free in vram_copy.c, which calls alloc_vram_free_row).
 * KOS pvr_mem is dlmalloc with its chunk headers in VRAM, so the
 * order of the allocations decides which texture sits next to which. One VRAMMAP row an allocation or free with its address, bytes and caller (sh-elf-addr2line with the image's ELF);
 * allocations that follow each other in VRAM merge into one run row (a load fills the pool in order: a few rows, not one a texture). At most VRAM_MAP_ROWS rows a PVR start
 * (alloc_vram_new_pvr, level.c level_pvr_start / menu_pvr_start), the cap said once; a run still open is printed at the end of a load (alloc_vram_flush) or by the next row. */
#include <kos.h>
#define VRAM_MAP_ROWS 400u
#define VRAM_MAP_GAP 64u   /* a dlmalloc chunk header and the 32 B rounding: the next allocation of a run starts within this of the last one's end */
static unsigned vram_rows, vram_capped;
static uintptr_t run_first, run_end, run_caller;
static uint32_t run_bytes, run_n;
static int vram_row(void) {
    if (vram_rows < VRAM_MAP_ROWS) { vram_rows++; return 1; }
    if (!vram_capped) { vram_capped = 1; printf("VRAMMAP: %u rows this PVR start, the rest not sent\n", VRAM_MAP_ROWS); }
    return 0;
}
void alloc_vram_flush(void) {   /* level.c: after the load's rows; also before any other row */
    if (!run_n) return;
    if (!tag_busy && vram_row()) {
        tag_busy = 1;
        if (run_n == 1) printf("VRAMMAP + %08lx %lu B from %08lx\n", (unsigned long)run_first, (unsigned long)run_bytes, (unsigned long)run_caller);
        else printf("VRAMMAP + %08lx..%08lx %lu B in %lu, first from %08lx\n", (unsigned long)run_first, (unsigned long)run_end, (unsigned long)run_bytes, (unsigned long)run_n, (unsigned long)run_caller);
        tag_busy = 0;
    }
    run_n = 0;
}
void alloc_vram_new_pvr(void) {   /* the pool starts empty again: nothing of the last one is printed */
    run_n = 0; vram_rows = vram_capped = 0;
    printf("VRAMMAP: PVR start, %lu KB free\n",(unsigned long)(pvr_mem_available() / 1024));
}
/* The row of an allocation: vram_watch.c's pvr_mem_malloc wrap calls it with the block
 * (NULL: refused). */
void alloc_vram_malloc_row(void *p, size_t n, void *caller_ptr) {
    const uintptr_t a = (uintptr_t)p, caller = (uintptr_t)caller_ptr;
    if (!p) {
        alloc_vram_flush();
        if (!tag_busy && vram_row()) { tag_busy = 1; printf("VRAMMAP ! %lu B refused from %08lx, %lu KB free\n",(unsigned long)n, (unsigned long)caller, (unsigned long)(pvr_mem_available() / 1024)); tag_busy = 0; }
        return;
    }
    if (run_n && a >= run_end && a - run_end < VRAM_MAP_GAP) { run_end = a + n; run_bytes += (uint32_t)n; run_n++; return; }
    alloc_vram_flush();
    run_first = a; run_end = a + n; run_bytes = (uint32_t)n; run_n = 1; run_caller = caller;
    return;
}
/* The row of a freed block: vram_copy.c's pvr_mem_free wrap calls it before the free. */
void alloc_vram_free_row(void *p, void *caller) {
    if (!p)
        return;
    alloc_vram_flush();
    if (tag_busy || !vram_row())
        return;
    tag_busy = 1;
    printf("VRAMMAP - %08lx from %08lx\n", (unsigned long)(uintptr_t)p,
           (unsigned long)(uintptr_t)caller);
    tag_busy = 0;
}
#endif

void alloc_tag_new_load(void) {   /* level.c load_assets */
#if SHADERS_TEST
    tag_load++; tag_load_rows = 0;
#endif
}

void *__wrap_malloc(size_t n) {
    void *p = __real_malloc(n);
    tag("malloc", n, __builtin_return_address(0), p);
    owner_add(p, n, __builtin_return_address(0));
    return p;
}

void *__wrap_calloc(size_t count, size_t size) {
    void *p = __real_calloc(count, size);
    tag("calloc", count * size, __builtin_return_address(0), p);
    owner_add(p, count * size, __builtin_return_address(0));
    return p;
}

void *__wrap_realloc(void *old, size_t n) {
    owner_drop(old);
    void *p = __real_realloc(old, n);
    tag("realloc", n, __builtin_return_address(0), p);
    owner_add(p, n, __builtin_return_address(0));
    return p;
}

void *__wrap_aligned_alloc(size_t align, size_t n) {
    void *p = __real_aligned_alloc(align, n);
    tag("aligned_alloc", n, __builtin_return_address(0), p);
    owner_add(p, n, __builtin_return_address(0));
    return p;
}

void *__wrap_memalign(size_t align, size_t n) {
    void *p = __real_memalign(align, n);
    tag("memalign", n, __builtin_return_address(0), p);
    owner_add(p, n, __builtin_return_address(0));
    return p;
}

void __wrap_free(void *p) {
    owner_drop(p);
    __real_free(p);
}
#endif

#if !SERIAL_VERBOSE && defined(_arch_dreamcast)
/* Without the VRAM MAP rows a freed block prints nothing (vram_copy.c's wrap calls it). */
void alloc_vram_free_row(void *p, void *caller) {
    (void)p;
    (void)caller;
}
#endif

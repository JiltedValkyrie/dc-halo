/* Live video memory blocks and watched pictures (vram_watch.h). Rows only. */
#include <stdio.h>
#include <stdint.h>
#include <arch/timer.h>
#include "vram_watch.h"
#include "vram_copy.h"
#include "dce_mem.h"

#if SERIAL_VERBOSE

#define LIVE_MAX 1024u                /* blocks in the pool at once; more turns the check off */
#define LIVE_ROUND_MASK 31u           /* the pool gives out 32-byte units */
#define LIVE_ROWS 8u                  /* "VRAM LIVE" rows a PVR start; the count goes on */
#define VERIFY_ROWS 8u                /* "VRAM VERIFY" rows a PVR start */
#define WATCH_MAX 56u                 /* the effect sheets and the sky's parts */
#define WATCH_SAMPLES 16u             /* words kept of a picture */
#define WATCH_PASS_US 1000000u        /* the least time between two passes of vram_watch_tick */

typedef struct {
    uintptr_t start;
    uint32_t bytes;                   /* rounded up to the pool's unit */
} live_block_t;

typedef struct {
    uintptr_t vram;
    uint32_t bytes;
    uint32_t since;                   /* writes noted when it was registered */
    const char *name;
    uint8_t index;
    uint8_t samples;                  /* words kept */
    uint8_t bad;                      /* a row was printed: the picture is not read again */
    uint32_t word[WATCH_SAMPLES];
} watch_t;

static live_block_t live[LIVE_MAX];   /* sorted by start */
static unsigned live_count;
static unsigned live_peak;
static uint8_t live_off;              /* the table was full: nothing is checked */
static unsigned live_rows;
static unsigned verify_rows;
static uint32_t live_outside;         /* writes not inside a live block since the reset */
static watch_t watches[WATCH_MAX];
static unsigned watch_count;
static uint64_t last_pass_us;
static uint8_t summary_said;
static uint8_t armed;

/* The index of the first block that starts after addr. */
static unsigned live_after(uintptr_t addr) {
    unsigned lo = 0;
    unsigned hi = live_count;
    while (lo < hi) {
        const unsigned mid = (lo + hi) / 2u;
        if (live[mid].start <= addr)
            lo = mid + 1u;
        else
            hi = mid;
    }
    return lo;
}

static void watch_drop(uintptr_t start) {
    for (unsigned i = 0; i < watch_count; i++) {
        if (watches[i].vram != start)
            continue;
        dce_memcpy(&watches[i], &watches[watch_count - 1u], sizeof(watches[0]));
        watch_count--;
        return;
    }
}

void vram_live_reset(void) {
    live_count = 0;
    live_peak = 0;
    live_off = 0;
    live_rows = 0;
    verify_rows = 0;
    live_outside = 0;
    watch_count = 0;
    summary_said = 0;
    armed = 0;
}

void vram_live_add(void *block, size_t bytes) {
    if (!block || live_off)
        return;
    if (live_count >= LIVE_MAX) {
        live_off = 1;
        printf("VRAM LIVE: more than %u blocks, the live-block check is off\n", LIVE_MAX);
        return;
    }
    const uintptr_t start = (uintptr_t)block;
    const uint32_t rounded = ((uint32_t)bytes + LIVE_ROUND_MASK) & ~LIVE_ROUND_MASK;
    const unsigned at = live_after(start);
    if (at > 0 && live[at - 1u].start == start) {
        live[at - 1u].bytes = rounded;   /* a stale entry for the same address */
        return;
    }
    dce_memmove(&live[at + 1u], &live[at], (live_count - at) * sizeof(live[0]));
    live[at].start = start;
    live[at].bytes = rounded;
    live_count++;
    if (live_count > live_peak)
        live_peak = live_count;
}

void vram_live_remove(void *block) {
    if (!block)
        return;
    const uintptr_t start = (uintptr_t)block;
    watch_drop(start);
    if (live_off)
        return;
    const unsigned after = live_after(start);
    if (after == 0 || live[after - 1u].start != start)
        return;
    const unsigned at = after - 1u;
    dce_memmove(&live[at], &live[at + 1u], (live_count - at - 1u) * sizeof(live[0]));
    live_count--;
}

static int live_holds(uintptr_t addr, uint32_t bytes) {
    const unsigned after = live_after(addr);
    if (after == 0)
        return 0;
    const live_block_t *b = &live[after - 1u];
    const uintptr_t offset = addr - b->start;
    return offset <= b->bytes && bytes <= b->bytes - offset;
}

static void outside_row(uintptr_t addr, uint32_t bytes, void *caller) {
    live_outside++;
    if (live_rows >= LIVE_ROWS)
        return;
    live_rows++;
    const unsigned after = live_after(addr);
    const uintptr_t below = after > 0 ? live[after - 1u].start : 0u;
    const uintptr_t below_end = after > 0 ? below + live[after - 1u].bytes : 0u;
    const uintptr_t above = after < live_count ? live[after].start : 0u;
    printf("VRAM LIVE: a write of %lu B to %p is not inside one live block "
           "(block below %p..%p, block above %p), from %p\n",
           (unsigned long)bytes, (void *)(uintptr_t)addr, (void *)(uintptr_t)below,
           (void *)(uintptr_t)below_end, (void *)(uintptr_t)above, caller);
}

void vram_live_check(const void *dst, uint32_t bytes, void *caller) {
    if (live_off || live_count == 0 || bytes == 0)
        return;
    const uintptr_t addr = (uintptr_t)dst;
    if (!live_holds(addr, bytes))
        outside_row(addr, bytes, caller);
}

static const volatile uint32_t *watch_words(const watch_t *w) {
    return (const volatile uint32_t *)w->vram;
}

static unsigned watch_stride(uint32_t words, unsigned samples) {
    const unsigned stride = words / samples;
    return stride ? stride : 1u;
}

static void watch_take(watch_t *w) {
    const uint32_t words = w->bytes / 4u;
    w->samples = (uint8_t)(words < WATCH_SAMPLES ? words : WATCH_SAMPLES);
    const unsigned stride = watch_stride(words, w->samples);
    const volatile uint32_t *p = watch_words(w);
    for (unsigned k = 0; k < w->samples; k++)
        w->word[k] = p[k * stride];
}

static unsigned watch_differing(const watch_t *w) {
    const unsigned stride = watch_stride(w->bytes / 4u, w->samples);
    const volatile uint32_t *p = watch_words(w);
    unsigned differ = 0;
    for (unsigned k = 0; k < w->samples; k++) {
        if (p[k * stride] != w->word[k])
            differ++;
    }
    return differ;
}

void vram_picture_watch(void *vram, uint32_t bytes, const char *name, unsigned index) {
    if (!vram || bytes < 4u || ((uintptr_t)vram & 3u))
        return;
    const uintptr_t start = (uintptr_t)vram;
    watch_t *w = NULL;
    for (unsigned i = 0; i < watch_count && !w; i++) {
        if (watches[i].vram == start)
            w = &watches[i];
    }
    if (!w) {
        if (watch_count >= WATCH_MAX)
            return;
        w = &watches[watch_count++];
    }
    w->vram = start;
    w->bytes = bytes;
    w->name = name;
    w->index = (uint8_t)index;
    w->bad = 0;
    w->since = vram_copy_note_count();
    watch_take(w);
}

static void overwritten_row(const watch_t *w, unsigned differ) {
    if (verify_rows >= VERIFY_ROWS)
        return;
    verify_rows++;
    vram_copy_note_t over;
    printf("VRAM VERIFY: %s %u at %p (%lu B) was overwritten, %u of %u words differ",
           w->name, (unsigned)w->index, (void *)(uintptr_t)w->vram, (unsigned long)w->bytes,
           differ, (unsigned)w->samples);
    if (vram_copy_last_over((uint32_t)w->vram, w->bytes, w->since, &over))
        printf(", last CPU write over it: %lu B at %p from %p\n", (unsigned long)over.bytes,
               (void *)(uintptr_t)over.vram, (void *)(uintptr_t)over.caller);
    else
        printf(", no CPU write over it among the last %u\n", VRAM_COPY_RING);
}

static void summary_row(unsigned checked, unsigned bad) {
    if (summary_said)
        return;
    summary_said = 1;
    printf("VRAM VERIFY: %u pictures checked, %u overwritten; VRAM LIVE: %u blocks "
           "(peak %u of %u), %lu writes outside a block%s\n",
           checked, bad, live_count, live_peak, LIVE_MAX, (unsigned long)live_outside,
           live_off ? ", check off" : "");
}

void vram_watch_pass(int summary) {
    unsigned bad = 0;
    for (unsigned i = 0; i < watch_count; i++) {
        watch_t *w = &watches[i];
        if (w->bad) {
            bad++;
            continue;
        }
        const unsigned differ = watch_differing(w);
        if (differ == 0)
            continue;
        w->bad = 1;
        bad++;
        overwritten_row(w, differ);
    }
    last_pass_us = timer_us_gettime64();
    if (summary)
        summary_row(watch_count, bad);
}

void vram_watch_arm(void) {
    if (armed)
        return;
    armed = 1;
    summary_said = 0;
    last_pass_us = timer_us_gettime64();
}

void vram_watch_disarm(void) {
    armed = 0;
}

void vram_watch_tick(void) {
    if (!armed)
        return;
    if (timer_us_gettime64() - last_pass_us < WATCH_PASS_US)
        return;
    vram_watch_pass(1);
}

#ifdef _arch_dreamcast
#include <dc/pvr.h>

pvr_ptr_t __real_pvr_mem_malloc(size_t n);
void __real_pvr_txr_load(const void *src, pvr_ptr_t dst, size_t count);
void __real_pvr_txr_load_ex(const void *src, pvr_ptr_t dst, uint32_t w, uint32_t h,
                            uint32_t flags);
void alloc_vram_malloc_row(void *p, size_t n, void *caller);

/* Every pvr_mem_malloc in the program. */
pvr_ptr_t __wrap_pvr_mem_malloc(size_t n);
pvr_ptr_t __wrap_pvr_mem_malloc(size_t n) {
    pvr_ptr_t p = __real_pvr_mem_malloc(n);
    vram_live_add(p, n);
    alloc_vram_malloc_row(p, n, __builtin_return_address(0));
    return p;
}

/* A texture load made outside vram_copy.c (the libraries'): noted, looked up, then made. */
void __wrap_pvr_txr_load(const void *src, pvr_ptr_t dst, size_t count);
void __wrap_pvr_txr_load(const void *src, pvr_ptr_t dst, size_t count) {
    void *caller = __builtin_return_address(0);
    vram_copy_note_write(dst, (uint32_t)count, caller);
    vram_live_check(dst, (uint32_t)count, caller);
    __real_pvr_txr_load(src, dst, count);
}

/* The bytes a pvr_txr_load_ex of w x h texels writes. */
static uint32_t txr_ex_bytes(uint32_t w, uint32_t h, uint32_t flags) {
    switch (flags & PVR_TXRLOAD_FMT_MASK) {
    case PVR_TXRLOAD_4BPP:
        return w * h / 2u;
    case PVR_TXRLOAD_8BPP:
        return w * h;
    default:
        return w * h * 2u;
    }
}

void __wrap_pvr_txr_load_ex(const void *src, pvr_ptr_t dst, uint32_t w, uint32_t h,
                            uint32_t flags);
void __wrap_pvr_txr_load_ex(const void *src, pvr_ptr_t dst, uint32_t w, uint32_t h,
                            uint32_t flags) {
    void *caller = __builtin_return_address(0);
    const uint32_t bytes = txr_ex_bytes(w, h, flags);
    vram_copy_note_write(dst, bytes, caller);
    vram_live_check(dst, bytes, caller);
    __real_pvr_txr_load_ex(src, dst, w, h, flags);
}
#endif
#endif

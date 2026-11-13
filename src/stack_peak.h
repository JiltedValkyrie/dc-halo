#ifndef DCE_STACK_PEAK_H
#define DCE_STACK_PEAK_H
#include <stddef.h>
#include <stdint.h>
#include "serial_tier.h"

/* STACK PEAK row (Lead / Parity 2026-11-12, #132 #303): the main thread's stack high-water mark, in the PARITYTEST image only (SERIAL_VERBOSE 1; a release image compiles none of this, 0 B).
 * How: the KOS main thread runs on thd_get_current()->stack .. + stack_size (KOS thread.c: kernel thread, _arch_mem_top - THD_KERNEL_STACK_SIZE, 64 KB), outside the malloc heap, so the
 * lower part of it is free to paint. main() paints the part below the live stack pointer once (stack_peak_paint); a stack that grows down overwrites the pattern, and the level load row
 * scans up from the base to the first word that is not the pattern (stack_peak_used): everything from there to the top has been touched. Once per load, no per-frame cost (a 64 KB read,
 * 16 K words). The pure logic lives here so tests/stack_peak_test.c runs it on the host. */
#ifndef STACK_PEAK_ROW
#define STACK_PEAK_ROW SERIAL_VERBOSE
#endif

#define STACK_PEAK_PATTERN 0x5A5A5A5Au
#define STACK_PEAK_MARGIN 256u   /* bytes under the live stack pointer left unpainted (the paint loop's own frame and what main() has not yet pushed) */

/* Paint [base, sp_now - margin) with the pattern. base is word aligned (KOS THD_STACK_ALIGNMENT); a stack pointer at or under base + margin paints nothing. */
static inline void stack_peak_paint(void *base, size_t size, uintptr_t sp_now) {
    uint32_t *p = (uint32_t *)base;
    const uintptr_t lo = (uintptr_t)base, hi = lo + size;
    if (sp_now > hi) sp_now = hi;
    if (sp_now < lo + STACK_PEAK_MARGIN) return;
    const uint32_t *end = (const uint32_t *)((sp_now - STACK_PEAK_MARGIN) & ~(uintptr_t)3u);
    while (p < end) *p++ = STACK_PEAK_PATTERN;
}

/* The mark is the high-water since main() started: a later load shows the max so far, so a build against build comparison (b5 against b6) reads the FIRST level load after boot. */
/* Bytes of the stack touched since the paint: from the first word that is not the pattern up to the top. A stack that was never painted, or one that grew to its base, reports the
 * whole size (see stack_peak_painted). */
static inline size_t stack_peak_used(const void *base, size_t size) {
    const uint32_t *p = (const uint32_t *)base, *end = p + size / 4;
    while (p < end && *p == STACK_PEAK_PATTERN) p++;
    return size - (size_t)((const uint8_t *)p - (const uint8_t *)base);
}

/* 1 when the bottom word still carries the pattern (the stack never reached the base); 0 means SATURATED: used is the whole size, 64 KB is a floor and the true peak is higher (or the stack was never painted). */
static inline int stack_peak_painted(const void *base) { return *(const uint32_t *)base == STACK_PEAK_PATTERN; }
#endif

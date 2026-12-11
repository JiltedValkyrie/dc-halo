/* One check of the PVR-DMA texture copy, run at the first PVR start of a test image (SERIAL_VERBOSE):
 * RAM to video memory and back, through both address areas, at three sizes, every word compared
 * twice (read back by the DMA, and read by the CPU through the pointer a texture upload uses).
 * One row per case, once. A release image compiles this file empty. */
#include "pvrx_bench.h"
#include "dce_mem.h"

#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
#include <kos.h>
#include <malloc.h>
#include <stdio.h>
#include "sh4der_pvrx.h"

#define BENCH_MAX_BYTES (512u * 1024u)
#define BENCH_TIMEOUT_US 200000u
#define BENCH_SEED 0x9E3779B9u
#define BENCH_SALT_SRC 1u
#define BENCH_SALT_DST 2u
#define BENCH_ASYNC_BYTES (128u * 1024u)

static const uint32_t bench_sizes[] = {
    32u * 1024u,
    128u * 1024u,
    BENCH_MAX_BYTES,
};
static const int bench_areas[] = {
    SH4DER_PVRX_AREA_64,
    SH4DER_PVRX_AREA_32,
};

/* A word pattern no two runs share: xorshift32 from the seed and a salt. */
static void bench_fill(uint32_t *w, uint32_t words, uint32_t salt) {
    uint32_t x = BENCH_SEED ^ salt;
    for (uint32_t i = 0; i < words; i++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        w[i] = x;
    }
}

static uint32_t bench_diff(const uint32_t *want, const volatile uint32_t *got, uint32_t words) {
    uint32_t wrong = 0;
    for (uint32_t i = 0; i < words; i++) {
        if (got[i] != want[i])
            wrong++;
    }
    return wrong;
}

/* Overwrite the video memory with the complement of the source first, so a copy that does not
 * happen shows as every word wrong. */
static void bench_scramble(pvr_ptr_t vram, const uint32_t *src, uint32_t words) {
    volatile uint32_t *v = (volatile uint32_t *)vram;
    for (uint32_t i = 0; i < words; i++)
        v[i] = ~src[i];
}

/* KB a millisecond: bytes a microsecond, as an integer (once a row). */
static unsigned long bench_rate(uint32_t bytes, uint32_t us) {
    return us ? (unsigned long)(bytes / us) : 0ul;
}

static uint32_t bench_us_since(uint64_t t0) {
    return (uint32_t)(timer_us_gettime64() - t0);
}

static void bench_case(pvr_ptr_t vram, uint32_t *src, uint32_t *dst, int area, uint32_t bytes) {
    const uint32_t words = bytes / 4u;
    bench_fill(dst, words, BENCH_SALT_DST);
    bench_scramble(vram, src, words);
    uint64_t t0 = timer_us_gettime64();
    const int up = sh4der_pvrx_vram_upload(vram, src, bytes, area, BENCH_TIMEOUT_US);
    const uint32_t up_us = bench_us_since(t0);
    const uint32_t cpu_wrong = bench_diff(src, (const volatile uint32_t *)vram, words);
    t0 = timer_us_gettime64();
    const int down = sh4der_pvrx_vram_download(dst, vram, bytes, area, SH4DER_PVRX_END_IRQ,
                                               BENCH_TIMEOUT_US);
    const uint32_t down_us = bench_us_since(t0);
    const uint32_t dma_wrong = bench_diff(src, dst, words);
    printf("PVRX BENCH: area %d, %lu KB: up %s %lu us (%lu KB/ms), down %s %lu us; "
           "words wrong: %lu by CPU read, %lu by DMA read\n",
           area, (unsigned long)(bytes / 1024u), up ? "FAIL" : "ok", (unsigned long)up_us,
           bench_rate(bytes, up_us), down ? "FAIL" : "ok", (unsigned long)down_us,
           (unsigned long)cpu_wrong, (unsigned long)dma_wrong);
}

/* The async form a frame uses: start, read the busy bit until it drops, end. */
static void bench_async(pvr_ptr_t vram, const uint32_t *src, int area) {
    bench_scramble(vram, src, BENCH_ASYNC_BYTES / 4u);
    const uint64_t t0 = timer_us_gettime64();
    if (sh4der_pvrx_vram_upload_start(vram, src, BENCH_ASYNC_BYTES, area) < 0) {
        printf("PVRX BENCH: area %d, async start refused\n", area);
        return;
    }
    while (sh4der_pvrx_vram_upload_busy() && bench_us_since(t0) < BENCH_TIMEOUT_US)
        ;
    const int ended = !sh4der_pvrx_vram_upload_busy();
    sh4der_pvrx_vram_upload_end();
    const uint32_t us = bench_us_since(t0);
    const uint32_t wrong = bench_diff(src, (const volatile uint32_t *)vram, BENCH_ASYNC_BYTES / 4u);
    printf("PVRX BENCH: area %d, async %lu KB: %s %lu us, %lu words wrong by CPU read\n", area,
           (unsigned long)(BENCH_ASYNC_BYTES / 1024u), ended ? "ok" : "TIMEOUT",
           (unsigned long)us, (unsigned long)wrong);
}

static void bench_run(void) {
    uint32_t *src = memalign(SH4DER_PVRX_DMA_UNIT, BENCH_MAX_BYTES);
    uint32_t *dst = memalign(SH4DER_PVRX_DMA_UNIT, BENCH_MAX_BYTES);
    pvr_ptr_t vram = pvr_mem_malloc(BENCH_MAX_BYTES);
    if (!src || !dst || !vram) {
        printf("PVRX BENCH: skipped, no room for 2 x %lu KB RAM + %lu KB video memory\n",
               (unsigned long)(BENCH_MAX_BYTES / 1024u), (unsigned long)(BENCH_MAX_BYTES / 1024u));
    } else {
        bench_fill(src, BENCH_MAX_BYTES / 4u, BENCH_SALT_SRC);
        for (unsigned a = 0; a < sizeof bench_areas / sizeof bench_areas[0]; a++) {
            for (unsigned s = 0; s < sizeof bench_sizes / sizeof bench_sizes[0]; s++)
                bench_case(vram, src, dst, bench_areas[a], bench_sizes[s]);
            bench_async(vram, src, bench_areas[a]);
        }
    }
    if (vram)
        pvr_mem_free(vram);
    free(dst);
    free(src);
}

void pvrx_bench_once(void) {
    static uint8_t done;
    if (done)
        return;
    done = 1;
    bench_run();
}
#endif

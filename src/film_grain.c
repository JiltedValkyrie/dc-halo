/* The FILM GRAIN row (src/film_grain.h). Tile, movement and strength are HACC's
 * examples/tatooine_bloom_640 grain. */
#include "film_grain.h"

#if PVR_FX_SUBSET
#include <kos.h>
#include <malloc.h>
#include <stdio.h>
#include "sh4der_pvrx.h"
#include "sh4der_lens.h"
#include "dce_mem.h"
#include "vram_copy.h"

#define GRAIN_VRAM_KB 8u
#define GRAIN_TILE SH4DER_LENS_GRAIN_TILE
#define GRAIN_TEXELS (GRAIN_TILE * GRAIN_TILE)
#define GRAIN_BYTES (GRAIN_TEXELS * (uint32_t)sizeof(uint16_t))
#define GRAIN_ALIGN 32u
#define GRAIN_TEXEL_PX 1u
/* The grain's swing (about +-4 %), one layer (no mean-keeping second layer). */
#define GRAIN_AMP 0.08f
#define GRAIN_NEUTRAL 0
/* Over the bloom (447), under the HUD (1000). */
#define GRAIN_Z 448.0f

static sh4der_lens_grain_t grain;
static pvr_ptr_t grain_mem;
static uint8_t row_on;
static uint8_t grain_ok;
static uint8_t refusal_said;
static uint32_t wake_seen;

/* Build the 64 x 64 tile in aligned RAM and copy it to VRAM by CPU between scenes.
 * Returns 1 on success, 0 on permanent failure, -1 to retry next frame (busy or wait timeout). */
static int grain_upload_cpu(pvr_ptr_t *out_mem, float mean[3]) {
    uint32_t sum[3];
    uint16_t *px = memalign(GRAIN_ALIGN, GRAIN_BYTES);
    if (!px)
        return 0;
    if (!sh4der_lens_grain_fill(px, GRAIN_TILE, SH4DER_LENS_GRAIN_SEED,
                                SH4DER_LENS_GRAIN_MONO, sum)) {
        free(px);
        return 0;
    }
    for (unsigned c = 0u; c < 3u; c++)
        mean[c] = sh4der_lens_grain_mean(sum[c], GRAIN_TEXELS);
    pvr_ptr_t mem = pvr_mem_malloc(GRAIN_BYTES);
    if (!mem) {
        free(px);
        return 0;
    }
    if (pvr_wait_render_done() < 0) {
        free(px);
        pvr_mem_free(mem);
        return -1;
    }
    const int copied = vram_copy(mem, px, GRAIN_BYTES);
    free(px);
    if (copied != VRAM_COPY_DONE) {
        pvr_mem_free(mem);
        return copied == VRAM_COPY_BUSY ? -1 : 0;
    }
    *out_mem = mem;
    return 1;
}

static int ensure_grain(void) {
    if (grain_ok)
        return 1;
    if (refusal_said && wake_seen == sh4der_fx_wake_count())
        return 0;
    if (sh4der_fx_vram_fits(GRAIN_VRAM_KB)) {
        pvr_ptr_t mem = NULL;
        float mean[3];
        const int up = grain_upload_cpu(&mem, mean);
        if (up < 0)
            return 0;
        if (up > 0) {
            if (sh4der_lens_grain_use(&grain, mem, GRAIN_TILE, GRAIN_TEXEL_PX, mean)) {
                sh4der_lens_grain_move(&grain, SH4DER_LENS_MOVE_JUMP, 1u);
                grain_mem = mem;
                grain_ok = 1;
                refusal_said = 0;
                printf("FILM GRAIN: on, %u KB VRAM, %lu KB free\n", GRAIN_VRAM_KB,
                       (unsigned long)(pvr_mem_available() / 1024u));
                return 1;
            }
            pvr_mem_free(mem);
        }
    }
    if (!refusal_said)
        printf("FILM GRAIN: needs %u KB VRAM, %lu KB free: idle, asks again\n", GRAIN_VRAM_KB,
               (unsigned long)(pvr_mem_available() / 1024u));
    refusal_said = 1;
    wake_seen = sh4der_fx_wake_count();
    return 0;
}

void film_grain_set(int on) {
    row_on = on != 0;
    if (row_on || !grain_ok)
        return;
    sh4der_lens_grain_free(&grain);
    if (grain_mem) {
        sh4der_pvrx_wait_idle();
        pvr_mem_free(grain_mem);
        grain_mem = NULL;
    }
    grain_ok = 0;
}

void film_grain_forget(void) {
    if (grain_ok)
        sh4der_lens_grain_forget(&grain);
    grain_mem = NULL;
    grain_ok = 0;
    refusal_said = 0;
}

void film_grain_prepare(void) {
    if (row_on)
        ensure_grain();
}

void film_grain_draw(uint32_t frame, float w, float h) {
    if (!row_on || !grain_ok)
        return;
    sh4der_lens_grain_draw(&grain, frame, 0.0f, 0.0f, w, h, GRAIN_Z, GRAIN_AMP, GRAIN_NEUTRAL);
}

#endif /* PVR_FX_SUBSET */

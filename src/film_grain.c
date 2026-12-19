/* The FILM GRAIN row (src/film_grain.h). Tile, movement and strength are HACC's
 * examples/tatooine_bloom_640 grain. */
#include "film_grain.h"

#if PVR_FX_SUBSET
#include <kos.h>
#include <stdio.h>
#include "sh4der_pvrx.h"
#include "sh4der_lens.h"
#include "dce_mem.h"

#define GRAIN_VRAM_KB 8u
#define GRAIN_TEXEL_PX 1u
/* The grain's swing (about +-4 %), one layer (no mean-keeping second layer). */
#define GRAIN_AMP 0.08f
#define GRAIN_NEUTRAL 0
/* Over the bloom (447), under the HUD (1000). */
#define GRAIN_Z 448.0f

static sh4der_lens_grain_t grain;
static uint8_t row_on;
static uint8_t grain_ok;
static uint8_t refusal_said;
static uint32_t wake_seen;

static int ensure_grain(void) {
    if (grain_ok)
        return 1;
    if (refusal_said && wake_seen == sh4der_fx_wake_count())
        return 0;
    if (sh4der_fx_vram_fits(GRAIN_VRAM_KB)
        && sh4der_lens_grain_make(&grain, SH4DER_LENS_GRAIN_TILE, GRAIN_TEXEL_PX,
                                  SH4DER_LENS_GRAIN_SEED, SH4DER_LENS_GRAIN_MONO)) {
        sh4der_lens_grain_move(&grain, SH4DER_LENS_MOVE_JUMP, 1u);
        grain_ok = 1;
        refusal_said = 0;
        printf("FILM GRAIN: on, %u KB VRAM, %lu KB free\n", GRAIN_VRAM_KB,
               (unsigned long)(pvr_mem_available() / 1024u));
        return 1;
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
    grain_ok = 0;
}

void film_grain_forget(void) {
    if (grain_ok)
        sh4der_lens_grain_forget(&grain);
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

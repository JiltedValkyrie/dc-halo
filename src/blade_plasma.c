/* The Halo 2 energy sword's moving blade (blade_plasma.h): the plasma record read at load, the
 * blade texture made on the SH-4 and copied to video memory, two video memory copies. */
#include "blade_plasma.h"
#include "dce_mem.h"

#if DCE_H2_SWORD
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <arch/timer.h>
#include <sh4zam/shz_sh4zam.h>
#include "blade_plasma_kernel.h"
#include "vram_copy.h"

#define PLASMA_MAGIC 0x50444C42u      /* "BLDP", little endian */
#define PLASMA_VERSION 2u
#define PLASMA_HEAD_BYTES 64u
#define PLASMA_ALIGN 32u
#define PLASMA_MIN_SIDE 8u            /* the PVR's texture sides: 8 .. 1024, powers of two */
#define PLASMA_MAX_SIDE 1024u
#define PLASMA_COPIES 2
#define PLASMA_NONE (-1)
#define PLASMA_SETTLE_FRAMES 2u       /* a copy drawn this or last frame may still be on the PVR */
#define PLASMA_AXES 4                 /* noise 1 u, v, noise 2 u, v */
#define PLASMA_NOISE2_AXIS 2          /* the first axis of the second noise */
#define PLASMA_FN_SLIDE 6u            /* Halo 2 periodic function: a slide that wraps */
#define PLASMA_FN_JITTER 9u           /* Halo 2 periodic function: the jitter table */
#define PLASMA_RATE_LIMIT 64.0f       /* a rate outside this either way is not a blade motion */
#define PLASMA_TWO_PI 6.2831855f
/* VRAM the copies leave free: the gameplay reserve (VRAM LEDGER), as crt_filter.h's maps */
#define PLASMA_VRAM_RESERVE (448u * 1024u)
#define PLASMA_JITTER_CYCLES 28.0f    /* the jitter table repeats after this many cycles */
/* The jitter's six frequencies, radians a cycle: 2 pi / 7, 8 pi, 14 pi, pi / 2, pi, 2 pi */
#define PLASMA_JITTER_W1 0.89759791f
#define PLASMA_JITTER_W2 25.132742f
#define PLASMA_JITTER_W3 43.9823f
#define PLASMA_JITTER_W4 1.5707964f
#define PLASMA_JITTER_W5 3.1415927f
#define PLASMA_JITTER_W6 6.2831855f
#define PLASMA_JITTER_MIN (-1.8535528f)   /* the table's lowest value */
#define PLASMA_JITTER_SPAN 3.6323037f     /* its highest value less its lowest */

/* The record's header (h2_weapon_model.py plasma_record "<4s4H4f4B3fB"), padded to 64 B. */
typedef struct __attribute__((aligned(32))) {
    uint32_t magic;
    uint16_t version;
    uint16_t width;
    uint16_t height;
    uint16_t noise2_weight;
    float rate[PLASMA_AXES];
    uint8_t fn[PLASMA_AXES];
    float cos_lo;
    float cos_hi;
    float cos_rate;
    uint8_t noise1_level;
    uint8_t pad[19];
} plasma_head_t;
_Static_assert(sizeof(plasma_head_t) == PLASMA_HEAD_BYTES, "plasma_head_t: the record's header");
_Static_assert(__builtin_offsetof(plasma_head_t, rate) == 12, "plasma_head_t: rates at 12");
_Static_assert(__builtin_offsetof(plasma_head_t, cos_lo) == 32, "plasma_head_t: cosine at 32");

static struct {
    const void *blob;            /* the model row holding the record; NULL none */
    plasma_head_t head;
    blade_plasma_in_t in;
    uint32_t texture_bytes;
    pvr_ptr_t vram[PLASMA_COPIES];
    uint16_t *ram;               /* the texture being made, 32 B aligned */
    vram_job_t job;
    uint32_t frame;              /* frames that drew a blade */
    uint32_t drawn[PLASMA_COPIES];
    uint32_t made;               /* textures made this load, for the make time row */
    uint32_t make_us_sum;
    uint32_t make_us_max;
    float made_at;               /* the fx time of the last frame */
    int8_t front;                /* the copy the blades draw; PLASMA_NONE none yet */
    int8_t sending;              /* the copy being written; PLASMA_NONE none */
    uint8_t refused;             /* no video memory or RAM to spare: the still blade this load */
    uint8_t u_size;              /* the header's size codes (pvr_uv_size_t) */
    uint8_t v_size;
} plasma;

static int side_ok(unsigned side) {
    return side >= PLASMA_MIN_SIDE && side <= PLASMA_MAX_SIDE && (side & (side - 1u)) == 0;
}

static uint8_t size_code(unsigned side) {
    uint8_t code = 0;
    while ((PLASMA_MIN_SIDE << code) < side)
        code++;
    return code;
}

static int motion_ok(const plasma_head_t *h) {
    for (int k = 0; k < PLASMA_AXES; k++) {
        const int known = h->fn[k] == PLASMA_FN_SLIDE || h->fn[k] == PLASMA_FN_JITTER;
        const int in_range = h->rate[k] > -PLASMA_RATE_LIMIT && h->rate[k] < PLASMA_RATE_LIMIT;
        if (!known || !in_range)
            return 0;
    }
    return h->cos_lo >= 0.0f && h->cos_hi <= 1.0f && h->cos_rate < PLASMA_RATE_LIMIT;
}

/* The bytes of the record after its header: tables, three byte planes, the glow plane. */
static uint32_t body_bytes(const plasma_head_t *h) {
    const uint32_t texels = (uint32_t)h->width * h->height;
    const uint32_t tables = BLADE_PLASMA_RIDGE + BLADE_PLASMA_EDGE_STEPS * sizeof(uint16_t);
    return tables + 3u * texels + texels * sizeof(uint16_t);
}

static void point_planes(const uint8_t *body, const plasma_head_t *h) {
    const uint32_t texels = (uint32_t)h->width * h->height;
    plasma.in.ridge = body;
    plasma.in.edge = (const uint16_t *)(body + BLADE_PLASMA_RIDGE);
    body += BLADE_PLASMA_RIDGE + BLADE_PLASMA_EDGE_STEPS * sizeof(uint16_t);
    plasma.in.noise2 = body;
    plasma.in.offset = body + texels;
    plasma.in.keep = body + 2u * texels;
    plasma.in.glow = (const uint16_t *)(body + 3u * texels);
    plasma.in.width = h->width;
    plasma.in.height = h->height;
    plasma.in.noise2_weight = h->noise2_weight;
    plasma.in.noise1_level = h->noise1_level;
}

static void copies_free(void) {
    vram_job_cancel(&plasma.job);
    for (int k = 0; k < PLASMA_COPIES; k++) {
        if (plasma.vram[k])
            pvr_mem_free(plasma.vram[k]);
        plasma.vram[k] = NULL;
    }
    free(plasma.ram);
    plasma.ram = NULL;
    plasma.front = PLASMA_NONE;
    plasma.sending = PLASMA_NONE;
}

int blade_plasma_load(const uint8_t *blob, uint32_t bytes, uint32_t at) {
    if (plasma.blob)
        return 1;   /* one record a map: the first sword model's */
    if (((uintptr_t)blob | at) % PLASMA_ALIGN || at > bytes || bytes - at < PLASMA_HEAD_BYTES) {
        printf("BLADE PLASMA: record refused, not 32 B aligned or cut short\n");
        return 0;
    }
    plasma_head_t h;
    shz_memcpy32(&h, blob + at, sizeof(h));
    const int shape_ok = h.magic == PLASMA_MAGIC && h.version == PLASMA_VERSION &&
                         side_ok(h.width) && side_ok(h.height) &&
                         h.noise2_weight <= BLADE_PLASMA_ONE;
    if (!shape_ok || !motion_ok(&h) || bytes - at - PLASMA_HEAD_BYTES < body_bytes(&h)) {
        printf("BLADE PLASMA: record refused, the still blade draws\n");
        return 0;
    }
    plasma.head = h;
    point_planes(blob + at + PLASMA_HEAD_BYTES, &h);
    plasma.texture_bytes = (uint32_t)h.width * h.height * sizeof(uint16_t);
    plasma.u_size = size_code(h.width);
    plasma.v_size = size_code(h.height);
    plasma.front = PLASMA_NONE;
    plasma.sending = PLASMA_NONE;
    plasma.refused = 0;
    plasma.made = 0;
    plasma.make_us_sum = 0;
    plasma.make_us_max = 0;
    plasma.blob = blob;
    return 1;
}

/* Once a load, when its sword model goes: how long the SH-4 took to make each texture. */
static void print_make_time(void) {
    if (!plasma.made)
        return;
    printf("BLADE PLASMA: made %lu, avg %lu us, max %lu us\n", (unsigned long)plasma.made,
           (unsigned long)(plasma.make_us_sum / plasma.made),
           (unsigned long)plasma.make_us_max);
}

void blade_plasma_drop(const void *blob) {
    if (!blob || blob != plasma.blob)
        return;
    print_make_time();
    copies_free();
    plasma.blob = NULL;
}

void blade_plasma_forget(void) {
    vram_job_cancel(&plasma.job);
    plasma.vram[0] = NULL;
    plasma.vram[1] = NULL;
    plasma.front = PLASMA_NONE;
    plasma.sending = PLASMA_NONE;
}

/* The two copies and the RAM texture, once a load: only while VRAM keeps the reserve. */
static int copies_ready(void) {
    if (plasma.vram[0] && plasma.vram[1] && plasma.ram)
        return 1;
    if (plasma.refused)
        return 0;
    const uint32_t need = PLASMA_COPIES * plasma.texture_bytes;
    const uint32_t free_now = pvr_mem_available();
    if (free_now >= need + PLASMA_VRAM_RESERVE) {
        if (!plasma.ram)
            plasma.ram = memalign(PLASMA_ALIGN, plasma.texture_bytes);
        for (int k = 0; k < PLASMA_COPIES; k++)
            if (!plasma.vram[k])
                plasma.vram[k] = pvr_mem_malloc(plasma.texture_bytes);
    }
    if (plasma.vram[0] && plasma.vram[1] && plasma.ram) {
        printf("BLADE PLASMA: on, VRAM %lu B, RAM %lu B heap + %lu B record\n",
               (unsigned long)need, (unsigned long)plasma.texture_bytes,
               (unsigned long)(PLASMA_HEAD_BYTES + body_bytes(&plasma.head)));
        plasma.frame = PLASMA_SETTLE_FRAMES;
        plasma.drawn[0] = 0;
        plasma.drawn[1] = 0;
        return 1;
    }
    if (free_now < need + PLASMA_VRAM_RESERVE)
        printf("BLADE PLASMA: refused, VRAM free %lu B under %lu B, the still blade draws\n",
               (unsigned long)free_now, (unsigned long)(need + PLASMA_VRAM_RESERVE));
    else
        printf("BLADE PLASMA: refused, %s allocation of %lu B failed, the still blade draws\n",
               plasma.ram ? "VRAM" : "RAM", (unsigned long)plasma.texture_bytes);
    copies_free();
    plasma.refused = 1;
    return 0;
}

/* The jitter at x cycles: OpenCE math/periodic_functions.c:467-476 (Halo 2 reads the same
 * table, src/unknown_17ca10.cpp:425-459), scaled to 0..1 by the table's range (:494-503). */
static float jitter(float x) {
    const float a = shz_cosf(x * PLASMA_JITTER_W1) * shz_cosf(x * PLASMA_JITTER_W2);
    const float b = shz_cosf(x * PLASMA_JITTER_W3) * shz_sinf(x * PLASMA_JITTER_W4);
    const float c = shz_sinf(x * PLASMA_JITTER_W5) * shz_cosf(x * PLASMA_JITTER_W6);
    const float r = (a + b) * 0.5f + c;
    return shz_saturatef((r - PLASMA_JITTER_MIN) * (1.0f / PLASMA_JITTER_SPAN));
}

/* One axis of a noise's offset at time t (s), in tiles: a slide wraps, a jitter lies over
 * one tile. */
static float axis_offset(float t, float rate, unsigned fn) {
    if (fn != PLASMA_FN_JITTER)
        return shz_fmodf(t * rate, 1.0f);
    return jitter(shz_fmodf(t * rate, PLASMA_JITTER_CYCLES));
}

/* The frame's inputs at time t: the first noise's cosine weight and the second noise's
 * texel shifts. */
static void frame_inputs(float t, blade_plasma_frame_t *f) {
    const plasma_head_t *h = &plasma.head;
    const float wave = 0.5f + 0.5f * shz_cosf(PLASMA_TWO_PI * h->cos_rate * t);
    const float weight = h->cos_lo + (h->cos_hi - h->cos_lo) * wave;
    f->weight = (unsigned)(weight * (float)BLADE_PLASMA_ONE + 0.5f);
    for (int k = 0; k < 2; k++) {
        const int axis = PLASMA_NOISE2_AXIS + k;
        const unsigned side = k ? h->height : h->width;
        const float tiles = axis_offset(t, h->rate[axis], h->fn[axis]);
        const float wrapped = tiles - shz_floorf(tiles);
        f->shift[k] = (unsigned)(wrapped * (float)side) & (side - 1u);
    }
}

/* The copy a finished send makes current; a failed one is tried again next frame. */
static int send_finished(void) {
    if (plasma.sending == PLASMA_NONE)
        return 1;
    const int state = vram_job_poll(&plasma.job);
    if (state == VRAM_JOB_RUNNING)
        return 0;
    if (state == VRAM_JOB_DONE)
        plasma.front = plasma.sending;
    plasma.sending = PLASMA_NONE;
    return 1;
}

static void note_make_time(uint32_t us) {
    plasma.made++;
    plasma.make_us_sum += us;
    if (us > plasma.make_us_max)
        plasma.make_us_max = us;
}

/* The texture for time t made into the RAM buffer. Kept out of line: with the timer in the
 * same function, the kernel runs the SH-4 compiler out of registers. */
static __attribute__((noinline)) void fill_texture(float t) {
    blade_plasma_frame_t f;
    frame_inputs(t, &f);
    blade_plasma_make(&plasma.in, &f, plasma.ram);
}

static void make_texture(float t) {
    const uint64_t start = timer_us_gettime64();
    fill_texture(t);
    note_make_time((uint32_t)(timer_us_gettime64() - start));
}

/* Once a frame: the newest copy taken, and the next made and sent to the copy no frame on the
 * PVR still draws, when the DMA channel is free. */
static void next_frame(float t) {
    plasma.made_at = t;
    plasma.frame++;
    if (!send_finished() || !copies_ready())
        return;
    const int back = plasma.front == 0 ? 1 : 0;
    if (plasma.frame - plasma.drawn[back] < PLASMA_SETTLE_FRAMES || !vram_channel_free())
        return;
    make_texture(t);
    const int got = vram_job_start_lazy(&plasma.job, plasma.vram[back], plasma.ram,
                                        plasma.texture_bytes, NULL);
    if (got == VRAM_COPY_RUNNING)
        plasma.sending = (int8_t)back;
}

/* still's header for the 565 texture in vram: not twiddled, no VQ, no mipmaps. */
static void header_for(pvr_poly_hdr_t *out, const pvr_poly_hdr_t *still, pvr_ptr_t vram) {
    shz_memcpy32(out, still, sizeof(*out));
    out->m2.u_size = plasma.u_size;
    out->m2.v_size = plasma.v_size;
    out->m3.txr_base = to_pvr_txr_ptr(vram);
    out->m3.x32stride = 0;
    out->m3.nontwiddled = 1;
    out->m3.pixel_mode = PVR_PIXEL_MODE_RGB565;
    out->m3.vq_en = 0;
    out->m3.mipmap_en = 0;
}

int blade_plasma_header(pvr_poly_hdr_t *out, const pvr_poly_hdr_t *still, float t) {
    if (!plasma.blob || plasma.refused)
        return 0;
    if (t != plasma.made_at)
        next_frame(t);
    if (plasma.front == PLASMA_NONE)
        return 0;
    plasma.drawn[plasma.front] = plasma.frame;
    header_for(out, still, plasma.vram[plasma.front]);
    return 1;
}
#endif

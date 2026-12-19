/* The Halo 2 energy sword's glow (blade_glow.h): the glow record read at load, its two sprite
 * sheets copied once to video memory, and each frame's particles worked out from the fx time. */
#include "blade_glow.h"
#include "blade_plasma.h"
#include "dce_mem.h"

#if DCE_H2_SWORD
#include <stdio.h>
#include <arch/timer.h>
#include <dc/pvr.h>
#include <ksma_sqsend.h>
#include "vram_copy.h"

#define GLOW_MAGIC 0x574C4742u        /* "BGLW", little endian */
#define GLOW_VERSION 1u
#define GLOW_HEAD_BYTES 64u
#define GLOW_ALIGN 32u
#define GLOW_SYSTEMS 2
#define GLOW_SYSTEM_EDGE 0            /* the streaks: one emitter at every glow marker */
#define GLOW_SYSTEM_CHARGE 1          /* the sparks: one emitter at the flare marker */
#define GLOW_SHEET_SIDE 64u
#define GLOW_SHEET_BYTES (GLOW_SHEET_SIDE * GLOW_SHEET_SIDE / 2u)   /* 4 bit texels */
#define GLOW_AGE_STEPS 16u
#define GLOW_RAND_STEPS 4u
#define GLOW_TABLE (GLOW_AGE_STEPS * GLOW_RAND_STEPS)
#define GLOW_SPRITES 4u
#define GLOW_MAX_POINTS 32u
#define GLOW_SPRITE_ROWS (GLOW_SYSTEMS * GLOW_SPRITES)
#define GLOW_LIFE_STEPS 16u           /* a spark loop's life, picked from this many steps */
#define GLOW_LIFE_STEP (1.0f / 16.0f)  /* one step of the 0..1 pick */
#define GLOW_MAX_RATE 100.0f          /* particles a second: above this the record is not a glow */
#define GLOW_MAX_LIFE 4.0f            /* seconds */
#define GLOW_MAX_SPEED 4.0f           /* world units a second */
#define GLOW_MAX_PER_EMITTER 64       /* the most particles one emitter can have alive */
#define GLOW_LOOP_SECONDS 1.0f        /* blade_on's loop: the sparks fire at the start of each */
#define GLOW_LOOPS_PER_SECOND 1.0f    /* 1 / GLOW_LOOP_SECONDS */
#define GLOW_PAL_BANK 29              /* hud.c HUD_PAL_BANK: entry n white at alpha n * 17 */
/* VRAM the sheets leave free: the gameplay reserve (VRAM LEDGER), as blade_plasma.c's */
#define GLOW_VRAM_RESERVE (448u * 1024u)
#define GLOW_FAR_Z 3.0f               /* past this, another player's sword keeps every 4th streak */
#define GLOW_FAR_STEP 4u
#define GLOW_MIRROR_U (1u << 1)       /* the particle tag's flags: random U and V mirroring */
#define GLOW_MIRROR_V (1u << 2)
#define GLOW_TWO_PI 6.2831855f
#define GLOW_THIN 1e-8f               /* a squared length below this has no direction */
#define GLOW_UNIT (1.0f / 16777216.0f)   /* the top 24 bits of a hash to 0..1 */
#define GLOW_QUAD_VERTICES 4u
#define GLOW_SALT_CONE_A 0x9E3779B9u
#define GLOW_SALT_CONE_B 0x85EBCA6Bu
#define GLOW_SALT_PHASE 0xC2B2AE35u
#define GLOW_SALT_SPEED 0x27D4EB2Fu
#define GLOW_SALT_LIFE 0x165667B1u
#define GLOW_SALT_LOOP 0xD3A2646Cu
#define GLOW_SALT_POINT 0xFD7046C5u
#define GLOW_SALT_SWORD 0xB55A4F09u

enum {
    GLOW_SHEETS_WAIT = 0,     /* not in video memory yet */
    GLOW_SHEETS_SENDING = 1,
    GLOW_SHEETS_READY = 2,
    GLOW_SHEETS_REFUSED = 3   /* no video memory to spare, or the copy failed: no glow */
};

/* The record's header (h2_blade_glow.py glow_record), 64 B. */
typedef struct __attribute__((aligned(32))) {
    uint32_t magic;
    uint16_t version;
    uint16_t sheet_side;
    uint16_t age_steps;
    uint16_t rand_steps;
    uint16_t edge_points;
    uint16_t charge_points;
    uint8_t node;
    uint8_t edge_flags;
    uint8_t charge_flags;
    uint8_t pad0;
    float edge_rate;
    float edge_life;
    float edge_speed;
    float charge_rate;
    float charge_life_lo;
    float charge_life_hi;
    float charge_speed_lo;
    float charge_speed_hi;
    float charge_skip;
    float charge_duration;
    uint8_t pad1[4];
} glow_head_t;
_Static_assert(sizeof(glow_head_t) == GLOW_HEAD_BYTES, "glow_head_t: the record's header");
_Static_assert(__builtin_offsetof(glow_head_t, edge_rate) == 20, "glow_head_t: rates at 20");

/* An emitter, model space of the bind pose: the sides are tan(cone) long. */
typedef struct {
    float pos[3];
    float dir[3];
    float side_a[3];
    float side_b[3];
} glow_point_t;
_Static_assert(sizeof(glow_point_t) == 48, "glow_point_t: 48 B a point");

/* A system's values by particle age (rows) and particle random (columns). */
typedef struct {
    float half_width[GLOW_TABLE];   /* world units */
    float alpha[GLOW_TABLE];
    float frame[GLOW_TABLE];        /* 0..1 runs through the sheet's sprites once */
    float angle[GLOW_TABLE];        /* turns */
    uint32_t colour[GLOW_TABLE];    /* 0x00RRGGBB */
} glow_tables_t;

typedef struct {
    float u0;
    float v0;
    float u1;
    float v1;
} glow_rect_t;

/* One particle this frame. */
typedef struct {
    const glow_point_t *point;
    unsigned system;
    float seconds;   /* since its birth */
    float life;      /* seconds */
    float inv_life;
    float speed;     /* world units a second */
    uint32_t hash;   /* its randoms */
} glow_particle_t;

/* One sword's draw. */
typedef struct {
    const blade_glow_view_t *view;
    float scale;      /* a model length in view space */
    uint32_t seed;    /* this sword's randoms */
    uint32_t sq;
    uint32_t sent;    /* vertices */
    int open;         /* the system whose header went last; -1 none */
} glow_pass_t;

/* A quad in view space, corners in strip order. */
typedef struct {
    shz_vec3_t corner[GLOW_QUAD_VERTICES];
    glow_rect_t uv;
    uint32_t argb;
} glow_quad_t;

static struct {
    pvr_poly_hdr_t hdr[GLOW_SYSTEMS];
    const void *blob;          /* the model row holding the record; NULL none */
    glow_head_t head;
    const glow_point_t *points;
    const glow_tables_t *tables;
    const glow_rect_t *rects;
    const uint8_t *sheets;
    uint32_t record_bytes;
    float edge_step_s;         /* seconds between two streaks of one marker: 1 / rate */
    float charge_step_s;       /* seconds between two sparks */
    float edge_inv_life;
    float sprite_x[GLOW_SPRITE_ROWS];   /* a sprite's half extents over the half width */
    float sprite_y[GLOW_SPRITE_ROWS];
    float charge_life[GLOW_LIFE_STEPS];
    float charge_inv_life[GLOW_LIFE_STEPS];
    pvr_ptr_t vram;
    vram_job_t job;
    uint8_t sheets_state;
    float frame_t;             /* the fx time of the frame being counted */
    uint32_t frame_draws;      /* swords drawn this frame */
    uint32_t frame_vertices;
    uint32_t frame_us;
    uint32_t frames;           /* frames that drew a glow this load, for the cost row */
    uint32_t vertices_sum;
    uint32_t vertices_max;
    uint32_t us_sum;
    uint32_t us_max;
} glow;

static uint32_t glow_mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static float glow_unit(uint32_t hash) {
    return (float)(hash >> 8) * GLOW_UNIT;
}

static int rate_ok(float rate, float life, float speed) {
    const int r = rate > 0.0f && rate < GLOW_MAX_RATE;
    const int l = life > 0.0f && life < GLOW_MAX_LIFE;
    const int s = speed >= 0.0f && speed < GLOW_MAX_SPEED;
    return r && l && s && rate * life < (float)GLOW_MAX_PER_EMITTER;
}

static int head_ok(const glow_head_t *h) {
    const unsigned points = (unsigned)h->edge_points + h->charge_points;
    const int shape = h->magic == GLOW_MAGIC && h->version == GLOW_VERSION &&
                      h->sheet_side == GLOW_SHEET_SIDE && h->age_steps == GLOW_AGE_STEPS &&
                      h->rand_steps == GLOW_RAND_STEPS && h->edge_points &&
                      h->charge_points && points <= GLOW_MAX_POINTS;
    const int skip = h->charge_skip >= 0.0f && h->charge_skip <= 1.0f;
    const int window = h->charge_duration > 0.0f && h->charge_duration <= GLOW_LOOP_SECONDS;
    return shape && skip && window && rate_ok(h->edge_rate, h->edge_life, h->edge_speed) &&
           rate_ok(h->charge_rate, h->charge_life_hi, h->charge_speed_hi) &&
           h->charge_life_lo > 0.0f && h->charge_speed_lo >= 0.0f;
}

/* The bytes after the header up to the sheets: points, tables, sprite rectangles, padding. */
static uint32_t body_bytes(const glow_head_t *h) {
    const uint32_t points = ((uint32_t)h->edge_points + h->charge_points) * sizeof(glow_point_t);
    const uint32_t tables = GLOW_SYSTEMS * sizeof(glow_tables_t);
    const uint32_t rects = GLOW_SYSTEMS * GLOW_SPRITES * sizeof(glow_rect_t);
    const uint32_t body = points + tables + rects;
    return (body + GLOW_ALIGN - 1u) & ~(GLOW_ALIGN - 1u);
}

static void point_body(const uint8_t *body, const glow_head_t *h) {
    const uint32_t points = (uint32_t)h->edge_points + h->charge_points;
    /* Views into the record, not copies: its base is 32 B aligned (blade_glow_load) and every
     * block is a multiple of 4 B long (points 48, tables 1,280, rectangles 16). */
    glow.points = (const glow_point_t *)body;
    body += points * sizeof(glow_point_t);
    glow.tables = (const glow_tables_t *)body;
    body += GLOW_SYSTEMS * sizeof(glow_tables_t);
    glow.rects = (const glow_rect_t *)body;
}

/* Each sprite's shape: the long side keeps the half width, the short side its share of it.
 * 0 when a sprite has no area. */
static int bake_sprites(void) {
    for (unsigned k = 0; k < GLOW_SPRITE_ROWS; k++) {
        const float w = shz_fabsf(glow.rects[k].u1 - glow.rects[k].u0);
        const float h = shz_fabsf(glow.rects[k].v1 - glow.rects[k].v0);
        if (!(w > 0.0f) || !(h > 0.0f))
            return 0;
        glow.sprite_x[k] = w >= h ? 1.0f : w * shz_invf(h);
        glow.sprite_y[k] = w >= h ? h * shz_invf(w) : 1.0f;
    }
    return 1;
}

/* The lives a spark loop can pick (the emitter's random over the life range), and the
 * streaks' one life. */
static void bake_lives(const glow_head_t *h) {
    const float span = h->charge_life_hi - h->charge_life_lo;
    for (unsigned k = 0; k < GLOW_LIFE_STEPS; k++) {
        const float pick = ((float)k + 0.5f) * GLOW_LIFE_STEP;
        glow.charge_life[k] = h->charge_life_lo + span * pick;
        glow.charge_inv_life[k] = shz_invf(glow.charge_life[k]);
    }
    glow.edge_inv_life = shz_invf(h->edge_life);
}

static void stats_clear(void) {
    glow.frame_t = -1.0f;
    glow.frame_draws = 0;
    glow.frame_vertices = 0;
    glow.frame_us = 0;
    glow.frames = 0;
    glow.vertices_sum = 0;
    glow.vertices_max = 0;
    glow.us_sum = 0;
    glow.us_max = 0;
}

int blade_glow_load(const uint8_t *blob, uint32_t bytes, uint32_t at) {
    if (glow.blob)
        return 1;   /* one record a map: the first sword model's */
    if (((uintptr_t)blob | at) % GLOW_ALIGN || at > bytes || bytes - at < GLOW_HEAD_BYTES) {
        printf("BLADE GLOW: record refused, not 32 B aligned or cut short\n");
        return 0;
    }
    const glow_head_t *h = &glow.head;   /* static, 32 B aligned; no record is kept yet */
    shz_memcpy32(&glow.head, blob + at, sizeof(glow.head));
    const uint32_t need = GLOW_HEAD_BYTES + body_bytes(h) + GLOW_SYSTEMS * GLOW_SHEET_BYTES;
    if (!head_ok(h) || bytes - at < need) {
        printf("BLADE GLOW: record refused, the sword draws without its glow\n");
        return 0;
    }
    point_body(blob + at + GLOW_HEAD_BYTES, h);
    if (!bake_sprites()) {
        printf("BLADE GLOW: record refused, a sprite has no area\n");
        return 0;
    }
    bake_lives(h);
    glow.sheets = blob + at + GLOW_HEAD_BYTES + body_bytes(h);
    glow.edge_step_s = shz_invf(h->edge_rate);
    glow.charge_step_s = shz_invf(h->charge_rate);
    glow.record_bytes = need;
    glow.sheets_state = GLOW_SHEETS_WAIT;
    stats_clear();
    glow.blob = blob;
    return 1;
}

/* A frame's totals into the load's, when the fx time moves on. */
static void close_frame(void) {
    if (!glow.frame_draws)
        return;
    glow.frames++;
    glow.vertices_sum += glow.frame_vertices;
    glow.us_sum += glow.frame_us;
    if (glow.frame_vertices > glow.vertices_max)
        glow.vertices_max = glow.frame_vertices;
    if (glow.frame_us > glow.us_max)
        glow.us_max = glow.frame_us;
    glow.frame_draws = 0;
    glow.frame_vertices = 0;
    glow.frame_us = 0;
}

/* Once a load, when its sword model goes: the glow's vertices and SH-4 time a frame. */
static void print_cost(void) {
    close_frame();
    if (!glow.frames)
        return;
    printf("BLADE GLOW: %lu frames, verts avg %lu max %lu, avg %lu us, max %lu us a frame\n",
           (unsigned long)glow.frames, (unsigned long)(glow.vertices_sum / glow.frames),
           (unsigned long)glow.vertices_max, (unsigned long)(glow.us_sum / glow.frames),
           (unsigned long)glow.us_max);
}

static void sheets_free(void) {
    vram_job_cancel(&glow.job);
    if (glow.vram)
        pvr_mem_free(glow.vram);
    glow.vram = NULL;
}

void blade_glow_drop(const void *blob) {
    if (!blob || blob != glow.blob)
        return;
    print_cost();
    sheets_free();
    glow.blob = NULL;
}

void blade_glow_forget(void) {
    vram_job_cancel(&glow.job);
    glow.vram = NULL;
    if (glow.sheets_state != GLOW_SHEETS_REFUSED)
        glow.sheets_state = GLOW_SHEETS_WAIT;
}

unsigned blade_glow_node(void) {
    return glow.head.node;
}

/* Each system's header: its 4 bit sheet through the white coverage palette, added to the
 * frame, depth tested but not written. */
static void compile_headers(void) {
    for (int k = 0; k < GLOW_SYSTEMS; k++) {
        pvr_poly_cxt_t c;
        const pvr_ptr_t sheet = (pvr_ptr_t)((uintptr_t)glow.vram + k * GLOW_SHEET_BYTES);
        const int format = PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(GLOW_PAL_BANK) |
                           PVR_TXRFMT_TWIDDLED;
        pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, format, GLOW_SHEET_SIDE, GLOW_SHEET_SIDE,
                         sheet, PVR_FILTER_BILINEAR);
        c.gen.culling = PVR_CULLING_NONE;
        c.gen.alpha = PVR_ALPHA_ENABLE;
        c.blend.src = PVR_BLEND_SRCALPHA;
        c.blend.dst = PVR_BLEND_ONE;
        c.txr.env = PVR_TXRENV_MODULATEALPHA;
        c.depth.comparison = PVR_DEPTHCMP_GEQUAL;
        c.depth.write = PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&glow.hdr[k], &c);
    }
}

static void refuse(const char *why) {
    printf("BLADE GLOW: refused, %s, the sword draws without its glow\n", why);
    sheets_free();
    glow.sheets_state = GLOW_SHEETS_REFUSED;
}

/* The sheets' video memory, once a load: only while VRAM keeps the reserve. */
static int sheets_room(void) {
    if (glow.vram)
        return 1;
    const uint32_t need = GLOW_SYSTEMS * GLOW_SHEET_BYTES;
    const uint32_t free_now = pvr_mem_available();
    if (free_now < need + GLOW_VRAM_RESERVE) {
        printf("BLADE GLOW: VRAM free %lu B under %lu B\n", (unsigned long)free_now,
               (unsigned long)(need + GLOW_VRAM_RESERVE));
        refuse("no video memory to spare");
        return 0;
    }
    glow.vram = pvr_mem_malloc(need);
    if (!glow.vram) {
        refuse("the video memory allocation failed");
        return 0;
    }
    compile_headers();
    return 1;
}

/* The sheets copied from the record to video memory; 1 once they are in video memory. */
static int sheets_ready(void) {
    if (glow.sheets_state == GLOW_SHEETS_READY)
        return 1;
    if (glow.sheets_state == GLOW_SHEETS_REFUSED || !sheets_room())
        return 0;
    if (glow.sheets_state == GLOW_SHEETS_SENDING) {
        const int state = vram_job_poll(&glow.job);
        if (state == VRAM_JOB_RUNNING)
            return 0;
        if (state != VRAM_JOB_DONE) {
            refuse("the sheets' copy failed");
            return 0;
        }
        glow.sheets_state = GLOW_SHEETS_READY;
        printf("BLADE GLOW: on, VRAM %lu B, RAM %lu B record\n",
               (unsigned long)(GLOW_SYSTEMS * GLOW_SHEET_BYTES),
               (unsigned long)glow.record_bytes);
        return 1;
    }
    if (!vram_channel_free())
        return 0;
    const int got = vram_job_start_lazy(&glow.job, glow.vram, glow.sheets,
                                        GLOW_SYSTEMS * GLOW_SHEET_BYTES, NULL);
    if (got == VRAM_COPY_RUNNING)
        glow.sheets_state = GLOW_SHEETS_SENDING;
    else if (got == VRAM_COPY_FAILED)
        refuse("the sheets' copy failed");
    return 0;
}

static shz_vec3_t vec3_of(const float v[3]) {
    return shz_vec3_init(v[0], v[1], v[2]);
}

static shz_vec3_t point_to_view(const shz_mat3x4_t *m, shz_vec3_t p) {
    const shz_vec3_t x = shz_vec3_scale(m->col[0], p.x);
    const shz_vec3_t y = shz_vec3_scale(m->col[1], p.y);
    const shz_vec3_t z = shz_vec3_scale(m->col[2], p.z);
    return shz_vec3_add(shz_vec3_add(x, y), shz_vec3_add(z, m->col[3]));
}

static shz_vec3_t dir_to_view(const shz_mat3x4_t *m, shz_vec3_t d) {
    const shz_vec3_t x = shz_vec3_scale(m->col[0], d.x);
    const shz_vec3_t y = shz_vec3_scale(m->col[1], d.y);
    return shz_vec3_add(shz_vec3_add(x, y), shz_vec3_scale(m->col[2], d.z));
}

/* The particle's direction of travel, model space: inside the emitter's cone. */
static shz_vec3_t travel_dir(const glow_particle_t *p) {
    const float a = glow_unit(glow_mix(p->hash ^ GLOW_SALT_CONE_A)) * 2.0f - 1.0f;
    const float b = glow_unit(glow_mix(p->hash ^ GLOW_SALT_CONE_B)) * 2.0f - 1.0f;
    const shz_vec3_t across = shz_vec3_add(shz_vec3_scale(vec3_of(p->point->side_a), a),
                                           shz_vec3_scale(vec3_of(p->point->side_b), b));
    return shz_vec3_add(vec3_of(p->point->dir), across);
}

/* The table cell for the particle's age and its random. */
static unsigned table_cell(const glow_particle_t *p) {
    unsigned age = (unsigned)(p->seconds * p->inv_life * (float)GLOW_AGE_STEPS);
    if (age >= GLOW_AGE_STEPS)
        age = GLOW_AGE_STEPS - 1u;
    return age * GLOW_RAND_STEPS + (p->hash & (GLOW_RAND_STEPS - 1u));
}

/* The sprite row for frame f, nearest (the PVR has no crossfade). */
static unsigned sprite_row(const glow_particle_t *p, float f) {
    const unsigned at = (unsigned)(shz_fmaxf(f, 0.0f) * (float)GLOW_SPRITES) % GLOW_SPRITES;
    return p->system * GLOW_SPRITES + at;
}

/* The sprite's corners, mirrored by the randoms. */
static glow_rect_t sprite_uv(const glow_particle_t *p, unsigned row) {
    const unsigned flags = p->system ? glow.head.charge_flags : glow.head.edge_flags;
    glow_rect_t r = glow.rects[row];
    if ((flags & GLOW_MIRROR_U) && (p->hash & 4u)) {
        const float u = r.u0;
        r.u0 = r.u1;
        r.u1 = u;
    }
    if ((flags & GLOW_MIRROR_V) && (p->hash & 8u)) {
        const float v = r.v0;
        r.v0 = r.v1;
        r.v1 = v;
    }
    return r;
}

/* The quad's axes in view space: x along the travel, y across it facing the eye, both
 * turned by angle (turns). */
static void quad_axes(shz_vec3_t travel, shz_vec3_t centre, float angle, shz_vec3_t ax[2]) {
    shz_vec3_t x = travel;
    shz_vec3_t y = shz_vec3_cross(travel, centre);
    const float xx = shz_vec3_magnitude_sqr(x);
    const float yy = shz_vec3_magnitude_sqr(y);
    if (xx < GLOW_THIN || yy < GLOW_THIN * xx * shz_vec3_magnitude_sqr(centre)) {
        x = shz_vec3_init(1.0f, 0.0f, 0.0f);   /* end on to the eye: face the screen */
        y = shz_vec3_init(0.0f, 1.0f, 0.0f);
    } else {
        x = shz_vec3_normalize(x);
        y = shz_vec3_normalize(y);
    }
    const shz_sincos_t r = shz_sincosf(angle * GLOW_TWO_PI);
    ax[0] = shz_vec3_add(shz_vec3_scale(x, r.cos), shz_vec3_scale(y, r.sin));
    ax[1] = shz_vec3_sub(shz_vec3_scale(y, r.cos), shz_vec3_scale(x, r.sin));
}

/* The quad's corners: half extents hx along x and hy along y, the sprite's own shape. */
static int quad_corners(const glow_pass_t *pass, shz_vec3_t centre, const shz_vec3_t ax[2],
                        float hx, float hy, glow_quad_t *q) {
    for (unsigned k = 0; k < GLOW_QUAD_VERTICES; k++) {
        const float sx = (k & 1u) ? hx : -hx;
        const float sy = (k & 2u) ? -hy : hy;
        const shz_vec3_t c = shz_vec3_add(centre, shz_vec3_add(shz_vec3_scale(ax[0], sx),
                                                               shz_vec3_scale(ax[1], sy)));
        if (c.z < pass->view->near_z)
            return 0;
        q->corner[k] = c;
    }
    return 1;
}

/* The particle as a view space quad; 0 when it is not drawn (clear, or too near). */
static int particle_quad(const glow_pass_t *pass, const glow_particle_t *p, glow_quad_t *q) {
    const shz_mat3x4_t *node = pass->view->node;
    const shz_vec3_t dir = travel_dir(p);
    const shz_vec3_t at = shz_vec3_add(vec3_of(p->point->pos),
                                       shz_vec3_scale(dir, p->speed * p->seconds));
    const shz_vec3_t centre = point_to_view(node, at);
    if (centre.z < pass->view->near_z)
        return 0;
    const glow_tables_t *tb = &glow.tables[p->system];
    const unsigned cell = table_cell(p);
    const uint32_t alpha = (uint32_t)(shz_saturatef(tb->alpha[cell]) * 255.0f + 0.5f);
    if (!alpha)
        return 0;
    q->argb = alpha << 24 | (tb->colour[cell] & 0x00FFFFFFu);
    const unsigned row = sprite_row(p, tb->frame[cell]);
    q->uv = sprite_uv(p, row);
    const float half = tb->half_width[cell] * pass->scale;
    const float hx = half * glow.sprite_x[row];
    const float hy = half * glow.sprite_y[row];
    shz_vec3_t ax[2];
    quad_axes(dir_to_view(node, dir), centre, tb->angle[cell], ax);
    return quad_corners(pass, centre, ax, hx, hy, q);
}

static void send_quad(glow_pass_t *pass, unsigned system, const glow_quad_t *q) {
    const blade_glow_view_t *v = pass->view;
    if (pass->open != (int)system) {
        pass->sq = ksma_sqsend_hdr(pass->sq, &glow.hdr[system]);
        pass->open = (int)system;
    }
    for (unsigned k = 0; k < GLOW_QUAD_VERTICES; k++) {
        const shz_vec3_t c = q->corner[k];
        const float inv = shz_invf_fsrra(c.z);
        const uint32_t cmd = k == GLOW_QUAD_VERTICES - 1u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        pass->sq = ksma_sqsend_vtx(pass->sq, cmd, v->cx + c.x * inv * v->sx,
                                   v->cy - c.y * inv * v->sy, inv,
                                   (k & 1u) ? q->uv.u1 : q->uv.u0,
                                   (k & 2u) ? q->uv.v1 : q->uv.v0, q->argb);
    }
    pass->sent += GLOW_QUAD_VERTICES;
}

static void draw_particle(glow_pass_t *pass, const glow_particle_t *p) {
    if (pass->sent + GLOW_QUAD_VERTICES > pass->view->room)
        return;
    glow_quad_t q;
    if (particle_quad(pass, p, &q))
        send_quad(pass, p->system, &q);
}

/* The streaks: each glow marker emits at a steady rate from its own start. */
static void draw_edge_point(glow_pass_t *pass, unsigned index) {
    const glow_head_t *h = &glow.head;
    const float t = pass->view->t;
    const uint32_t key = glow_mix(index * GLOW_SALT_POINT ^ pass->seed);
    const float phase = glow_unit(glow_mix(key ^ GLOW_SALT_PHASE)) * glow.edge_step_s;
    const int newest = (int)shz_floorf((t - phase) * h->edge_rate);
    glow_particle_t p;
    p.point = &glow.points[index];
    p.system = GLOW_SYSTEM_EDGE;
    p.life = h->edge_life;
    p.inv_life = glow.edge_inv_life;
    p.speed = h->edge_speed;
    for (int k = newest; k > newest - GLOW_MAX_PER_EMITTER; k--) {
        p.seconds = t - (phase + (float)k * glow.edge_step_s);
        if (p.seconds >= h->edge_life)
            break;
        if (p.seconds < 0.0f)
            continue;
        p.hash = glow_mix(key ^ (uint32_t)k);
        draw_particle(pass, &p);
    }
}

/* The sparks of the loop starting at `loop` seconds: a short burst, skipped on some loops. */
static void draw_charge_loop(glow_pass_t *pass, int loop) {
    const glow_head_t *h = &glow.head;
    const uint32_t key = glow_mix((uint32_t)loop * GLOW_SALT_LOOP ^ pass->seed);
    if (glow_unit(key) < h->charge_skip)
        return;
    const float e_speed = glow_unit(glow_mix(key ^ GLOW_SALT_SPEED));
    const unsigned life_step = glow_mix(key ^ GLOW_SALT_LIFE) & (GLOW_LIFE_STEPS - 1u);
    const float start = (float)loop * GLOW_LOOP_SECONDS;
    const float phase = glow_unit(glow_mix(key ^ GLOW_SALT_PHASE)) * glow.charge_step_s;
    glow_particle_t p;
    p.system = GLOW_SYSTEM_CHARGE;
    p.life = glow.charge_life[life_step];
    p.inv_life = glow.charge_inv_life[life_step];
    p.speed = h->charge_speed_lo + (h->charge_speed_hi - h->charge_speed_lo) * e_speed;
    for (int k = 0; k < GLOW_MAX_PER_EMITTER; k++) {
        const float born = phase + (float)k * glow.charge_step_s;
        if (born >= h->charge_duration)
            break;
        p.seconds = pass->view->t - (start + born);
        if (p.seconds < 0.0f || p.seconds >= p.life)
            continue;
        for (unsigned n = 0; n < h->charge_points; n++) {
            p.point = &glow.points[h->edge_points + n];
            p.hash = glow_mix(key ^ (uint32_t)(k * GLOW_MAX_POINTS + n));
            draw_particle(pass, &p);
        }
    }
}

static void draw_charge(glow_pass_t *pass) {
    const float t = pass->view->t;
    const int last = (int)shz_floorf(t * GLOW_LOOPS_PER_SECOND);
    const int first = (int)shz_floorf((t - glow.head.charge_life_hi) * GLOW_LOOPS_PER_SECOND);
    for (int loop = first; loop <= last; loop++)
        draw_charge_loop(pass, loop);
}

/* Another player's sword past GLOW_FAR_Z, or its far model, keeps every 4th streak. */
static unsigned edge_step(const blade_glow_view_t *v) {
    if (v->first_person)
        return 1u;
    return v->lod || v->node->col[3].z > GLOW_FAR_Z ? GLOW_FAR_STEP : 1u;
}

static void count_draw(float t, uint32_t vertices, uint32_t us) {
    if (t != glow.frame_t) {
        close_frame();
        glow.frame_t = t;
    }
    glow.frame_draws++;
    glow.frame_vertices += vertices;
    glow.frame_us += us;
}

static uint32_t draw_sword(const blade_glow_view_t *v, uint32_t sword) {
    glow_pass_t pass;
    pass.view = v;
    pass.scale = shz_vec3_magnitude(v->node->col[0]);
    pass.seed = glow_mix(sword * GLOW_SALT_SWORD);
    pass.sent = 0;
    pass.open = -1;
    pass.sq = ksma_sqsend_begin();
    const unsigned step = edge_step(v);
    for (unsigned n = 0; n < glow.head.edge_points; n += step)
        draw_edge_point(&pass, n);
    draw_charge(&pass);
    ksma_sqsend_end(pass.sq);
    return pass.sent;
}

uint32_t blade_glow_draw(const blade_glow_view_t *v) {
    if (!glow.blob || !v->node || !sheets_ready())
        return 0;
    const uint32_t others = v->t == glow.frame_t ? glow.frame_draws : 0u;
    const uint32_t sword = v->first_person ? 0u : 1u + others;   /* the held sword keeps its seed */
    const uint64_t start = timer_us_gettime64();
    const uint32_t sent = draw_sword(v, sword);
    count_draw(v->t, sent, (uint32_t)(timer_us_gettime64() - start));
    return sent;
}
#endif

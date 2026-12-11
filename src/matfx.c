/* Material effects (matfx.h): OpenCE effects.c effect_update / effect_generate_particles for the effects of the foot tables. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "matfx.h"
#include "vehicle_fx_density.h"   /* VEHICLE PARTICLES: the vehicles' effects at the option's share of OpenCE's counts */
#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

/* matfx.bin ('DCMX', tools/assets/export_matfx.py) */
#define HEADER_BYTES 32u
#define FOOT_BYTES (MATFX_EVENTS * MATFX_MATERIALS)
#define VEHI_BYTES 8u
#define RECIPE_BYTES 4u
#define EVENT_BYTES 24u
#define EMITTER_BYTES 112u
#define PART_BYTES 44u
#define SPRITE_BYTES 20u
#define NONE8 255
#define NONE16 0xFFFFu
#define TWO_PI 6.2831853f

/* effects.c :239-283 scale bits of a particle row */
enum { BIT_VELOCITY = 0, BIT_CONE = 2, BIT_ANGULAR = 3, BIT_COUNT = 5, BIT_RADIUS_DIST = 7, BIT_RADIUS = 9, BIT_TINT = 11 };
/* effects.c :226 particle row flags */
enum { ROW_RANDOM_ORIENTATION = 1u << 1, ROW_TINT_SHIFT = 3 };
/* part flags (Invader ParticleFlags): random horizontal / vertical mirroring */
enum { PART_MIRROR_U = 1u << 10, PART_MIRROR_V = 1u << 11 };

typedef struct {   /* emitter row as stored (112 bytes; read with memcpy) */
    uint16_t part;
    uint8_t flags, distribution, environment, disposition, camera, pad;
    uint16_t count[2];
    uint32_t scale_a, scale_b;
    float direction[3], offset[3], dist_radius[2], velocity[2], cone, angular[2], radius[2], tint_lo[4], tint_hi[4];
} emitter_t;
_Static_assert(sizeof(emitter_t) == EMITTER_BYTES, "DCMX emitter row");

typedef struct {
    uint32_t bitmap;
    uint16_t first_sprite, sprite_count;
    uint8_t blend, orientation;
    uint16_t flags;
    float life[2], fade_in, fade_out, radius_anim[2], grav, drag_k;
} part_t;
_Static_assert(sizeof(part_t) == PART_BYTES, "DCMX part row");

typedef struct { float skip, delay[2], duration[2]; uint16_t first_emitter, emitter_count; } event_t;
_Static_assert(sizeof(event_t) == EVENT_BYTES, "DCMX event row");

static struct {
    uint8_t *buf;
    unsigned feet, vehis, recipes, events, emitters, parts, sprites;
    int vehicle_foot;
    uint32_t o_feet, o_vehis, o_recipes, o_events, o_emitters, o_parts, o_sprites;   /* offsets into buf */
} T = { .vehicle_foot = -1 };

typedef struct {
    uint8_t live, fresh, in_duration, recipe;
    uint8_t death;                    /* a vehicle death effect (matfx_effect): at most MATFX_DEATH_LIVE of them run at once */
    uint8_t vehicle;                  /* a vehicle's effect (a tyre slip event, the death effect): its counts take VEHICLE PARTICLES' share (vehicle_fx_density) */
    uint8_t event;                    /* index inside the recipe */
    uint8_t under;                    /* the effect's point is under water (tested once at start: an unattached effect never moves) */
    uint8_t counts[MATFX_EMITTERS];   /* effect->particle_counts of the event in duration */
    float event_time, event_duration, last_fraction, scale_a;
    float pos[3], fwd[3], left[3], up[3];   /* the marker matrix (effect_marker_list_get_marker :1387) */
    uint32_t serial;
} live_t;

static live_t live[MATFX_LIVE];
static uint32_t serial;
static matfx_stats_t stats;
static int tier = 1, first_person = 1;
static float eye[3];
static int (*visible_fn)(const float p[3]);
static int (*water_fn)(const float p[3]);
static uint32_t rng = 0x2545f491u;

static const float count_scale[MATFX_TIERS] = { 0.25f, 0.34f, 0.5f, 1.0f };

/* ---- tables ---- */

void matfx_free(void) {
    free(T.buf);
    dce_memset(&T, 0, sizeof(T));
    T.vehicle_foot = -1;
    dce_memset(live, 0, sizeof(live));
}

int matfx_loaded(void) { return T.buf != NULL; }

static const uint8_t *foot_row(unsigned foot) { return T.buf + T.o_feet + foot * FOOT_BYTES; }
static void get_event(unsigned i, event_t *e) { dce_memcpy(e, T.buf + T.o_events + i * EVENT_BYTES, sizeof(*e)); }
static void get_emitter(unsigned i, emitter_t *m) { dce_memcpy(m, T.buf + T.o_emitters + i * EMITTER_BYTES, sizeof(*m)); }
static void get_part(unsigned i, part_t *p) { dce_memcpy(p, T.buf + T.o_parts + i * PART_BYTES, sizeof(*p)); }
static void get_recipe(unsigned i, unsigned *first, unsigned *count) {
    uint16_t v[2];
    dce_memcpy(v, T.buf + T.o_recipes + i * RECIPE_BYTES, 4);
    *first = v[0]; *count = v[1];
}

static int validate(void) {   /* every index in range: the runtime never range checks again */
    for (unsigned f = 0; f < T.feet; f++)
        for (unsigned k = 0; k < FOOT_BYTES; k++)
            if (foot_row(f)[k] != NONE8 && foot_row(f)[k] >= T.recipes) return -1;
    for (unsigned i = 0; i < T.vehis; i++)
        if (T.buf[T.o_vehis + i * VEHI_BYTES + 4] >= T.feet) return -1;
    for (unsigned i = 0; i < T.recipes; i++) {
        unsigned first, count;
        get_recipe(i, &first, &count);
        if (!count || first + count > T.events || count > 255) return -1;
    }
    for (unsigned i = 0; i < T.events; i++) {
        event_t e;
        get_event(i, &e);
        if (e.emitter_count > MATFX_EMITTERS || e.first_emitter + e.emitter_count > T.emitters) return -1;
    }
    for (unsigned i = 0; i < T.emitters; i++) {
        emitter_t m;
        get_emitter(i, &m);
        if (m.part >= T.parts || m.distribution > 5) return -1;
    }
    for (unsigned i = 0; i < T.parts; i++) {
        part_t p;
        get_part(i, &p);
        if (!p.sprite_count || p.first_sprite + p.sprite_count > T.sprites) return -1;
    }
    return 0;
}

int matfx_load(const char *path) {
    matfx_free();
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = n >= (long)HEADER_BYTES ? malloc((size_t)n) : NULL;
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(buf); return -1; }
    fclose(f);
    uint16_t h[10];
    dce_memcpy(h, buf + 4, sizeof(h));
    if (memcmp(buf, "DCMX", 4) || h[0] != 1) { free(buf); return -1; }
    T.feet = h[1]; T.vehicle_foot = h[2] == NONE16 ? -1 : h[2]; T.vehis = h[3]; T.recipes = h[4]; T.events = h[5];
    T.emitters = h[6]; T.parts = h[7]; T.sprites = h[8];
    T.o_feet = HEADER_BYTES;
    T.o_vehis = T.o_feet + T.feet * FOOT_BYTES;
    T.o_recipes = T.o_vehis + T.vehis * VEHI_BYTES;
    T.o_events = T.o_recipes + T.recipes * RECIPE_BYTES;
    T.o_emitters = T.o_events + T.events * EVENT_BYTES;
    T.o_parts = T.o_emitters + T.emitters * EMITTER_BYTES;
    T.o_sprites = T.o_parts + T.parts * PART_BYTES;
    T.buf = buf;
    if ((size_t)n != T.o_sprites + T.sprites * SPRITE_BYTES || (T.vehicle_foot >= 0 && (unsigned)T.vehicle_foot >= T.feet) || validate()) {
        matfx_free();
        return -1;
    }
    return 0;
}

void matfx_reset(void) {
    dce_memset(live, 0, sizeof(live));
    dce_memset(&stats, 0, sizeof(stats));
    serial = 0;
}

void matfx_set_tier(int t) { tier = t < 0 ? 0 : t >= MATFX_TIERS ? MATFX_TIERS - 1 : t; }
int matfx_tier(void) { return tier; }
float matfx_count_scale(int t) { return count_scale[t < 0 ? 0 : t >= MATFX_TIERS ? MATFX_TIERS - 1 : t]; }
void matfx_set_visible_fn(int (*fn)(const float p[3])) { visible_fn = fn; }
void matfx_frame(const float e[3], int fp) { dce_memcpy(eye, e,
    sizeof(eye)); first_person = fp != 0; }
const matfx_stats_t *matfx_stats(void) { return &stats; }

unsigned matfx_live(void) {
    unsigned n = 0;
    for (unsigned i = 0; i < MATFX_LIVE; i++) n += live[i].live;
    return n;
}

int matfx_vehicle_foot(uint32_t vehi_tag) {
    for (unsigned i = 0; T.buf && i < T.vehis; i++) {
        uint32_t tag;
        dce_memcpy(&tag, T.buf + T.o_vehis + i * VEHI_BYTES, 4);
        if (tag == vehi_tag) return T.buf[T.o_vehis + i * VEHI_BYTES + 4];
    }
    return -1;
}

/* ---- OpenCE helpers ---- */

static float frand(void) {   /* 0..1; DREAMCAST ADAPTATION: a module xorshift for OpenCE's local random seed */
    uint32_t x = rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    rng = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

/* effects.c effect_evaluate_function_integral :2666 */
float matfx_distribution_integral(int function, float fraction) {
    if (fraction == -1.0f) return 0.0f;
    switch (function) {
    case 0: return 1.0f;                                       /* start */
    case 1: return fraction < 1.0f ? 0.0f : 1.0f;              /* end */
    case 3: return fraction * fraction;                        /* buildup */
    case 4: return (2.0f - fraction) * fraction;               /* falloff */
    case 5: return (3.0f - (fraction + fraction)) * fraction * fraction;   /* buildup and falloff */
    default: return fraction;                                  /* constant */
    }
}

/* bitmap_utilities.c real_rgb_color_to_real_hsv_color :2456 */
static void rgb_to_hsv(const float c[3], float hsv[3]) {
    float v = c[1] > c[2] ? c[1] : c[2];
    if (c[0] > v) v = c[0];
    float lo = c[1] > c[2] ? c[2] : c[1];
    if (c[0] < lo) lo = c[0];
    float d = v - lo, s = v == 0.0f ? 0.0f : d / v, h = 0.0f;
    if (s != 0.0f) {
        if (c[0] == v) h = (c[1] - c[2]) / d;
        else if (c[1] == v) h = (c[2] - c[0]) / d + 2.0f;
        else h = (c[0] - c[1]) / d + 4.0f;
        h *= 1.0f / 6.0f;
        if (h < 0.0f) h += 1.0f;
    }
    hsv[0] = h; hsv[1] = s; hsv[2] = v;
}

/* bitmap_utilities.c real_hsv_color_to_real_rgb_color */
static void hsv_to_rgb(const float hsv[3], float c[3]) {
    float v = hsv[2], s = hsv[1];
    if (s == 0.0f) { c[0] = c[1] = c[2] = v; return; }
    float h = hsv[0] * 6.0f;
    long sector = (long)h;
    if ((float)sector > h) sector--;
    h -= (float)sector;
    float p = (1.0f - s) * v, q = (1.0f - h * s) * v, t = (1.0f - (1.0f - h) * s) * v;
    switch (sector) {
    case 0: c[0] = v; c[1] = t; c[2] = p; break;
    case 1: c[0] = q; c[1] = v; c[2] = p; break;
    case 2: c[0] = p; c[1] = v; c[2] = t; break;
    case 3: c[0] = p; c[1] = q; c[2] = v; break;
    case 4: c[0] = t; c[1] = p; c[2] = v; break;
    case 5: c[0] = v; c[1] = p; c[2] = q; break;
    default: c[0] = c[1] = c[2] = v; break;
    }
}

/* bitmap_utilities.c rgb_colors_interpolate :2683; mode bit 0 hsv, bit 1 the long hue path (effects.c :2139 flags >> 3 & 3) */
void matfx_tint(int mode, const float lower[3], const float upper[3], float t, float out[3]) {
    if (!(mode & 1)) {
        for (int k = 0; k < 3; k++) out[k] = shz_lerpf(lower[k], upper[k], t);
        return;
    }
    float a[3], b[3], r[3];
    rgb_to_hsv(lower, a);
    rgb_to_hsv(upper, b);
    if ((shz_fabsf(a[0] - b[0]) > 0.5f) != ((mode & 2) != 0)) {
        if (a[0] < b[0]) a[0] += 1.0f; else b[0] += 1.0f;
    }
    for (int k = 0; k < 3; k++) r[k] = shz_lerpf(a[k], b[k], t);
    if (r[0] > 1.0f) r[0] -= 1.0f;
    hsv_to_rgb(r, out);
}

/* effects.c effect_scale :2470 (scale_b is 0 for every material effect: material_effect_new passes 0.f) */
static float row_scale(const live_t *e, const emitter_t *m, int bit) {
    float s = 1.0f;
    if (m->scale_a >> bit & 1u) s *= e->scale_a;
    if (m->scale_b >> bit & 1u) s *= 0.0f;
    return s;
}

/* effects.c effect_real_random_range :2487: lower x scale(bit) + random(0, (upper - lower) x scale(bit + 1)) */
static float row_range(const live_t *e, const emitter_t *m, float lo, float hi, int bit) {
    return lo * row_scale(e, m, bit) + frand() * (hi - lo) * row_scale(e, m, bit + 1);
}

/* a uniform random unit vector (DREAMCAST ADAPTATION: OpenCE reads a geosphere direction table, random_math.c :226) */
static __attribute__((noinline)) shz_vec3_t random_direction(void) {
    float z = 2.0f * frand() - 1.0f, r = shz_sqrtf(shz_fmaxf(0.0f, 1.0f - z * z));
    shz_sincos_t sc = shz_sincosf(TWO_PI * frand());
    return shz_vec3_init(r * sc.cos, r * sc.sin, z);
}

/* local (forward, left, up) -> world through the marker frame */
static __attribute__((noinline)) shz_vec3_t to_world(const live_t *e, const float v[3]) {
    shz_vec3_t f = shz_vec3_scale(shz_vec3_init(e->fwd[0], e->fwd[1], e->fwd[2]), v[0]);
    shz_vec3_t l = shz_vec3_scale(shz_vec3_init(e->left[0], e->left[1], e->left[2]), v[1]);
    shz_vec3_t u = shz_vec3_scale(shz_vec3_init(e->up[0], e->up[1], e->up[2]), v[2]);
    return shz_vec3_add(shz_vec3_add(f, l), u);
}

/* effect_random_translational_velocity :2512: the row direction turned by random(0, cone) about a random axis
 * (rotate_vector_about_axis = the quaternion rotation), times random(velocity) */
static __attribute__((noinline)) shz_vec3_t row_direction(const live_t *e, const emitter_t *m) {
    shz_vec3_t d = shz_vec3_init(m->direction[0], m->direction[1], m->direction[2]);
    float angle = frand() * m->cone * row_scale(e, m, BIT_CONE);
    if (angle != 0.0f) d = shz_quat_transform_vec3(shz_quat_from_axis_angle(random_direction(), angle), d);
    float w[3] = { d.x, d.y, d.z };
    return to_world(e, w);
}

/* ---- particles ---- */

static __attribute__((noinline)) void spawn_particle(fx_t *fx, const live_t *e, const emitter_t *m) {
    part_t part;
    get_part(m->part, &part);
    float er = row_range(e, m, m->dist_radius[0], m->dist_radius[1], BIT_RADIUS_DIST);
    shz_vec3_t rnd = random_direction(), off = to_world(e, m->offset);
    float pos[3] = { e->pos[0] + rnd.x * er + off.x, e->pos[1] + rnd.y * er + off.y, e->pos[2] + rnd.z * er + off.z };
    shz_vec3_t dir = row_direction(e, m);
    float speed = row_range(e, m, m->velocity[0], m->velocity[1], BIT_VELOCITY);
    float radius = row_range(e, m, m->radius[0], m->radius[1], BIT_RADIUS);
    float spin = row_range(e, m, m->angular[0], m->angular[1], BIT_ANGULAR);
    float rot = (m->flags & ROW_RANDOM_ORIENTATION) ? frand() * TWO_PI : 0.0f;
    float t = ((m->scale_a | m->scale_b) >> BIT_TINT & 1u) ? row_scale(e, m, BIT_TINT) : frand();   /* effects.c :2121-2130 */
    float rgb[3];
    matfx_tint((m->flags >> ROW_TINT_SHIFT) & 3, m->tint_lo + 1, m->tint_hi + 1, t, rgb);
    float alpha = shz_lerpf(m->tint_lo[0], m->tint_hi[0], t);
    /* particle_new :810: one sprite of the part's sequence (DREAMCAST ADAPTATION: no sprite animation), life, radius animation */
    unsigned s = part.first_sprite + (unsigned)(frand() * part.sprite_count) % part.sprite_count;
    const uint8_t *sp = T.buf + T.o_sprites + s * SPRITE_BYTES;
    float uv[4];
    dce_memcpy(uv, sp + 4, sizeof(uv));
    if ((part.flags & PART_MIRROR_U) && frand() < 0.5f) { float x = uv[0]; uv[0] = uv[2]; uv[2] = x; }
    if ((part.flags & PART_MIRROR_V) && frand() < 0.5f) { float x = uv[1]; uv[1] = uv[3]; uv[3] = x; }
    float life = shz_lerpf(part.life[0], part.life[1], frand());
    if (!(life > 0.0f)) return;
    fx_particle_t *p = fx_spawn_sprite(fx, part.bitmap, sp[0], uv, (part.blend ? FX_ADDITIVE : 0u) | FX_FADE_TIMES | (part.orientation == 1 ? FX_PARALLEL : 0u), pos, life,
                                       part.radius_anim[0] * radius, part.radius_anim[1] * radius);
    if (!p) return;
    p->vel[0] = dir.x * speed; p->vel[1] = dir.y * speed; p->vel[2] = dir.z * speed;
    p->grav = part.grav;
    p->drag_k = part.drag_k;
    p->rot = rot;
    p->spin = spin;
    dce_memcpy(p->rgb, rgb, sizeof(rgb));
    p->alpha = shz_clampf(alpha, 0.0f, 1.0f);
    p->fade_in = part.fade_in;
    p->fade_out = part.fade_out;
    stats.particles++;
}

/* effects.c effect_allowed_by_environment :2595 (anywhere always; air only = not underwater; water only = underwater; vacuum never; the
 * effect's point is tested once at start, src/water.h), effect_part_allowed_by_disposition :2633 (a material effect is never nonviolent) and
 * the camera mode draw flags :2153-2156 */
static int row_allowed(const live_t *e, const emitter_t *m) {
    if (m->environment == 3) return 0;                                      /* vacuum */
    if (m->environment == 1 && e->under) { stats.env_air++; return 0; }     /* air only, under water */
    if (m->environment == 2 && !e->under) { stats.env_water++; return 0; }  /* water only, in air */
    if (m->disposition == 2) return 0;                         /* nonviolent mode only */
    if (m->camera == 1 && !first_person) return 0;             /* only in first person */
    if (m->camera == 2 && first_person) return 0;              /* only in third person */
    return 1;
}

/* effect_generate_particles :1900 */
static void generate(fx_t *fx, live_t *e, const event_t *ev) {
    float fraction = e->event_duration > 0.0f ? e->event_time / e->event_duration : 1.0f;
    for (unsigned k = 0; k < ev->emitter_count; k++) {
        emitter_t m;
        get_emitter(ev->first_emitter + k, &m);
        if (!row_allowed(e, &m)) continue;
        long last = (long)(matfx_distribution_integral(m.distribution, e->last_fraction) * e->counts[k]);
        long delta = (long)(matfx_distribution_integral(m.distribution, fraction) * e->counts[k]) - last;
        for (long i = 0; i < delta; i++) spawn_particle(fx, e, &m);
    }
    e->last_fraction = fraction;
}

/* ---- effects ---- */

static void set_event(live_t *e, unsigned event) {   /* effects.c effect_set_event :2816 */
    unsigned first, count;
    get_recipe(e->recipe, &first, &count);
    if (event >= count) return;
    event_t ev;
    get_event(first + event, &ev);
    e->in_duration = 0;
    e->event = (uint8_t)event;
    e->event_time = 0.0f;
    e->event_duration = shz_lerpf(ev.delay[0], ev.delay[1], frand());
}

/* the particle counts of an event entering its duration (effect_update :2432-2458), times the tier's count scale */
static void roll_counts(live_t *e, const event_t *ev) {
    float k = count_scale[tier];
    dce_memset(e->counts, 0, sizeof(e->counts));
    for (unsigned i = 0; i < ev->emitter_count; i++) {
        emitter_t m;
        get_emitter(ev->first_emitter + i, &m);
        float c = (float)(uint8_t)(long)row_range(e, &m, (float)m.count[0], (float)m.count[1], BIT_COUNT);
        if (k < 1.0f) c = shz_floorf(c * k + frand());   /* DREAMCAST ADAPTATION: the tier's share, rounded at random */
        if (e->vehicle) c = (float)vehicle_fx_count((unsigned)c, vehicle_fx_density());   /* DEPARTURE: VEHICLE PARTICLES (src/vehicle_fx_density.h), deterministic, at least 1 */
        e->counts[i] = (uint8_t)(c > 255.0f ? 255.0f : c);
    }
}

/* effects.c effect_update :2182 for an unattached, non-looping effect */
static void step(fx_t *fx, live_t *e, float dt) {
    if (visible_fn && !visible_fn(e->pos)) { e->live = 0; stats.invisible++; return; }   /* :2297-2324: not looping, deleted */
    unsigned first, count;
    get_recipe(e->recipe, &first, &count);
    for (int iteration = 0; dt >= 0.0f; iteration++) {
        if (iteration >= MATFX_MAX_EVENTS_PER_UPDATE) break;
        int completed;
        if (e->event_duration - e->event_time <= dt) {
            dt -= e->event_duration - e->event_time;
            completed = 1;
            e->event_time = e->event_duration;
        } else {
            e->event_time += dt;
            completed = 0;
            dt = -1.0f;
        }
        event_t ev;
        get_event(first + e->event, &ev);
        if (e->in_duration) {
            generate(fx, e, &ev);
            if (!completed) continue;
            unsigned next = e->event + 1u;
            while (next < count) {   /* the skip fraction of every later event; event 0 is never skipped (set at creation) */
                event_t nx;
                get_event(first + next, &nx);
                if (!(frand() < nx.skip)) break;
                next++;
            }
            if (next >= count) { e->live = 0; return; }
            set_event(e, next);
        } else if (completed) {
            e->in_duration = 1;
            e->event_time = 0.0f;
            e->last_fraction = -1.0f;
            e->event_duration = shz_lerpf(ev.duration[0], ev.duration[1], frand());
            roll_counts(e, &ev);
        }
    }
}

void matfx_update(fx_t *fx, float dt) {
    if (!T.buf) return;
    if (!(dt >= 0.0f)) dt = 0.0f;
    for (unsigned i = 0; i < MATFX_LIVE; i++) {
        live_t *e = &live[i];
        if (!e->live) continue;
        if (e->fresh) { e->fresh = 0; step(fx, e, 0.0f); }   /* effect_new_unattached_from_markers: effect_update(index, 0) */
        else step(fx, e, dt);
    }
}

/* effect_marker_list_get_marker :1387: forward = the marker forward, up = perpendicular3d(forward) normalised, left = up x forward */
static __attribute__((noinline)) void marker_frame(live_t *e, const float forward[3]) {
    shz_vec3_t f = shz_vec3_normalize_safe(shz_vec3_init(forward[0], forward[1], forward[2]));
    if (shz_vec3_dot(f, f) < 0.5f) f = shz_vec3_init(0.0f, 0.0f, 1.0f);
    float ax = shz_fabsf(f.x), ay = shz_fabsf(f.y), az = shz_fabsf(f.z);
    shz_vec3_t u;   /* real_math.c perpendicular3d :145 */
    if (ax <= ay && ax <= az) u = shz_vec3_init(0.0f, f.z, -f.y);
    else if (ay <= az) u = shz_vec3_init(-f.z, 0.0f, f.x);
    else u = shz_vec3_init(f.y, -f.x, 0.0f);
    u = shz_vec3_normalize_safe(u);
    shz_vec3_t l = shz_vec3_cross(u, f);
    e->fwd[0] = f.x; e->fwd[1] = f.y; e->fwd[2] = f.z;
    e->up[0] = u.x; e->up[1] = u.y; e->up[2] = u.z;
    e->left[0] = l.x; e->left[1] = l.y; e->left[2] = l.z;
}

static void start(unsigned recipe, const float point[3], const float forward[3], float scale, int death, int vehicle) {
    live_t *e = NULL;
    if (death) {   /* DREAMCAST ADAPTATION: the third live death effect replaces the oldest one (the Dreamcast pool is 32..128 sprites, the tag runs 240 to 360 burning particles) */
        unsigned count = 0;
        live_t *oldest = NULL;
        for (unsigned i = 0; i < MATFX_LIVE; i++)
            if (live[i].live && live[i].death) {
                count++;
                if (!oldest || (int32_t)(live[i].serial - oldest->serial) < 0) oldest = &live[i];
            }
        if (count >= MATFX_DEATH_LIVE && oldest) { e = oldest; stats.death_recycled++; }
    }
    for (unsigned i = 0; i < MATFX_LIVE && !e; i++)
        if (!live[i].live) e = &live[i];
    if (!e) {   /* full: the oldest goes */
        e = &live[0];
        for (unsigned i = 1; i < MATFX_LIVE; i++)
            if ((int32_t)(live[i].serial - e->serial) < 0) e = &live[i];
        stats.recycled++;
    }
    dce_memset(e, 0, sizeof(*e));
    e->live = 1;
    e->fresh = 1;
    e->death = (uint8_t)(death != 0);
    e->vehicle = (uint8_t)(vehicle != 0);
    e->recipe = (uint8_t)recipe;
    e->serial = ++serial;
    e->scale_a = shz_clampf(scale, 0.0f, 1.0f);
    dce_memcpy(e->pos, point, sizeof(e->pos));
    e->under = (uint8_t)matfx_underwater(point);
    marker_frame(e, forward);
    set_event(e, 0);
    stats.started++;
}

void matfx_set_water_fn(int (*fn)(const float p[3])) { water_fn = fn; }

int matfx_underwater(const float p[3]) {
    if (!water_fn) return 0;
    stats.water_tests++;
    int under = water_fn(p) != 0;
    stats.under += (uint32_t)under;
    return under;
}

unsigned matfx_foot_material(const float hit[3], unsigned material) {
    if (!water_fn || !matfx_underwater(hit)) return material;
    stats.mat28 += material != 28u;
    return 28u;
}

static int recipe_for(int foot, int event, unsigned material) {
    if (!T.buf || foot < 0 || (unsigned)foot >= T.feet || event < 0 || event >= MATFX_EVENTS || material >= MATFX_MATERIALS) return -1;
    uint8_t r = foot_row((unsigned)foot)[event * MATFX_MATERIALS + material];
    return r == NONE8 ? -1 : r;
}

void matfx_foot(int foot, int event, unsigned material, const float point[3], const float normal[3], int player) {
    if (!T.buf) return;
    stats.requests++;
    if (!player && tier < 2) { stats.tier_skip++; return; }
    int r = recipe_for(foot, event, material);
    if (r < 0) { stats.no_recipe++; return; }
    start((unsigned)r, point, normal, 0.0f, 0, 0);
}

static __attribute__((noinline)) float distance_sqr_to_eye(const float p[3]) {
    return shz_vec3_distance_sqr(shz_vec3_init(eye[0], eye[1], eye[2]), shz_vec3_init(p[0], p[1], p[2]));
}

static int death_effect(uint32_t key, const float point[3], const float forward[3], int vehicle) {
    if (!T.buf) return 0;
    const int foot = matfx_vehicle_foot(key);
    const int r = recipe_for(foot, 0, 0);
    if (r < 0) return 0;
    stats.deaths++;
    start((unsigned)r, point, forward, 0.0f, 1, vehicle);
    return 1;
}

int matfx_effect(uint32_t effect_tag, const float point[3], const float forward[3]) { return death_effect(effect_tag, point, forward, 1); }
int matfx_body_effect(uint32_t key, const float point[3], const float forward[3]) { return death_effect(key, point, forward, 0); }   /* #111 */

void matfx_vehicle(int foot, int event, unsigned material, const float point[3], const float forward[3], float scale, int ridden) {
    if (!T.buf) return;
    stats.requests++;
    int allowed = tier >= 3 || (tier >= 1 && ridden) ||
                  (tier == 2 && distance_sqr_to_eye(point) < MATFX_CULL_DISTANCE * MATFX_CULL_DISTANCE);
    if (!allowed) { stats.tier_skip++; return; }
    int r = recipe_for(foot, event, material);
    if (r < 0 && material != MATFX_MATERIAL_WATER) {   /* the default dust (below) */
        r = recipe_for(foot, event, MATFX_MATERIAL_DUST);
        if (r < 0 && event == MATFX_EVENT_SLIP_METALLIC) r = recipe_for(foot, MATFX_EVENT_SLIP, MATFX_MATERIAL_DUST);
        if (r < 0) r = recipe_for(foot, event, MATFX_MATERIAL_DUST_SAND);
        if (r < 0 && event == MATFX_EVENT_SLIP_METALLIC) r = recipe_for(foot, MATFX_EVENT_SLIP, MATFX_MATERIAL_DUST_SAND);
        if (r >= 0) stats.dust_default++;
    }
    if (r < 0) { stats.no_recipe++; return; }
    start((unsigned)r, point, forward, scale, 0, 1);
}

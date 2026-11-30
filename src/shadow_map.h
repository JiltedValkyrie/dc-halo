/* SH4DOW MAP floor shadow (F-SHADOW-MAP, OBJECT SHADOWS value 13): a character's body as a soft patch on the floor under it. The proxy's triangles (shadow_proxy.h, the
 * posed 78 vertex body) are projected along the light onto the floor plane under the feet and filled into a 16 x 16 mask over a 1.12 wu square with partial-alpha edge
 * coverage (a 64 x 64 sample grid, boxed 4 x 4), then drawn as one flat textured quad. No depth map, no self shadow, no modifier volume. Portable, no KOS (the heavy parts are in shadow_map.c), host tested by
 * tests/shadow_map_test.c. SH4ZAM through the SHZ vector calls; nothing allocates.
 *
 * The mask is weighted per caster (shmap_weight, #486 Fix A2, Gouache 2026-11-30): the mask owns the shadow out to SHMAP_HAND_TO wu, the character's foot cones past it (x the
 * scope's zoom), and the swap runs over SHMAP_RAMP seconds (time, not distance) with a hold band (cones from SHMAP_HAND_TO, the mask back inside SHMAP_HAND_BACK), so a caster on the
 * line does not flicker. One shape at a time and one darkness at every distance (the cone's own base is the mask's); a camera cut takes the target at once. A caster entering or
 * leaving one of the SHMAP_TARGET nearest slots ramps over SHMAP_RAMP seconds too. */
#ifndef HALO_SHADOW_MAP_H
#define HALO_SHADOW_MAP_H

#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>   /* shz_inv_sqrtf (the basis) */

#define SHMAP_SIDE 16            /* texels a side of the mask (Gouache FINAL 2026-11-27); 32 with SHMAP_BLUR 1 is the fallback: one line */
#define SHMAP_SUB 4              /* coverage samples a texel side: a texel's alpha is the covered share of SHMAP_SUB x SHMAP_SUB */
#define SHMAP_GRID (SHMAP_SIDE * SHMAP_SUB)
#define SHMAP_QUAD_WU 1.12f      /* the quad's side: 0.07 wu a texel at 16 */
#define SHMAP_ALPHA_SCALE 1.0f   /* mask alpha x this, clamped 1: 1.33 if an overhead light reads grey at boot (Gouache's condition) */
#define SHMAP_DARK 1.0f          /* x the cone's own alpha at the same caster (never darker than the cone at the hand-off) */
#define SHMAP_HAND_TO 10.5f      /* wu from the camera (x the scope's zoom): a caster past this hands its shadow to the foot cones, and no mask is made past it ... */
#define SHMAP_HAND_BACK 9.5f     /* ... and takes it back inside this (the hold band: no flicker on the line) */
#define SHMAP_TARGET 4           /* the nearest characters that take a mask */
#define SHMAP_SLOTS 6            /* + the two a leaving caster still holds while it ramps out */
#define SHMAP_HOLD 1.15f         /* a holder keeps its slot until another is this much nearer (distance), no ping pong */
#define SHMAP_RAMP 0.25f         /* seconds for a slot's weight to go 0 -> 1 or 1 -> 0 */
#define SHMAP_MAX_VERTS 192      /* the proxy's 78 (shadow_proxy.h SHADOW_PROXY_MAX_VERTS); a vehicle's far mesh walk is up to 192 (shadow_mesh.h) */

/* Vehicles (Lead + Gouache 2026-11-27): the hull's far mesh straight down onto the floor, world axes, one square quad over the hull's footprint. Near pool: any vehicle within
 * SHMAP_VEH_RANGE_END (37 m), 32 x 32 at 2 x 2 samples a texel (2 KB RGB565), the weight full to SHMAP_VEH_RANGE_FULL (28 m) and 0 at the end (a flyer has no fade); far pool: a flyer beyond
 * that range, 64 x 64 at 1 sample a texel (8 KB), no fade at any distance. Same 64 sample grid, same slots and ramp as the characters. */
#define SHMAP_VEH_SIDE 32
#define SHMAP_VEH_SUB 2
#define SHMAP_FLY_SIDE 64
#define SHMAP_FLY_SUB 1
#define SHMAP_VEH_RANGE_FULL 9.2f   /* wu from the camera (28 m), x the scope's zoom */
#define SHMAP_VEH_RANGE_END 12.2f   /* wu (37 m) */
#define SHMAP_VEH_TARGET 3          /* the nearest vehicles in the near pool, flyers included */
#define SHMAP_VEH_SLOTS 4           /* + the one a leaver still holds while it ramps out */
#define SHMAP_FLY_TARGET 2          /* the nearest flyers beyond the near range */
#define SHMAP_FLY_SLOTS 2
#define SHMAP_VEH_PAD 1.05f         /* the footprint's half side x this */

/* One mask's shape: side texels, sub samples a texel side (side * sub <= 64), the quad's side in wu. */
typedef struct { int side, sub; float quad_wu; } shmap_cfg_t;
static const shmap_cfg_t SHMAP_CFG_CHAR __attribute__((unused)) = { SHMAP_SIDE, SHMAP_SUB, SHMAP_QUAD_WU };

typedef struct { uint64_t row[64]; } shmap_bits_t;   /* the sample grid: bit i of row j is the sample at column i; SHMAP_GRID <= 64 */
_Static_assert(SHMAP_GRID <= 64 && SHMAP_VEH_SIDE * SHMAP_VEH_SUB <= 64, "a sample row is one 64 bit word");

static inline void shmap_clear(shmap_bits_t *b) { memset(b, 0, sizeof(*b)); }

/* The point p carried along the unit-ish direction d (the light's travel direction) onto the plane through q with normal n. 0 when d runs along the plane. */
static inline int shmap_project(const float p[3], const float d[3], const float q[3], const float n[3], float out[3]) {
    const float nd = n[0] * d[0] + n[1] * d[1] + n[2] * d[2];
    if (nd > -1.0e-4f && nd < 1.0e-4f) return 0;
    const float t = (n[0] * (q[0] - p[0]) + n[1] * (q[1] - p[1]) + n[2] * (q[2] - p[2])) / nd;
    for (int a = 0; a < 3; a++) out[a] = p[a] + t * d[a];
    return 1;
}

/* Two unit axes u, v across the plane normal n, u the reference direction ref (any length, not along n) flattened onto the plane: the grid is the world's, so a turning
 * camera does not turn the texels. 0: ref lies along n. */
static inline int shmap_basis(const float n[3], const float ref[3], float u[3], float v[3]) {
    const float k = n[0] * ref[0] + n[1] * ref[1] + n[2] * ref[2];
    float len2 = 0.0f;
    for (int a = 0; a < 3; a++) { u[a] = ref[a] - k * n[a]; len2 += u[a] * u[a]; }
    if (len2 < 1.0e-8f) return 0;
    const float inv = shz_inv_sqrtf(len2);
    for (int a = 0; a < 3; a++) u[a] *= inv;
    v[0] = n[1] * u[2] - n[2] * u[1];
    v[1] = n[2] * u[0] - n[0] * u[2];
    v[2] = n[0] * u[1] - n[1] * u[0];
    const float lv = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    if (lv < 1.0e-8f) return 0;
    const float iv = shz_inv_sqrtf(lv);
    for (int a = 0; a < 3; a++) v[a] *= iv;
    return 1;
}

static inline int shmap_ceil_pos(float f) { const int i = (int)f; return f > (float)i ? i + 1 : i; }   /* f >= 0 */

/* One triangle into the sample grid (x, y in samples, 0 .. grid; a sample covers when its centre is inside). Row spans: two crossings a row, one OR of a bit run. The
 * orientation does not matter (the union of the two faces of the body is the shadow). */
void shmap_tri(shmap_bits_t *b, int grid, const float p0[2], const float p1[2], const float p2[2]);

/* The texture: RGB565 grey (white = full shadow, the shadow_hdr blend dst x (1 - texel x colour)), a texel's value its covered share x scale, clamped 1; the outer ring is 0
 * (the quad is drawn with clamped UV: a lit edge would smear past the square). Returns the covered samples. */
unsigned shmap_texture(const shmap_bits_t *b, const shmap_cfg_t *cfg, float scale, uint16_t *out);
/* The same texture, rows r0 .. r0 + nr - 1 only, written from out[0]: a 64 x 64 mask goes up to VRAM in eight 1 KB chunks, the work area never holds all 8 KB. */
unsigned shmap_texture_rows(const shmap_bits_t *b, const shmap_cfg_t *cfg, float scale, int r0, int nr, uint16_t *out);

/* The caster's floor patch, whole: pts the proxy's posed vertices (view space), tris the proxy's triangle indices (3 u16 each, `tri_stride` u16 apart), plane (q, n) and the
 * light's travel direction d in the same space, ref the grid's reference axis (the world's x). Writes the quad's centre and its two half axes (u, v scaled by half the side:
 * the corners are c -+ u -+ v, TL TR BL BR as shadow_send_view_quad takes them) and fills the grid. 0: nothing to draw (the light runs along the floor, no vertex lands). */
typedef struct { float c[3], u[3], v[3]; } shmap_quad_t;
int shmap_build(const float (*pts)[3], unsigned nv, const uint16_t *tris, unsigned nt, unsigned tri_stride,
                              const float q[3], const float n[3], const float d[3], const float ref[3], const shmap_cfg_t *cfg, shmap_quad_t *quad, shmap_bits_t *bits);

/* ---- the slots: who holds a mask, and how much of it shows ---- */
typedef struct { uint16_t placement; uint8_t used, target; float ramp; uint8_t far, init; float band; } shmap_slot_t;   /* ramp 0 .. 1 (the slot); band 0 .. 1 (the mask owns the shadow: 1, the cones: 0), far the hand-off side, init set once band has its first value */
typedef struct { shmap_slot_t slot[SHMAP_SLOTS]; } shmap_state_t;

/* A pool's distance band: 1 to full x zoom, 0 at end x zoom, linear between (the vehicles' fade, SHMAP_VEH_RANGE_*). */
static inline float shmap_band_wu(float dist, float zoom, float full, float end) {
    const float z = zoom > 0.0f ? zoom : 1.0f, lo = full * z, hi = end * z;
    if (dist <= lo) return 1.0f;
    if (dist >= hi) return 0.0f;
    return (hi - dist) / (hi - lo);
}
/* A character slot's hand-off (#486 A2): which side of the hold band the caster is on and the band weight moving to it over SHMAP_RAMP; the first call, and snap (a camera cut:
 * a new shot, no fade carried across it), take the target at once. dist: wu from the camera, zoom the scope's. */
static inline void shmap_hand_update(shmap_slot_t *sl, float dist, float zoom, int snap, float dt) {
    const float z = zoom > 0.0f ? zoom : 1.0f, to = SHMAP_HAND_TO * z, back = SHMAP_HAND_BACK * z;
    if (!sl->init) { sl->far = dist > 0.5f * (to + back); sl->band = sl->far ? 0.0f : 1.0f; sl->init = 1; return; }
    if (sl->far && dist < back) sl->far = 0;
    else if (!sl->far && dist > to) sl->far = 1;
    const float want = sl->far ? 0.0f : 1.0f, step = dt > 0.0f ? dt * (1.0f / SHMAP_RAMP) : 0.0f;
    if (snap || sl->band == want) sl->band = want;
    else if (sl->band < want) sl->band = sl->band + step > want ? want : sl->band + step;
    else sl->band = sl->band - step < want ? want : sl->band - step;
}

/* One frame's choice. cand: the characters inside the end of the band that have a proxy, nearest first (n <= SHMAP_SLOTS, dist2 ascending). A holder that is still a candidate
 * and not further than SHMAP_HOLD x the SHMAP_TARGET-th nearest keeps its slot; a free slot goes to the nearest candidate that has none; a leaver ramps out and frees its slot at 0.
 * dt: seconds since the last call. */
void shmap_update(shmap_state_t *s, const uint16_t *cand, const float *dist2, unsigned n, float dt);
/* The same choice for any pool: nslots slots, the nearest `target` candidates take them (SHMAP_HOLD, SHMAP_RAMP as above); n <= nslots. */
void shmap_slots_update(shmap_slot_t *slot, unsigned nslots, unsigned target, const uint16_t *cand, const float *dist2, unsigned n, float dt);

/* The slot a placement holds, -1 none. */
static inline int shmap_slot_of(const shmap_state_t *s, uint16_t placement) {
    for (unsigned k = 0; k < SHMAP_SLOTS; k++)
        if (s->slot[k].used && s->slot[k].placement == placement) return (int)k;
    return -1;
}

/* The mask's weight of a slot; the cones' is 1 - this. */
static inline float shmap_weight(const shmap_state_t *s, int slot) {
    return slot < 0 ? 0.0f : s->slot[slot].ramp * s->slot[slot].band;
}

#endif

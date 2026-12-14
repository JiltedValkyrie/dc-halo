/* The Chief's shield flare on the first person arms: the unit's modifier shader, a shader_transparent_plasma (spla), as one additive pass over the hands.
 * Data: shield.bin (tools/assets/plasma_shield.py, which lists the OpenCE traces); level.c draw_shield_arms draws it.
 *
 * OpenCE (<OpenCE checkout>/source), CONFIRMED:
 *   - objects/objects.c:5456-5507 / math/periodic_functions.c:379-384: the cyborg's B out = (recent shield damage) ^ 0.25 (`map to very early`);
 *     the damage is 1.0 after a shield hit and loses 1/60 a tick (damage.c:994, :2149-2167; gameplay_player_t.shield_damage).
 *   - rasterizer_xbox_plasma_energy.c:209-334: intensity = B ^ intensity_exponent; offset = B ^ offset_exponent * offset_amount; the colour is
 *     parallel .. perpendicular; each of the two noise maps scrolls game_time_sec / animation_period * animation_direction at its noise map scale;
 *     blend SRCALPHA / ONE, no z write, no culling.
 *   - rasterizer_xbox_models.c:1648-1667: nothing is drawn while B is exactly 0 (so the pass costs one compare a frame at rest).
 *   - interface/first_person_weapons.c:568-590: the hands draw the unit's modifier shader. That block is marked "port:" - OpenCE's own addition to the
 *     matched Xbox code (display.viewmodel_shield) - and plasma_energy.c:54,187-194 caps the offset to 0.0075 wu on the arms.
 * There is NO OpenCE flare for the shield coming back: this shader reads recent shield damage only (the recharge is a damage effect and the HUD).
 *
 * Dreamcast adaptations (hardware limits), and what stays a HYPOTHESIS because the vertex and pixel shader programs are not in the source:
 *   - the noise maps are 32x32x32 volumes (3D texture, three coordinates from vertex_constants rows 0-2); the PVR has no 3D textures: slice 0 as one
 *     ARGB4444 tile, u = scale * (x + z/2) + scroll, v = scale * (y + z/2) + scroll from the model-space position (HYPOTHESIS: the Xbox vertex shader
 *     builds the three coordinates from the position the same way, scale * position + scroll; only the projection of w onto 2D is ours).
 *   - the product of the two maps: the primary is the texture, the secondary is sampled from the RAM tile at each vertex and multiplies the vertex alpha.
 *   - the offset (push out along the normal, <= 0.0075 wu) is a z nudge (ENV_SHIELD_Z_BIAS, the top rung of the model depth ladder in env_reflect.h) instead of moving the vertices.
 *   - the angle term is the facing d = N . V per vertex (perpendicular colour face on, parallel at the rim; HYPOTHESIS for which end is which: the
 *     constants are (perpendicular - parallel) * d + parallel in plasma_energy.c:310-317, d from the vertex shader).
 * Per frame cost: two sqrt, two multiplies and four fract only while the damage is above 0. Math: SH4ZAM (shz_sqrtf, shz_fractf, shz_vec2_*, shz_vec3_dot; shz_powf only for an exponent the cyborg's tag does not use, it is up to 6% off). */
#ifndef HALO_PLASMA_SHIELD_H
#define HALO_PLASMA_SHIELD_H

#include <stdint.h>
#include "asset_open.h"
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define PLASMA_SHIELD_SIDE 32
#define PLASMA_SHIELD_ARMS_OFFSET 0.0075f   /* plasma_energy.c:54 PLASMA_FIRST_PERSON_MAXIMUM_OFFSET (wu) */
#define PLASMA_SHIELD_SIZE (8 + 4 * 4 + 4 * 4 + 4 * 4 + 5 * 4 + 5 * 4 + PLASMA_SHIELD_SIDE * PLASMA_SHIELD_SIDE * 2)

typedef struct {
    float inv_period, dir[3], scale;
} plasma_map_t;

/* tile first: on a 32-byte aligned object it goes to VRAM straight by PVR DMA */
typedef struct {
    uint16_t tile[PLASMA_SHIELD_SIDE * PLASMA_SHIELD_SIDE];   /* ARGB4444 */
    float intensity_exponent, offset_amount, offset_exponent, damage_exponent;
    float perpendicular[4], parallel[4];   /* rgb, alpha */
    plasma_map_t map[2];
} plasma_shield_t;

typedef struct {
    float intensity, offset;     /* plasma_energy.c:206-215 */
    shz_vec2_t scroll[2];        /* per map, 0..1 */
} plasma_frame_t;

/* shield.bin -> out; 0 on success. A size or magic mismatch, or a zero period, is refused (the pass then never runs). */
static inline int plasma_shield_parse(plasma_shield_t *out, const uint8_t *blob, size_t size) {
    if (size != PLASMA_SHIELD_SIZE || memcmp(blob, "DCPS", 4) != 0) return -1;
    uint16_t version;
    dce_memcpy(&version, blob + 4, 2);
    if (version != 1) return -1;
    float f[22];
    dce_memcpy(f, blob + 8, sizeof(f));
    out->intensity_exponent = f[0]; out->offset_amount = f[1]; out->offset_exponent = f[2]; out->damage_exponent = f[3];
    dce_memcpy(out->perpendicular, f + 4, 16);
    dce_memcpy(out->parallel, f + 8, 16);
    for (int k = 0; k < 2; k++) {
        const float *m = f + 12 + k * 5;
        if (!(m[0] > 0.0f)) return -1;   /* plasma_energy.c:264-271 asserts both periods are not 0 */
        out->map[k].inv_period = 1.0f / m[0];
        dce_memcpy(out->map[k].dir, m + 1, 12);
        out->map[k].scale = m[4];
    }
    dce_memcpy(out->tile, blob + 8 + sizeof(f), sizeof(out->tile));
    return 0;
}

static inline int plasma_shield_load(plasma_shield_t *out, const char *path) {
    uint8_t blob[PLASMA_SHIELD_SIZE + 1];
    FILE *f = sh4der_asset_fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(blob, 1, sizeof(blob), f);
    fclose(f);
    return plasma_shield_parse(out, blob, n);
}

/* x ^ p for the exponents the tags use (1, 2, 0.5, 0.25, 4: sqrt and multiplies, exact and cheap); shz_powf is SH4ZAM's fast approximation (up to 6% off) for any other. */
static inline float plasma_pow(float x, float p) {
    if (p == 1.0f) return x;
    if (p == 2.0f) return x * x;
    if (p == 0.5f) return shz_sqrtf(x);
    if (p == 0.25f) return shz_sqrtf(shz_sqrtf(x));
    if (p == 4.0f) { const float q = x * x; return q * q; }
    return shz_powf(x, p);
}

/* One frame's values for the recent shield damage (0..1) at the game time (seconds). 0: nothing to draw (the function value is 0). */
static inline int plasma_shield_frame(const plasma_shield_t *s, float damage, float game_time_sec, plasma_frame_t *out) {
    if (!(damage > 0.0f)) return 0;
    const float b = plasma_pow(damage > 1.0f ? 1.0f : damage, s->damage_exponent);   /* B out */
    if (!(b > 0.0f)) return 0;
    out->intensity = plasma_pow(b, s->intensity_exponent);
    const float cap = s->offset_amount > PLASMA_SHIELD_ARMS_OFFSET ? PLASMA_SHIELD_ARMS_OFFSET : s->offset_amount;
    out->offset = plasma_pow(b, s->offset_exponent) * cap;
    for (int k = 0; k < 2; k++) {
        const plasma_map_t *m = &s->map[k];
        const float t = game_time_sec * m->inv_period;
        out->scroll[k] = shz_vec2_init(shz_fractf(t * m->dir[0]), shz_fractf(t * m->dir[1]));   /* the PVR wraps uv: only the fraction matters */
    }
    return 1;
}

/* The tile's alpha (0..1) at a wrapped uv, nearest texel. */
static inline float plasma_shield_sample(const plasma_shield_t *s, float u, float v) {
    const int iu = (int)(shz_fractf(u) * PLASMA_SHIELD_SIDE) & (PLASMA_SHIELD_SIDE - 1), iv = (int)(shz_fractf(v) * PLASMA_SHIELD_SIDE) & (PLASMA_SHIELD_SIDE - 1);
    return (float)(s->tile[iv * PLASMA_SHIELD_SIDE + iu] >> 12) * (1.0f / 15.0f);
}

/* A vertex: model-space position, the unit view-space normal and direction to the eye. Writes the primary map's uv and the rgba (0..1). */
static inline void plasma_shield_vertex(const plasma_shield_t *s, const plasma_frame_t *fr, shz_vec3_t pos, shz_vec3_t normal, shz_vec3_t to_eye,
                                        float uv[2], float rgba[4]) {
    const shz_vec2_t p = shz_vec2_init(pos.x + 0.5f * pos.z, pos.y + 0.5f * pos.z);   /* the 3D coordinate projected onto the 2D tile */
    const shz_vec2_t u0 = shz_vec2_add(shz_vec2_scale(p, s->map[0].scale), fr->scroll[0]);
    const shz_vec2_t u1 = shz_vec2_add(shz_vec2_scale(p, s->map[1].scale), fr->scroll[1]);
    uv[0] = u0.x; uv[1] = u0.y;
    float d = shz_vec3_dot(normal, to_eye);
    d = shz_saturatef(d);
    const float k = fr->intensity * plasma_shield_sample(s, u1.x, u1.y);   /* the second map's factor at this vertex */
    for (int c = 0; c < 3; c++) rgba[c] = shz_lerpf(s->parallel[c], s->perpendicular[c], d);
    rgba[3] = (shz_lerpf(s->parallel[3], s->perpendicular[3], d)) * k;
}

#endif

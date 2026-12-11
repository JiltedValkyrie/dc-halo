/* Placed decals, phase 1 (#379): the scenario's floor paint / signage and scorches, baked by tools/assets/decals.py into <map>/decals.pak ('DCDL'). The pure part: the pak reader, the
 * decal's normal and the pick of the nearest few within the fade distance (host-testable, tests/placed_decals_test.c). level.c placed_decals_load / placed_decals_draw use it.
 *
 * Halo: DCE DEPARTURE (docs/plans/FEATURE_GAPS.md F-DECALS-379). OpenCE makes a map's decals per structure cluster while the cluster is in the combined PVS and deletes them when
 * it leaves it (structures/structure_runtime_decals.c:150-240, decal_new permanent, MAXIMUM_DECALS_PER_MAP 2048) and clips each to the BSP surfaces it covers (decals.c decal_new).
 * Constraint: SH-4 vertex budget and VRAM (hardware logs show 373-650 KB free after a load). Adaptation: a table of at most PD_MAX_ROWS rows; each frame the nearest PD_DRAW_CAP within
 * PD_FADE_WU of the camera (and in front of it, within PD_DZ_WU of its height: the scenario block has no BSP index) are drawn as one flat quad, fading over the last PD_FADE_BAND_WU.
 * Remaining difference: a decal farther out or over the cap is not drawn, a decal over a step is one plane, at most PD_MAX_TEX sign textures. */
#ifndef PLACED_DECALS_H
#define PLACED_DECALS_H

#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define PD_MAX_ROWS 512u        /* a10 100, d40 124, c10 120 (phase 1); the tool bakes what the scenario placed */
#define PD_MAX_TEX 10u          /* tools/assets/decals.py MAX_TEX */
#define PD_DRAW_CAP 48u         /* drawn a frame (her cap: 192 vertices) */
#define PD_FADE_WU 20.0f        /* the fade distance (Lead's cap) */
#define PD_FADE_BAND_WU 5.0f    /* full strength inside PD_FADE_WU - PD_FADE_BAND_WU, nothing at PD_FADE_WU */
#define PD_DZ_WU 4.0f           /* a decal more than this above or below the camera is skipped: no BSP index in the scenario block, so a floor above or below must not show through */
#define PD_SIGN_OPACITY 0.85f    /* Gouache 2026-11-15: the paint sits in the deck at about 85 % */
#define PD_SIGN_LIGHT 0.78f      /* ... and is dimmed to 78 % of its colour so it never glows in a dark room (the floor's own baked light cannot be sampled: the lightmap is a VRAM texture) */
#define PD_SCORCH_OPACITY 0.6f   /* the placed scorches at about 60 % (the scorch cell's own soft edge) */
#define PD_KIND_SCORCH 0u
#define PD_KIND_SIGN 1u
#define PD_NO_TEX 255u

typedef struct { float pos[3]; int8_t yaw, pitch; uint8_t kind, tex; uint16_t radius_milli, flags; } pd_row_t;   /* 20 B, the file's row; flags: the decal tag's (PD_FLAG_*) */
#define PD_FLAG_NO_RANDOM_ROTATION 8u   /* decals.c:1610: the decal keeps the orientation its direction gives (the floor arrows) */
#define PD_FLAG_SNAP_TO_AXIS 32u        /* decals.c:1617: the direction snaps to a world axis */
#define PD_RAY_WU 1.0f                  /* OpenCE casts the direction (a unit vector) 1 wu from the placement point */
typedef struct { uint32_t offset, bytes; uint16_t side, fmt, flags, mips; uint8_t pad[16]; } pd_tex_t;              /* 32 B */
typedef struct { uint16_t ntex; uint32_t count, rows_off, vram; } pd_head_t;
_Static_assert(sizeof(pd_row_t) == 20 && sizeof(pd_tex_t) == 32, "the DCDL rows are 20 B and 32 B (tools/assets/decals.py)");

/* 0: the 64 byte head and the texture rows are good (magic, version 1, counts under the caps, every offset inside `size`); the rows and the texture table are then at head + 64 and at
 * rows_off. -1 refuses the pak (stale or garbage): the level draws no placed decals. `size` is the bytes the caller has (head + tables at least; the texture bytes are read later). */
static inline int pd_parse_head(const uint8_t *d, size_t size, pd_head_t *out) {
    if (!d || size < 64 || memcmp(d, "DCDL", 4)) return -1;
    uint16_t ver, ntex; uint32_t count, rows_off, vram;
    dce_memcpy(&ver, d + 4, 2); dce_memcpy(&ntex, d + 6, 2); dce_memcpy(&count, d + 8, 4); dce_memcpy(&rows_off, d + 12, 4); dce_memcpy(&vram, d + 16, 4);
    if (ver != 1 || ntex > PD_MAX_TEX || count > PD_MAX_ROWS || rows_off != 64u + 32u * ntex) return -1;
    if ((size_t)rows_off + (size_t)count * sizeof(pd_row_t) > size) return -1;
    out->ntex = ntex; out->count = count; out->rows_off = rows_off; out->vram = vram;
    return 0;
}

/* Every row valid: a sign names a texture of the pak (tex < ntex), a scorch none, the radius 20 .. 4000 milli-wu, the position finite. A bad row is refused with the pak (-1). */
static inline int pd_check_rows(const pd_row_t *r, uint32_t count, unsigned ntex) {
    for (uint32_t i = 0; i < count; i++) {
        if (r[i].kind > PD_KIND_SIGN || r[i].radius_milli < 20 || r[i].radius_milli > 4000) return -1;
        if (r[i].kind == PD_KIND_SIGN && r[i].tex >= ntex) return -1;
        for (int k = 0; k < 3; k++) if (!(shz_fabsf(r[i].pos[k]) < 1.0e6f)) return -1;   /* also refuses NaN */
    }
    return 0;
}

/* OpenCE structure_runtime_decals.c:222-230: yaw x pi/127 and pitch x pi/254 are the euler angles of the normal (vector3d_from_euler_angles2d). */
static inline void pd_normal(int8_t yaw, int8_t pitch, float n[3]) {
    const float y = (float)yaw * (3.14159265f / 127.0f), p = (float)pitch * (3.14159265f / 254.0f);
    const shz_sincos_t sy = shz_sincosf(y), sp = shz_sincosf(p);
    n[0] = sy.cos * sp.cos; n[1] = sy.sin * sp.cos; n[2] = sp.sin;
}

/* 1 at or inside PD_FADE_WU - PD_FADE_BAND_WU, 0 at PD_FADE_WU and beyond, linear between (a squared distance in). */
static inline float pd_fade(float d2) {
    const float d = shz_sqrtf(d2), lo = PD_FADE_WU - PD_FADE_BAND_WU;
    return d <= lo ? 1.0f : d >= PD_FADE_WU ? 0.0f : (PD_FADE_WU - d) * (1.0f / PD_FADE_BAND_WU);
}

/* The nearest `cap` rows (cap <= PD_DRAW_CAP) within PD_FADE_WU of `cam`, not behind the camera (dot(p - cam, fwd) > -radius) and within PD_DZ_WU of its height. out[] holds row indices,
 * nearest first; d2[] their squared distances. Returns the count. One pass over the rows with an insertion into a sorted array of at most cap: no sort, no allocation. */
static inline unsigned pd_pick(const pd_row_t *r, uint32_t count, const float cam[3], const float fwd[3], unsigned cap, uint16_t out[PD_DRAW_CAP], float d2[PD_DRAW_CAP]) {
    unsigned n = 0;
    if (cap > PD_DRAW_CAP) cap = PD_DRAW_CAP;
    const float max2 = PD_FADE_WU * PD_FADE_WU;
    for (uint32_t i = 0; i < count && cap; i++) {
        const float dx = r[i].pos[0] - cam[0], dy = r[i].pos[1] - cam[1], dz = r[i].pos[2] - cam[2];
        if (dz > PD_DZ_WU || dz < -PD_DZ_WU) continue;
        const float q = shz_vec3_magnitude_sqr(shz_vec3_init(dx, dy, dz));
        if (q >= max2) continue;
        if (dx * fwd[0] + dy * fwd[1] + dz * fwd[2] < -0.001f * (float)r[i].radius_milli) continue;
        if (n == cap && q >= d2[n - 1]) continue;
        unsigned at = n < cap ? n : cap - 1;
        while (at > 0 && d2[at - 1] > q) { if (at < cap) { out[at] = out[at - 1]; d2[at] = d2[at - 1]; } at--; }
        out[at] = (uint16_t)i; d2[at] = q;
        if (n < cap) n++;
    }
    return n;
}

#endif

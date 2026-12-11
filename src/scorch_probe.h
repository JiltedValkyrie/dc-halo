/* Where a scorch may land: OpenCE effects.c:1727 (the effect's decal part) -> decals.c:2273 decal_new -> :2305-2313 collision_test_vector with
 * _collision_test_front_facing_surfaces, _structure, _media and _try_to_keep_location_valid ONLY (no object bit: no device machine, no scenery, no unit,
 * no vehicle); :2315 a media hit -> decal_new_from_media_collision, :2320 a structure hit -> decal_new_from_collision unless the decal is a water effect.
 * So a bullet or a blast on a door panel, a lift or a placed scenery prop leaves no scorch (the sparks and smoke still play): a scorch there would hang
 * in the air once the door opens or the panel moves (a50 brig doors).
 *
 * The port's hit point comes from a trace that includes the door panels (devices_trace) and the scenery (objcoll_trace, the coll_trace hook), and it
 * cannot tell them from the BSP. level.c fx_scorch_on_structure probes a short segment through the impact point: from SCORCH_PROBE_BACK_WU before it
 * (back along `into`, the shot's own direction, so the start is free space the round just crossed) to SCORCH_PROBE_AHEAD_WU past it, against the BSP +
 * scenery (coll_trace), the panels (devices_trace) and the scenery alone (objcoll_trace). The scorch lands when no panel or scenery surface is met at or
 * before the world surface: only the ORDER of the surfaces decides, so a longer reach ahead is safe. It is long because devices.c's plain box (a door
 * without baked collision) stops a trace 0.001 of its length before the face: up to 1 wu early on a WPN_NO_RANGE (1000 wu) hitscan; 4 wu ahead keeps
 * a wide margin over that (a 1.1 wu reach left 0.1 wu).
 * Port adaptation: OpenCE runs the decal's own vector against the structure and media; here the struck surface is classified instead and a scorch on
 * an object is dropped (OpenCE's vector may pass through the object to a structure surface within the decal velocity; the port's decal has no
 * velocity of its own). */
#ifndef HALO_SCORCH_PROBE_H
#define HALO_SCORCH_PROBE_H
#include <stdint.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define SCORCH_PROBE_BACK_WU 0.1f    /* the probe starts this far before the impact point */
#define SCORCH_PROBE_AHEAD_WU 4.0f   /* and ends this far past it (4x the 1 wu a plain box stops a 1000 wu trace early) */
#define SCORCH_PROBE_TIE (0.01f / (SCORCH_PROBE_BACK_WU + SCORCH_PROBE_AHEAD_WU))   /* 0.01 wu as a probe fraction: a panel or prop flush with the world surface counts as struck */

/* The probe segment a -> b through pos along `into` (any length; zero length: straight down, the blast scorch's floor), `ahead` wu past pos. */
static inline void scorch_probe_segment_reach(const float pos[3], const float into[3], float ahead, float a[3], float b[3]) {
    const shz_vec3_t d = shz_vec3_normalize_or(shz_vec3_init(into[0], into[1], into[2]), shz_vec3_init(0.0f, 0.0f, -1.0f));
    const shz_vec3_t p = shz_vec3_init(pos[0], pos[1], pos[2]);
    const shz_vec3_t sa = shz_vec3_sub(p, shz_vec3_scale(d, SCORCH_PROBE_BACK_WU)), sb = shz_vec3_add(p, shz_vec3_scale(d, ahead));
    a[0] = sa.x; a[1] = sa.y; a[2] = sa.z;
    b[0] = sb.x; b[1] = sb.y; b[2] = sb.z;
}
static inline void scorch_probe_segment(const float pos[3], const float into[3], float a[3], float b[3]) {
    scorch_probe_segment_reach(pos, into, SCORCH_PROBE_AHEAD_WU, a, b);
}

/* A blast's scorch lands ON the surface, not at the blast centre (F-DECAL-SURFACE). OpenCE decals.c:2273-2330 decal_new: collision_test_vector from the
 * effect's origin along the decal part's velocity (its length is the decal's reach), the decal at collision.point on the struck plane (normal = the
 * plane's, facing the origin); no structure surface within the velocity: no decal at all. The port runs the probe above (one coll_trace, also the
 * classifier) with the reach as `ahead`; this turns its hit fraction into the point.
 * SCORCH_BLAST_REACH_WU: the decal part's velocity of every blast effect with a decal (frag, plasma and rocket explosion, scorpion shell, wraith / banshee /
 * ghost death explosion; Parity read the effe tags: lower = upper = 1.0 wu, cone 0, no random): the ray is exactly 1 wu long (effects.c:1707-1727 setup and decal_new
 * call, :2512 effect_random_translational_velocity = magnitude x the marker forward; projectiles.c:1356-1357 the marker names, :1432-1434 marker_forwards[0] the
 * object's forward, [1] global_down3d). A gravity blast more than 1 wu above the floor leaves no scorch, as in OpenCE. */
#define SCORCH_BLAST_REACH_WU 1.0f
/* The point a -> b at `fraction` (a hit inside the probe: fraction < 1), written to `at`. Returns 1 for a hit, 0 for a miss (nothing to stick to). */
static inline int scorch_snap_point(const float a[3], const float b[3], float fraction, float at[3]) {
    if (!(fraction < 1.0f)) return 0;
    const shz_vec3_t pa = shz_vec3_init(a[0], a[1], a[2]), pb = shz_vec3_init(b[0], b[1], b[2]);
    const shz_vec3_t p = shz_vec3_add(pa, shz_vec3_scale(shz_vec3_sub(pb, pa), fraction));
    at[0] = p.x; at[1] = p.y; at[2] = p.z;
    return 1;
}

/* A blast's probe direction in the two free floats of GP_EVENT_EXPLOSION (gameplay.c detonate -> level.c fx_scorch_on_structure): the octahedral map of the
 * unit vector with z flipped, so 0 0 is straight down, the probe's old default (no surface struck, or stuck to a unit). OpenCE aims the detonation effect's
 * decal along a marker forward (projectiles.c:1356-1364: "" the projectile's orientation, "gravity" down) for the decal part's velocity; the port has
 * no per-part marker and probes into the last surface the projectile struck instead (Dreamcast adaptation: the struck surface is classified, see above).
 * SH4ZAM has no octahedral map: hand-written (shz_signf gives 0 at 0, the map needs +1). */
static inline float scorch_sign_nz(float x) { return x < 0.0f ? -1.0f : 1.0f; }
static inline void scorch_dir_pack(const float d[3], float out[2]) {
    const float s = shz_fabsf(d[0]) + shz_fabsf(d[1]) + shz_fabsf(d[2]);
    if (!(s > 1.0e-6f)) { out[0] = 0.0f; out[1] = 0.0f; return; }
    const float inv = shz_invf(s);
    float u = d[0] * inv, v = d[1] * inv;
    if (d[2] > 0.0f) {   /* the upper half (w = -z < 0) folds onto the corners */
        const float fu = (1.0f - shz_fabsf(v)) * scorch_sign_nz(u);
        v = (1.0f - shz_fabsf(u)) * scorch_sign_nz(v);
        u = fu;
    }
    out[0] = u; out[1] = v;
}
static inline void scorch_dir_unpack(const float in[2], float d[3]) {
    float x = in[0], y = in[1];
    const float w = 1.0f - shz_fabsf(x) - shz_fabsf(y);
    if (w < 0.0f) {
        const float fx = (1.0f - shz_fabsf(y)) * scorch_sign_nz(x);
        y = (1.0f - shz_fabsf(x)) * scorch_sign_nz(y);
        x = fx;
    }
    const shz_vec3_t n = shz_vec3_normalize_or(shz_vec3_init(x, y, -w), shz_vec3_init(0.0f, 0.0f, -1.0f));
    d[0] = n.x; d[1] = n.y; d[2] = n.z;
}

/* 1: the scorch lands. world: coll_trace's fraction (BSP and scenery hook), device: devices_trace's, object: objcoll_trace's (1 on a miss). tie: 0.01 wu as a
 * fraction of the probe's length (SCORCH_PROBE_TIE for the 4.1 wu probe, 0.01 / length for another reach). */
static inline int scorch_on_structure_tie(float world, float device, float object, float tie) {
    const float nearest_object = device < object ? device : object;
    return !(nearest_object < 1.0f && nearest_object <= world + tie);
}
static inline int scorch_on_structure(float world, float device, float object) {
    return scorch_on_structure_tie(world, device, object, SCORCH_PROBE_TIE);
}

/* The decal quad's frame (level.c draw_decals): t and u span the surface along the decal's rotation about its normal n. Corner k is
 * centre + t * (k & 1 ? s : -s) + u * (k & 2 ? -s : s). */
static inline void scorch_decal_frame(const float n[3], float rot, float t[3], float u[3]) {
    const float nx = n[0], ny = n[1], nz = n[2];
    float rx, ry, rz;
    if (shz_fabsf(nz) < 0.9f) { rx = -ny; ry = nx; rz = 0.0f; }
    else { rx = 0.0f; ry = -nz; rz = ny; }
    const float rl = shz_invf_fsrra(shz_mag_sqr3f(rx, ry, rz));
    rx *= rl; ry *= rl; rz *= rl;
    const float bx = ny * rz - nz * ry, by = nz * rx - nx * rz, bz = nx * ry - ny * rx;
    const shz_sincos_t spin = shz_sincosf(rot);
    t[0] = shz_vec2_dot(shz_vec2_init(rx, bx), shz_vec2_init(spin.cos, spin.sin)); t[1] = shz_vec2_dot(shz_vec2_init(ry, by), shz_vec2_init(spin.cos, spin.sin)); t[2] = shz_vec2_dot(shz_vec2_init(rz, bz), shz_vec2_init(spin.cos, spin.sin));
    u[0] = bx * spin.cos - rx * spin.sin; u[1] = by * spin.cos - ry * spin.sin; u[2] = bz * spin.cos - rz * spin.sin;
}

/* F-DECAL-CENTRE, shrink to fit (Lead ruling 2026-11-06): a blast scorch is a flat quad. OpenCE clips its polygon to the surface and wraps it over
 * edges within 40 degrees (effects/decals.c decal_new_from_collision :1559, decal_clip_to_surface :1081-1430); the port has no polygon clipper
 * (DEPARTURE: a clip fan is ~18 KB of code), so a quad that would overhang a ledge or a pit lip or cut into a wall corner is shrunk instead. Each
 * corner is traced along the normal, SCORCH_FIT_REACH wu either way; a corner passes when the surface is within SCORCH_FIT_HOVER of the decal plane
 * (SCORCH_FIT_SLOPE_HOVER where the surface under it turns by more than about 10 degrees). All four pass: that size; else half the size, twice;
 * else no scorch. hover(): 1 and the signed distance (positive: the surface lies below the plane, the corner hangs in the air) and the surface
 * normal there; 0 when no surface is within the reach. At most SCORCH_FIT_TRIES x 8 traces (corners, then the edge midpoints over SCORCH_FIT_MID_S).
 * failed: the corners (bits 0-3) and midpoints (4-7) that failed at the last size tried. */
#define SCORCH_FIT_REACH 0.25f
#define SCORCH_FIT_HOVER 0.05f
#define SCORCH_FIT_SLOPE_HOVER 0.1f
#define SCORCH_FIT_SLOPE_DOT 0.985f
#define SCORCH_FIT_TRIES 3
#define SCORCH_FIT_MID_S 0.6f   /* Cortana 11-07: over this half size (blasts reach 1.8) the four edge midpoints are traced too: corners 2.5 wu apart step over a gutter or a gap */
typedef int (*scorch_hover_fn)(void *ctx, const float c[3], const float n[3], float *hover, float hit_n[3]);
static inline int scorch_fit_point(const float at[3], const float n[3], const float t[3], const float u[3], float sx, float sy, scorch_hover_fn hover_of, void *ctx, float *hover) {
    const float c[3] = { at[0] + t[0] * sx + u[0] * sy, at[1] + t[1] * sx + u[1] * sy, at[2] + t[2] * sx + u[2] * sy };
    float h = 0.0f, hn[3] = { 0.0f, 0.0f, 0.0f };
    const int found = hover_of(ctx, c, n, &h, hn);
    const float tol = shz_dot6f(hn[0], hn[1], hn[2], n[0], n[1], n[2]) >= SCORCH_FIT_SLOPE_DOT ? SCORCH_FIT_HOVER : SCORCH_FIT_SLOPE_HOVER;
    if (hover) *hover = found ? h : SCORCH_FIT_REACH;
    return found && shz_fabsf(h) <= tol;
}
static inline float scorch_fit(const float at[3], const float n[3], float rot, float s, scorch_hover_fn hover_of, void *ctx, float hovers[4], unsigned *failed) {
    float t[3], u[3];
    scorch_decal_frame(n, rot, t, u);
    for (int attempt = 0; attempt < SCORCH_FIT_TRIES; attempt++, s *= 0.5f) {
        unsigned bad = 0;
        for (int k = 0; k < 4; k++)
            if (!scorch_fit_point(at, n, t, u, (k & 1) ? s : -s, (k & 2) ? -s : s, hover_of, ctx, hovers ? &hovers[k] : NULL)) bad |= 1u << k;
        if (!bad && s > SCORCH_FIT_MID_S)   /* failed bits 4-7: the midpoints of the edges +t, -t, +u, -u */
            for (int k = 0; k < 4; k++)
                if (!scorch_fit_point(at, n, t, u, k == 0 ? s : k == 1 ? -s : 0.0f, k == 2 ? s : k == 3 ? -s : 0.0f, hover_of, ctx, NULL)) bad |= 16u << k;
        if (failed) *failed = bad;
        if (!bad) return s;
    }
    return 0.0f;
}

/* F-DECAL-EDGE: a decal's cell of a sheet, pulled in by half a texel each side (Cortana's diagnosis: bilinear filtering at the cell's edge read the
 * neighbour cell, and at 0 the wrap read the opposite edge, a line along the quad's border). Only draw_decals calls it: the sheets are shared with particles. */
/* F-DECAL-SIZES: a decal's radius from its tag's bounds (weapons.bin v16 bytes lo / hi, 1 / step wu; hi 0: none, `fallback`), picked at the point: OpenCE decals.c :1744-1751
 * radius = real_local_random_range(lower, upper) x modifier; its permanent decals seed that random with the origin's three words ^ 0xdeadc0de (decal_new). Ours hashes the same
 * seed for every decal (no random state: the same hit gets the same size), mixed so nearby points differ. Adaptation: the modifier is the exporter's mean. */
static inline float scorch_decal_pick(unsigned lo, unsigned hi, const float pos[3], float step, float fallback) {
    if (!hi) return fallback;
    uint32_t w[3];
    dce_memcpy(w, pos, sizeof(w));
    uint32_t h = w[2] ^ w[1] ^ w[0] ^ 0xdeadc0deu;
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    const float t = (float)(h >> 8) * (1.0f / 16777216.0f);
    return ((float)lo + ((float)hi - (float)lo) * t) / step;
}
static inline void scorch_uv_inset(float uv[4], unsigned w, unsigned h) {
    if (!w || !h) return;
    const float du = 0.5f / (float)w, dv = 0.5f / (float)h;
    uv[0] += du; uv[2] -= du;
    uv[1] += dv; uv[3] -= dv;
}

#endif

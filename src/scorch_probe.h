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
#include <sh4zam/shz_sh4zam.h>

#define SCORCH_PROBE_BACK_WU 0.1f    /* the probe starts this far before the impact point */
#define SCORCH_PROBE_AHEAD_WU 4.0f   /* and ends this far past it (4x the 1 wu a plain box stops a 1000 wu trace early) */
#define SCORCH_PROBE_TIE (0.01f / (SCORCH_PROBE_BACK_WU + SCORCH_PROBE_AHEAD_WU))   /* 0.01 wu as a probe fraction: a panel or prop flush with the world surface counts as struck */

/* The probe segment a -> b through pos along `into` (any length; zero length: straight down, the blast scorch's floor). */
static inline void scorch_probe_segment(const float pos[3], const float into[3], float a[3], float b[3]) {
    const shz_vec3_t d = shz_vec3_normalize_or(shz_vec3_init(into[0], into[1], into[2]), shz_vec3_init(0.0f, 0.0f, -1.0f));
    const shz_vec3_t p = shz_vec3_init(pos[0], pos[1], pos[2]);
    const shz_vec3_t sa = shz_vec3_sub(p, shz_vec3_scale(d, SCORCH_PROBE_BACK_WU)), sb = shz_vec3_add(p, shz_vec3_scale(d, SCORCH_PROBE_AHEAD_WU));
    a[0] = sa.x; a[1] = sa.y; a[2] = sa.z;
    b[0] = sb.x; b[1] = sb.y; b[2] = sb.z;
}

/* A blast's probe direction in the two free floats of GP_EVENT_EXPLOSION (gameplay.c detonate -> level.c fx_scorch_on_structure): the octahedral map of the
 * unit vector with z flipped, so 0 0 is straight down, the probe's old default (no surface struck, or stuck to a unit). OpenCE aims the detonation effect's
 * decal along a marker forward (projectiles.c:1353-1361: "" the projectile's orientation, "gravity" down) for the decal part's velocity; the port has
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

/* 1: the scorch lands. world: coll_trace's fraction (BSP and scenery hook), device: devices_trace's, object: objcoll_trace's (1 on a miss). */
static inline int scorch_on_structure(float world, float device, float object) {
    const float nearest_object = device < object ? device : object;
    return !(nearest_object < 1.0f && nearest_object <= world + SCORCH_PROBE_TIE);
}

#endif

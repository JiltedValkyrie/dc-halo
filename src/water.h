/* Water media: "is this point under water" for the material effects (src/matfx.c, effects.c effect_allowed_by_environment) and the footsteps
 * (src/footstep.c, material_effect_new_from_point). The pure part shared by level.c and the host test (tests/water_test.c). No KOS, no PVR.
 * File: bsp/<name>.dcw (tools/assets/export_water.py); the clusters' designators are in the .dcb (bsp_cluster.fog).
 *
 * CONFIRMED (OpenCE source, <OpenCE checkout>/source):
 *   scenario/scenario.c:590-647  scenario_get_fog_region_index: the cluster's fog_reference NONE -> no region; bit 15 a fog plane (a plane the BSP
 *                                does not have: none): the plane's region when plane_distance(P) + (the fog's `distance to water plane` when its
 *                                flag bit 0 is set, else 0) < 0; else the reference is a region alone; a region the BSP does not have: none
 *   scenario/scenario.c:649-696  scenario_location_underwater: that region -> its fog palette entry -> fog tag flags bit 0 (`is water`)
 *   math/real_math.h:1555-1560   plane3d_distance_to_point = n . P - d
 *   effects/effects.c:2595-2631  effect_allowed_by_environment: anywhere always, air = !underwater, water = underwater, vacuum never
 *   effects/material_effects.c:179-184  a foot's material is 28 (_material_effect_underwater_material_type) when the hit point is underwater
 *   (a vehicle's tyre material is the floor surface's, units/vehicles.c:1865: no override there)
 *   physics/collisions.c:583-641 collision_test_vector's media test (projectiles, point physics): the segment against the cluster's fog plane
 *                                (collisions.c:328-386 collision_cluster_fog_plane: the cluster's fog_reference has bit 15, the plane has a
 *                                runtime_material_type, its region -> palette -> fog), the plane shifted by the fog's plane_distance
 *                                (:600-601 plane.d -= fog->plane_distance); crossed when (distance > 0) != (n . vector > 0) and
 *                                |distance| < |n . vector| and |n . vector| >= _real_epsilon; t = -distance / (n . vector); the normal faces
 *                                the start (negated when the start is under it); material: water from below, else the plane's own
 * DREAMCAST ADAPTATION: none in the test itself; the callers test once per foot event / per effect start, not per frame. */
#ifndef HALO_WATER_H
#define HALO_WATER_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

#define WATER_VERSION 2
#define WATER_HEADER_BYTES 16
#define WATER_PLANE_BYTES 24
#define WATER_REGION_BYTES 8
#define WATER_MATERIAL 28   /* material_effects.c _material_effect_underwater_material_type */

typedef struct { float n[3], d; uint32_t region; int32_t material; } water_plane_t;   /* material: the plane's runtime_material_type (28 water), -1 none */
typedef struct { uint32_t water; float plane_distance; } water_region_t;
typedef struct {
    const water_plane_t *planes;
    const water_region_t *regions;
    uint32_t plane_count, region_count;
} water_set_t;

/* Map a DCWT file in memory (4-byte aligned; the set points into it). 0 on success; damage returns a negative code and leaves *s empty. */
static inline int water_parse(water_set_t *s, const uint8_t *data, size_t size) {
    dce_memset(s, 0, sizeof(*s));
    if (!data || size < WATER_HEADER_BYTES || memcmp(data, "DCWT", 4) || ((uintptr_t)data & 3u)) return -1;
    uint32_t h[3];
    dce_memcpy(h, data + 4, sizeof(h));
    if (h[0] != WATER_VERSION) return -2;
    if (h[1] > 4096 || h[2] > 4096) return -3;
    const uint64_t need = WATER_HEADER_BYTES + (uint64_t)h[1] * WATER_PLANE_BYTES + (uint64_t)h[2] * WATER_REGION_BYTES;
    if (need > size) return -3;
    const water_plane_t *planes = (const water_plane_t *)(data + WATER_HEADER_BYTES);
    const water_region_t *regions = (const water_region_t *)(data + WATER_HEADER_BYTES + h[1] * WATER_PLANE_BYTES);
    for (uint32_t i = 0; i < h[1]; i++)
        if (planes[i].region >= h[2]) return -4;
    s->planes = planes; s->regions = regions;
    s->plane_count = h[1]; s->region_count = h[2];
    return 0;
}

/* scenario_get_fog_region_index for a cluster's fog designator (bsp_cluster.fog) and a world point: the region, -1 none. */
static inline int water_region_at(const water_set_t *s, int designator, const float p[3]) {
    if (designator == -1 || !s->region_count) return -1;
    const unsigned raw = (unsigned)designator & 0xFFFFu;
    int region;
    if (raw & 0x8000u) {
        const unsigned i = raw & 0x7FFFu;
        if (i >= s->plane_count) return -1;
        const water_plane_t *pl = &s->planes[i];
        const float s_p = shz_vec3_dot(shz_vec3_init(p[0], p[1], p[2]), shz_vec3_init(pl->n[0], pl->n[1], pl->n[2])) - pl->d;
        if (!(s_p + s->regions[pl->region].plane_distance < 0.0f)) return -1;
        region = (int)pl->region;
    } else {
        region = (int)raw;
    }
    return (unsigned)region < s->region_count ? region : -1;
}

/* scenario_location_underwater: 1 when the point's fog region is a water fog. */
static inline int water_underwater(const water_set_t *s, int designator, const float p[3]) {
    const int r = water_region_at(s, designator, p);
    return r >= 0 && s->regions[r].water;
}

/* Cheap pre-test for the media test: 1 when the segment's ends are on different sides of any media plane of the BSP (the cluster lookup and the exact
 * test only run then). The sides are the plane's shifted distance sign, as water_media takes them (not OpenCE: a Dreamcast saving, the answer
 * is the same because water_media needs the sign change too). */
static inline int water_segment_may_cross(const water_set_t *s, const float from[3], const float to[3]) {
    for (uint32_t i = 0; i < s->plane_count; i++) {
        const water_plane_t *pl = &s->planes[i];
        if (pl->material < 0) continue;
        const shz_vec3_t pn = shz_vec3_init(pl->n[0], pl->n[1], pl->n[2]);
        const float d = pl->d - s->regions[pl->region].plane_distance;
        const float a = shz_vec3_dot(shz_vec3_init(from[0], from[1], from[2]), pn) - d, b = shz_vec3_dot(shz_vec3_init(to[0], to[1], to[2]), pn) - d;
        if ((a > 0.0f) != (b > 0.0f)) return 1;
    }
    return 0;
}

/* collision_test_vector's media test for one cluster designator: 1 when the segment from -> to crosses that cluster's fog plane (a plane with a
 * material): *t the fraction of the segment, n the plane normal facing `from`, *material the struck material (28 water). 0 otherwise. */
static inline int water_media(const water_set_t *s, int designator, const float from[3], const float to[3], float *t, float n[3], int *material) {
    if (designator == -1 || !s->plane_count) return 0;
    const unsigned raw = (unsigned)designator & 0xFFFFu;
    if (!(raw & 0x8000u) || (raw & 0x7FFFu) >= s->plane_count) return 0;
    const water_plane_t *pl = &s->planes[raw & 0x7FFFu];
    if (pl->material < 0) return 0;
    const shz_vec3_t pn = shz_vec3_init(pl->n[0], pl->n[1], pl->n[2]);
    const float d = pl->d - s->regions[pl->region].plane_distance;
    const float distance = shz_vec3_dot(shz_vec3_init(from[0], from[1], from[2]), pn) - d;
    const float along = shz_vec3_dot(shz_vec3_init(to[0] - from[0], to[1] - from[1], to[2] - from[2]), pn);
    if (!((distance > 0.0f) != (along > 0.0f)) || !(shz_fabsf(distance) < shz_fabsf(along)) || shz_fabsf(along) < 1.0e-4f) return 0;
    *t = -(distance / along);
    const float side = distance < 0.0f ? -1.0f : 1.0f;
    n[0] = pl->n[0] * side; n[1] = pl->n[1] * side; n[2] = pl->n[2] * side;
    *material = distance < 0.0f ? WATER_MATERIAL : pl->material;
    return 1;
}

#endif

/* Vehicle hulls as feature sources of the biped mover (VEHICLES B piece 1, docs/archive/feature/VEHICLES.md "Ship collision").
 * OpenCE: a biped's move (units/bipeds.c:2571-2622 collision_move_pill) collides with _collision_test_for_bipeds_living_flags, which include vehicles
 * (physics/collisions.h); object_get_features_in_sphere (physics/collisions.c:1854-1888) takes a vehicle's features from its coll model, skipping an object
 * with _object_no_collisions_bit (:1794, object_set_collideable false). An attached object has no cluster (objects/objects.c:1987-1994) and is never in the
 * collideable partition: a vehicle carried as cargo is not a feature source.
 * Pak (tools/assets/convert_vehicle_collision.py, next to vehicles.bin; the buffer is 32 byte aligned so the 16 byte aligned DCCB blobs are too):
 *   'DCVC', u32 version 1, u32 type_count (= the DCVH type rows), u32 0
 *   type_count x 8 B { u32 first_part, part_count }   (part_count 0: the type is not solid yet, see the tool's SOLID; rows of one coll tag share parts)
 *   parts x 88 B { f32 to_node[12] (vehicle model frame -> coll node, 3x4 row major); u32 offset, size; s32 node; u32 pad; f32 lo[3], hi[3] (model frame) }
 * Companion vehfeat.pak 'DCOF' v1: one DCMF per part, same order (as objfeat.pak / doorfeat.pak).
 * Dreamcast departure: the parts stay in the bind pose (no door / flap / suspension node moves the hull). */
#ifndef HALO_VEHCOLL_H
#define HALO_VEHCOLL_H
#include <stddef.h>
#include <stdint.h>
#include "bipmove.h"
#include "collision.h"
#include "vehicle.h"

#define VEHCOLL_IGNORE_BASE 0x40000000   /* bipmove ignore id of vehicle slot vi: VEHCOLL_IGNORE_BASE + vi (objcoll ids stay far below) */

typedef struct { float to_node[12]; uint32_t offset, size; int32_t node; uint32_t pad; float lo[3], hi[3]; } vehcoll_part_t;
typedef struct { uint32_t first_part, part_count; } vehcoll_type_t;

typedef struct {
    uint8_t *pak, *feat;              /* the two files (owned) */
    const vehcoll_type_t *types;
    const vehcoll_part_t *parts;
    uint32_t type_count, part_count;
    bipmove_bsp_t *bsps;              /* one per part */
    coll_model_t *models;             /* one per part: the same DCCB as a swept-sphere tree (vehcoll_trace), zeroed when it does not parse */
    bipmove_cache_t *cache;           /* shared by the parts */
    float (*box)[6];                  /* per type: the union of its parts' lo / hi (model frame) */
    float *reach;                     /* per type: the farthest box corner from the model origin (the vehicle's bounding sphere does not hold the Pelican hull) */
} vehcoll_t;

/* Parse both blobs (taken over: freed by vehcoll_free, also on failure). type_count must equal the DCVH table's. Returns 0, or -1 on a bad / stale pair. */
int vehcoll_init(vehcoll_t *vc, uint8_t *pak, size_t pak_size, uint8_t *feat, size_t feat_size, uint32_t type_count);
/* Read both files (memalign 32) and init. Returns 0, -1 missing / stale. */
int vehcoll_load(vehcoll_t *vc, const char *pak_path, const char *feat_path, uint32_t type_count);
void vehcoll_free(vehcoll_t *vc);
size_t vehcoll_bytes(const vehcoll_t *vc);   /* files + parts + cache */

/* bipmove_objects_fn body: the hull parts of every created, unparented, collideable vehicle that a sphere (center, radius) reaches, none for the vehicle
 * VEHCOLL_IGNORE_BASE + vi == ignore. Appends to out[count..cap), returns the new count. */
int vehcoll_gather(const vehcoll_t *vc, const vehicles_t *vs, const vehicle_defs_t *defs, const float center[3], float radius, int ignore,
                   bipmove_object_t *out, int count, int cap);
/* 1 when `point` is inside the solid of vehicle vi's hull (bsp3d_test_point of its parts): the exit spot test of biped_fix_position (units/bipeds.c:1331-1353
 * biped_exit_seat_end fixes the leaving biped against the vehicle it left). 0 for a vehicle that is not solid. */
/* The nearest hit of a sphere swept a -> b against the solid hulls (the coll models of vehcoll_trace's parts, posed like vehcoll_gather's), for the FALLBACK mover of the flat
 * FIREFIGHT / OUTPOST arenas (collision.c's extra hook: no .dcm, so no bipmove features). Skips vehicle `ignore` (VEHCOLL_IGNORE_BASE + vi, -1 none) and every vi whose bit
 * is set in skip. Returns 1 and fills t (world normal; no material, no push) on a hit. */
int vehcoll_trace(const vehcoll_t *vc, const vehicles_t *vs, const vehicle_defs_t *defs, const float a[3], const float b[3], float radius, int ignore, uint64_t skip,
                  coll_trace_t *t);
int vehcoll_point_inside(const vehcoll_t *vc, const vehicles_t *vs, const vehicle_defs_t *defs, int vi, const float point[3]);
/* #284: 1 when a biped pill (base = the lower sphere's centre, the upper one `height` higher, `radius`) is in vehicle vi's hull deeper than 0.001 wu, by the mover's own
 * feature test (bipmove_parts_test_point over vi's parts only): a pill the point and sphere tests pass but that the mover finds in a part can walk nowhere. 0 for a vehicle
 * that is not solid. */
int vehcoll_pill_inside(const vehcoll_t *vc, const vehicles_t *vs, const vehicle_defs_t *defs, int vi, const float base[3], float height, float radius);
#endif

/* Collision for placed scenery (rocks, trees, a10 barricades): the OpenCE coll tags baked by
 * tools/assets/convert_object_collision.py into <map>/campaign/objcoll.pak, swept through coll_model_trace.
 * OpenCE: bipeds, line of sight and projectiles test scenery objects with the structure (physics/collisions.h flags);
 * one BSP per collision node with a valid region (physics/collision_models.c). Dreamcast: permutation 0 only, as drawn.
 * Pak (little endian, offsets from the file start; the buffer is 32 byte aligned so DCCB blobs at 16 byte offsets are too):
 *   'DCOC', u32 version 3 (2 is still read: 36 B model rows, no alt parts), u32 model_count, u32 script_count
 *   model_count x 40 B { u32 tag, first_part, part_count; f32 lo[3], hi[3]; u32 alt_first }   (model space bounds of all parts; alt_first: the first of part_count ALT parts, the convex hulls
 *                                          tools/assets/hull_collision.py bakes for the MOVERS of that model, appended after every real part; 0xFFFFFFFF = none)
 *   script_count x 16 B { u32 tag; f32 pos[3] }   ('not automatic' placements: OpenCE objects.c object_new_from_scenario
 *                                                  leaves them to a script's object_create, which the port lacks)
 *   parts      x 56 B { f32 to_node[12] (model -> node, 3x4 row major); u32 offset, size }   (DCCB v3 blob each)
 * Companion <map>/campaign/objfeat.pak (tools/assets/convert_object_collision.py build_feature_pak), loaded by objcoll_load_features: the OpenCE collision FEATURES of the same parts
 *   'DCOF', u32 version 1, u32 part_count (= the parts above, same order), u32 0;  part_count x { u32 offset, size } (DCMF v2 blob each, 4 byte aligned)
 * With it the parts are feature sources of bipmove.c's collision_move_pill (objcoll_gather is its provider): physics/collisions.c collision_get_features_in_sphere puts the structure's
 * features and every nearby object's into one list, collision_move_pill resolves them in one pass. Without it only objcoll_trace (rays, projectiles, the fallback mover) knows the props. */
#ifndef HALO_OBJCOLL_H
#define HALO_OBJCOLL_H
#include <stdint.h>
#include "collision.h"

#define OBJCOLL_CELL 4.0f   /* XY grid cell, wu */

#define OBJCOLL_NO_ALT 0xFFFFFFFFu
/* #142: the model row keyed (render model tag | OBJCOLL_SHIELD_OFF) holds the parts of a shield model with its shield down (tools/assets/convert_object_collision.py: the coll
 * region flagged `disappears when shield is off` on permutation 1, OpenCE damage.c:2660-2689 object_permutation_shield_regions); objcoll_set_entry swaps an instance to it and back. */
#define OBJCOLL_SHIELD_OFF 0x80000000u
typedef struct { uint32_t tag, first_part, part_count; float lo[3], hi[3]; uint32_t alt_first; } objcoll_model_t;
typedef struct { float to_node[12]; uint32_t offset, size; } objcoll_part_t;
typedef struct { uint32_t tag; float pos[3]; } objcoll_script_t;
typedef struct {
    float pos[3], rt[9];       /* rt: world -> model rotation (transpose of the placement's model -> world r), row major */
    float inv_scale;           /* model space = rt * (world - pos) * inv_scale */
    float scale;               /* the placement's uniform scale: world = pos + scale * r * model */
    float lo[3], hi[3];        /* world bounds */
    uint32_t entry;            /* objcoll_model_t index */
    int32_t placement;         /* caller's placement index */
    uint8_t hidden;            /* skipped by the trace (mirrors the placement's hidden flag) */
} objcoll_instance_t;

int objcoll_load(const char *path);   /* 0 ok; replaces any loaded pak and clears the instances */
/* The part features of the pak just loaded (objfeat.pak). 0 ok and registers objcoll_gather with bipmove_set_objects; -1 missing / not this pak's parts / bad (nothing registered, the pak
 * keeps serving objcoll_trace). Call after objcoll_load. */
int objcoll_load_features(const char *path);
int objcoll_features_loaded(void);
size_t objcoll_features_bytes(void);  /* RAM the part features hold: the DCMF blobs, the part tables, the shared decode cache */
int objcoll_part_count(void);
/* COLLISION OPTS: the movers (objcoll_gather) read a model's alt parts (the convex hulls) instead of its real parts while this is on; shots, grenades and melee (objcoll_trace) never do.
 * A pak with no alt parts ignores it. objcoll_hull_models = how many models of the loaded pak have alt parts. */
void objcoll_set_mover_hulls(int on);
int objcoll_mover_hulls(void);
unsigned objcoll_hull_models(void);
void objcoll_free(void);              /* pak and instances */
int objcoll_loaded(void);
int objcoll_find_model(uint32_t tag); /* model entry index for a render model tag, -1 when it has no collision */
/* 1 when the placement of model `tag` at `pos` is script-created ('not automatic', listed in the pak): not solid at load. */
int objcoll_script_created(uint32_t tag, const float pos[3]);

/* Instances: clear, add every placement, then build the grid once (per BSP). Adding after a build drops the grid until the next. */
void objcoll_clear(void);
/* r: the placement's row major model -> world rotation (placement_t.r), scale uniform. Returns the instance index or -1. */
int objcoll_add(int entry, const float pos[3], const float r[9], float scale, int placement);
int objcoll_build(void);              /* 0 ok */
unsigned objcoll_count(void);
const objcoll_instance_t *objcoll_instance(unsigned index);
int objcoll_find_instance(int placement);   /* first instance of a placement, -1 if none */
void objcoll_set_hidden(int instance, int hidden);
void objcoll_set_hidden_by_placement(int placement, int hidden);   /* every instance of that placement; the grid needs no rebuild */
/* #142: the model row an instance tests (a shield model's two states); the instance keeps its world box (the shield-off parts lie inside the shield state's box, the converter checks),
 * so the grid needs no rebuild. -1 when the instance or the entry is out of range. */
int objcoll_set_entry(int instance, int entry);
/* #142: one instance as if it tested `entry`: the fraction of a -> b where the swept sphere first meets it, 1 when it does not (hidden or not, the caller decides). */
float objcoll_trace_entry(int instance, int entry, const float a[3], const float b[3], float radius);

/* bipmove_objects_fn: the parts of the visible instances a sphere (center, radius) reaches, with their node <-> world matrices (the placement's position, rotation and scale; static scenery). */
struct bipmove_object;
uint32_t objcoll_gather_dropped(void);   /* objects dropped by the part cap of objcoll_gather since the last objcoll_clear (0 on every shipped map: the worst query meets 11 of 16 parts) */
int objcoll_gather(void *user, const float center[3], float radius, int ignore, struct bipmove_object *out, int cap);

/* coll_extra_fn: sweep a sphere from a to b against the visible instances; world normal, nearest hit. */
int objcoll_trace(const float a[3], const float b[3], float radius, coll_trace_t *t);
int objcoll_last_hit(void);   /* SERIAL_VERBOSE images only (F-FRAMETIME-CATCHUP phase 2): the instance the last objcoll_trace hit, -1 none, cleared by the read */

#endif

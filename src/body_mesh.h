/* The actors' collision meshes (bodymesh.bin, tools/assets/body_mesh.py): which collision material a shot strikes, from the posed nodes.
 * Portable (no KOS / PVR), host tested by tests/body_mesh_test.c (tests/test_body_mesh.py). docs/archive/feature/ENEMY_BEHAVIOUR.md "J0 / J1 / H1".
 *
 * OpenCE physics/collision_models.c collision_model_test_vector tests the ray against every collision node's bsp of its region's current
 * permutation (:106) and returns the first surface; objects/damage.c then applies that surface's material (shield leak, body multiplier, the
 * head flag of the headshot rule :1229-1249). damage.c:2659-2687 object_permutation_shield_regions puts a region flagged `missing when shield
 * is zero` on its second permutation while the shield is down (the jackal's `~shield_off`: a 6-surface box instead of the 54-surface shield).
 *
 * Dreamcast: the mesh is resident per map (int16 node-local vertices, u8 triangles); gameplay.c still picks the actor with its capsule, then
 * level.c body_test_slot poses that actor and calls body_mesh_ray. The ray goes into each node's frame (one inverse per node), so the mesh is
 * never transformed. No SH4ZAM ray-triangle function exists: Moller-Trumbore on shz_vec3_cross / shz_vec3_dot. */
#ifndef BODY_MESH_H
#define BODY_MESH_H

#include <stdint.h>

#define BODY_MESH_REGION_PERMS 8
#define BODY_MESH_MAX_REGIONS 8
#define BODY_MESH_SHIELD_SWAP 1u          /* region flags: missing when shield is zero (damage.c:176) */
#define BODY_MESH_NONE 0xFFu

typedef struct {
    const uint8_t *data;
    uint32_t size;
    uint16_t body_count;
} body_mesh_set_t;

/* One body's mesh, a view into the set's bytes. */
typedef struct {
    uint32_t coll_tag, model_tag;
    float scale;                          /* world units per int16 vertex step */
    uint16_t piece_count;
    uint8_t region_count;
    const uint8_t *regions;               /* region_count x 12 B: render region, permutation count, flags, pad, render permutation [8] */
    const uint8_t *pieces;                /* piece_count x 20 B: render node, region, permutation, pad, u16 first vertex, count, first triangle, count,
                                           * int16 bounding sphere centre, u16 radius (node local, x scale) */
    const int16_t *vertices;              /* x y z, node local */
    const uint8_t *triangles;             /* a b c material */
    uint16_t vertex_count, triangle_count;
} body_mesh_t;

/* 0 on success; -1 on a malformed file (every offset, count and index inside it is checked once here). The set keeps `data`. */
int body_mesh_load(body_mesh_set_t *set, const uint8_t *data, uint32_t size);
/* 1 and `out` filled when body `index` has a mesh; 0 otherwise (no mesh: the caller keeps the height bands). */
int body_mesh_body(const body_mesh_set_t *set, unsigned index, body_mesh_t *out);

/* The collision permutation of each region: the one whose render permutation is the drawn one (render_perm[region] = the local index the
 * renderer chose for that render region, BODY_MESH_NONE: unknown -> 0), then the shield swap when shield_down. perm[] gets region_count entries. */
void body_mesh_choose_permutations(const body_mesh_t *b, const uint8_t *render_perm_of_region, int shield_down, uint8_t perm[]);

/* The render side of the shield swap (damage.c:2660-2688 object_permutation_shield_regions: a region flagged `missing when shield is zero` with
 * more than one permutation shows its second while the shield is depleted): body `index` (index < 0: the first body of render model `model_tag`)
 * -> up to `max` pairs (render region, the render model's local permutation of collision permutation 1). Only the region rows are read (the load
 * checked the body). -> the pair count; 0 when the body is unknown or of another model, or swaps nothing. */
unsigned body_mesh_shield_swaps(const body_mesh_set_t *set, int index, uint32_t model_tag, uint8_t region[], uint8_t perm[], unsigned max);

/* The first struck triangle along origin + t * dir, 0 < t < t_max, over the pieces of the chosen permutations. node_matrix(user, render node,
 * m) writes that node's model-to-world matrix (anim_mat_t layout: three axis columns, then the position; a uniform scale allowed) and returns
 * 0 when the node is unknown (its pieces are skipped). -> the collision material index, -1 no hit. *t_hit: the hit's t (same units as dir). */
typedef int (*body_mesh_node_fn)(void *user, unsigned node, float m[12]);
int body_mesh_ray(const body_mesh_t *b, const uint8_t perm[], body_mesh_node_fn node_matrix, void *user,
                  const float origin[3], const float dir[3], float t_max, float *t_hit);

#endif

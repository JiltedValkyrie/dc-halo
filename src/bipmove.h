/* OpenCE's biped movement as portable C (no KOS, no PVR): collision_move_pill over the exact collision features of the level's collision
 * BSP, plus the part of biped_update_physics that turns the hits into a ground plane and a support surface.
 *
 *   OpenCE (<OpenCE checkout>/source)
 *     units/bipeds.c           biped_get_physics_pill :664, biped_find_nearby_support_surface :2307, biped_update_physics :2371
 *                              (collision_move_pill call :2633, stick surface :2659, support rule :2842), biped_update_moving :3534
 *     physics/collisions.c     collision_get_features_in_sphere :875, collision_fix_pill :986, collision_move_point :1273,
 *                              collision_move_pill :1553
 *     physics/collision_features.c   features from vertex / edge / surface, *_test_vector, *_test_point
 *     physics/collision_bsp.c  collision_bsp_test_sphere :1184 (bsp3d_test_sphere_recursive :1990, collision_surface_test_sphere :1378)
 *   Data: bsp/<name>.dcm (DCMF v1, tools/assets/collision_features.py, docs/archive/reference/ASSETS.md "Collision features") read in place, and the
 *   bsp3d nodes and planes of the paired bsp/<name>.dcc (the tables collision.c holds; the caller passes pointers or the blob).
 *
 * The .dcm numbers surfaces and vertices its own way (first use order); every surface id this module returns is a .dcm id. -1 is none.
 *
 * Objects (stage 6, collision_get_features_in_sphere's object pass :930-960 + collision_model_get_features_in_sphere): the coll tag parts of placed STATIC
 * scenery are features of the same list as the structure's, found through a provider (bipmove_set_objects: src/objcoll.c) and resolved in the same
 * collision_move_pill pass. Not modelled: other bipeds, machines (door panels move and clip the finished step in level.c), vehicles, the elevator /
 * bumped object bookkeeping. climbs_anything bipeds (flood forms) stick to the neighbour across ANY ring edge like bipeds.c:2709
 * (found at run time, see bipmove_surface_neighbour); the .dcm lists the neighbours across climbable edges only for the other bipeds.
 *
 * Reading the result (bipmove_update_physics / bipmove_actor_step): a consumer must read BIPMOVE_OUT_AIRBORNE to know whether the biped is
 * airborne and NEVER treat support_surface == -1 as "airborne". The support rule can pick the synthetic crease plane that collision_move_point
 * appends after 2 or 3 clips (surface -1); in a floor + wall crease its normal k equals the floor's to within 1e-7, so which of the two wins is
 * decided by float noise (OpenCE's x87 result is equally arbitrary): ground_plane is valid and the airborne flag is clear while support_surface
 * is -1. -1 means "no .dcm surface", not "no ground". The same holds for hits[i].surface.
 * One mover at a time: the feature lists and the decode caches are static / in the bsp (single threaded, like OpenCE's stack lists).
 */
#ifndef BIPMOVE_H
#define BIPMOVE_H
#include <stddef.h>
#include <stdint.h>

#define BIPMOVE_MAX_HITS 16            /* biped_update_physics passes 16 to collision_move_pill (bipeds.c:2620) */
#define BIPMOVE_MAX_FEATURES 256       /* MAXIMUM_COLLISION_FEATURES_PER_TEST (physics/collision_features.h:20), per feature kind */
#define BIPMOVE_REAL_MAX 3.402823466e38f
#define BIPMOVE_GRAVITY 0.0035651792f  /* physics/physics.c:287 global_gravity, wu per tick^2 (3.2087 wu/s^2 at 30 Hz) */
/* Gravity scale (FIREFIGHT's TERMINUS arena; DEPARTURE, not OpenCE): OpenCE has ONE global_gravity (physics/physics.c:287) and never changes it at run time. 1.0 is that constant (every campaign and every host
 * test); an arena may set another through the setter below and must put 1.0 back on exit. */
void bipmove_set_gravity_scale(float scale);
float bipmove_gravity_scale(void);
#define BIPMOVE_G (BIPMOVE_GRAVITY * bipmove_gravity_scale())   /* what the mover subtracts per call now */
#define BIPMOVE_TICKS_PER_SECOND 30.0f /* cseries.h TICKS_PER_SECOND */

/* surface flags (collision_bsp_definitions.h): bit 0 two sided, 1 invisible, 2 climbable, 3 breakable */
#define BIPMOVE_SURFACE_TWO_SIDED 1
#define BIPMOVE_SURFACE_INVISIBLE 2
#define BIPMOVE_SURFACE_CLIMBABLE 4
#define BIPMOVE_SURFACE_BREAKABLE 8

typedef struct { float n[3]; float d; } bipmove_plane_t;   /* OpenCE real_plane3d: distance = n.p - d */

/* One collision (OpenCE struct collision_plane). The extra plane collision_move_point appends after 2 or 3 clips has surface -1, flags 0. */
typedef struct {
    float t;                 /* fraction of the remaining velocity at the contact */
    float point[3];          /* the pill base at the contact */
    bipmove_plane_t plane;   /* contact plane, facing the mover */
    int32_t surface;         /* .dcm surface id, -1 none */
    uint8_t flags;           /* surface flags above */
    uint8_t breakable;       /* breakable_surface_index */
    int16_t material;        /* sbsp collision material index, -1 none */
} bipmove_hit_t;

/* ---- per BSP tables ---------------------------------------------------------------------------------------------------------------- */

#define BIPMOVE_SURF_SLOTS 32     /* decoded surface blocks (8 surfaces) a BSP keeps: direct mapped (index = block + the part's salt). 32 since F-MOVER-SURFACE-BOX (was 64): the halving pays for the +8 B box a surface (-5.4 KB net) */
#define BIPMOVE_LEAF_SLOTS 32     /* decoded leaf blocks (8 leaves) a BSP keeps */
#ifndef BIPMOVE_OBJECT_SURF_SLOTS
#define BIPMOVE_OBJECT_SURF_SLOTS 32   /* the ONE cache shared by all the parts of a map's placed objects (19 KB): a query reads a handful of blocks of 1-4 parts; 64 / 32 would save 0.97 leaf block decodes a call, 16 / 8 cost 1.7 more (docs/PERF_NOTES.md K2-C2) */
#endif
#ifndef BIPMOVE_OBJECT_LEAF_SLOTS
#define BIPMOVE_OBJECT_LEAF_SLOTS 16
#endif
#define BIPMOVE_LEAF_ITEMS 224    /* surface ids a cached leaf block holds (the largest of the 68 BSPs' blocks has 204); a bigger block is decoded for the one leaf wanted */

typedef struct {
    uint16_t plane16;       /* plane index (15 bits) | flip << 15: OpenCE plane_designator */
    uint8_t flags, n;       /* surface flags, ring length 3..8 */
    int16_t material;       /* -1 none */
    uint16_t vertex[8];     /* ring vertex ids in first_edge order (collision_surface_polygon) */
    uint8_t valid_mask;     /* bit k: ring edge k (vertex k -> k+1) is a feature edge (collision_features_from_edge makes a cylinder) */
    uint16_t owner[8];      /* owner surface of each feature edge */
    int16_t box[4];         /* the ring's xy box in 1/16 wu, rounded out (x lo, x hi, y lo, y hi), made by the first sphere test after the block is decoded (x lo > x hi = not yet;
                             * INT16_MIN / MAX = past +-2047 wu, never rejects): the later tests reject on it before they read a vertex */
} bipmove_surface_t;
typedef struct { int32_t block; const void *owner; bipmove_surface_t s[8]; } bipmove_surf_slot_t;   /* owner: the bipmove_bsp_t the block belongs to (a cache may be shared by object parts) */
typedef struct { int32_t block; const void *owner; uint16_t start[9]; uint16_t items[BIPMOVE_LEAF_ITEMS]; } bipmove_leaf_slot_t;
/* The mutable decode caches of one BSP, or ONE cache shared by all the parts of a map's placed objects (RAM: 14-26 parts a map would cost 0.5-0.9 MB with a cache each). One allocation:
 * this header, then the surface slots, then the leaf slots; the slot counts are powers of two. */
typedef struct { uint32_t surf_mask, leaf_mask; bipmove_surf_slot_t *surf; bipmove_leaf_slot_t *leaf; } bipmove_cache_t;

typedef struct {
    /* the .dcc tables, borrowed */
    const uint32_t *nodes;          /* {plane, back, front} x node_count; child: node | 0x80000000 leaf | 0xFFFFFFFF solid */
    const float *planes;            /* {a, b, c, d} x plane_count: a*x + b*y + c*z - d */
    uint32_t node_count, plane_count;
    /* the .dcm, borrowed (4 byte aligned) */
    const uint8_t *dcm;
    size_t dcm_size;
    uint32_t leaves, surfaces, vertices;
    uint32_t nx, ny, nz, bx, by, bz;
    uint16_t vmode, vgather;        /* vmode 0 / 1; vgather: the loader proved the vertex stream may be read by 32-bit words (SH4ZAM-DCE shz_dce_gather_block_): 4-aligned, readable to the next multiple of 4, widths 1..16 each and 3 to 31 bits in all; 0: the byte reader */
    const float *axis_x, *axis_y, *axis_z;
    const uint8_t *vert_bits;       /* vmode 0: bit packed indices; vmode 1: f32 x y z */
    const uint16_t *vsurf;
    const uint32_t *sdir_super, *ldir_super;   /* {bit offset, top} per superblock of 32 blocks */
    const uint16_t *sdir_rel, *ldir_rel;       /* {offset, top} per block, relative to its superblock */
    const uint8_t *sbits, *lbits;
    uint32_t sblocks, lblocks;
    const uint8_t *breakable;       /* {u16 surface, u8 index, u8 pad} x breakable_count */
    uint32_t breakable_count;
    const uint8_t *climb;           /* {u16 surface, u16 first} x (climb_count + 1) then {u16 neighbour, u8 ring edge, u8 reverse} */
    uint32_t climb_count;
    const uint8_t *neigh;           /* same layout: the ring edges whose neighbour a vertex-pair lookup cannot give (neighbour 0xFFFF = none) */
    uint32_t neigh_count;
    const uint8_t *phys;            /* biped rows, see bipmove_kind_t; NULL when the file has none */
    uint32_t phys_bytes;
    /* OpenCE breakable_surface_flags_get(): a bit set means the breakable surface is intact; NULL = every breakable surface intact */
    const uint32_t *breakable_flags;
    uint32_t breakable_flag_count;
    /* the decode caches: its own (allocated by init, freed by bipmove_free) or a shared one (bipmove_part_init) */
    bipmove_cache_t *cache;
    uint32_t salt;                  /* added to the block number to pick the slot: parts sharing a cache do not map to the same slots */
    uint8_t own_cache;
    void *owned;                    /* bipmove_load_files' buffer, freed by bipmove_free */
    uint8_t has_scratch;            /* counted in the users of the shared feature list scratch */
    uint32_t tag;                   /* a placed object's part: its render model tag (objcoll.c), for the Mover page's per-type rows; 0 = the structure, a door panel, a hull */
} bipmove_bsp_t;

/* Parse a .dcm over the tables of its .dcc. Both blobs stay owned by the caller (the .dcm 4 byte aligned, the planes 4 byte aligned).
 * Returns 0 ok, -1 not a DCMF v1 / sizes wrong / counts differ from the .dcc's / misaligned. */
int bipmove_init_tables(bipmove_bsp_t *b, const uint32_t *nodes, uint32_t node_count, const float *planes, uint32_t plane_count,
                        const void *dcm, size_t dcm_size);
/* Same from the DCCB blob collision.c loads (version 2..4): the nodes and planes are found as coll_load finds them. */
int bipmove_init(bipmove_bsp_t *b, const void *dcc, size_t dcc_size, const void *dcm, size_t dcm_size);
/* Host / tool convenience: read both files into one malloc block (memalign 32 under KOS) and init. bipmove_free releases it. */
int bipmove_load_files(bipmove_bsp_t *b, const char *dcc_path, const char *dcm_path);
void bipmove_free(bipmove_bsp_t *b);
size_t bipmove_scratch_bytes(void);              /* sizeof the feature list scratch all loaded BSPs share (allocated by the first, freed with the last) */
int bipmove_scratch_users(void);                 /* BSPs and object parts holding the scratch right now: 0 = not allocated (the next init allocates it), else it is resident and costs the next holder nothing */
size_t bipmove_memory(const bipmove_bsp_t *b);   /* bytes the BSP costs on top of the .dcc: the .dcm blob plus the struct plus its own cache (a shared cache counts once, with its owner) */

/* A part of a placed object (a coll tag node bsp, objcoll.pak 'DCOC' part + objfeat.pak 'DCOF' blob): the DCCB v3 blob supplies the bsp3d nodes and planes, the DCMF the
 * surfaces. `shared` = the cache all the parts of the map use (bipmove_cache_new), NULL for an own one; `salt` spreads parts over the slots. Returns 0, or -1 on a bad / stale file. */
int bipmove_part_init(bipmove_bsp_t *b, const void *dccb, size_t dccb_size, const void *dcm, size_t dcm_size, bipmove_cache_t *shared, uint32_t salt);
bipmove_cache_t *bipmove_cache_new(unsigned surf_slots, unsigned leaf_slots);   /* a cleared cache (counts rounded up to a power of two), NULL when out of memory */
void bipmove_cache_free(bipmove_cache_t *c);
size_t bipmove_cache_bytes(unsigned surf_slots, unsigned leaf_slots);            /* what bipmove_cache_new allocates */

/* Set / clear the live breakable surface bit vector (1 = intact). OpenCE breakable_surface_flags_get(). */
void bipmove_set_breakable_flags(bipmove_bsp_t *b, const uint32_t *flags, uint32_t count);

/* ---- decoded data (tests, tools) --------------------------------------------------------------------------------------------------- */

void bipmove_surface(bipmove_bsp_t *b, uint32_t surface, bipmove_surface_t *out);
void bipmove_vertex(const bipmove_bsp_t *b, uint32_t vertex, float out[3]);
/* ns of one bipmove_vertex over n decodes in a row (seq) and spread over the table (scat), less the loop; clock = microseconds. Diagnostic (the Mover page, once at tab open). */
void bipmove_decode_bench(const bipmove_bsp_t *b, unsigned n, uint64_t (*clock)(void), float *seq_ns, float *scat_ns);
int bipmove_leaf_surfaces(bipmove_bsp_t *b, uint32_t leaf, uint16_t *out, int cap);   /* count (may exceed cap), query order */
void bipmove_plane(const bipmove_bsp_t *b, uint16_t plane16, bipmove_plane_t *out);  /* OpenCE bsp3d_get_plane_from_designator */
int bipmove_point_solid(const bipmove_bsp_t *b, const float p[3]);                   /* bsp3d_test_point == NONE (collision_test_point, structure only) */
/* The surface across ring edge `ring_edge` (vertex k -> k+1) of `surface`: OpenCE edge->surface_indices[!reverse] (bipeds.c:2691) for ANY edge, not only
 * climbable ones. .dcm "neigh" table for the 2.4% of the ring edges where a vertex pair is shared by 4 surfaces (or the edge is open), else a sphere query
 * at the edge middle (about 1 tiny query). -1 = none / out of range. */
int32_t bipmove_surface_neighbour(bipmove_bsp_t *b, uint32_t surface, unsigned ring_edge);

/* ---- placed objects as feature sources (collision_get_features_in_sphere's object pass) ---------------------------------------------- */

#define BIPMOVE_MAX_OBJECT_PARTS 16    /* parts one query takes (OpenCE has no limit but the 256 feature caps; a sphere of 0.2-0.6 wu meets 1-4) */
typedef struct bipmove_object {
    bipmove_bsp_t *part;           /* a part (bipmove_part_init) */
    float to_world[12];            /* part (collision node) space -> world, 3x4 row major (x' = row . (x y z 1)), the placement's uniform scale included: OpenCE's node matrix */
    float to_node[12];             /* world -> part space (matrix4x3_inverse of the above): what the query sphere's centre goes through */
    float scale;                   /* the matrix's scale: the radius in part space is radius / scale (collision_models.c:380 inverted_matrix.scale * radius) */
} bipmove_object_t;
/* Fills out[] (at most cap) with the parts of the objects whose bounds a sphere (center, radius) reaches, none for hidden / absent ones (object_get_features_in_sphere's invisible and
 * no-collision tests) and none for the object `ignore` (ignore_object_index; -1 = none). Returns the count. */
typedef int (*bipmove_objects_fn)(void *user, const float center[3], float radius, int ignore, bipmove_object_t *out, int cap);
void bipmove_set_objects(bipmove_objects_fn fn, void *user);   /* NULL: structure only */
void bipmove_set_ignore_object(int object);                    /* the object the next queries ignore (a biped carried by / standing in a vehicle): -1 none, the default */
/* collision_test_point's object part: 1 when the point is inside the solid of one of the objects (bsp3d_test_point == NONE in the part's space). */
int bipmove_objects_point_solid(const float point[3]);

/* ---- the OpenCE query ------------------------------------------------------------------------------------------------------------- */

typedef struct {
    int surface_count, edge_count, vertex_count;
    uint16_t surface[BIPMOVE_MAX_FEATURES];
    uint16_t vertex[BIPMOVE_MAX_FEATURES];
    uint16_t edge_owner[BIPMOVE_MAX_FEATURES], edge_start[BIPMOVE_MAX_FEATURES];   /* edge key: (owner surface, canonical start vertex) */
    int leaf_count;
    uint16_t leaf[BIPMOVE_MAX_FEATURES];
} bipmove_query_t;
/* collision_bsp_test_sphere: the surfaces, feature edges and vertices within radius of center (the 0.0625 of collision_get_features_in_sphere
 * is NOT added). Returns surface_count > 0 || edge_count > 0 like OpenCE (feature edges only). */
int bipmove_query_sphere(bipmove_bsp_t *b, const float center[3], float radius, bipmove_query_t *out);

/* ---- the move --------------------------------------------------------------------------------------------------------------------- */

/* collision_move_pill: move the pill base `position` (centre of the lower sphere of radius `radius`; the upper sphere is `height` higher)
 * by `velocity`, clipping against the BSP features, at most max_hits (<= BIPMOVE_MAX_HITS) collisions. Fills clipped position / velocity
 * and hits[]. Returns the number of collisions written (OpenCE returns FALSE (0) when no feature is near). Stateless: a probe. */
int bipmove_move_pill(bipmove_bsp_t *b, const float position[3], const float velocity[3], float height, float radius, int max_hits,
                      float clipped_position[3], float clipped_velocity[3], bipmove_hit_t *hits);

/* collision_features_test_point over the features near `point`: the deepest feature the point is inside. Returns 1 and fills hit
 * (t = depth) or 0. Feature query radius = height / 2 + query_distance + width (collision_fix_pill's). */
int bipmove_test_point(bipmove_bsp_t *b, const float point[3], float height, float width, float query_distance, bipmove_hit_t *deepest);

/* collision_features_test_point over the features of the given object parts ALONE (no structure, no gather): the pill against one object, as biped_fix_position
 * tests the biped against the vehicle it left (units/bipeds.c:1331-1353). Same query radius as bipmove_test_point with query_distance 0. Returns 1 and fills hit (t = depth) or 0. */
int bipmove_parts_test_point(const bipmove_object_t *objs, int count, const float point[3], float height, float width, bipmove_hit_t *deepest);

/* collision_fix_pill (collisions.c:993, structure only): the nearest of 17 offsets at `distance` where the pill is free and rests on
 * a floor steeper than 40 degrees from vertical, else a fallback. Returns 1 when new_position was set. */
int bipmove_fix_pill(bipmove_bsp_t *b, const float old_position[3], float distance, float height, float width, float new_position[3]);

/* The cannot-stand test of biped_update_physics (bipeds.c:3022-3065), callable alone: 1 when a player pill whose lower sphere centre is `base` cannot stand up to `standing_height`
 * (the row's height_standing) because a feature (structure or placed scenery) is in the way. The same code bipmove_update_physics runs for BIPMOVE_OUT_CANNOT_STAND. */
int bipmove_cannot_stand(bipmove_bsp_t *b, const float base[3], float standing_height, float collision_radius);

/* math/real_math.c line_from_planes3d / point_from_planes3d (the crease line and corner point of collision_move_point), exposed for the tests and tools. Return 0 when the
 * planes are too parallel (|n0 x n1|^2 or the triple product below _real_epsilon 1e-4). `dir` is not normalised (|n0 x n1|). */
int bipmove_line_from_planes(const bipmove_plane_t *p0, const bipmove_plane_t *p1, float point[3], float dir[3]);
int bipmove_point_from_planes(const bipmove_plane_t *p0, const bipmove_plane_t *p1, const bipmove_plane_t *p2, float point[3]);

/* ---- per kind parameters (the .dcm phys rows) ------------------------------------------------------------------------------------- */

#define BIPMOVE_KIND_USES_PLAYER_PHYSICS (1u << 1)   /* biped_definitions.h biped flags */
#define BIPMOVE_KIND_FLYING (1u << 2)
#define BIPMOVE_KIND_PILL_CENTERED (1u << 3)
#define BIPMOVE_KIND_SPHERICAL (1u << 4)
#define BIPMOVE_KIND_PASSES_THROUGH_BIPEDS (1u << 5)   /* biped_definitions.h _biped_passes_through_bipeds_bit (the infection forms) */
#define BIPMOVE_KIND_CLIMBS_ANYTHING (1u << 6)

typedef struct {
    uint32_t tag_index, gp_kind, biped_flags;
    float collision_radius, height_standing, height_crouching;
    float maximum_slope_angle, minimum_normal_k;
    float downhill_k0, downhill_k1, downhill_velocity_scale;
    float uphill_k0, uphill_k1, uphill_velocity_scale;
    float jump_velocity, crouch_transition_velocity;
    float crouch_transition_time, max_soft_landing_time, max_hard_landing_time;   /* the biped tag's landing block (bipeds.c :893-940), seconds */
    float min_soft_landing_velocity, min_hard_landing_velocity, max_hard_landing_velocity;   /* wu/s */
    float standing_camera_height, crouching_camera_height;
} bipmove_kind_t;
/* matg player_information (game_globals.h) as exported. */
typedef struct {
    float walking_speed, double_speed_multiplier, run_forward_speed, run_backward_speed, run_sideways_speed, run_acceleration;
    float sneak_forward_speed, sneak_backward_speed, sneak_sideways_speed, sneak_acceleration, airborne_acceleration;
    float multiplayer_only_speed_multiplier, stun_movement_penalty, stun_turning_penalty, stun_jumping_penalty;
    float minimum_stun_time, maximum_stun_time;
} bipmove_player_info_t;
int bipmove_kind_count(const bipmove_bsp_t *b);
int bipmove_kind_row(const bipmove_bsp_t *b, int row, bipmove_kind_t *out);        /* 0 ok */
int bipmove_kind_by_tag(const bipmove_bsp_t *b, uint32_t tag_index, bipmove_kind_t *out);
int bipmove_player_info(const bipmove_bsp_t *b, bipmove_player_info_t *out);
/* A plain sphere / pill kind for tests and tools. */
void bipmove_kind_default(bipmove_kind_t *k, float radius);

/* ---- biped_update_physics --------------------------------------------------------------------------------------------------------- */

enum {   /* struct biped_physics in_flags (bipeds.c:314) */
    BIPMOVE_IN_AIRBORNE = 1 << 0, BIPMOVE_IN_SLIPPING = 1 << 1, BIPMOVE_IN_CROUCHED = 1 << 2, BIPMOVE_IN_TRYING_TO_STAND = 1 << 3,
    BIPMOVE_IN_FLYING = 1 << 4, BIPMOVE_IN_ABSOLUTE_MOVEMENT = 1 << 5, BIPMOVE_IN_NO_COLLISION = 1 << 6, BIPMOVE_IN_DEAD = 1 << 7,
    BIPMOVE_IN_PASS_THROUGH_BIPEDS = 1 << 8, BIPMOVE_IN_CLIMB_ANYTHING = 1 << 9
};
enum {   /* out_flags (bipeds.c:331) */
    BIPMOVE_OUT_AIRBORNE = 1 << 0, BIPMOVE_OUT_SLIPPING = 1 << 1, BIPMOVE_OUT_CANNOT_STAND = 1 << 2, BIPMOVE_OUT_SPLATTER = 1 << 3,
    BIPMOVE_OUT_VOLATILE_COLLISION = 1 << 4
};

/* struct biped_physics (bipeds.c:396) without the object bookkeeping. Fill the inputs, call bipmove_update_physics, read the outputs. */
typedef struct {
    uint16_t in_flags;
    float position[3];             /* the pill base: object origin + (0, 0, radius) unless the pill is centred at the origin */
    float forward[3];              /* facing (i, j used) */
    float aiming[3];
    float velocity[3];             /* last tick's translational velocity */
    float crouch_velocity;
    float movement_desired[3];     /* (forward, sideways, up) per tick, unrotated */
    float movement_penalty;
    float acceleration_maximum;    /* wu/tick/tick; BIPMOVE_REAL_MAX for animation driven AI */
    float airborne_acceleration_maximum;
    float height, width;           /* biped_get_physics_pill */
    float ground_tangential_velocity_max, ground_tangential_angle;   /* BIPMOVE_REAL_MAX, 0 normally (leaping actors 0.1, 0.5) */
    float minimum_normal_k;
    float downhill_k0, downhill_k1, downhill_velocity_scale, uphill_k0, uphill_k1, uphill_velocity_scale;
    bipmove_plane_t ground_plane;  /* in: the stored ground plane; out: the new one (depths_of_hell when airborne) */
    int32_t existing_support_surface;
    float standing_height, collision_radius;   /* the cannot-stand test (bipeds.c:3022): only for players with BIPMOVE_IN_CROUCHED | TRYING_TO_STAND */
    uint8_t check_stand;
    /* outputs */
    uint16_t out_flags;
    int32_t support_surface, stick_surface;
    float new_position[3], new_velocity[3];
    float landing_velocity, collision_velocity;
    int hit_count;
    bipmove_hit_t hits[BIPMOVE_MAX_HITS];   /* the collisions of the move (index 0 replaced by the stick surface when it was taken) */
} bipmove_physics_t;
extern const bipmove_plane_t bipmove_depths_of_hell;   /* physics/physics.c:291: n (0 0 1), d -256: the ground plane of an unsupported biped */
void bipmove_update_physics(bipmove_bsp_t *b, bipmove_physics_t *p);

/* ---- per actor state and the thin wrappers ---------------------------------------------------------------------------------------- */

typedef struct {
    float velocity[3];             /* object translational velocity (wu per tick); velocity[2] is the vertical speed */
    bipmove_plane_t ground_plane;  /* biped->biped.ground_plane */
    int32_t support_surface;       /* biped->biped.support_surface_index, -1 none */
    uint8_t airborne, slipping;    /* _biped_airborne_bit, _biped_slipping_bit */
} bipmove_actor_t;

/* The per tick input of a walking biped (what biped_update_moving hands biped_update_physics). */
typedef struct {
    float forward[3];              /* facing */
    float aiming[3];
    float movement_desired[3];     /* animation root motion dx, dy, dz for AI (bipeds.c:3653-3702); throttle * speed / 30 for the player */
    float movement_penalty;
    float acceleration_maximum;    /* BIPMOVE_REAL_MAX for AI that is neither airborne nor slipping (bipeds.c:3762), player run_acceleration / 30 */
    float airborne_acceleration_maximum;
    float crouch;                  /* biped->biped.crouch 0..1 (pill height only for players) */
    float crouch_velocity;
    uint16_t flags;                /* BIPMOVE_IN_DEAD | NO_COLLISION | PASS_THROUGH_BIPEDS | ABSOLUTE_MOVEMENT | TRYING_TO_STAND (the rest comes from the actor;
                                      CROUCHED is derived from crouch != 0 like bipeds.c:3956, TRYING_TO_STAND is the caller's `!animation->crouching` and only counts when crouch != 0) */
    uint8_t player;                /* biped->unit.player_index != NONE: the pill has height, cannot-stand applies */
    float ground_tangential_velocity_max, ground_tangential_angle;
} bipmove_input_t;
void bipmove_input_default(bipmove_input_t *in);

/* biped_new + biped_reset: ground plane depths_of_hell, not airborne (the biped flags are zero), no support surface. */
void bipmove_actor_init(bipmove_actor_t *a);
/* biped_find_nearby_support_surface (bipeds.c:2285, called by biped_new only for climbs_anything bipeds): sets the support surface and
 * ground plane to the nearest surface plane under `origin`. Returns 1 when one was found. */
int bipmove_actor_find_support(bipmove_bsp_t *b, bipmove_actor_t *a, const bipmove_kind_t *k, const float origin[3]);
/* biped_get_physics_pill (bipeds.c:665): base, height, width for an origin. */
void bipmove_pill(const bipmove_kind_t *k, const bipmove_input_t *in, const float origin[3], float base[3], float *height, float *width);
/* One tick of biped_update_moving's physics part for the actor at `origin`: runs bipmove_update_physics and applies its outputs
 * (translational velocity, ground plane, support surface, airborne / slipping flags, origin = new_position - (0, 0, radius)).
 * Returns the physics out_flags. `step` (optional) receives the full physics struct. */
int bipmove_actor_step(bipmove_bsp_t *b, bipmove_actor_t *a, const bipmove_kind_t *k, const bipmove_input_t *in, float origin[3],
                       bipmove_physics_t *step);
/* The same tick on a copy: the actor and the origin are NOT touched; new_origin gets where it would end up. A probe for AI steering. */
int bipmove_actor_probe(bipmove_bsp_t *b, const bipmove_actor_t *a, const bipmove_kind_t *k, const bipmove_input_t *in, const float origin[3],
                        float new_origin[3], bipmove_physics_t *step);

/* ---- counters (always on since the Mover page of the perf overlay, level.c; -DBIPMOVE_NO_STATS compiles them out) ------------------------------------------------ */
/* node_visits ... vertex_decodes count BOTH the structure and the placed objects' queries; obj_* are the objects' share of them (the delta around add_objects). The us_* fields
 * are microseconds in each phase of a query and only fill while bipmove_clock is set (the Mover page, never otherwise); clock_reads counts its reads. */
typedef struct {
    unsigned long calls, node_visits, leaves, leaf_items, plane_matches, surface_tests, surface_decodes, leaf_decodes, vertex_decodes;
    unsigned long f_spheres, f_cylinders, f_prisms, feature_tests, move_iterations;
    unsigned long obj_gathers, obj_parts, obj_nodes, obj_leaf_items, obj_surface_tests, obj_surface_decodes, obj_leaf_decodes, obj_vertex_decodes;
    unsigned long surface_rejects, obj_surface_rejects;   /* surface tests that the sphere's box turned away after the vertex decode (bipmove_surface_reject), all / the objects' share */
    unsigned long xf_points, xf_vecs;   /* matrix4x3 moves of a point / a vector into or out of a placed object's space (append_part: the query centre in, the found points and edges out), COLLISION_PLAN FTRV batching question */
    unsigned long us_struct, us_gather, us_parts, us_move, clock_reads;
} bipmove_stats_t;
extern bipmove_stats_t bipmove_stats;
extern int bipmove_gather;           /* 1 (the default): q_test_surface reads a surface's vertices with SH4ZAM-DCE's gather where the loader proved it (b->vgather); exact: the same floats as bipmove_vertex. 0: the byte reader (the host harness compares both) */
extern int bipmove_surface_reject;   /* 1 (the default): a surface whose vertices all lie beyond the same face of the query sphere's box is turned away before its vertex and edge tests; exact, see q_test_surface. COMPARE > SURFACE REJECT OFF */
void bipmove_set_surface_reject(int on);
/* F-AI-FAST-COLL (campaign + Firefight AI only, behind DEBUG > AI > AI FAST COLL; player and MP never set it):
 * per-body single-sided subtree entry cache (24 B) + SH4ZAM-DCE FIPR single-sided descent (shz_dce_bsp.h) + depth==0 leaf skip. */
typedef struct {
    uint32_t node;
    float anchor[3];
    float clear;
    uint8_t valid;
} bipmove_entry_t;
void bipmove_set_ai_fast(const bipmove_bsp_t *b, int fast_kernel, bipmove_entry_t *entry,
                         uint32_t probe_root, const float probe_anchor[3], float probe_clear);
uint32_t bipmove_prefix_sphere(const bipmove_bsp_t *b, const float center[3], float radius, float *out_clear);
extern uint64_t (*bipmove_clock)(void);   /* microseconds; NULL (the default) = no timing at all */
/* Per object type (the part's model tag): the parts gathered, the surface tests and vertex decodes they cost. Filled only while bipmove_clock is set (the Mover page), BIPMOVE_TYPE_ROWS
 * distinct tags at most (the rest are dropped); the page reads and clears it. */
#define BIPMOVE_TYPE_ROWS 16
typedef struct { uint32_t tag; unsigned long parts, tests, vdec; } bipmove_type_stat_t;
extern bipmove_type_stat_t bipmove_type_stats[BIPMOVE_TYPE_ROWS];
extern unsigned bipmove_type_stats_n;

#endif

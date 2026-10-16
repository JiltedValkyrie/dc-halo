/* Skeletal animation after the engine's own scheme (OpenCE models/model_animations.c, interface/first_person_weapons.c):
 * an animation graph (antr) has its own node tree; an animation gives each graph node a local orientation (rotation
 * quaternion + translation); graph matrices are built down that tree, and a model node takes the matrix of the graph node
 * of the same name, times its inverse bind pose.  Baked graphs: tools/assets/convert_anims.py (anims.pak).
 * All matrix work is SH4ZAM (XMTRX / FIPR). */
#ifndef HALO_ANIM_H
#define HALO_ANIM_H

#include <stddef.h>
#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

#define ANIM_MAX_NODES 64
#define ANIM_FPS 30.0f
#define ANIM_SLOTS 28   /* first-person weapon animation slots (OpenCE items/weapons.h) */

enum {   /* the slots a weapon graph maps to animations */
    ANIM_SLOT_IDLE = 0, ANIM_SLOT_POSING, ANIM_SLOT_PRIMARY_FIRE, ANIM_SLOT_MOVING, ANIM_SLOT_OVERLAYS,
    ANIM_SLOT_LIGHT_ON, ANIM_SLOT_LIGHT_OFF, ANIM_SLOT_RELOAD_EMPTY, ANIM_SLOT_RELOAD_FULL, ANIM_SLOT_OVERHEATED,
    ANIM_SLOT_READY, ANIM_SLOT_PUT_AWAY, ANIM_SLOT_OVERCHARGED, ANIM_SLOT_MELEE, ANIM_SLOT_SECONDARY_FIRE,
    ANIM_SLOT_OVERCHARGED_JITTER, ANIM_SLOT_THROW_GRENADE, ANIM_SLOT_AMMUNITION
};

typedef shz_mat3x4_t anim_mat_t;   /* column major: 3 columns of axes, then the position */

typedef struct {
    float rot[4];   /* quaternion xyzw (Halo convention: the matrix is the standard one of the conjugate) */
    float pos[3];
} anim_orient_t;

typedef struct {
    const uint8_t *blob;
    uint16_t node_count, anim_count;
    const int16_t *slots;    /* ANIM_SLOTS animation indices, -1 none */
    const int16_t *parent;   /* graph node parents, parent < node, -1 for the root */
    const uint8_t *table;    /* anim_count x 48 bytes */
} anim_set_t;

typedef struct {
    int anim;       /* -1: none */
    float t;        /* frames */
    int looping;
    int done;       /* a one-shot reached its end (and has no `next` animation) */
} animator_t;

int anim_set_init(anim_set_t *set, const void *blob, size_t size);   /* 0 ok */
int anim_find(const anim_set_t *set, const char *name);              /* -1 if missing */
int anim_slot(const anim_set_t *set, int slot);                      /* the graph's animation for a weapon slot, -1 */
int anim_find_idle(const anim_set_t *set);                           /* best standing idle for a biped */
/* Find a clip in the idle's seat/weapon-class family (e.g. stand rifle idle ->
 * stand rifle move-front). action may include a weapon type, e.g. "ar fire-1".
 * Returns -1 when that exact family has no clip; %N permutations are accepted. */
int anim_find_related(const anim_set_t *set, int idle, const char *action);
/* 'DCWC' (tools/assets/convert_anims.py, anims.pak key ANIM_STANCE_KEY | antr tag): the `stand` seat's weapon class idle and
 * move-front clips for a weapon type label ("" = unarmed), as units.c:8151 unit_set_or_test_seat_and_weapon_label matches it
 * (case-insensitive). label may be unterminated within label_len. 0 found, -1 absent or malformed. */
#define ANIM_STANCE_KEY 0xC0000000u
int anim_stance_find(const void *blob, size_t size, const char *label, size_t label_len, int16_t *idle, int16_t *move);
/* 'DCDV' (convert_anims.py, anims.pak key ANIM_DEVICE_KEY | antr tag): a machine graph's device animations (antr devices[0]) as DCN2
 * indices, -1 none: `position` (overlay on the position) and `power` (overlay on power).  0 found, -1 absent or malformed. */
#define ANIM_DEVICE_KEY 0x20000000u
int anim_device_find(const void *blob, size_t size, int16_t *position, int16_t *power);
int anim_frame_count(const anim_set_t *set, int anim);
int anim_loop_frame(const anim_set_t *set, int anim);
int anim_is_overlay(const anim_set_t *set, int anim);

void anim_play(animator_t *a, int anim, int looping);
void anim_update(const anim_set_t *set, animator_t *a, float dt);

/* Graph node orientations of a base animation at frame t (between frames: linear), nodes the animation leaves alone take its defaults. */
void anim_orient_base(const anim_set_t *set, int anim, float t, anim_orient_t out[]);
/* Add an overlay animation frame at `scale` to the orientations (OpenCE overlay_animation_apply_scaled). */
void anim_orient_overlay(const anim_set_t *set, int anim, int frame, float scale, anim_orient_t io[]);
/* The same at a fractional frame (OpenCE overlay_animation_apply_continuous): frame i = (int)frame blends into i + 1, the last frame
 * into frame 0, frame >= frame count clamps to the last frame with fraction 1.  Machines (devices.c device_preprocess_node_orientations). */
void anim_orient_overlay_continuous(const anim_set_t *set, int anim, float frame, float scale, anim_orient_t io[]);
/* Model default node orientations (OpenCE object_compute_node_matrices without a base animation): a device pose starts here.
 * model_nodes: DCMD nodes as rig_init. */
void anim_orient_bind(const uint8_t *model_nodes, int count, anim_orient_t out[]);
/* io = from * (1 - f) + io * f, rotations normalised (OpenCE interpolate_node_orientations). */
void anim_orient_blend(const anim_orient_t from[], anim_orient_t io[], int count, float f);
/* Matrices of the graph's nodes: the tree walked from `root` (OpenCE animation_graph_node_matrices_from_orientations). */
void anim_world(const anim_set_t *set, const anim_orient_t o[], const anim_mat_t *root, anim_mat_t world[]);

/* A model's skeleton against a graph: model node i takes graph node map[i] (0xFF: none, stays in the bind pose). */
typedef struct {
    int count;
    uint8_t map[ANIM_MAX_NODES];
    anim_mat_t inv_bind[ANIM_MAX_NODES];
} rig_t;

/* model_nodes: DCMD nodes (44 bytes: parent s16 at +0, translation 3f at +8, rotation quat xyzw at +20). */
int rig_init(rig_t *rig, const uint8_t *model_nodes, int count, const uint8_t *map);
/* skin[i] = world[map[i]] * inv_bind[i] for every model node: model space of the bind pose -> where the graph put it. */
void rig_skin(const rig_t *rig, const anim_mat_t world[], anim_mat_t skin[]);

void anim_mat_from(const float q[4], const float t[3], anim_mat_t *m);
void anim_mat_identity(anim_mat_t *m);
void anim_mat_mul(const anim_mat_t *a, const anim_mat_t *b, anim_mat_t *out);   /* out = a * b */

#endif

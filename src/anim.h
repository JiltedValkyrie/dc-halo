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
    ANIM_SLOT_OVERCHARGED_JITTER, ANIM_SLOT_THROW_GRENADE, ANIM_SLOT_AMMUNITION,
    ANIM_SLOT_LUNGE_DASH,   /* the Halo 2 sword's: OpenCE's misfire slots, unused here */
    ANIM_SLOT_LUNGE_STRIKE,
    ANIM_SLOT_OVERHEATING = 21, ANIM_SLOT_OVERHEATING_AGAIN, ANIM_SLOT_SHOTGUN_ENTER, ANIM_SLOT_SHOTGUN_EXIT_EMPTY,
    ANIM_SLOT_SHOTGUN_EXIT_FULL, ANIM_SLOT_OVERHEATED_EXIT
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
    uint32_t blob_size;      /* bytes behind blob: a clip must lie inside it */
} anim_set_t;

/* Called once a run when a clip's data does not lie inside its blob (anim.c reads the bind pose
 * instead). NULL: a printf row. */
typedef void (*anim_bad_clip_fn)(int anim, uint32_t offset, uint32_t blob_size);
void anim_set_bad_clip_hook(anim_bad_clip_fn hook);

/* 1 when the set can be read: on the console the set lies in RAM, its blob in the heap (after
 * the program's .bss, below the top of RAM) with the clip table inside it, and it has at most
 * ANIM_MAX_NODES nodes. A stale or overwritten set gives 0. The host checks the table only. */
int anim_set_ok(const anim_set_t *set);

typedef struct {
    int anim;       /* -1: none */
    float t;        /* frames */
    int looping;
    int done;       /* a one-shot reached its end (and has no `next` animation) */
} animator_t;

int anim_set_init(anim_set_t *set, const void *blob, size_t size);   /* 0 ok */
/* FIREFIGHT's extra clips of a graph (TP2b, ffbody.bin; Halo: DCE DEPARTURE): `extra` is a DCN2 of the SAME node tree holding only clips the base lacks. anim_set_append_size: the bytes of base + extra as one DCN2,
 * 0 when they do not fit together (another node count or parents, a malformed blob). anim_set_append writes it into out (that many bytes): the base clips keep their indices, the extra ones follow (their `next` rebased,
 * the base's slots kept); returns 0, -1 on a mismatch. */
size_t anim_set_append_size(const uint8_t *base, size_t base_size, const uint8_t *extra, size_t extra_size);
int anim_set_append(const uint8_t *base, size_t base_size, const uint8_t *extra, size_t extra_size, uint8_t *out, size_t out_size);
int anim_find(const anim_set_t *set, const char *name);              /* -1 if missing */
int anim_slot(const anim_set_t *set, int slot);                      /* the graph's animation for a weapon slot, -1 */
int anim_find_idle(const anim_set_t *set);                           /* best standing idle for a biped */
/* Find a clip in the idle's seat/weapon-class family (e.g. stand rifle idle ->
 * stand rifle move-front). action may include a weapon type, e.g. "ar fire-1".
 * Returns -1 when that exact family has no clip; %N permutations are accepted. */
int anim_find_related(const anim_set_t *set, int idle, const char *action);
/* F-PARITY-EVADE: the AI dive and evade clips of an actor's weapon class, found from its stand idle with anim_find_related. kind is gameplay.h GP_DIVE_* (tools/assets/convert_anims.py
 * DIVE_SLOTS order: front, back, left, right, evade left, evade right; units.c:8578-8594); NULL out of range. */
const char *anim_dive_action(unsigned kind);
/* A dive clip of `frame_count` frames runs one frame a 30 Hz tick and its last frame carries no motion (units.c:10432 ignore_translation, the corpse rule), so it is frame_count - 1
 * ticks long; 0 for a clip of under 3 frames (nothing to move by). anim_dive_pose_frame: the frame to show after `age` ticks of it have run (the one whose motion was just applied;
 * 0 before the first tick, the last shown frame frame_count - 2 when it outlasts the clip). */
unsigned anim_dive_ticks(int frame_count);
int anim_dive_pose_frame(unsigned age, int frame_count);
/* The same clip in another seat: the idle's name with its first word (the seat, "stand") replaced by `seat` ("crouch": stand pistol idle -> crouch
 * pistol idle). -1 when the graph has no such clip; %N permutations are accepted. */
int anim_find_in_seat(const anim_set_t *set, int idle, const char *seat);
/* 'DCWC' (tools/assets/convert_anims.py, anims.pak key ANIM_STANCE_KEY | antr tag): the `stand` seat's weapon class idle and
 * move-front clips for a weapon type label ("" = unarmed), as units.c:8192 unit_set_or_test_seat_and_weapon_label matches it
 * (case-insensitive). label may be unterminated within label_len. 0 found, -1 absent or malformed. */
#define ANIM_STANCE_KEY 0xC0000000u
int anim_stance_find(const void *blob, size_t size, const char *label, size_t label_len, int16_t *idle, int16_t *move);
/* The same row with the class's airborne clip (units.c:10646 _unit_state_airborne -> weapon class slot 16): -1 when the blob is a v0 one (a10) or the class has none. */
int anim_stance_find_air(const void *blob, size_t size, const char *label, size_t label_len, int16_t *idle, int16_t *move, int16_t *airborne);
/* The same row's throw-grenade clip (units.c:3496 weapon class slot throw-grenade): -1 when the
 * blob is older than version 2 or the class has none. 0 found, -1 absent or malformed. */
int anim_stance_find_throw(const void *blob, size_t size, const char *label, size_t label_len,
                           int16_t *throw_clip);
/* 'DCMA': the stand seat's OpenCE mouth-aperture overlay, as a DCN2 index. */
#define ANIM_MOUTH_KEY 0x60000000u
int anim_mouth_find(const void *blob, size_t size, int16_t *mouth);
/* The same blob's emotion overlay (the spare word, DCN2 index + 1; 0 and a10's blob: none): the stand seat's emotions clip, whose frame is the emotion index (units.c:11437-11467). -1 none. */
int anim_emotion_find(const void *blob, size_t size, int16_t *emotion);
/* 'DCDV' (convert_anims.py, anims.pak key ANIM_DEVICE_KEY | antr tag): a machine graph's device animations (antr devices[0]) as DCN2
 * indices, -1 none: `position` (overlay on the position) and `power` (overlay on power).  0 found, -1 absent or malformed. */
#define ANIM_DEVICE_KEY 0x20000000u
int anim_device_find(const void *blob, size_t size, int16_t *position, int16_t *power);
/* 9c P2: 'DCVS' kind 1 (convert_anims.py bake_riders, the same key as DCDV, told apart by the magic): a biped graph's seat row for a vehicle seat label (case-insensitive,
 * units.c unit_get_seat_entrance_point's _stricmp), with the extension row when the blob has one (ext word 72). Clips are DCN2 indices of the biped's own graph, -1 none.
 * types: the lower case weapon type labels (4 bytes, unterminated when 4 long) a unit can use in the seat (units.c:8192 unit_set_or_test_seat_and_weapon_label);
 * bounds: the armed class' aiming screen x0 x1 (yaw, radians, right negative) y0 y1 (pitch), meaningful when aim >= 0 (units.c:10098 the idle state's aiming screen). */
#define ANIM_RIDER_TYPES 12
typedef struct {
    int16_t enter, exit, idle, armed_idle, aim;
    uint8_t has_ext, armed, type_count;
    char types[ANIM_RIDER_TYPES][4];
    float bounds[4];
    uint32_t enter_snd, exit_snd;   /* #4: the enter / exit clip's sound tag index (ANIM_RIDER_NO_SOUND none) and the frame it plays on */
    int16_t enter_snd_frame, exit_snd_frame;
} anim_rider_t;
#define ANIM_RIDER_NO_SOUND 0xFFFFFFFFu
/* 0 found, -1 absent or malformed. A v1 blob (ext 0) gives has_ext 0, armed 0, no types, armed_idle / aim -1. */
int anim_rider_find(const void *blob, size_t size, const char *seat_label, anim_rider_t *out);
/* unit_can_use_weapon in that seat: the weapon tag label (the weapons.bin 4 byte label, maybe unterminated) is one of the seat's types (case-insensitive, whole). */
int anim_rider_weapon_ok(const anim_rider_t *r, const char *label, size_t label_len);

/* ---- unit damage animations: pings and deaths (M4) ----
 * 'DCDA' (convert_anims.py, anims.pak key ANIM_DAMAGE_KEY | antr tag): the biped graph's `unit damage` table with everything a ping
 * or a death needs around it.  OpenCE: units/units.c unit_ping_animation picks the clip, models/model_animations.c
 * build_damage_animation_index / animation_choose_random_permutation_internal index and pick it, units/bipeds.c
 * biped_update_moving applies its frame info.  The blob must outlive the anim_damage_t.  Every animation index is a DCN2 index of
 * the same graph, -1 none.  Absent key or any malformed blob: anim_damage_init fails and the caller keeps its old behaviour. */
#define ANIM_DAMAGE_KEY 0xA0000000u
#define ANIM_DAMAGE_TABLE 176   /* 4 types x 4 directions x 11 parts */
enum {   /* units/units.h _unit_damage_animation_* */
    ANIM_DAMAGE_SOFT_PING, ANIM_DAMAGE_HARD_PING, ANIM_DAMAGE_SOFT_KILL, ANIM_DAMAGE_HARD_KILL, ANIM_DAMAGE_TYPES
};
enum {   /* units/units.c _unit_damage_direction_*: where the damage came from, seen from the unit */
    ANIM_DAMAGE_FRONT, ANIM_DAMAGE_LEFT, ANIM_DAMAGE_RIGHT, ANIM_DAMAGE_BACK, ANIM_DAMAGE_DIRECTIONS
};
enum {   /* the antr part names; only gut, chest and head have clips of their own on most graphs, the rest fall back (see the bake) */
    ANIM_PART_GUT, ANIM_PART_CHEST, ANIM_PART_HEAD, ANIM_PART_L_ARM, ANIM_PART_L_HAND, ANIM_PART_L_LEG, ANIM_PART_L_FOOT,
    ANIM_PART_R_ARM, ANIM_PART_R_HAND, ANIM_PART_R_LEG, ANIM_PART_R_FOOT, ANIM_DAMAGE_PARTS
};
enum {   /* anim_damage_thresholds_t.flags */
    ANIM_DAMAGE_RESISTS_PINGS = 1,         /* unit flag `resists pings` (units.c:7164) */
    ANIM_DAMAGE_DOES_NOT_REORIENT = 2,     /* unit flag `don't reface during pings` (units.c:6942) */
    ANIM_DAMAGE_NO_DYING_AIRBORNE = 4      /* biped flag `has no dying airborne` (units.c:6784, 10368) */
};
enum { ANIM_INFO_NONE, ANIM_INFO_DX_DY, ANIM_INFO_DX_DY_DYAW, ANIM_INFO_DX_DY_DZ_DYAW };   /* animation frame_info_type */

typedef struct {
    uint32_t biped_tag;                     /* the bipd tag index these belong to */
    float soft_ping, hard_ping, hard_death; /* thresholds on the unit's current_body_damage, 0..1 (units.c:6583-6609) */
    uint16_t soft_ticks, hard_ticks;        /* soft / hard ping minimum interrupt ticks (the cache's runtime fields, seconds x 30) */
    uint32_t flags;                         /* ANIM_DAMAGE_* */
} anim_damage_thresholds_t;

typedef struct {
    const uint8_t *blob;
    size_t size;
    uint16_t table_count, clip_count, variant_count, flags;
    int16_t airborne_dead, landing_dead;
    uint32_t table_off, clips_off, variants_off, info_off;
} anim_damage_t;

/* Validate and index a blob.  anim_count: the graph's anim_set_t.anim_count (the blob must have been baked against it), or -1.
 * 0 ok, -1 absent or malformed (magic, sizes, offsets, a seat clip outside the graph). */
int anim_damage_init(anim_damage_t *d, const void *blob, size_t size, int anim_count);
/* OpenCE build_damage_animation_index: ((type * 4) + direction) * 11 + part; -1 when any is out of range. */
int anim_damage_index(int type, int direction, int part);
/* The table entry: the head of a permutation chain, -1 when the graph has no clip there (OpenCE then plays none: unit_ping_animation
 * ends a soft ping, and sets the dying state for a kill, whose seat clip anim_damage_landing_dead is the fallback). */
int anim_damage_head(const anim_damage_t *d, int type, int direction, int part);
/* OpenCE animation_choose_random_permutation_internal: while a >= 0, return a if r <= weight[a], else a = next[a].  r in [0, 1) is
 * the caller's (deterministic gameplay) random.  A chain that loops or leaves the graph gives `head` (the port's guard, model_animations.c:720);
 * r above the last weight (never in valid data, whose last weight is 1) gives the last clip instead of OpenCE's none. */
int anim_damage_pick(const anim_damage_t *d, int head, float r);
float anim_damage_weight(const anim_damage_t *d, int clip);   /* runtime_normalized_weight (cumulative), 0 when invalid */
int anim_damage_next(const anim_damage_t *d, int clip);       /* next_animation_index, -1 */
int anim_damage_main(const anim_damage_t *d, int clip);       /* runtime_parent_animation_index: the chain head, -1 */
int anim_damage_is_clip(const anim_damage_t *d, int clip);    /* 1 for a clip of the table / its chains / the stand seat's death clips */
/* units.c:6873-6908: a left / right / back clip that resolves to the front entry's chain counts as front (fallen_on_front stays
 * clear and the facing is not turned for it).  1 when main(clip) == head(type, front, part). */
int anim_damage_is_front_clip(const anim_damage_t *d, int type, int part, int clip);
int anim_damage_airborne_dead(const anim_damage_t *d);   /* the `stand` seat's airborne-dead clip, -1 */
int anim_damage_landing_dead(const anim_damage_t *d);    /* the `stand` seat's landing-dead clip, -1 */
/* Thresholds of a biped tag; a tag the blob has no row for gets the graph's default row (row 0).  0 exact row, 1 default row, -1 error. */
int anim_damage_thresholds(const anim_damage_t *d, uint32_t biped_tag, anim_damage_thresholds_t *out);
/* 1 when every biped sharing this graph has the same ping thresholds, flags and interrupt ticks. */
int anim_damage_thresholds_shared(const anim_damage_t *d);
/* Per-frame root motion of a damage clip (units/bipeds.c biped_update_moving).  out = dx, dy, dz, dyaw as authored: dx forward and
 * dy left in the unit's own frame, per tick, world units (CONFIRMED in biped_update_moving); dyaw radians per tick.  Returns the
 * clip's frame_info_type (ANIM_INFO_*) with the values for `frame`, or ANIM_INFO_NONE and zeros when the clip has none or frame is
 * outside it.  Apply frames 0 .. frame_count - 2, one per 30 Hz tick (biped_update_moving, bipeds.c:4326, runs before
 * unit_update_animation, :4420, steps the frame; units.c:10432 sets ignore_translation when the counter reaches frame_count - 1, so the
 * last frame's info is never applied).  dx / dy become the biped's velocity directly (bipeds.c:3758, acceleration unlimited); dyaw turns
 * its forward about up (bipeds.c:3704).  A player-physics biped (the cyborg, biped flag `uses player physics`) overwrites dx / dy with
 * its throttle (bipeds.c:3752-3824): its death clip does not slide. */
int anim_damage_frame_info(const anim_damage_t *d, int clip, int frame, float out[4]);
/* F-AI-SPEED step 2: the root motion speed of an AI graph's move-front / back / left / right clip, wu a second (the DCDA moves trailer, header flag
 * ANIM_DAMAGE_BLOB_MOVES: the clip's frame info |dx, dy| summed, x 30 / frames; bipeds.c:3633-3702 makes the playing clip's dx / dy the unit's velocity).
 * 0 when the blob has no trailer or no row for the clip (the caller keeps its kind's speed). */
#define ANIM_DAMAGE_BLOB_MOVES 2u   /* anim_damage_t.flags (the header's), not anim_damage_thresholds_t.flags */
float anim_damage_move_speed(const anim_damage_t *d, int clip);

/* OpenCE units.c UNIT_DAMAGE_REAR_CONE_ANGLE / FRONT_CONE_ANGLE and unit_damage_aftermath (7100-7155): the 2D direction the damage
 * travels (damage_data->direction) against the unit's forward.  angle = signed_angle_between_vectors2d(damage, forward) (acos of the dot,
 * negative when cross(damage, forward) < 0); |angle| < 0.785398185 is BACK, > 2.159845009 FRONT, else angle > 0 LEFT, else RIGHT.
 * A zero vector gives angle 0 (BACK) and *valid = 0 (no facing alignment then).  Cones are tested on the dot product, which is the
 * same classification without the trig.  Pass the damage vector as the damage TRAVELS (CONFIRMED: damage_data->direction is the
 * projectile's normalised velocity, items/projectiles.c:1565; the area damage vector from the epicentre to the object,
 * objects/damage.c:2579; melee the attacker's aim, units/units.c:9257; and the same field pushes the victim, damage.c:1052). */
int anim_damage_direction(const float damage_xy[2], const float forward_xy[2], int *valid);
float anim_damage_angle(const float damage_xy[2], const float forward_xy[2]);   /* the signed angle itself, radians */
int anim_damage_direction_from_angle(float angle);                                /* the cone test on an angle */

/* ---- AI weapon overlays: fire, charged, chamber, and the soft ping overlay (M4) ----
 * 'DCFA' (convert_anims.py, anims.pak key ANIM_FIRE_KEY | antr tag): per weapon type label of the biped graph's `stand` seat, the overlay
 * clip of each weapon overlay action, as DCN2 indices (-1 none), each the head of a permutation chain whose weights ride in the blob.
 * OpenCE chain (all CONFIRMED, units/units.c unless noted): items/weapons.c:weapon_fire (2802) -> weapon_set_state (2249) ->
 * unit_handle_weapon_state_change (3590) -> unit_animation_start_overlay_action (3517), which looks the clip up in
 * seat[unit.seat_index].weapon_classes[weapon_index].weapon_types[weapon_type_index].animations[slot] (the indices unit_set_or_test_seat_
 * and_weapon_label, 8151, stored for the unit's seat and weapon label), picks the permutation with
 * animation_choose_random_permutation_internal(TRUE, ..) and starts it at frame 0.  The pose: unit_preprocess_node_orientations (11327),
 * action replacement, then this overlay (11358), then the soft ping overlay (11368), both overlay_animation_apply (models/
 * model_animations.c:1101: rotation = overlay * base, translation added, scale multiplied; full weight, no scale factor) so
 * anim_orient_overlay(set, clip, frame, 1.0f, o) is that apply.  Absent key or label: no overlay plays (the caller's old behaviour). */
#define ANIM_FIRE_KEY 0xE0000000u
#define ANIM_FIRE_CLIPS 6   /* the overlay actions below, overlay_action - 1 */
enum {   /* units.c:721 _unit_weapon_overlay_*: unit.animation.overlay_action; 0 = none; the priority of the restart rule */
    ANIM_OVERLAY_NONE,
    ANIM_OVERLAY_PRIMARY_RECOIL,       /* weapon type animation slot 4, fire-1 */
    ANIM_OVERLAY_SECONDARY_RECOIL,     /* slot 5, fire-2 */
    ANIM_OVERLAY_PRIMARY_CHARGED,      /* slot 6, charged-1 */
    ANIM_OVERLAY_SECONDARY_CHARGED,    /* slot 7, charged-2 */
    ANIM_OVERLAY_PRIMARY_CHAMBER,      /* slot 2, chamber-1 */
    ANIM_OVERLAY_SECONDARY_CHAMBER,    /* slot 3, chamber-2 */
    ANIM_OVERLAY_ACTIONS
};
enum {   /* items/weapons.h _weapon_state_* */
    ANIM_WEAPON_IDLE, ANIM_WEAPON_PRIMARY_RECOIL, ANIM_WEAPON_SECONDARY_RECOIL, ANIM_WEAPON_PRIMARY_CHAMBER, ANIM_WEAPON_SECONDARY_CHAMBER,
    ANIM_WEAPON_PRIMARY_RELOAD, ANIM_WEAPON_SECONDARY_RELOAD, ANIM_WEAPON_PRIMARY_CHARGED, ANIM_WEAPON_SECONDARY_CHARGED
};
enum {   /* units/units.h _unit_state_*: unit.animation.state, the states the overlay rules look at */
    ANIM_UNIT_IDLE, ANIM_UNIT_GESTURE, ANIM_UNIT_TURN_LEFT, ANIM_UNIT_TURN_RIGHT, ANIM_UNIT_MOVE_FRONT, ANIM_UNIT_MOVE_BACK,
    ANIM_UNIT_MOVE_LEFT, ANIM_UNIT_MOVE_RIGHT, ANIM_UNIT_STUNNED_MOVE_FRONT, ANIM_UNIT_STUNNED_MOVE_BACK, ANIM_UNIT_STUNNED_MOVE_LEFT,
    ANIM_UNIT_STUNNED_MOVE_RIGHT, ANIM_UNIT_SLIDE_FRONT, ANIM_UNIT_SLIDE_BACK, ANIM_UNIT_SLIDE_LEFT, ANIM_UNIT_SLIDE_RIGHT,
    ANIM_UNIT_FLYING_FRONT, ANIM_UNIT_FLYING_BACK, ANIM_UNIT_FLYING_LEFT, ANIM_UNIT_FLYING_RIGHT, ANIM_UNIT_AIRBORNE, ANIM_UNIT_LAND_SOFT,
    ANIM_UNIT_LAND_HARD, ANIM_UNIT_HARD_PING, ANIM_UNIT_DYING_AIRBORNE, ANIM_UNIT_DYING, ANIM_UNIT_ENTERING_SEAT, ANIM_UNIT_EXITING_SEAT,
    ANIM_UNIT_USER_ANIMATION, ANIM_UNIT_AI_IMPULSE, ANIM_UNIT_MELEE_ATTACK, ANIM_UNIT_MELEE_AIRBORNE, ANIM_UNIT_MELEE_CONTINUOUS,
    ANIM_UNIT_THROW_GRENADE, ANIM_UNIT_RESURRECT_FRONT, ANIM_UNIT_RESURRECT_BACK, ANIM_UNIT_FEEDING, ANIM_UNIT_OPENING, ANIM_UNIT_CLOSING,
    ANIM_UNIT_LEAP_START, ANIM_UNIT_LEAP_AIRBORNE, ANIM_UNIT_LEAP_MELEE, ANIM_UNIT_SHIELD_SAPPING, ANIM_UNIT_HOVERING, ANIM_UNIT_STATES
};
enum {   /* models/model_animations.c enum animation_update_result */
    ANIM_STEP_RUNNING,
    ANIM_STEP_KEY_FRAME,          /* never returned by anim_step: key frames only trigger the clip's sound */
    ANIM_STEP_WILL_RESTART,       /* the counter just reached frame_count - 1 of a clip without a loop frame */
    ANIM_STEP_RESTARTED,          /* the counter ran past the end: permutation re-picked from the chain head, frame 0 */
    ANIM_STEP_LOOPED              /* the counter ran past the end of a clip with a loop frame: back to the loop frame */
};
enum { ANIM_OVERLAY_RUNNING, ANIM_OVERLAY_CLEARED, ANIM_OVERLAY_REPICK };   /* anim_overlay_tick / anim_soft_ping_tick */

/* The clips of a weapon type label (as the weapon definition names it, "" = unarmed; case-insensitive; label may be unterminated within
 * label_len), clips[k] for overlay action k + 1, -1 none.  0 found, -1 absent, malformed, or no such label.  The blob is only read. */
int anim_fire_find(const void *blob, size_t size, const char *label, size_t label_len, int16_t clips[ANIM_FIRE_CLIPS]);
/* clips[] entry of an overlay action (ANIM_OVERLAY_PRIMARY_RECOIL..), -1 for ANIM_OVERLAY_NONE or an action out of range. */
int anim_fire_clip(const int16_t clips[ANIM_FIRE_CLIPS], int overlay_action);
/* animation_choose_random_permutation_internal on the blob's chain table: from the head clip, the first clip whose weight is >= r, else
 * its next; r in [0, 1] is the caller's (deterministic gameplay) random.  A head the table does not list is returned as is, a chain that
 * loops gives the head (the port's guard, model_animations.c:720), r past the last weight gives the last clip (as anim_damage_pick: valid
 * data ends at weight 1).  -1 for a negative head or a malformed blob. */
int anim_fire_pick(const void *blob, size_t size, int head, float r);

/* ---- AI melee: the swing clip (campaign maps that port the AI melee; docs/archive/campaign/CAMPAIGN_RUNTIME.md "AI melee animation") ----
 * 'DCMC' (convert_anims.py, anims.pak key ANIM_MELEE_KEY | antr tag, written only for a map in MELEE_MAPS): per weapon type label of the biped graph's `stand`
 * seat, the melee attack clip of the weapon CLASS that label selects, as a DCN2 index (-1 none), the head of a permutation chain.  OpenCE chain (all
 * CONFIRMED, units/units.c): actions.c / action_charge.c -> unit_melee_attack_begin (4334) -> unit_animation_set_state(_unit_state_melee_attack)
 * (10501), which takes weapon_class->animations[_unit_weapon_class_animation_melee_attack] (10611, the 40th entry of the list, units.h:255-309) and
 * picks a permutation with animation_choose_random_permutation_internal (10753); the animation's key frame event is the blow (10326
 * unit_cause_melee_damage).  Absent key or label: no swing clip plays (the swing is gameplay.c's timer only).  The blob is only read. */
#define ANIM_MELEE_KEY 0x30000000u
/* The clip of a weapon type label ("" = unarmed; case-insensitive; label may be unterminated within label_len).  0 found, *attack = the head clip or -1
 * (a class without a melee animation); -1 absent, malformed or no such label. */
int anim_melee_find(const void *blob, size_t size, const char *label, size_t label_len, int16_t *attack);
/* 'DCAI' (convert_anims.py bake_aim, anims.pak key ANIM_AIM_KEY | antr tag; FIREFIGHT maps only): per stand / crouch weapon class of a biped graph, its idle clip and the class' aiming screen bounds
 * (OpenCE animation_aiming_screen_bounds: the right / left yaw and down / up pitch frame counts and the radians per frame). The aim-still / aim-move CLIPS are found by name from the idle
 * (anim_find_related), they may sit in ffbody.bin. src/aim_screen.h turns a row and an aiming vector into the grid cell. */
#define ANIM_AIM_KEY 0x70000000u
typedef struct { int16_t idle; uint8_t yaw_neg, yaw_pos, pitch_neg, pitch_pos; float yaw_neg_delta, yaw_pos_delta, pitch_neg_delta, pitch_pos_delta; } anim_aim_t;
int anim_aim_find(const void *blob, size_t size, int idle, anim_aim_t *out);   /* 0 found, -1 none or a bad blob */
/* The chain row of `clip` (a head anim_melee_find gave, or a clip an earlier call returned): 0 found, *next = the permutation that follows it (-1 the
 * chain ends here); -1 when the clip is not listed (a bake that cut the chain, or a clip that is no melee animation), the blob is malformed, or clip < 0.
 * gameplay.c draws the permutation (0 the head, 1 its next, GP_EVENT_ACTOR_MELEE target[2]); the caller steps `perm` times from the head and stops where
 * the chain ends (a bake that lost the next clip plays the head: the swing then outlasts its clip and holds the last frame, as an unlisted clip does). */
int anim_melee_next(const void *blob, size_t size, int clip, int16_t *next);

/* unit_handle_weapon_state_change (units.c:3628): the overlay action a weapon state starts, ANIM_OVERLAY_NONE for the states that start
 * none (idle, reloads: a reload is an action animation, not an overlay; ready, put away). */
int anim_overlay_for_weapon_state(int weapon_state);
/* units.c:3561 `overlay_action >= unit.animation.overlay_action`: a new overlay restarts the running one only at equal or higher priority
 * (the current action is ANIM_OVERLAY_NONE while nothing runs, so any action starts then).  A refused request leaves the running overlay
 * untouched.  0 too for new_action ANIM_OVERLAY_NONE or out of range (no clip is looked up for it). */
int anim_overlay_restarts(int current_action, int new_action);
/* units.c:3563-3579: the unit states that refuse to start a weapon overlay: hard ping, dying (both), entering / exiting a seat, ai impulse,
 * melee (attack, airborne, continuous), throw grenade, resurrect (front, back), leap start, leap melee.  1 = may start. */
int anim_overlay_may_start(int unit_state);
/* units.c:7992 unit_animation_overlay_action_loops: state >= turn_right && state <= move_front, i.e. exactly ANIM_UNIT_TURN_RIGHT and
 * ANIM_UNIT_MOVE_FRONT.  A weapon overlay that ends in one of them is not cleared: it re-picks a permutation and plays again. */
int anim_overlay_loops(int unit_state);
/* The frame counter of models/model_animations.c animation_update_internal, one 30 Hz tick: *frame + 1; past the last frame with a loop
 * frame (> 0) it goes to min(loop_frame, frame_count - 1) and answers LOOPED, without one it goes to frame 0 and answers RESTARTED (the
 * caller re-picks the permutation from the chain head, anim_fire_pick); on frame_count - 1 without a loop frame it answers WILL_RESTART.
 * A clip of one frame therefore restarts every tick.  frame_count < 1: *frame = 0, RESTARTED. */
int anim_step(int frame_count, int loop_frame, int *frame);
/* units.c:10516-10532: the weapon overlay of a unit in unit_state, one tick.  The counter advances with anim_step, then the overlay is
 * cleared (ANIM_OVERLAY_CLEARED: overlay_action 0, no clip) on WILL_RESTART or LOOPED unless anim_overlay_loops(unit_state); RESTARTED
 * answers ANIM_OVERLAY_REPICK (the clip is a new permutation of the same chain at frame 0, the overlay stays); else RUNNING.  So a clip
 * of n frames shows frames 0 .. n - 2 and is gone when the counter hits n - 1; while the unit turns right or moves forward it shows
 * 0 .. n - 1 and repeats.  frame_count < 1 clears.  Order inside the tick (fire before or after this update) moves the first shown
 * frame by one tick: HYPOTHESIS, not traced.  Pose frame = *frame after the call, unless CLEARED. */
int anim_overlay_tick(int frame_count, int loop_frame, int unit_state, int *frame);
/* units.c:10347-10357, the soft ping overlay (units.c:6712 starts it at frame 0, no state gate, no loop exemption): same counter, cleared
 * only when anim_step answers WILL_RESTART (the counter hits n - 1), so it shows frames 0 .. n - 2 at full weight, also on a dead unit
 * (unit_died, 2743, clears only the action overlay, 2844).  RESTARTED (a clip of one frame) answers REPICK.  Not cleared on LOOPED. */
int anim_soft_ping_tick(int frame_count, int loop_frame, int *frame);

int anim_frame_count(const anim_set_t *set, int anim);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* MP class idle's spare u16 carries its source slot-20 throw target with bit 15
 * set and index+1 below it. -1 for legacy/missing/invalid metadata. */
int anim_class_throw(const anim_set_t *set, int idle);
/* MP DCN2 spare u16 stores primary key+1; -1 for legacy/invalid metadata. */
int anim_primary_key_frame(const anim_set_t *set, int anim);
#endif
int anim_loop_frame(const anim_set_t *set, int anim);
/* The clip's footstep frames (DCN2 entry bytes 44, 45 = the antr `left/right foot frame index`, OpenCE bipeds.c
 * animation_left_foot_frame_index). Returns non-zero when the clip makes footsteps (either index non-zero: biped_try_to_make_footsteps
 * tests `left || right` before comparing the frame, so a left foot on frame 0 counts when the right foot frame is not 0). Old data: 0 0. */
int anim_foot_frames(const anim_set_t *set, int anim, int *left, int *right);
int anim_is_overlay(const anim_set_t *set, int anim);
/* #288: the clip is world relative (antr flags bit 1, OpenCE model_animation_definitions.h:34; DCN2 spare word 0x4000, convert_anims.py): node 0 is in world
 * space and the object's position and facing are not applied (objects.c:2677, :2785, :2833 object_compute_node_matrices). Old data: 0. */
int anim_world_relative(const anim_set_t *set, int anim);

void anim_play(animator_t *a, int anim, int looping);
void anim_update(const anim_set_t *set, animator_t *a, float dt);
/* One-shots that never follow the clip's baked `next` (anim_update does): a death or ping clip is picked up front with the
 * permutation weights (anim_damage_pick) and its `next` is only the permutation chain.  Both hold and set done; neither loops.
 * anim_update_oneshot holds the last frame (t = frame_count - 1).  anim_update_dying holds where OpenCE's dying biped rests:
 * the frame counter reaches frame_count - 1, models/model_animations.c:543 answers "will restart" and units/units.c:10398-10438
 * (unit_update_animation, case _unit_state_dying) sets ignore_translation and decrements the counter, so the pose settles
 * on frame_count - 2 and never shows the last frame (CONFIRMED by the arithmetic; the pose is built from that counter, objects.c:2673). */
void anim_update_oneshot(const anim_set_t *set, animator_t *a, float dt);
void anim_update_dying(const anim_set_t *set, animator_t *a, float dt);
int anim_dying_hold_frame(const anim_set_t *set, int anim);   /* frame_count - 2, at least 0; -1 for a bad clip */

/* Graph node orientations of a base animation at frame t (between frames: linear), nodes the animation leaves alone take its defaults. */
void anim_orient_base(const anim_set_t *set, int anim, float t, anim_orient_t out[]);
/* Add an overlay animation frame at `scale` to the orientations (OpenCE overlay_animation_apply_scaled). */
void anim_orient_overlay(const anim_set_t *set, int anim, int frame, float scale, anim_orient_t io[]);
/* Apply an overlay from another graph onto model-node-order orientations.
 * `map[model_node]` is that model node's source graph node (DCAR). Used when
 * a cinematic clip was retargeted to model-node order but its mouth overlay
 * remains in the unit's normal graph. */
void anim_orient_overlay_mapped(const anim_set_t *set, int anim, int frame, float scale, const uint8_t map[], int count, anim_orient_t io[]);
/* The same at a fractional frame (OpenCE overlay_animation_apply_continuous): frame i = (int)frame blends into i + 1, the last frame
 * into frame 0, frame >= frame count clamps to the last frame with fraction 1.  Machines (devices.c device_preprocess_node_orientations). */
void anim_orient_overlay_continuous(const anim_set_t *set, int anim, float frame, float scale, anim_orient_t io[]);
/* 9c AIM: an aiming screen overlay (OpenCE models/model_animations.c:1756 aiming_screen_apply) at the grid cell frame[4] = frame_index00, 10, 01, 11 with the yaw and pitch
 * fractions in [0, 1] (src/vehicle.c vehicle_aim_pose computes them): the four frames blended bilinearly, multiplied / added onto io. A bad frame or fraction: nothing. */
void anim_orient_overlay_grid(const anim_set_t *set, int anim, const int16_t frame[4], float yaw_fraction, float pitch_fraction, anim_orient_t io[]);
/* Model default node orientations (OpenCE object_compute_node_matrices without a base animation): a device pose starts here.
 * model_nodes: DCMD nodes as rig_init. */
void anim_orient_bind(const uint8_t *model_nodes, int count, anim_orient_t out[]);
/* io = from * (1 - f) + io * f, rotations normalised (OpenCE interpolate_node_orientations). */
void anim_orient_blend(const anim_orient_t from[], anim_orient_t io[], int count, float f);
/* A unit state's base clip as the whole pose (units.c unit_preprocess_node_orientations with a base animation; the vehicle door of unit_open / unit_close, work item F): io becomes the clip at
 * `frame` (held at the last frame past its end), blended with the pose the state before it left, (prev_anim at prev_frame, or io as it stands when prev_anim < 0: the model's default orientations)
 * by weight (objects.c:2767 interpolate_node_orientations, (index + 1) / count). weight >= 1 skips the blend. */
void anim_orient_state(const anim_set_t *set, int anim, float frame, int prev_anim, float prev_frame, float weight, anim_orient_t io[]);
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

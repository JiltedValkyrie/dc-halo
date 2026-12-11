#ifndef HALO_DEVICES_H
#define HALO_DEVICES_H
#include <stddef.h>
#include <stdint.h>
#include "collision.h"
#include "campaign.h"
/* OpenCE machines (devices/devices.c, device_machines.c): every machine is a device with a power group and a position group.
 * Scripts and the auto-open rule set a GROUP's value; each member then eases toward it (accelerate_to_position). */
#define DEVICE_NAMES 640                                  /* == CAMPAIGN_MAX_OBJECTS (level.c asserts it) */
#define DEVICE_MAX 512                                    /* boxes per BSP: door placements x parts (a blast door is 4) */
#define DEVICE_GROUPS (CAMPAIGN_MAX_GROUPS + 2 * DEVICE_NAMES)   /* scenario groups, then up to two runtime groups per device */
#define DEVICE_TICK (1.0f / 30.0f)
#define DEVICE_MAX_TICKS 4                                /* sim ticks per devices_update call (mirrors gameplay GP_MAX_STEPS) */
/* characters\cyborg\cyborg bounding radius (elite .44, grunt .48, captain .40). OpenCE tests the biped's bounding sphere
 * (centre = root node + tag offset, x offset <= .15 ignored here) against the door's sphere. */
#define DEVICE_BIPED_RADIUS 0.45f
enum { DEVICE_GROUP_ONCE = 1, DEVICE_GROUP_CHANGED = 2 };   /* flags: can change only once, changed once */
enum { DEVICE_F_REVERSED = 1, DEVICE_F_NOT_USABLE = 2, DEVICE_F_LOOPS = 4, DEVICE_F_DISCRETE = 8 };   /* dflags */
typedef struct { float value; uint8_t flags; } device_group_t;
typedef struct {
    float position, position_velocity, power, power_velocity;
    float v_pow, a_pow, v_pos, a_pos, v_dep, a_dep, delay_max, activation_radius, bound_radius, bound_offset[3];
    int32_t door_open_ticks, open_max;
    int16_t delay_ticks, power_group, position_group;
    uint8_t type;       /* 0 door, 1 platform, 2 gear (spins) */
    uint8_t mflags;     /* placement machine flags: bit0 does not operate automatically, bit1 one sided */
    uint8_t dflags;     /* DEVICE_F_* */
    uint8_t valid, bound, changed;   /* changed: position or power moved since the pose was last refreshed */
    uint8_t elevator;   /* the machine tag's is-elevator flag (device_definitions.h _machine_is_elevator_bit): it carries the bipeds standing on it (level.c lift_carry) */
    uint8_t absent;     /* a not automatic placement no script has object_created yet (objects.c object_new_from_scenario): it has no collision */
    float centre[3], forward[3];     /* world, set by devices_bind */
    uint32_t graph_tag;
} device_t;
/* The position whose clip frame is 0, the bind pose: a reversed machine plays the clip backwards (OpenCE devices/devices.c :382, :1038, :1043, :1067), so at position 0 it rests on the LAST frame */
static inline float device_bind_position(const device_t *dev) { return dev->dflags & DEVICE_F_REVERSED ? 1.0f : 0.0f; }
typedef struct {
    uint16_t id;
    int16_t node;                /* model node whose collision tree this part is (pose_device skin index) */
    float pos[3], rotation[9], lo[3], hi[3], world_lo[3], world_hi[3];
    const coll_model_t *model;   /* the machine's OpenCE collision node (NULL: lo..hi is a plain box) */
    float to_node_bind[12];      /* model space -> that node's bind space, 3x4 row major */
    float to_node[12];           /* model space -> that node's CURRENT space (to_node_bind * inverse skin) */
    uint8_t featured;            /* the caller made this part a feature of the biped mover (doorfeat.pak): devices_trace_unfeatured skips it while its device is at rest */
    uint8_t open_hidden;         /* a graph-less door's model box: its mesh is hidden once the device is fully open (level.c door_open_hidden), so the box is gone too (devices_box_open_passable) */
    uint8_t melee_material;      /* the coll tag's OpenCE material type + 1 (doorcoll.pak part pad, level.c add_door_boxes), 0 none: devices_melee_material */
} device_box_t;
typedef struct {
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    /* F-MP-OFFSET: the head first. No machine in a match or a FIREFIGHT run (level.c DEVICES_RESIDENT): those read only these four words of the real block */
    unsigned group_count;
    unsigned count;
    float accumulator;
    uint32_t tick;
    device_t dev[DEVICE_NAMES];
    device_group_t groups[DEVICE_GROUPS];
    device_box_t boxes[DEVICE_MAX];
#else
    device_t dev[DEVICE_NAMES];
    device_group_t groups[DEVICE_GROUPS];
    unsigned group_count;
    device_box_t boxes[DEVICE_MAX];
    unsigned count;
    float accumulator;
    uint32_t tick;
#endif
} devices_t;
typedef struct { float centre[3], radius; uint8_t enemy; } device_biped_t;
void devices_init(devices_t *d);
/* Drops the collision boxes only; device and group state persists across BSPs. */
void devices_clear_area(devices_t *d);
/* Builds groups and devices from the package: scenario groups first (index = scenario index), then per row its groups, or a
 * new runtime group (initial from the placement flags). position/power take the group's value; velocities start at 0. */
void devices_load_scenario(devices_t *d, const campaign_door_t *rows, unsigned n, const campaign_group_t *groups, unsigned ngroups);
/* Places a device in the world (bounding sphere centre, forward axis); only bound devices auto-open. -1 when unknown. */
int devices_bind(devices_t *d, unsigned id, const float pos[3], const float rotation[9]);
/* Whole-bounds box (node 0). Both return -1 (and print) when DEVICE_MAX is hit. */
int devices_add(devices_t *d, unsigned id, const float pos[3], const float rotation[9], const float lo[3], const float hi[3]);
/* The door blocks where its OpenCE collision node does. lo/hi bound that node in its bind space (early out). */
int devices_add_model(devices_t *d, unsigned id, const float pos[3], const float rotation[9], const coll_model_t *model,
                      const float to_node_bind[12], int node, const float lo[3], const float hi[3]);
/* device_set_power: the device's power at once, plus its power group (a group change). */
void devices_set_power(devices_t *d, unsigned id, float value);
/* device_set_position: a group change; returns 1 when the group value changed. */
int devices_set_desired_position(devices_t *d, unsigned id, float value);
/* device_set_position_immediate: snaps the position group and all its members. */
void devices_set_actual_position(devices_t *d, unsigned id, float value);
int devices_group_set(devices_t *d, unsigned group, float value);
void devices_group_set_immediate(devices_t *d, unsigned group, float value);
void devices_set_automatic(devices_t *d, unsigned id, int on);
float devices_group_get(const devices_t *d, unsigned group);
/* device_one_sided_set (bit 1) / device_set_never_appears_locked (bit 2) on a machine (devices.c:803, :568): the placement machine flags, set or cleared. */
void devices_set_machine_flag(devices_t *d, unsigned id, unsigned bit, int on);
/* device_group_change_only_once_more_set (devices.c:834): the group can change only once (on) or freely (off), and is no longer spent. */
void devices_group_once_more(devices_t *d, unsigned g, int on);
/* Fixed 30 Hz ticks (at most DEVICE_MAX_TICKS per call): device_update then machine_update for every device. */
void devices_update(devices_t *d, float dt, const device_biped_t *bipeds, unsigned n);
/* Re-poses one box. skin / inv_skin: the node's current skin matrix and its rigid inverse, 3x4 row major. */
void devices_box_pose(devices_t *d, unsigned box, const float inv_skin[12], const float skin[12]);
/* Expanded oriented box sweep. Returns fraction, writes world normal on a hit. */
void devices_set_absent(devices_t *d, unsigned id, int absent);   /* an absent machine is not solid until its object_create */
float devices_trace(const devices_t *d, const float a[3], const float b[3], float radius, float normal[3]);
/* devices_trace without the featured boxes of devices at rest (the biped mover's post clip: those panels are features of its collision_move_pill). */
float devices_trace_unfeatured(const devices_t *d, const float a[3], const float b[3], float radius, float normal[3]);
/* 1 when box is a graph-less door's model box (open_hidden) whose device is fully open, not reversed and not closing: its mesh is not drawn, so the box does not block. */
int devices_box_open_passable(const devices_t *d, unsigned box);
int devices_box_at_rest(const devices_t *d, unsigned box);   /* its device does not move (position velocity 0) and is present */
/* devices_trace that also names the device (the placement id) it hit first, -1 on a miss. */
float devices_trace_hit(const devices_t *d, const float a[3], const float b[3], float radius, float normal[3], int *hit_id);
/* The material type (OpenCE global material type) of a machine's collision for the melee hit sound: the first box of device id that has one, 0xFFFF none. */
unsigned devices_melee_material(const devices_t *d, unsigned id);
/* machine_try_to_open_with_damage (device_machines.c:170): a machine placed "opened by melee attack" (machine flag bit 3) is set to its
 * open position at once (device_set_actual_position 1.0). Returns 1 when it opened. */
#define DEVICE_MACHINE_OPENED_BY_MELEE (1u << 3)
int devices_melee_open(devices_t *d, unsigned id);

/* ---- controls (OpenCE devices/device_controls.c, devices.c device_touched / device_can_change_position / device_frontfacing, game/players.c
 * player_examine_nearby_device + player_handle_action touch_device) ----
 * A control is a device (power group, position group: devices_load_scenario builds them from a type 3 row of the machine table, so groups,
 * checkpoints and saves treat it like any machine) plus the control tag's behaviour, which campaign/controls.bin ('DCCT', one 40 byte row per
 * control placement, tools/assets/convert_campaign.py control_table) carries: type, triggers_when, call_value, the placement's control flags and
 * custom name, the tag's icon text. The table is static (loaded once per map); the bind below is per BSP, like devices_bind. */
#define DEVICE_CONTROL_MAX 32
enum { DEVICE_CONTROL_TOGGLE, DEVICE_CONTROL_ON, DEVICE_CONTROL_OFF, DEVICE_CONTROL_CALL };   /* _control_definition.type */
enum { DEVICE_CONTROL_TOUCHED, DEVICE_CONTROL_DESTROYED };                                    /* _control_definition.triggers_when */
enum { DEVICE_CONTROL_BOTH_SIDES = 1 };                                                       /* control_datum flag 0, scenario control flag 0 */
typedef struct {
    uint32_t id;                 /* object name == device id (the type 3 row of the machine table) */
    uint32_t model_tag;
    uint16_t type, triggers_when;
    float call_value;
    uint32_t flags;              /* DEVICE_CONTROL_* from the placement */
    int32_t custom_name;         /* custom_object_names string index, -1 none (control_place: scenario custom name - 1) */
    int32_t icon_text;           /* the tag's hud text message index: alternate_icon_text string of the touch_device message */
    float pos[3];                /* placement position: how level.c finds the placement of this row */
    uint8_t bound, has_front;    /* has_front: the model has a "front" marker (object_get_marker_by_name(control, "front")) */
    float front[3];              /* that marker's forward axis in the world, set by device_control_bind */
} device_control_t;
typedef struct { device_control_t c[DEVICE_CONTROL_MAX]; unsigned count; } device_controls_t;
/* Parses a DCCT blob; 0 when valid. A missing or bad file leaves the table empty (the caller passes NULL / 0). */
int device_controls_parse(device_controls_t *t, const void *blob, size_t size);
/* Placed in the world: devices_bind has set the device's bounding sphere; this sets the world "front" direction (front_local: the marker's forward axis in the model, or NULL). */
void device_control_bind(device_controls_t *t, unsigned index, const float rotation[9], const float front_local[3]);
void device_controls_clear_area(device_controls_t *t);
/* ---- device sounds (OpenCE devices.c device_effect_new :929, tools/assets/convert_campaign.py devfx.bin 'DCDX') ----
 * device_update plays the delay effect (:485), the start effects (:520, the position velocity changes direction or leaves 0), the stop effects (:509, the
 * position arrived), device_group_set_desired_value the repowered / depowered effect of every device on that power group (:790), control_toggle the on / off
 * effect of a control, or its denied effect (device_controls.c :205-216). The port plays the first snd! of each effect (an effe's other parts are particles,
 * decals and further sounds: not played). The table is one per map (a static of devices.c, outside devices_t so a checkpoint copy neither holds nor replays it);
 * the events are cosmetic, never checkpointed: the level pops them after devices_update and plays them at the device. */
#define DEVICE_FX_MAX DEVICE_NAMES
#define DEVICE_FX_QUEUE 32
enum { DEVICE_FX_OPEN, DEVICE_FX_CLOSE, DEVICE_FX_OPENED, DEVICE_FX_CLOSED, DEVICE_FX_DEPOWERED, DEVICE_FX_REPOWERED, DEVICE_FX_DELAY,
       DEVICE_FX_ON, DEVICE_FX_OFF, DEVICE_FX_DENY, DEVICE_FX_KINDS };   /* devi positive start, negative start, positive stop, negative stop, ..., ctrl on / off / denied */
typedef struct { uint32_t id, tag; uint8_t kind; float pos[3]; float min_dist, max_dist; } device_sound_t;   /* min_dist / max_dist: device_fx_distance, else 0 0 */   /* the device (object name), the snd! tag, DEVICE_FX_*, its bounding sphere centre */
/* Parses a DCDX blob (rows of 48 bytes: object name u32, DEVICE_FX_KINDS snd! tags u32, 0xFFFFFFFF none, the machine or control tag index u32: the loops of
 * vehsfx.bin version 3 are found by it). 0 when valid; NULL, a bad file or a map without devfx.bin leaves the table empty (-1). */
int device_fx_load(const void *blob, size_t size);
/* The distances of a device sound (the optional 'DDST' section after the rows: {snd! tag u32, minimum f32, maximum f32}, OpenCE sound_definition_get_minimum_distance / _maximum_distance:
 * the snd!'s own, else its sound class): 1 and the pair when the table has the tag, else 0 (an older devfx.bin: the caller falls back to the device_door class 0.9 / 5 wu). */
int device_fx_distance(uint32_t tag, float *minimum, float *maximum);
/* The optional 'DBSP' section after the rows ({object name u32, bsp mask u32}: a bit per scenario BSP index, all ones for a device placed in no known BSP): device_fx_tags_in lists the
 * sound tags of the machines placed in that BSP only (the level preloads those, tools/assets/sfx_areas.py plans the same set per BSP); bsp >= 32 lists all, as device_fx_tags. */
unsigned device_fx_tags_in(uint32_t *out, unsigned max, unsigned bsp);
/* Row i of the table (every placed machine or control whose tag has an effect sound or an lsnd attachment): its object name and tag index. */
unsigned device_fx_count(void);
int device_fx_row(unsigned i, uint32_t *object, uint32_t *tag);
/* The looping sounds' view of a device (devices.c device_export_function_values :273-345), each 0..1: power, |power velocity| / its maximum, position,
 * |position velocity| / its maximum, delay ticks / delay. 0 when the device is not valid. */
int devices_function_inputs(const devices_t *d, unsigned id, float out[5]);
/* The placement frame devices_bind was given (origin, row major rotation); 0 when the device was never bound. Kept outside devices_t (a checkpoint copy). */
int devices_frame(const devices_t *d, unsigned id, float origin[3], float r[9]);
/* The distinct snd! tags of the table (the level preloads them: sfx_play plays resident clips only), at most `max`; returns the count. */
unsigned device_fx_tags(uint32_t *out, unsigned max);
/* Next queued event of a device bound into the loaded BSP (pos is its centre); 0 when none. */
int devices_pop_sound(const devices_t *d, device_sound_t *out);
/* devices.c device_can_change_position: the position group is not spent (change-only-once and already changed), the device is usable and powered (power group == 1). */
int device_can_change_position(const devices_t *d, unsigned id);
/* devices.c device_frontfacing: a control without "usable from both sides" is used from its front only (the aiming vector must not point along the front marker's forward). */
int device_control_frontfacing(const device_control_t *c, const float aim[3]);
/* players.c player_examine_nearby_device for every bound control: the player's bounding sphere (body_centre, body_radius) overlaps the control's, the aiming
 * segment (camera, aim, unit length) meets the control's bounding sphere, it is front facing and its position can change. Returns the nearest control index or -1. */
int device_control_examine(const devices_t *d, const device_controls_t *t, const float body_centre[3], float body_radius, const float camera[3], const float aim[3]);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* #569 MULTIPLAYER: box (a plain devices_add box) at a new place and rotation, its world bounds again; the aim segment camera .. camera + aim against a sphere
 * (fast_vector_intersects_sphere, as device_control_examine tests a control). */
void devices_box_place(devices_t *d, unsigned box, const float pos[3], const float rotation[9]);
int devices_aim_meets_sphere(const float camera[3], const float aim[3], const float centre[3], float radius);
#endif
/* device_controls.c control_toggle on the control's position group (toggle / on / off / call value), device_group_set_desired_value; returns 1 when the group changed
 * (OpenCE then plays the on or off effect: the control tags of the maps name none that the port plays, F3), 0 when it was denied. */
int device_control_toggle(devices_t *d, const device_control_t *c);
/* device_touched -> control_touched: the action key on a control whose tag triggers when touched. Returns 1 when its group changed. */
int device_control_touch(devices_t *d, const device_control_t *c);
#endif

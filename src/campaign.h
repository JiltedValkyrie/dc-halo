/* Compact a10 campaign adaptation. Disk data contains no pointers or raw HSC. */
#ifndef CAMPAIGN_H
#define CAMPAIGN_H
#include <stdint.h>

#define CAMPAIGN_VERSION 4u   /* 2: campaign_spawn_t.flags (dce-map-editor 'disabled' spawns); 3: header flags, 16 BSPs;
                               * 4: machine rows (type, groups, tag velocities, bounds), device group table */
#define CAMPAIGN_MAX_BSPS 16  /* b40 and c40 have 13 */
#define CAMPAIGN_FLAG_A10_STAGES 1u   /* a10's cryo / bridge stage gates hold BSP switches (an Alpha package has none) */
#define CAMPAIGN_MAX_TRACKS 32
#define CAMPAIGN_MAX_GLOBALS 128
#define CAMPAIGN_MAX_ENCOUNTERS 64
#define CAMPAIGN_MAX_OBJECTS 640   /* a10 needs 522, b40 491; level.c DEVICE_NAMES must equal this */
#define CAMPAIGN_MAX_GROUPS 32     /* scenario device groups (a50 has 26) */
#define CAMPAIGN_MAX_SPAWNS 512
#define CAMPAIGN_NONE 0xffffffffu
#define CAMPAIGN_GLOBAL_STAGE 127u

enum { CAMP_MOVIE, CAMP_SPAWN, CAMP_ERASE, CAMP_CHECKPOINT, CAMP_OBJECTIVE,
       CAMP_EQUIPMENT, CAMP_TELEPORT, CAMP_DOOR, CAMP_DIALOGUE, CAMP_WIN,
       CAMP_BSP, CAMP_TUTORIAL, CAMP_KILL, CAMP_MUSIC,
       CAMP_RUMBLE_SET, CAMP_RUMBLE_START, CAMP_RUMBLE_STOP };
enum { CAMP_PLAYING, CAMP_CINEMATIC, CAMP_FINISHED, CAMP_FAILED };
enum { CAMP_OP_END, CAMP_OP_WAIT, CAMP_OP_DELAY, CAMP_OP_SET, CAMP_OP_EVENT,
       CAMP_OP_BRANCH, CAMP_OP_JUMP };
enum { CAMP_P_CONST, CAMP_P_GLOBAL, CAMP_P_VOLUME, CAMP_P_BSP, CAMP_P_LIVING,
       CAMP_P_DEVICE, CAMP_P_DIFFICULTY, CAMP_P_NOT, CAMP_P_AND, CAMP_P_OR,
       CAMP_P_EQ, CAMP_P_NE, CAMP_P_LT, CAMP_P_LE, CAMP_P_GT, CAMP_P_GE,
       CAMP_P_ADD, CAMP_P_SUB, CAMP_P_MUL, CAMP_P_MAX, CAMP_P_STRENGTH, CAMP_P_SOUND_TIME,
       CAMP_P_RANDOM_RANGE };

typedef struct { char name[32]; float origin[3], basis[9], extent[3]; } campaign_volume_t;
typedef struct { uint32_t volume, source, destination; } campaign_switch_t;
/* pos is Halo ground-space, not the renderer's eye position. */
typedef struct { char name[32]; float pos[3], yaw, pitch; uint32_t bsp; } campaign_point_t;
/* flags bit 0 CAMPAIGN_SPAWN_DISABLED: the dce-map-editor profile left this spawn out of the Dreamcast build. It is never
 * activated by a CAMP_SPAWN event, so living/strength predicates count it as never placed (scripts waiting for the squad to
 * die proceed as if it were). OpenCE has no such switch; this is the user's departure (docs/DCE_MAP_EDITOR.md). */
#define CAMPAIGN_SPAWN_DISABLED 1u
typedef struct {
    uint32_t id, encounter, squad, platoon, model_tag, variant_tag, bsp, kind, faction;
    float pos[3], yaw;
    uint32_t waypoint_count;
    float waypoints[8][3];
    uint32_t flags;
} campaign_spawn_t;
/* One row per machine placement (door, platform or gear), 128 bytes. The first 12 fields are the v1-3 row (the editor unpacks
 * row[:12]). position/power are the initial values: the group's initial value when grouped, else the placement flags
 * (OpenCE devices.c device_add_scenario_information). Velocities are the tag's per-tick values (OpenCE names in comments). */
typedef struct {
    uint32_t object_name, model_tag, bsp, flags;
    float pos[3], yaw, radius, height, position, power;
    uint32_t type;          /* mach machine type: 0 door, 1 platform, 2 gear */
    uint32_t machine_flags; /* placement: bit0 does not operate automatically, bit1 one sided, bit2 never appears locked, bit3 opened by melee */
    uint32_t device_flags;  /* placement: bit0 initially open, bit1 initially off, bit2 can change only once, bit3 position reversed, bit4 not usable */
    uint32_t tag_flags;     /* devi: bit0 position loops, bit1 animation not interpolated */
    uint32_t power_group, position_group;   /* scenario group index or CAMPAIGN_NONE */
    float v_pow, a_pow;     /* inverse power transition / acceleration time */
    float v_pos, a_pos;     /* inverse position transition / acceleration time */
    float v_dep, a_dep;     /* inverse depowered position transition / acceleration time */
    float delay_ticks;
    uint32_t door_open_ticks;
    float bound_offset[3], bound_radius, activation_radius;
    uint32_t graph_tag;     /* antr tag index or CAMPAIGN_NONE */
} campaign_door_t;
/* Door flags: bit0 door collider (path has \doors\), bit1 not machine bit0 (operates automatically); placement flags in high words. */
typedef struct { char name[32]; float initial; uint32_t flags; } campaign_group_t;   /* flags bit0 can change only once */
/* CAMP_DOOR aux (campaign_event_t.aux): 0 device_set_position (group change), 1 device_set_power, 2 device_operates_automatically_set,
 * 3 device_set_position_immediate (group snap), 4 device_group_set (arg = group index), 5 device_group_set_immediate. */
enum { CAMP_DOOR_POSITION, CAMP_DOOR_POWER, CAMP_DOOR_AUTOMATIC, CAMP_DOOR_POSITION_IMMEDIATE, CAMP_DOOR_GROUP, CAMP_DOOR_GROUP_IMMEDIATE };
typedef struct { uint32_t start, count, gate; char name[32]; } campaign_track_t;
typedef struct { uint32_t op, a, b, c; float value; } campaign_instruction_t;
typedef struct { uint32_t op, arg; float value; } campaign_predicate_t;
typedef struct {
    uint32_t id, type, arg, aux;
    float value;
} campaign_event_t;

/* Value-only checkpoint; caller saves player/combat state alongside this. */
typedef struct {
    uint32_t pc[CAMPAIGN_MAX_TRACKS];
    float wait[CAMPAIGN_MAX_TRACKS], globals[CAMPAIGN_MAX_GLOBALS];
    float delay_target[CAMPAIGN_MAX_TRACKS]; /* sleep argument evaluated once on entry */
    float door_position[CAMPAIGN_MAX_OBJECTS], door_power[CAMPAIGN_MAX_OBJECTS];
    float spawn_body_vitality[CAMPAIGN_MAX_SPAWNS]; /* fraction of original body health */
    uint32_t spawn_active[CAMPAIGN_MAX_SPAWNS / 32], spawn_dead[CAMPAIGN_MAX_SPAWNS / 32];
    uint16_t spawn_original_count[CAMPAIGN_MAX_SPAWNS]; /* generations placed, including dead/erased */
    uint32_t sound_tags[32];
    float sound_remaining[32]; /* ticks, retained across checkpoint */
    uint32_t bsp, stage, difficulty, status, objective, generation, transition_latch, random_seed;
} campaign_snapshot_t;

typedef struct {
    void *storage;
    uint32_t volume_count, switch_count, point_count, spawn_count, door_count, group_count;
    uint32_t track_count, instruction_count, predicate_count, global_count;
    uint32_t package_id;
    uint32_t flags;               /* CAMPAIGN_FLAG_*, from the package header */
    campaign_volume_t *volumes;
    campaign_switch_t *switches;
    campaign_point_t *points;
    campaign_spawn_t *spawns;
    campaign_door_t *doors;
    campaign_group_t *groups;     /* group_count rows after the globals */
    campaign_track_t *tracks;
    campaign_instruction_t *instructions;
    campaign_predicate_t *predicates;
    float *initial_globals;
    campaign_snapshot_t state;
    campaign_event_t pending;
    uint32_t pending_track, pending_valid;
    uint32_t living[CAMPAIGN_MAX_ENCOUNTERS];
    float position[3];
    char error[128];
} campaign_t;

/* Zero-initialize campaign_t before first load; load replaces any existing package. */
int campaign_load(campaign_t *c, const char *path);
void campaign_free(campaign_t *c);
void campaign_start(campaign_t *c, unsigned difficulty); /* Halo easy=0, normal=1 */
void campaign_update(campaign_t *c, float dt, const float player_center[3]);
/* Pending event remains stable until ack. Failed handling leaves event pending. */
const campaign_event_t *campaign_event(const campaign_t *c);
int campaign_ack(campaign_t *c, uint32_t event_id);
int campaign_contains(const campaign_volume_t *v, const float p[3]);
int campaign_spawn_matches(const campaign_spawn_t *spawn, uint32_t ai_datum);
void campaign_set_dead(campaign_t *c, uint32_t spawn_id);
/* Publish resident actor body vitality after combat; dormant actors retain last value. */
void campaign_set_body_vitality(campaign_t *c, uint32_t spawn_id, float fraction);
int campaign_spawn_alive(const campaign_t *c, uint32_t spawn_id);
void campaign_save(const campaign_t *c, campaign_snapshot_t *out);
int campaign_restore(campaign_t *c, const campaign_snapshot_t *saved);
const campaign_point_t *campaign_start_point(const campaign_t *c, unsigned bsp);
const char *campaign_bsp_name(unsigned bsp);
const char *campaign_objective(const campaign_t *c);
/* Level select: where a new campaign may begin. Section 0 is the beginning; the others are the scenario's own developer teleports
 * (the cheat_* cutscene flags of a10) with the mission scripts of the earlier parts skipped. */
#define CAMPAIGN_SECTIONS 6
const char *campaign_section_name(unsigned section);
/* Call right after campaign_start(). Returns the teleport point of a section (NULL for section 0 or if the package lacks it). */
const campaign_point_t *campaign_begin_at(campaign_t *c, unsigned section);
#endif

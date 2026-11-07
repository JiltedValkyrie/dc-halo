/* Footsteps: the biped footstep events of OpenCE (units/bipeds.c biped_try_to_make_footsteps / biped_make_footstep, effects/
 * material_effects.c material_effect_new_from_point) on the Dreamcast. A foot event probes the floor under the foot, reads the
 * surface material, looks the sound up in the foot tag's table for (event, material) and plays it at the hit point.
 * Data: sfx/footsteps.bin (tools/assets/export_footsteps.py), the "footsteps" sound block of the sfx index, DCCB v4 plane
 * materials (collision.h) and the DCN2 foot frames of the actor graphs (anim.h anim_foot_frames).
 * docs/archive/audio/AUDIO.md, "Footsteps": the OpenCE trace, every departure.
 *
 * Time. Everything runs on OpenCE's 30 Hz clock: the player has a hidden foot clock (the first-person port has no third person
 * biped to animate), actors use the gameplay tick the same way sync_actor_models picks their clip frame. A render frame that spans
 * several ticks replays them, so a step is never skipped (at most FOOT_MAX_TICKS per call). */
#ifndef HALO_FOOTSTEP_H
#define HALO_FOOTSTEP_H

#include <stdint.h>

enum { FOOT_WALK, FOOT_RUN, FOOT_SLIDE, FOOT_SHUFFLE, FOOT_JUMP, FOOT_LAND, FOOT_EVENTS };   /* bipeds.c _material_effect_biped_* */
#define FOOT_MATERIALS 32            /* OpenCE global material types */
#define FOOT_NO_SND 0xFFFFu
#define FOOT_BLOCK "footsteps"       /* the sound block of the sfx index; a split map also has "footsteps_2" .. "footsteps_<FOOT_BLOCK_SPLITS>", each for its own BSPs */
#define FOOT_BLOCK_SPLITS 16
#define FOOT_VEHICLE_BLOCK "vehfoot" /* the vehicle foot's water sound (the BSPs whose floors have water) */
#define FOOT_VEHICLE_DIRT_BLOCK "vehdirt" /* dirt_skid, the dirt and sand rows (the BSPs whose floors have dirt or sand) */
#define FOOT_MATERIAL_WATER 28
#define FOOT_MATERIAL_DIRT 0
#define FOOT_MATERIAL_SAND 1
#define FOOT_ACTOR_SLOTS 32          /* >= GP_MAX_ACTORS */
#define FOOT_MAX_TICKS 4             /* 30 Hz ticks replayed per call */

/* material_effects.c material_effect_visible: no footstep farther than sqrt(100) = 10 world units from the camera (a hard cull, before the probe) */
#define FOOT_CULL_DISTANCE 10.0f
/* material_effect_new_from_point: the probe runs from the foot + 0.15 up to 0.3 below that */
#define FOOT_PROBE_UP 0.15f
#define FOOT_PROBE_LENGTH 0.3f
/* sound_classes[18] unit_footsteps: 4 per sound definition, preemption 200 ms, minimum distance 0.9, maximum 10 */
#define FOOT_MAX_PER_TAG 4
#define FOOT_PREEMPT_MS 200
#define FOOT_MIN_DISTANCE 0.9f
/* Dreamcast: footstep clips alive at once, so weapon and dialogue channels are never starved (the AICA hands out ~27 one-shot slots) */
#define FOOT_MAX_LIVE 6
/* Vehicle foot (units/vehicles.c create_slipping_effects -> material_effect_new :131 unattached_impulse_sound_new): the slip effects' events 9 and
 * 10 are rows 0 and 1 of the vehicle foot's table. The `slow particle impacts` class (sound_classes.c row 15) allows 4 per definition and 1 per
 * object with a 1000 ms preemption time; a mass point slips every tick, so OpenCE keeps a few live clips at all times. Dreamcast: 3 clips at once
 * (the lead's cap), the oldest is replaced only when it is 1000 ms old, else the new clip is dropped. */
#define FOOT_VEHICLE_FIRST_EVENT 9
#define FOOT_VEHICLE_MAX_LIVE 3
#define FOOT_VEHICLE_PREEMPT_MS 1000

typedef struct {
    uint32_t events;      /* foot events raised (each foot of a pair counts) */
    uint32_t culled;      /* farther than FOOT_CULL_DISTANCE from the camera */
    uint32_t no_floor;    /* the probe hit nothing */
    uint32_t silent;      /* a hit with no material, or no sound for (event, material): OpenCE plays nothing either */
    uint32_t played;      /* sfx_play started a clip */
    uint32_t dropped;     /* over the per-tag limit inside the preemption time, over FOOT_MAX_LIVE, or no AICA channel */
    uint32_t preempted;   /* the oldest clip of a tag was cut for a new one (4 live, the oldest older than 200 ms) */
    uint32_t vehicle_events;   /* tyre slip events offered to footstep_vehicle */
    uint32_t vehicle_culled;   /* beyond the sound's maximum distance */
    uint32_t vehicle_silent;   /* no sound for (event, material), or a gain of 0 after the scale and the distance */
    uint32_t vehicle_played;   /* sfx_play started a clip */
    uint32_t vehicle_dropped;  /* FOOT_VEHICLE_MAX_LIVE clips alive and the oldest under 1000 ms, or no AICA channel */
} footstep_stats_t;

typedef struct {
    float feet[3];        /* the floor under the player's feet (not the sphere centre) */
    float throttle[2];    /* forward, left in -1..1: OpenCE unit throttle i, j (the stick before speed) */
    uint8_t grounded;     /* standing on a floor (not jumping or falling) */
    uint8_t crouched;     /* the crouch seat: the walk event, else the stand seat's run event (bipeds.c:2055) */
    uint8_t armed;        /* holds a weapon: the armed move clips, else the unarmed ones */
    uint8_t dead;         /* no steps */
} footstep_player_t;

int footstep_load(const char *path);     /* footsteps.bin; 0 ok, -1 missing or bad (the feet stay silent) */
void footstep_free(void);                /* call before sfx_shutdown: the clips it started are gone then */
int footstep_loaded(void);
int footstep_vehicle_ready(void);        /* the vehicle foot table is loaded and its "vehfoot" block is resident in this area */
/* After sfx_enter_area: ONE sequential read of the "footsteps" block, pinned until the next sfx_enter_area. Returns the number of
 * resident clips, 0 when the map has no such block for this area, -1 when it does not fit the sound budget. */
int footstep_preload(void);
/* FIREFIGHT only (Halo: DCE DEPARTURE): the sounds of the floor materials in material_mask (bit m = material m), `permutations` of each, instead of the whole block; the vehicle blocks as
 * footstep_preload. Returns the number of sounds made resident. */
int footstep_preload_surfaces(uint32_t material_mask, uint32_t permutations);
void footstep_reset(void);               /* clocks, live clips and counters; keeps the loaded tables */

/* Once per rendered frame: the clock of the live-clip ring and the listener (camera position, forward and right axes). */
void footstep_frame(float dt, const float eye[3], const float forward[3], const float right[3]);

/* The player. footstep_player_update replays the 30 Hz ticks that dt covers with the last input: foot clock, steps, the stop shuffle
 * and a pending landing. jump / land are called by the physics where they happen: jump events are immediate (bipeds.c biped_jump
 * :1933), a landing sounds 2 ticks later (biped_update_landing :2189) and only when the impact speed (world units per second,
 * downwards positive) reaches the biped's minimum soft landing velocity. */
void footstep_player_update(float dt, const footstep_player_t *in);
void footstep_player_jump(const float feet[3]);
void footstep_player_land(float speed, const float feet[3]);
int footstep_player_landing(int *ticks_left);   /* the landing state the footsteps track: 0 none, 1 soft, 2 hard (FIREFIGHT's third person body plays land-soft / land-hard); *ticks_left: recovery ticks left */

/* Actors. foot_for_model: the foot table of an actor's model tag, -1 silent (captain, cortana, monitor ...). actor_step is called
 * once per render frame for a living actor in the move state with its move clip's frame count and foot frames (anim_foot_frames),
 * and the gameplay tick: every tick since the previous call is replayed with frame = tick % frames, the frame sync_actor_models
 * draws. actor_stop when the slot is not moving, dead or empty. The port keeps actors in the stand seat: event run. */
int footstep_foot_for_model(uint32_t model_tag);
void footstep_actor_step(int slot, uint32_t id, int foot, const float feet[3], unsigned frames, unsigned left, unsigned right, uint32_t tick);
void footstep_actor_stop(int slot);
/* A scene's recorded biped (cinematic.h cinematic_path_sample, level.c cinematic_footsteps): the foot frame of its baked move clip was reached on
 * this tick, so one step now at feet: the run event (the stand seat), the same cull, probe, effect and sound as an actor's. */
void footstep_scene_step(int foot, const float feet[3]);

/* A vehicle's slipping wheel (vehicles.c create_slipping_effects; the same event as matfx_vehicle): event 9 / 10, the floor material, the effect scale
 * 0..1 (speed), where. The sound plays with its own gain at that scale (sound_scale_value of the snd! tag's zero / one gain modifiers) and the
 * tag's minimum / maximum distance; nothing beyond the maximum. Not tied to VIDEO PARTICLES (a sound, not a particle). */
void footstep_vehicle(int event, unsigned material, float scale, const float pos[3]);

const footstep_stats_t *footstep_stats(void);

#endif

/* The dead-body pool of M4: a fixed ring of cosmetic corpses that outlive the 32 gameplay actor slots. Standalone and asset-free: it
 * knows no model, graph or clip data, only model TAGS, clip indices and frame counts the level hands in. Every struct is pointer-free
 * so the pool could be checkpointed later; it is NOT checkpointed now (level.c clears it on restore and on BSP unload).
 *
 * OpenCE basis (CONFIRMED, paths relative to OpenCE/source):
 *  - objects/objects.c:objects_garbage_collection 4104-4252: a dead unit stays a persistent object; garbage is collected only under
 *    pressure (free memory / object count / active garbage count), from the END of the garbage list (oldest first), and never while
 *    object_visible_to_any_player() is true (4208-4213). Nothing is collected on a timer.
 *  - units/units.c:unit_update_animation case _unit_state_dying 10351-10391: the clip plays once, then ignore_translation is set and
 *    the last frame is held forever (--frame_index replays it each tick).
 *  - units/bipeds.c:biped_update_moving 3635-3715: while ignore_translation is clear, the clip's frame_info[frame_index] (dx, dy, dyaw)
 *    moves and turns the body each tick, in the body's own forward/left frame.
 *  - units/units.c:unit_place 4731-4799 (a scenario biped with the dead flag, scenario_unit_dead_bit): unit_ping_animation(killed) starts
 *    the soft kill row for damage direction BACK (angle 0), part 0 (gut), no hard ping (current_body_damage 0), the weapons and the
 *    equipment are deleted, the clip frame is set to MAX(0, frame_count - 4) at once (no clip plays, no root motion), the object gets
 *    _object_cannot_be_garbage_bit and _unit_placed_here_dead_bit: such a body is never collected. corpse_spawn_t.placed is that body.
 * DC departures (concrete reason: no object memory pool, 16 MB RAM): 20 slots instead of the object pool, and when every slot is
 * recently rendered the OLDEST non-player one is evicted anyway, where OpenCE would simply decline to collect. A placed body is the last
 * to be evicted (only when every other slot is a placed body too), as the closest stand-in for cannot_be_garbage. */
#ifndef CORPSE_H
#define CORPSE_H

#include <stdint.h>

#define CORPSE_MAX 20   /* 19 actor bodies + the player's: four spare slots so a burst of kills fades the oldest instead of taking its slot at once (her ruling 2026-10-30) */
#define CORPSE_PLAYER_SLOT (CORPSE_MAX - 1)     /* reserved: only a player corpse lives here, only a player corpse replaces it */
#define CORPSE_ACTOR_SLOTS (CORPSE_MAX - 1)     /* slots 0..CORPSE_ACTOR_SLOTS-1 are for actor corpses */
#ifndef CORPSE_SEEN_FRAMES
#define CORPSE_SEEN_FRAMES 8                    /* "rendered recently": drawn within the last N frames (object_visible_to_any_player) */
#endif
#define CORPSE_NO_ACTOR 0xFFFFFFFFu             /* actor_id of a corpse with no source actor (the player's) */

/* What the level fills in when something dies. The module owns everything else. */
typedef struct {
    uint32_t model_tag;     /* the biped's model TAG (not a models[] index: those are rebuilt per BSP) */
    uint32_t actor_id;      /* persistent id of the source actor, CORPSE_NO_ACTOR if none */
    float pos[3];           /* feet at death */
    float yaw;
    uint32_t start_tick;    /* gameplay tick the death clip started */
    int16_t clip;           /* DCN2 clip index of the death clip, <0: none (the body is posed at frame 0 and never moves) */
    uint16_t clip_frames;   /* frame count of that clip, 30 frames per second, one per tick */
    uint8_t is_player;      /* the player's Chief body: goes to the reserved slot */
    uint8_t placed;         /* a scenario "placed dead" biped (unit_place): it holds frame MAX(0, clip_frames - 4) from the start, never moves, is evicted last */
} corpse_spawn_t;

typedef struct {
    uint32_t model_tag, actor_id, start_tick;
    uint32_t visible_stamp; /* render frame number of the last corpse_mark_visible */
    uint32_t seq;           /* insertion order: the age used for "oldest" */
    float pos[3];
    float yaw;
    int16_t clip;
    uint16_t clip_frames;
    uint16_t next_frame;    /* root-motion frames already consumed: frame_info[0..next_frame-1] has been applied */
    uint8_t used, done, is_player, seen;    /* done: the clip is over, the body holds its last frame and no longer moves */
    uint8_t placed, variant1;               /* placed: see corpse_spawn_t (always done); variant1: the actor's weapons.bin variant + 1 (its change
                                             * colours, level.c cc_colour_prepare), 0 none (set by the caller after corpse_add) */
    uint32_t evict_tick;                    /* evicting: the gameplay tick its early fade started (corpse_pressure) */
    uint8_t evicting, pad[3];               /* evicting: the pool is nearly full and this body fades out now instead of being popped when a kill needs its slot */
} corpse_t;

typedef struct {
    corpse_t c[CORPSE_MAX];
    uint32_t next_seq;
} corpse_pool_t;

/* The frame_info of one clip frame (animation_get_frame_info): out = {dx, dy, dyaw}, dx forward and dy left in the body's own frame,
 * world units and radians for THIS tick (the caller applies movement_scale, bipeds.c:3709). Return 0 for "this clip has no motion". */
typedef int (*corpse_motion_fn)(void *user, uint32_t model_tag, int clip, int frame, float out[3]);

void corpse_init(corpse_pool_t *p);
void corpse_clear(corpse_pool_t *p);

/* Adds a body and returns its slot, or -1 for bad input (NULL, non-finite position). `frame` is the current render frame number.
 * Policy: the same actor_id already resident is replaced in place; a player body always takes CORPSE_PLAYER_SLOT (replacing an older
 * player body); an actor body takes the lowest free actor slot, else the oldest body not rendered in the last CORPSE_SEEN_FRAMES
 * frames, else (DC departure) the oldest actor body. A body that is already fading out (evicting, corpse_pressure) is taken before all of those. The player body is never evicted by an actor body.
 * A new body counts as rendered on `frame` (it is drawn on the next one). */
int corpse_add(corpse_pool_t *p, const corpse_spawn_t *s, uint32_t frame);

/* A scenario "placed dead" body (MAP_STARTS P5a, c10's 25 of swamp A): it only ever takes a FREE actor slot and always leaves CORPSE_ACTOR_RESERVE free for the corpses of kills, so it can
 * never evict anything (a placed body that does not fit is not drawn: a Dreamcast limit, OpenCE's object pool has no such cap). The same actor_id already resident is left as it is.
 * Returns the slot, or -1 (no room, bad input). */
#define CORPSE_ACTOR_RESERVE 6
int corpse_add_placed(corpse_pool_t *p, const corpse_spawn_t *s, uint32_t frame);
/* One try per body per load: *attempted is set on the first call and a later call only reports the slot the body still holds (-1 if a kill took it): a sync that runs on every script object
 * event (c10's bsp_biped_recycler makes about 224 in one tick) never re-adds a body the previous sync dropped or an actor corpse evicted. The caller clears *attempted when the pool is emptied
 * (a BSP load, a checkpoint restore) or when the body is destroyed. */
int corpse_placed_try(corpse_pool_t *p, uint8_t *attempted, const corpse_spawn_t *s, uint32_t frame);

/* Stamps a body as rendered on `frame` (call from the draw loop for every corpse that passed the cull). Bad slots are ignored. */
void corpse_mark_visible(corpse_pool_t *p, int slot, uint32_t frame);

/* Slot of the live body of this actor, -1 if none (CORPSE_NO_ACTOR never matches). The player body is not found this way. */
int corpse_find_by_actor(const corpse_pool_t *p, uint32_t actor_id);
int corpse_find_player(const corpse_pool_t *p);
const corpse_t *corpse_get(const corpse_pool_t *p, int slot);   /* NULL for a bad or empty slot */

/* Clip time in frames at `tick`: (tick - start_tick), clamped to [0, clip_frames-1] so the last frame is held (units.c:10351-10391).
 * 0 for a body without a clip. A placed body (units.c:4782 death_frame_index) is at MAX(0, clip_frames - 4) at any tick. HYPOTHESIS: OpenCE may hold frame_count-2 because of the decrement; open question, one frame. */
float corpse_pose_time(const corpse_t *c, uint32_t tick);

/* Advances root motion to `tick`: for each body whose clip is not over, consumes the frame_info frames up to corpse_pose_time(tick) in
 * order (frame 0 included, each exactly once), turning by dyaw and then moving by (dx, dy) rotated by the new yaw. After the last
 * frame the body is `done` and never moves again (ignore_translation). `fn` may be NULL. Returns how many bodies moved or turned. */
int corpse_step(corpse_pool_t *p, uint32_t tick, corpse_motion_fn fn, void *user);

/* Drops every body of this model tag (the BSP that owned the model is going away). Returns how many. The player body goes too. */
int corpse_remove_model(corpse_pool_t *p, uint32_t model_tag);
void corpse_remove(corpse_pool_t *p, int slot);
/* hs garbage_collect_now (objects.c object_globals->force_garbage_collection): every body that is not placed dead (_object_cannot_be_garbage_bit), not the player's and not rendered within the
 * last CORPSE_SEEN_FRAMES frames goes at once. -> how many. */
int corpse_collect(corpse_pool_t *p, uint32_t frame);

/* Eviction fade (the user's ruling 2026-10-29: a body pushed out of a full pool fades, it does not pop). A kill needs a slot at once, so the fade must
 * start BEFORE the pool is full: when fewer than `free_min` actor slots are free, the oldest actor bodies that are not fading yet and not exempt (a placed
 * body, the player's, or whatever `exempt` says, level.c: hero models) get evicting = 1 and evict_tick = tick, until `cap` bodies are fading (counting the
 * evicting ones and those inside their normal fade window [start_tick + clip_frames + hold, + fade_ticks)). corpse_add then takes an evicting body's slot
 * first (the oldest), the level draws it at the alpha it has reached and removes it at 0. Returns how many bodies it started. NULL exempt: none exempt. */
typedef int (*corpse_exempt_fn)(void *user, const corpse_t *c);
int corpse_pressure(corpse_pool_t *p, uint32_t tick, unsigned free_min, unsigned cap, uint32_t hold, uint32_t fade_ticks, corpse_exempt_fn exempt, void *user);

/* Opacity 0..1 of a body at `tick` (level.c draws it at this alpha, removes it at 0). The normal fade: nothing until start_tick + clip_frames + hold,
 * then linear over fade_ticks. The eviction fade (c->evicting): linear over evict_ticks from evict_tick. The lower of the two wins. A tick before either
 * start gives 1.0 (no wrap). Does not know hero or placed bodies: the caller decides those first (level.c corpse_never_fades). */
float corpse_fade_factor(const corpse_t *c, uint32_t tick, uint32_t hold, uint32_t fade_ticks, uint32_t evict_ticks);

int corpse_count(const corpse_pool_t *p);           /* resident bodies */
int corpse_count_actors(const corpse_pool_t *p);    /* resident actor bodies (not the player's) */

#endif

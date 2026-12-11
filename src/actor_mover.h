/* The gameplay actors AND the player on OpenCE's own biped mover (src/bipmove.c): the glue between level.c / gameplay.c and collision_move_pill. The player is amove_player_step
 * below (K2: bipeds.c biped_get_physics_pill :664 gives the player a pill, :3775-3864 is the player branch of biped_update_moving; the port's own velocity model is kept).
 *
 *   OpenCE (<OpenCE checkout>/source)
 *     units/bipeds.c   biped_new :4174 (ground_plane = depths_of_hell, biped_find_nearby_support_surface :4183 for climbs_anything only), biped_get_physics_pill :664
 *                      (an AI biped is ONE sphere: height 0, width = collision radius; only a player has the pill height), biped_update_moving :3534-3800
 *                      (an AI biped that is neither slipping nor airborne takes its animation's dx, dy as the velocity: acceleration_maximum = REAL_MAX :3772;
 *                      otherwise the default 0.0053333333 and airborne_acceleration_maximum 0), biped_update_physics :2371 (ground branch, gravity, support rule)
 *     ai/actors.c      actors_update :4200-4243 (every actor, every tick)
 *
 * What it does: one `bipmove_bsp_t` per loaded BSP (the .dcm next to the .dcc, the .dcc's nodes and planes shared with collision.c), one `bipmove_actor_t`
 * (ground plane, velocity, support surface, airborne / slipping) per gameplay actor slot and per corpse slot, and the biped row of the actor's unit tag.
 * The caller's per tick step (a world xy delta) becomes biped_update_moving's movement_desired in the facing frame; the mover aligns it with the ground
 * plane, presses into the floor, falls under gravity where there is none, climbs lips with the edge cylinders (no step code) and reports the new origin.
 *
 * The decision is made ONCE per BSP: amove_load() succeeds (the mover is on) or it fails and says why in one printf line (the old coll_slide_height path keeps
 * working, level.c actor_move and move_body; since K2 that path has no step-up). `AMOVE_DEFAULT_ON` is the compile time default of the runtime switch amove_set_enabled().
 *
 * State per body: valid only while the body is where the mover left it. A body that appears (id changed), or that someone else moved (teleport, checkpoint
 * restore, vehicle exit: the position is not the one the mover wrote), starts with biped_new's state: that is the "reset" the VERBOSE MOVE row counts.
 */
#ifndef ACTOR_MOVER_H
#define ACTOR_MOVER_H
#include <stddef.h>
#include <stdint.h>
#include "gameplay.h"
#include "bipmove.h"

#ifndef AMOVE_DEFAULT_ON
#define AMOVE_DEFAULT_ON 1      /* compile time default of the runtime switch; 0 builds with the old mover as the default (amove_set_enabled(1) turns the new one on) */
#endif
#define AMOVE_CORPSES 20        /* level.c CORPSE_MAX: the corpse slots follow the actor slots */
#define AMOVE_BODIES (GP_MAX_ACTORS + AMOVE_CORPSES)
#define AMOVE_PLAYER_BODY AMOVE_BODIES   /* the state slot after the corpses: the player (amove_player_step) */
#define AMOVE_SLOTS (AMOVE_BODIES + 1)
#define AMOVE_WALL_BUDGET 0.04f     /* wu: an airborne step may rise this far above the lowest point of its airborne stretch before the wall redo strips its push (a prop edge, a curb: a crease's slow slide is not a climb) */
#define AMOVE_WALL_REDOS 2          /* redos of one airborne player step against the steep faces it hit (a face, then a second one in a crease) */
#define AMOVE_PLAYER_GRAVITY 3.2087f   /* wu/s^2: OpenCE's global_gravity (physics.c:287, 0.0035651792 wu/tick^2 = 3.2087 wu/s^2); the player's own model used 3.2 until 2026-10-30 */
#define AMOVE_WALKER_RADIUS 0.1f   /* wu: a GP-kind fallback row (an actor with no variant row) is the first row of the kind at least this wide; a point-sized pilot or hologram is no body to walk */
#define AMOVE_PROBE_STEP 0.2f   /* wu: the stateless probe walks a long delta in steps of this size (one pill radius) */
#define AMOVE_PROBE_MAX_STEPS 24   /* a probe is at most this many mover steps: a longer delta widens the chunk (CPU: the steering probes have no length limit) */
#define AMOVE_PROBE_SLACK 0.97f   /* an unblocked probe that covered this share of its walk covered all of it (the slope model is exact to a few percent on a curved floor) */
#define AMOVE_PROBE_SIDE 0.2f   /* wu: a probe that ends further than this off its line was deflected (a jamb, a prop): it did not reach (a lip climb nudges a body ~0.1 wu sideways: b30a seed walk) */
#define AMOVE_PROBE_DROP 0.4f   /* wu: a probe that loses more height than this while airborne is blocked (the old mover's coll_ground snap; OpenCE's AI nav keeps units off ledges) */
#define AMOVE_PROBE_FALL_TICKS 24   /* gravity ticks one probe may spend sliding off a steep first hit of the landing query */
/* #122 DEPARTURE (timing only): the mover calls one probe may spend, the steps, the landing queries and the gravity ticks together. A probe that has not finished by then is blocked
 * where it got (a walk that needs more is a maze of lips anyway). Count based, so the same on every machine. Before: 2 x 24 + 24 = 72 calls, and a50_exterior's start spent ~38 ms on one. */
#define AMOVE_PROBE_WORK_CAP 32
#define AMOVE_PROBE_MAX_WORK AMOVE_PROBE_WORK_CAP   /* mover calls of one probe at most */
/* Heap that must stay free after the .dcm, the BSP struct and the scratch (the scratch only when the mover is its first holder: on a10 a30 a50 b30 objcoll_load_features already holds it, and then
 * amove_load does not count it): what level.c allocates AFTER load_assets (amove_load used to run last in it; since 03_mover_wedge it runs right after coll_load with no heap probe, so the mover is never declined for RAM and these are only counted when a probe is set). The scratch is NOT part of this reserve either way; it was a double count in `need` before. Computed from the sources and the built
 * data (docs/PERF_NOTES.md "K2-C3"; the VERBOSE PEAK RAM of the first boot confirms it), worst map of the ten, x86-64 sizes (the SH4's are not larger):
 *   persistent: sfx_init (index blob + slot_t + tagstate_t, sfx.c), dialogue_index.bin, ambient.bin + its row tables (4 KB allowed), footsteps, aivox, vehsfx, the aim / HUD tag reads
 *               (not sized: 64 KB allowed). Worst of the ten maps a10: 85,188 + 40,494 + 4,096 + 65,536 = 195,314 B  ->  256 KB (tests/test_actor_mover.py HeapReserveTests recomputes it)
 *   transient:  the largest of (a) one sound read: sfx_preload_block reads a block in runs of at most SFX_BLOCK_READ_MAX 128 KB (130,912 B, b40 footsteps; the whole span,
 *                   up to 401,088 B on c10, was one buffer until 2026-10-24) or one clip 59,584 B (ensure_loaded), freed after the AICA upload, and
 *               (b) save_build (level.c): save_t 62,436 + the larger of its gameplay_t copy (41,960 + the copy's record pool and the sort keys, 40 B a row: 48,640 at
 *                   GP_MAX_PERSISTENT 1280; freed before the next) and save_reference_devices' devices_t 191,256 = 253,692 B (the sizes of the disc 2 spawn tables)  ->  320 KB
 * The effects pool, the vehicles and the cinematic state are static (no heap). The 1 MiB first used was an estimate with no derivation; it declined the mover on maps whose game
 * already peaked at 14.7-14.9 of 16 MB. Not modelled: fragmentation (the .dcm needs one contiguous block, a NULL from the allocator declines it too). */
#define AMOVE_RAM_PERSISTENT (256u << 10)
#define AMOVE_RAM_TRANSIENT (320u << 10)
#define AMOVE_RAM_RESERVE (AMOVE_RAM_PERSISTENT + AMOVE_RAM_TRANSIENT)
#define AMOVE_MAX_FALL_VELOCITY 0.343003f   /* wu/tick: matg falling damage "maximum falling velocity" (runtime_maximum_falling_velocity, bipeds.c:841), the same in all 10 maps' tags.pak */

/* Who is moving: the identity decides when the state resets, the variant (actv tag) and the GP kind pick the biped row. */
typedef struct {
    uint32_t id;                /* gameplay actor id / corpse actor id: a different one on the same slot resets the state */
    uint32_t variant_tag;       /* actv tag index (GP_INVALID_ID: unknown); its `unit` is the bipd whose row is used */
    uint8_t kind;               /* GP_* kind, the fallback row when the variant has none */
    uint8_t dead;               /* a corpse: BIPMOVE_IN_DEAD (no walkable surfaces) */
    float yaw;                  /* the facing: the delta is rotated into it (movement_desired is forward / sideways) */
#if DCE_MULTIPLAYER
    float pitch;                /* #227 CLIMB: a bot's look up / down on a ladder (0: level, as every actor) */
#endif
} amove_body_t;

typedef struct {
    uint32_t moves, probes, probe_steps, resets, settles, fallback_rows;   /* since the last amove_frame_read_reset; moves counts the player's steps too */
    uint32_t player_steps;                                                  /* the player's share of moves */
    uint32_t wall_redos;                                                    /* airborne player steps redone with the part of the desired step that pushed into a steep face removed (amove_player_step) */
    uint32_t us;                                                           /* microseconds in the mover (amove_add_us, level.c measures them) */
    uint32_t probe_capped;   /* #122: probes AMOVE_PROBE_WORK_CAP stopped */
    uint32_t probe_compared, probe_diverged, probe_stair_legs, probe_stair_diverged;   /* AMOVE_PROBE_COMPARE: probes run both ways, those whose outcome differed, the stair / ramp legs of them */
} amove_frame_t;

void amove_set_enabled(int on);       /* the runtime switch (default AMOVE_DEFAULT_ON); takes effect at the next amove_load */
int amove_enabled(void);
/* Load the .dcm of the BSP whose .dcc coll_load has just loaded (the nodes and planes are shared with collision.c). Returns 0 and turns the mover on, else
 * leaves it off, frees what it allocated and prints one line saying why (disabled by the switch is silent). */
int amove_load(const char *dcm_path);   /* 0 on, AMOVE_LOAD_NO_RAM when the RAM gate or an allocation failed, else -1 */
#define AMOVE_LOAD_NO_RAM (-2)   /* the one failure that freed RAM can fix (level.c load_mover hands the player body's hole back for it): disabled, no collision BSP, cannot open, a stale .dcm are -1 */
void amove_unload(void);              /* before coll_free (the nodes it borrows) */
const bipmove_bsp_t *amove_world_bsp(void);   /* the loaded structure BSP (the Mover page's decode timing); NULL when the mover is off */
int amove_on(void);                   /* the per BSP decision: 1 = OpenCE mover */
const char *amove_mode(void);         /* "bip" or "old" for the VERBOSE row */
size_t amove_memory(void);            /* bytes held right now: the .dcm, the BSP struct (decode caches) and the shared scratch when the mover is its only holder */

/* One walking step of a body that keeps state. pos = the feet (actor origin). delta = the world xy step of this tick (z ignored). `now` is a tick stamp (the
 * settle pass skips the bodies that moved this tick). Returns 1 when the step was blocked by a wall (a hit whose normal is below the kind's walkable limit). */
int amove_step(unsigned body, const amove_body_t *who, uint32_t now, float pos[3], const float delta[3]);
/* Stateless: where would a body of this kind get walking `delta` from `pos`: steps of AMOVE_PROBE_STEP (at most AMOVE_PROBE_MAX_STEPS) on a copy of biped_new's state
 * (a climbs_anything row finds its floor first, bipeds.c:4173; a start inside solid is lifted like a spawn), stops at the first step that makes under half of what the
 * mover would make on that ground (the slope and the row's uphill / downhill speed scale are taken into account), and at the first airborne step that does not land within
 * AMOVE_PROBE_DROP of the last ground. pos is updated (it stays at the last ground when a drop stopped it); nothing else is touched. Returns blocked.
 * *reach (optional) = the fraction of delta covered along the walk, 0..1, in the units of the walk (progress on a slope counts the slope's own speed). A NaN / infinite delta is blocked, reach 0, pos unchanged. */
int amove_probe(const amove_body_t *who, float pos[3], const float delta[3]);
int amove_probe_reach(const amove_body_t *who, float pos[3], const float delta[3], float *reach);
/* #122: the same probe (the mover walk, amove_probe_reach's OLD mode) as a job that stops after `budget` mover calls and goes on at the next run: the same calls in the same order,
 * the same answer. AMOVE_PROBE_JOBS at once; a start with none free returns -1. take = the answer of a done job (where it got to, *reach, 1 blocked) and frees it; drop frees it unanswered.
 * Every job is dropped at amove_load / amove_unload (a job holds the map's rows). */
#define AMOVE_PROBE_JOBS 4
int amove_probe_job_start(const amove_body_t *who, const float pos[3], const float delta[3]);
int amove_probe_job_run(int job, int budget);   /* the mover calls it made */
int amove_probe_job_done(int job);
int amove_probe_job_take(int job, float pos[3], float *reach);
void amove_probe_job_drop(int job);

/* I2 (docs/archive/reference/COLLISION_PLAN.md phase 2, a DEPARTURE for the AI only: the player never probes): the steering probe as 2-3 swept traces instead of up to
 * AMOVE_PROBE_MAX_WORK mover calls. The sweep lives in its own file (junior's) and plugs in here; the same contract as amove_probe_reach: walk `delta` (xy) from `pos` with
 * the kind's pill, write where it got to `out_pos`, *reach = the share of the walk covered (1 = all of it), return 1 when blocked (a wall, a step it cannot climb, a drop past
 * AMOVE_PROBE_DROP). Modes: OLD (the mover walk, the default), SWEEP (the sweep only), COMPARE (both: the mover's answer is used, the sweep's is compared; frame counters
 * probe_compared / probe_diverged and the stair / ramp legs, the gate for SWEEP: divergence <= 2 % on a50 x4 + a30_a, 0 % on stair legs). No sweep plugged in = OLD. */
typedef int (*amove_sweep_probe_fn)(const bipmove_kind_t *kind, const float pos[3], const float delta[3], float out_pos[3], float *reach);
#define AMOVE_PROBE_OLD 0
#define AMOVE_PROBE_SWEEP 1
#define AMOVE_PROBE_COMPARE 2
#define AMOVE_PROBE_DIVERGE_REACH 0.1f   /* COMPARE: a reach that differs by more than this share of the walk is a divergence (as is a different blocked flag) */
#define AMOVE_PROBE_STAIR_RISE 0.1f      /* wu: a mover walk that ends this much above or below its start was a stair / ramp leg */
void amove_set_sweep_probe(amove_sweep_probe_fn fn);
void amove_set_probe_mode(int mode);   /* AMOVE_PROBE_*; an unknown value is OLD */
int amove_probe_mode(void);            /* the mode in force (OLD when no sweep is plugged in) */
/* F-AI-FAST-COLL (campaign + Firefight AI only, behind DEBUG > AI > AI FAST COLL; default 0 = exact; player and MP never use it):
 * enables ksma_bsp_descend_single (FIPR), per-actor subtree entry cache, probe prefix, depth==0 leaf skip, and the stair-safe hybrid BSP-ray probe. */
void amove_set_fast_ai(int on);
int amove_fast_ai(void);
int amove_hybrid_sweep_probe(const bipmove_kind_t *kind, const float pos[3], const float delta[3], float out_pos[3], float *reach);
/* Since the last amove_load: the COMPARE totals (the divergence report of a whole walk), cleared at every load. */
typedef struct { uint32_t compared, diverged, stair_legs, stair_diverged; } amove_probe_report_t;
void amove_probe_report(amove_probe_report_t *out);
/* The body fell faster than the tag's maximum falling velocity since the last call (bipeds.c:838-851 biped_falling_damage's maximum_distance_damage branch): returns 1 once
 * and clears it. The caller kills the actor (level.c actor_settle). Flying rows, rows immune to falling damage and corpses never set it. */
int amove_fell(unsigned body);
/* #530 multiplayer: the falling speed (wu/tick) past which amove_fell reports a body; a Halo 2 arena's is lower. The campaign keeps AMOVE_MAX_FALL_VELOCITY. */
void amove_set_fall_limit(float wu_per_tick);
/* Free heap bytes right now (level.c knows how to ask the KOS heap); amove_load declines when less than the .dcm + structures + the scratch (if not resident yet) + AMOVE_RAM_RESERVE are free. NULL: no check (host tests). */
void amove_set_heap_probe(size_t (*free_bytes)(void));
/* Gravity for the bodies that are airborne and did not move for some ticks (an actor that walked off a ledge and then stopped): one tick of the mover with no
 * walking for each tick since its last step. Returns how many ticks it stepped. slot_of fills pos (the live position, written back) and who, 0 for a slot not in use. */
typedef struct { float *pos; amove_body_t who; } amove_slot_t;
int amove_settle(uint32_t now, int (*slot_of)(void *user, unsigned body, amove_slot_t *out), void *user);

/* The biped row used for a variant / GP kind: 0 found by the variant's unit tag, 1 the first row of the GP kind (no variant, or its unit has no row), 2 none (a plain 0.2 wu
 * sphere), -1 the mover is off. */
int amove_row(uint32_t variant_tag, unsigned gp_kind, bipmove_kind_t *out);
/* The collision radius of the body's biped row (the sphere level.c clips against the door panels and the scenery). */
float amove_radius(const amove_body_t *who);
/* How far above the origin the centre of the biped's sphere is: the radius, or 0 for a pill centred row (the engineer, bipeds.c:665). The door clip sweeps its sphere from there. */
float amove_origin_lift(const amove_body_t *who);
/* The caller moved the body after amove_step (a door panel stopped it): record the position so the next step is not taken for a teleport. */
void amove_moved(unsigned body, const float pos[3]);
#define AMOVE_SETTLE_MAX 4      /* gravity ticks one settle call may run for one body */
void amove_reset(unsigned body);
void amove_reset_all(void);
int amove_airborne(unsigned body);    /* the body's state says it is in the air (tests, overlay) */
int amove_falling(unsigned body);     /* airborne and not a flying biped (level.c: the airborne unit state of an actor, bipeds.c:889) */
#if DCE_MULTIPLAYER
int amove_velocity(unsigned body, float out[3]);     /* #77 an AI body's velocity (wu/s); 0 for none or a human's body */
void amove_push(unsigned body, const float dv[3]);       /* #77 add dv (wu/s) to an AI body's velocity; upward lifts it off the floor */
#endif

/* ---- the player on the same mover (bipeds.c biped_update_moving :3775-3864 is the player branch OpenCE runs through the same biped_update_physics) ----
 * The caller (level.c, src/player_motion.h) decides the desired velocity from the matg tags since 2026-10-30 (run 2.25 / 2.0 / 2.0 wu/s, the sneak blend, acceleration 0.32 and airborne 0.035 a tick); it was (speed * dt along the facing and the strafe: 1.6 wu/s, crouch x0.55, instant, no
 * acceleration), the jump (an upward 2.1 wu/s from the biped tag; it was 1.4), the crouch blend and the gravity (AMOVE_PLAYER_GRAVITY). The mover turns that into a position: the pill (the row's radius,
 * the height from the crouch blend), the features of the level, the support rule and the airborne flag. `dt` is the frame's duration: one mover call stands for it (displacement
 * = velocity * dt, gravity g * dt^2), so the frame rate does not change the feel. */
typedef struct {
    float delta[2];      /* the world xy step of this frame (the desired velocity times dt) */
    float heading[2];    /* the unit facing (the camera yaw's xy) */
    float dt;            /* seconds this call stands for */
    float crouch;        /* 0 standing .. 1 crouched: the pill height (the row's standing / crouching heights) */
    float fall_speed;    /* wu/s DOWNWARD, the port's vertical speed (a jump is negative); only read while airborne */
    int airborne;        /* the body starts this step in the air: the last step said so, a jump (fall_speed carries it) or a level that just started */
    /* #50 OpenCE's own velocity (exact != 0;: the Chief feels exactly like the Xbox): the body keeps its translational velocity between ticks (bipeds.c:3562 physics.velocity = the object's,
     * :3033 new_velocity = the clipped velocity) and the mover's own clamps move it toward delta (movement_desired): the ground :2557-2580 by accel, the air :2432-2456 by air_accel (:3840, :3848-3849:
     * run_acceleration / airborne_acceleration of the matg player information, a tick each). exact 0: the port's old instant velocity (host tests that fill the struct by position). */
    int exact;
    float accel, air_accel;   /* wu/s^2: the tag's per tick value x 30 (src/player_motion.h pm_desired, pm_accel_air) */
    float velocity[2];        /* wu/s: the body's horizontal velocity at the start of the step (level.c walk_vel) */
} amove_player_in_t;
typedef struct {
    float fall_speed;    /* wu/s downward after the step (0 on the ground) */
    float impact;        /* wu/s downward at a landing (bipeds.c landing_velocity: -velocity . ground normal), 0 when this step did not land */
    int grounded;        /* the support rule found a floor (not airborne) */
    int landed;          /* airborne before, supported now */
    int blocked;         /* a wall (a hit below the row's walkable normal) stopped part of the step */
    float start[3];      /* where the step started: the feet as passed in, or the spot a restarted body was lifted / repaired to (a placement inside a feature: collision_fix_pill); the caller's door clip sweeps from here */
    float velocity[2];   /* wu/s: the horizontal velocity the step left (exact: the clipped new_velocity, the next step's start velocity) */
} amove_player_out_t;
/* `feet` = the centre of the lower sphere (level.c: origin + the row's radius), moved in place. Returns 0, or -1 when the mover is off (the caller runs its old path).
 * While airborne the part of delta that pushes into a face steeper than the walkable limit (n.z > 0) is dropped (the step is redone, AMOVE_WALL_REDOS at most): with the instant air control the
 * face's clip would otherwise carry the body UP it (docs/PERF_NOTES.md "K2-C1"). */
int amove_player_tags(bipmove_player_info_t *out, bipmove_kind_t *kind);   /* the tag numbers of the player's movement (level.c player_motion) */
int amove_player_step(const amove_player_in_t *in, float feet[3], amove_player_out_t *out);
/* OpenCE bipeds.c:3945-3953 physics.crouch_velocity: crouching (+) or standing (-) while AIRBORNE moves the feet by (standing pill height - crouching pill height) * the crouch blend's change this
 * call, through the pill move (:2612 adds it before the move, :3042 takes it off the velocity after, bipmove.c does both). `lift` = that displacement in wu for the NEXT amove_player_step* call
 * only (read and cleared by it; ignored on the ground; clamped to one full blend). A setter, not an amove_player_in_t field, so the 14 host tests that fill the struct stay as they are. */
void amove_player_crouch_lift(float lift);
/* As amove_player_step, with OpenCE's full unit_get_aiming_vector. The old entry remains yaw-only for host movers that have no camera pitch. */
int amove_player_step_aim(const amove_player_in_t *in, const float aiming[3], float feet[3], amove_player_out_t *out);
/* The finished step meets things the mover does not know: the door panels (machines; bipmove.h "Objects"). Placed scenery is NOT among them since stage 6: its collision models are
 * features of the mover's own collision_move_pill (src/objcoll.c objcoll_gather). The caller sweeps both spheres of the pill (feet at `a`, head `height` above) through them: returns
 * the fraction before the first hit and the contact normal facing the mover. */
typedef float (*amove_sweep_fn)(void *user, const float a[3], const float b[3], float height, float normal[3]);
typedef struct {
    int on_floor;        /* the body ended on a panel top (normal.z >= 0.7): grounded, no vertical speed; floor_normal is that normal */
    int ceiling;         /* a panel overhead stopped it */
    float floor_normal[3];
} amove_clip_t;
/* start = where the step started (amove_player_out_t.start), feet = where the mover left the body (moved in place to where the clips leave it). Stops at the contact and slides the rest
 * along it as coll_slide does (up to four planes, the crease of the first two), each leg through the level (and its scenery) too (amove_player_slide). No step of any kind: a lip
 * or a rim is climbed by the edge cylinder of collision_move_pill, as in OpenCE. */
void amove_player_clip(const float start[3], float feet[3], float crouch, amove_sweep_fn sweep, void *user, amove_clip_t *res);
/* 1 when the player pill standing at `feet` (the centre of the lower sphere) cannot stand up to the row's full standing height: OpenCE's cannot-stand test (bipeds.c:3022), the exact pill
 * against the features. level.c holds the crouch with it (OpenCE sets animation->crouching, :4038) instead of its own ring sampled head sphere trace. 0 while the mover is off. */
int amove_player_cannot_stand(const float feet[3]);
void amove_player_moved(const float feet[3]);          /* the caller moved the body after the step (a door panel stopped it): the next step is not taken for a teleport */
void amove_player_slide(float feet[3], const float rest[3], float crouch);   /* the rest of a clipped step along the level alone (no gravity, no support rule) */
void amove_player_on_floor(const float normal[3]);     /* the body stands on something the mover does not know (a door panel, the extended bridge): grounded, no vertical speed */
#if DCE_MULTIPLAYER
/* The same player pill and physics in a caller-reserved actor slot (< GP_MAX_ACTORS).
 * No new allocation. The caller supplies its own motion/crouch/fall state, as for
 * the local player, and calls amove_reset on respawn or before releasing the slot.
 * A changed id resets physics; stale post-clips cannot touch its replacement.
 * AI steps and idle gravity cannot move a claimed human slot. Invalid slot/id or
 * disabled mover returns -1, leaving feet unchanged. Human input is decoded and
 * bounded by the caller, not read from the network here. OpenCE bipeds.c:664,
 * :3775-3864 uses the player pill/control path for every player-owned biped. */
int amove_human_step(unsigned body, uint32_t id, const amove_player_in_t *in, const float aiming[3], float feet[3], amove_player_out_t *out);
void amove_human_moved(unsigned body, uint32_t id, const float feet[3]);
void amove_human_on_floor(unsigned body, uint32_t id, const float normal[3]);
void amove_human_clip(unsigned body, uint32_t id, const float start[3], float feet[3], float crouch, amove_sweep_fn sweep, void *user, amove_clip_t *res);
#endif
float amove_player_radius(void);                       /* the row's collision radius (the sphere level.c clips against the door panels and the scenery) */
float amove_player_height(float crouch);               /* the pill height (distance between the two sphere centres) for a crouch blend 0..1 */

void amove_add_us(uint32_t us);
void amove_frame_read_reset(amove_frame_t *out);
void amove_set_hens_ai(int on);
int amove_hens_ai(void);
typedef struct {
    uint32_t steps_fast, steps_full, rays_cast, grid_hits, grid_blocked;
#ifdef HENS_VERIFY_WALL
    uint32_t wall_through;
#endif
} amove_hens_stats_t;
void amove_hens_stats(amove_hens_stats_t *out);
extern uint32_t amove_total_moves, amove_total_resets;   /* since boot / the last amove_load (tests) */
extern uint32_t amove_total_repair_failed;           /* player placements pill_repair could not make legal (nothing free within 0.8 wu; OpenCE biped_fix_position returns FALSE there), since the last amove_load */

#endif

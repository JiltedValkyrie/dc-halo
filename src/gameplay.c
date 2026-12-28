#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dce_mem.h"
#define AI_FIRE_IMPLEMENTATION   /* src/ai_fire.h: the burst state machine is compiled into this file */
#include <sh4zam/shz_sh4zam.h>
#include "held_muzzle.h"
#include "bullet_tracer.h"   /* R1 (F-AI-TRACERS): the campaign AI tracer cadence (OpenCE weapons.c:2582), shared with the player */
#include "gameplay.h"
#if DCE_MULTIPLAYER
#include "mp_camo.h"   /* F15.k: a match's camo regrowth (tick_player_shield) */
#endif

/* placed here, not beside its users: gameplay_test is layout-sensitive (see the tracker F64 row) */
int gameplay_pickup_trace;   /* DEBUG INFO >= 2: the pickup contact / refusal lines (gameplay_collect_inventory) */
#include "scorch_probe.h"   /* scorch_dir_pack: the blast's probe direction in GP_EVENT_EXPLOSION */

static float actor_speed_scale[GP_MAX_ACTORS];   /* per actor slot (gameplay_set_speed_scale); 0 reads as 1: a zeroed table is the old behaviour */
static float actor_clip_speed[GP_MAX_ACTORS];    /* F-AI-SPEED step 2: the playing move clip's root motion, wu/s (gameplay_set_clip_speed); 0: the kind's speed */
static float actor_aim_scale[GP_MAX_ACTORS][2];  /* per actor slot (gameplay_set_aim_scale): [0] on foot, [1] a vehicle gun; 0 reads as 1 */
#include "collision.h"
#include "perf_counters.h"
#include "coll_prof.h"   /* cp_ctx: who the world traces below are for (the perf overlay's Collision page); two byte stores, no timer */
#include "perception.h"   /* stage 1 enemy perception from the actor tags, behind gameplay_set_perception (default off) */

_Static_assert(GP_KINDS == CP_ACTOR_KINDS, "coll_prof.h names the actor kinds");
void (*gameplay_muzzle_refresh)(int slot);   /* #518: level.c actor_muzzle_refresh; NULL in host tests */
unsigned gameplay_step_cap = GP_MAX_STEPS;   /* F-FRAMETIME-CATCHUP: the ticks a frame may run now (catchup_cap.h lowers it while the frames are sustained-slow), never above GP_MAX_STEPS */
void (*gameplay_tick_hook)(unsigned step, int end);   /* diagnostics: called before (end 0) and after (end 1) each tick of gameplay_update when set (level.c, SERIAL FULL) */
cp_ctx_t cp_ctx = { CW_OTHER, CP_ENT_NONE };   /* who the traces and moves in progress are for (coll_prof.h) */
#define GP_SENSE_BUDGET 4
_Static_assert(GP_MAX_ACTORS % GP_SENSE_BUDGET == 0, "a sense() visit period is GP_MAX_ACTORS / GP_SENSE_BUDGET ticks exactly (GP_SIGHT_FRESH, the perception clock)");
/* WP7: every actor moves every 30 Hz tick, as OpenCE does (ai/actors.c:4200-4243 actors_update runs actor_update, and so actor_move_update ->
 * actor_unit_control, for every actor each tick; only path replanning is timesliced, :1381-1419). The old setting 4 moved a quarter of the
 * actors per tick (7.5 Hz hops of a 4-tick step: the jerk observed at 14 fps). Dreamcast departure available as a fallback only: set it back
 * to 4 and the actors hop again (then interpolate the render position). Measured cost of 1 vs 4: docs/PERF_NOTES.md "AI movement (WP7)". */
/* #441 DEBUG > AI > AI MOVE HZ (dev images, session only): the AI walks in GP_MOVE_GROUPS: an actor steps once every `gp_move_groups` ticks, by that many ticks' walk, the actors of a tick being 1 / n of them
 * (slot % n == tick % n). 1 = OpenCE's biped_update_moving every tick (bipeds.c:3536-3541, actors.c:4200-4243): the default and the only value a release image has; the float maths at 1 is the old constant's bit
 * for bit (x 1.0f, % 1). Above 1 it is a Dreamcast departure meant as a PROBE of what the mover costs: decisions, shots, melee and damage stay on the normal tick (attack() below), but a body is up to n - 1
 * ticks of walking behind or ahead of where a shot sees it, and the walk clip runs while it slides. gp_move_groups = round(30 / Hz). */
static unsigned gp_move_groups = 1;
void gameplay_set_move_groups(unsigned n) {   /* integers: no SH4ZAM clamp for them */
    if (n < 1u) n = 1u;
    if (n > 30u) n = 30u;
    gp_move_groups = n;
}
unsigned gameplay_move_groups(void) { return gp_move_groups; }
#define GP_MOVE_GROUPS gp_move_groups
/* The ticks the step of this move_actor call covers: 1 (OpenCE's every tick), gp_move_groups (the debug probe) or, with the enemy walk tiers (F-AI-RATE-TIER, actor_rate.h), the ticks since that
 * enemy's last step (1 to 3). move_actor scales its step, the velocity, the turn and the stuck counters with it; set around the call, 1 everywhere else. */
static unsigned gp_cur_n = 1;
#define GP_MOVING_TICKS (gp_cur_n > 1u ? 2u * gp_cur_n : 1u)   /* control.moving (a bool in OpenCE, set the tick the throttle is non zero): ticks the flag stays up */
#if !DCE_MULTIPLAYER
#include "actor_rate.h"   /* F-AI-RATE-TIER: the enemy walk rate by distance band, the drawn pose between steps (pure rule, tests/actor_rate_test.c) */
static int gp_rate_on, gp_rate_pin = -1;   /* F-AI-RATE-TIER: level.c's switch and the aimed enemy's slot */
static ar_actor_t gp_rate[GP_MAX_ACTORS];   /* runtime state, 92 B a slot, 2.9 KB bss once (not in gameplay_t: the checkpoint copy would hold a second one); gameplay_unstick_reset clears it */
void gameplay_set_rate_tiers(int on) { gp_rate_on = on != 0; }
void gameplay_set_rate_pin(int slot) { gp_rate_pin = slot; }
#else
void gameplay_set_rate_tiers(int on) { (void)on; }
void gameplay_set_rate_pin(int slot) { (void)slot; }
#endif
/* GP_MAX_STEPS (the catch-up cap) is in gameplay.h: level.c's AI tick loop shares it (PERF_PLAN phase 6 item 7). */

/* Damage parts: OpenCE takes the part from the struck collision node (damage.c:1728 collision_node->runtime_damage_part; the node ->
 * part table is tag data, not in the source). The Dreamcast has no per-region collision, so the part is a band of the hit point's
 * height over the body (DC adaptation; HYPOTHESIS: a biped's head is its top fifth, the chest the band under it down to mid body,
 * everything lower is gut; the limb parts 3..10 are never produced). */
#define GP_PART_HEAD_FRAC 0.78f    /* hit height / body height at or above: head (part 2) */
#define GP_PART_CHEST_FRAC 0.50f   /* at or above: chest (part 1), below: gut (part 0) */
#define GP_PART_COUNT 11           /* OpenCE unit damage parts per direction row (model_animations.c:365) */
/* objects/damage.c:2145 object_damage_update: current damage falls 1/60 per tick from the tick after a hit, recent damage after 2 s */
#define GP_DAMAGE_DECAY 0.016666668f
#define GP_RECENT_DECAY_TICKS 60   /* TICKS_PER_SECOND * 2 */
/* units.c:770 UNIT_DAMAGE_REAR_CONE_ANGLE / FRONT_CONE_ANGLE */
#define GP_SIDE_REAR_CONE 0.7853981852531433f
#define GP_SIDE_FRONT_CONE 2.159845009446144f
#define GP_AGE_NONE 255

static int finite_float(float value) {
    uint32_t bits;
    dce_memcpy(&bits, &value, sizeof(bits));
    return (bits & 0x7f800000u) != 0x7f800000u;
}

/* Vector length: shz_vec3_magnitude uses shz_sqrtf (zero-safe in the pinned SH4ZAM; shz_vec3_magnitude_fsrra is the unchecked fast path that yields NaN on zero). */
static inline float vec3_length(shz_vec3_t v) { return shz_vec3_magnitude(v); }

static int valid_pos(const float p[3]) {
    return p && finite_float(p[0]) && finite_float(p[1]) && finite_float(p[2]);
}

static float length2(const float v[3]) {
    shz_vec3_t a = shz_vec3_init(v[0], v[1], v[2]);
    return shz_vec3_dot(a, a);
}

static float distance2(const float a[3], const float b[3]) {
    return shz_vec3_distance_sqr(shz_vec3_init(a[0], a[1], a[2]),
                                 shz_vec3_init(b[0], b[1], b[2]));
}

static void emit(gameplay_t *g, const gameplay_world_t *w, unsigned kind,
                 uint32_t id, const float pos[3], const float to[3]) {
    g->events |= kind;
    if (w && w->event) w->event(w->user, kind, id, pos, to);
}

static void emit_player_hurt(gameplay_t *g, const gameplay_world_t *w,
                             uint32_t source, float scale) {
    g->events |= GP_EVENT_PLAYER_HURT;
    if (w && w->event) {
        float effect[3] = { scale, 0.0f, 0.0f };
        w->event(w->user, GP_EVENT_PLAYER_HURT, source, g->player_pos, effect);
    }
}

static float trace(const gameplay_world_t *w, const float a[3], const float b[3], float radius) {
    if (!w || !w->trace) return 1.0f;
    float fraction = w->trace(w->user, a, b, radius);
    if (!finite_float(fraction) || fraction < 0.0f) return 0.0f;
    return shz_fminf(fraction, 1.0f);
}

/* PERF_PLAN phase 6 items 1-2: an AI line of sight is OpenCE's ai_test_line_of_sight (ai/ai.c:2286-2360), re-verified 2026-10-19:
 *   :2314 `if (p0_cluster != NONE && p1_cluster != NONE && !scenario_test_pvs(p0, p1)) goto obstructed;` - the PVS rejects before any ray;
 *   :2317-2335 the ray tests structure + objects (_collision_test_objects_sight_blocking_flags = vehicles | scenery | machines, physics/collisions.h:60)
 *   and, for a sight test (test_line_of_fire FALSE: every perception caller, actor_perception.c:3997/4043, and the firing position LOS,
 *   actor_firing_position.c:1523/1595), sets _collision_test_ignore_two_sided_surfaces_bit: glass, grates and foliage do not block sight.
 * `a`, `b`: -1 the player, else an actor slot (the level caches their clusters). NULL callbacks fall back to the old point world trace, so
 * the host tests without them are unchanged. */
static int sight_clear(const gameplay_world_t *w, int a, int b, const float from[3], const float to[3]) {
    if (!w) return 1;
    if (w->coarse_vis && !w->coarse_vis(w->user, a, b)) return 0;
    PERF_ADD(trace_sight);
    if (!w->trace_sight) return trace(w, from, to, 0.0f) >= 0.999f;
    float fraction = w->trace_sight(w->user, from, to);
    return finite_float(fraction) && fraction >= 0.999f;
}

static uint32_t random_next(gameplay_t *g) { return aif_next(&g->rng); }   /* ai_fire.h: one xorshift stream for the whole simulation */

/* game_team_is_enemy (game/game_allegiance.c:192): not an enemy only when the friendly bit of the pair is set. OpenCE starts every team friendly to
 * itself alone (game_allegiance_initialize_for_new_map), so covenant, flood, sentinel and human are enemies of each other until a script's
 * ai_allegiance makes a pair friendly (gameplay_set_allegiance): the Flood are hostile to the player, the marines AND the covenant, and the sentinels to
 * the Flood and the player (c10 and c20 ally the player and the sentinels in their mission script). GP_NEUTRAL (no team) is nobody's enemy (the port's
 * non-combatants: the monitor, the cinematic wounded marines). Before the allegiance table the human and the sentinel were never enemies here,
 * a stand-in for a sentinel that no map spawned. */
static const gameplay_mp_t *mp_match;   /* MULTIPLAYER (gameplay.h gameplay_mp_set): NULL outside a match */
static void unstick_clear(void);
static void unstick_forget(int slot);
void gameplay_mp_set(const gameplay_mp_t *mp) { mp_match = mp; unstick_clear(); }   /* #256: a match starts with no escape walk */
const gameplay_mp_t *gameplay_mp_get(void) { return mp_match; }

/* A match whose variant has infinite grenades: no throw uses a count, of any kind
 * (units.c:7945-7967). */
static int mp_infinite_grenades(void) {
#if DCE_MULTIPLAYER
    return mp_match && mp_match->infinite_grenades;
#else
    return 0;   /* the campaign has no game variant */
#endif
}

/* a match: the players' teams (game_team_is_enemy over player teams); a faction with no team (GP_NEUTRAL, -1) is nobody's enemy. Out of line and cold so
 * the campaign's hostile() stays the small inline test it was (the one extra load and branch). */
static __attribute__((noinline, cold)) int mp_hostile(unsigned a, unsigned b) {
    if (!a || !b || a >= GP_MP_FACTION_SLOTS || b >= GP_MP_FACTION_SLOTS || mp_match->team[a] < 0 || mp_match->team[b] < 0) return 0;
    return mp_match->team[a] != mp_match->team[b];
}

static int hostile(const gameplay_t *g, unsigned a, unsigned b) {
    if (__builtin_expect(mp_match != NULL, 0)) return mp_hostile(a, b);
    if (!a || !b || a == b || a >= GP_FACTIONS || b >= GP_FACTIONS) return 0;
    return !((g->friend_mask[a] >> b) & 1u);
}

int gameplay_factions_hostile(const gameplay_t *g, unsigned faction_a, unsigned faction_b) { return hostile(g, faction_a, faction_b); }

int gameplay_faction_of_team(int team) {
    switch (team) {
    case 1: return GP_PLAYER;
    case 2: return GP_HUMAN;
    case 3: return GP_COVENANT;
    case 4: return GP_FLOOD;
    case 5: return GP_SENTINEL;
    case 6: return GP_UNUSED6;   /* marine_suicidal: hostile to every other team (game_allegiance.c:142) */
    default: return GP_NEUTRAL;
    }
}

int gameplay_set_allegiance(gameplay_t *g, unsigned a, unsigned b, int friendly) {
    if (!g || !a || !b || a >= GP_FACTIONS || b >= GP_FACTIONS || a == b) return 0;
    if (friendly) { g->friend_mask[a] |= (uint8_t)(1u << b); g->friend_mask[b] |= (uint8_t)(1u << a); }
    else { g->friend_mask[a] &= (uint8_t)~(1u << b); g->friend_mask[b] &= (uint8_t)~(1u << a); }
    return 1;
}

/* ---- the incident counter (game/game_allegiance.c game_allegiance_incident / _provoke / _update / _broken; ai/ai_communication.c:5909-6012) ----
 * OpenCE: the allegiance of the player with the human or sentinel team is `suspicious` (ai_script.c:3326). A death of one of their units caused by the player is an incident: a betrayal
 * (+3) when the victim's encounter had seen no enemy for 270 ticks or ever (enemy_visible_timer NONE / >= 270) or the pair is already broken, else an accident (+1), counted only when a
 * friend of the victim's team within 18 wu saw it (find_global_actor_to_talk same team; the victim's own team only here). At 5 the pair breaks (friendly bit cleared, ally kept: the
 * mission script's ai_allegiance_broken is true); every incident and every provocation (damage by the player, ai.c:1355 game_allegiance_provoke) restarts the decay clock, and each decay
 * time without one forgets an incident, the last one mending the pair. The damage category rule (ai_communication.c:5953-5966: grenade 3, high explosive 4, vehicle 9) is
 * gameplay_allegiance_increment (#358). DIFFERENCES: a kill with no damage definition (host tables off) counts as category 0, the witness is any living unit of the victim's faction within 18 wu (not the talk-ability test), the broken status reaches the actors through hostile() at once (OpenCE
 * also waits for the witness to communicate it for the human team: requires_communication). */
static int allegiance_index(unsigned a, unsigned b) {
    const unsigned other = a == GP_PLAYER ? b : b == GP_PLAYER ? a : 0;
    return other == GP_HUMAN ? 0 : other == GP_SENTINEL ? 1 : -1;
}
static unsigned allegiance_faction(int index) { return index == 0 ? GP_HUMAN : GP_SENTINEL; }

void gameplay_allegiance_record(gameplay_t *g, unsigned a, unsigned b, int create) {
    const int i = g ? allegiance_index(a, b) : -1;
    if (i < 0) return;
    gameplay_allegiance_t *r = &g->allegiance[i];
    if (!create) { dce_memset(r, 0, sizeof(*r)); return; }
    static const int16_t decay[4] = { 300, 450, 1200, 2700 };
    dce_memset(r, 0, sizeof(*r));
    r->active = 1;
    r->decay_time = decay[g->difficulty & 3u];
}

void gameplay_allegiance_restore(gameplay_t *g, unsigned which, int active, int broken, int incidents, int decay_left) {
    if (!g || which >= GP_ALLEGIANCE_RECORDS) return;
    gameplay_allegiance_record(g, GP_PLAYER, which == 0 ? GP_HUMAN : GP_SENTINEL, active != 0);
    gameplay_allegiance_t *r = &g->allegiance[which];
    if (!r->active) return;
    r->incidents = (int16_t)incidents; r->decay_left = (int16_t)decay_left; r->broken = (uint8_t)(broken != 0);
}

int gameplay_allegiance_broken(const gameplay_t *g, unsigned which) {
    return g && which < GP_ALLEGIANCE_RECORDS && g->allegiance[which].active && g->allegiance[which].broken;
}

static void allegiance_set_broken(gameplay_t *g, int i, int broken) {
    g->allegiance[i].broken = (uint8_t)(broken != 0);
    gameplay_set_allegiance(g, GP_PLAYER, allegiance_faction(i), !broken);   /* game_allegiance_broken: the friendly bits of both orders */
}

/* The player damaged a unit of team `faction` (ai.c:1355 game_allegiance_provoke). */
static void allegiance_provoke(gameplay_t *g, unsigned faction) {
    const int i = allegiance_index(GP_PLAYER, faction);
    if (i < 0 || !g->allegiance[i].active) return;
    gameplay_allegiance_t *r = &g->allegiance[i];
    if (r->incidents > 0 && r->decay_time) r->decay_left = r->decay_time;
}

int gameplay_allegiance_increment(int betrayal, int observed, unsigned category) {
    if ((category == 3u || category == 4u || category == 9u) && !betrayal) observed = 0;   /* :5953-5962 */
    if (category == 3u) betrayal = 0;                                                       /* :5964-5966 */
    return observed ? (betrayal ? 3 : 1) : 0;
}

/* The player killed actor `victim` (already dead) with damage of jpt category `category`. */
static void allegiance_incident(gameplay_t *g, const gameplay_actor_t *victim, unsigned category) {
    const int i = allegiance_index(GP_PLAYER, victim->faction);
    if (i < 0 || !g->allegiance[i].active) return;
    gameplay_allegiance_t *r = &g->allegiance[i];
    int betrayal = r->broken, observed = r->broken;
    if (!r->broken) {
        const uint32_t seen = victim->encounter < GP_ENCOUNTER_SEEN ? g->enemy_seen[victim->encounter] : 0;
        betrayal = !seen || g->tick - (seen - 1u) >= 270u;
        for (int k = 0; k < GP_MAX_ACTORS && !observed; k++) {
            const gameplay_actor_t *w = &g->actors[k];
            if (w != victim && w->occupied && w->state != GP_DEAD && w->faction == victim->faction && distance2(w->pos, victim->pos) <= 18.0f * 18.0f) observed = 1;
        }
    }
    const int add = r->broken ? 3 : gameplay_allegiance_increment(betrayal, observed, category);   /* broken: the enemy-hostility branch (:5920-5924), no category rule */
    if (!add) return;
    r->incidents = (int16_t)(r->incidents + add);
    if (r->decay_time) r->decay_left = r->decay_time;
    if (r->incidents >= GP_ALLEGIANCE_THRESHOLD && !r->broken) allegiance_set_broken(g, i, 1);
}

/* game_allegiance_update: once a tick. */
static void allegiance_tick(gameplay_t *g) {
    for (int i = 0; i < GP_ALLEGIANCE_RECORDS; i++) {
        gameplay_allegiance_t *r = &g->allegiance[i];
        if (!r->active || r->decay_left <= 0) continue;
        if (--r->decay_left == 0) {
            if (r->incidents > 0) r->incidents--;
            if (r->incidents == 0) { if (r->broken) allegiance_set_broken(g, i, 0); }
            else r->decay_left = r->decay_time;
        }
    }
}

static float player_eye_height(const gameplay_t *g) {
    return g->player.crouched ? GP_PLAYER_CROUCH_HEIGHT : GP_PLAYER_HEIGHT;
}

/* ---- the Flood, sentinel and monitor kinds (OpenCE tag facts read from the c10, c20, c40, d20 and d40 cache tags by tools/assets/actor_kinds.py
 * and the evidence tool tools/assets/probe_actor_kinds.py; every number below prints from that tool) ----
 * health / shield: the actv `body vitality` / `shield vitality` of the commonest variant (actors.c:2400 actor_customize_unit hands the variant's pair to
 * damage.c:420 object_initialize_vitality whenever either is above zero, the collision model's maxima only otherwise): these are the numbers an actor
 * has before gameplay_set_actor_variant links its weapons.bin row, which replaces them (host tests without a bin, an actor whose variant the bin lacks).
 * height / radius: the biped tag's `standing collision height` and `collision radius` (the capsule stands for the standing height, see cause_damage), the
 * collision model's top for a unit with no standing height (infection, sentinel, monitor: export_weapons.py Bodies takes the model's top as the height the
 * body bands are fractions of, when the unit has none). autoaim: `autoaim width` (bipeds.c:1055). speed: the move-front clip's root motion over its length (antr frame info dx
 * summed, x 30 / frames), in wu/s (F-AI-SPEED 2026-11-06: no longer over the marines' 2.175, the port walks a marine at the clip's own speed now): combat
 * form 1.875 / 1.842 -> 1.86, infection 1.293, carrier 1.0. turn: `moving turning speed` in radians per second. aim: the unit flag bits the
 * aim assist reads (infection 0xc7ca2 holds bit 19, inconsequential). Dreamcast: the sentinel never moves (move_actor), the monitor flies only a command list's destination (monitor_fly: bipd tag numbers), so neither has a walk speed. */
typedef struct { float health, shield, height, radius, autoaim, speed, turn; uint8_t aim_flags, armed; } kind_def_t;
/* F-AI-SPEED (2026-11-06; Parity / Junior measured, her "everyone runs very slowly to their marker points"): OpenCE moves an AI biped by its clip's root motion
 * (units/bipeds.c:3575-3702, 3762-3772: the frame info dx / dy per tick become the velocity; models/model_animations.c:525 steps one frame a tick). The port's walk
 * was a flat 1.0 wu/s (grunt 0.75, hunter 0.55) since 5ffb5958: 2.2-2.6x too slow. These are the stand move-front clips' root motion over their length (antr frame
 * info summed, x 30 / frames; a50 / a10 graphs): marine 2.175 (rifle 2.10, pistol 2.25), elite 2.60 (pistol; sword 2.99), grunt 1.88, jackal 1.37, hunter 2.32
 * (stand unarmed). The crewman has the marine graph (anims.json: characters\crewman\crewman antr 239) and no unarmed clip of its own: the marine number.
 * Adaptation (said, not OpenCE): one number per kind, not the clip the actor plays (weapon stance, alert 0.42-0.67, crouch 0.9-1.0, flee 1.83-2.47): the move clips'
 * frame info is not in the runtime graphs (only the damage clips', anim_damage_frame_info); the per-clip root motion is F-AI-SPEED's OPEN second step (a bake).
 * Infection forms (#46): bipeds.c:3581-3590 scales the root motion by 1 + difficulty x (index % 137) x 0.0073 only for a biped with _biped_random_speed_increase_bit;
 * no shipped biped of the ten maps sets it, the infection form included (test_actor_kinds), so OpenCE's scale is 1.0 and one infection speed is exact at every difficulty. */
#define GP_WALK_MARINE 2.175f
static const float walk_speed[GP_FLOODCOMBAT] = {
    [GP_CREW] = GP_WALK_MARINE, [GP_MARINE] = GP_WALK_MARINE, [GP_GRUNT] = 1.884f, [GP_JACKAL] = 1.37f, [GP_ELITE] = 2.596f, [GP_HUNTER] = 2.32f,
};
static const kind_def_t kind_defs[GP_KINDS - GP_FLOODCOMBAT] = {
    [GP_FLOODCOMBAT - GP_FLOODCOMBAT] = { 100.0f, 0.0f, 0.60f, 0.18f, 0.06f, 1.86f, 5.894f, 0, 1 },   /* floodcombat_human: stand 0.6, radius 0.18; the elite form is refined at the variant link */
    [GP_INFECTION - GP_FLOODCOMBAT]   = { 0.01f, 0.0f, 0.214f, 0.12f, 0.06f, 1.293f, 5.894f, GP_AIM_INCONSEQUENTIAL, 0 },
    [GP_CARRIER - GP_FLOODCOMBAT]     = { 50.0f, 0.0f, 0.70f, 0.20f, 0.0f, 1.0f, 5.894f, 0, 0 },
    [GP_SENTINEL_K - GP_FLOODCOMBAT]  = { 80.0f, 0.0f, 0.233f, 0.38f, 0.18f, 0.0f, 5.236f, 0, 1 },
    [GP_MONITOR - GP_FLOODCOMBAT]     = { 200.0f, 100.0f, 0.182f, 0.20f, 0.15f, 0.0f, 10.472f, 0, 0 },
};
#define GP_FLOOD_ELITE_FORM_HEIGHT 0.65f   /* floodcombat elite: standing collision height 0.7, radius 0.2, autoaim 0.07; floodcombat_human: 0.6, 0.18, 0.06 */
static const kind_def_t *kind_def(unsigned kind) { return kind >= GP_FLOODCOMBAT && kind <= GP_KIND_LAST ? &kind_defs[kind - GP_FLOODCOMBAT] : NULL; }
/* The kinds that fight by melee alone when they carry no weapon (actors.c actor_type_flood / infection / carrier): a weaponless actor charges with the
 * berserk melee range (ai/actions.c:2255-2350 `!actor_has_ranged_weapon -> use_berserk_range`). Everything else without a weapon stands (crew, monitor). */
static int melee_kind(unsigned kind) { return kind == GP_FLOODCOMBAT || kind == GP_INFECTION || kind == GP_CARRIER; }
static int melee_only(const gameplay_actor_t *a) { return a->weapon == GP_NO_WEAPON && melee_kind(a->kind); }
int gameplay_actor_melee_only(const gameplay_actor_t *a) { return a && melee_only(a); }
/* The charge action instead of the fight action (ai/actions.c:2411-2441 actor_action_handle_combat_selection, actor_perception.c:3365-3379): desires_charge is
 * forced_to_charge, or a weaponless actor with the actr flag charge_in_attacking_mode (:2418-2423). forced_to_charge = berserk (H2: the Hunter's) or actr always_charge,
 * and charge_in_attacking_mode while the platoon is not defending (not in a vehicle). The actr flags of the Flood kinds (tools/assets/probe_actor_kinds.py, c10 c20 c40
 * d20 d40): infection form always_charge + swarm_actor; carrier always_charge + stalking_behavior + always_berserk_in_attacking_mode + suicidal_melee_attack; both combat
 * forms charge_in_attacking_mode; the sentinel and the monitor `flying` only. Only action_fight, action_avoid and action_uncover select a firing position
 * (actor_firing_position.c:2477 actor_active_select_firing_position is called from nowhere in action_charge.c), so a charging actor has none. */
int gameplay_actor_charges(const gameplay_actor_t *a, int defending) {
    if (!a) return 0;
    if (gameplay_actor_berserk(a) && !(a->ai_flags & GP_AI_SEATED)) return 1;   /* H2: forced_to_charge = berserk, not in a vehicle (actor_perception.c:3365-3380) */
    switch (a->kind) {
    case GP_INFECTION: case GP_CARRIER: return 1;
    case GP_FLOODCOMBAT: return melee_only(a) || !defending;
    default: return 0;
    }
}
unsigned gameplay_actor_melee_perm(const gameplay_actor_t *a) { return a && a->melee_state == GP_MELEE_SWING ? a->melee_perm : 0u; }
/* The sentinel and the monitor hover where they were placed: Dreamcast adaptation, see move_actor. */
static int hovers(unsigned kind) { return kind == GP_SENTINEL_K || kind == GP_MONITOR; }
static int flood_elite_form(const gameplay_actor_t *a) { return a->kind == GP_FLOODCOMBAT && a->height >= GP_FLOOD_ELITE_FORM_HEIGHT; }

static float actor_max_body_health(unsigned kind) {
    switch (kind) {
    case GP_CREW: return 40.0f;
    case GP_MARINE: return 100.0f;
    case GP_GRUNT: return 45.0f;
    case GP_JACKAL: return 65.0f;
    case GP_ELITE: return 110.0f;
    case GP_HUNTER: return 300.0f;
    default: { const kind_def_t *k = kind_def(kind); return k ? k->health : 0.0f; }
    }
}

float gameplay_actor_body_vitality(const gameplay_actor_t *actor) {
    if (!actor || !actor->occupied || actor->state == GP_DEAD || !finite_float(actor->health)) return 0.0f;
    float maximum = actor->max_body > 0.0f ? actor->max_body : actor_max_body_health(actor->kind);   /* damage.c:455: the scaled maximum */
    if (maximum <= 0.0f || actor->health <= 0.0f) return 0.0f;
    float fraction = actor->health / maximum;
    return fraction < 1.0f ? fraction : 1.0f;
}

static void remember(gameplay_t *g, gameplay_actor_t *a) {
    gameplay_persistent_t *p = &g->persistent[a->persist];
    dce_memcpy(p->pos, a->pos, sizeof(p->pos));
    p->yaw = a->yaw; p->health = a->health; p->shield = a->shield;
    p->dead = a->state == GP_DEAD;
    p->waypoint = a->waypoint;
}

int gameplay_reserve(gameplay_t *g, unsigned records) {
    if (records > GP_MAX_PERSISTENT) return -1;
    if (g->persistent && g->persistent_cap == records) { dce_memset(g->persistent, 0, (size_t)records * sizeof(*g->persistent)); g->persistent_count = 0; return 0; }   /* the same pool again (a retry, a reset) */
    gameplay_persistent_t *pool = records ? calloc(records, sizeof(*pool)) : NULL;
    if (records && !pool) return -1;
    free(g->persistent);
    g->persistent = pool; g->persistent_cap = (uint16_t)records; g->persistent_count = 0;
    return 0;
}

int gameplay_copy(gameplay_t *dst, const gameplay_t *src) {
    if (dst == src) return 0;
    gameplay_persistent_t *pool = dst->persistent;
    const int aliased = pool && pool == src->persistent;   /* a shallow copy made somewhere with `=`: dst does not own that pool, src does */
    if (!pool || aliased || dst->persistent_cap != src->persistent_cap) {
        pool = src->persistent_cap ? malloc((size_t)src->persistent_cap * sizeof(*pool)) : NULL;
        if (src->persistent_cap && !pool) return -1;
        if (!aliased) free(dst->persistent);
    }
    dce_memcpy(dst, src, sizeof(*dst));   /* the fields; the pool pointer is set back to dst's own below */
    dst->persistent = pool;
    if (src->persistent_cap) dce_memcpy(pool, src->persistent, (size_t)src->persistent_cap * sizeof(*pool));
    return 0;
}

int gameplay_same(const gameplay_t *a, const gameplay_t *b) {
    const size_t at = offsetof(gameplay_t, persistent), after = at + sizeof(a->persistent);
    if (memcmp(a, b, at) || memcmp((const char *)a + after, (const char *)b + after, sizeof(*a) - after) || a->persistent_cap != b->persistent_cap) return 0;
    return !a->persistent_cap || !memcmp(a->persistent, b->persistent, (size_t)a->persistent_cap * sizeof(*a->persistent));
}

void gameplay_release(gameplay_t *g) { free(g->persistent); g->persistent = NULL; g->persistent_cap = 0; g->persistent_count = 0; }

/* Stage 2a awareness (src/perception.h, actor_perception.c:6480-6600): per actor slot, the target a sighting that is not yet acknowledged has been running on and its awareness (0 .. 1, 1
 * acknowledges). Runtime only, never saved: a load or revert starts the count again (a departure of at most the actor's awareness time, a couple of seconds). One target a slot, the
 * nearest (OpenCE keeps awareness on every prop). */
#define PERCEPTION_NO_TARGET (-3)
static int16_t percep_target[GP_MAX_ACTORS];
static float percep_aware[GP_MAX_ACTORS];
/* Stage 3 hearing (src/perception.h perception_hears_shot): the last shot of the player (index 0) and of each actor slot (index slot + 1) as (tick << 3 | firing noise), 0 = none; the newest tick + 1.
 * Runtime only, 136 B. A heard shot counts for PERCEPTION_NOISE_TICKS (OpenCE's 30 tick unit effect, ai.c:262), which covers the 8 tick visit of sense().
 * Compiled in only with PERCEPTION_ON (the campaign image; the MP ELF and a PERCEPTION_ON=0 build carry none of this: no BSS, no text, no call). */
#if PERCEPTION_ON
static uint32_t shot_noise[GP_MAX_ACTORS + 1];
static uint32_t shot_noise_last;
void gameplay_note_shot(gameplay_t *g, int owner, unsigned volume) {
    if (owner < -1 || owner >= GP_MAX_ACTORS || volume == PERCEPTION_NOISE_SILENT || volume > PERCEPTION_NOISE_QUIET) return;
    shot_noise[owner + 1] = (g->tick << 3) | volume;
    shot_noise_last = g->tick + 1u;
}
static void shot_noise_reset(void) { dce_memset(shot_noise, 0, sizeof(shot_noise)); shot_noise_last = 0; }
static void shot_noise_forget(int slot) { shot_noise[slot + 1] = 0; }
#else
#define shot_noise_reset() ((void)0)
#define shot_noise_forget(slot) ((void)0)
#endif
static void perception_reset(void) { for (int i = 0; i < GP_MAX_ACTORS; i++) { percep_target[i] = PERCEPTION_NO_TARGET; percep_aware[i] = 0.0f; } shot_noise_reset(); }
/* A slot changes owner (spawn, suspend, despawn): its own clock goes, and so does every other actor's clock that was running on it as the target. */
static void perception_forget(int slot) {
    percep_target[slot] = PERCEPTION_NO_TARGET; percep_aware[slot] = 0.0f; shot_noise_forget(slot);
    for (int i = 0; i < GP_MAX_ACTORS; i++) if (percep_target[i] == slot) { percep_target[i] = PERCEPTION_NO_TARGET; percep_aware[i] = 0.0f; }
}
/* #473 F-SKULLBASHER: bit n = projectile slot n holds a SKULL grenade (see gameplay_set_skulls); 8 B of module state, never saved. area_skull: detonate's blast is a skull one (area_damage reads it). */
static uint64_t skull_nades;
static int area_skull;
_Static_assert(GP_MAX_PROJECTILES <= 64, "skull_nades is one bit a projectile slot");

void gameplay_init(gameplay_t *g, unsigned difficulty, uint32_t seed) {
    perception_reset();
    gameplay_aifire_reset();
    unstick_clear();   /* #256 */
    mp_match = NULL;   /* every level start (campaign_begin_state) ends any match; a match sets its hook after this (gameplay.h gameplay_mp_set) */
    gameplay_persistent_t *pool = g->persistent;
    uint16_t cap = g->persistent_cap;
    if (!pool) { pool = calloc(GP_DEFAULT_PERSISTENT, sizeof(*pool)); cap = pool ? GP_DEFAULT_PERSISTENT : 0; }   /* no pool: an Alpha map or a host test */
    else dce_memset(pool, 0, (size_t)cap * sizeof(*pool));
    dce_memset(g, 0, sizeof(*g));
    g->persistent = pool; g->persistent_cap = cap;
    for (unsigned f = 0; f < GP_FACTIONS; f++) g->friend_mask[f] = (uint8_t)(1u << f);   /* game_allegiance_initialize_for_new_map: only the diagonal is friendly */
    gameplay_set_allegiance(g, GP_PLAYER, GP_HUMAN, 1);   /* DC departure: the player and the marines start as friends (every mission script's first call is ai_allegiance player human; FIREFIGHT / OUTPOST have no script) */
    g->player.health = g->player.shield = 100.0f;
    g->player.shield_damage_timer = -1;
    g->difficulty = difficulty > 3 ? 3 : (uint8_t)difficulty;
    g->rng = seed ? seed : 0x9e3779b9u;
}

/* cutscene/cinematics.c:196 cinematic_start -> projectiles_delete_all: nothing in flight survives into the scene */
void gameplay_projectiles_delete_all(gameplay_t *g) {
    dce_memset(g->projectiles, 0, sizeof(g->projectiles));
    skull_nades = 0;
}

void gameplay_clear_actors(gameplay_t *g) {
    for (int i = 0; i < GP_MAX_ACTORS; i++)
        if (g->actors[i].occupied) remember(g, &g->actors[i]);
    dce_memset(g->actors, 0, sizeof(g->actors));
    dce_memset(g->pickups, 0, sizeof(g->pickups));
    dce_memset(g->projectiles, 0, sizeof(g->projectiles));
    skull_nades = 0;
    g->accumulator = 0.0f;
}

void gameplay_suspend_actor(gameplay_t *g, int slot) {
    if (slot < 0 || slot >= GP_MAX_ACTORS || !g->actors[slot].occupied) return;
    remember(g, &g->actors[slot]);
    g->actors[slot].occupied = 0;
    perception_forget(slot);
    for (int i = 0; i < GP_MAX_ACTORS; i++)
        if (g->actors[i].target == slot) { g->actors[i].target = -2; g->actors[i].last_seen = 0; }
}

void gameplay_forget_actor(gameplay_t *g, uint32_t id) {
    if (id == GP_INVALID_ID) return;
    for (int i = 0; i < GP_MAX_ACTORS; i++)
        if (g->actors[i].occupied && g->actors[i].id == id) gameplay_suspend_actor(g, i);
    for (int i = 0; i < g->persistent_count; i++)
        if (g->persistent[i].id == id) g->persistent[i].id = GP_INVALID_ID;
}

static uint8_t bombard_miss[GP_MAX_ACTORS];   /* the miss direction of the burst, eighths of a turn; 0x80: this gunner's firing variant bombards */
int gameplay_spawn(gameplay_t *g, uint32_t id, uint16_t encounter,
                   uint32_t model_tag, uint8_t kind, uint8_t faction,
                   const float pos[3], float yaw) {
    if (id == GP_INVALID_ID || !valid_pos(pos) || !finite_float(yaw) ||
        kind > GP_KIND_LAST || faction >= GP_PLAYER) return GP_SPAWN_INVALID;   /* no actor is on the player's team */
    int slot = -1, record = -1, free_record = -1;
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        gameplay_actor_t *a = &g->actors[i];
        if (a->occupied && a->id == id) return a->state == GP_DEAD ? GP_SPAWN_DEAD : i;
        if (slot < 0 && (!a->occupied || gameplay_actor_death_done(a))) slot = i;
    }
    for (int i = 0; i < g->persistent_count; i++) {
        if (g->persistent[i].id == id) { record = i; break; }
        if (g->persistent[i].id == GP_INVALID_ID && free_record < 0) free_record = i;
    }
    if (record >= 0 && g->persistent[record].dead) return GP_SPAWN_DEAD;
    if (slot < 0 || (record < 0 && free_record < 0 && g->persistent_count >= g->persistent_cap)) return GP_SPAWN_FULL;
    gameplay_actor_t *a = &g->actors[slot];
    bombard_miss[slot] = 0;   /* a reused slot: no stale 0x80 */
    dce_memset(a, 0, sizeof(*a));
#if !DCE_MULTIPLAYER
    dce_memset(&gp_rate[slot], 0, sizeof(gp_rate[slot]));   /* F-AI-RATE-TIER: a reused slot starts NEAR with no keys */
#endif
    perception_forget(slot);
    unstick_forget(slot);   /* #348 */
    actor_speed_scale[slot] = actor_clip_speed[slot] = 0.0f;   /* a fresh unit walks at its kind's speed */
    dce_memset(&g->gren[slot], 0, sizeof(g->gren[slot]));
    g->dive[slot].kind = g->dive[slot].age = 0;
    dce_memset(g->knock_actor[slot], 0, sizeof(g->knock_actor[slot]));
    actor_aim_scale[slot][0] = actor_aim_scale[slot][1] = 0.0f;   /* ... and aims with its own error */
#if GP_ACTOR_CAMO
    g->actor_camo[slot] = 0.0f; g->actor_camo_on[slot] = 0;   /* #140: no camouflage until gameplay_set_actor_variant reads the variant's flag */
#endif
    a->occupied = 1; a->id = id; a->encounter = encounter; a->model_tag = model_tag;
    a->variant_tag = GP_INVALID_ID; a->kind = kind; a->faction = faction;
    a->target = -2; a->yaw = yaw; a->radius = 0.18f; a->height = 0.60f;
    a->prefer = GP_PREFER_NONE;
    a->body_decay_timer = a->shield_decay_timer = -1;
    a->soft_age = a->hard_age = GP_AGE_NONE;
    a->death_duration = GP_DEATH_DURATION_DEFAULT;
    a->death_source = a->ping_source = GP_TARGET_NONE;
    a->anim.base.anim = a->anim.overlay.anim = a->anim.blend.prev_anim = -1;
    const kind_def_t *kd = kind_def(kind);
    a->weapon = kind == GP_CREW || (kd && !kd->armed) ? GP_NO_WEAPON : GP_WEAPON_UNKNOWN;   /* the caller sets the variant's weapon */
    a->grenade_type = GP_NO_WEAPON;
    a->ai_trigger = WPN_NO_TRIGGER;
    a->health = actor_max_body_health(kind);
    if (kind == GP_GRUNT) { a->height = 0.38f; a->radius = 0.16f; }
    if (kind == GP_JACKAL) { a->shield = 35.0f; }
    if (kind == GP_ELITE) { a->shield = 70.0f; a->height = 0.72f; }
    if (kind == GP_HUNTER) { a->height = 0.90f; a->radius = 0.28f; }
    if (kd) { a->shield = kd->shield; a->height = kd->height; a->radius = kd->radius; }
    a->max_body = a->health; a->max_shield = a->shield;   /* the old kind numbers until gameplay_set_actor_variant links the variant row */
    a->fire_target = -2;
    /* a10 biped tags, autoaim_width at 0x458: elite .07, grunt .07, cyborg .08, marine .06. Jackal/crew/hunter not read: radius. */
    a->autoaim_width = kd ? kd->autoaim : kind == GP_ELITE || kind == GP_GRUNT ? 0.07f : kind == GP_MARINE ? 0.06f : a->radius;
    /* a10 biped tags, unit flags at 0x17c (tools/assets/halotags.py, Biped "unit flags"): elite 0x440000, grunt 0x40000, marine_armored
     * 0x1840000, cyborg 0x448008, crewman 0x40000, pilot 0x40000. None sets bit 19 (inconsequential) or bit 21 (ignored by autoaiming), so
     * every a10 actor gets 0. Only the cinematic wounded marines (0x100200, special) differ and they are not hostile. A biped tag that does
     * set them would set aim_flags here. The Flood, sentinel and monitor kinds read theirs from the tags (kind_defs): the infection form is inconsequential. */
    a->aim_flags = kd ? kd->aim_flags : 0;
    dce_memcpy(a->pos, pos, sizeof(a->pos));
    if (record >= 0) {
        gameplay_persistent_t *p = &g->persistent[record];
        dce_memcpy(a->pos, p->pos, sizeof(a->pos));
        a->yaw = p->yaw; a->health = p->health; a->shield = p->shield;
        a->waypoint = p->waypoint;
        a->from_record = 1;
    } else {
        record = free_record >= 0 ? free_record : g->persistent_count++;
        g->persistent[record].id = id;
    }
    a->persist = (uint16_t)record;
    /* Opening shots are staggered by the first burst delay (ai_fire.h, actor_combat.c:648): an encounter that wakes up has no instant volley. */
    remember(g, a);
    return slot;
}

int gameplay_set_waypoints(gameplay_t *g, int slot, const float (*points)[3], unsigned count) {
    if (slot < 0 || slot >= GP_MAX_ACTORS || !g->actors[slot].occupied ||
        count > GP_MAX_WAYPOINTS || (count && !points)) return 0;
    for (unsigned i = 0; i < count; i++) if (!valid_pos(points[i])) return 0;
    gameplay_actor_t *a = &g->actors[slot];
    if (count) dce_memcpy(a->waypoints, points, count * sizeof(*points));
    if (a->waypoint_count) a->waypoint = 0; /* New orders restart an existing route. */
    if (a->waypoint > count) a->waypoint = (uint8_t)count;
    a->waypoint_count = (uint8_t)count;
    remember(g, a);
    return 1;
}

/* ai_enemies_endanger_player(FALSE) reduced to the port's actor awareness: OpenCE walks the enemies' props of the player (visible in the
 * last 90 ticks, or nearer than 4 wu, or targeted and acknowledged). An actor with `target == -1` and sight memory is the port's version. */
int gameplay_enemies_endanger_player(const gameplay_t *g) {
    if (g->player.dead) return 0;
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        const gameplay_actor_t *a = &g->actors[i];
        if (!a->occupied || a->state == GP_DEAD || !hostile(g, a->faction, GP_PLAYER_FACTION)) continue;
        if ((a->target == -1 && a->last_seen > 0.0f) || distance2(a->pos, g->player_pos) < 16.0f) return 1;
    }
    return 0;
}

/* dangerous_projectiles_near_player: any projectile object at all (projectiles.c:453). any_unit_is_dangerous: a unit in its dying
 * animation (units.c:2331; the dying time is the actor's death_duration, the death clip's length once level.c sets it, one second
 * before that: hypothesis) or throwing a grenade (the grenade is a projectile from the release, which the first test covers). */
int gameplay_danger_near_player(const gameplay_t *g) {
    for (int i = 0; i < GP_MAX_PROJECTILES; i++)
        if (g->projectiles[i].active) return 1;
    for (int i = 0; i < GP_MAX_ACTORS; i++)
        if (g->actors[i].occupied && gameplay_actor_dying(&g->actors[i])) return 1;
    return 0;
}

/* dangerous_projectiles_near_player alone (game.c:595 game_safe_to_speak tests it and the player's death, not the dying units). */
int gameplay_projectiles_near_player(const gameplay_t *g) {
    for (int i = 0; i < GP_MAX_PROJECTILES; i++)
        if (g->projectiles[i].active) return 1;
    return 0;
}

int gameplay_living_count(const gameplay_t *g, uint16_t encounter) {
    int count = 0;
    for (int i = 0; i < GP_MAX_ACTORS; i++)
        count += g->actors[i].occupied && g->actors[i].encounter == encounter && g->actors[i].state != GP_DEAD;
    return count;
}

/* Unit travel direction of `in` (units.c:7153 normalize2d keeps the vector; the 3D unit vector is stored): zero for a null or zero vector. */
static void unit_dir(const float in[3], float out[3]) {
    float l2 = in && valid_pos(in) ? length2(in) : 0.0f;
    if (l2 < 1.0e-12f) { out[0] = out[1] = out[2] = 0.0f; return; }
    float inv = shz_inv_sqrtf(l2);
    out[0] = in[0] * inv; out[1] = in[1] * inv; out[2] = in[2] * inv;
}

static uint8_t resolve_part(unsigned part) { return part < GP_PART_COUNT ? (uint8_t)part : GP_PART_GUT; }   /* NONE -> 0 (units.c:6624) */

/* The kill, recorded before GP_EVENT_ACTOR_DEAD (units.c unit_damage_aftermath: unit_ping_animation runs before unit_died). hit NULL is
 * a scripted kill: OpenCE's unit_kill / actor_kill set the act-of-god bit and objects_update (damage.c:1999) deals the falling-damage
 * effect with kill_instantly and a zeroed damage_data, so no direction (angle 0: BACK), body_part NONE (gut). */
static void record_death(gameplay_actor_t *a, const gameplay_hit_t *hit, int shield_depleted) {
    unit_dir(hit ? hit->dir : NULL, a->death_dir);
    a->death_kind = hit && hit->kind <= GP_HIT_SCRIPTED ? hit->kind : GP_HIT_SCRIPTED;
    a->death_part = resolve_part(hit ? hit->part : GP_PART_UNKNOWN);
    a->death_flags = hit ? hit->flags : 0;
    a->death_source = hit ? hit->source : GP_TARGET_NONE;
    a->death_side = (uint8_t)gameplay_damage_side(a->death_dir, a->yaw);
    /* units.c:6578-6596: a killed unit is a hard kill only with a hard_death_threshold and more current body damage than it; then :6582
     * unit_ping_animation applies force_hard_ping AFTER the killed branch, so a lethal hit whose damage flags carry the shield depletion or
     * force_hard_ping (UNIT_DAMAGE_AFTERMATH_ANIMATION_FLAGS_MASK :771, animation_flag :7141) is a hard kill too. A scripted kill (hit NULL) has
     * no such flags here (HYPOTHESIS: damage.c kill_instantly may still deplete a shield, not traced; unchanged). */
    int forced = hit && (shield_depleted || (hit->flags & GP_HITF_FORCE_HARD));
    a->death_hard = (a->hard_death > 0.0f && a->current_body_damage > a->hard_death) || forced;
    a->ping_kind = GP_PING_NONE;
    a->soft_age = a->hard_age = GP_AGE_NONE;
}

void gameplay_remove_encounter(gameplay_t *g, uint16_t encounter, int killed) {
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        gameplay_actor_t *a = &g->actors[i];
        if (!a->occupied || a->encounter != encounter) continue;
        if (killed) { a->health = a->shield = 0.0f; a->state = GP_DEAD; record_death(a, NULL, 0); }
        remember(g, a); a->occupied = 0;
        perception_forget((int)(a - g->actors));
    }
}

unsigned gameplay_take_events(gameplay_t *g) {
    unsigned events = g->events;
    g->events = 0;
    return events;
}

/* ---- difficulty tables, vitality and the one damage chain (OpenCE objects/damage.c; weapons.bin v4 through weapon.c's wpn_* readers) ---- */
#define GP_EPSILON 1.0e-4f                         /* _real_epsilon (damage.c:931) */
#define GP_DMGF_ONLY_HURTS_SHIELDS (1u << 6)       /* damage.c _damage_only_hurts_shields_bit */
#define GP_DMGF_SKIPS_SHIELDS (1u << 9)            /* _damage_skips_shields_bit */
#define GP_RES_ALWAYS_SHIELDS_FRIENDLY (1u << 2)   /* _damage_resistance_always_shields_friendly_damage_bit */
#define GP_RES_TAKES_BODY_FOR_CHILDREN (1u << 1)   /* CE fidelity F: _damage_resistance_takes_body_damage_for_children_bit (== vehicle.h DCVH_RESIST_*) */
#define GP_RES_CHILDREN_TAKE_AREA (1u << 3)        /* _damage_resistance_children_take_area_damage_bit (damage.c:2623) */
#define GP_RES_ONLY_HURT_BY_EXPLOSIVES (1u << 5)   /* :1826 */
#define GP_RES_ONLY_HURT_WHILE_OCCUPIED (1u << 6)  /* :1179 */
#define GP_RES_PARENT_NEVER_TAKES_BODY (1u << 4)   /* CE fidelity F: _damage_resistance_parent_never_takes_body_damage_for_us_bit (damage.c:1585) */
#define GP_DMGF_DETONATES_EXPLOSIVES (1u << 5)     /* CE fidelity F: _damage_detonates_explosives_bit (damage.c:1842, the vehicles `only damaged by explosives`) */
#define GP_LEGACY_STUN 4.0f                        /* seconds: the old fixed recharge delay, used only without the cyborg table */
#define GP_PLAYER_MELEE_REACH 0.8f                 /* units.c:9081-9169: the length of the melee fan's centre ray, wu */
#define GP_LEGACY_RECHARGE (1.0f / 120.0f)         /* per tick: the old flat 25 percent a second (= the cyborg's, 4 s) */
#ifndef GP_HEADSHOT_EXTENT
#define GP_HEADSHOT_EXTENT 0   /* 0: the head is where the baked height bands put it (what a ray from that side hits first); 1: anywhere in the head material's vertical extent */
#endif

/* One damage, as damage.c's object_cause_damage sees it. */
typedef struct {
    float amount;                 /* the rolled damage ((1 - s) * minimum + random * s, damage.c:1487), before any modifier */
    int attacker;                 /* the owner object: -1 the player, an actor slot, GP_TARGET_NONE nobody (falling, scripts) */
    uint8_t attacker_faction;     /* the owner team: GP_NEUTRAL = none (damage.c:1526 `owner_team_index != NONE`) */
    uint8_t slot;                 /* WPN_DAMAGE_*: which of the projectile's four damage effects `proj` stands for */
    uint8_t weapon;               /* _damage_from_weapon_bit: projectile impact and attached detonation damage, not an area blast */
    uint8_t falling;              /* damage.c:842: falling damage on the player skips the friend vitality / shield rows */
    uint8_t raw;                  /* no collision materials (scripted and API damage) */
    uint8_t has_z;                /* point_z is the world height of the hit (a body hit); else the indirect damage material */
#if DCE_MULTIPLAYER
    uint8_t player_backstab;      /* host-verified human melee; uses existing padding, no resident state */
#endif
#if WPN_H2_KINDS
    uint8_t melee_cam;            /* a Halo 2 kind's melee blow: its camera row + 1 (0: none) */
#endif
    const wpn_projectile_def_t *proj;
    const wpn_damage_def_t *def;  /* a damage effect named directly (the player's melee jpt!): else `proj`'s damage for `slot` */
    float point_z;
    const float *dir;             /* travel direction of the damage: the side of the body it arrives from */
    float scale;                  /* area blasts: the falloff scale (rumble); 0: 1 */
    uint8_t area;                 /* CE fidelity F: _damage_area_of_effect_bit (area_damage): no parents walk, no vehicle pass-through (damage.c:1535, :1588) */
    uint8_t bypass;               /* CE fidelity F: _damage_bypasses_shields_bit (the pass-through to an AI driver, damage.c:1628) */
    uint8_t no_route;             /* CE fidelity F: already the vehicle's share (a pass-through): not walked to the parent again */
    const float *point;           /* the hit on the actor's capsule (a shot or a blow): the per-shot mesh test starts here (body_test); NULL: the bands */
    uint8_t scaled;               /* a script's effect on the player: its cyborg material modifiers (damage.c:923, :1222; only_hurts_shields :1824 is body_scale 0) */
    float shield_scale, body_scale;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
    uint8_t native_authorized, native_kill;
#endif
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
} dmg_t;
#if WPN_H2_KINDS
/* The Halo 2 camera row a damage plays on the player: a melee blow's, else a shot's or a stuck
 * blast's (an area blast plays its own, level.c h2_camera_blast) */
static unsigned hit_cam_row(const dmg_t *d) {
    if (d->melee_cam) return d->melee_cam - 1u;
    if (d->slot != WPN_DAMAGE_IMPACT && d->slot != WPN_DAMAGE_ATTACHED) return WPN_H2_CAM_NONE;
    return weapon_h2_cam_hit(d->proj, d->slot);
}
#endif
static int vehicle_cause_damage(gameplay_t *g, int vehicle, const dmg_t *d, const gameplay_hit_t *hit, const gameplay_world_t *world);
static void vehicle_death_blast(gameplay_t *g, int vehicle, const gameplay_vehicle_info_t *vi, const gameplay_world_t *world);   /* below, with area_damage */
static int (*media_fn)(void *user, const float from[3], const float to[3], float *fraction, float normal[3]);   /* gameplay.h gameplay_set_media, NULL none */
static const gameplay_vehicle_ops_t *vehicle_ops;   /* CE fidelity F (gameplay.h gameplay_set_vehicle_ops): the vehicles in the combat world, NULL none */
#if DCE_MULTIPLAYER
/* The shooter whose damage destroyed a prop: its blast's owner. */
static int prop_attacker = GP_TARGET_NONE;
#endif

#if DCE_MULTIPLAYER
/* OpenCE objects/damage.c object_damage_aftermath (899219cc :1050-1065): direction.k += 0.45, normalize3d, instantaneous_acceleration x the object's
 * acceleration scale x 1/30; units/bipeds.c biped_accelerate (:1628-1652): half for a living biped, added to all three velocity axes, airborne and slipping.
 * So the horizontal part is OpenCE's too. Local storage is wu/s, remote knock_actor is wu/tick. No allocation.
 * The campaign keeps its existing damage/mover behavior. */
static void human_damage_knock(float into[3], const float pos[3], const float source[3],
        const dmg_t *d, const wpn_damage_def_t *def, int alive, float units) {
    shz_vec3_t dir;
    if (d->dir && valid_pos(d->dir)) dir = shz_vec3_init(d->dir[0], d->dir[1], d->dir[2]);
    else {
        dir = shz_vec3_sub(shz_vec3_init(pos[0], pos[1], pos[2]), shz_vec3_init(source[0], source[1], source[2]));
        const float length2 = shz_vec3_dot(dir, dir);
        dir = length2 > 1e-8f ? shz_vec3_scale(dir, shz_inv_sqrtf(length2)) : shz_vec3_init(0, 0, 0);
    }
    dir.z += 0.45f;
    const float length2 = shz_vec3_dot(dir, dir);
    if (length2 <= 1e-8f) return;
    const float scale = def->instantaneous_acceleration * GP_PLAYER_ACCELERATION_SCALE * (alive ? 0.5f : 1.0f) * units;
    dir = shz_vec3_scale(dir, shz_inv_sqrtf(length2) * scale);
    into[0] += dir.x; into[1] += dir.y; into[2] += dir.z;
}
#endif

static void cause_damage(gameplay_t *g, int body, const dmg_t *d, const gameplay_hit_t *hit, const float source[3],
                         uint32_t rumble_source, const gameplay_world_t *world);

static int combat_tables = 1;

void gameplay_set_combat_tables(int enable) { combat_tables = enable != 0; }

/* The v4 data is in use: switched on (the default) and a weapons.bin has been loaded. */
static int tables_on(void) { return combat_tables && weapon_defs_loaded(); }

/* game_difficulty_get_team_value (game_globals.c:203) for a team that is / is not an enemy of the player; 1.0 without the tables. */
static float team_row(const gameplay_t *g, unsigned row, int enemy) {
    return tables_on() ? wpn_difficulty_team(row, g->difficulty, enemy) : 1.0f;
}

/* The player's team is GP_PLAYER (game team 1; the marines are GP_HUMAN, team 2, friends of the player at the start). A faction reads the enemy rows of the difficulty tables when game_team_is_enemy says
 * so (damage.c:1527 game_team_is_enemy(owner team, _game_team_player)): the sentinels, once no script has allied them with the player, do. */
static int enemy_of_player(const gameplay_t *g, unsigned faction) { return hostile(g, faction, GP_PLAYER_FACTION); }

/* The collision body (materials, head, bands, shield stun and recharge) of a linked actor. */
/* FIREFIGHT / OUTPOST (Halo: DCE DEPARTURE): an actor the level names (its bots) takes the PLAYER's body for its resistance (gameplay_set_spartan_actors). The bots stand in for
 * Spartans on stand-in actors (marine_armored on b30, floodcombat_human on the Flood hosts, whose shield vitality is 0: their shields could never come back, hardware boot 2026-10-25).
 * With the cyborg's body they recharge as OpenCE recharges any unit (damage.c:2096-2136 object_damage_update: the stun, then the collision model's recharge velocity x the friend
 * recharge row), with the cyborg's maxima (75 / 75 before the friend rows), shield stun and materials. NULL: every actor its own body (the campaign). */
static int (*spartan_actor_fn)(const gameplay_actor_t *a);
void gameplay_set_spartan_actors(int (*fn)(const gameplay_actor_t *a)) { spartan_actor_fn = fn; }
static const wpn_body_t *actor_body(const gameplay_actor_t *a) {
    if (a->vlink != GP_VLINK_LINKED || !tables_on()) return NULL;
    if (spartan_actor_fn && spartan_actor_fn(a)) { const wpn_body_t *c = wpn_player_body(); if (c) return c; }
    const wpn_ai_fire_t *f = wpn_ai_fire_at(a->variant);
    return f ? wpn_body_at(f->body) : NULL;
}
static float actor_height_now(const gameplay_actor_t *a);   /* J2a: the crouching height while crouched (below) */
static float shot_top_now(const gameplay_actor_t *a);   /* the model-tall shot capsule ("The shot volume", below) */
static void berserk_from_damage(gameplay_actor_t *a);       /* H2 (below) */

/* J2a's per-actor state lives in what was padding: the struct, its copies (gameplay_copy, the checkpoint) and the VMU save (save_actor_t) are unchanged. */
_Static_assert(sizeof(gameplay_actor_t) == 424, "gameplay_actor_t size (J2a uses its padding)");
_Static_assert(offsetof(gameplay_actor_t, dcrouch) == 89 && offsetof(gameplay_actor_t, dcrouch_timer) == 106 &&
               offsetof(gameplay_actor_t, dcrouch_yaw) == 265, "the J2a fields sit in the former padding");

#if WPN_H2_KINDS
static struct { float recharge, stun, body_recharge, body_stun; } arena_vitals;   /* #530: set only on a Halo 2 arena (gameplay_set_arena_vitals); 0 = the weapons.bin body record's own numbers */
void gameplay_set_arena_vitals(float shield_recharge_per_tick, float shield_stun_seconds, float body_recharge_per_tick, float body_stun_seconds) {
    arena_vitals.recharge = shield_recharge_per_tick; arena_vitals.stun = shield_stun_seconds; arena_vitals.body_recharge = body_recharge_per_tick; arena_vitals.body_stun = body_stun_seconds;
}
/* #530 a Halo 2 arena's body regeneration (damage.cpp function_d5de0, the body half: once body_stun_ticks run out the body gains the damage info's rate a second up to the
 * full body; the stun starts on any body damage, the Spartan's body stun threshold +0x2C being 0, damage.cpp line 1817). Ticks per actor slot, the player at GP_MAX_ACTORS;
 * nothing while body_recharge is 0 (a Halo CE map). */
static uint16_t body_stun_ticks[GP_MAX_ACTORS + 1];
static void body_stun_start(int slot) { if (arena_vitals.body_recharge > 0.0f) body_stun_ticks[slot] = (uint16_t)(arena_vitals.body_stun * 30.0f); }
/* one tick of a body; health is out of `full` (100 for the player's percent, max_body for an actor); row: the team's recharge row, as the shield's */
static float body_regen(int slot, float health, float full, float row) {
    if (!(arena_vitals.body_recharge > 0.0f)) return health;
    if (!(health > 0.0f) || health >= full) { body_stun_ticks[slot] = 0; return health; }   /* dead or full: a new life (spawn, respawn, guest proxy) starts with no wait, as the decomp's new object */
    if (body_stun_ticks[slot]) { body_stun_ticks[slot]--; return health; }
    return shz_fminf(health + arena_vitals.body_recharge * row * full, full);
}
#define SHIELD_RECHARGE(c, legacy) (arena_vitals.recharge > 0.0f ? arena_vitals.recharge : (c) ? (c)->shield_recharge_velocity : (legacy))
#define SHIELD_STUN(c, legacy) (arena_vitals.recharge > 0.0f ? arena_vitals.stun : (c) ? (c)->shield_stun_time : (legacy))
#define ACTOR_SHIELD_RECHARGE(b) (arena_vitals.recharge > 0.0f ? arena_vitals.recharge : (b)->shield_recharge_velocity)
#else
#define SHIELD_RECHARGE(c, legacy) ((c) ? (c)->shield_recharge_velocity : (legacy))
#define SHIELD_STUN(c, legacy) ((c) ? (c)->shield_stun_time : (legacy))
#define ACTOR_SHIELD_RECHARGE(b) ((b)->shield_recharge_velocity)
#endif

/* damage.c:455-479 the player's maximum body / shield: the cyborg 75 / 75 (or gameplay_set_player_max) x the friend vitality / shield
 * rows; falling damage skips the rows (damage.c:842-847, :1186-1191). A player without a shield (the a10 tutorial) has 0. */
static void player_pools(const gameplay_t *g, int falling, float *body, float *shield) {
    const gameplay_player_t *p = &g->player;
    const wpn_body_t *c = tables_on() ? wpn_player_body() : NULL;
    float b = p->max_set ? p->max_body : c ? c->max_body : 100.0f;
    float s = p->max_set ? p->max_shield : c ? c->max_shield : 100.0f;
    if (!falling) { b *= team_row(g, WPN_DIFF_ENEMY_VITALITY, 0); s *= team_row(g, WPN_DIFF_ENEMY_SHIELD, 0); }
    *body = b; *shield = p->shield_off ? 0.0f : s;
}

void gameplay_player_pools(const gameplay_t *g, float *body, float *shield) { player_pools(g, 0, body, shield); }

int gameplay_set_player_max(gameplay_t *g, float body, float shield) {
    if (body == -1.0f && shield == -1.0f) {   /* back to the default: the cyborg of weapons.bin */
        g->player.max_body = g->player.max_shield = 0.0f; g->player.max_set = 0;
        g->player.shield_off = 0;
        return 1;
    }
    if (!finite_float(body) || !finite_float(shield) || body < 0.0f || shield < 0.0f) return 0;
    g->player.max_body = body; g->player.max_shield = shield; g->player.max_set = 1;
    g->player.shield_off = shield <= 0.0f;
    return 1;
}

void gameplay_damage_player(gameplay_t *g, float damage, const gameplay_world_t *world) {
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    dmg_t d = { .scale = 1.0f, .amount = damage, .attacker = GP_TARGET_NONE, .falling = 1, .raw = 1 };
#else /* POC-ONLY BASELINE */
    dmg_t d = { .amount = damage, .attacker = GP_TARGET_NONE, .falling = 1, .raw = 1 };
#endif /* POC-ONLY END */
    cause_damage(g, -1, &d, NULL, NULL, GP_INVALID_ID, world);
}

/* object_cause_damage of a non-falling effect from a script: the pools keep the friend rows (damage.c:842 tests the falling category), no causer, so no friendly bit. */
void gameplay_damage_player_scaled(gameplay_t *g, float damage, float shield_scale, float body_scale, const gameplay_world_t *world) {
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    dmg_t d = { .scale = 1.0f, .amount = damage, .attacker = GP_TARGET_NONE, .raw = 1, .scaled = 1, .shield_scale = shield_scale, .body_scale = body_scale };
#else /* POC-ONLY BASELINE */
    dmg_t d = { .amount = damage, .attacker = GP_TARGET_NONE, .raw = 1, .scaled = 1, .shield_scale = shield_scale, .body_scale = body_scale };
#endif /* POC-ONLY END */
    cause_damage(g, -1, &d, NULL, NULL, GP_INVALID_ID, world);
}

unsigned gameplay_damage_side(const float dir[3], float yaw) {
    if (!dir || !valid_pos(dir) || !finite_float(yaw)) return GP_SIDE_BACK;
    shz_vec2_t d = shz_vec2_init(dir[0], dir[1]);
    if (shz_vec2_magnitude_sqr(d) < 1.0e-12f) return GP_SIDE_BACK;   /* direction_valid FALSE: the angle stays 0 (units.c:7151) */
    shz_sincos_t sc = shz_sincosf(yaw);
    shz_vec2_t forward = shz_vec2_init(sc.cos, sc.sin);
    d = shz_vec2_normalize(d);
    /* signed_angle_between_vectors2d(damage direction, forward) (real_math.c:2158): acos(dot), negated when the cross product is
     * negative, which is atan2(cross, dot) for unit vectors */
    float angle = shz_atan2f(shz_vec2_cross(d, forward), shz_vec2_dot(d, forward));
    float magnitude = shz_fabsf(angle);
    if (magnitude < GP_SIDE_REAR_CONE) return GP_SIDE_BACK;
    if (magnitude > GP_SIDE_FRONT_CONE) return GP_SIDE_FRONT;
    return angle > 0.0f ? GP_SIDE_LEFT : GP_SIDE_RIGHT;
}

unsigned gameplay_weapon_drop_delay(gameplay_t *g, unsigned frame_count, int instant) {
    if (instant) return 0;
    unsigned quarter = frame_count >> 2, upper = (frame_count >> 1) + quarter;
    /* random_range(quarter, upper): the end is taken as exclusive (HYPOTHESIS: random_range's definition is not in the source tree;
     * ai/actors.c:2461 calls it as random_range(lo, hi + 1) for an inclusive bound) */
    unsigned delay = upper > quarter ? quarter + random_next(g) % (upper - quarter) : quarter;
    return delay < 1u ? 1u : delay;
}

int gameplay_actor_dying(const gameplay_actor_t *a) { return a->state == GP_DEAD && a->death_age < a->death_duration; }
int gameplay_actor_death_done(const gameplay_actor_t *a) { return a->state == GP_DEAD && a->death_age > a->death_duration; }

int gameplay_set_actor_thresholds(gameplay_t *g, int slot, float soft, float hard, float hard_death, unsigned hard_interrupt_ticks, unsigned flags) {
    if (slot < 0 || slot >= GP_MAX_ACTORS || !g->actors[slot].occupied) return 0;
    if (!finite_float(soft) || !finite_float(hard) || !finite_float(hard_death) || soft < 0.0f || hard < 0.0f || hard_death < 0.0f) return 0;
    gameplay_actor_t *a = &g->actors[slot];
    a->soft_ping = soft; a->hard_ping = hard; a->hard_death = hard_death;
    a->hard_interrupt = (uint8_t)(hard_interrupt_ticks > 254u ? 254u : hard_interrupt_ticks);   /* 255 is the "no ping runs" age */
    a->ping_flags = (uint8_t)flags;
    a->ping_enabled = 1;
    return 1;
}

int gameplay_set_actor_soft_interrupt(gameplay_t *g, int slot, unsigned ticks) {
    if (slot < 0 || slot >= GP_MAX_ACTORS || !g->actors[slot].occupied) return 0;
    g->actors[slot].soft_interrupt = (uint8_t)(ticks > 254u ? 254u : ticks);
    return 1;
}

void gameplay_ping_finished(gameplay_t *g, int slot, unsigned kind) {
    if (slot < 0 || slot >= GP_MAX_ACTORS || !g->actors[slot].occupied) return;
    gameplay_actor_t *a = &g->actors[slot];
    if (kind == GP_PING_SOFT) a->soft_age = GP_AGE_NONE;
    else if (kind == GP_PING_HARD) a->hard_age = GP_AGE_NONE;
    else return;
    if (a->ping_kind == kind) a->ping_kind = GP_PING_NONE;
}

int gameplay_set_death_duration(gameplay_t *g, int slot, float seconds) {
    if (slot < 0 || slot >= GP_MAX_ACTORS || !g->actors[slot].occupied || !finite_float(seconds) || seconds < 0.0f) return 0;
    g->actors[slot].death_duration = seconds;
    return 1;
}

/* Per tick, before anything else: objects/damage.c:2145 object_damage_update. The decay timer counts ticks since the last hit
 * (a hit sets it to 0); once it is >= 0 current damage falls 1/60 per tick, recent damage after 60 ticks; both zero: stops (NONE).
 * The shield side keeps only the current damage (the ping rule reads no recent shield damage). The ping ages count too. */
static void tick_damage(gameplay_actor_t *a) {
    if (a->body_decay_timer >= 0) {
        if (a->body_decay_timer < INT16_MAX) a->body_decay_timer++;
        a->current_body_damage -= GP_DAMAGE_DECAY;
        if (a->body_decay_timer >= GP_RECENT_DECAY_TICKS) a->recent_body_damage -= GP_DAMAGE_DECAY;
        a->current_body_damage = shz_fmaxf(a->current_body_damage, 0.0f);
        a->recent_body_damage = shz_fmaxf(a->recent_body_damage, 0.0f);
        if (a->current_body_damage == 0.0f && a->recent_body_damage == 0.0f) a->body_decay_timer = -1;
    }
    if (a->shield_decay_timer >= 0) {
        if (a->shield_decay_timer < INT16_MAX) a->shield_decay_timer++;
        a->current_shield_damage -= GP_DAMAGE_DECAY;
        if (a->current_shield_damage <= 0.0f) { a->current_shield_damage = 0.0f; a->shield_decay_timer = -1; }
    }
    if (a->soft_age < GP_AGE_NONE) a->soft_age++;
    if (a->hard_age < GP_AGE_NONE) a->hard_age++;
}

static void melee_end(gameplay_actor_t *a);
static int swing_is_fatal(const gameplay_actor_t *a);
static gameplay_ping_clip_fn ping_clip_query;   /* gameplay_set_ping_clip_query */
static void *ping_clip_user;
void gameplay_set_ping_clip_query(gameplay_ping_clip_fn query, void *user) { ping_clip_query = query; ping_clip_user = user; }

/* units.c:6600 unit_ping_animation for a hit that did not kill. ping: current body or shield damage over the soft threshold; hard:
 * current body damage over the hard threshold, dropped by resists_pings / ignore_hard_pings; a depleted shield or a forced hard ping
 * make both true (:6582). A soft ping is dropped while the previous one is at most soft_interrupt ticks old (:6630); a hard ping while
 * a hard ping is at most hard_interrupt ticks old (:6703 with unit_animation_state_interruptable :7965: a unit in the hard ping
 * state is not interruptable, only past the minimum interrupt ticks). Other states that refuse a ping (entering a seat, turning) are
 * the level's to veto: it just does not play the clip.
 * A hard ping and the unit's melee swing (CONFIRMED, units.c re-read 2026-10-20): unit_animation_state_interruptable (:7965-8018) lets a hard ping replace the
 * melee_attack state (:7973-7985: only a desired state other than hard_ping refuses), but a unit whose state is dying is not interruptable (:7987-7996,
 * hard_ping sorts before dying_airborne in units.h:172-174) and unit_melee_attack_begin puts the suicide striker, the carrier, in exactly that state (units.c:4431-4436,
 * melee_attack_is_fatal): the hit is dropped whole (:6697-6702 apply_animation FALSE, :6725 return), the carrier's swing and its pop go on. For the others the swing ends in the tick of the
 * ping, but only when the ping has a clip: the state change is under `animation_index != NONE` (:6797-6808; :6683 hard branch). A hit whose table entry is empty
 * (the ping clip query answers 0, e.g. b30's hunter, back / chest) changes no state, plays nothing and takes no interrupt gate: it is dropped here and the swing goes
 * on. DECIDED HERE, in the tick of the damage, not by the level's animator a frame later: the animator ran once per frame, so a swing that a hard ping without a clip
 * had flagged was ended by the next tick or not depending on how many ticks the frame held. */
static void classify_ping(gameplay_t *g, gameplay_actor_t *a, const gameplay_hit_t *hit, int shield_depleted, const gameplay_world_t *world) {
    if ((a->ai_flags & GP_AI_IMPERVIOUS) || !a->ping_enabled || (hit->flags & (GP_HITF_NO_PING | GP_HITF_SILENT))) return;   /* :7090, :7099 */
    int resists = (a->ping_flags & GP_UNIT_RESISTS_PINGS) && !(hit->flags & GP_HITF_PINGS_RESISTANT);   /* :7126 */
    int ping = a->current_body_damage > a->soft_ping || a->current_shield_damage > a->soft_ping;
    int hard = a->current_body_damage > a->hard_ping;
    if (resists || (a->ping_flags & GP_UNIT_IGNORE_HARD_PINGS)) hard = 0;
    if (shield_depleted || (hit->flags & GP_HITF_FORCE_HARD)) ping = hard = 1;   /* UNIT_DAMAGE_AFTERMATH_ANIMATION_FLAGS_MASK :771 */
    if (hard && (a->ai_flags & GP_AI_SEATED)) return;   /* OpenCE units/units.c:6746-6757 (read 2026-10-29): the not-killed hard branch returns when parent_object_index != NONE, so a seated unit takes no hard ping; the soft ping still plays (:6676) */
    if (!ping) return;
    if (hard ? a->hard_age <= a->hard_interrupt : a->soft_age <= a->soft_interrupt) return;
    float dir[3];
    unit_dir(hit->dir, dir);
    unsigned part = resolve_part(hit->part), side = gameplay_damage_side(dir, a->yaw);
    if (hard) {
        if (swing_is_fatal(a)) return;   /* the dying state of a suicide strike is not interruptable (:7987-7996): no hard ping, and no soft one either (a hard_ping verdict never takes the soft branch, :6628) */
        if (ping_clip_query && !ping_clip_query(ping_clip_user, (int)(a - g->actors), GP_PING_HARD, side, part)) return;   /* :6797 no clip: nothing happens */
        if (a->melee_state == GP_MELEE_SWING) melee_end(a);   /* :6797-6808 the hard_ping state replaces melee_attack; the key frame event (:10325) is a switch on that state: no blow */
        g->dive[a - g->actors].kind = 0; g->dive[a - g->actors].age = 0;   /* the hard ping state replaces a dive animation too (HYPOTHESIS: units.c:6833 sets it whatever the unit was playing) */
    }
    dce_memcpy(a->ping_dir, dir, sizeof(dir));
    a->ping_kind = hard ? GP_PING_HARD : GP_PING_SOFT;
    a->ping_part = (uint8_t)part;
    a->ping_side = (uint8_t)side;
    a->ping_source = hit->source;
    a->ping_serial++;
    if (hard) a->hard_age = 0; else a->soft_age = 0;
    emit(g, world, GP_EVENT_ACTOR_PING, a->id, a->pos, a->ping_dir);
}

/* GP_EVENT_ACTOR_HURT: units.c:7231 unit_make_damage_sound runs for every damage that is not silent (_damage_silent_bit) and hurt the body
 * or the shield; this is its alive branch (src/aivox.c aivox_hurt reads recent body damage and this hit's body damage fraction). */
static void emit_hurt(gameplay_t *g, const gameplay_actor_t *a, float body_fraction, const gameplay_hit_t *hit, const gameplay_world_t *world) {
    if (hit && (hit->flags & GP_HITF_SILENT)) return;
    float info[3] = { a->recent_body_damage, body_fraction, (hit && hit->source == -1 ? 1.0f : 0.0f) + (hit && hit->kind == GP_HIT_EXPLOSION ? 2.0f : 0.0f) };   /* [2]: bit 0 the player made the hit (FIREFIGHT's CARNAGE REPORT counts it), bit 1 an explosion (#111) */
    emit(g, world, GP_EVENT_ACTOR_HURT, a->id, a->pos, info);
}

/* THE damage chain: objects/damage.c object_cause_damage :1430 -> object_damage_shield :816 -> object_damage_body :1158 -> units.c
 * unit_damage_aftermath :6955, for ANY victim: an actor (body = its slot) or the player (-1). Every damage in the port comes through here
 * (hitscan, bolt impact, blast, attached needle, the actors' own shots, melee, the API calls), so there is one place where the numbers meet.
 * CONFIRMED order (damage.c): the roll `amount` :1471 -> x the attacker's weapon damage modifier (ai.c:625 ai_adjust_damage, projectile
 * impact and attached detonation only, :636) -> x playfighting 0.3 (:643) -> x matg enemy damage when the OWNER team is an enemy of the
 * player team (:1510; hits the player AND allies; nothing for the player, allies, falls and scripts) -> the shield step (:859 leak,
 * :861-870 failure, :906-918 shield damage multiplier x the damage's modifier for the shield material type, :930 depletion with the excess
 * going to the body, :1003 stun restart) -> the body step (:1173 collision material body multiplier, :1199-1209 friendly resistance and the
 * enemy-damage divide for a victim friendly to the attacker, :1211 / the SCALED maximum, :1222 modifier for the struck material type,
 * :1229-1252 the headshot rule). Victim maxima are scaled at use: enemy teams x enemy vitality / shield rows, the player and allies x the
 * friend rows (:449-473). Fractions (current / recent body damage, pings) divide by the scaled maximum.
 * Dreamcast adaptations: the struck material comes from the baked height band at the hit height (a fraction of the capsule: the capsule
 * stands for the unit's standing collision height, so z / height is the tag fraction; the cyborg is looked at from the front, the port
 * does not know its facing); an area blast and an attached needle have no struck node: the body's indirect damage material. Only the
 * linear shield failure function is evaluated (the shipped marines use it). */
/* The per-shot material test (body_mesh.h; docs/archive/feature/ENEMY_BEHAVIOUR.md "J0 / J1 / H1"): OpenCE's collision_model_test_vector on the posed collision
 * model decides the struck material of every hit on a unit. The port picks the actor with its capsule, then asks level.c (gameplay_set_body_test)
 * for the material of the ray through that actor's posed mesh. Dreamcast departures (CPU, docs): at most GP_BODY_TESTS_PER_TICK actor hits a tick
 * are tested, the rest take the height bands; a ray that misses the mesh after hitting the capsule takes the bands too (OpenCE would miss the
 * actor); the player's own body keeps the bands. The ray starts GP_BODY_RAY_BACK behind the capsule hit and spans the whole capsule. */
static gameplay_body_test_fn body_test_fn;
static uint32_t body_test_tick;
static unsigned body_tests_now, body_capped_now, body_tests_last, body_capped_last;
void gameplay_set_body_test(gameplay_body_test_fn fn) { body_test_fn = fn; }
static int perception_on;   /* default off: sense() is the flat 18 wu */
static const wpn_percep_t *perception_rows_override;
static unsigned perception_rows_override_count;
static unsigned skull_mask;   /* gameplay_set_skulls: GP_SKULL_* the level asked for (0 outside the campaign) */
void gameplay_set_skulls(unsigned mask) { skull_mask = mask & (GP_SKULL_MYTHIC | GP_SKULL_BOOM | GP_SKULL_GRENADE); }
/* #473 F-SKULLBASHER: bit n = projectile slot n holds a SKULL grenade (thrown while GP_SKULL_GRENADE was set). 8 B of module state, never saved: gameplay_fire_projectile clears its slot's bit,
 * the pool wipes clear all, a revert calls gameplay_skull_grenades_clear. area_skull: detonate's blast is a skull one (read by area_damage). */
static inline int skull_nade(const gameplay_projectile_t *p, const gameplay_t *g) { return (int)((skull_nades >> (unsigned)(p - g->projectiles)) & 1u); }
void gameplay_skull_grenades_clear(void) { skull_nades = 0; }
int gameplay_projectile_is_skull(const gameplay_t *g, int slot) { return g && slot >= 0 && slot < GP_MAX_PROJECTILES && g->projectiles[slot].active && (int)((skull_nades >> (unsigned)slot) & 1u); }
void gameplay_set_perception(int on) { perception_on = on != 0; }
void gameplay_set_perception_rows(const wpn_percep_t *rows, unsigned count) { perception_rows_override = rows; perception_rows_override_count = rows ? count : 0; }
float gameplay_walk_speed(unsigned kind) { const kind_def_t *kd = kind_def(kind); return kd ? kd->speed : kind < GP_FLOODCOMBAT ? walk_speed[kind] : GP_WALK_MARINE; }
void gameplay_set_speed_scale(int slot, float scale) { if (slot >= 0 && slot < GP_MAX_ACTORS) actor_speed_scale[slot] = scale > 0.05f && scale < 8.0f ? scale : 0.0f; }
void gameplay_set_clip_speed(int slot, float wu_per_s) { if (slot >= 0 && slot < GP_MAX_ACTORS) actor_clip_speed[slot] = wu_per_s > 0.05f && wu_per_s < 10.0f ? wu_per_s : 0.0f; }
void gameplay_set_aim_scale(int slot, float foot, float turret) {
    if (slot < 0 || slot >= GP_MAX_ACTORS) return;
    actor_aim_scale[slot][0] = foot > 0.05f && foot < 8.0f ? foot : 0.0f;
    actor_aim_scale[slot][1] = turret > 0.05f && turret < 8.0f ? turret : 0.0f;
}
static void aim_scale_rows(ai_fire_rows_t *r, int slot, int turret) {   /* OUTPOST O3: a bot's accuracy / turret aim (src/outpost_caps.h), the error rows scaled */
    const float k = slot >= 0 && slot < GP_MAX_ACTORS ? actor_aim_scale[slot][turret ? 1 : 0] : 0.0f;
    if (k > 0.0f) { r->projectile_error *= k; r->burst_error *= k; }
}
static float gravity_scale = 1.0f;
void gameplay_set_gravity_scale(float scale) { gravity_scale = scale > 0.0f && scale < 16.0f ? scale : 1.0f; }
static float player_damage_scale = 1.0f;   /* FIREFIGHT's early waves (gameplay_set_player_damage_scale); 1 elsewhere */
/* game_engine_friendly_damage (game/game_engine.c:7889): with no game engine (the campaign) friendly damage is ON for everyone: the player's bullets, grenades and blasts hurt marines, a Covenant bolt hurts the next Covenant; the unit's own friendly_damage_resistance is the only reduction (damage.c:1208-1220). friendly_fire (the old test switch) and friendly_damage (the campaign) both only decide whether a hit on an ally does damage: who an actor wants to shoot is chosen elsewhere. */
static inline int friendly_damage_on(const gameplay_t *g) { return g->friendly_fire || g->friendly_damage; }
static float stun_min_seconds = 0.0f, stun_max_seconds = 1.25f;
void gameplay_set_stun_limits(float lo, float hi) { if (lo >= 0.0f && hi >= lo && hi < 10.0f) { stun_min_seconds = lo; stun_max_seconds = hi; } }
static int overshield_decays;   /* damage.c :2056-2063: the extra decays only under a multiplayer game engine; FIREFIGHT / OUTPOST (a mode of the port) keep it, the campaign does not */
void gameplay_set_overshield_decay(int on) { overshield_decays = on != 0; }
void gameplay_set_player_damage_scale(float scale) { player_damage_scale = scale > 0.05f && scale <= 1.0f ? scale : 1.0f; }
/* The campaign's held skull (her design 2026-11-14, Halo: DCE DEPARTURE, OpenCE has no skulls; level.c sets these every tick from skull_held): the share of every damage
 * the player takes, the reach of the player's melee fan (units.c:9081-9169: 0.8 wu, OpenCE), and the shield rush (no stun wait, twice the recharge). Defaults are OpenCE's. */
static float player_held_taken = 1.0f, player_melee_reach = GP_PLAYER_MELEE_REACH;
static uint8_t player_shield_rush;
void gameplay_set_player_held_item(float damage_taken, float melee_reach, int shield_rush) {
    player_held_taken = damage_taken > 0.05f && damage_taken <= 1.0f ? damage_taken : 1.0f;
    player_melee_reach = melee_reach >= GP_PLAYER_MELEE_REACH && melee_reach <= 2.0f * GP_PLAYER_MELEE_REACH ? melee_reach : GP_PLAYER_MELEE_REACH;
    player_shield_rush = shield_rush != 0;
}
void gameplay_body_test_stats(unsigned *tested, unsigned *capped) { *tested = body_tests_last; *capped = body_capped_last; }
#define GP_BODY_RAY_BACK 0.25f
static int body_test(const gameplay_t *g, int slot, const gameplay_actor_t *a, const wpn_body_t *bt, const dmg_t *d, const gameplay_world_t *world) {
    if (!body_test_fn || !world || !d->point || !d->dir || !bt || !wpn_body_at(0)) return -1;
    if (g->tick != body_test_tick) {
        body_tests_last = body_tests_now; body_capped_last = body_capped_now;
        body_tests_now = body_capped_now = 0; body_test_tick = g->tick;
    }
    float d2 = shz_vec3_magnitude_sqr(shz_vec3_init(d->dir[0], d->dir[1], d->dir[2]));
    if (!(d2 > 1.0e-8f) || !finite_float(d2)) return -1;   /* a zero direction never reaches an inverse square root */
    if (body_tests_now >= GP_BODY_TESTS_PER_TICK) { body_capped_now++; return -1; }
    body_tests_now++;
    float inv = shz_inv_sqrtf(d2);
    float dir[3] = { d->dir[0] * inv, d->dir[1] * inv, d->dir[2] * inv };
    float from[3] = { d->point[0] - dir[0] * GP_BODY_RAY_BACK, d->point[1] - dir[1] * GP_BODY_RAY_BACK, d->point[2] - dir[2] * GP_BODY_RAY_BACK };
    float length = GP_BODY_RAY_BACK + 2.0f * a->radius + shot_top_now(a);
    return body_test_fn(world->user, slot, (unsigned)(bt - wpn_body_at(0)), from, dir, length);
}

/* OpenCE projectile_handle_parent_destroyed (items/projectiles.c:435-449), reached from object_destroy's notify of the children (objects/damage.c:610-624,
 * :646): a needle stuck to a unit that is DESTROYED is detached. Arming and detonation timer go to 1.0, the attached bit goes, and the needle goes off on the
 * next tick where it hangs. Detached it has no parent, so no super combine and no attached damage (projectile_detonate :1357, :1449 test the parent). A dead
 * body keeps its needles: OpenCE's death only sets the dead bit (damage.c:555-568); only object_destroy (damage.c:629) detaches them. The port destroys the
 * destroyed-after-dying kinds (carrier, infection, sentinel: unit_destroy, units.c:2698, at the kill, :6896, or at the end of the dying clip, :10374): their
 * kill and suicide call this (DEPARTURE in timing: the port makes the pop at the end of the clip, so the needle goes off at the kill).
 * Which kinds: that list is a GUESS, not verified. OpenCE also destroys a unit when its body_vitality falls under a threshold (objects/damage.c:1354-1358; the
 * tag data is not checked here), so other kinds may detach there too. */
static int destroyed_after_dying_kind(const gameplay_actor_t *a) { return a->kind == GP_CARRIER || a->kind == GP_INFECTION || a->kind == GP_SENTINEL_K; }
static void detach_destroyed_needles(gameplay_t *g, int unit) {
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) {
        gameplay_projectile_t *p = &g->projectiles[i];
        if (!p->active || !(p->flags & GP_PF_ATTACHED) || p->attached != unit) continue;
        p->flags = (uint8_t)((p->flags & ~GP_PF_ATTACHED) | GP_PF_COUNTING);   /* COUNTING: update_projectile's timer keeps running */
        p->attached = GP_TARGET_NONE;
        dce_memset(p->into, 0, sizeof(p->into));   /* attach_off shares it: no struck surface (the blast scorch probes down) */
        p->arming = 1.0f;
        p->timer = 1.0f;
    }
}

#if WPN_H2_KINDS
/* GP_EVENT_PLAYER_HURT with the Halo 2 rumble of the hit (gameplay.h): effect[1] the hit
 * row + 1 for a shot or a stuck projectile, effect[2] 1 when a blast's rumble row plays
 * from the explosion instead, so the hit adds none. 0: no Halo 2 row, nothing emitted. */
static int emit_player_hurt_h2(gameplay_t *g, const gameplay_world_t *w,
                               uint32_t source, const dmg_t *d) {
    const unsigned row = weapon_h2_rumble_hit(d->proj, d->slot);
    if (row == WPN_H2_RUMBLE_NONE) return 0;
    const int direct = d->slot == WPN_DAMAGE_IMPACT || d->slot == WPN_DAMAGE_ATTACHED;
    float effect[3] = { d->scale > 0.0f ? d->scale : 1.0f, 0.0f, 0.0f };
    if (direct) effect[1] = (float)(row + 1u);
    else effect[2] = 1.0f;
    g->events |= GP_EVENT_PLAYER_HURT;
    if (w && w->event) w->event(w->user, GP_EVENT_PLAYER_HURT, source, g->player_pos, effect);
    return 1;
}
#endif

/* The player's last hit direction (damage.c's damage direction): the hit's travel, else the
   damage's, else (a needle stuck in the player) from where it sat to the body centre, as
   detonate's actor line (HYPOTHESIS). */
static void hurt_direction(gameplay_t *g, const dmg_t *d, const gameplay_hit_t *hit) {
    float *out = g->player_hurt_dir;
    const float *travel = hit ? hit->dir : d->dir;
    for (int i = 0; i < 3; i++)
        out[i] = travel ? travel[i] : 0.0f;
    if (!hit || length2(out) > 0.0f)
        return;
    for (int i = 0; i < 3; i++)
        out[i] = g->player_pos[i] - hit->point[i];
    out[2] += GP_PLAYER_HEIGHT * 0.5f;
}

static void cause_damage(gameplay_t *g, int body, const dmg_t *d, const gameplay_hit_t *hit, const float source[3],
                         uint32_t rumble_source, const gameplay_world_t *world) {
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
    extern int gameplay_native_damage(const gameplay_t *, const gameplay_native_damage_t *,
                                     const gameplay_world_t *) __attribute__((weak));
    if (mp_match && gameplay_native_damage && !d->native_authorized) {
        const gameplay_native_damage_t report={
            .definition=d->def?d->def:wpn_projectile_damage(d->proj,d->slot),
            .hit=hit, .source=source, .point=hit?hit->point:d->point,
            .direction=hit?hit->dir:d->dir, .owner=d->attacker, .target=body,
            .scale=d->scale,
            .area=d->area, .weapon=d->weapon, .bypass=d->bypass
        };
        if (gameplay_native_damage(g,&report,world)!=GP_HIT_NOT_NATIVE) return;
    }
#endif
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
#if DCE_MULTIPLAYER
    /* #211 B: a match hit with no actor variant behind it (a bot's or a player's shot, its blast) rumbles from its projectile's damage (rumble.c rumble_mp_weapons) */
    if (mp_match && (rumble_source == GP_INVALID_ID || rumble_source == 0) && d->proj) rumble_source = d->proj->tag;   /* #572: 0 is the scenario tag, a bot's own source on the Halo 2 arenas (b1 log: 'source 0 ... no rumble'), never a damage */
#endif
    gameplay_player_t *pl = &g->player;
    gameplay_actor_t *a = NULL;
    if (body < 0) {
        if (pl->god_mode || pl->dead || pl->invulnerable || g->player_no_damage) return;   /* local debug cheat: damage does nothing */
    } else {
        if (body >= GP_MAX_ACTORS) return;
        a = &g->actors[body];
        if (!a->occupied || a->state == GP_DEAD || (a->flags & GP_ACTOR_INVULNERABLE)) return;
    }
    if (!finite_float(d->amount) || d->amount <= 0.0f) return;
    /* CE fidelity F: a direct hit on a seated rider walks to its vehicle (damage.c:1533-1559, outermost first :1678): a vehicle that takes body damage for its children takes the
     * whole body damage and the walk ends there (:1815-1848), so the rider is not hurt (unless its own coll says the parent never takes body damage for it, :1569). Not for area
     * damage (:1519 the area bit: the object alone), not for the scripts' raw damage. */
    if (a && vehicle_ops && vehicle_ops->seat_of && vehicle_ops->info && world && !d->raw && !d->area && !d->no_route && (a->ai_flags & GP_AI_SEATED)) {
        const int vid = vehicle_ops->seat_of(world->user, body);
        gameplay_vehicle_info_t vi;
        const wpn_body_t *rb = actor_body(a);
        if (vid >= 0 && vehicle_ops->info(world->user, vid, &vi) && (vi.resist_flags & GP_RES_TAKES_BODY_FOR_CHILDREN) &&
            !(rb && (rb->flags & GP_RES_PARENT_NEVER_TAKES_BODY))) {
            dmg_t vd = *d;
            vd.no_route = 1;                             /* the rider was struck, not the hull: no pass-through back to him (that block runs for the struck object only) */
            vehicle_cause_damage(g, vid, &vd, hit, world);
            return;
        }
    }

    float total = d->amount;
    if (d->attacker >= 0 && d->attacker < GP_MAX_ACTORS) {
        const gameplay_actor_t *k = &g->actors[d->attacker];
        if (d->weapon && k->fire.damage_mod > 0.0f) total *= k->fire.damage_mod;   /* ai.c:636 the burst's damage modifier */
        if (k->ai_flags & GP_AI_PLAYFIGHT) total *= 0.3f;                          /* ai.c:643 */
    }
    int enemy_attack = !mp_match && d->attacker_faction != GP_NEUTRAL && enemy_of_player(g, d->attacker_faction);   /* a match: no difficulty scale (damage.c:1520) */
    float enemy_damage = 1.0f;
    if (enemy_attack) { enemy_damage = team_row(g, WPN_DIFF_ENEMY_DAMAGE, 1); total *= enemy_damage; }   /* damage.c:1529 */
    if (__builtin_expect(mp_match != NULL, 0)) {
        total *= mp_match->damage_scale;   /* game_engine_get_damage_multiplier (game_engine.c:7907) */
        if (mp_match->trait_scale) total *= mp_match->trait_scale(mp_match->user, body, d->attacker);   /* :7706-7715 the traits of the two players */
    }
    if (body < 0 && enemy_attack) total *= player_damage_scale;   /* FIREFIGHT's early waves: the player takes less (Halo: DCE DEPARTURE; 1 in the campaign) */
    if (body < 0) total *= player_held_taken;   /* the campaign's held skull: every hit on the player (gameplay_set_player_held_item; 1 otherwise) */
    if (!(total > 0.0f)) return;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    if (mp_match && mp_match->damage
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
        && !d->native_authorized
#endif
        ) mp_match->damage(mp_match->user, body, d->attacker, total);   /* native host statistics arrive separately */
#else /* POC-ONLY BASELINE */
    if (mp_match && mp_match->damage) mp_match->damage(mp_match->user, body, d->attacker, total);   /* MULTIPLAYER kill credit (unit_record_damage); NULL outside a match */
#endif /* POC-ONLY END */
    /* Phase 7: damage wakes a dormant actor this tick. Dreamcast stand-in: OpenCE wakes it through the stimulus of the player's shooting
     * (actors.c:3501-3507, actors_handle_unit_effect: a player prop heard shooting) and through the damage's own stimuli; the port has neither. */
    if (a) gameplay_actor_wake(a);
    const int by_player = a && d->attacker == -1 && d->attacker_faction == GP_PLAYER;
    if (by_player) allegiance_provoke(g, a->faction);

    unsigned victim_faction = a ? a->faction : GP_PLAYER_FACTION;
    int friendly = d->attacker_faction != GP_NEUTRAL && !hostile(g, d->attacker_faction, victim_faction);   /* damage.c:1739: owner team not an enemy of the victim */
    const wpn_damage_def_t *def = d->def ? d->def : d->proj && tables_on() ? wpn_projectile_damage(d->proj, d->slot) : NULL;
    const wpn_body_t *bt = NULL;   /* the victim's resistance: shield stun, failure, friendly resistance; its materials only when the damage is not raw */
    if (tables_on()) bt = a ? actor_body(a) : wpn_player_body();

    float max_body, max_shield, shield_abs, feet_z, height, yaw = 0.0f;
    if (a) {
        max_body = a->max_body; max_shield = a->max_shield; shield_abs = a->shield;
        feet_z = a->pos[2]; height = gameplay_actor_pill_height(a); yaw = a->yaw;   /* the bands are fractions of the tag's standing height */
    } else {
        player_pools(g, d->falling, &max_body, &max_shield);
        shield_abs = pl->shield * max_shield / 100.0f;
        feet_z = g->player_pos[2]; height = player_eye_height(g) + GP_PLAYER_RADIUS;
    }

    /* the struck collision material (damage.c:1758 material_index, else :1747 the indirect material, else the default one) */
    float leak = 0.0f, shield_mult = 1.0f, body_mult = 1.0f;
    unsigned material_type = 0xFFFFu;
    int head = 0;
    float z_fraction = height > 0.0f ? (d->point_z - feet_z) / height : 0.0f;
    if (bt && !d->raw) {
        int index = a ? body_test(g, body, a, bt, d, world) : -1;   /* the posed mesh first (J0 / J1 / H1), else the bands */
        if (index >= (int)bt->material_count) index = -1;
        if (index < 0 && d->has_z) index = wpn_body_band_material(bt, a ? gameplay_damage_side(d->dir, yaw) : (unsigned)WPN_VIEW_FRONT, z_fraction);
        if (index < 0 && bt->indirect_material != 0xFFu) index = bt->indirect_material;
        const wpn_body_material_t *m = index >= 0 ? wpn_body_material(bt, (unsigned)index) : NULL;
        if (m) {
            leak = m->shield_leak; shield_mult = m->shield_mult; body_mult = m->body_mult;
            material_type = m->type; head = (m->flags & WPN_MATERIAL_HEAD) != 0;
        }
#if GP_HEADSHOT_EXTENT
        if (d->has_z) {   /* the permissive reading (weapons.bin caveat): anywhere in the head material's vertical extent */
            const wpn_body_material_t *hm = wpn_body_material(bt, bt->head_material);
            if (hm && z_fraction >= hm->z_lo && z_fraction <= hm->z_hi) head = 1;
        }
#endif
    }

    if (d->scaled) { shield_mult = d->shield_scale; body_mult = d->body_scale; }

    /* ---- the shield step (damage.c:822) ---- */
    float shield_new = shield_abs, shield_damage = 0.0f;
    int shield_hit = 0, shield_depleted = 0, stun = 0;
    if (max_shield > 0.0f && !(def && (def->flags & GP_DMGF_SKIPS_SHIELDS)) && !d->bypass) {
        if (shield_abs > 0.0f) {
            shield_damage = total;
            if (!(friendly && bt && (bt->flags & GP_RES_ALWAYS_SHIELDS_FRIENDLY))) {
                shield_damage = (1.0f - leak) * total;                                  /* :859 */
                if (bt && bt->shield_failure_threshold > 0.0f) {                       /* :860-873 (linear) */
                    float vitality = shield_abs / max_shield;
                    if (vitality <= bt->shield_failure_threshold) {
                        float x = vitality / bt->shield_failure_threshold;
                        shield_damage *= shz_lerpf(bt->shield_failure_leak, 1.0f, shz_fminf(x, 1.0f));
                    }
                }
            }
#if DCE_MULTIPLAYER
            if (a && (g->over_charging[body] & 1u)) shield_damage = total;
#endif
            if (!a && pl->over_charging) shield_damage = total;                          /* :878 an over charging shield takes the whole damage, no leak */
            shield_damage = shz_fmaxf(shield_damage, 0.0f);
            total -= shield_damage;                                                     /* :890 */
            if (friendly && enemy_attack && enemy_damage > 0.0f) shield_damage /= enemy_damage;   /* :892-904 */
            float actual = shield_mult * shield_damage *
                           wpn_damage_material_modifier(def, bt ? bt->shield_material_type : 0xFFFFu);   /* :906-920 */
            int emp = def && def->side_effect == WPN_SIDE_EFFECT_EMP;
            if (actual > shield_abs || emp) {                                           /* :930 */
                float excess = actual - shield_abs;
#if WPN_H2_KINDS
                if (arena_vitals.recharge > 0.0f && excess > 0.0f) {   /* #588 a Halo 2 arena: the overflow goes back through the shield's armor multiplier before the body takes it
                                                                       * (Halo 2 damage.cpp function_d9110 :1525-1528); OpenCE damage.c:943 adds it as it is */
                    const float armor = shield_mult * wpn_damage_material_modifier(def, bt ? bt->shield_material_type : 0xFFFFu);
                    if (armor > 0.0001f) excess /= armor;
                }
#endif
                if (excess > 0.0f) total += excess;
                shield_new = 0.0f; shield_depleted = 1;
            } else { shield_new = shield_abs - actual; shield_hit = 1; }
            if (actual < GP_EPSILON) shield_hit = shield_depleted = 0;                  /* :925 negligible: no shield damage bookkeeping */
        }
        float minimum_stun = bt ? bt->minimum_shield_stun_damage : 0.0f;                  /* :1003 */
        stun = shield_damage >= minimum_stun || shield_new <= 0.0f;                      /* :1003 */
    }

    /* ---- the body step (damage.c:1167) ---- */
    float body_loss = 0.0f, body_fraction = 0.0f;
    int killed_instantly = 0;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
    killed_instantly=d->native_authorized && d->native_kill;
#endif
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
#if DCE_MULTIPLAYER
    if (!a && mp_match && d->player_backstab) killed_instantly = 1;
#endif
    /* damage.c :1765-1789 + units.c :12421 unit_unsuspecting: a jpt with the side effect `lethal to the unsuspecting` kills outright (shield and difficulty ignored) a biped that looks away from the
     * epicentre: dot(centre - epicentre, looking vector) > 0. Every weapon's melee jpt carries it (the pistol-butt backstab). Hypothesis: the `never unsuspecting` unit flag is not exported; a
     * Hunter is the one unit whose armour a blow from behind must not kill, so it is left out. */
    if (a && def && def->side_effect == WPN_SIDE_EFFECT_LETHAL_TO_THE_UNSUSPECTING && source && valid_pos(source) && a->kind != GP_HUNTER) {
        shz_sincos_t look = shz_sincosf(a->yaw);
        const float away = (a->pos[0] - source[0]) * look.cos + (a->pos[1] - source[1]) * look.sin;
        if (away > 0.0f) killed_instantly = 1;
    }
    if (!(def && (def->flags & GP_DMGF_ONLY_HURTS_SHIELDS))) {
        float damage_amount = body_mult * total;                                         /* :1173 */
        float actual = damage_amount;
        if (friendly) {                                                                  /* :1200 */
            actual = (1.0f - (bt ? bt->friendly_damage_resistance : 0.0f)) * damage_amount;
            if (enemy_attack && enemy_damage > 0.0f) actual /= enemy_damage;
        }
        actual *= wpn_damage_material_modifier(def, material_type);                      /* :1222 */
        /* :1229-1252 the headshot rule: damage reached the body, the struck material is a head, the damage can cause headshots and the
         * victim is not a player's unit (the campaign) */
#if DCE_MULTIPLAYER   /* damage.c:1240-1259: game_engine_running() kills players too, and the multiplayer-headshot bit doubles */
        if ((a || mp_match) && damage_amount > 0.0f && head && def) {
            if (def->flags & WPN_DAMAGE_CAN_CAUSE_HEADSHOTS) killed_instantly = 1;
            else if (mp_match && (def->flags & WPN_DAMAGE_CAN_CAUSE_MULTIPLAYER_HEADSHOTS)) actual *= 2.0f;
        }
#else
        if (a && damage_amount > 0.0f && head && def && (def->flags & WPN_DAMAGE_CAN_CAUSE_HEADSHOTS)) killed_instantly = 1;
#endif
        if (max_body > 0.0f) { body_loss = actual; body_fraction = actual / max_body; }
    }

    if (!a) {
        pl->damage_flash = 0.5f;
        dce_memcpy(pl->hit_source, source ? source : g->player_pos, sizeof(pl->hit_source));
        pl->hit_ownerless = source == NULL;
        pl->hit_serial++;
        hurt_direction(g, d, hit);
#if WPN_H2_KINDS
        {   /* #582: a shot's, stuck blast's or melee blow's Halo 2 camera kick
             * (unit_object_type.cpp:6724 function_153d10 with the damage report's direction),
             * pending until the view takes it. An area blast in the same frame leaves it; of
             * two kicks the longer impulse stays (h2c_start's rule) */
            const unsigned row = hit_cam_row(d);
            const wpn_h2_cam_t *c = weapon_h2_cam_row(row), *was = pl->hit_cam ? weapon_h2_cam_row(pl->hit_cam - 1u) : NULL;
            if (c && (!was || c->impulse_seconds >= was->impulse_seconds)) {
                dce_memcpy(pl->hit_dir, g->player_hurt_dir, sizeof(pl->hit_dir));
                pl->hit_cam = (uint8_t)(row + 1u);
            }
        }
#endif
        if (def && def->instantaneous_acceleration > 0.0f && source && valid_pos(source)) {
#if DCE_MULTIPLAYER
            if (mp_match) human_damage_knock(pl->knock, g->player_pos, source, d, def,
                !killed_instantly && pl->health > body_fraction * 100.0f, 1.0f);
            else {
#endif
                /* damage.c :1040-1070: direction = normalize(damage direction + (0, 0, 0.45)); acceleration = the jpt's x the object's `acceleration scale` / 30 a tick. The cyborg's scale is 0.7
                 * (characters\cyborg\cyborg); the damage direction runs from the epicentre to the object. */
                float dir[3] = { g->player_pos[0] - source[0], g->player_pos[1] - source[1], g->player_pos[2] - source[2] };
                const float l2 = shz_vec3_magnitude_sqr(shz_vec3_init(dir[0], dir[1], dir[2]));
                if (l2 > 1e-8f) { const shz_vec3_t n = shz_vec3_scale(shz_vec3_init(dir[0], dir[1], dir[2]), shz_inv_sqrtf(l2)); dir[0] = n.x; dir[1] = n.y; dir[2] = n.z; } else { dir[0] = dir[1] = 0.0f; dir[2] = 0.0f; }
                dir[2] += 0.45f;
                const float k = shz_inv_sqrtf(shz_vec3_magnitude_sqr(shz_vec3_init(dir[0], dir[1], dir[2]))) * def->instantaneous_acceleration * GP_PLAYER_ACCELERATION_SCALE;
                for (int i = 0; i < 3; i++) pl->knock[i] += dir[i] * k;
#if DCE_MULTIPLAYER
            }
#endif
        }
        if (def) {
            if (pl->camo > 0.0f && def->camo_damage > 0.0f) { pl->camo -= def->camo_damage; if (pl->camo < 0.0f) pl->camo = 0.0f; }   /* units.c :7050 the active camouflage falls by the damage's `active camouflage damage` */
            if (def->stun > 0.0f) {   /* units.c :7231-7290 the player's body stun (default stun_enable TRUE) */
                const float scale = d->scale > 0.0f ? d->scale : 1.0f;
                float increment = def->stun * scale, maximum = def->maximum_stun * scale;
                increment = shz_fmaxf(increment, 0.0f);
                maximum = shz_clampf(maximum, 0.0f, 1.0f);
                if (pl->body_stun < maximum) { pl->body_stun += increment; if (pl->body_stun > maximum) pl->body_stun = maximum; }
                const int lo = (int)(stun_min_seconds * 30.0f), hi = (int)(stun_max_seconds * 30.0f);
                int ticks = pl->stun_ticks < lo ? lo : pl->stun_ticks;
                ticks += (int)(def->stun_time * 30.0f);
                pl->stun_ticks = (uint16_t)(ticks > hi ? hi : ticks);
            }
        }
        if (max_shield > 0.0f) pl->shield = shield_new * 100.0f / max_shield;
        if (shield_hit || shield_depleted) {   /* the actor rule below (damage.c:994): the hit that depleted the shield does not set the damage */
            pl->shield_damage_timer = 0;
            if (shield_hit) pl->shield_damage = 1.0f;
        }
        if (stun) {
            const wpn_body_t *c = tables_on() ? wpn_player_body() : NULL;
            float seconds = SHIELD_STUN(c, GP_LEGACY_STUN);
            pl->shield_stun = (uint16_t)(seconds * 30.0f);
            pl->hurt_delay = (float)pl->shield_stun * GP_STEP;
        }
#if DCE_MULTIPLAYER
        if (killed_instantly) { pl->health = 0.0f; pl->shield = 0.0f; }
        else
#endif
        if (body_loss > 0.0f && max_body > 0.0f) pl->health -= body_loss * 100.0f / max_body;
#if WPN_H2_KINDS
        if (body_loss > 0.0f) body_stun_start(GP_MAX_ACTORS);
        const int h2_hurt = emit_player_hurt_h2(g, world, rumble_source, d);
#else
        const int h2_hurt = 0;
#endif
        if (!h2_hurt)   /* the Halo CE hit event */
            emit_player_hurt(g, world, rumble_source, d->scale > 0.0f ? d->scale : 1.0f);
        if (pl->health <= 0.0f) {
            pl->health = 0.0f; pl->dead = 1;
            emit(g, world, GP_EVENT_PLAYER_DEAD, GP_INVALID_ID, g->player_pos, g->player_pos);
        }
        return;
    }

    if (def && def->instantaneous_acceleration > 0.0f && source && valid_pos(source) && !(a->flags & GP_ACTOR_INVULNERABLE)) {   /* damage.c :1040-1110 biped_accelerate */
#if DCE_MULTIPLAYER
        if (mp_match && (a->ai_flags & GP_AI_REMOTE_HUMAN)) {
            if (!(a->ai_flags & GP_AI_IMPERVIOUS)) {
                float impulse[3] = {0};
                human_damage_knock(impulse, a->pos, source, d, def,
                    !killed_instantly && a->health > body_loss, 1.0f / 30.0f);
                const float *pending = g->knock_actor[body];
                const shz_vec3_t total = shz_vec3_add(shz_vec3_init(pending[0], pending[1], pending[2]),
                    shz_vec3_init(impulse[0], impulse[1], impulse[2]));
                dce_memcpy(g->knock_actor[body], total.e, sizeof impulse);
                emit(g, world, GP_EVENT_HUMAN_IMPULSE, a->id, a->pos, impulse);
            }
        } else {
#endif
            /* direction = normalize(centre - epicentre) + (0, 0, 0.45), normalised; acceleration = the jpt's x the biped's `acceleration scale` / 30 a tick. The scale is a tag field the port does not export per actor: 0.6 for the Elite (characters\elite\elite), 1.0 for the rest of a10's bipeds except the cyborg's 0.7. The vertical part is not applied (the mover has no impulse input): the push is along the ground. */
            float dir[3] = { a->pos[0] - source[0], a->pos[1] - source[1], 0.0f };
            const float l2 = shz_vec2_magnitude_sqr(shz_vec2_init(dir[0], dir[1]));
            if (l2 > 1e-8f) {
                const float scale = a->kind == GP_ELITE ? 0.6f : 1.0f;
                const float inv = shz_inv_sqrtf(l2), k = def->instantaneous_acceleration * scale * (1.0f / 30.0f);
                g->knock_actor[body][0] += dir[0] * inv * k; g->knock_actor[body][1] += dir[1] * inv * k;
            }
#if DCE_MULTIPLAYER
        }
#endif
    }
#if DCE_MULTIPLAYER
    if (mp_match && (a->ai_flags & GP_AI_REMOTE_HUMAN) && def && def->stun > 0.0f) {
        const float hit_scale = d->scale > 0.0f ? d->scale : 1.0f;
        const float reaction[3] = {def->stun * hit_scale, def->maximum_stun * hit_scale, def->stun_time};
        emit(g, world, GP_EVENT_HUMAN_STUN, a->id, a->pos, reaction);
    }
    if (mp_match && (a->ai_flags & GP_AI_REMOTE_HUMAN)) {
        const float reaction[3] = {d->scale > 0.0f ? d->scale : 1.0f,
            source == NULL, killed_instantly || a->health <= body_loss};
        g->mp_hurt_id = a->id;
        emit(g, world, GP_EVENT_HUMAN_HURT, rumble_source, source ? source : a->pos, reaction);
    }
    if (def && def->camo_damage > 0.0f && body >= 0 && body < GP_MAX_ACTORS) g->actor_camo_damage[body] += def->camo_damage;   /* units.c :7050: a cloaked body loses that much camo (the level applies it) */
#endif
#if GP_ACTOR_CAMO
    if (def && def->camo_damage > 0.0f && body >= 0 && body < GP_MAX_ACTORS && (g->actor_camo_on[body] & GP_CAMO_ACTIVE))   /* #140 units.c:7088-7096: a cloaked unit loses the damage's `active camouflage damage` */
        g->actor_camo[body] = shz_fmaxf(g->actor_camo[body] - def->camo_damage, 0.0f);
#endif
    a->hurt = 0.2f;
    a->dcrouch |= GP_DCROUCH_DAMAGED;   /* J2c: stimuli.was_damaged (actor_stimulus.c:653), for src/ai.c's panic */
    a->shield = shield_new;
    if (shield_hit || shield_depleted) {
        a->shield_decay_timer = 0;
        if (shield_hit) a->current_shield_damage = 1.0f;   /* :988: not set by the hit that depleted the shield */
    }
    if (stun) {
        const wpn_body_t *c = bt;
        a->shield_stun = (uint16_t)(SHIELD_STUN(c, GP_LEGACY_STUN) * 30.0f);
    }
    if (killed_instantly) a->health = 0.0f;
    else a->health -= body_loss;
#if WPN_H2_KINDS
    if (body_loss > 0.0f) body_stun_start((int)(a - g->actors));
#endif
    if (body_fraction > 0.0f) {
        a->current_body_damage += body_fraction;
        a->recent_body_damage += body_fraction;
        if (a->current_body_damage > 1.0f) a->current_body_damage = 1.0f;
        if (a->recent_body_damage > 1.0f) a->recent_body_damage = 1.0f;
    }
    a->body_decay_timer = 0;   /* damage.c:1310: every damage that reaches the body step restarts the decay clock */
    if (a->health <= 0.0f) {
        a->health = 0.0f; a->shield = 0.0f; a->state = GP_DEAD; a->target = -2;
        if (by_player) allegiance_incident(g, a, def ? def->category : 0u);
        if (destroyed_after_dying_kind(a)) detach_destroyed_needles(g, body);   /* the kill destroys these units (see detach_destroyed_needles) */
        gameplay_hit_t record;
        const gameplay_hit_t *death = hit;
        if (killed_instantly) {
            if (hit) record = *hit;
            else { dce_memset(&record, 0, sizeof(record)); record.kind = GP_HIT_SCRIPTED; record.source = GP_TARGET_NONE; }
            record.flags |= GP_HITF_KILLED_INSTANTLY;
            death = &record;
        }
        record_death(a, death, shield_depleted);
        emit(g, world, GP_EVENT_ACTOR_DEAD, a->id, a->pos, a->pos);
    } else {
        berserk_from_damage(a);   /* H2: the stimulus of this damage, before its ping: a unit that goes berserk ignores hard pings (units.c:6611) */
        emit_hurt(g, a, body_fraction, hit, world);
        if (hit) classify_ping(g, a, hit, shield_depleted, world);
    }
    remember(g, a);
}

/* CE fidelity F: object_cause_damage on a vehicle (gameplay.h gameplay_vehicle_ops_t). The same opening as cause_damage (the roll, the attacker's weapon modifier and playfight
 * ai.c:636 / :643, the enemy-damage row :1513), then object_damage_body (:1158): x the hull material's body multiplier (:1173), nothing while nobody drives a vehicle that is
 * only hurt while occupied (:1179) or for a damage that does not detonate explosives on one only hurt by explosives (:1826), friendly resistance and the enemy-damage divide
 * for a friendly attacker (:1199-1209; a30's vehicle colls have no friendly resistance), / the maximum x the vitality row of the vehicle's team (:1193, :457), x the jpt's
 * modifier for the hull material (:1222). No shield step: no campaign vehicle coll has a shield (a30: every maximum shield vitality is 0). Then the pass-through (:1588-1630):
 * a non-area hit gives (1 - vehicle_passthrough_penalty) x child_damage_fraction of the roll to the AI driver, shields bypassed (the Banshee's fraction is 0). Returns 1 when the
 * body was depleted. DIFFERENCES: no vehicle shield, no player rider pass-through (the player cannot ride a hittable vehicle yet). 53 VF1: a depletion runs the body depleted
 * effect's blast (vehicle_death_blast below); the body damaged effect is the level's smoke. */
static int vehicle_cause_damage(gameplay_t *g, int vehicle, const dmg_t *d, const gameplay_hit_t *hit, const gameplay_world_t *world) {
    gameplay_vehicle_info_t vi;
    if (!vehicle_ops || !vehicle_ops->info || !vehicle_ops->damage || !world || !vehicle_ops->info(world->user, vehicle, &vi)) return 0;
    if (!finite_float(d->amount) || d->amount <= 0.0f) return 0;
    float total = d->amount;
    if (d->attacker >= 0 && d->attacker < GP_MAX_ACTORS) {
        const gameplay_actor_t *k = &g->actors[d->attacker];
        if (d->weapon && k->fire.damage_mod > 0.0f) total *= k->fire.damage_mod;
        if (k->ai_flags & GP_AI_PLAYFIGHT) total *= 0.3f;
    }
    const int enemy_attack = !mp_match && d->attacker_faction != GP_NEUTRAL && enemy_of_player(g, d->attacker_faction);   /* as cause_damage */
    float enemy_damage = 1.0f;
    if (enemy_attack) { enemy_damage = team_row(g, WPN_DIFF_ENEMY_DAMAGE, 1); total *= enemy_damage; }
    if (__builtin_expect(mp_match != NULL, 0)) total *= mp_match->damage_scale;
    if (!(total > 0.0f)) return 0;
    const int friendly = d->attacker_faction != GP_NEUTRAL && vi.faction != GP_NEUTRAL && !hostile(g, d->attacker_faction, vi.faction);
    const wpn_damage_def_t *def = d->def ? d->def : d->proj && tables_on() ? wpn_projectile_damage(d->proj, d->slot) : NULL;
    if (vi.shield_only) {   /* #142 shield scenery: object_damage_shield (damage.c:906-920): the roll x the struck material's shield damage multiplier (1: level.c offers only a hit
                             * on the shield's own parts, or a blast through the indirect material, the shield; the converter refuses any other coll) x the damage's modifier for
                             * the shield material type, / the maximum shield vitality (no team row: scenery has no team, no leak, no failure function: convert_object_collision.py) */
        if (def && (def->flags & GP_DMGF_SKIPS_SHIELDS)) return 0;   /* the rest goes to a body of 0 maximum: none */
        const float fraction = vi.max_body > 0.0f ? total * wpn_damage_material_modifier(def, vi.material) / vi.max_body : 0.0f;
        if (fraction > 0.0f) vehicle_ops->damage(world->user, vehicle, fraction);
        return 0;
    }
    float amount = vi.body_mult * total;
    if ((vi.resist_flags & GP_RES_ONLY_HURT_WHILE_OCCUPIED) && !vi.driven) amount = 0.0f;
    if ((vi.resist_flags & GP_RES_ONLY_HURT_BY_EXPLOSIVES) && !(def && (def->flags & GP_DMGF_DETONATES_EXPLOSIVES))) amount = 0.0f;
    if (def && (def->flags & GP_DMGF_ONLY_HURTS_SHIELDS)) amount = 0.0f;
    float actual = amount;
    if (friendly && enemy_attack && enemy_damage > 0.0f) actual /= enemy_damage;
    const int victim_enemy = vi.faction != GP_NEUTRAL && enemy_of_player(g, vi.faction);
    const float max_body = vi.max_body * team_row(g, WPN_DIFF_ENEMY_VITALITY, victim_enemy);
    float fraction = max_body > 0.0f ? actual / max_body : 0.0f;
    fraction *= wpn_damage_material_modifier(def, vi.material);
    int depleted = 0;
    if (fraction > 0.0f) {
        gameplay_actor_t *driver = vi.driver >= 0 && vi.driver < GP_MAX_ACTORS ? &g->actors[vi.driver] : NULL;
        if (driver && driver->occupied) gameplay_actor_wake(driver);   /* the damage wakes the crew this tick (cause_damage's phase 7 stand-in) */
        depleted = vehicle_ops->damage(world->user, vehicle, fraction);
#if DCE_MULTIPLAYER
        if (depleted && vi.prop) {   /* a destroyed prop's blast is the shooter's */
            prop_attacker = d->attacker;
            vi.faction = d->attacker_faction;
        }
#endif
        if (depleted) vehicle_death_blast(g, vehicle, &vi, world);   /* damage.c:1382-1384 object_deplete_body: the body depleted effect (the death explosion) */
    }
    if (vehicle_ops->accelerate && def && def->instantaneous_acceleration > 0.0f && vi.accel_scale > 1.0e-4f) {   /* damage.c :1043-1113: direction + 0.45 up, x the jpt's x the object's scale / 30; a detonating damage doubles it on a vehicle */
        float dir[3] = { d->dir ? d->dir[0] : 0.0f, d->dir ? d->dir[1] : 0.0f, d->dir ? d->dir[2] + 0.45f : 0.45f };
        const float len = shz_vec3_magnitude(shz_vec3_init(dir[0], dir[1], dir[2]));
        if (len > 1.0e-6f) {
            float k = def->instantaneous_acceleration * vi.accel_scale * 0.033333335f / len;
            if (def->flags & GP_DMGF_DETONATES_EXPLOSIVES) k *= 2.0f;
            const float accel[3] = { dir[0] * k, dir[1] * k, dir[2] * k };
            vehicle_ops->accelerate(world->user, vehicle, accel);
        }
    }
    if (!d->area && !d->no_route && vi.driver >= 0 && vi.driver < GP_MAX_ACTORS && vi.child_fraction > 0.0f) {
        const float mult = (1.0f - (def ? def->vehicle_passthrough_penalty : 0.0f)) * vi.child_fraction;
        if (mult > 0.0f) {
            dmg_t pd = *d;
            pd.amount = d->amount * mult;               /* damage->multiplier scales the roll */
            pd.bypass = 1;                               /* an AI driver: _damage_bypasses_shields_bit (:1612) */
            pd.no_route = 1;
            cause_damage(g, vi.driver, &pd, hit, NULL, GP_INVALID_ID, world);
        }
    }
    if (!d->area && !d->no_route && vi.player_aboard && vi.child_fraction > 0.0f) {   /* damage.c :1599-1620: a player aboard takes the same share, his shield not bypassed */
        const float mult = (1.0f - (def ? def->vehicle_passthrough_penalty : 0.0f)) * vi.child_fraction;
        if (mult > 0.0f) {
            dmg_t pd = *d;
            pd.amount = d->amount * mult;
            pd.bypass = 0;
            pd.no_route = 1;
            cause_damage(g, -1, &pd, hit, NULL, GP_INVALID_ID, world);
        }
    }
    return depleted;
}

/* A damage with no attacker and no collision material (scripts, the API, the tests): shield first, the rest to the body, the fractions of
 * the SCALED maximum. The weapons' shots do not come through here: they carry their owner, their damage effect and the hit height. */
void gameplay_damage_actor_ex(gameplay_t *g, int slot, float damage, const gameplay_hit_t *hit, const gameplay_world_t *world) {
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    dmg_t d = { .scale = 1.0f, .amount = damage, .attacker = GP_TARGET_NONE, .raw = 1 };
#else /* POC-ONLY BASELINE */
    dmg_t d = { .amount = damage, .attacker = GP_TARGET_NONE, .raw = 1 };
#endif /* POC-ONLY END */
    cause_damage(g, slot, &d, hit, NULL, GP_INVALID_ID, world);
}

int gameplay_variant_index(uint32_t variant_tag) {
    const wpn_variant_t *v = weapon_variant(variant_tag), *base = wpn_variant_at(0);
    return v && base ? (int)(v - base) : -1;
}

/* actors.c:2400 actor_customize_unit hands the variant's body and shield to damage.c:420 object_initialize_vitality (weapons.bin v4 resolved
 * them: the collision model's where the variant has none), then every use multiplies by the team row (:449). */
int gameplay_set_actor_variant(gameplay_t *g, int slot, int index) {
    if (slot < 0 || slot >= GP_MAX_ACTORS || !g->actors[slot].occupied) return 0;
    gameplay_actor_t *a = &g->actors[slot];
    const wpn_ai_fire_t *f = tables_on() && index >= 0 && index < 255 ? wpn_ai_fire_at((unsigned)index) : NULL;
    if (!f) { a->vlink = GP_VLINK_NONE; return 1; }
    const wpn_body_t *b = wpn_body_at(f->body);
#if GP_ACTOR_CAMO
    {   /* #140 ai/actors.c:2503-2517 actor_customize_unit: an actv `active camouflage` / `super active camouflage` flag sets the unit's camouflaged bit and active_camouflage 1 */
        const wpn_variant_t *v = wpn_variant_at((unsigned)index);
        const unsigned flags = v ? v->actor_flags : 0u;
        g->actor_camo_on[slot] = (uint8_t)((flags & (WPN_AV_ACTIVE_CAMO | WPN_AV_SUPER_CAMO) ? GP_CAMO_ACTIVE : 0u) | (flags & WPN_AV_SUPER_CAMO ? GP_CAMO_SUPER : 0u));
        g->actor_camo[slot] = g->actor_camo_on[slot] ? 1.0f : 0.0f;
    }
#endif
    float body = f->body_vitality, shield = f->shield_vitality;
    if (!(body > 0.0f) && !(shield > 0.0f) && b) { body = b->max_body; shield = b->max_shield; }
    if (spartan_actor_fn && spartan_actor_fn(a)) { const wpn_body_t *c = wpn_player_body(); if (c) { body = c->max_body; shield = c->max_shield; } }   /* a FIREFIGHT bot: the cyborg's maxima */
    int enemy = enemy_of_player(g, a->faction);
    if (a->kind == GP_FLOODCOMBAT && b && b->standing_height >= GP_FLOOD_ELITE_FORM_HEIGHT) {   /* the elite form (standing collision height 0.7, tag fact) */
        a->height = b->standing_height; a->radius = 0.20f; a->autoaim_width = 0.07f;
    }
    float max_body = body * team_row(g, WPN_DIFF_ENEMY_VITALITY, enemy);
    float max_shield = shield * team_row(g, WPN_DIFF_ENEMY_SHIELD, enemy);
    if ((skull_mask & GP_SKULL_MYTHIC) && enemy && (a->kind == GP_GRUNT || a->kind == GP_JACKAL || a->kind == GP_ELITE)) { max_body *= 2.0f; max_shield *= 2.0f; }   /* MYTHIC (#33): Covenant infantry, twice the vitality, after the difficulty row */
    /* a fresh actor (still at the spawn numbers) starts full; one restored from its record, hurt or given a health keeps it */
    int fresh = a->vlink == GP_VLINK_UNSET && !a->from_record && a->health == a->max_body && a->shield == a->max_shield;
    a->max_body = max_body; a->max_shield = max_shield;
    a->variant = (uint8_t)index; a->vlink = GP_VLINK_LINKED;
    if (fresh) { a->health = max_body; a->shield = max_shield; }
    else {
        a->health = shz_fminf(a->health, max_body);
        a->shield = shz_fminf(a->shield, max_shield);
    }
    remember(g, a);
    return 1;
}

int gameplay_set_actor_variant_tag(gameplay_t *g, int slot, uint32_t variant_tag) {
    return gameplay_set_actor_variant(g, slot, tables_on() ? gameplay_variant_index(variant_tag) : -1);
}

void gameplay_damage_actor(gameplay_t *g, int slot, float damage, const gameplay_world_t *world) {
    gameplay_damage_actor_ex(g, slot, damage, NULL, world);
}

/* The shot volume of a biped. OpenCE tests a shot against the unit's collision MODEL (collisions.c, the model's regions: head, body, legs), which stands as tall as
 * the drawn model, and takes the struck material's z from the model; weapons.bin's height bands (export_weapons.py Bodies) are fractions of the biped tag's
 * `standing collision height`. The port stood every shot capsule on a->height, a number made up for the AI (grunt 0.38, marine and elite the old defaults), which is
 * not either of those: the grunt's head (collision model, head material, bind pose: z 0.355 .. 0.510) sat above its 0.38 capsule, so a pistol shot at the visible
 * head passed over it, and the bands (fractions of 0.55) were read against a 0.38 height, so a hit that did land read a head where the chest is. Dreamcast
 * adaptation of the per-region model test (the port tests one capsule of the actor's radius): the capsule is as tall as the model (`top`), the bands are read against the
 * tag's standing height (`ref`), the autoaim axis (aim.c) stands on the same `ref`. a->height and a->radius stay what the AI, the mover and the melee read.
 * Numbers: biped tags `standing collision height`, collision model z extent in the bind pose (tools/assets/probe_head_volumes.py prints them; tests/test_head_volume.py
 * pins them to the tags). 0: the kind keeps a->height (infection, sentinel, monitor: their height already is the model top). */
typedef struct { float ref, top; } pill_def_t;
static const pill_def_t pill_defs[GP_KINDS] = {
    [GP_CREW] = { 0.64f, 0.637f }, [GP_MARINE] = { 0.64f, 0.637f }, [GP_GRUNT] = { 0.55f, 0.600f }, [GP_JACKAL] = { 0.60f, 0.643f },
    [GP_ELITE] = { 0.80f, 0.787f }, [GP_HUNTER] = { 0.80f, 0.973f }, [GP_FLOODCOMBAT] = { 0.60f, 0.637f }, [GP_CARRIER] = { 0.70f, 0.681f },
};
#define GP_FLOOD_ELITE_FORM_TOP 0.741f   /* the floodcombat elite's collision model top (standing collision height 0.7) */
static float standing_pill(const gameplay_actor_t *a) {
    const pill_def_t *d = a->kind < GP_KINDS ? &pill_defs[a->kind] : NULL;
    if (a->kind == GP_FLOODCOMBAT && a->height >= GP_FLOOD_ELITE_FORM_HEIGHT) return a->height;   /* the elite form, set at the variant link */
    return d && d->ref > 0.0f ? d->ref : a->height;
}
static float standing_top(const gameplay_actor_t *a) {
    const pill_def_t *d = a->kind < GP_KINDS ? &pill_defs[a->kind] : NULL;
    if (a->kind == GP_FLOODCOMBAT && a->height >= GP_FLOOD_ELITE_FORM_HEIGHT) return GP_FLOOD_ELITE_FORM_TOP;
    return d && d->top > 0.0f ? (d->top > d->ref ? d->top : d->ref) : a->height;
}
/* both scale with the crouch (the body's crouching / standing collision heights, actor_height_now over a->height) */
static float crouch_scale(const gameplay_actor_t *a) { return a->height > 0.0f ? actor_height_now(a) / a->height : 1.0f; }
float gameplay_actor_pill_height(const gameplay_actor_t *a) { return standing_pill(a) * crouch_scale(a); }
static float shot_top_now(const gameplay_actor_t *a) { return standing_top(a) * crouch_scale(a); }

/* The part of a hit on a body from the height of the hit point (the DC adaptation above); GP_PART_UNKNOWN without a usable height. */
static uint8_t body_part(float z, const float feet[3], float height) {
    if (!(height > 0.0f) || !finite_float(z)) return GP_PART_UNKNOWN;
    float fraction = (z - feet[2]) / height;
    return fraction >= GP_PART_HEAD_FRAC ? GP_PART_HEAD : fraction >= GP_PART_CHEST_FRAC ? GP_PART_CHEST : GP_PART_GUT;
}

/* A hit context; dir need not be unit. */
static void fill_hit(gameplay_hit_t *h, unsigned kind, const float dir[3], const float point[3], unsigned part, int source) {
    dce_memset(h, 0, sizeof(*h));
    unit_dir(dir, h->dir);
    if (point) dce_memcpy(h->point, point, sizeof(h->point));
    h->part = (uint8_t)part; h->kind = (uint8_t)kind; h->source = (int16_t)source;
}

/* Three overlapping spheres approximate a body capsule. Only fired shots do the
 * square roots; broad-phase squared bounds reject most actors first. sphere (optional) gets the sphere that was hit first
 * (0 legs, 1 gut, 2 head); the damage part comes from the hit point's height band instead (body_part), the spheres overlap. */
static float body_hit(const float origin[3], const float dir[3], const float feet[3],
                      float height, float radius, float limit, int *sphere) {
    float nearest = limit;
    shz_vec3_t ray_origin = shz_vec3_init(origin[0], origin[1], origin[2]);
    shz_vec3_t ray_dir = shz_vec3_init(dir[0], dir[1], dir[2]);
    for (int s = 0; s < 3; s++) {
        shz_vec3_t center = shz_vec3_init(feet[0], feet[1], feet[2] + radius + s * (height * 0.5f - radius));
        shz_vec3_t delta = shz_vec3_sub(center, ray_origin);
        float along = shz_vec3_dot(delta, ray_dir);
        float radial2 = shz_vec3_dot(delta, delta) - along * along;
        float rr = radius * radius;
        if (radial2 > rr || along + radius < 0.0f || along - radius >= nearest) continue;
        float hit = along - shz_sqrtf(rr - radial2);
        hit = shz_fmaxf(hit, 0.0f);
        if (hit < nearest) { nearest = hit; if (sphere) *sphere = s; }
    }
    return nearest;
}

/* The volume a shot or a blow tests an actor against: its feet, height and radius as body_hit takes them. For every kind it is the actor's own pill. The sentinel
 * is the exception: its `pos` is the CENTRE of its model (bipd flags flying + pill_centered_at_origin + spherical, bipeds.c:665-694 puts the physics sphere at the origin, :952
 * does not lift a flying biped), the collision model spans z -0.200 .. +0.233 about it (x -0.34 .. 0.45, y +-0.26: probe_actor_kinds.py), while `height` 0.233 and `radius`
 * 0.38 stand on `pos` like a biped's: body_hit's spheres then sat at 0.38, 0.117, -0.147 above pos, a column from -0.53 to +0.76 (docs/archive/campaign/CAMPAIGN_RUNTIME.md, lane C item 4: three
 * times the model's height, 0.38 wide for a body 0.52 wide), so a shot a hand above or below a sentinel hit it. Dreamcast adaptation of OpenCE's per-region collision model
 * test (the port tests capsules everywhere): one sphere of the model's half-width R = 0.26 at the middle of the model's z extent (0.0165 above pos). Difference: the
 * sphere is as wide as the model's narrow axis, so a shot at the ends of its 0.79 length (x past +-0.26) misses; it reaches 0.04 above and below the model.
 * Only the shot tests use it (hitscan, the player's melee fan, projectiles, the AI's flat ray, the friend pills of the line of fire, the Flood's blow): `pos`, `height`
 * and `radius` themselves stay (body_part's bands are fractions of that height from pos, the weapons.bin body bands are tuned to it, aim.c and level.c read them). */
#define GP_SENTINEL_VOLUME_RADIUS 0.26f
#define GP_SENTINEL_VOLUME_Z 0.0165f   /* (-0.1997 + 0.2329) / 2 above the origin */
typedef struct { float feet[3], height, radius; } volume_t;
static volume_t body_volume(const gameplay_actor_t *a) {
    volume_t v = { { a->pos[0], a->pos[1], a->pos[2] }, shot_top_now(a), a->radius };   /* J2a: the crouching height while crouched; the model's top (shot_top_now) */
    if (a->kind == GP_SENTINEL_K) {
        v.radius = GP_SENTINEL_VOLUME_RADIUS; v.height = 2.0f * GP_SENTINEL_VOLUME_RADIUS;
        v.feet[2] = a->pos[2] + GP_SENTINEL_VOLUME_Z - GP_SENTINEL_VOLUME_RADIUS;
    }
    return v;
}

float gameplay_ray_actors(const gameplay_t *g, const float origin[3], const float dir[3], float limit) {
    float nearest = limit;
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        const gameplay_actor_t *a = &g->actors[i];
        if (!a->occupied || a->state == GP_DEAD || g->actor_veiled[i]) continue;   /* the player's reticle: a hidden enemy is not there (ENEMY HIDE) */
        const volume_t v = body_volume(a);
        const float d = body_hit(origin, dir, v.feet, v.height, v.radius, nearest, NULL);
        if (d < nearest) nearest = d;
    }
    return nearest;
}

int gameplay_hitscan(gameplay_t *g, const float origin[3], const float direction[3],
                     float range, float damage, const gameplay_world_t *world) {
    return gameplay_hitscan_kind(g, origin, direction, range, damage, GP_HIT_BULLET, world);
}

int gameplay_hitscan_kind(gameplay_t *g, const float origin[3], const float direction[3],
                          float range, float damage, unsigned kind, const gameplay_world_t *world) {
    if (!valid_pos(origin) || !valid_pos(direction) || !finite_float(range) || range <= 0.0f) return -1;
    float d2 = length2(direction);
    if (d2 < 1.0e-8f || !finite_float(d2)) return -1;
    float inv = shz_inv_sqrtf(d2);
    float dir[3] = { direction[0] * inv, direction[1] * inv, direction[2] * inv };
    float end[3] = { origin[0] + dir[0] * range, origin[1] + dir[1] * range, origin[2] + dir[2] * range };
    float nearest = range * trace(world, origin, end, 0.0f);
    int hit = -1;
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        gameplay_actor_t *a = &g->actors[i];
        if (!a->occupied || a->state == GP_DEAD || g->actor_veiled[i]) continue;   /* the player's shot: a hidden enemy is not there (ENEMY HIDE) */
        volume_t v = body_volume(a);
        float d = body_hit(origin, dir, v.feet, v.height, v.radius, nearest, NULL);
        if (d < nearest) { nearest = d; hit = i; }
    }
    if (hit >= 0) {
        gameplay_actor_t *a = &g->actors[hit];
        if (hostile(g, GP_PLAYER_FACTION, a->faction) || friendly_damage_on(g)) {
            float point[3] = { origin[0] + dir[0] * nearest, origin[1] + dir[1] * nearest, origin[2] + dir[2] * nearest };
            gameplay_hit_t ctx;
            fill_hit(&ctx, kind <= GP_HIT_SCRIPTED ? kind : GP_HIT_BULLET, dir, point, body_part(point[2], a->pos, gameplay_actor_pill_height(a)), -1);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
            dmg_t shot = { .scale = 1.0f, .amount = damage, .attacker = -1, .attacker_faction = GP_PLAYER_FACTION, .slot = WPN_DAMAGE_IMPACT, .weapon = 1,
#else /* POC-ONLY BASELINE */
            dmg_t shot = { .amount = damage, .attacker = -1, .attacker_faction = GP_PLAYER_FACTION, .slot = WPN_DAMAGE_IMPACT, .weapon = 1,
#endif /* POC-ONLY END */
                           .has_z = 1, .point_z = point[2], .dir = dir, .point = point };
            cause_damage(g, hit, &shot, &ctx, g->player_pos, GP_INVALID_ID, world);
            if (a->state != GP_DEAD && hostile(g, GP_PLAYER_FACTION, a->faction)) {
                a->target = -1; a->last_seen = 2.0f;
                dce_memcpy(a->last_target, g->player_pos, sizeof(a->last_target));
            }
        }
    }
    return hit;
}

static int target_position(const gameplay_t *g, const gameplay_actor_t *a, float pos[3]) {
    if (a->target == -1) {
        if (g->player.dead) return 0;
        dce_memcpy(pos, g->player_pos, 3 * sizeof(float));
        pos[2] += player_eye_height(g) * 0.8f; /* Aim at chest in either stance. */
        return 1;
    }
    if (a->target >= 0 && a->target < GP_MAX_ACTORS) {
        const gameplay_actor_t *target = &g->actors[a->target];
        if (target->occupied && target->state != GP_DEAD && hostile(g, a->faction, target->faction)) {
            dce_memcpy(pos, target->pos, 3 * sizeof(float));
            pos[2] += target->height * 0.6f;
            return 1;
        }
    }
    return 0;
}

/* ai_try_to_fight (ai_script.c:3570 external_orders.desired_target_*): a target the unit was told to fight scores as if it were a
 * quarter as far, so it is picked over a nearer one, but only inside the sensing range. */
#define PREFERRED_TARGET_SCALE 0.0625f   /* squared distance */

/* The perception row sense() uses for this actor (src/perception.h): NULL with the flag off, or when the variant has no usable row (max_vision 0). */
static const wpn_percep_t *perception_row(const gameplay_actor_t *a) {
    if (!perception_on) return NULL;
    const wpn_percep_t *row = perception_rows_override ? (a->variant < perception_rows_override_count ? &perception_rows_override[a->variant] : NULL) : wpn_percep_at(a->variant);
    return row && row->max_vision > 0.0f ? row : NULL;
}
/* actor_get_perception_knowledge (actor_perception.c:1298) mapped to the port's state: definite = it perceives a target now (last_seen), searching = it has had one (seen_ever), guard = its
 * encounter has seen an enemy, noncombat = idle. (OpenCE: definite = an acknowledged prop, searching = combat status >= investigate, guard = mode >= combat.) */
static int perception_knowledge(const gameplay_t *g, const gameplay_actor_t *a) {
    if (a->last_seen > 0.0f) return PERCEPTION_DEFINITE;
    if (a->seen_ever) return PERCEPTION_SEARCHING;
    if (a->encounter < GP_ENCOUNTER_SEEN && g->enemy_seen[a->encounter]) return PERCEPTION_GUARD;
    return PERCEPTION_NONCOMBAT;
}
typedef struct { const wpn_percep_t *row; int knowledge, slot; const float *eye; int16_t partial_id; float partial_d2; int16_t accepted_id; float partial_delta;
#if PERCEPTION_ON
    const gameplay_t *g; const gameplay_world_t *world;
#endif
} perception_scan_t;
#if PERCEPTION_ON
/* The point a sight ray aims at on candidate `id` (-1 the player, else an actor slot): the chest, the same point target_position (above) aims at (0.8 eye height / 0.6 height; test_perception_hearing pins the two). */
static void candidate_chest(const gameplay_t *g, int id, float pos[3]) {
    if (id == -1) {
        dce_memcpy(pos, g->player_pos, 3 * sizeof(float));
        pos[2] += player_eye_height(g) * 0.8f;
        return;
    }
    dce_memcpy(pos, g->actors[id].pos, 3 * sizeof(float));
    pos[2] += g->actors[id].height * 0.6f;
}
/* Stage 3: the candidate (id -1 the player, else an actor slot) fired within PERCEPTION_NOISE_TICKS and the actor hears it: UNMISTAKABLE (actor_handle_unit_effect, actors.c:3466-3507), else NONE.
 * The listener's mode is combat once it perceives a target (knowledge searching / definite), else alert; behind = the shot lies behind its facing. */
static int perception_heard(const perception_scan_t *s, const gameplay_actor_t *a, int id, const float at[3]) {
    if (a->ai_flags & GP_AI_DEAF) return PERCEPTION_NONE;   /* ai_set_deaf: actors.c:3466 `if (!deaf && !prop->ignore)` */
    const uint32_t n = shot_noise[id + 1];
    if (!n || ((s->g->tick - (n >> 3)) & 0x1fffffffu) > PERCEPTION_NOISE_TICKS) return PERCEPTION_NONE;
    const float dx = at[0] - s->eye[0], dy = at[1] - s->eye[1], dz = at[2] - s->eye[2];
    const shz_sincos_t sc = shz_sincosf(a->yaw);
    return perception_hears_shot(s->row, shz_mag_sqr3f(dx, dy, dz), shz_vec2_dot(shz_vec2_init(dx, dy), shz_vec2_init(sc.cos, sc.sin)) < 0.0f,
                                 s->knowledge >= PERCEPTION_SEARCHING ? PERCEPTION_MODE_COMBAT : PERCEPTION_MODE_ALERT, (int)(n & 7u));
}
#endif
/* One candidate (id -1 the player, else an actor slot) at `at`, d2 its squared distance: 1 when the actor acknowledges it now. The sighting (full, partial, unmistakable; the target it already
 * fights is seen as a sphere) and the actor's knowledge pick a speed from global_acknowledgement_speeds: instant acknowledges at once, never does not run, the others add awareness each
 * visit until it reaches 1 (perception_accrue); the nearest such candidate is noted. */
static int perception_accepts(perception_scan_t *s, const gameplay_actor_t *a, int id, const float at[3], float d2) {
    const int acknowledged = a->target == id && a->last_seen > 0.0f;   /* the target it perceives now stays acknowledged (prop_acknowledged) */
#if PERCEPTION_ON
    int sighting = perception_sight_ack(s->row, s->knowledge, a->yaw, s->eye, at, acknowledged);
    const int heard = perception_heard(s, a, id, at);   /* perception = max(visibility, audibility): actor_perception.c:4276 */
    if (heard > sighting) sighting = heard;
    const int speed = perception_ack_speed(s->knowledge, sighting);
#else
    const int speed = perception_ack_speed(s->knowledge, perception_sight_ack(s->row, s->knowledge, a->yaw, s->eye, at, acknowledged));
#endif
    if (speed == PERCEPTION_SPEED_NEVER) return 0;
#if PERCEPTION_ON
    float chest[3];   /* the sight ray first (sense() runs the same one on the pick): a candidate behind a wall, seen or heard, never takes the place of the target in view. Test image only: a release image keeps the old order (tracker F21) */
    candidate_chest(s->g, id, chest);
    if (!sight_clear(s->world, s->slot, id, s->eye, chest)) return 0;
#endif
    const float delta = perception_awareness_delta(s->row, speed);
    if (delta >= 1.0f) return 1;
    if (percep_target[s->slot] == id && percep_aware[s->slot] >= 1.0f) { s->accepted_id = (int16_t)id; return 1; }
    if (s->partial_id == PERCEPTION_NO_TARGET || d2 < s->partial_d2) { s->partial_id = (int16_t)id; s->partial_d2 = d2; s->partial_delta = delta; }
    return 0;
}
/* After the scan: the visit stands for GP_MAX_ACTORS / GP_SENSE_BUDGET ticks (sense() runs for each actor that often; exact, see the _Static_assert), so the awareness moves by that many ticks. */
static void perception_accrue(const perception_scan_t *s) {
    if (s->partial_id == PERCEPTION_NO_TARGET) {
        if (s->accepted_id != PERCEPTION_NO_TARGET && s->accepted_id == percep_target[s->slot]) return;   /* an accepted target keeps its clock */
        percep_target[s->slot] = PERCEPTION_NO_TARGET; percep_aware[s->slot] = 0.0f;
        return;
    }
    if (percep_target[s->slot] != s->partial_id) { percep_target[s->slot] = s->partial_id; percep_aware[s->slot] = 0.0f; }
    percep_aware[s->slot] += s->partial_delta * (float)(GP_MAX_ACTORS / GP_SENSE_BUDGET);
    percep_aware[s->slot] = shz_fminf(percep_aware[s->slot], 1.0f);   /* 0 .. 1 (acknowledged at 1) */
}
static void sense(gameplay_t *g, gameplay_actor_t *a, const gameplay_world_t *world) {
    if ((a->weapon == GP_NO_WEAPON && !melee_kind(a->kind)) || a->faction == GP_NEUTRAL || (a->ai_flags & GP_AI_BRAINDEAD)) return;   /* an unarmed actor never fights (a Flood form does, by melee) */
    const wpn_percep_t *pp = perception_row(a);   /* stage 1: the actor tag's distances and cone; NULL = the flat 18 wu */
    const int knowledge = pp ? perception_knowledge(g, a) : 0;
    const float reach = pp ? perception_max_distance(pp, knowledge) : 18.0f;
    const float eye[3] = { a->pos[0], a->pos[1], pp ? a->pos[2] + actor_height_now(a) * 0.7f : 0.0f };   /* only the perception path reads it */
#if PERCEPTION_ON
    perception_scan_t scan = { pp, knowledge, (int)(a - g->actors), eye, PERCEPTION_NO_TARGET, 0.0f, PERCEPTION_NO_TARGET, 0.0f, g, world };
#else
    perception_scan_t scan = { pp, knowledge, (int)(a - g->actors), eye, PERCEPTION_NO_TARGET, 0.0f, PERCEPTION_NO_TARGET, 0.0f };
#endif
    float best = reach * reach;
#if PERCEPTION_ON
    if (pp && shot_noise_last && g->tick + 1u - shot_noise_last <= PERCEPTION_NOISE_TICKS) {   /* a shot is fresh: a shooter past the sight reach may be heard (40 wu cluster gate) */
        const float hear = shz_fminf(pp->hearing_distance, PERCEPTION_HEAR_CLUSTER);
        if (hear > reach) best = hear * hear;
    }
#endif
    int target = -2;
    if (a->target >= 0 && a->target < GP_MAX_ACTORS && (g->actors[a->target].ai_flags & GP_AI_IGNORED)) { a->target = -2; a->last_seen = 0.0f; }   /* disregarded since it was seen */
    if (a->target == -1 && g->player_ignored) { a->target = -2; a->last_seen = 0.0f; }   /* the player disregarded since he was seen */
    if (a->ai_flags & GP_AI_BLIND) {   /* ai_set_blind: actor_perception.c:4007 / :4173 give every prop visibility none for a blind encounter, so nothing is acquired by sight; what it already perceives runs down (last_seen) */
        if (a->last_seen <= 0.0f) a->target = -2;
        return;
    }
    if (!g->player.dead && !g->player_ignored && g->player.camo <= 0.5f && hostile(g, a->faction, GP_PLAYER_FACTION)) {   /* ai_disregard (players): ai_script.c:4044; actor_perception.c :4181: active camouflage above 0.5 makes the player invisible to its enemies */
        float d2 = distance2(a->pos, g->player_pos);
        if (a->prefer == GP_PREFER_PLAYER || g->player_preferred) d2 *= PREFERRED_TARGET_SCALE;
        if (d2 < best) {
            const float seen_at[3] = { g->player_pos[0], g->player_pos[1], g->player_pos[2] + GP_PLAYER_HEIGHT * 0.5f };
            if (!pp || perception_accepts(&scan, a, -1, seen_at, d2)) { best = d2; target = -1; }
        }
    }
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        const gameplay_actor_t *b = &g->actors[i];
        if (!b->occupied || b->state == GP_DEAD || (b->ai_flags & GP_AI_IGNORED) || !hostile(g, a->faction, b->faction)) continue;   /* ai_disregard */
#if GP_ACTOR_CAMO
        if (g->actor_camo[i] > 0.5f) continue;   /* #140 actor_perception.c:4066 / :4181-4184: active camouflage above 0.5 hides a unit from its enemies */
#endif
        float d2 = distance2(a->pos, b->pos);
        if ((a->prefer >= 0 && b->encounter == (uint16_t)a->prefer) || (b->ai_flags & GP_AI_PREFERRED)) d2 *= PREFERRED_TARGET_SCALE;
        if (d2 < best) {
            const float seen_at[3] = { b->pos[0], b->pos[1], b->pos[2] + b->height * 0.5f };
            if (!pp || perception_accepts(&scan, a, i, seen_at, d2)) { best = d2; target = i; }
        }
    }
    if (pp) perception_accrue(&scan);
    if (target == -2) { if (a->last_seen <= 0.0f) a->target = -2; return; }
    int16_t previous = a->target;
    a->target = (int16_t)target;
    float to[3], from[3] = { a->pos[0], a->pos[1], a->pos[2] + actor_height_now(a) * 0.7f };
    if (target_position(g, a, to) && sight_clear(world, (int)(a - g->actors), target, from, to)) {   /* PVS gate, then the sheet-free sight ray */
        a->last_seen = 2.0f;
        if (a->encounter < GP_ENCOUNTER_SEEN) g->enemy_seen[a->encounter] = g->tick + 1u;   /* encounter->enemy_visible_timer = 0 (encounters.c:3261) */
        dce_memcpy(a->last_target, to, sizeof(to));
        /* WP7: sense() no longer writes the facing. It snapped the body to the target here, and move_actor snapped it back to the goal on the
         * actor's next move slot: the yaw flip-flop. The facing has one owner now, move_actor (turn rate limited, below). */
    } else a->target = previous;
}

/* ---- facing and the throttle gate (WP7) ----
 * OpenCE: a biped under throttle turns at its tag's moving_turning_speed per second (bipeds.c:3417-3450, the step is that / TICKS_PER_SECOND)
 * toward the desired facing; actor_move_throttle (actor_moving.c:2399-2670) opens the throttle only when the facing is within
 * begin_movement_angle of the desired movement direction (facing_allows_movement = facing_dot > minimum_facing_dot, default cos 30 deg :2416,
 * the tag's begin_movement_angle cosine beyond 0.8 wu :2482; 0.95 when a wall lies within 0.4 wu ahead :2613-2636).
 * Dreamcast values: the tags' own are not exported to the port. 300 deg/s is the a10 cyborg's moving_turning_speed (docs/archive/campaign/CAMPAIGN_PRESENTATION.md
 * recorded-biped table), the default here; WP7b turn_step_of gives the elite and grunt their own. 30 deg is OpenCE's fallback value
 * (HYPOTHESIS: the a10 actor tags keep it). The wall test is the previous tick's blocked move (a->blocked) instead of OpenCE's 0.4 wu BSP line
 * test, which would add a world trace per moving actor per tick. */
#define GP_TURN_STEP (5.2359878f * (1.0f / 30.0f))   /* 300 degrees a second, radians per tick */
#define GP_BEGIN_MOVE_ANGLE 0.5235988f                /* acos(0.8660254) */
#define GP_BEGIN_MOVE_ANGLE_WALL 0.3175604f           /* acos(0.95) */

/* WP7b per kind turning speed (bipeds.c:3417-3450 moving_turning_speed / TICKS_PER_SECOND). Values as read from the a10 bipd tags by the
 * investigation behind this change (cyborg and elite 5.894 rad/s = 338 deg/s, marine / crewman / captain 5.236 = 300, grunt 3.1416 = 180);
 * I did not re-read the tags. The port has no cyborg or captain kind: GP_MARINE stands for the marine, captain and armored marine (300).
 * Jackal and hunter: not read, they keep the old 300 (HYPOTHESIS). */
static float turn_step_of(int kind) {
    const kind_def_t *k = kind_def((unsigned)kind);
    if (k) return k->turn * (1.0f / 30.0f);   /* Flood forms 5.894 (the elite's), sentinel 5.236, monitor 10.472: the bipd tags' moving turning speed */
    return kind == GP_ELITE ? 5.894f * (1.0f / 30.0f) : kind == GP_GRUNT ? 3.1416f * (1.0f / 30.0f) : GP_TURN_STEP;
}

/* actr flags standing_must_move_forward (bit 14) / crouching_must_move_forward (bit 15): actor_moving.c:3338-3349 clears moving_forced_by_aiming
 * for the one that matches the stance (`crouch ? crouching : standing`). action_fight.c:104 sets moving_crouch FALSE, so a fighting unit reads the
 * STANDING bit. As read by the investigation behind this change (the actr tags were not re-read by me): elite, grunt and the armored marine have
 * neither bit, the captain has both, the crewman the crouching bit only, so only the captain turns to its movement and plays move-front. The port
 * has no captain kind (it is a GP_MARINE here and strafes: a difference) and no crouching move, so every kind uses the aimed facing and there is
 * no per-kind switch; add one here the day a kind with the standing bit exists.
 * #518 (tags re-read, tools/assets/probe_actor_kinds.py a50): the HUNTER's actr has standing_must_move_forward (with crouch_when_guarding and
 * start_firing_before_aligned), so it never strafes or backs up: it faces its movement and plays move-front (must_move_forward below). */
static int must_move_forward(const gameplay_actor_t *a) { return a->kind == GP_HUNTER; }

static float wrap_pi(float angle) {
    if (!(angle > -1000.0f && angle < 1000.0f)) return 0.0f;   /* NaN, infinity or a runaway yaw: never spin in the loops below */
    while (angle > 3.14159265f) angle -= 6.2831853f;
    while (angle < -3.14159265f) angle += 6.2831853f;
    return angle;
}

/* Turns *yaw toward `want` by at most one tick of turning; returns the angle still to turn (signed). */
static float turn_toward(float *yaw, float want, float max_step) {
    float diff = wrap_pi(want - *yaw);
    float step = diff > max_step ? max_step : diff < -max_step ? -max_step : diff;
    *yaw = wrap_pi(*yaw + step);
    return diff - step;
}

/* No movement this tick: the body faces what the unit perceives (the old sense() snap, now at the turning rate). */
static void face_target(gameplay_actor_t *a) {
    if (a->last_seen <= 0.0f || a->target == -2) return;
    float want = shz_atan2f(a->last_target[1] - a->pos[1], a->last_target[0] - a->pos[0]);
    if (a->dcrouch & GP_DCROUCH_FIXED) want = (float)a->dcrouch_yaw * (6.2831853f / 256.0f) - 3.14159265f;   /* actor_moving.c:3402-3408: the fixed stationary facing */
    turn_toward(&a->yaw, want, turn_step_of(a->kind) * (float)gp_cur_n);   /* gp_cur_n: the ticks a tiered step covers (1 outside move_actor) */
}

/* ---- J2a: the defensive crouch (docs/archive/feature/ENEMY_BEHAVIOUR.md "J2a"), OpenCE's for the actr kinds weapons.bin v7 carries a defense row for (the Jackal's
 * `hide behind shield`). JACKAL_CROUCH 0 turns it off without a data rebuild (the lead's kill switch): the actors stand as before. ---- */
#ifndef JACKAL_CROUCH
#define JACKAL_CROUCH 1
#endif

/* The defense row of a modelled kind, whatever the kill switches (J2b's cover in src/ai.c has its own, JACKAL_COVER). */
const wpn_defense_t *gameplay_actor_defense(const gameplay_actor_t *a) {
    if (!a || !tables_on() || a->vlink != GP_VLINK_LINKED) return NULL;
    const wpn_defense_t *d = wpn_defense_of(wpn_ai_fire_at(a->variant));
    return d && d->crouch_type == WPN_CROUCH_HIDE_BEHIND_SHIELD ? d : NULL;
}
static const wpn_defense_t *actor_defense(const gameplay_actor_t *a) { return JACKAL_CROUCH ? gameplay_actor_defense(a) : NULL; }

/* F-GRUNT-PANIC: a defense row of any modelled kind (weapons.bin carries the Grunt's and the Elite's panic block besides the Jackal's; a10 only the Jackal's). */
const wpn_defense_t *gameplay_actor_panic_defense(const gameplay_actor_t *a) {
    if (!a || !tables_on() || a->vlink != GP_VLINK_LINKED) return NULL;
    return wpn_defense_of(wpn_ai_fire_at(a->variant));
}

/* The crouching height of the unit's collision body (its standing height scaled by the body's crouching / standing collision heights). */
static float crouched_height(const gameplay_actor_t *a) {
    const wpn_body_t *b = actor_body(a);
    if (b && b->standing_height > 0.0f && b->crouching_height > 0.0f) return a->height * (b->crouching_height / b->standing_height);
    return a->height;
}
/* The body height now: the unit's standing height, or the crouching height of its collision body while it crouches (the capsule the shots test,
 * the eye the sight and the shots start from; bipeds.c's pill follows the unit's crouch). */
static float actor_height_now(const gameplay_actor_t *a) { return (a->dcrouch & GP_DCROUCH_DOWN) ? crouched_height(a) : a->height; }
void gameplay_set_actor_muzzle(gameplay_t *g, int slot, const float pos[3], unsigned weapon) {
    if (slot < 0 || slot >= GP_MAX_ACTORS) return;
    dce_memcpy(g->actor_muzzle[slot], pos, sizeof(g->actor_muzzle[slot]));
    g->actor_muzzle_tick[slot] = g->tick;
    g->actor_muzzle_weapon[slot] = (uint8_t)weapon;
}

float gameplay_actor_crouch_eye(const gameplay_actor_t *a) { return crouched_height(a) * 0.7f; }   /* the eye of sense() / attack() while crouched */

/* _actor_threat_visible_facing_me for the unit's target (actor_perception.c:1625-1690): a fully visible enemy whose quantized facing is <= 2 (:3956-3988):
 * facing = -aiming . actor_to_prop > 0.5, or > 0 with the miss distance sqrt(1 - facing^2) x distance under 1.5 wu. Dreamcast: the port perceives one
 * target, not every acknowledged prop; `visible` is "seen at its latest sense pass": sense() resets last_seen to 2 s when the sight ray is clear and
 * visits each actor every GP_MAX_ACTORS / GP_SENSE_BUDGET ticks, so a value within that period (+1 tick) of 2 s is a sighting that still holds
 * (HYPOTHESIS: a hit also refreshes last_seen; OpenCE's visibility is the perception's, not the fire model's); an actor target's aiming vector is its facing. */
#define GP_SIGHT_FRESH (2.0f - (float)(GP_MAX_ACTORS / GP_SENSE_BUDGET + 1) * GP_STEP)
static int threat_facing_me(const gameplay_t *g, const gameplay_actor_t *a) {
    if (!(a->last_seen > GP_SIGHT_FRESH) || a->target == -2) return 0;
    shz_vec3_t aim, at;
    if (a->target == -1) {
        aim = shz_vec3_init(g->player_aim[0], g->player_aim[1], g->player_aim[2]);
        at = shz_vec3_init(g->player_pos[0], g->player_pos[1], g->player_pos[2]);
    } else {
        const gameplay_actor_t *b = &g->actors[a->target];
        if (!b->occupied || b->state == GP_DEAD) return 0;
        shz_sincos_t sc = shz_sincosf(b->yaw);
        aim = shz_vec3_init(sc.cos, sc.sin, 0.0f);
        at = shz_vec3_init(b->pos[0], b->pos[1], b->pos[2]);
    }
    shz_vec3_t to = shz_vec3_sub(at, shz_vec3_init(a->pos[0], a->pos[1], a->pos[2]));   /* actor_to_prop, before its normalisation */
    float d2 = shz_vec3_dot(to, to), a2 = shz_vec3_dot(aim, aim);
    if (!(d2 > 1.0e-8f) || !(a2 > 1.0e-8f)) return 0;
    float facing = -shz_vec3_dot(aim, to) * shz_inv_sqrtf(d2 * a2);
    if (facing <= 0.0f) return 0;
    return facing > 0.5f || (1.0f - facing * facing) * d2 < 1.5f * 1.5f;
}
int gameplay_actor_sees_target(const gameplay_actor_t *a) { return a && a->target != -2 && a->last_seen > GP_SIGHT_FRESH; }

/* F-GRUNT-GRENADE: the danger emotion (actor_perception.c:3361-3411: perceived_danger follows instantaneous_danger by 1 - exp(-0.0462) = 4.52 % a tick; the actr's
 * attacking evasion threshold is the limit actions.c:4321 handle_evasion tests). Instantaneous (the threat classes of :1625-1725, highest wins): damaging me 2.0, extremely close
 * (visible, facing <= 2, under 2 wu, not charging) 1.8, shooting at me (facing 0) 1.6, shooting near me (facing <= 1) 1.2, visible aiming at me (facing 0) 0.7. The facing is the
 * quantized one of :3956-3988 (> 0.9925 or a miss under 0.5 wu: 0; > 0.9063 or under 1.5 wu: 1; > 0.5: 2). Dreamcast: the port perceives one target, "shooting" is the player's
 * shot within GP_DANGER_SHOT_TICKS (HYPOTHESIS: OpenCE's unit effect lasts that long), an actor target never shoots (no effect stamp), stored in hundredths in a byte. Only a
 * variant that decides by danger (grenade stimulus 2) runs it. */
#define GP_DANGER_SHOT_TICKS 15
static int is_berserk(const gameplay_actor_t *a);
static int facing_quant(const gameplay_t *g, const gameplay_actor_t *a, float *distance) {
    if (!gameplay_actor_sees_target(a)) return 5;
    shz_vec3_t aim, at;
    if (a->target == -1) {
        aim = shz_vec3_init(g->player_aim[0], g->player_aim[1], g->player_aim[2]);
        at = shz_vec3_init(g->player_pos[0], g->player_pos[1], g->player_pos[2]);
    } else {
        const gameplay_actor_t *b = &g->actors[a->target];
        if (!b->occupied || b->state == GP_DEAD) return 5;
        shz_sincos_t sc = shz_sincosf(b->yaw);
        aim = shz_vec3_init(sc.cos, sc.sin, 0.0f);
        at = shz_vec3_init(b->pos[0], b->pos[1], b->pos[2]);
    }
    shz_vec3_t to = shz_vec3_sub(at, shz_vec3_init(a->pos[0], a->pos[1], a->pos[2]));
    const float d2 = shz_vec3_dot(to, to), a2 = shz_vec3_dot(aim, aim);
    if (!(d2 > 1.0e-8f) || !(a2 > 1.0e-8f)) return 5;
    *distance = shz_sqrtf(d2);
    const float facing = -shz_vec3_dot(aim, to) * shz_inv_sqrtf(d2 * a2);
    if (facing <= 0.0f) return 5;
    const float miss = facing >= 1.0f ? 0.0f : shz_sqrtf(1.0f - facing * facing) * *distance;
    return facing > 0.9925f || miss < 0.5f ? 0 : facing > 0.9063f || miss < 1.5f ? 1 : facing > 0.5f ? 2 : 5;
}
static void danger_step(gameplay_t *g, const gameplay_actor_t *a, int slot) {
    unsigned instant = 0;
    if (a->current_body_damage > 0.0f || a->current_shield_damage > 0.0f) instant = 200;
    else {
        float distance = 0.0f;
        const int q = facing_quant(g, a, &distance);
        const int shooting = a->target == -1 && g->player_shot_tick && g->tick - g->player_shot_tick <= GP_DANGER_SHOT_TICKS;
        if (q <= 2 && !is_berserk(a) && distance < 2.0f) instant = 180;
        else if (q == 0 && shooting) instant = 160;
        else if (q <= 1 && shooting) instant = 120;
        else if (q == 0) instant = 70;
    }
    float p = (float)g->gren[slot].danger;
    p += ((float)instant - p) * 0.04516f;
    g->gren[slot].danger = (uint8_t)(instant == 0 && p < 11.0f ? 0.0f : p + 0.5f);   /* the byte stalls under half a step of its target; the floor is nothing */
}

/* ---- H2: the Hunter's berserk (docs/archive/feature/ENEMY_BEHAVIOUR.md "H2"). hunter_decide_action (actor_type_hunter.c:53-115) raises berserk_type from damage (level 3,
 * actions.c:1281-1303) and from an attached delayed projectile (level 4, :1672-1705); actor_action_handle_berserk_transition(actor, 3) (actions.c:3158-3176)
 * makes the unit berserk (actor_berserk, actor_perception.c:2968-3010): forced_to_charge, hard pings ignored. HUNTER_BERSERK 0 turns it off without a
 * data rebuild (the lead's kill switch). The numbers are the variant row's (weapons.bin AI fire bytes, 0 unless a Hunter: nothing else is berserk). ---- */
#ifndef HUNTER_BERSERK
#define HUNTER_BERSERK 1
#endif
static int is_berserk(const gameplay_actor_t *a) { return (a->ping_flags & GP_UNIT_BERSERK) != 0; }
int gameplay_actor_berserk(const gameplay_actor_t *a) { return a && HUNTER_BERSERK && is_berserk(a); }
static const wpn_ai_fire_t *berserk_row(const gameplay_actor_t *a) {
    if (!HUNTER_BERSERK || a->kind != GP_HUNTER || !tables_on() || a->vlink != GP_VLINK_LINKED) return NULL;
    const wpn_ai_fire_t *p = wpn_ai_fire_at(a->variant);
    return p && p->berserk_threshold_pc ? p : NULL;   /* a weapons.bin from before H2 has no berserk numbers */
}
float gameplay_actor_berserk_range(const gameplay_actor_t *a) {
    const wpn_ai_fire_t *p = a ? berserk_row(a) : NULL;
    return p ? (float)p->berserk_range_hi_dwu * 0.1f : 0.0f;
}
/* actor_berserk: the emotion and unit flag 7 (_unit_ignore_hard_pings_bit) follow each other (:2990-2996) */
static void set_berserk(gameplay_actor_t *a, int on) {
    if (on) a->ping_flags |= (uint8_t)(GP_UNIT_BERSERK | GP_UNIT_IGNORE_HARD_PINGS);
    else a->ping_flags &= (uint8_t)~(GP_UNIT_BERSERK | GP_UNIT_IGNORE_HARD_PINGS);
}
void gameplay_actor_script_berserk(gameplay_actor_t *a, int on) {
    if (!a) return;
    if (on) a->ai_flags |= GP_AI_FORCE_BERSERK; else a->ai_flags &= (uint16_t)~GP_AI_FORCE_BERSERK;
    set_berserk(a, on);
}
/* actions.c:1281-1303: was damaged, recent body damage over the amount and body vitality under the threshold -> level 3 >= the hunter's 3: berserk
 * (no roll, no shield test). Dreamcast: evaluated as the damage lands (OpenCE: the same tick's decision, with the same post-damage numbers). */
static void berserk_from_damage(gameplay_actor_t *a) {
    const wpn_ai_fire_t *p = berserk_row(a);
    if (!p || is_berserk(a) || a->max_body <= 0.0f) return;
    if (a->recent_body_damage > (float)p->berserk_amount_pm * 0.001f && a->health / a->max_body < (float)p->berserk_threshold_pc * 0.01f) set_berserk(a, 1);
}
/* Every tick, with the emotions (actors.c:4212-4214): actor_emotion_update ends berserk once the unit has no combat status or is out of combat mode
 * (actor_perception.c:3336-3344: the port's unit with no target sighting); the attached projectile trigger rolls every decision (actions.c:1672-1705:
 * combat_status >= 5, the target within the upper berserk firing range, `berserk grenade chance`). */
static void berserk_update(gameplay_t *g, gameplay_actor_t *a, int slot) {
    if (a->ai_flags & GP_AI_FORCE_BERSERK) { set_berserk(a, 1); return; }   /* ai_berserk true: the script's emotion, not the unit's own rule (the Hunter's thresholds) */
    const wpn_ai_fire_t *p = berserk_row(a);
    if (!p) { if (is_berserk(a)) set_berserk(a, 0); return; }
    const int engaged = a->target != -2 && a->last_seen > 0.0f;
    if (is_berserk(a)) { if (!engaged) set_berserk(a, 0); return; }
    float to[3];
    if (!engaged || !gameplay_actor_sees_target(a) || !gameplay_actor_attached_delayed(g, slot) || !target_position(g, a, to)) return;
    const float range = (float)p->berserk_range_hi_dwu * 0.1f;
    if (distance2(a->pos, to) < range * range && aif_unit(&g->rng) < (float)p->berserk_grenade_pc * 0.01f) set_berserk(a, 1);
}
int gameplay_actor_threat_facing(const gameplay_t *g, const gameplay_actor_t *a) { return g && a && threat_facing_me(g, a); }
uint32_t gameplay_random(gameplay_t *g) { return random_next(g); }
float gameplay_random_unit(gameplay_t *g) { return aif_unit(&g->rng); }

/* actor_emotion_update's defensive crouch (actor_perception.c:3581-3680) for `hide behind shield`, then the unit's crouch (actor_moving.c:3161-3170,
 * :3431-3451: a fighting unit's moving_crouch is FALSE, action_fight.c:109-110, so it crouches only standing still) and the fixed facing
 * (actor_looking.c:1868-1919, actor_stimulus.c:1099-1124). Every tick, as OpenCE's emotion update. Dreamcast: the defending threshold is not used
 * (the port has no currently_defending emotion; the Jackals' two thresholds are equal, 0.01); abandoning the facing does not raise perceived_danger
 * (the port has no danger emotion). */
static void defensive_crouch_update(const gameplay_t *g, gameplay_actor_t *a) {
    const wpn_defense_t *d = gameplay_actor_defense(a);
    if (!d) {
        uint8_t keep = (a->dcrouch & GP_DCROUCH_HELD) ? (uint8_t)(GP_DCROUCH_HELD | GP_DCROUCH_DOWN) : 0u;
        if (gameplay_actor_panic_defense(a) || a->kind == GP_CREW) {   /* F-GRUNT-PANIC: a Grunt / Elite keeps src/ai.c's flee and cower bits and crouches standing still in them (action_guard.c cower: stationary_crouch); #11: the crew's initial flee (ai.c crew_flee) too */
            keep |= (uint8_t)(a->dcrouch & GP_DCROUCH_AI);
            if ((a->dcrouch & (GP_DCROUCH_SEEK | GP_DCROUCH_COWER)) && !a->moving) keep |= GP_DCROUCH_DOWN;
        }
        a->dcrouch = keep; a->dcrouch_timer = 0;
        return;
    }   /* a bot held crouched by the level stays so */
    if (!JACKAL_CROUCH) {   /* the J2a kill switch: no defensive crouch; J2b / J2c's flee and cower (src/ai.c, their own switches) still crouch the body */
        a->dcrouch &= (uint8_t)GP_DCROUCH_AI; a->dcrouch_timer = 0;
        if ((a->dcrouch & (GP_DCROUCH_SEEK | GP_DCROUCH_COWER)) && !a->moving) a->dcrouch |= GP_DCROUCH_DOWN;
        return;
    }
    if (a->dcrouch_timer) a->dcrouch_timer--;
    else {
        float shield = a->max_shield > 0.0f ? a->shield / a->max_shield : 0.0f;   /* input.shield_vitality */
        int crouch = shield > d->threshold_attacking && threat_facing_me(g, a);
        if ((a->dcrouch & GP_DCROUCH_WANT) && !crouch) {
            a->dcrouch &= (uint8_t)~GP_DCROUCH_WANT;
            a->dcrouch_timer = d->min_stand_time > 0.0f ? (uint16_t)(d->min_stand_time * 30.0f) : 45;   /* (short)(0.01 x 30) = 0: the Jackal may crouch again at once */
        } else if (!(a->dcrouch & GP_DCROUCH_WANT) && crouch) {
            a->dcrouch |= GP_DCROUCH_WANT;
            a->dcrouch_timer = d->min_crouch_time > 0.0f ? (uint16_t)(d->min_crouch_time * 30.0f) : 45;
        }
    }
    /* J2b / J2c: the flee and the cowering guard crouch standing still too (action_flee.c control and action_guard.c control: stationary_crouch TRUE,
     * moving_crouch FALSE) */
    int down = (a->dcrouch & (GP_DCROUCH_WANT | GP_DCROUCH_SEEK | GP_DCROUCH_COWER)) && !a->moving;
    if (!down) { a->dcrouch &= (uint8_t)~(GP_DCROUCH_DOWN | GP_DCROUCH_FIXED); return; }
    a->dcrouch |= GP_DCROUCH_DOWN;
    if (!(a->dcrouch & GP_DCROUCH_WANT)) { a->dcrouch &= (uint8_t)~GP_DCROUCH_FIXED; return; }   /* the fixed facing is the defensive crouch's (actor_looking.c:1868) */
    if (!(d->flags & WPN_DEFENSE_FIXED_CROUCH_FACING) || a->last_seen <= 0.0f || a->target == -2) return;
    float to = shz_atan2f(a->last_target[1] - a->pos[1], a->last_target[0] - a->pos[0]);   /* the desired aiming, in 2D */
    if (!(a->dcrouch & GP_DCROUCH_FIXED)) {
        if (shz_cosf(wrap_pi(a->yaw - to)) > 0.9f) {   /* :1872-1876 aligned: the facing is fixed where the body faces */
            a->dcrouch |= GP_DCROUCH_FIXED;
            a->dcrouch_yaw = (uint8_t)((int)((wrap_pi(a->yaw) + 3.14159265f) * (256.0f / 6.2831853f) + 0.5f) & 255);
        }
    } else if (d->stationary_facing_angle > 0.0f) {
        float fixed = (float)a->dcrouch_yaw * (6.2831853f / 256.0f) - 3.14159265f;
        if (!(shz_cosf(wrap_pi(to - fixed)) > shz_cosf(d->stationary_facing_angle))) {   /* :1886-1912 the aim left the cone: abandon (actor_stimulus.c:1099-1124) */
            a->dcrouch &= (uint8_t)~GP_DCROUCH_FIXED;
            if (d->change_facing_stand_time > 0.0f) {
                a->dcrouch &= (uint8_t)~(GP_DCROUCH_WANT | GP_DCROUCH_DOWN);
                a->dcrouch_timer = (uint16_t)(d->change_facing_stand_time * 30.0f);
            }
        }
    }
}

/* action_fight_perform's `crouch try not to move` (action_fight.c:142-193): a crouching unit near firing positions halts, unless it is moving with no
 * visible enemy facing it and its target is beyond the combat range, or it already stands at its firing position. 1: halt this tick. Dreamcast: the
 * halt holds the body for the tick (src/ai.c keeps its firing position; OpenCE discards it and picks again), and the nearby-firing-positions test
 * (actor_nearby_firing_positions) is taken as true: every encounter unit has positions around it (HYPOTHESIS). */
static int crouch_halts(const gameplay_t *g, const gameplay_actor_t *a) {
    const wpn_defense_t *d = actor_defense(a);
    if (a->ai_flags & GP_AI_ADVANCE) return 0;   /* FIREFIGHT / OUTPOST: tester report b8, the Jackals crouched where they stood; the advance order beats the crouch */
    if (!d || !(a->dcrouch & GP_DCROUCH_WANT) || !(d->flags & WPN_DEFENSE_TRY_NOT_TO_MOVE)) return 0;
    if (a->dcrouch & (GP_DCROUCH_SEEK | GP_DCROUCH_COWER)) return 0;   /* J2b: the flee / guard actions, not action_fight_perform: src/ai.c moves or holds it */
    if (a->moving && !threat_facing_me(g, a)) {
        const wpn_ai_fire_t *f = wpn_ai_fire_at(a->variant);
        float range = f ? (float)f->combat_range_cwu * 0.01f : 0.0f;
        if (a->last_seen <= 0.0f || a->target == -2 || !(distance2(a->pos, a->last_target) < range * range)) return 0;
    } else if (a->goal_valid && distance2(a->pos, a->goal) < 0.25f * 0.25f) return 0;   /* near the current firing position (actor_destination_tolerance, HYPOTHESIS 0.25 wu) */
    return 1;
}

int gameplay_actor_crouch_halts(const gameplay_t *g, const gameplay_actor_t *a) { return g && a && crouch_halts(g, a); }

void gameplay_set_player_aim(gameplay_t *g, const float aim[3]) {
    if (!g || !aim || !valid_pos(aim)) return;
    float m2 = shz_vec3_magnitude_sqr(shz_vec3_init(aim[0], aim[1], aim[2]));
    if (!(m2 > 1.0e-8f)) return;
    float inv = shz_inv_sqrtf(m2);
    for (int k = 0; k < 3; k++) g->player_aim[k] = aim[k] * inv;
}

/* An armed unit that perceives a target. OpenCE: action_fight_control (ai/action_fight.c:100-122) sets look.primary_priority 5 (7 once
 * combat_status >= 5) with the target as the primary direction; the look system aims at it. */
static int engaged_armed(const gameplay_actor_t *a) {
    return a->weapon != GP_NO_WEAPON && a->last_seen > 0.0f && a->target != -2;
}

/* actor_move_calculate_controlled_by_aiming (ai/actor_moving.c:2842-2917), exactly, in 2D. m is the unit movement vector, aim the unit vector to
 * the target, face the current facing (cos yaw, sin yaw). The candidates are front m, back -m, "left" (-m.j, m.i) and "right" (m.j, -m.i)
 * (:2872-2882, directions[2] and [3]); the first is taken, then each later one replaces the best when
 *   aim_dot > best_aim_dot ? (face_dot > best_face_dot || best_face_dot < 0.5) : (face_dot > best_face_dot && aim_dot > 0.5)   (:2913-2916)
 * so the unit keeps the candidate it already faces unless another aims clearly better: no flip-flop at the 45 degree boundary.
 * Returns GP_MOVE_* and writes the candidate's vector to *want. */
static int pick_move_facing(shz_vec2_t m, shz_vec2_t aim, shz_vec2_t face, shz_vec2_t *want) {
    shz_vec2_t cand[4] = { m, shz_vec2_init(-m.x, -m.y), shz_vec2_init(-m.y, m.x), shz_vec2_init(m.y, -m.x) };
    int best = -1;
    float best_aim = 0.0f, best_face = 0.0f;
    for (int i = 0; i < 4; i++) {
        float aim_dot = shz_vec2_dot(cand[i], aim), face_dot = shz_vec2_dot(cand[i], face);
        if (best < 0 || (aim_dot > best_aim ? (face_dot > best_face || best_face < 0.5f) : (face_dot > best_face && aim_dot > 0.5f))) {
            best = i; best_aim = aim_dot; best_face = face_dot;
        }
    }
    *want = cand[best];
    return best;
}

/* Where a unit that walks AT its target prop stops: the two body pills touch, in 2D (the pill is a vertical capsule; heights are not compared).
 * OpenCE (CONFIRMED, re-read 2026-10-20): a charging unit has no stand-off distance of its own. action_charge.c:752-775 sends it with actor_move_to_prop(prop, MAX(1.5,
 * target_range)) and actor_move_keep_moving_past_destination (actor_moving.c:465) so it keeps walking until the strike (:540 distance < 0.8, else the danger range
 * + fudge test :673), and what stops it from walking INTO the player is the biped physics: bipeds.c:2578-2584 collides a living biped with other bipeds
 * (_collision_test_for_bipeds_living_flags 0x20C3A0 holds the bipeds bit; collisions.h:76) as a pill of width biped_get_physics_pill's collision radius
 * (bipeds.c:665-694, collision_move_pill :2633), unless the biped tag sets passes_through_bipeds (bipeds.c:3978). The port's actors do not collide with the player
 * (level.c actor_move is a body sweep against the world), so the touch distance is applied here: a->radius + the target's radius, the sum the pills would keep.
 * Difference: the infection form's tag sets passes_through_bipeds (probe_actor_kinds.py, c10 / c40: flood_infection) and in OpenCE it leaps onto the player and
 * attaches (actor_type_infection.c infection_swarm_control; docs/archive/campaign/CAMPAIGN_RUNTIME.md "AI melee"): the port has no attach, so the form bites from the pill's edge
 * instead of from inside the camera. Returns NULL when the pills already touch (the unit stands, turns to the target and strikes). out gets the point. */
static const float *contact_goal(const gameplay_t *g, const gameplay_actor_t *a, float out[3]) {
    shz_vec2_t to = shz_vec2_init(a->last_target[0] - a->pos[0], a->last_target[1] - a->pos[1]);
    float d2 = shz_vec2_magnitude_sqr(to);
    float other = a->target >= 0 && a->target < GP_MAX_ACTORS && g->actors[a->target].occupied ? g->actors[a->target].radius : GP_PLAYER_RADIUS;
    float reach = a->radius + other;
    if (d2 <= reach * reach) return NULL;
    shz_vec2_t at = shz_vec2_add(shz_vec2_init(a->pos[0], a->pos[1]), shz_vec2_scale(to, 1.0f - reach * shz_inv_sqrtf(d2)));   /* the way to the target minus the touch distance */
    out[0] = at.x; out[1] = at.y; out[2] = a->pos[2];
    return out;
}

/* One walking step of actor `a`: the biped mover when the level supplies it (it keeps per actor state, so it needs the slot), else the plain move. */
static gameplay_move_actor_fn move_actor_fn;
void gameplay_set_move_actor(gameplay_move_actor_fn fn) { move_actor_fn = fn; }
void gameplay_set_vehicle_ops(const gameplay_vehicle_ops_t *ops) { vehicle_ops = ops; }
void gameplay_set_media(int (*media)(void *user, const float from[3], const float to[3], float *fraction, float normal[3])) { media_fn = media; }
static int world_move(gameplay_t *g, gameplay_actor_t *a, const gameplay_world_t *world, const float delta[3]) {
    if (move_actor_fn && world->move) return move_actor_fn(world->user, (int)(a - g->actors), a->pos, delta);
    return world->move ? world->move(world->user, a->pos, delta) : 0;
}

/* The monitor flying a command list's destination. OpenCE units/bipeds.c:3879 gives a flying biped the desired velocity flying_velocity x throttle / 30 per tick, and
 * bipeds.c:2368 (the flying branch of biped_physics_update) changes its velocity by at most flying_acceleration / 30 per tick, flying_deceleration while it slows. The
 * monitor bipd tag (c10 c20 d40, tools/assets/campaign flying read): max velocity 4.0, acceleration 0.2, deceleration 0.25 (wu/s, wu/s per tick). Same step as the baked
 * flight (tools/assets/build_cinematics.py command_list_fly): straight at the point in 3D, stopping on it. DEPARTURE: no flying path navigation, no flying collision
 * (Dreamcast correctness + CPU); the list points are authored in free air. */
#define MONITOR_FLY_VMAX (4.0f / 30.0f)
#define MONITOR_FLY_ACCEL (0.2f / 30.0f)
#define MONITOR_FLY_DECEL (0.25f / 30.0f)
static void monitor_fly(gameplay_actor_t *a) {
    const shz_vec3_t to = shz_vec3_sub(shz_vec3_init(a->goal[0], a->goal[1], a->goal[2]), shz_vec3_init(a->pos[0], a->pos[1], a->pos[2]));
    const float dist = shz_vec3_magnitude(to), speed = shz_vec3_magnitude(shz_vec3_init(a->vel[0], a->vel[1], a->vel[2]));
    if (dist < 0.05f && speed < 0.01f) {   /* on the point */
        for (int k = 0; k < 3; k++) { a->pos[k] = a->goal[k]; a->vel[k] = 0.0f; }
        if (a->state != GP_ATTACK) a->state = GP_IDLE;
        return;
    }
    const int braking = speed * speed >= 2.0f * MONITOR_FLY_DECEL * dist;
    const float want = braking || dist < 1.0e-4f ? 0.0f : shz_fminf(dist, MONITOR_FLY_VMAX) / dist;
    shz_vec3_t change = shz_vec3_sub(shz_vec3_scale(to, want), shz_vec3_init(a->vel[0], a->vel[1], a->vel[2]));
    const float size = shz_vec3_magnitude(change), limit = braking ? MONITOR_FLY_DECEL : MONITOR_FLY_ACCEL;
    if (size > limit) change = shz_vec3_scale(change, limit / size);
    a->vel[0] += change.x; a->vel[1] += change.y; a->vel[2] += change.z;
    for (int k = 0; k < 3; k++) a->pos[k] += a->vel[k];
    if (dist > 1.0e-4f) turn_toward(&a->yaw, shz_atan2f(to.y, to.x), turn_step_of(a->kind));
    if (a->state != GP_ATTACK) a->state = GP_IDLE;   /* no walk clip, and no a->moving: its countdown (update) zeroes vel, which the flight keeps */
}

/* ---- #256 UNSTICK (11-14: "an enemy or bot that pushes against something and does not move for more than 2 s moves in a different direction", every AI unit: Outpost, Firefight, campaign,
 * the bots; never off a ledge). Halo: DCE DEPARTURE. OpenCE's actor handles a blocked path in its own way (the pathfinder's obstacle and the biped's thwarted movement, units/bipeds.c; actor_moving.c
 * control.movement_thwarted, which a->blocked mirrors); it has no timed side step. The watch counts the ticks a walking unit made under half its step AND stayed within 0.5 wu of where the count began
 * (a move that works, or 0.5 wu of progress, starts it over). At GP_UNSTICK_TICKS (2 s) it picks a way: tries 1 and 2 a way 2 wu long, 45 degrees apart from a hash start, not within 45 degrees of
 * where it was pushing; try 3 a step straight back; tries 4 to 6 a 4 wu way; then it stops asking until it has been free for 10 s (a unit boxed in for good costs nothing). A way is open when a ray at the knee
 * height to its end is clear and a ray down at 1 wu and at 2 wu hits floor (never off a ledge). The escape walk (GP_UNSTICK_WALK ticks) replaces the unit's goal in move_actor, then the normal goal
 * comes back. Not under a command list (OBEY: the script owns the walk). No jump or crouch: the actors have neither (the MP bots' own watch, mp_bot.h mp_bot_stuck, hops and crouches). Cost: at most
 * GP_UNSTICK_PER_TICK decisions a tick, each up to 3 rays a way; nothing for a unit that moves. */
#define GP_UNSTICK_TICKS 60
#define GP_UNSTICK_WALK 20
#define GP_UNSTICK_PER_TICK 2
#define GP_UNSTICK_CALM 300
#define GP_UNSTICK_TRIES 6
#define GP_UNSTICK_LOGS 24
/* The watch's state, per actor slot (runtime only: gameplay.h gameplay_unstick_reset): the spot the push is counted from, the escape point, the pushing ticks, the tick it was last asked (low 16
 * bits), the tick of the last escape, the escape walk's ticks left, the tries in a row (24 B a unit); the escapes since the reset (the HITCHX2 rows); the decisions made this tick (at most
 * GP_UNSTICK_PER_TICK: a crowd stuck at once spreads over ticks). One live simulation runs gameplay_update; a checkpoint copy never does. */
static struct { float ref[2], goal[2]; uint16_t push, seen, last; uint8_t until, tries; } unstick[GP_MAX_ACTORS];
static uint16_t unstick_count, unstick_budget;
static void unstick_clear(void) { dce_memset(unstick, 0, sizeof unstick); unstick_count = unstick_budget = 0; }
static void unstick_forget(int slot) { dce_memset(&unstick[slot], 0, sizeof unstick[slot]); }   /* #348: a reused slot walks no escape of the unit before it */
void gameplay_unstick_reset(void) {
    unstick_clear();
#if !DCE_MULTIPLAYER
    dce_memset(gp_rate, 0, sizeof(gp_rate));   /* F-AI-RATE-TIER: a restored timeline starts every enemy NEAR with no keys */
#endif
}
unsigned gameplay_unstick_count(void) { return unstick_count; }
static int unstick_open(const gameplay_world_t *w, const float me[3], float dx, float dy, float length) {
    if (!w || !w->trace) return 1;
    const float a[3] = { me[0], me[1], me[2] + 0.45f }, e[3] = { me[0] + dx * length, me[1] + dy * length, me[2] + 0.45f };
    if (w->trace(w->user, a, e, 0.0f) < 1.0f) return 0;
    for (int k = 1; k <= 2; k++) {
        const float x = me[0] + dx * (float)k, y = me[1] + dy * (float)k, from[3] = { x, y, me[2] + 0.5f }, to[3] = { x, y, me[2] - 0.25f };
        if (w->trace(w->user, from, to, 0.0f) >= 1.0f) return 0;   /* nothing under it: a ledge */
    }
    return 1;
}
/* The escape walk's goal while it runs (1), else 0. */
static int unstick_goal(gameplay_t *g, const gameplay_actor_t *a, float out[3]) {
    const int slot = (int)(a - g->actors);
    if (slot < 0 || slot >= GP_MAX_ACTORS || !unstick[slot].until || (a->ai_flags & GP_AI_OBEY)) return 0;
    unstick[slot].until--;
    out[0] = unstick[slot].goal[0]; out[1] = unstick[slot].goal[1]; out[2] = a->pos[2];
    return 1;
}
/* blocked: the move this tick made under half its step. goal: where the unit was walking. */
static void unstick_watch(gameplay_t *g, gameplay_actor_t *a, const gameplay_world_t *world, const float goal[3], int blocked) {
    const int slot = (int)(a - g->actors);
    if (slot < 0 || slot >= GP_MAX_ACTORS || (a->ai_flags & GP_AI_OBEY)) return;
    __typeof__(unstick[0]) *u = &unstick[slot];
    const uint16_t now = (uint16_t)g->tick;
    const shz_vec2_t here = shz_vec2_init(a->pos[0], a->pos[1]);
    if ((uint16_t)(now - u->seen) > 3u || !blocked || shz_vec2_distance_sqr(here, shz_vec2_init(u->ref[0], u->ref[1])) > 0.25f) { u->ref[0] = a->pos[0]; u->ref[1] = a->pos[1]; u->push = 0; }
    u->seen = now;
    if (!blocked || u->until || (u->push = (uint16_t)(u->push + gp_cur_n)) < GP_UNSTICK_TICKS) return;   /* a tiered step counts its ticks */
    if (unstick_budget >= GP_UNSTICK_PER_TICK) { u->push = GP_UNSTICK_TICKS - 1u; return; }   /* asked again next tick */
    if ((uint16_t)(now - u->last) > GP_UNSTICK_CALM) u->tries = 0;
    u->push = 0;
    if (u->tries >= GP_UNSTICK_TRIES) return;   /* boxed in for good: no more asking until it has been free for GP_UNSTICK_CALM ticks (u->last stays) */
    unstick_budget++;
    u->tries++;
    const shz_vec2_t way = shz_vec2_init(goal[0] - a->pos[0], goal[1] - a->pos[1]);
    const float len = shz_vec2_magnitude(way), length = u->tries >= 4 ? 4.0f : 2.0f;
    const shz_vec2_t head = len > 0.05f ? shz_vec2_scale(way, 1.0f / len) : shz_vec2_init(1.0f, 0.0f);
    uint32_t h = ((uint32_t)slot * 0x9E3779B1u) ^ (g->tick * 0x85EBCA6Bu);
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12;
    shz_vec2_t pick = shz_vec2_init(0.0f, 0.0f);
    int found = 0;
    if (u->tries == 3) { pick = shz_vec2_scale(head, -1.0f); found = unstick_open(world, a->pos, pick.x, pick.y, 2.0f); }   /* a step straight back */
    for (int k = 0; k < 8 && !found; k++) {
        const shz_sincos_t sc = shz_sincosf((float)((h & 0xffu) + (unsigned)k * 32u) * (6.2831853f / 256.0f));
        if (sc.cos * head.x + sc.sin * head.y > 0.7071f) continue;   /* within 45 degrees of where it was pushing: the same way */
        if (unstick_open(world, a->pos, sc.cos, sc.sin, 2.0f)) { pick = shz_vec2_init(sc.cos, sc.sin); found = 1; }
    }
    u->last = now;
    unstick_count++;
    if (unstick_count <= GP_UNSTICK_LOGS)   /* once an escape, the first GP_UNSTICK_LOGS a level: the count goes on in the HITCHX2 rows */
        printf("UNSTICK: slot %d kind %u at (%.1f %.1f %.1f) try %u %s\n", slot, (unsigned)a->kind, a->pos[0], a->pos[1], a->pos[2], (unsigned)u->tries, found ? (u->tries == 3 ? "back" : "round") : "boxed in");
    if (!found) return;
    u->goal[0] = a->pos[0] + pick.x * length; u->goal[1] = a->pos[1] + pick.y * length;
    u->until = GP_UNSTICK_WALK;
}

static void move_actor(gameplay_t *g, gameplay_actor_t *a, const gameplay_world_t *world) {
    const float *goal = NULL;
    float contact[3], escape[3];
    if (a->ai_flags & GP_AI_SEATED) { a->state = GP_IDLE; return; }   /* the seat carries it (level.c vehicle_riders_frame) */
    if (a->ai_flags & GP_AI_BRAINDEAD) { a->state = GP_IDLE; return; }
    if (hovers(a->kind)) {
        /* Dreamcast adaptation (the lane brief: "minimal = stationary hover"): OpenCE flies the sentinel (actr flag `flying`, free flying sidestep 2.0, bipd max
         * velocity 2.25) and the monitor (4.0) along the path and command lists; the port has no flight navigation or flying collision, so they hover
         * where they were placed, turn to what they perceive and fire from there. Difference: no patrol, no evasion, no pursuit. */
        if (a->kind == GP_MONITOR && (a->ai_flags & GP_AI_OBEY) && a->goal_valid) { a->blocked = 0; monitor_fly(a); remember(g, a); return; }   /* a command list's order: fly it */
        a->vel[0] = a->vel[1] = a->vel[2] = 0.0f;
        if (a->state != GP_ATTACK) a->state = GP_IDLE;
        a->blocked = 0;
        face_target(a);
        return;
    }
    if (unstick_goal(g, a, escape)) {
        goal = escape;   /* #256: the escape walk of a unit that pushed against something for 2 s */
    } else if (a->melee_state == GP_MELEE_CHARGE) {
        /* action_charge.c:752-775 actor_move_to_prop: the charge runs at the target, whatever the fight action wanted. A weaponless unit (src/ai.c charge) follows the
         * path points src/ai.c steers it by (its goal_valid can only be that: it fights no firing position); the others, and a unit inside the accept radius, go straight. */
        goal = melee_only(a) && a->goal_valid ? a->goal : contact_goal(g, a, contact);   /* a unit at the pill's edge stands and turns: melee_try_strike needs its alignment */
    } else if (crouch_halts(g, a) && !(a->goal_valid && (a->flags & GP_ACTOR_DANGER))) {   /* a danger goal (src/ai.c danger_tick) outranks the crouch: handle_danger_avoidance runs before the fight action's crouch (actions.c:4433) */
        if (a->state != GP_ATTACK) a->state = GP_IDLE;   /* J2a: halts and shoots crouched (action_fight.c:107-120 shoots at status >= 5) */
        a->blocked = 0;
        face_target(a);
        return;
    } else if (a->goal_valid) {
        goal = a->goal;   /* src/ai.c: a command list's destination, a path point or a firing position */
    } else if ((a->ai_flags & GP_AI_OBEY) || ((a->ai_flags & GP_AI_HOLD) && !(a->ai_flags & GP_AI_ADVANCE) && !(melee_only(a) && a->last_seen > 0.0f && a->target != -2))) {
        a->state = a->state == GP_ATTACK ? GP_ATTACK : GP_IDLE;   /* holds its place; it still shoots (attack()) */
        /* WP7b: a unit that holds its place (src/ai.c sets GP_AI_HOLD only while engaged) faces what it perceives at its turning rate. WP7 had removed
         * the yaw write from sense() and left this branch without a turn, so a unit that arrived kept its walking heading and shot from it. OpenCE:
         * action_fight_control priority 5/7 aims at the target (action_fight.c:100-122) and the biped turns toward the aim (bipeds.c:3417-3516).
         * A command list unit (OBEY) does the same only while it perceives a target and is armed (action_obey.c:1170-1176 targets then), and not
         * while a go-to-and-face order owns the facing (GP_AI_KEEP_YAW: action_obey.c:1146-1160 exact_facing, which src/ai.c cl_perform writes). */
        if ((a->ai_flags & GP_AI_HOLD) || (engaged_armed(a) && !(a->ai_flags & GP_AI_KEEP_YAW))) face_target(a);
        return;
    } else if (a->last_seen > 0.0f && a->target != -2) {
        /* a unit with a gun stops 4 wu off and shoots; a weaponless Flood form has nothing to shoot with and closes in until its melee charge strikes
         * (OpenCE: the weaponless actor charges, ai/actions.c:2255-2350; src/ai.c no longer sends a charging unit to a firing position (gameplay_actor_charges), and the GP_AI_HOLD it sets for a stuck one is ignored above).
         * It closes to the touch distance of the pills (contact_goal). This was a 0.4 wu keep distance on the 3D distance to last_target, whose z is the target's
         * CHEST (player feet + 0.44): the 3D distance never fell under 0.44, so the keep never held and the body walked onto the player's xy (closest 0.02 .. 0.05 wu; in first
         * person it sat inside the camera). The armed 4 wu keep is unchanged. */
        if (melee_only(a)) goal = contact_goal(g, a, contact);
        else if (distance2(a->pos, a->last_target) > 4.0f * 4.0f) goal = a->last_target;
    } else if (a->waypoint < a->waypoint_count) {
        goal = a->waypoints[a->waypoint];
        float dx = goal[0] - a->pos[0], dy = goal[1] - a->pos[1];
        if (shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)) < 0.12f * 0.12f) {
            a->waypoint++;
            remember(g, a);
            goal = a->waypoint < a->waypoint_count ? a->waypoints[a->waypoint] : NULL;
        }
    }
    if (!goal) { if (a->state != GP_ATTACK) a->state = GP_IDLE; a->blocked = 0; face_target(a); return; }
    float dx = goal[0] - a->pos[0], dy = goal[1] - a->pos[1];
    float d2 = shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy));
    if (d2 < 0.0025f) { a->blocked = 0; face_target(a); return; }
    float speed = gameplay_walk_speed(a->kind);
    const int own_slot = (int)(a - g->actors);
    if (own_slot >= 0 && own_slot < GP_MAX_ACTORS && actor_speed_scale[own_slot] > 0.0f) speed *= actor_speed_scale[own_slot];
    else if (own_slot >= 0 && own_slot < GP_MAX_ACTORS && actor_clip_speed[own_slot] > 0.0f) speed = actor_clip_speed[own_slot];   /* F-AI-SPEED step 2: the clip it plays (a scale, FIREFIGHT's bots and giants, wins) */
    float step = speed * (GP_STEP * (float)gp_cur_n);
    float inv = shz_inv_sqrtf(d2);
    if (step * step > d2) step = d2 * inv;
    float delta[3] = { dx * inv * step, dy * inv * step, 0.0f };
    /* The desired facing. Unengaged, or under a command list order: the movement heading (actor_moving.c:2526-2533, `facing_vector = desired_movement_vector`).
     * Engaged: moving_forced_by_aiming (actor_looking.c:1961-1988; actor_moving.c:2517-2526) picks one of the four candidate facings of the
     * movement vector by the aim (pick_move_facing). The world movement `delta` stays along the movement vector either way. */
    float desired;
    int dir = GP_MOVE_FRONT;
    if (engaged_armed(a) && !(a->ai_flags & GP_AI_OBEY) && !must_move_forward(a)) {   /* #518: actor_moving.c:3338-3349, the standing bit clears moving_forced_by_aiming */
        float ax = a->last_target[0] - a->pos[0], ay = a->last_target[1] - a->pos[1];
        shz_vec2_t aim = shz_vec2_init(ax, ay);
        if (shz_vec2_magnitude_sqr(aim) > 1.0e-8f) {   /* actor_look_decode_direction: a degenerate aim leaves the movement facing */
            shz_sincos_t sc = shz_sincosf(a->yaw);
            shz_vec2_t want;
            dir = pick_move_facing(shz_vec2_init(dx * inv, dy * inv), shz_vec2_normalize(aim), shz_vec2_init(sc.cos, sc.sin), &want);
            desired = shz_atan2f(want.y, want.x);
        } else desired = shz_atan2f(dy, dx);
    } else desired = shz_atan2f(dy, dx);
    float left = turn_toward(&a->yaw, desired, turn_step_of(a->kind) * (float)gp_cur_n);   /* bipeds.c:3417-3450: the body turns toward the desired facing at the turning rate (per tick: x the ticks a tiered step covers) */
    if (shz_fabsf(left) > (a->blocked ? GP_BEGIN_MOVE_ANGLE_WALL : GP_BEGIN_MOVE_ANGLE)) {   /* actor_moving.c:2670 facing_allows_movement: no throttle yet (measured against the desired facing) */
        if (a->state != GP_ATTACK) a->state = GP_IDLE;
        return;
    }
    a->move_dir = (uint8_t)dir;   /* bipeds.c:3597-3625 reads the throttle: level.c picks move-front / back / left / right from it */
    a->state = GP_MOVE;
    a->moving = GP_MOVING_TICKS;   /* control.moving: the burst pattern (ai_fire) and the walk clip (level.c) read it */
    for (int k = 0; k < 3; k++) a->vel[k] = delta[k] * (1.0f / (float)gp_cur_n);
    if (world && world->move) {
        /* WP7: no sidestep shove. It fired on every wall touch (coll_slide_height reports a blocked move even when it slid along the wall) and pushed
         * the body 90 degrees off its heading; the slide already carries it along the wall, as the biped's own collision does in OpenCE. A move that
         * made under half its step counts toward a->blocked (control.movement_thwarted, actor_moving.c:2157): the facing gate gets
         * stricter and src/ai.c's stuck detector reads it. */
        float before[2] = { a->pos[0], a->pos[1] };
        world_move(g, a, world, delta);
        float made = shz_sqrtf((a->pos[0] - before[0]) * (a->pos[0] - before[0]) + (a->pos[1] - before[1]) * (a->pos[1] - before[1]));
        /* by the progress alone: coll_slide_height answers "not blocked" when it hit a slope (normal.z > 0.7) it could not climb, and the body then crawls */
        if (made < 0.5f * step) { a->blocked = (uint8_t)(a->blocked + gp_cur_n < 255u ? a->blocked + gp_cur_n : 255u); } else a->blocked = 0;   /* blocked counts ticks */
        unstick_watch(g, a, world, goal, made < 0.5f * step);   /* #256 */
    } else for (int k = 0; k < 3; k++) a->pos[k] += delta[k];
    remember(g, a);
}

/* ---- the AI fire model: OpenCE's burst machine (src/ai_fire.h) feeding the actors' weapons ----
 * Every armed actor, whatever its weapon, runs ai_fire_step each tick it perceives a target: holding (first burst delay) -> bursting
 * (a trigger pull every max(2, 30 / rate) ticks at a burst target that starts off the target by the burst origin radius and returns by
 * the return length, tracking and leading it) -> pausing (burst separation), with the new-target and moving patterns and the difficulty
 * rows of the actor's team (allies read Normal). The shot's direction is the burst target turned by the weapon's cone (inner error to the
 * burst error, weapons.c:2600). A hit is then an actual hit: a bolt, a bullet ray or the flat fallback ray meeting the body. There is no
 * accuracy roll and no hit probability anywhere: a miss is geometry (actor_combat.c / digest), as in OpenCE.
 * Dreamcast adaptations (CONFIRMED where it is the code, HYPOTHESIS marked):
 *   - actors turn instantly (sense() sets the facing), so OpenCE's alignment gate (:2010, weapon vector . aim >= 0.97, relaxed under 1.5 wu)
 *     is always met and is not evaluated;
 *   - the firing decision (target in range, line of sight) is sampled every fourth tick (staggered by the slot) while not bursting (PVS-gated,
 *     two-sided surfaces ignored: phase 6). The line of fire to the burst target is OpenCE's: friend pills only, every bursting tick, no world
 *     trace (fire_line_clear). A blocked line extends the burst timer;
 *   - the weapon's own cadence is its trigger's idle-tick test and runtime rate ramp (ai_fire.h aif_weapon), no heat (weapons.c:2842: an AI weapon never overheats), no battery, no magazine for actors;
 *   - berserk only for the Hunter (H2, berserk_update), no bombardment or special fire; the position of the firing hand is the head position (no gun offset);
 *   - a trigger with an error of 0 (the burst error is 0: jackal major) uses the middle of the trigger's error range, not its ramp. */
#define GP_FLAT_REACH 14.3f   /* the flat hitscan fallback's reach: the old 14 wu firing range and 0.3 more */

/* What an actor fires with when no variant row is linked (a host test without a bin, an actor whose variant the bin lacks): a10's numbers
 * per kind, the old flat hitscan damage and no damage modifier. */
static const wpn_ai_fire_t fallback_fire[GP_HUNTER + 1] = {
    [GP_CREW] = { .maximum_firing_range = 14.0f, .projectile_error = 0.0349f, .new_target_pattern_time = 1.0f,
                  .target_track_fraction = 0.8f, .target_lead_fraction = 0.5f, .burst_duration_lo = 0.20f, .burst_duration_hi = 0.60f,
                  .burst_separation_lo = 0.20f, .burst_separation_hi = 0.60f,
                  .new_target = { 1.5f, 0.75f, 0.0f, 2.0f }, .moving = { 1.0f, 1.5f, 1.0f, 2.0f } },
    [GP_MARINE] = { .maximum_firing_range = 14.0f, .rate_of_fire = 10.0f, .projectile_error = 0.0349f,
                    .first_burst_delay_lo = 0.25f, .first_burst_delay_hi = 0.75f, .target_track_fraction = 1.0f, .target_lead_fraction = 0.8f,
                    .burst_origin_radius = 0.25f, .burst_origin_angle = 0.087f, .burst_return_lo = 0.20f, .burst_return_hi = 0.35f,
                    .burst_return_angle = 0.262f, .burst_duration_lo = 0.15f, .burst_duration_hi = 0.35f,
                    .burst_separation_lo = 1.0f, .burst_separation_hi = 1.2f },
    [GP_GRUNT] = { .maximum_firing_range = 14.0f, .rate_of_fire = 5.0f, .projectile_error = 0.0524f,
                   .first_burst_delay_lo = 0.5f, .first_burst_delay_hi = 0.9f, .new_target_pattern_time = 11.0f,
                   .target_track_fraction = 0.5f, .target_lead_fraction = 0.5f,
                   .burst_origin_radius = 0.4f, .burst_return_lo = 0.2f, .burst_return_hi = 0.5f, .burst_return_angle = 0.262f,
                   .burst_duration_lo = 0.25f, .burst_duration_hi = 0.7f, .burst_separation_lo = 1.2f, .burst_separation_hi = 1.7f,
                   .new_target = { 1.0f, 1.25f, 0.75f, 2.0f }, .moving = { 0.75f, 0.0f, 0.0f, 2.0f } },
    [GP_JACKAL] = { .maximum_firing_range = 14.0f, .rate_of_fire = 6.0f, .projectile_error = 0.0087f,
                    .first_burst_delay_lo = 0.4f, .first_burst_delay_hi = 0.8f, .new_target_pattern_time = 7.0f,
                    .target_track_fraction = 0.5f, .target_lead_fraction = 0.5f,
                    .burst_origin_radius = 0.5f, .burst_return_lo = 0.45f, .burst_return_hi = 0.6f, .burst_return_angle = 0.175f,
                    .burst_duration_lo = 0.4f, .burst_duration_hi = 0.85f, .burst_separation_lo = 1.5f, .burst_separation_hi = 2.0f,
                    .new_target = { 2.0f, 1.25f, 0.5f, 2.0f }, .moving = { 0.5f, 0.5f, 0.0f, 2.0f } },
    [GP_ELITE] = { .maximum_firing_range = 13.0f, .rate_of_fire = 5.0f, .projectile_error = 0.0262f,
                   .first_burst_delay_lo = 0.25f, .first_burst_delay_hi = 1.25f, .new_target_pattern_time = 5.0f,
                   .target_track_fraction = 0.9f, .target_lead_fraction = 0.5f,
                   .burst_origin_radius = 0.3f, .burst_origin_angle = 0.087f, .burst_return_lo = 0.275f, .burst_return_hi = 0.5f,
                   .burst_return_angle = 0.175f, .burst_duration_lo = 0.75f, .burst_duration_hi = 1.1f,
                   .burst_separation_lo = 0.5f, .burst_separation_hi = 1.5f,
                   .new_target = { 0.75f, 1.5f, 0.75f, 2.0f }, .moving = { 0.75f, 1.5f, 0.75f, 2.0f } },
    [GP_HUNTER] = { .maximum_firing_range = 14.0f, .rate_of_fire = 0.5f, .projectile_error = 0.02f,
                    .first_burst_delay_lo = 0.5f, .first_burst_delay_hi = 0.5f, .target_track_fraction = 0.5f, .target_lead_fraction = 0.5f,
                    .burst_origin_radius = 0.2f, .burst_return_lo = 0.2f, .burst_return_hi = 0.3f,
                    .burst_separation_lo = 1.8f, .burst_separation_hi = 2.2f },
};

static const wpn_ai_fire_t *fire_profile(const gameplay_actor_t *a) {
    if (a->vlink == GP_VLINK_LINKED && tables_on()) {
        const wpn_ai_fire_t *f = wpn_ai_fire_at(a->variant);
        if (f) return f;
    }
    return &fallback_fire[a->kind <= GP_HUNTER ? a->kind : GP_GRUNT];
}

static const wpn_projectile_def_t *pdef(unsigned index);

typedef struct { const gameplay_t *g; int slot; float from[3]; } fire_line_t;

/* The squared distance between segment p + s u (s in 0..1) and segment q + t v (t in 0..1) (closest points of two segments). SH4ZAM has no
 * segment / pill primitive, so this is written out over its vector ops. */
static float segment_distance2(shz_vec3_t p, shz_vec3_t u, shz_vec3_t q, shz_vec3_t v) {
    shz_vec3_t r = shz_vec3_sub(p, q);
    float a = shz_vec3_dot(u, u), e = shz_vec3_dot(v, v), f = shz_vec3_dot(v, r), s = 0.0f, t = 0.0f;
    if (a <= 1.0e-12f && e <= 1.0e-12f) return shz_vec3_dot(r, r);
    if (a <= 1.0e-12f) t = shz_clampf(f / e, 0.0f, 1.0f);
    else {
        float c = shz_vec3_dot(u, r);
        if (e <= 1.0e-12f) s = shz_clampf(-c / a, 0.0f, 1.0f);
        else {
            float b = shz_vec3_dot(u, v), denom = a * e - b * b;
            s = denom > 1.0e-12f ? shz_clampf((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) { t = 0.0f; s = shz_clampf(-c / a, 0.0f, 1.0f); }
            else if (t > 1.0f) { t = 1.0f; s = shz_clampf((b - c) / a, 0.0f, 1.0f); }
        }
    }
    shz_vec3_t d = shz_vec3_sub(shz_vec3_add(p, shz_vec3_scale(u, s)), shz_vec3_add(q, shz_vec3_scale(v, t)));
    return shz_vec3_dot(d, d);
}

/* ai_test_line_of_fire (OpenCE ai/ai.c:2209-2284, re-verified 2026-10-19; PERF_PLAN phase 6 item 3): the muzzle -> burst target vector is tested
 * against the pills of the shooter's friends ONLY, never against the world. ai_find_line_of_fire_friend_pills (:2138-2207) takes the other actors
 * of its encounter (not in a vehicle) and every acknowledged, living, non-enemy biped prop; ai_generate_line_of_fire_pill (:2118-2136) widens the
 * physics pill by 0.15 wu. bipeds.c:665-694 biped_get_physics_pill: base = origin + collision radius; height = standing (crouch-blended) height
 * - 2 radius for a PLAYER, 0 for an AI biped (so an AI friend is a sphere, LINE_OF_FIRE_PILL_SPHERE_RADIUS = width, :330). The world is left to
 * the 4-tick sight sample of attack() (doors and walls). Dreamcast: the port has no props, so a friend is every living, non-hostile body
 * (hostile()), with no acknowledgement state; the 32 pill limit is the 32 actor slots. */
static int fire_line_clear(void *user, const float to[3]) {
    const fire_line_t *l = user;
    const gameplay_t *g = l->g;
    const gameplay_actor_t *self = &g->actors[l->slot];
    PERF_ADD(trace_fire);   /* now a line of fire evaluation (pill tests), not a world trace */
    shz_vec3_t origin = shz_vec3_init(l->from[0], l->from[1], l->from[2]);
    shz_vec3_t vector = shz_vec3_sub(shz_vec3_init(to[0], to[1], to[2]), origin);
    shz_vec3_t up = shz_vec3_init(0.0f, 0.0f, 0.0f);
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        const gameplay_actor_t *o = &g->actors[i];
        if (i == l->slot || !o->occupied || o->state == GP_DEAD || (o->ai_flags & GP_AI_SEATED) || hostile(g, self->faction, o->faction)) continue;
        volume_t v = body_volume(o);
        float r = v.radius + 0.15f;
        if (segment_distance2(origin, vector, shz_vec3_init(v.feet[0], v.feet[1], v.feet[2] + v.radius), up) <= r * r) return 0;
    }
    if (!g->player.dead && !hostile(g, self->faction, GP_PLAYER_FACTION)) {   /* the player: a real pill (standing / crouching collision height) */
        float height = (g->player.crouched ? 2.0f * COLL_RADIUS + COLL_CROUCH_HEAD : 2.0f * COLL_RADIUS + COLL_HEAD) - 2.0f * GP_PLAYER_RADIUS;
        float r = GP_PLAYER_RADIUS + 0.15f;
        shz_vec3_t base = shz_vec3_init(g->player_pos[0], g->player_pos[1], g->player_pos[2] + GP_PLAYER_RADIUS);
        if (segment_distance2(origin, vector, base, shz_vec3_init(0.0f, 0.0f, height > 0.0f ? height : 0.0f)) <= r * r) return 0;
    }
    return 1;
}

/* The flat hitscan fallback (no projectile weapon): the first body on the ray takes the old per-kind damage (8, elite 12, hunter 45)
 * through the damage chain. */
static void flat_shot(gameplay_t *g, gameplay_actor_t *a, int slot, const float from[3], const float dir[3], const gameplay_world_t *world) {
    float damage = a->kind == GP_HUNTER ? 45.0f : a->kind == GP_ELITE ? 12.0f : 8.0f;
    float end[3] = { from[0] + dir[0] * GP_FLAT_REACH, from[1] + dir[1] * GP_FLAT_REACH, from[2] + dir[2] * GP_FLAT_REACH };
    float nearest = GP_FLAT_REACH * trace(world, from, end, 0.0f);
    int hit = -2;
    if (!g->player.dead) {
        float d = body_hit(from, dir, g->player_pos, player_eye_height(g) + GP_PLAYER_RADIUS, GP_PLAYER_RADIUS, nearest, NULL);
        if (d < nearest) { nearest = d; hit = -1; }
    }
    for (int i = 0; i < GP_MAX_ACTORS; i++) {   /* characters also occlude fire: never damage a target through its ally */
        gameplay_actor_t *other = &g->actors[i];
        if (other == a || !other->occupied || other->state == GP_DEAD) continue;
        volume_t v = body_volume(other);
        float d = body_hit(from, dir, v.feet, v.height, v.radius, nearest, NULL);
        if (d < nearest) { nearest = d; hit = i; }
    }
    float point[3] = { from[0] + dir[0] * nearest, from[1] + dir[1] * nearest, from[2] + dir[2] * nearest };
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    dmg_t d = { .scale = 1.0f, .amount = damage, .attacker = slot, .attacker_faction = a->faction, .slot = WPN_DAMAGE_IMPACT, .weapon = 1,
#else /* POC-ONLY BASELINE */
    dmg_t d = { .amount = damage, .attacker = slot, .attacker_faction = a->faction, .slot = WPN_DAMAGE_IMPACT, .weapon = 1,
#endif /* POC-ONLY END */
                .has_z = 1, .point_z = point[2], .dir = dir, .point = point };
    if (hit == -1 && (hostile(g, a->faction, GP_PLAYER_FACTION) || friendly_damage_on(g))) {
        cause_damage(g, -1, &d, NULL, a->pos, a->variant_tag, world);
    } else if (hit >= 0 && (hostile(g, a->faction, g->actors[hit].faction) || friendly_damage_on(g))) {
        gameplay_hit_t ctx;
        fill_hit(&ctx, GP_HIT_BULLET, dir, point, body_part(point[2], g->actors[hit].pos, gameplay_actor_pill_height(&g->actors[hit])), slot);
        cause_damage(g, hit, &d, &ctx, a->pos, a->variant_tag, world);
    }
}

/* AIFIRE diagnostic (c40 boot report, "Elite fires infinity times per second"; the lead, 2026-10-29): a per-actor-slot shot
 * count over the last second, read by level.c's VERBOSE row (no allocation, counted whether or not VERBOSE is on, since it is one
 * uint16_t increment). gameplay_aifire_tick resets each slot's count at a second boundary and remembers the previous second's
 * worst shooter so the row can still read it after the reset. */
static uint16_t aifire_shots[GP_MAX_ACTORS], aifire_worst_shots;
#if !DCE_MULTIPLAYER
/* R1 (F-AI-TRACERS): the tracer round counter per actor slot (OpenCE weapons.c:2582 keeps it on the trigger; an actor's AI fires only its ai_trigger, actor_shoot). Reset per level with the AIFIRE counts. 32 x 4 B bss. */
static unsigned aitracer_seq[GP_MAX_ACTORS];
#endif
static int aifire_worst_slot = -1;
static uint32_t aifire_row_tick;
void gameplay_aifire_reset(void) {
    dce_memset(aifire_shots, 0, sizeof(aifire_shots));
#if !DCE_MULTIPLAYER
    dce_memset(aitracer_seq, 0, sizeof(aitracer_seq));
#endif
    aifire_worst_shots = 0; aifire_worst_slot = -1; aifire_row_tick = 0;
}
void gameplay_aifire_tick(uint32_t tick) {
    if (tick - aifire_row_tick < 30u) return;
    aifire_worst_shots = 0; aifire_worst_slot = -1;
    for (unsigned i = 0; i < GP_MAX_ACTORS; i++) {
        if (aifire_shots[i] > aifire_worst_shots) { aifire_worst_shots = aifire_shots[i]; aifire_worst_slot = (int)i; }
        aifire_shots[i] = 0;
    }
    aifire_row_tick = tick;
}
int gameplay_aifire_worst(uint16_t *shots) {
    if (shots) *shots = aifire_worst_shots;
    return aifire_worst_slot;
}

/* projectile_aim (items/projectiles.c:2081) -> projectile_aim_ballistic (:1878), low arc: a projectile with the aim ballistic flag and gravity (the fuel rod) leaves on the arc through the
 * burst target at its initial velocity, deceleration not counted, so it can land short as in OpenCE (actor_combat.c:2296 weapon_aim, :1125 burst_aim_by_vector). Anything else flies straight.
 * Never the lob: actor_combat.c:1882 needs a weapon_super_ballistic_range, no shipped fuel rod variant has one (not exported). */
static shz_vec3_t ballistic_forward(const wpn_projectile_def_t *d, const float from[3], const float to[3], shz_vec3_t straight) {
    if (!d || !(d->flags & 2u)) return straight;
    const float acceleration = d->grav_per_tick2 * gravity_scale;
    if (!(acceleration > 0.0f)) return straight;
    const float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
    const float a = acceleration * acceleration * 0.25f, c = shz_vec3_magnitude_sqr(shz_vec3_init(dx, dy, dz));
    const float root_ac = shz_sqrtf(4.0f * a * c);
    const float height = acceleration * dz, v = d->v0;
    float t2 = root_ac / (2.0f * a);                        /* no solution: t_max with v_min (:1973-1978) */
    if (height + root_ac >= 0.0f && v >= shz_sqrtf(height + root_ac)) {
        const float b = height - v * v, discriminant = b * b - 4.0f * a * c;
        if (b < 0.0f && discriminant >= 0.0f) {
            const float low = (-shz_sqrtf(discriminant) - b) / (2.0f * a);
            if (low > 0.0f) t2 = low;
        }
    }
    if (!(t2 > 0.0f)) return straight;
    const float t = shz_sqrtf(t2), inv_t = shz_invf(t);
    const shz_vec3_t arc = shz_vec3_init(dx * inv_t, dy * inv_t, dz * inv_t + t * acceleration * 0.5f);
    const float m2 = shz_vec3_dot(arc, arc);
    return m2 > 1.0e-12f ? shz_vec3_scale(arc, shz_inv_sqrtf(m2)) : straight;
}

/* One trigger pull (weapons.c:2537 actor_aim_projectile, :2514 projectile loop): projectiles_per_shot shots, each the burst target's
 * direction turned by a random angle between the trigger's inner error and the burst error. A hitscan trigger traces its bullet now,
 * a projectile trigger enters the pool (homing on the target), no trigger is the flat fallback ray. */
static void actor_shoot(gameplay_t *g, gameplay_actor_t *a, int slot, const float from[3], const float aim[3],
                        const wpn_trigger_def_t *t, const gameplay_world_t *world) {
    a->flash = 0.12f; a->state = GP_ATTACK;
    if (slot >= 0 && slot < GP_MAX_ACTORS && aifire_shots[slot] < 0xFFFFu) aifire_shots[slot]++;
    emit(g, world, GP_EVENT_ACTOR_SHOT, a->id, from, aim);
    gameplay_note_shot(g, slot, t ? t->firing_noise : PERCEPTION_NOISE_LOUD);   /* F21-S3: the trigger's firing noise (weapons.c:2870); the flat fallback ray is loud (HYPOTHESIS) */
    float toward[3] = { aim[0] - from[0], aim[1] - from[1], aim[2] - from[2] };
    float l2 = length2(toward);
    if (l2 < 1.0e-8f) return;
    float inv = shz_inv_sqrtf(l2);
    shz_vec3_t forward = shz_vec3_init(toward[0] * inv, toward[1] * inv, toward[2] * inv);
#if GP_AI_PROJECTILES
    if (t && !t->hitscan && t->projectile_def != WPN_NO_PROJECTILE) forward = ballistic_forward(pdef(t->projectile_def), from, aim, forward);
#endif
    float error = a->fire.error, inner = t ? t->error_inner : 0.0f;
    if (error == 0.0f && t) error = shz_lerpf(t->error_lo, t->error_hi, 0.5f);   /* weapons.c:2588: the trigger's own error */
    int n = t && t->projectiles_per_shot > 0 ? t->projectiles_per_shot : 1;
    if (n > 4) n = 4;
    int hitscan = t && t->hitscan && t->projectile_def != WPN_NO_PROJECTILE && pdef(t->projectile_def);
    int bolt = 0, flying = 0;
#if GP_AI_PROJECTILES
    bolt = t && !t->hitscan && t->projectile_def != WPN_NO_PROJECTILE;
#endif
    if (bolt) for (int i = 0; i < GP_MAX_PROJECTILES; i++) flying += g->projectiles[i].active && g->projectiles[i].owner == slot;
    for (int i = 0; i < n; i++) {
        shz_vec3_t shot = ai_fire_cone(&g->rng, forward, inner, error);
        float dir[3] = { shot.x, shot.y, shot.z };
        if (hitscan) {
            gameplay_shot_t shot;
            gameplay_hitscan_def(g, t->projectile_def, from, dir, slot, world, &shot);
#if !DCE_MULTIPLAYER
            /* R1 (F-AI-TRACERS): every hitscan round is counted (OpenCE weapons.c:2582, the trigger's rounds_between_tracers); a tracer round of a weapon whose
             * bullet has a contrail (projectiles.c:368-375) is drawn from the muzzle to the shot end. The sniper and the sentinel draw their own trail below. */
            if (slot >= 0 && slot < GP_MAX_ACTORS && weapon_tracers_known() && bullet_tracer_round(&aitracer_seq[slot], t->rounds_between_tracers, t->rof_final)) {   /* a stale v16 weapons.bin: none (weapon.c logs it) */
                const wpn_projectile_def_t *ctd = pdef(t->projectile_def);
                if (ctd && ctd->contrail_tag != WPN_NONE && a->kind != GP_SENTINEL_K && a->weapon != WPN_SNIPER) {
                    const float crange = ctd->max_range > 0.0f ? ctd->max_range : GP_FLAT_REACH;
                    const int cstopped = shot.hit_world || shot.bodies;
                    const shz_vec3_t cfar = shz_vec3_add(shz_vec3_init(from[0], from[1], from[2]), shz_vec3_scale(shz_vec3_init(dir[0], dir[1], dir[2]), crange));   /* the range end (SH4ZAM, Parity) */
                    const float cend[3] = { cstopped ? shot.point[0] : cfar.x, cstopped ? shot.point[1] : cfar.y, cstopped ? shot.point[2] : cfar.z };
                    emit(g, world, GP_EVENT_ACTOR_TRACER, a->id, from, cend);
                }
            }
#endif
            if (a->kind == GP_SENTINEL_K || a->weapon == WPN_SNIPER) {   /* the projectile's contrail uses the actual shot endpoint, including spread and collision */
                const wpn_projectile_def_t *pd = pdef(t->projectile_def);
                const float range = pd && pd->max_range > 0.0f ? pd->max_range : GP_FLAT_REACH;
                const int stopped = shot.hit_world || shot.bodies;
                const float end[3] = { stopped ? shot.point[0] : from[0] + dir[0] * range, stopped ? shot.point[1] : from[1] + dir[1] * range,
                                       stopped ? shot.point[2] : from[2] + dir[2] * range };
                emit(g, world, a->kind == GP_SENTINEL_K ? GP_EVENT_ACTOR_BEAM : GP_EVENT_SNIPER_TRAIL, a->id, from, end);
            }
        } else if (bolt) {
            if (flying + i >= GP_AI_MAX_IN_FLIGHT) continue;
            float origin[3] = { from[0] + dir[0] * 0.3f, from[1] + dir[1] * 0.3f, from[2] + dir[2] * 0.3f };
            gameplay_fire_projectile(g, t->projectile_def, origin, dir, slot, a->target >= -1 ? a->target : GP_TARGET_NONE);
        } else flat_shot(g, a, slot, from, dir, world);
    }
}

/* A linked actor whose weapon has no trigger (the energy sword of the sword elites: weapons.bin ai_trigger NONE with a weapon tag). OpenCE's
 * weapon_trigger_fire has no trigger to run, so it never shoots; before AI melee the port's flat_shot fallback ray made the commander shoot like a
 * rifle inside its 12 wu firing range. Unlinked actors and the host tests without a bin keep the fallback ray. */
static int melee_only_weapon(const gameplay_actor_t *a) {
    if (a->vlink != GP_VLINK_LINKED || a->ai_trigger != WPN_NO_TRIGGER || a->weapon == GP_NO_WEAPON || !tables_on()) return 0;
    const wpn_variant_t *v = wpn_variant_at(a->variant);
    return v && v->weapon_tag != WPN_NONE;
}

/* CE fidelity G / V1 (gameplay.h gameplay_set_gunner_ops): a seated unit that guns its vehicle. OpenCE ai/actors.c :1595-1630 sets input.vehicle_gunner
 * when the vehicle's gunner_object_index is the actor's unit; actor_get_weapon (:984) is then the VEHICLE's current weapon and
 * actor_combat_get_firing_variant_definition (actor_combat.c:441) that weapon's `actor firing parameters`; the rest is the normal combat fire model
 * (target, burst, line of fire), and the trigger control goes to the vehicle (units.c:5606-5636), whose weapon fires at its own cadence. Port:
 * the burst model below decides when the trigger is pulled and where the burst aims; the level turns the vehicle's aim toward it and runs the
 * weapon (vehweapon.c). Dreamcast difference: the pull is one tick per AI shot interval (as every port actor), not a held trigger. */
static const gameplay_gunner_ops_t *gunner_ops;
void gameplay_set_gunner_ops(const gameplay_gunner_ops_t *ops) { gunner_ops = ops; }

/* actors.c:1630 vehicle_gunner_bombardment, actor_combat.c:1350-1376, actor_perception.c:6700, action_uncover.c:199: a gunner whose firing variant has a bombardment range keeps shelling
 * where it last saw the target, within that range of the spot. Halo: DCE DEPARTURE (RAM, text; b40 only, Lead 11-02): one variant a map, no +1.5 up or floor trace at the spot, no uncover action
 * (it fires any time it has no sight in range), memory 10 s (HYPOTHESIS: OpenCE's :6700 300 is an inspection count, its window runs to about 900 ticks). */
static uint32_t bombard_tag;
static float bombard_range;
void gameplay_set_bombard(uint32_t firing_tag, float range) {
    bombard_tag = firing_tag; bombard_range = range;
    dce_memset(bombard_miss, 0, sizeof(bombard_miss));
    if (!(range > 0.0f)) return;
    unsigned matched = 0;
    for (unsigned i = 0; i < 255u; i++) { const wpn_ai_fire_t *f = wpn_ai_fire_at(i); if (f && f->firing_tag == firing_tag) matched++; }
    for (unsigned i = 0; i < wpn_vehicle_weapon_count(); i++) { const wpn_ai_fire_t *f = wpn_vehicle_ai_fire(WPN_TYPES + i); if (f && f->firing_tag == firing_tag) matched++; }
    printf("BOMBARD tag %u range %.1f matched %u\n", (unsigned)firing_tag, (double)range, matched);
}
static float actor_bombard_range(const gameplay_actor_t *a, int slot) {
    return (a->ai_flags & GP_AI_SEATED) && a->vlink == GP_VLINK_LINKED && (bombard_miss[slot] & 0x80u) ? bombard_range : 0.0f;
}

static int gunner_attack(gameplay_t *g, gameplay_actor_t *a, int slot, const gameplay_world_t *world) {
    unsigned kind = 0;
    float muzzle[3];
    if (!gunner_ops || !gunner_ops->weapon_of || !gunner_ops->fire || !gunner_ops->weapon_of(world->user, slot, &kind, muzzle)) return 0;
    if (a->ai_flags & GP_AI_BRAINDEAD) { ai_fire_reset(&a->fire); a->vis = 0; gunner_ops->fire(world->user, slot, 0, NULL, -1.0f); return 1; }
    float to[3];
    if (a->last_seen <= 0.0f || !target_position(g, a, to)) {
        if (a->last_seen > 0.0f) a->target = -2;
        ai_fire_reset(&a->fire); a->vis = 0; a->target_ticks = 0; a->fire_target = -2;
        gunner_ops->fire(world->user, slot, 0, NULL, -1.0f);
        return 1;
    }
    if (a->fire_target != a->target) { a->fire_target = a->target; a->target_ticks = 0; }
    else if (a->target_ticks < 0xFFFFu) a->target_ticks++;
    const wpn_ai_fire_t *p = wpn_vehicle_ai_fire(kind);
    if (!p) p = fire_profile(a);   /* the weapon has no firing parameters: the actor's own variant (:441) */
    bombard_miss[slot] = (uint8_t)((bombard_miss[slot] & 7u) | (bombard_range > 0.0f && p->firing_tag == bombard_tag ? 0x80u : 0u));   /* :441: the weapon's variant, not the actor's */
    int fire = 1;
    if (a->fire.state != AIF_BURSTING) {
        if (((g->tick + (unsigned)slot) & 3u) == 0) {
            float maximum = p->maximum_firing_range > 0.0f ? p->maximum_firing_range : 14.0f;
            a->vis = distance2(muzzle, to) < maximum * maximum && sight_clear(world, slot, a->target, muzzle, to);
        }
        fire = a->vis;
    }
    const float shell = a->vis || !a->seen_ever ? 0.0f : actor_bombard_range(a, slot);
    if (shell > 0.0f) {
        const float maximum = p->maximum_firing_range > 0.0f ? p->maximum_firing_range : 14.0f;
        if (a->fire.state != AIF_BURSTING) bombard_miss[slot] = (uint8_t)((bombard_miss[slot] & 0x80u) | ((aif_next(&g->rng) >> 8) & 7u));   /* actor_combat.c:519: drawn for each burst */
        const shz_sincos_t miss = shz_sincosf((float)(bombard_miss[slot] & 7u) * 0.78539816f);
        fire = distance2(muzzle, a->last_target) < maximum * maximum;
        to[0] = a->last_target[0] + miss.cos * shell; to[1] = a->last_target[1] + miss.sin * shell; to[2] = a->last_target[2];
    }
    const wpn_trigger_def_t *t = weapon_trigger_any(kind, 0);
    const wpn_projectile_def_t *pd = t && t->projectile_def != WPN_NO_PROJECTILE ? pdef(t->projectile_def) : NULL;
    int enemy = enemy_of_player(g, a->faction);
    ai_fire_in_t in;
    dce_memset(&in, 0, sizeof(in));
    in.p = p; in.fire = fire;
    in.rows.rate_of_fire = team_row(g, WPN_DIFF_RATE_OF_FIRE, enemy);
    in.rows.projectile_error = team_row(g, WPN_DIFF_PROJECTILE_ERROR, enemy);
    in.rows.burst_error = team_row(g, WPN_DIFF_BURST_ERROR, enemy);
    in.rows.new_target_delay = team_row(g, WPN_DIFF_NEW_TARGET_DELAY, enemy);
    in.rows.burst_separation = team_row(g, WPN_DIFF_BURST_SEPARATION, enemy);
    aim_scale_rows(&in.rows, slot, 1);
    in.playfight = (a->ai_flags & GP_AI_PLAYFIGHT) != 0;
    in.berserk = is_berserk(a);   /* H2: actor_combat_get_firing_parameters :474-476 the berserk pattern */
    in.target_ticks = a->target_ticks;
    dce_memcpy(in.head, muzzle, sizeof(in.head));
    dce_memcpy(in.target, to, sizeof(in.target));
    if (shell > 0.0f) { /* the spot does not move */ }
    else if (a->target == -1) dce_memcpy(in.target_velocity, g->player_vel,
        sizeof(in.target_velocity));
    else if (a->target >= 0 && a->target < GP_MAX_ACTORS) dce_memcpy(in.target_velocity, g->actors[a->target].vel, sizeof(in.target_velocity));
    if (pd && pd->v0 > 0.0f) in.lead_ticks = shz_sqrtf(distance2(muzzle, to)) / pd->v0;
    if (t) {
        ai_fire_trigger(&in, t);   /* the weapon's own cadence (ai_fire.h aif_weapon) */
        in.charge_ticks = ai_fire_charge_ticks(p, t);
    }
    fire_line_t line = { g, slot, { muzzle[0], muzzle[1], muzzle[2] } };
    float aim[3];
    int pull = ai_fire_step(&a->fire, &in, &g->rng, fire_line_clear, &line, aim);
    if (pull) { a->flash = 0.12f; a->state = GP_ATTACK; }
    if (!pull) dce_memcpy(aim, to, sizeof(aim));   /* between pulls the gun tracks the target (actor_looking.c :1366 a gunner can always look) */
    gunner_ops->fire(world->user, slot, pull, aim, a->fire.error > 0.0f ? a->fire.error : -1.0f);
    return 1;
}

int gameplay_seat_clip_aim(const gameplay_seat_fire_t *s, const float from[3], float aim[3]) {   /* units.c:7579-7650 */
    if (!s || !s->aim) return 0;
    const shz_vec3_t d = shz_vec3_sub(shz_vec3_deref(aim), shz_vec3_deref(from));
    const float len2 = shz_vec3_magnitude_sqr(d);
    if (!(len2 > 1e-12f)) return 0;
    const float len = shz_sqrtf(len2);
    const shz_vec3_t f = shz_vec3_deref(s->forward), l = shz_vec3_deref(s->left), u = shz_vec3_deref(s->up);
    const float i = shz_vec3_dot(d, f), j = shz_vec3_dot(d, l), k = shz_vec3_dot(d, u);   /* matrix4x3_inverse_transform_normal (the frame is orthonormal) */
    float yaw = shz_atan2f(j, i), pitch = shz_atan2f(k, shz_vec2_magnitude(shz_vec2_init(i, j)));       /* real_math.c:2478-2479 */
    int clipped = 0;
    if (yaw < s->bounds[0]) { yaw = s->bounds[0]; clipped = 1; } else if (yaw > s->bounds[1]) { yaw = s->bounds[1]; clipped = 1; }
    if (pitch < s->bounds[2]) { pitch = s->bounds[2]; clipped = 1; } else if (pitch > s->bounds[3]) { pitch = s->bounds[3]; clipped = 1; }
    if (!clipped) return 0;
    const shz_sincos_t sy = shz_sincosf(yaw), sp = shz_sincosf(pitch);                   /* real_math.c:2493 vector3d_from_euler_angles2d */
    const shz_vec3_t rel = shz_vec3_init(sy.cos * sp.cos, sy.sin * sp.cos, sp.sin);
    const shz_vec3_t w = shz_vec3_add(shz_vec3_add(shz_vec3_scale(f, rel.x), shz_vec3_scale(l, rel.y)), shz_vec3_scale(u, rel.z));   /* matrix4x3_transform_normal */
    aim[0] = from[0] + w.x * len; aim[1] = from[1] + w.y * len; aim[2] = from[2] + w.z * len;
    return 1;
}

static void attack(gameplay_t *g, gameplay_actor_t *a, int slot, const gameplay_world_t *world) {
    gameplay_seat_fire_t seat;
    int seated = 0;
#if DCE_MULTIPLAYER
    if (a->ai_flags & GP_AI_REMOTE_HUMAN) { ai_fire_reset(&a->fire); a->vis = 0; return; }   /* a guest's human fires by its INPUT alone (paired run 11-05: seated, it was firing as a bot) */
#endif
    if (a->ai_flags & GP_AI_SEATED) {   /* the gunner fires its vehicle's weapon (CE fidelity G / V1, gunner_attack); 9c P2: a passenger its own, when its seat allows it */
        if (gunner_attack(g, a, slot, world)) return;
        if (!gunner_ops || !gunner_ops->passenger || !gunner_ops->passenger(world->user, slot, &seat)) { ai_fire_reset(&a->fire); a->vis = 0; return; }
        seated = 1;
    }
    if (a->weapon == GP_NO_WEAPON || (a->ai_flags & GP_AI_BRAINDEAD)) { ai_fire_reset(&a->fire); a->vis = 0; return; }   /* an unarmed actor never fights */
    if (melee_only_weapon(a)) { ai_fire_reset(&a->fire); a->vis = 0; return; }   /* the energy sword has no trigger: nothing to pull (it strikes, "AI melee") */
    if (a->cooldown > 0.0f) return;   /* held back by the caller (a scripted hold-off, the host tests): the model does not run */
    if ((a->dcrouch & GP_DCROUCH_COWER) || (a->dcrouch & (GP_DCROUCH_SEEK | GP_DCROUCH_PANIC)) == (GP_DCROUCH_SEEK | GP_DCROUCH_PANIC)) {
        ai_fire_reset(&a->fire); a->vis = 0;   /* J2b: a cowering guard never shoots (action_guard.c:893-899, actor_combat.c:1667); J2c: nor a panicked flee (action_flee.c:456-461 abort_burst) */
        return;
    }
    float to[3];
    if (a->last_seen <= 0.0f || !target_position(g, a, to)) {   /* no perceived target: the fire state goes back to none (actor_combat.c:2033) */
        if (a->last_seen > 0.0f) a->target = -2;
        ai_fire_reset(&a->fire); a->vis = 0; a->target_ticks = 0; a->fire_target = -2;
        return;
    }
    if (a->fire_target != a->target) { a->fire_target = a->target; a->target_ticks = 0; }   /* :1698 target_changed */
    else if (a->target_ticks < 0xFFFFu) a->target_ticks++;                                  /* :1659 */
    const wpn_ai_fire_t *p = fire_profile(a);
    float from[3] = { a->pos[0], a->pos[1], a->pos[2] + actor_height_now(a) * 0.7f };
    if (seated) dce_memcpy(from, seat.muzzle,
        sizeof(from));   /* 9c P2: the hand of the seat pose */
    int fire = 1;
    if (a->fire.state != AIF_BURSTING) {   /* a burst under way keeps going (:1976); otherwise a target in range and in sight */
        if (((g->tick + (unsigned)slot) & 3u) == 0) {
            float maximum = p->maximum_firing_range > 0.0f ? p->maximum_firing_range : 14.0f;
            a->vis = distance2(from, to) < maximum * maximum && sight_clear(world, slot, a->target, from, to);   /* PVS gate + sight ray (phase 6) */
        }
        fire = a->vis;
    }
    const wpn_trigger_def_t *t = a->ai_trigger != WPN_NO_TRIGGER ? weapon_trigger_at(a->ai_trigger) : NULL;
    const wpn_projectile_def_t *pd = t && t->projectile_def != WPN_NO_PROJECTILE ? pdef(t->projectile_def) : NULL;
    int enemy = enemy_of_player(g, a->faction);
    ai_fire_in_t in;
    dce_memset(&in, 0, sizeof(in));
    in.p = p; in.fire = fire;
    in.rows.rate_of_fire = team_row(g, WPN_DIFF_RATE_OF_FIRE, enemy);
    in.rows.projectile_error = team_row(g, WPN_DIFF_PROJECTILE_ERROR, enemy);
    in.rows.burst_error = team_row(g, WPN_DIFF_BURST_ERROR, enemy);
    in.rows.new_target_delay = team_row(g, WPN_DIFF_NEW_TARGET_DELAY, enemy);
    in.rows.burst_separation = team_row(g, WPN_DIFF_BURST_SEPARATION, enemy);
    aim_scale_rows(&in.rows, slot, 0);
    in.moving = a->moving > 0;
    in.playfight = (a->ai_flags & GP_AI_PLAYFIGHT) != 0;
    in.berserk = is_berserk(a);   /* H2: actor_combat_get_firing_parameters :474-476 the berserk pattern */
    in.target_ticks = a->target_ticks;
    dce_memcpy(in.head, from, sizeof(in.head));
    dce_memcpy(in.target, to, sizeof(in.target));
    if (a->target == -1) dce_memcpy(in.target_velocity, g->player_vel, sizeof(in.target_velocity));
    else if (a->target >= 0 && a->target < GP_MAX_ACTORS) dce_memcpy(in.target_velocity, g->actors[a->target].vel, sizeof(in.target_velocity));
    if (pd && pd->v0 > 0.0f) in.lead_ticks = shz_sqrtf(distance2(from, to)) / pd->v0;   /* projectile_estimate_time_to_target: range / initial velocity */
    if (t) {
        ai_fire_trigger(&in, t);   /* the weapon's own cadence (ai_fire.h aif_weapon): a pull it cannot take is lost */
        in.charge_ticks = ai_fire_charge_ticks(p, t);   /* the Hunter's and specops grunt's fuel rod: a shot per charge cycle (ai_fire.h), not one every 3 ticks */
    }
    fire_line_t line = { g, slot, { from[0], from[1], from[2] } };
    float aim[3];
    if (ai_fire_step(&a->fire, &in, &g->rng, fire_line_clear, &line, aim)) {
        if (seated) gameplay_seat_clip_aim(&seat, from, aim);   /* 9c P2: units.c:5880 the aiming vector is clipped to the seat's aiming screen; the shot goes where the unit can aim */
        float muzzle[3];   /* weapons.c:2452: the shot starts at the weapon's `primary trigger` marker, the aim point stays the burst target's */
        if (!seated && slot >= 0 && slot < GP_MAX_ACTORS && gameplay_muzzle_refresh &&
            !held_muzzle_usable(g->tick, g->actor_muzzle_tick[slot], g->actor_muzzle_weapon[slot], a->weapon, g->actor_muzzle[slot], from))
            gameplay_muzzle_refresh(slot);   /* #518: a stale drawn muzzle: the level poses the body from this animator (integrated weapons only) */
        const int at_muzzle = !seated && slot >= 0 && slot < GP_MAX_ACTORS &&
            held_muzzle_usable(g->tick, g->actor_muzzle_tick[slot], g->actor_muzzle_weapon[slot], a->weapon, g->actor_muzzle[slot], from);
        if (at_muzzle) dce_memcpy(muzzle, g->actor_muzzle[slot], sizeof(muzzle));
        else if (!seated && !enemy && a->kind != GP_SENTINEL_K)   /* an ally (marine, bot, recruit) with no marker this tick: just past the hands of the aim pose (held_muzzle.h), never the hip */
            held_ready_point(a->pos, actor_height_now(a), aim, a->yaw, muzzle);
        else dce_memcpy(muzzle, from, sizeof(muzzle));   /* the seat's hand; an enemy (2026-10-27: theirs are right) as before */
        actor_shoot(g, a, slot, muzzle, aim, t, world);
    }
}

/* ---- projectiles (OpenCE items/projectiles.c; docs/archive/feature/WEAPONS_SPEC.md W4, docs/archive/feature/WEAPON_AUDIT.md W4) ----
 * One pool carries every player shot, actor shot and grenade. Velocities are world units per 30 Hz tick, so one update is OpenCE's
 * time_remaining = 1 loop. The definitions are weapons.bin records (weapon.h), set by the caller. */
#define GP_GRENADE_SPEED (10.0f / 30.0f)   /* units.c:11917: aim * unit grenade velocity / 30; the cyborg's is 10 world units per second */
#define GP_GRENADE_RISE 0.05f              /* matg grenade_origin (0, 0.05, 0): units.c :11876 applies it along (forward, X, Y) where Y is cross(global_up, forward) = the camera's LEFT, not world up */
#define GP_COMBINE_MAX 6                   /* projectiles.c:253 MAXIMUM_COMBINING_PROJECTILES */
#define GP_MAT_STONE 2                     /* the world's surface: the BSP carries no material yet (docs/archive/feature/WEAPON_AUDIT.md) */

/* materials of the projectile response table (damage_effect order: dirt, sand, stone, snow, wood, metal hollow / thin / thick,
 * rubber, glass, force field, grunt, hunter armor, hunter skin, elite, jackal, jackal energy shield, engineer skin, engineer force
 * field, flood combat form, flood carrier form, cyborg armor, cyborg energy shield, human armor, human skin, sentinel, monitor,
 * plastic, water, leaves, elite energy shield, ice, hunter shield) */
enum { MAT_GRUNT = 11, MAT_HUNTER_ARMOR = 12, MAT_ELITE = 14, MAT_JACKAL = 15, MAT_JACKAL_SHIELD = 16, MAT_FLOOD = 19, MAT_FLOOD_CARRIER = 20,
       MAT_CYBORG_ARMOR = 21, MAT_CYBORG_SHIELD = 22, MAT_HUMAN_SKIN = 24, MAT_SENTINEL = 25, MAT_MONITOR = 26, MAT_ELITE_SHIELD = 30 };

static const wpn_projectile_def_t *proj_defs;
static unsigned proj_def_count;
static const wpn_response_t *proj_resp;
static unsigned proj_resp_count;
static unsigned grenade_defs[GP_GRENADE_TYPES] = { WPN_NO_PROJECTILE, WPN_NO_PROJECTILE };

void gameplay_set_projectile_defs(const wpn_projectile_def_t *defs, unsigned def_count, const wpn_response_t *responses, unsigned response_count) {
    proj_defs = defs; proj_def_count = defs ? def_count : 0;
    proj_resp = responses; proj_resp_count = responses ? response_count : 0;
}

void gameplay_set_grenade_defs(unsigned frag, unsigned plasma) { grenade_defs[0] = frag; grenade_defs[1] = plasma; }

static const wpn_projectile_def_t *pdef(unsigned index) { return index < proj_def_count ? &proj_defs[index] : NULL; }

static const wpn_response_t *response_for(const wpn_projectile_def_t *d, unsigned material) {
    static const wpn_response_t none = { .default_sound = WPN_NONE, .potential_sound = WPN_NONE, .detonation_sound = WPN_NONE };   /* projectile_definitions.c:26 default_projectile_material_response: all zero, disappear, no effect */
    if (material >= WPN_MATERIALS) return &none;
    unsigned index = d->response_index[material];
    return index < proj_resp_count ? &proj_resp[index] : &none;
}

static float frand(gameplay_t *g) { return (float)(random_next(g) >> 8) * (1.0f / 16777216.0f); }

/* objects/damage.c:1487: ((1 - s) * lower + random(lo, hi) * s), s the speed or distance scale. */
static float damage_amount(gameplay_t *g, float lower, float lo, float hi, float scale) {
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
    extern int gameplay_native_client(const gameplay_t *) __attribute__((weak));
    /* network_damage_deals precedes the host's random damage roll. A client
     * reports definition+scale; do not consume its shot/projectile RNG here. */
    if (mp_match && gameplay_native_client && gameplay_native_client(g)) return 1.0f;
#endif
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
    return (1.0f - scale) * lower + shz_lerpf(lo, hi, frand(g)) * scale;
}

static unsigned actor_material(const gameplay_actor_t *a) {
    switch (a->kind) {
    case GP_GRUNT: return MAT_GRUNT;
    case GP_JACKAL: return a->shield > 0.0f ? MAT_JACKAL_SHIELD : MAT_JACKAL;
    case GP_ELITE: return a->shield > 0.0f ? MAT_ELITE_SHIELD : MAT_ELITE;
    case GP_HUNTER: return MAT_HUNTER_ARMOR;
    case GP_CARRIER: return MAT_FLOOD_CARRIER;
    case GP_MONITOR: return MAT_MONITOR;
    default: return a->faction == GP_SENTINEL ? MAT_SENTINEL : a->faction == GP_FLOOD ? MAT_FLOOD : MAT_HUMAN_SKIN;
    }
}

/* The material type of the struck collision surface of an actor for the melee sound: the body's band material at the hit height (the one
 * cause_damage reads, damage.c:1758), else the unit kind's. */
static unsigned melee_body_material(const gameplay_actor_t *a, const float dir[3], float z) {
    const wpn_body_t *bt = actor_body(a);
    if (bt && a->height > 0.0f) {
        int index = wpn_body_band_material(bt, gameplay_damage_side(dir, a->yaw), (z - a->pos[2]) / a->height);
        if (index < 0 && bt->indirect_material != 0xFFu) index = bt->indirect_material;
        const wpn_body_material_t *m = index >= 0 ? wpn_body_material(bt, (unsigned)index) : NULL;
        if (m) return m->type;
    }
    return actor_material(a);
}

#if DCE_MULTIPLAYER
/* A destructible prop a swing's ray meets (gameplay_vehicle_info_t prop): the nearest one. */
typedef struct {
    int id;
    float dist;
    float dir[3];
    float point[3];
} melee_prop_t;

static void melee_prop_probe(melee_prop_t *best, const float origin[3], const float dir[3],
                             float reach, const gameplay_world_t *world) {
    if (!vehicle_ops || !vehicle_ops->ray || !vehicle_ops->info || !world)
        return;
    float dist = reach;
    float normal[3];
    const int id = vehicle_ops->ray(world->user, origin, dir, reach, 0.0f, -1, &dist, normal);
    gameplay_vehicle_info_t info;
    if (id < 0 || !vehicle_ops->info(world->user, id, &info) || !info.prop)
        return;
    if (best->id >= 0 && dist >= best->dist)
        return;
    best->id = id;
    best->dist = dist;
    for (int k = 0; k < 3; k++) {
        best->dir[k] = dir[k];
        best->point[k] = origin[k] + dir[k] * dist;
    }
}

/* The swing's blow on a prop: the weapon's melee damage, as it lands on an actor. */
static void melee_prop_blow(gameplay_t *g, const melee_prop_t *prop, int owner, unsigned faction,
                            const wpn_melee_t *melee, float scale, const gameplay_world_t *world) {
    gameplay_hit_t ctx;
    fill_hit(&ctx, GP_HIT_MELEE, prop->dir, prop->point, GP_PART_UNKNOWN, owner);
    const float amount = damage_amount(g, melee->damage_min, melee->damage_lo,
                                       melee->damage_hi, scale);
    dmg_t blow = {
        .amount = amount,
        .attacker = owner,
        .attacker_faction = (uint8_t)faction,
        .slot = WPN_DAMAGE_IMPACT,
        .def = tables_on() ? wpn_damage_at(melee->damage) : NULL,
        .has_z = 1,
        .point_z = prop->point[2],
        .dir = prop->dir,
        .point = prop->point,
    };
    vehicle_cause_damage(g, prop->id, &blow, &ctx, world);
}
#endif

/* units.c:9081-9169: the 5 x 5 fan. perpendicular3d (real_math.c:145) picks the axis with the smallest component, cross = facing x perpendicular. */
#if DCE_MULTIPLAYER
/* The fan's centre ray of a swing owned by an actor: OpenCE's; gameplay_mp_bot_melee sets
 * the sword's only around its one call and puts it back. */
static float owner_melee_reach = GP_PLAYER_MELEE_REACH;
static gameplay_melee_t melee_owner(gameplay_t *g, const float origin[3], const float aim[3], const wpn_melee_t *melee, float scale,
                                    const gameplay_world_t *world, int owner, float player_yaw) {
#else
gameplay_melee_t gameplay_melee(gameplay_t *g, const float origin[3], const float aim[3], const wpn_melee_t *melee, float scale,
                                const gameplay_world_t *world) {
#endif
    gameplay_melee_t out = { -1, -1, 0, 0xFFFFu, 0 };
    if (!g || !melee || !valid_pos(origin) || !valid_pos(aim) || !finite_float(scale)) return out;
#if DCE_MULTIPLAYER
    const unsigned faction = owner >= 0 ? g->actors[owner].faction : GP_PLAYER_FACTION;
    const float *source = owner >= 0 ? g->actors[owner].pos : g->player_pos;
    int best_player = 0;
    melee_prop_t best_prop = { .id = -1 };
#endif
    float d2 = length2(aim);
    if (d2 < 1.0e-8f || !finite_float(d2)) return out;
    shz_vec3_t facing = shz_vec3_scale(shz_vec3_init(aim[0], aim[1], aim[2]), shz_inv_sqrtf(d2));
    float ax = shz_fabsf(facing.x), ay = shz_fabsf(facing.y), az = shz_fabsf(facing.z);
    shz_vec3_t perp = ax <= ay && ax <= az ? shz_vec3_init(0.0f, facing.z, -facing.y)
                    : ay <= az ? shz_vec3_init(-facing.z, 0.0f, facing.x) : shz_vec3_init(facing.y, -facing.x, 0.0f);
    perp = shz_vec3_normalize(perp);
    shz_vec3_t cross = shz_vec3_cross(facing, perp);
    float best_t = 2.0f, best_point[3] = { 0.0f, 0.0f, 0.0f }, best_dir[3] = { 0.0f, 0.0f, 0.0f };
    int object = 0;   /* best_object_index != NONE: an actor or a door has been struck */
#if DCE_MULTIPLAYER
    /* the held skull's longer reach is the human's only; a bot keeps OpenCE's, or its
     * sword's */
    const float reach = owner < 0 ? player_melee_reach : owner_melee_reach;
#else
    const float reach = player_melee_reach;
#endif
    for (int o = -2; o <= 2; o++) {
        for (int i = -2; i <= 2; i++) {
            shz_vec3_t ray = shz_vec3_add(shz_vec3_scale(facing, reach),
                                          shz_vec3_scale(shz_vec3_add(shz_vec3_scale(cross, (float)i), shz_vec3_scale(perp, (float)o)), 0.1f));
            float end[3] = { origin[0] + ray.x, origin[1] + ray.y, origin[2] + ray.z }, rl2 = shz_vec3_dot(ray, ray);
            float rinv = shz_inv_sqrtf(rl2), len = rl2 * rinv, dir[3] = { ray.x * rinv, ray.y * rinv, ray.z * rinv };
            unsigned mat = COLL_MATERIAL_NONE;
            int device = -1;
            float fraction = world && world->trace_m ? world->trace_m(world->user, origin, end, 0.0f, &mat, &device)
                                                     : trace(world, origin, end, 0.0f);
            if (!finite_float(fraction) || fraction < 0.0f) fraction = 0.0f;
            if (fraction > 1.0f) fraction = 1.0f;
            float nearest = len * fraction;
            int hit = -1;
            for (int k = 0; k < GP_MAX_ACTORS; k++) {
                const gameplay_actor_t *a = &g->actors[k];
#if DCE_MULTIPLAYER
                if (k == owner) continue;
#endif
                if (!a->occupied || a->state == GP_DEAD || g->actor_veiled[k]) continue;   /* the player's melee: a hidden enemy is not there (ENEMY HIDE) */
                volume_t v = body_volume(a);
                float t = body_hit(origin, dir, v.feet, v.height, v.radius, nearest, NULL);
                if (t < nearest) { nearest = t; hit = k; }
            }
#if DCE_MULTIPLAYER
            if (owner >= 0 && !g->player.dead) {
                const float t = body_hit(origin, dir, g->player_pos, player_eye_height(g) + GP_PLAYER_RADIUS,
                                         GP_PLAYER_RADIUS, nearest, NULL);
                if (t < nearest) { nearest = t; hit = GP_MAX_ACTORS; }
            }
#endif
#if DCE_MULTIPLAYER
            if (hit < 0 && fraction < 1.0f && device < 0)
                melee_prop_probe(&best_prop, origin, dir, nearest, world);
#endif
            if (hit >= 0) {   /* a biped beats whatever was struck before it, and a nearer biped beats a farther one (:9099-9110) */
                float t = nearest / len;
#if DCE_MULTIPLAYER
                if ((out.actor < 0 && !best_player) || t < best_t) {
                    best_player = hit == GP_MAX_ACTORS;
                    out.actor = best_player ? -1 : hit; best_t = t;
#else
                if (out.actor < 0 || t < best_t) {
                    out.actor = hit; best_t = t;
#endif
                    for (int c = 0; c < 3; c++) { best_point[c] = origin[c] + dir[c] * nearest; best_dir[c] = dir[c]; }
#if DCE_MULTIPLAYER
                    if (best_player) {
                        const wpn_body_t *bt = wpn_player_body();
                        const float height = player_eye_height(g) + GP_PLAYER_RADIUS;
                        int band = bt ? wpn_body_band_material(bt, gameplay_damage_side(dir, player_yaw),
                            shz_divf(best_point[2] - g->player_pos[2], height)) : -1;
                        if (band < 0 && bt && bt->indirect_material != 0xFFu) band = bt->indirect_material;
                        const wpn_body_material_t *mat = band >= 0 ? wpn_body_material(bt, (unsigned)band) : NULL;
                        out.material = mat ? mat->type : WPN_MAT_CYBORG;
                    } else
#endif
                    out.material = melee_body_material(&g->actors[hit], dir, best_point[2]);
                }
                object = 1; out.hit = 1; out.body = 1;
            } else if (fraction < 1.0f) {
                if (device >= 0) {   /* a machine is an object: the first one struck stays best unless an actor replaces it */
                    if (!object) { object = 1; out.device = device; out.material = mat != COLL_MATERIAL_NONE ? mat : 0xFFFFu; }
                    out.hit = 1;
                } else if (!object) {   /* a structure only gives its material while nothing else was struck (:9072) */
                    out.material = mat != COLL_MATERIAL_NONE ? mat : 0xFFFFu;
                    out.hit = out.hit || out.material != 0xFFFFu;
                }
            }
        }
    }
#if DCE_MULTIPLAYER
    if (best_prop.id >= 0 && out.actor < 0 && !best_player)
        melee_prop_blow(g, &best_prop, owner, faction, melee, scale, world);
    if (out.actor >= 0 || best_player) {
        out.device = -1;
        gameplay_actor_t *a = best_player ? NULL : &g->actors[out.actor];
        const unsigned victim_faction = a ? a->faction : GP_PLAYER_FACTION;
        if (hostile(g, faction, victim_faction) || friendly_damage_on(g)) {
            const float *feet = a ? a->pos : g->player_pos;
            const float height = a ? gameplay_actor_pill_height(a) : player_eye_height(g) + GP_PLAYER_RADIUS;
            gameplay_hit_t ctx;
            fill_hit(&ctx, GP_HIT_MELEE, best_dir, best_point, body_part(best_point[2], feet, height), owner);
            dmg_t blow = { .amount = damage_amount(g, melee->damage_min, melee->damage_lo, melee->damage_hi, scale), .attacker = owner,
                           .attacker_faction = (uint8_t)faction, .slot = WPN_DAMAGE_IMPACT, .def = tables_on() ? wpn_damage_at(melee->damage) : NULL,
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
                           .has_z = 1, .point_z = best_point[2], .dir = best_dir, .point = best_point, .scale = scale };
#else /* POC-ONLY BASELINE */
                           .has_z = 1, .point_z = best_point[2], .dir = best_dir, .point = best_point };
#endif /* POC-ONLY END */
            if (best_player && blow.def && blow.def->side_effect == WPN_SIDE_EFFECT_LETHAL_TO_THE_UNSUSPECTING) {
                const shz_sincos_t look = shz_sincosf(player_yaw);
                blow.player_backstab = shz_vec2_dot(shz_vec2_init(feet[0] - source[0], feet[1] - source[1]),
                                                   shz_vec2_init(look.cos, look.sin)) > 0.0f;
            }
#if WPN_H2_KINDS
            const unsigned melee_row = weapon_h2_cam_melee(melee);
            if (melee_row != WPN_H2_CAM_NONE) blow.melee_cam = (uint8_t)(melee_row + 1u);
#endif
            cause_damage(g, out.actor, &blow, &ctx, source, GP_INVALID_ID, world);
            if (a && a->state != GP_DEAD && hostile(g, faction, a->faction)) {
                a->target = owner; a->last_seen = 2.0f;
                dce_memcpy(a->last_target, source, sizeof(a->last_target));
            }
        }
    }
    if (out.hit && melee->response_hi > 0.0f && owner >= 0) {
        /* Same response as the existing local swing, applied to its actual owner. */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
        dmg_t response = { .scale = 1.0f, .amount = damage_amount(g, melee->response_min, melee->response_lo, melee->response_hi, 1.0f),
#else /* POC-ONLY BASELINE */
        dmg_t response = { .amount = damage_amount(g, melee->response_min, melee->response_lo, melee->response_hi, 1.0f),
#endif /* POC-ONLY END */
                           .attacker = GP_TARGET_NONE, .falling = 1, .raw = 1 };
        cause_damage(g, owner, &response, NULL, NULL, GP_INVALID_ID, world);
    } else
#else
    if (out.actor >= 0) {
        out.device = -1;
        gameplay_actor_t *a = &g->actors[out.actor];
        if (hostile(g, GP_PLAYER_FACTION, a->faction) || friendly_damage_on(g)) {   /* :9260 only a biped takes the blow */
            gameplay_hit_t ctx;
            fill_hit(&ctx, GP_HIT_MELEE, best_dir, best_point, body_part(best_point[2], a->pos, gameplay_actor_pill_height(a)), -1);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
            dmg_t blow = { .scale = 1.0f, .amount = damage_amount(g, melee->damage_min, melee->damage_lo, melee->damage_hi, scale), .attacker = -1,
#else /* POC-ONLY BASELINE */
            dmg_t blow = { .amount = damage_amount(g, melee->damage_min, melee->damage_lo, melee->damage_hi, scale), .attacker = -1,
#endif /* POC-ONLY END */
                           .attacker_faction = GP_PLAYER_FACTION, .slot = WPN_DAMAGE_IMPACT, .def = tables_on() ? wpn_damage_at(melee->damage) : NULL,
                           .has_z = 1, .point_z = best_point[2], .dir = best_dir, .point = best_point };
            cause_damage(g, out.actor, &blow, &ctx, g->player_pos, GP_INVALID_ID, world);
            if (a->state != GP_DEAD && hostile(g, GP_PLAYER_FACTION, a->faction)) {
                a->target = -1; a->last_seen = 2.0f;
                dce_memcpy(a->last_target, g->player_pos, sizeof(a->last_target));
            }
        }
    }
#endif
    if (out.hit && melee->response_hi > 0.0f)   /* :9279 the swing's response damage on the swinger */
        gameplay_damage_player(g, damage_amount(g, melee->response_min, melee->response_lo, melee->response_hi, 1.0f), world);
    return out;
}
#if DCE_MULTIPLAYER
gameplay_melee_t gameplay_melee(gameplay_t *g, const float origin[3], const float aim[3], const wpn_melee_t *melee, float scale,
                                const gameplay_world_t *world) {
    return melee_owner(g, origin, aim, melee, scale, world, -1, 0.0f);
}

gameplay_melee_t gameplay_mp_human_melee(gameplay_t *g, int owner, const float origin[3], const float aim[3],
                                        const wpn_melee_t *melee, float scale, float player_yaw, const gameplay_world_t *world) {
    const gameplay_melee_t miss = {-1, -1, 0, 0xFFFFu, 0};
    if (!g || !mp_match || owner < 0 || owner >= GP_MAX_ACTORS || !finite_float(player_yaw)) return miss;
    const gameplay_actor_t *a = &g->actors[owner];
    if (!a->occupied || a->state == GP_DEAD || !(a->ai_flags & GP_AI_REMOTE_HUMAN)) return miss;
    return melee_owner(g, origin, aim, melee, scale, world, owner, player_yaw);
}

gameplay_melee_t gameplay_mp_bot_melee(gameplay_t *g, int owner, const float origin[3],
                                      const float aim[3], const wpn_melee_t *melee, float reach,
                                      float player_yaw, const gameplay_world_t *world) {
    const gameplay_melee_t miss = {-1, -1, 0, 0xFFFFu, 0};
    if (!g || !mp_match || owner < 0 || owner >= GP_MAX_ACTORS || !finite_float(reach))
        return miss;
    const gameplay_actor_t *a = &g->actors[owner];
    if (!a->occupied || a->state == GP_DEAD || (a->ai_flags & GP_AI_REMOTE_HUMAN))
        return miss;
    owner_melee_reach = reach;
    const gameplay_melee_t hit = melee_owner(g, origin, aim, melee, 1.0f, world, owner,
                                             player_yaw);
    owner_melee_reach = GP_PLAYER_MELEE_REACH;
    return hit;
}
#endif

/* ---- AI melee: the charge action's melee goal and the unit's melee swing (hunters, elites) ----
 * OpenCE (re-read 2026-10-20), source/ai and source/units:
 *   ai/actions.c:2255-2350 actor_action_handle_combat_selection: an actor that is not already charging, not bursting, not in a vehicle and whose
 *     target prop is within `melee range` (variant, ranged_combat; `berserk melee range` when berserk (H2: the Hunter) or weaponless) starts a
 *     charge with the melee goal, at most once every melee delay: (difficulty scale * actr `melee attack delay` + difficulty base) seconds after
 *     emotions.last_melee_attack_time, checked every 10 ticks (last_melee_check_time).
 *   ai/action_charge.c:925-1060 action_charge_setup + :154-195 find_target_range: the strike condition's numbers come from the unit's melee attack
 *     animation, unit_get_melee_range_and_ticks (units.c:1344): melee_ticks_until_dangerous = its key frame index, melee_danger_range = the root
 *     motion x offset after the key frame (animation_get_x_offsets, model_animations.c:387: the whole sum minus the sum through the key frame).
 *   ai/action_charge.c:519-735 action_charge_perform: every tick it updates last_melee_attack_time (so the delay runs from the end of the charge), and
 *     strikes when the target is closer than 0.8, else when the distance to the target's led position (velocity * a lead fraction * key ticks) is below
 *     melee_danger_range + the actr `melee fudge factor` (berserk.melee_attack_range), and the body faces it within 30 degrees (0.866 in 2D; else the
 *     actor keeps turning). The strike is unit_melee_attack_begin (units.c:4372): the unit faces the target and plays the animation. The charge gives
 *     up when `melee charge time` (berserk.melee_attack_charge_timer) has passed without a strike (:744). The abort range (:360-393) applies only to a
 *     berserk or weaponless actor: H2 models the berserk one (the weaponless one is not). Leaping (the elite commander's melee leap) is not modelled.
 *   units/units.c:10372 the animation's key frame event calls unit_cause_melee_damage (:8840): area_of_effect_cause_damage of the unit definition's
 *     `melee damage` jpt! (the weapon's own only with _weapon_non_players_use_melee_damage_bit: no hunter or elite weapon sets it) at the "melee" marker,
 *     objects_in_sphere of the jpt's radius, damage scale 1 inside the radius (damage.c area_of_effect_cause_damage_to_object: radius delta 0), the roll
 *     (1 - s) * lower + random(lo, hi) * s (damage.c:1487), then the ordinary damage chain (enemy damage row, shield, materials).
 * Dreamcast adaptations (docs/archive/campaign/CAMPAIGN_RUNTIME.md "AI melee"):
 *   - the numbers below are read from the b30 tags (halotags: actr, unit `melee damage` jpt!, antr melee attack animation of the stand seat's weapon
 *     class) and compiled in: weapons.bin carries only the actv's melee ranges and delay (wpn_ai_fire_t), and exporting the rest would change a10's
 *     weapons.bin.
 *   - the animation does not play (the actors have no melee clips): the swing is a timer of the animation's frame count, the root motion of its frame
 *     info is applied as an even advance (before and after the key frame) and the blow lands on the key frame tick.
 *   - the "melee" marker is not exported: the sphere is centred GP_MELEE_MARKER_REACH in front of the body at half height (HYPOTHESIS), the victim is a
 *     sphere of its half height (the bounding sphere stand-in) and the line from the body's centre must be clear (the area-of-effect collision test).
 *   - the area damage reaches hostile bodies only (or any with friendly_fire); OpenCE's does not exclude allies in the sphere (the jpt only spares
 *     the owner).
 *   - no knockback (the jpt's instantaneous acceleration pushes the victim; here it only marks the death as instant, units.c:7099).
 * The Flood forms (floodcombat elite / human, infection, carrier; same machinery, numbers read from the c10, c20, c40, d20 and d40 tags by
 * tools/assets/probe_actor_kinds.py, which prints every constant below):
 *   - a weaponless actor charges with the BERSERK melee range (actions.c:2255-2350 `!actor_has_ranged_weapon -> use_berserk_range`; weapons.bin has
 *     berserk_melee_range): the unarmed elite form from 14 wu, the unarmed human form from 6, the infection form from 1.5, the carrier (actr flag
 *     always_berserk_in_attacking_mode, actions.c:1258) from 4.5; a form with a gun uses `melee range` (1.75). The charge delay is the same.
 *   - the combat forms: jpt floodcombat elite\melee (10 / 12..16) with the 51 frame 'stand pistol melee%0' (key 16), floodcombat_human\melee
 *     (20 / 20..30) with the 50 frame 'stand pistol melee' (key 15); actr fudge 0.75, charge time 3 s. The infection form: jpt flood_infection\melee
 *     (0.2 / 3..3), 'stand unarmed melee' 40 frames key 0, fudge 1.0. DIFFERENCE: OpenCE's infection form attacks by LEAPING (swarm_actor, actor_type_infection.c
 *     infection_swarm_control: impact melee, attach, melee_continuous, die on a shield) and the combat forms leap too (actr melee leap range 2..4.5,
 *     action_charge.c _charge_goal_melee_leaping): the port walks up and bites once per melee delay. Not modelled, like the elite commander's leap.
 *   - the carrier is suicidal (actr flag suicidal_melee_attack -> state_data->melee_suicide, unit flag melee_attack_is_fatal, units.c:4433): it strikes when
 *     closer than 0.8 or `melee fudge factor` (0.1), or inside `suicide sensing distance` (3.7) while the target is moving away from it faster than it
 *     closes (action_charge.c:643-660), skips the alignment test (:680). CONFIRMED (re-read 2026-10-20, lane C): unit_melee_attack_begin sets the unit's animation state to
 *     dying at the strike (units.c:4433-4437), so the key frame event reaches no unit_cause_melee_damage (:10325: a switch on that state) and the jpt floodcombat elite\melee
 *     below is never applied to the carrier; the swing's last frame ends the dying state and the unit is destroyed (:10374 unit_destroy): the body destroyed effect (the
 *     area damage of carrier_pop) and the burst of 3 to 6 infection forms (GP_EVENT_CARRIER_BURST; the level spawns them, units.c:1619 / actors.c:2851). See suicide_end. */
#define GP_MELEE_MARKER_REACH 0.35f
#define GP_MELEE_POINT_BLANK 0.8f           /* action_charge.c:540: the strike is unconditional this close */
#define GP_MELEE_ALIGN_DOT 0.8660254f       /* :694 minimum_alignment on the ground */

typedef struct {
    float damage_lower, damage_lo, damage_hi, radius;   /* the unit's `melee damage` jpt!: damage lower bound, upper bound pair, radius */
    float attack_range;                                  /* actr berserk.melee_attack_range (the tag's `melee fudge factor`) */
    float key_x, total_x;                                /* animation_get_x_offsets of the melee attack animation: through the key frame, whole */
    uint16_t charge_ticks;                               /* berserk.melee_attack_charge_timer (the tag's `melee charge time`) in ticks */
    uint8_t key_tick, frames;                            /* the animation's key frame index (the blow) and frame count */
    uint8_t suicide;                                     /* actr suicidal_melee_attack: the striker is destroyed when its swing ends (suicide_end), it has no blow */
    float suicide_sense;                                 /* actr berserk.suicide_sensing_distance */
} melee_def_t;

/* hunter: jpt characters\hunter\melee (35 / 35..45, radius 0.3, instantaneous acceleration 9), antr "stand unarmed melee" 61 frames key 18,
 * actr hunter (fudge 0.175, charge time 4 s). */
static const melee_def_t melee_hunter = { 35.0f, 35.0f, 45.0f, 0.3f, 0.175f, 0.9425f, 2.566f, 120, 18, 61, 0, 0.0f };
/* elite: jpt characters\elite\elite melee (20 / 30..35, radius 0.5, acceleration 2.5). The energy sword class (weapon labels fb, pb, c needler): antr "stand sword
 * melee" 28 frames key 15; actr fudge 0.4 (commander) / 0.5 (stealth sword): 0.45; charge time 8 s. */
static const melee_def_t melee_sword = { 20.0f, 30.0f, 35.0f, 0.5f, 0.45f, 0.8148f, 0.9897f, 240, 15, 28, 0, 0.0f };
/* The second permutation of the sword class: antr "stand sword melee%1" 35 frames key 13, frame info through the key 0.9928, whole 1.3117 (the chain "%0" -> "%1" carries
 * the cumulative normalized weights 0.5 / 1.0). Same jpt and actr as the head. */
static const melee_def_t melee_sword_b = { 20.0f, 30.0f, 35.0f, 0.5f, 0.45f, 0.9928f, 1.3117f, 240, 13, 35, 0, 0.0f };
/* every other elite weapon: antr "stand pistol melee" 40 frames key 20; actr fudge 0 (the stealth plasma elite 0.2), charge time 2.5..3 s (commander 8). */
static const melee_def_t melee_elite = { 20.0f, 30.0f, 35.0f, 0.5f, 0.0f, 0.6409f, 1.4831f, 90, 20, 40, 0, 0.0f };
/* floodcombat elite form: jpt characters\floodcombat elite\melee (10 / 12..16, radius 1.0), antr 'stand pistol melee%0' 51 frames key 16 (every weapon class of
 * the graph, the unarmed one too), actr fudge 0.75, charge time 3 s. */
static const melee_def_t melee_flood_elite = { 10.0f, 12.0f, 16.0f, 1.0f, 0.75f, 0.3745f, 0.9895f, 90, 16, 51, 0, 0.0f };
/* its second permutation: 'stand pistol melee%1' 37 frames key 16, frame info through the key 0.3406, whole 0.6941 (weights 0.5 / 1.0 like the sword's) */
static const melee_def_t melee_flood_elite_b = { 10.0f, 12.0f, 16.0f, 1.0f, 0.75f, 0.3406f, 0.6941f, 90, 16, 37, 0, 0.0f };
/* floodcombat_human: jpt characters\floodcombat_human\melee (20 / 20..30, radius 1.0), antr 'stand pistol melee' 50 frames key 15, actr fudge 0.75, charge 3 s. */
static const melee_def_t melee_flood_human = { 20.0f, 20.0f, 30.0f, 1.0f, 0.75f, 0.4655f, 0.8959f, 90, 15, 50, 0, 0.0f };
/* infection form: jpt characters\flood_infection\melee (0.2 / 3..3, radius 1.0), antr 'stand unarmed melee' 40 frames key 0 and no root motion, actr fudge 1.0, charge 3 s. */
static const melee_def_t melee_infection = { 0.2f, 3.0f, 3.0f, 1.0f, 1.0f, 0.0f, 0.0f, 90, 0, 40, 0, 0.0f };
/* carrier: unit melee jpt characters\floodcombat elite\melee (the carrier bipd names it; NOT applied, see the block above: the first four numbers are the tag's and
 * tests/test_actor_kinds.py keeps them equal to it), antr 'stand unarmed melee' 40 frames key 0 (root motion 0.009 / 0.4886), actr fudge 0.1, charge time 3 s,
 * suicide sensing distance 3.7. */
static const melee_def_t melee_carrier = { 10.0f, 12.0f, 16.0f, 1.0f, 0.1f, 0.009f, 0.4886f, 90, 0, 40, 1, 3.7f };

static const melee_def_t *melee_def_of(const gameplay_actor_t *a) {
    if (a->kind == GP_HUNTER) return &melee_hunter;
    if (a->kind == GP_FLOODCOMBAT) return flood_elite_form(a) ? &melee_flood_elite : &melee_flood_human;
    if (a->kind == GP_INFECTION) return &melee_infection;
    if (a->kind == GP_CARRIER) return &melee_carrier;
    if (a->kind != GP_ELITE) return NULL;   /* no other unit of the campaigns has a `melee damage` jpt!: nothing to strike with */
    const wpn_variant_t *v = a->vlink == GP_VLINK_LINKED ? wpn_variant_at(a->variant) : NULL;
    /* the melee attack animation is the weapon CLASS' (units.c:10658): the elite graph's sword class holds the weapon types fb, pb and 'c needler' in every map's
     * graph (a10 .. d40, tools/assets/convert_anims.py melee_labels; tests/test_actor_kinds.py), the pistol class pr, hp, pp, ne */
    return v && (strcmp(v->weapon_label, "fb") == 0 || strcmp(v->weapon_label, "pb") == 0 || strcmp(v->weapon_label, "c needler") == 0) ? &melee_sword : &melee_elite;
}

/* The permutation chains (animation_choose_random_permutation_internal, model_animations.c:692): the walk takes the first link whose cumulative normalized weight
 * is >= a draw in [0, 1) from the game-state stream (the head is 0.5 on both chains, the second 1.0). The strike test (action_charge.c:154-195 via units.c:1344
 * unit_get_melee_range_and_ticks) reads the HEAD clip, so `head` times the charge and the picked link times the swing and the blow. Only the chains draw: a
 * single clip needs no number (OpenCE draws one for every animation set; the port draws where the draw decides something). */
#define GP_MELEE_HEAD_WEIGHT 0.5f
static const melee_def_t *melee_next(const melee_def_t *head) {
    return head == &melee_sword ? &melee_sword_b : head == &melee_flood_elite ? &melee_flood_elite_b : NULL;
}
static const melee_def_t *melee_picked(const melee_def_t *head, unsigned perm) { return perm == 1 && melee_next(head) ? melee_next(head) : head; }
/* The striker is in the dying state (units.c:4431-4436 melee_attack_is_fatal): the carrier's swing, which nothing interrupts but its death. */
static int swing_is_fatal(const gameplay_actor_t *a) {
    if (a->melee_state != GP_MELEE_SWING) return 0;
    const melee_def_t *def = melee_def_of(a);
    return def && def->suicide;
}

typedef struct { float pos[3], vel[3], radius, height; } melee_target_t;

/* The body the actor charges (its target prop): the player or a hostile actor. */
static int melee_target(const gameplay_t *g, const gameplay_actor_t *a, melee_target_t *t) {
    if (a->target == -1) {
        if (g->player.dead) return 0;
        dce_memcpy(t->pos, g->player_pos, sizeof(t->pos)); dce_memcpy(t->vel, g->player_vel, sizeof(t->vel));
        t->radius = GP_PLAYER_RADIUS; t->height = player_eye_height(g) + GP_PLAYER_RADIUS;
        return 1;
    }
    if (a->target >= 0 && a->target < GP_MAX_ACTORS) {
        const gameplay_actor_t *o = &g->actors[a->target];
        if (!o->occupied || o->state == GP_DEAD || !hostile(g, a->faction, o->faction)) return 0;
        dce_memcpy(t->pos, o->pos, sizeof(t->pos)); dce_memcpy(t->vel, o->vel, sizeof(t->vel));
        t->radius = o->radius; t->height = o->height;
        return 1;
    }
    return 0;
}

/* The blow (units.c:8881 unit_cause_melee_damage on the key frame). */
static void melee_blow(gameplay_t *g, gameplay_actor_t *a, int slot, const melee_def_t *def, const gameplay_world_t *world) {
    shz_sincos_t sc = shz_sincosf(a->yaw);
    float centre[3] = { a->pos[0] + sc.cos * GP_MELEE_MARKER_REACH, a->pos[1] + sc.sin * GP_MELEE_MARKER_REACH, a->pos[2] + a->height * 0.5f };
    float epicentre[3] = { a->pos[0], a->pos[1], a->pos[2] + a->height * 0.5f };
    int player_ok = !g->player.dead && (hostile(g, a->faction, GP_PLAYER_FACTION) || friendly_damage_on(g));
    for (int i = -1; i < GP_MAX_ACTORS; i++) {
        float pos[3], radius, height;
        volume_t volume = { { 0.0f, 0.0f, 0.0f }, 0.0f, 0.0f };
        int has_volume = 0;
        if (i == -1) {
            if (!player_ok) continue;
            dce_memcpy(pos, g->player_pos, sizeof(pos)); radius = GP_PLAYER_RADIUS; height = player_eye_height(g) + GP_PLAYER_RADIUS;
        } else {
            const gameplay_actor_t *o = &g->actors[i];
            if (i == slot || !o->occupied || o->state == GP_DEAD || !(hostile(g, a->faction, o->faction) || friendly_damage_on(g))) continue;
            dce_memcpy(pos, o->pos, sizeof(pos)); radius = o->radius; height = gameplay_actor_pill_height(o);
            volume = body_volume(o); has_volume = 1;
        }
        float middle[3] = { pos[0], pos[1], pos[2] + height * 0.5f };
        float bound = radius > height * 0.5f ? radius : height * 0.5f;
        float sphere[3] = { middle[0], middle[1], middle[2] };   /* the victim sphere the swing's radius is tested against */
        if (has_volume) { sphere[2] = volume.feet[2] + volume.height * 0.5f; bound = volume.radius > volume.height * 0.5f ? volume.radius : volume.height * 0.5f; }   /* the sentinel's sphere (body_volume); the hit point and the part band keep the actor's pill */
        float reach = def->radius + bound;
        if (distance2(centre, sphere) > reach * reach) continue;
        if (world && trace(world, epicentre, middle, 0.0f) < 0.999f) continue;   /* damage.c:646 collision_blocked: the epicentre cannot see the body */
        float dir[3] = { middle[0] - epicentre[0], middle[1] - epicentre[1], middle[2] - epicentre[2] };
        unit_dir(dir, dir);
        dmg_t d = { .amount = damage_amount(g, def->damage_lower, def->damage_lo, def->damage_hi, 1.0f), .attacker = slot,
                    .attacker_faction = a->faction, .slot = WPN_DAMAGE_IMPACT, .has_z = 1, .point_z = middle[2], .dir = dir, .scale = 1.0f };
        if (i == -1) cause_damage(g, -1, &d, NULL, a->pos, a->variant_tag, world);
        else {
            gameplay_hit_t ctx;
            fill_hit(&ctx, GP_HIT_MELEE, dir, middle, body_part(middle[2], pos, height), slot);
            ctx.flags |= GP_HITF_INSTANT;   /* the jpt's instantaneous acceleration is 9 (hunter) / 2.5 (elite): at least 2 (units.c:7099) */
            cause_damage(g, i, &d, &ctx, a->pos, a->variant_tag, world);
        }
    }
}

static void melee_end(gameplay_actor_t *a) {
    a->melee_state = GP_MELEE_NONE; a->melee_age = 0; a->melee_perm = 0;
    a->vel[0] = a->vel[1] = a->vel[2] = 0.0f;
}

static void carrier_pop(gameplay_t *g, gameplay_actor_t *a, int slot, const gameplay_world_t *world);   /* below, with area_damage */

/* ---- AI dive and evade (F-PARITY-EVADE; the declarations in gameplay.h say what the level supplies) ----
 * OpenCE: actions.c:3495 actor_action_try_to_dive starts the unit's animation impulse, the clip's frame info then moves and turns the biped every tick (bipeds.c:3633-3764
 * biped_update_moving, dx forward / dy left / dyaw, turn first and then the offset in the new frame; the last frame's info is never applied, units.c:10432). The clip plays one frame
 * a 30 Hz tick, so the dive age is the frame. Dreamcast: the move goes through the world's move at every tick (the groups of move_actor would apply a fraction of the clip), the
 * actor is busy for the whole clip (the loop in gameplay_update skips its step, shot and throw) and the body does not turn to a target: the clip's dyaw is all the turn it gets. */
static const gameplay_dive_ops_t *dive_ops;
void gameplay_set_dive_ops(const gameplay_dive_ops_t *ops) { dive_ops = ops; }

unsigned gameplay_actor_dive_ticks(const gameplay_t *g, const gameplay_actor_t *a, unsigned kind) {
    if (!g || !a || kind >= GP_DIVE_KINDS || !dive_ops || !dive_ops->ticks) return 0;
    const int slot = (int)(a - g->actors);
    if (slot < 0 || slot >= GP_MAX_ACTORS) return 0;
    const unsigned t = dive_ops->ticks(dive_ops->user, slot, kind);
    return t > 255u ? 255u : t;   /* the age is a byte */
}

static int actor_slot_ok(const gameplay_t *g, const gameplay_actor_t *a) { return g && a && a >= g->actors && a < g->actors + GP_MAX_ACTORS; }
int gameplay_actor_diving(const gameplay_t *g, const gameplay_actor_t *a) { return actor_slot_ok(g, a) && g->dive[a - g->actors].kind && a->state != GP_DEAD ? (int)g->dive[a - g->actors].kind - 1 : -1; }
unsigned gameplay_actor_dive_age(const gameplay_t *g, const gameplay_actor_t *a) { return actor_slot_ok(g, a) ? g->dive[a - g->actors].age : 0u; }

int gameplay_actor_dive(gameplay_t *g, gameplay_actor_t *a, unsigned kind, const gameplay_world_t *world) {
    if (!actor_slot_ok(g, a) || !a->occupied || a->state == GP_DEAD || a->dormant || g->dive[a - g->actors].kind) return 0;
    if (a->ai_flags & (GP_AI_SEATED | GP_AI_BRAINDEAD) || a->melee_state != GP_MELEE_NONE) return 0;   /* a swing or a charge owns the body (the charge is faithful, actions.c:4770; a charging actor does not dive) */
    if (a->dcrouch & GP_DCROUCH_DOWN) return 0;   /* OpenCE asks the unit's CURRENT seat (units.c:8719-8731 unit_test_animation_impulse); the port bakes the stand seat's clips only, so a crouched actor does not dive (DEPARTURE until the crouch seat's slots are read) */
    const int slot = (int)(a - g->actors);
    if (g->gren[slot].wind) return 0;   /* in the wind-up of a throw */
    if (!gameplay_actor_dive_ticks(g, a, kind)) return 0;
    g->dive[slot].kind = (uint8_t)(kind + 1u); g->dive[slot].age = 0;
    a->goal_valid = 0;
    a->vel[0] = a->vel[1] = a->vel[2] = 0.0f;
    if (a->state != GP_ATTACK) a->state = GP_IDLE;
    shz_sincos_t sc = shz_sincosf(a->yaw);
    const float to[3] = { sc.cos, sc.sin, (float)kind };
    emit(g, world, GP_EVENT_ACTOR_DIVE, a->id, a->pos, to);
    return 1;
}

static void dive_update(gameplay_t *g, gameplay_actor_t *a, int slot, const gameplay_world_t *world) {
    const unsigned kind = (unsigned)g->dive[slot].kind - 1u, ticks = gameplay_actor_dive_ticks(g, a, kind);
    if (!ticks || g->dive[slot].age >= ticks) { g->dive[slot].kind = 0; g->dive[slot].age = 0; a->vel[0] = a->vel[1] = a->vel[2] = 0.0f; return; }
    float m[3] = { 0.0f, 0.0f, 0.0f };
    float delta[3] = { 0.0f, 0.0f, 0.0f };
    if (dive_ops->motion && dive_ops->motion(dive_ops->user, slot, kind, g->dive[slot].age, m) && finite_float(m[0]) && finite_float(m[1]) && finite_float(m[2])) {
        a->yaw += m[2];   /* bipeds.c:3709-3731: turn first, then the offset in the new forward / left frame */
        shz_sincos_t sc = shz_sincosf(a->yaw);
        delta[0] = m[0] * sc.cos - m[1] * sc.sin;
        delta[1] = m[0] * sc.sin + m[1] * sc.cos;
    }
    for (int k = 0; k < 3; k++) a->vel[k] = delta[k];
    if (delta[0] != 0.0f || delta[1] != 0.0f) {
        if (world && world->move) world_move(g, a, world, delta);
        else for (int k = 0; k < 3; k++) a->pos[k] += delta[k];
        remember(g, a);
    }
    a->blocked = 0;
    if (a->state != GP_ATTACK) a->state = GP_IDLE;
    g->dive[slot].age++;
    if (g->dive[slot].age >= ticks) { g->dive[slot].kind = 0; g->dive[slot].age = 0; a->vel[0] = a->vel[1] = a->vel[2] = 0.0f; }   /* the clip's last tick */
}

/* units.c:4433 melee_attack_is_fatal: the strike sets the unit's animation state to dying at once, so the key frame event of the swing (units.c:10372, a switch on
 * that state) reaches no unit_cause_melee_damage; the swing's last frame ends the state (:10345 result 2) and a unit destroyed after dying is destroyed (:10374
 * unit_destroy): the pop is the body destroyed effect (the area damage of carrier_pop) and the burst of infection forms. The carrier is alive until then and can
 * be shot dead (the ordinary death, its pop at the end of the death clip). */
static void suicide_end(gameplay_t *g, gameplay_actor_t *a, int slot, const gameplay_world_t *world) {
    a->health = a->shield = 0.0f; a->state = GP_DEAD; a->target = -2;
    detach_destroyed_needles(g, slot);   /* a carrier: destroyed at its swing's end (units.c:10421, see detach_destroyed_needles) */
    melee_end(a);
    record_death(a, NULL, 0);
    emit(g, world, GP_EVENT_ACTOR_DEAD, a->id, a->pos, a->pos);
    carrier_pop(g, a, slot, world);
    remember(g, a);
}

/* The swing, one frame a tick: root motion, the blow on the key frame, the end on the last. */
static void melee_swing(gameplay_t *g, gameplay_actor_t *a, int slot, const melee_def_t *def, const gameplay_world_t *world) {
    /* No ping test here. A hard ping that has a clip ends the swing in the tick it is classified (classify_ping: units.c:6833-6844 replaces the melee_attack state,
     * :7973-7985 unit_animation_state_interruptable allows it), one with no clip leaves it running (the state is only changed under `animation_index != NONE`), and
     * the carrier's dying-state swing is not interruptable at all (:7987-7996). ping_kind HARD at this point is the level's animation state, not a verdict. */
    a->melee_last = g->tick;
    unsigned frame = a->melee_age;
    float step = frame <= def->key_tick ? def->key_x / (float)(def->key_tick + 1u)
               : def->frames > def->key_tick + 1u ? (def->total_x - def->key_x) / (float)(def->frames - 1u - def->key_tick) : 0.0f;
    melee_target_t t;
    shz_sincos_t sc = shz_sincosf(a->yaw);
    float delta[3] = { sc.cos * step, sc.sin * step, 0.0f };
    if (melee_target(g, a, &t)) {   /* the bodies do not interpenetrate: no advance into the target */
        float nx = a->pos[0] + delta[0] - t.pos[0], ny = a->pos[1] + delta[1] - t.pos[1], min = a->radius + t.radius;
        if (shz_vec2_magnitude_sqr(shz_vec2_init(nx, ny)) < min * min) delta[0] = delta[1] = 0.0f;
    }
    if (world && world->move) world_move(g, a, world, delta);
    else for (int k = 0; k < 3; k++) a->pos[k] += delta[k];
    dce_memcpy(a->vel, delta, sizeof(a->vel));
    a->state = GP_ATTACK; a->moving = 0;
    remember(g, a);
    if (frame == def->key_tick && !def->suicide) melee_blow(g, a, slot, def, world);   /* a suicide strike has no blow: see suicide_end */
    if (++a->melee_age >= def->frames) {
        if (def->suicide) suicide_end(g, a, slot, world);
        else melee_end(a);
    }
}

/* One tick of the charge's strike test (action_charge.c:541-735); on a strike the swing begins. Returns 1 when it did. */
static int melee_try_strike(gameplay_t *g, gameplay_actor_t *a, const melee_def_t *def, const melee_target_t *t) {
    float to[3] = { t->pos[0] - a->pos[0], t->pos[1] - a->pos[1], t->pos[2] - a->pos[2] };
    float d = shz_sqrtf(length2(to));
    float toward[3] = { 0.0f, 0.0f, 0.0f };   /* actor_to_prop: unit, forward when the bodies coincide (actor_perception.c:4776) */
    if (d > 0.0f) { float inv = 1.0f / d; for (int k = 0; k < 3; k++) toward[k] = to[k] * inv; } else toward[0] = 1.0f;
    float direction[3] = { toward[0], toward[1], toward[2] };
    int strike = 0;
    if (d < GP_MELEE_POINT_BLANK) strike = 1;
    else {
        float speed = shz_sqrtf(length2(t->vel)), lead = 0.0f;
        if (speed > 0.0f) lead = (shz_divf(shz_vec3_dot(shz_vec3_init(t->vel[0], t->vel[1], t->vel[2]), shz_vec3_init(toward[0], toward[1], toward[2])), speed) + 1.0f) * 0.5f;
        float ahead[3] = { to[0] + t->vel[0] * lead * def->key_tick, to[1] + t->vel[1] * lead * def->key_tick, to[2] + t->vel[2] * lead * def->key_tick };
        float distance = 0.0f;
        if (shz_vec3_dot(shz_vec3_init(ahead[0], ahead[1], ahead[2]), shz_vec3_init(toward[0], toward[1], toward[2])) >= 0.0f) {   /* a target that runs away behind us counts as at us */
            distance = shz_sqrtf(length2(ahead));
            if (distance > 0.0f) { float inv = shz_invf(distance); for (int k = 0; k < 3; k++) direction[k] = ahead[k] * inv; }
        }
        if (def->suicide) {   /* action_charge.c:643-660 melee_suicide: closer than the fudge factor, or inside the sensing distance with the target pulling away */
            strike = distance < def->attack_range;
            if (!strike && distance < def->suicide_sense) {
                shz_vec3_t relative = shz_vec3_init(t->vel[0] - a->vel[0], t->vel[1] - a->vel[1], t->vel[2] - a->vel[2]);
                strike = shz_vec3_dot(relative, shz_vec3_init(direction[0], direction[1], direction[2])) > 0.023333333f;
            }
        } else strike = distance < (def->total_x - def->key_x) + def->attack_range;   /* danger range + melee_attack_range (:673) */
    }
    shz_vec2_t face = shz_vec2_init(direction[0], direction[1]);
    int has_face = shz_vec2_magnitude_sqr(face) > 1.0e-12f;
    shz_sincos_t sc = shz_sincosf(a->yaw);
    if (strike && !def->suicide && has_face && shz_vec2_dot(shz_vec2_normalize(face), shz_vec2_init(sc.cos, sc.sin)) < GP_MELEE_ALIGN_DOT) strike = 0;   /* alignment_incorrect: keep turning (:690, not for melee_suicide) */
    if (!strike || a->ping_kind == GP_PING_HARD) return 0;   /* unit_melee_attack_begin refuses a unit whose state is hard_ping (units.c:4385-4399); ping_kind HARD is that state: classify_ping never sets it for a hit with no clip */
    if (has_face) a->yaw = shz_atan2f(face.y, face.x);        /* unit_align_facing */
    a->melee_state = GP_MELEE_SWING; a->melee_age = 0;
    a->melee_perm = melee_next(def) && frand(g) > GP_MELEE_HEAD_WEIGHT ? 1 : 0;   /* unit_animation_set_state :10753: the permutation drawn as the swing begins */
    return 1;
}

/* Called every tick for a living, awake actor before it moves and shoots. */

/* ---- AI grenades (OpenCE ai/actions.c :2066 actor_action_test_grenade, :3258 handle_grenade_throwing, :3302 try_to_throw, :3352 consider_grenade; ai/actor_combat.c :805 find_grenade_target,
 * :855 check_collateral_damage, :999 plan_grenade_trajectory, :1521 aim_grenade, :1723 the throw order; units/units.c :4482 unit_throw_grenade_begin, :11837 release).
 * The decision numbers are the variant's own actv fields (wpn_ai_fire_t grenade_*, weapons.bin v13). Marines, captains and wounded marines throw frags at a visible target when
 * 3 enemies stand within 3.5 wu of it (collateral radius 5 wu, chance .25 .. .7 every .5 .. 1 s, then 3 .. 20 s between throws of one encounter); grunts and engineers throw
 * plasma while they seek cover, the Elites and Jackals never (stimulus never).
 * Departures: no throw clip is played (the key frame is the wind-up length: 37 ticks for a marine, 29 for a grunt: the a10 "stand rifle / pistol throw-grenade" clips), the hand is
 * a point at 0.75 of the height, the trajectory is the ballistic low arc without OpenCE's arc sweep (a throw into a wall is refused by the line of sight to the target), no "grenade
 * throwing" dialogue, the grunt's flee / evasion call sites are the defensive crouch SEEK / PANIC states. As OpenCE (actor_combat.c :1723) an actor whose count ran out still
 * throws: the throw order adds one grenade when it finds none. */
#define GP_GRENADE_COS_MIN 0.8660254f   /* ACTOR_GRENADE_THROW_MINIMUM_COSINE (actions.c:318) */
#define GP_GRENADE_WIND_DEFAULT 37u
#define GP_GRENADE_WIND_GRUNT 29u

/* projectiles.c :1878 projectile_aim, the low arc: the launch velocity (wu a tick) to go from `from` to `to` at the speed `v` under `grav` (wu / tick^2). 0 when the speed does not reach. */
static int grenade_arc(const float from[3], const float to[3], float v, float grav, float out[3]) {
    const float dx = to[0] - from[0], dy = to[1] - from[1], h = to[2] - from[2];
    const float d2 = shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy));
    if (d2 < 1e-6f || !(v > 0.0f) || !(grav > 0.0f)) return 0;
    const float d = shz_sqrtf(d2), v2 = v * v;
    const float disc = v2 * v2 - grav * (grav * d2 + 2.0f * h * v2);
    if (disc < 0.0f) return 0;
    const float tan_theta = shz_divf(v2 - shz_sqrtf(disc), grav * d);
    const float cos_theta = shz_inv_sqrtf(1.0f + tan_theta * tan_theta);
    const float horizontal = v * cos_theta, inv_d = shz_invf(d);
    out[0] = dx * inv_d * horizontal; out[1] = dy * inv_d * horizontal; out[2] = v * cos_theta * tan_theta;
    return 1;
}

/* actions.c :3352 + :2066 + actor_combat.c :805-999 for one actor: 1 when a throw starts this tick. */
static int grenade_consider(gameplay_t *g, gameplay_actor_t *a, int slot, const wpn_ai_fire_t *p, const gameplay_world_t *world) {
    float to[3];
    if (a->target == -2 || !target_position(g, a, to)) return 0;
    const unsigned def = a->grenade_type < GP_GRENADE_TYPES ? grenade_defs[a->grenade_type] : WPN_NO_PROJECTILE;
    const wpn_projectile_def_t *pd = def != WPN_NO_PROJECTILE ? pdef(def) : NULL;
    if (!pd) return 0;
    const int enemy_team = hostile(g, a->faction, GP_PLAYER_FACTION) ? 1 : 0;
    const uint32_t now = g->tick + 1u;
    if (!g->gren[slot].trying) {   /* :3352 the rate gate, then the chance, then the test */
        if (g->gren[slot].check && now < g->gren[slot].check + (uint32_t)(p->grenade_check_time * 30.0f)) return 0;
        g->gren[slot].check = now;
        const float chance = p->grenade_chance * wpn_difficulty_team(WPN_DIFF_GRENADE_CHANCE, g->difficulty, enemy_team);
        if (aif_unit(&g->rng) >= chance) return 0;
    }
    /* actions.c :2066 test_grenade: the encounter's own timeout */
    uint32_t *last = &g->grenade_throw_tick[a->encounter < GP_ENCOUNTER_SEEN ? a->encounter : GP_ENCOUNTER_SEEN];
    const float delay = wpn_difficulty_team(WPN_DIFF_GRENADE_TIMER, g->difficulty, enemy_team) * p->encounter_grenade_timeout * ((a->ai_flags & GP_AI_PLAYFIGHT) ? 2.0f : 1.0f);
    if (*last && *last + (uint32_t)(delay * 30.0f) > now) { g->gren[slot].trying = 0; return 0; }
    /* :805 find_grenade_target: a seen enemy in the throw range, aimed at its body + 0.2 */
    to[2] = (a->target == -1 ? g->player_pos[2] : g->actors[a->target].pos[2]) + 0.2f;
    const float from[3] = { a->pos[0], a->pos[1], a->pos[2] + actor_height_now(a) * 0.75f };
    const float range2 = distance2(a->pos, to);
    if (range2 <= p->grenade_range_lo * p->grenade_range_lo || range2 >= p->grenade_range_hi * p->grenade_range_hi) { g->gren[slot].trying = 1; return 0; }
    if (!sight_clear(world, slot, a->target, from, to)) { g->gren[slot].trying = 1; return 0; }
    /* :855 check_collateral_damage: threats around the target, no ally or squad mate in the blast */
    int threats = 0, spoiled = 0;
    const float er2 = p->grenade_enemy_radius * p->grenade_enemy_radius, cr2 = p->grenade_collateral_radius * p->grenade_collateral_radius;
    if (!g->player.dead) {
        const float d2 = distance2(g->player_pos, to);
        if (hostile(g, a->faction, GP_PLAYER_FACTION)) { if (d2 <= er2) threats += 10; }
        else if (d2 <= cr2) spoiled = 1;
    }
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        const gameplay_actor_t *o = &g->actors[i];
        if (i == slot || !o->occupied || o->state == GP_DEAD) continue;
        const float d2 = distance2(o->pos, to);
        if (hostile(g, a->faction, o->faction)) { if (d2 <= er2) threats += 1; }
        else if (d2 <= cr2) spoiled = 1;
    }
    if (spoiled || threats < (int)p->grenade_min_enemies) { g->gren[slot].trying = 1; return 0; }
    /* :999 plan_grenade_trajectory */
    float aim[3];
    if (!grenade_arc(from, to, p->grenade_velocity, pd->grav_per_tick2 * gravity_scale, aim)) { g->gren[slot].trying = 1; return 0; }
    /* :3302 try_to_throw: facing within 30 degrees of the throw, no hurt body, not busy */
    shz_sincos_t sc = shz_sincosf(a->yaw);
    const float flat = shz_inv_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(aim[0], aim[1])) + 1e-12f);
    if ((sc.cos * aim[0] + sc.sin * aim[1]) * flat < GP_GRENADE_COS_MIN) a->yaw = shz_atan2f(aim[1], aim[0]);   /* the port's actors turn at once (no alignment gate, ai_fire.h) */
    if (a->current_body_damage > 0.0f || a->melee_state == GP_MELEE_SWING) { g->gren[slot].trying = 1; return 0; }
    g->gren[slot].trying = 0;
    *last = now;
    dce_memcpy(g->gren[slot].aim, aim, sizeof(g->gren[slot].aim));
    g->gren[slot].wind = (uint8_t)(a->kind == GP_GRUNT ? GP_GRENADE_WIND_GRUNT : GP_GRENADE_WIND_DEFAULT); g->gren[slot].hand_set = 0;
    ai_fire_reset(&a->fire); a->vis = 0;
    return 1;
}

/* damage.c :1040-1110 biped_accelerate: a blast or a blow pushes the actor; the velocity wears off by the run acceleration (matg 0.32 / 30 a tick a tick, bipeds.c :3820). */
static void actor_knock(gameplay_t *g, gameplay_actor_t *a, int slot, const gameplay_world_t *world) {
#if DCE_MULTIPLAYER
    if (mp_match && (a->ai_flags & GP_AI_REMOTE_HUMAN)) return; /* consumed once by mp_level_remote_move */
#endif
    float *v = g->knock_actor[slot];
    const float speed2 = shz_vec2_magnitude_sqr(shz_vec2_init(v[0], v[1]));
    if (speed2 < 1e-8f) { v[0] = v[1] = v[2] = 0.0f; return; }
    float delta[3] = { v[0], v[1], 0.0f };
    if (world && world->move) world_move(g, a, world, delta);
    else { a->pos[0] += delta[0]; a->pos[1] += delta[1]; }
    const float speed = shz_sqrtf(speed2), keep = speed - 0.32f / 30.0f;
    if (keep <= 0.0f) { v[0] = v[1] = 0.0f; return; }
    v[0] *= shz_divf(keep, speed); v[1] *= shz_divf(keep, speed);
}

/* #385 (Lead GO 2026-11-15; OpenCE units.c unit_throw_grenade_move_to_hand): an actor's grenade is in its hand from the start of the wind-up until the release, which makes the projectile.
 * 1 and its type while g->gren[slot].wind runs (grenade_update counts it down and releases at 0), 0 otherwise: dead, empty slot, or a type with no equipment. */
int gameplay_actor_grenade_in_hand(const gameplay_t *g, int slot, int *type) {
    if (slot < 0 || slot >= GP_MAX_ACTORS) return 0;
    const gameplay_actor_t *a = &g->actors[slot];
    if (!g->gren[slot].wind || !a->occupied || a->state == GP_DEAD || a->grenade_type >= GP_GRENADE_TYPES) return 0;
    if (type) *type = a->grenade_type;
    return 1;
}

#define GP_THROW_TICKS_MAX 255u   /* the wind-up counter is one byte */
void gameplay_set_actor_throw_ticks(gameplay_t *g, int slot, unsigned ticks) {
    if (slot < 0 || slot >= GP_MAX_ACTORS || !g->gren[slot].wind || !ticks)
        return;
    g->gren[slot].wind = (uint8_t)(ticks < GP_THROW_TICKS_MAX ? ticks : GP_THROW_TICKS_MAX);
}

unsigned gameplay_actor_throw_left(const gameplay_t *g, int slot) {
    if (slot < 0 || slot >= GP_MAX_ACTORS)
        return 0u;
    return g->gren[slot].wind;
}

/* #385 v2: the left hand point of this frame pose (the level sets it at the draw). OpenCE units.c:11884-11900: the grenade object held at the hand is detached and its origin aims the throw. */
void gameplay_set_actor_grenade_hand(gameplay_t *g, int slot, const float p[3]) {
    if (slot < 0 || slot >= GP_MAX_ACTORS) return;
    dce_memcpy(g->gren[slot].hand, p, sizeof(g->gren[slot].hand));
    g->gren[slot].hand_set = 1;
}
/* The release origin: the hand point when set this throw, else the old point at 0.75 of the height (a body that was not drawn). */
static void grenade_origin(const gameplay_t *g, const gameplay_actor_t *a, int slot, float out[3]) {
    if (g->gren[slot].hand_set) { dce_memcpy(out, g->gren[slot].hand, sizeof(g->gren[slot].hand)); return; }
    out[0] = a->pos[0]; out[1] = a->pos[1]; out[2] = a->pos[2] + actor_height_now(a) * 0.75f;
}

/* One actor's grenade state per tick. 1: the actor is throwing (wound up or releasing) and does nothing else this tick. */
static int grenade_update(gameplay_t *g, gameplay_actor_t *a, int slot, const gameplay_world_t *world) {
    const wpn_ai_fire_t *dp = a->vlink == GP_VLINK_LINKED && tables_on() ? wpn_ai_fire_at(a->variant) : NULL;
    if (dp && dp->grenade_stimulus > 1.5f) danger_step(g, a, slot); else g->gren[slot].danger = 0;   /* F-GRUNT-GRENADE: only the variants that decide by danger */
    if (g->gren[slot].wind) {
        ai_fire_reset(&a->fire); a->vis = 0;
        if (--g->gren[slot].wind) return 1;
        /* units.c :11837 release: re-aim from the hand at the (moved) target; keep the old vector when the new one does not reach */
        const unsigned def = a->grenade_type < GP_GRENADE_TYPES ? grenade_defs[a->grenade_type] : WPN_NO_PROJECTILE;
        const wpn_projectile_def_t *pd = def != WPN_NO_PROJECTILE ? pdef(def) : NULL;
        if (!pd) return 0;
        float origin[3], to[3], aim[3]; grenade_origin(g, a, slot, origin);   /* #385 v2: from the hand (OpenCE :11884-11900) */
        const wpn_ai_fire_t *p = fire_profile(a);
        float v[3] = { g->gren[slot].aim[0], g->gren[slot].aim[1], g->gren[slot].aim[2] };
        if (target_position(g, a, to) && grenade_arc(origin, to, p->grenade_velocity, pd->grav_per_tick2 * gravity_scale, aim)) dce_memcpy(v, aim, sizeof(v));
        const float vl = shz_vec3_magnitude(shz_vec3_init(v[0], v[1], v[2]));
        if (vl < 1e-6f) return 0;
        const float dir[3] = { shz_divf(v[0], vl), shz_divf(v[1], vl), shz_divf(v[2], vl) };
        const int made = gameplay_fire_projectile(g, def, origin, dir, slot, a->target >= 0 ? a->target : a->target == -1 ? -1 : GP_TARGET_NONE);
        if (made >= 0) {
            for (int k = 0; k < 3; k++) g->projectiles[made].vel[k] = v[k];
            if (a->grenades) a->grenades--;
        }
        g->gren[slot].check = g->tick + 1u;
        g->gren[slot].hand_set = 0;
        return 0;
    }
    if (g->grenades_enabled_off || a->grenade_type >= GP_GRENADE_TYPES || (a->ai_flags & (GP_AI_SEATED | GP_AI_BRAINDEAD)) || a->state == GP_DEAD) { g->gren[slot].trying = 0; return 0; }
    if (!(a->last_seen > 0.0f) || (a->dcrouch & GP_DCROUCH_COWER)) { g->gren[slot].trying = 0; return 0; }
    const wpn_ai_fire_t *p = a->vlink == GP_VLINK_LINKED && tables_on() ? wpn_ai_fire_at(a->variant) : NULL;
    if (!p || p->grenade_stimulus < 0.5f || p->grenade_velocity <= 0.0f) return 0;   /* stimulus never */
    const unsigned flee = a->dcrouch & (GP_DCROUCH_SEEK | GP_DCROUCH_PANIC);
    if (p->grenade_stimulus < 1.5f && flee == (GP_DCROUCH_SEEK | GP_DCROUCH_PANIC)) { g->gren[slot].trying = 0; return 0; }   /* a panicked flee: the visible-target actors do not throw */
    if (p->grenade_stimulus > 1.5f) {
        /* seek cover: actor_type_grunt.c:62-113 and actions.c:3258-3300, :4321-4332. Never in a panicked flee (panic_type > 0: handle_grenade_throwing is skipped, the flee returns
         * before consider_grenade); in a flee without a panic (cover seeking) or when perceived_danger is over the actr's attacking evasion threshold (handle_evasion, a fighting
         * actor), and once it tries it goes on trying (grenade_trying_to_throw). A throw resets the danger (:4330). Without a defense row (an Engineer) or from a bin before the
         * threshold byte: 1.3 (HYPOTHESIS, the grunt major's). */
        if (flee & GP_DCROUCH_PANIC) { g->gren[slot].trying = 0; return 0; }
        const wpn_defense_t *dd = wpn_defense_of(p);
        const unsigned limit = dd && dd->evasion_attacking_pc ? dd->evasion_attacking_pc : 130u;
        if (!flee && !g->gren[slot].trying && g->gren[slot].danger <= limit) return 0;
        const int thrown = grenade_consider(g, a, slot, p, world);
        if (thrown) {
            static unsigned rows;
            if (rows < 16) { rows++; printf("AIGREN: slot %d variant %u danger %u limit %u flee %u grenades %u\n", slot, (unsigned)a->variant, (unsigned)g->gren[slot].danger, limit, (unsigned)flee, (unsigned)a->grenades); }
            g->gren[slot].danger = 0;
        }
        return thrown;
    }
    return grenade_consider(g, a, slot, p, world);
}

/* #385 v2 (OpenCE units.c:5992-6001 and :6835: a unit that leaves the throw state releases the grenade from its hand at once, unit_throw_grenade_release premature): a unit killed in its
 * wind-up lets go of the grenade at its hand, along the planned aim, so no grenade hangs in a dead hand. The count goes as a throw count does. */
static void grenade_premature(gameplay_t *g, gameplay_actor_t *a, int slot) {
    const uint8_t wind = g->gren[slot].wind;
    if (!wind || a->grenade_type >= GP_GRENADE_TYPES) { g->gren[slot].wind = 0; g->gren[slot].hand_set = 0; return; }
    const unsigned def = grenade_defs[a->grenade_type];
    const wpn_projectile_def_t *pd = def != WPN_NO_PROJECTILE ? pdef(def) : NULL;
    const float *v = g->gren[slot].aim;
    const float vl = shz_vec3_magnitude(shz_vec3_init(v[0], v[1], v[2]));
    float origin[3];
    grenade_origin(g, a, slot, origin);
    g->gren[slot].wind = 0; g->gren[slot].hand_set = 0;
    if (!pd || !(vl > 1e-6f)) return;
    const float dir[3] = { shz_divf(v[0], vl), shz_divf(v[1], vl), shz_divf(v[2], vl) };
    const int made = gameplay_fire_projectile(g, def, origin, dir, slot, GP_TARGET_NONE);
    if (made >= 0) {
        for (int k = 0; k < 3; k++) g->projectiles[made].vel[k] = v[k];
        if (a->grenades) a->grenades--;
    }
}

static void melee_update(gameplay_t *g, gameplay_actor_t *a, int slot, const gameplay_world_t *world) {
    if (a->melee_state == GP_MELEE_NONE && a->kind != GP_ELITE && a->kind != GP_HUNTER && !melee_kind(a->kind)) return;   /* nobody else has a melee jpt! */
    const melee_def_t *def = melee_def_of(a);
    if (a->melee_state == GP_MELEE_SWING) { if (def) melee_swing(g, a, slot, melee_picked(def, a->melee_perm), world); else melee_end(a); return; }
    int busy = (a->ai_flags & (GP_AI_SEATED | GP_AI_BRAINDEAD | GP_AI_OBEY)) || (a->weapon == GP_NO_WEAPON && !melee_kind(a->kind)) || a->vlink != GP_VLINK_LINKED;
    melee_target_t t;
    if (a->melee_state == GP_MELEE_CHARGE) {
        if (!def || busy || a->last_seen <= 0.0f || !melee_target(g, a, &t)) { melee_end(a); return; }   /* the target is gone: the charge fails */
        if (is_berserk(a)) {   /* H2: action_charge.c:373-378 a berserk charge aborts beyond the berserk melee abort range (the weaponless one: not modelled) */
            const wpn_ai_fire_t *bp = wpn_ai_fire_at(a->variant);
            if (bp && bp->berserk_melee_abort_range > 0.0f && distance2(a->pos, t.pos) > bp->berserk_melee_abort_range * bp->berserk_melee_abort_range) { melee_end(a); return; }
        }
        a->melee_last = g->tick;                                                                          /* :507 last_melee_attack_time, every tick */
        if (a->melee_age < 0xFFFFu) a->melee_age++;
        if (melee_try_strike(g, a, def, &t)) {
            float facing[3] = { shz_cosf(a->yaw), shz_sinf(a->yaw), (float)a->melee_perm };   /* target[2]: the drawn permutation (gameplay.h) */
            emit(g, world, GP_EVENT_ACTOR_MELEE, a->id, a->pos, facing);
            return;
        }
        if (def->charge_ticks && a->melee_age >= def->charge_ticks) melee_end(a);                        /* :744 melee_attack_charge_timer */
        return;
    }
    if (!def || busy || a->last_seen <= 0.0f || a->target == -2 || a->fire.state == AIF_BURSTING || (a->ai_flags & GP_AI_NO_MELEE)) return;
    const wpn_ai_fire_t *p = wpn_ai_fire_at(a->variant);
    float reach = (a->weapon == GP_NO_WEAPON || is_berserk(a)) ? p ? p->berserk_melee_range : 0.0f : p ? p->melee_range : 0.0f;   /* :2283-2304 use_berserk_range when berserk or weaponless */
    if (!p || !(reach > 0.0f)) return;
    if (a->melee_check && a->melee_check + 10u >= g->tick) return;          /* actions.c:2307: last_melee_check_time + 10 < now */
    if (!melee_target(g, a, &t) || shz_sqrtf(distance2(a->pos, t.pos)) > reach) return;   /* :2316 */
    float delay = wpn_difficulty(WPN_DIFF_MELEE_DELAY_SCALE, g->difficulty) * (is_berserk(a) ? 0.0f : p->melee_attack_delay) + wpn_difficulty(WPN_DIFF_MELEE_DELAY_BASE, g->difficulty);   /* :2297-2302, H2: no delay when berserk */
    if (a->melee_last && delay * 30.0f + (float)a->melee_last >= (float)g->tick) return;               /* :2327 */
    a->melee_check = g->tick;
    a->melee_state = GP_MELEE_CHARGE; a->melee_age = 0;                                               /* action_charge_setup, goal melee */
}

/* kind 0 none, 1 world, 2 body; part: GP_PART_* of a body hit (the height band, GP_PART_UNKNOWN for the player); sphere: body_hit's */
typedef struct { float dist, point[3], normal[3]; int kind, body; unsigned material; uint8_t part, sphere; unsigned surface; } hit_t;
enum { HIT_NONE, HIT_WORLD, HIT_BODY, HIT_VEHICLE, HIT_MEDIA };   /* HIT_MEDIA: a water plane (collisions.c:619 _collision_result_media), material water */   /* HIT_VEHICLE (CE fidelity F): `body` is the vehicle id of gameplay_vehicle_ops_t */
/* The material row an IMPACT EFFECT uses (53 VF2b): a world hit's response row (behaviour) is still the stone row (GP_MAT_STONE), but the sound of the struck BSP surface comes from
 * the world's material trace (gameplay_world_t.trace_m) when it has one; every other hit's effect row is its response row. */
static unsigned hit_surface(const hit_t *h) { return h->kind == HIT_WORLD ? h->surface : h->material; }

/* The vehicle the shooter sits in (the player is -1), -1 none: OpenCE items/projectiles.c:544 ignore_object_index = object_get_ultimate_parent(owner). */
static int shooter_vehicle(const gameplay_world_t *world, int owner) {
    if (!vehicle_ops || !vehicle_ops->seat_of || !world || !(owner == -1 || (owner >= 0 && owner < GP_MAX_ACTORS))) return -1;
    return vehicle_ops->seat_of(world->user, owner);
}

/* The nearest thing on the segment from -> to: the world (one swept trace) and the bodies (the player is -1), skipping the owner and
 * the body to ignore. skip_vehicle (-1 none): the shooter's vehicle, which is not struck, nor are the units seated in it: physics/collisions.c
 * object_test_vector :1686-1768 tests an object's children only inside the test of the object itself, so the ignored ultimate parent takes its riders with it. */
__attribute__((noinline)) static void find_hit(gameplay_t *g, int owner, int ignore, int skip_vehicle, const float from[3], const float to[3], float radius,
                     const gameplay_world_t *world, int world_trace, int media, hit_t *hit) {
    float seg[3] = { to[0] - from[0], to[1] - from[1], to[2] - from[2] };
    float len2 = length2(seg);
    dce_memset(hit, 0, sizeof(*hit));
    if (len2 < 1.0e-12f) return;
    float inv = shz_inv_sqrtf(len2), len = len2 * inv;
    float dir[3] = { seg[0] * inv, seg[1] * inv, seg[2] * inv };
    hit->dist = len;
    if (world_trace) {
        PERF_ADD(trace_proj);
        float n[3] = { -dir[0], -dir[1], -dir[2] }, fraction;
        if (world && world->trace_n) {
            fraction = world->trace_n(world->user, from, to, radius, n);
            if (!finite_float(fraction) || fraction < 0.0f) fraction = 0.0f;
            if (fraction > 1.0f) fraction = 1.0f;
        } else fraction = trace(world, from, to, radius);
        if (fraction < 1.0f) {
            hit->kind = HIT_WORLD; hit->dist = len * fraction; hit->material = GP_MAT_STONE; hit->surface = GP_MAT_STONE;
            if (world && world->trace_m) {   /* the surface's own material, for the impact sound only (one more trace, on a hit) */
                unsigned m = WPN_MATERIALS; int device = -1;
                world->trace_m(world->user, from, to, radius, &m, &device);
                if (m < WPN_MATERIALS) hit->surface = m;
            }
            float nl = length2(n);
            if (nl > 1.0e-8f) { float ni = shz_inv_sqrtf(nl); for (int k = 0; k < 3; k++) hit->normal[k] = n[k] * ni; }
            else for (int k = 0; k < 3; k++) hit->normal[k] = -dir[k];
        }
    }
    if (media && media_fn) {   /* collisions.c:583: after the structure, a nearer media hit wins; the bodies below test against what is left */
        float end[3] = { from[0] + dir[0] * hit->dist, from[1] + dir[1] * hit->dist, from[2] + dir[2] * hit->dist }, fraction, mn[3];
        if (media_fn(world ? world->user : NULL, from, end, &fraction, mn) && finite_float(fraction) && fraction >= 0.0f && fraction < 1.0f) {
            float nl = length2(mn);
            if (nl > 1.0e-8f) {
                float ni = shz_inv_sqrtf(nl);
                hit->kind = HIT_MEDIA; hit->dist *= fraction; hit->material = WPN_MAT_WATER;
                for (int k = 0; k < 3; k++) hit->normal[k] = mn[k] * ni;
            }
        }
    }
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        const gameplay_actor_t *a = &g->actors[i];
        if (!a->occupied || a->state == GP_DEAD || i == owner || i == ignore || (owner == -1 && g->actor_veiled[i])) continue;   /* the player's projectile passes a hidden enemy (ENEMY HIDE) */
        if (skip_vehicle >= 0 && (a->ai_flags & GP_AI_SEATED) && vehicle_ops && vehicle_ops->seat_of && world && vehicle_ops->seat_of(world->user, i) == skip_vehicle) continue;   /* a rider of the shooter's vehicle */
        int sphere = 0;
        volume_t v = body_volume(a);
        float d = body_hit(from, dir, v.feet, v.height, v.radius + radius, hit->dist, &sphere);
        if (d < hit->dist) { hit->dist = d; hit->kind = HIT_BODY; hit->body = i; hit->material = actor_material(a); hit->sphere = (uint8_t)sphere; }
    }
    if (owner != -1 && ignore != -1 && !g->player.dead) {
        float d = body_hit(from, dir, g->player_pos, player_eye_height(g) + GP_PLAYER_RADIUS, GP_PLAYER_RADIUS + radius, hit->dist, NULL);
        if (d < hit->dist) {
            hit->dist = d; hit->kind = HIT_BODY; hit->body = -1;
            hit->material = g->player.shield > 0.0f ? MAT_CYBORG_SHIELD : MAT_CYBORG_ARMOR;
        }
    }
    if (vehicle_ops && vehicle_ops->ray && world) {   /* CE fidelity F: the hulls (vehicle.c vehicle_hull_ray); the shooter's own vehicle is not tested */
        /* the player's (owner -1) too: OpenCE items/projectiles.c:544, a projectile ignores the ultimate parent of its owner (a gunner's or passenger's vehicle).
         * Without it a shot from inside a hull sphere hit its own vehicle at 0 wu (the player Banshee's bolt markers sit 0.04 wu inside its sphere 10) */
        float d = hit->dist, n[3];
        const int vid = vehicle_ops->ray(world->user, from, dir, hit->dist, radius, skip_vehicle, &d, n);
        if (vid >= 0 && d < hit->dist) {
            gameplay_vehicle_info_t vi;
            hit->dist = d; hit->kind = HIT_VEHICLE; hit->body = vid;
            hit->material = vehicle_ops->info && vehicle_ops->info(world->user, vid, &vi) && vi.material < WPN_MATERIALS ? vi.material : GP_MAT_STONE;
            dce_memcpy(hit->normal, n, sizeof(hit->normal));
        }
    }
    for (int k = 0; k < 3; k++) hit->point[k] = from[k] + dir[k] * hit->dist;
    if (hit->kind == HIT_BODY) {   /* the normal of a body: away from its centre line */
        const float *feet = hit->body < 0 ? g->player_pos : g->actors[hit->body].pos;
        float h = hit->body < 0 ? player_eye_height(g) : gameplay_actor_pill_height(&g->actors[hit->body]);
        float away[3] = { hit->point[0] - feet[0], hit->point[1] - feet[1], hit->point[2] - (feet[2] + h * 0.5f) };
        float l2 = length2(away);
        if (l2 > 1.0e-8f) { float ni = shz_inv_sqrtf(l2); for (int k = 0; k < 3; k++) hit->normal[k] = away[k] * ni; }
        else for (int k = 0; k < 3; k++) hit->normal[k] = -dir[k];
        hit->part = hit->body < 0 ? GP_PART_UNKNOWN : body_part(hit->point[2], feet, h);
    }
}

void gameplay_player_aim_point(gameplay_t *g, const float start[3], const float end[3], const gameplay_world_t *world, float out[3]) {
    dce_memcpy(out, end, 3 * sizeof(float));
    if (!valid_pos(start) || !valid_pos(end)) return;
    gameplay_world_t w;
    if (world) { w = *world; w.trace_m = NULL; }   /* the struck surface's material is an impact's, not the aim's: no second trace */
    hit_t hit;
    /* the player's shot: the player, his vehicle and its riders are skipped (counted in TRACE proj) */
    const cp_ctx_t cp_before = cp_ctx;
    CP_SET(CW_SHOT, CP_ENT_PLAYER);
    find_hit(g, -1, GP_TARGET_NONE, shooter_vehicle(world ? &w : NULL, -1), start, end, 0.0f, world ? &w : NULL, 1, 1, &hit);
    cp_ctx = cp_before;
    if (hit.dist > 0.0f || hit.kind != HIT_NONE) dce_memcpy(out, hit.point, sizeof(hit.point));
}

static int body_faction(const gameplay_t *g, int body) { return body < 0 ? GP_PLAYER_FACTION : g->actors[body].faction; }

/* player_effects.c:1301-1319: the damage arrows point at object_get_origin(damage->owner_object_index), the attacker, not at the
 * projectile or the epicenter. owner: the player (-1) or an actor slot; `fallback` when the owner is gone or invalid. */
static const float *owner_origin(const gameplay_t *g, int owner, const float *fallback) {
    if (owner < 0) return g->player_pos;
    if (owner < GP_MAX_ACTORS && g->actors[owner].occupied) return g->actors[owner].pos;
    return fallback;
}

/* ---- hitscan: a fast projectile shot as a ray ---- */
/* The sound of a hitscan hit: the response row's default effect sound (projectiles.c :1731-1745 projectile_effect_new, the sound half) at the hit point, GP_EVENT_SOUND. A hitscan
 * projectile has a response too (the fast bullets are projectiles in OpenCE); the potential response is not rolled here (the shot is a ray). The level limits how many play. */
static void hitscan_sound(gameplay_t *g, const gameplay_world_t *world, const wpn_projectile_def_t *d, const hit_t *hit) {
    if (d->render_class == WPN_RENDER_GRENADE) return;
    const wpn_response_t *rs = response_for(d, hit_surface(hit));
    if (rs->default_sound != WPN_NONE) emit(g, world, GP_EVENT_SOUND, rs->default_sound, hit->point, hit->point);
}

/* GP_EVENT_BODY_IMPACT: projectiles.c:1581-1616 projectile_effect_new of the struck body material's response effect (default or potential), attached to the body; the
 * level draws its particles and decal. Every projectile makes it (grenades too: projectiles.c:1751-1783 has no grenade exception). The normal rides in id bits 20-31,
 * octahedral 6+6 (no SH4ZAM equivalent).
 * Material: the port's find_hit material, the shield-aware actor material (actor_material: a Jackal or Elite with shield > 0 BEFORE the hit takes its shield material;
 * the player: MAT_CYBORG_SHIELD when shield > 0 before the hit). OpenCE damage.c:1868-1884 instead picks the shield material when the shield damage is more than the
 * body damage, so a shot that is mostly body damage on a shielded unit uses the flesh/armour material here. The port does not compute that split at this point. */
static void emit_body_impact(gameplay_t *g, const gameplay_world_t *world, unsigned def, const hit_t *hit, const float dir[3], int potential) {
    const wpn_projectile_def_t *d = pdef(def);
    const unsigned material = hit_surface(hit);
    if (!d || def >= 8192u || material >= WPN_MATERIALS) return;
    const float s = shz_fabsf(hit->normal[0]) + shz_fabsf(hit->normal[1]) + shz_fabsf(hit->normal[2]);
    float u = s > 0.0f ? shz_divf(hit->normal[0], s) : 0.0f, v = s > 0.0f ? shz_divf(hit->normal[1], s) : 0.0f;
    if (hit->normal[2] < 0.0f) { const float ou = u; u = shz_copysignf(1.0f - shz_fabsf(v), u); v = shz_copysignf(1.0f - shz_fabsf(ou), v); }
    const uint32_t qu = (uint32_t)((u * 0.5f + 0.5f) * 63.0f + 0.5f), qv = (uint32_t)((v * 0.5f + 0.5f) * 63.0f + 0.5f);
    emit(g, world, GP_EVENT_BODY_IMPACT, def | (potential ? 1u << 13 : 0u) | material << 14 | qu << 20 | qv << 26, hit->point, dir);
}

void gameplay_impact_normal(uint32_t id, float normal[3]) {
    float u = (float)(id >> 20 & 63u) * (2.0f / 63.0f) - 1.0f, v = (float)(id >> 26) * (2.0f / 63.0f) - 1.0f, z = 1.0f - shz_fabsf(u) - shz_fabsf(v);
    if (z < 0.0f) { const float ou = u; u = shz_copysignf(1.0f - shz_fabsf(v), u); v = shz_copysignf(1.0f - shz_fabsf(ou), v); }
    const shz_vec3_t n = shz_vec3_normalize_safe(shz_vec3_init(u, v, z));
    normal[0] = n.x; normal[1] = n.y; normal[2] = n.z;
}

#if DCE_MULTIPLAYER
extern int gameplay_native_hitscan_hit(const gameplay_t *, const gameplay_native_hit_t *,
                                        const gameplay_world_t *) __attribute__((weak));
/* No retained pointer/state: the native adapter owns authority and live binding.
 * Keep this observation outside cause_damage so a native hit cannot roll local
 * harm, claim kill credit or wake an AI before the host's actual aftermath. */
static int native_hitscan_hit(const gameplay_t *g, unsigned def, int owner,
        const hit_t *hit, const float muzzle[3], const float dir[3], float distance,
        float scale, const gameplay_world_t *world) {
    if (!mp_match || !gameplay_native_hitscan_hit) return GP_HIT_NOT_NATIVE;
    const gameplay_native_hit_t report = {
        .muzzle = muzzle, .direction = dir, .point = hit->point, .normal = hit->normal,
        .owner_actor_id = owner >= 0 && owner < GP_MAX_ACTORS ? g->actors[owner].id : GP_INVALID_ID,
        .target_actor_id = hit->kind == HIT_BODY && hit->body >= 0 ? g->actors[hit->body].id : GP_INVALID_ID,
        .projectile_index = def, .projectile_tag = pdef(def)->tag,
        .owner = owner, .target = hit->body, .distance = distance, .scale = scale,
        .node = -1, .region = -1, .material = -1, .surface_type = (uint16_t)hit_surface(hit),
        .target_kind = hit->kind == HIT_VEHICLE ? GP_NATIVE_HIT_VEHICLE : GP_NATIVE_HIT_BODY,
        .body_part = hit->kind == HIT_BODY ? hit->part : GP_PART_UNKNOWN
    };
    return gameplay_native_hitscan_hit(g, &report, world);
}
#endif

int gameplay_hitscan_def(gameplay_t *g, unsigned def, const float origin[3], const float direction[3], int owner,
                         const gameplay_world_t *world, gameplay_shot_t *shot) {
    const wpn_projectile_def_t *d = pdef(def);
    gameplay_shot_t local;
    if (!shot) shot = &local;
    dce_memset(shot, 0, sizeof(*shot));
    shot->material = 255u;
    if (!d || !valid_pos(origin) || !valid_pos(direction)) return -1;
    float d2 = length2(direction);
    if (d2 < 1.0e-8f || !finite_float(d2)) return -1;
    float inv = shz_inv_sqrtf(d2);
    float dir[3] = { direction[0] * inv, direction[1] * inv, direction[2] * inv };
    float range = d->max_range > 0.0f ? d->max_range : WPN_NO_RANGE;
    if (owner >= GP_MAX_ACTORS) return -1;
    if (owner == -1) g->player_shot_tick = g->tick;   /* F-GRUNT-GRENADE: the player is shooting (the danger emotion) */
    unsigned faction = owner < 0 ? GP_PLAYER_FACTION : g->actors[owner].faction;
    float from[3] = { origin[0], origin[1], origin[2] };
    float travelled = 0.0f;
    int first = -1, got = 0, ignore = owner;
    const int skip_vehicle = shooter_vehicle(world, owner);   /* once per round, at its creation (projectiles.c:543-544) */
    for (int pass = 0; pass < 3; pass++) {   /* at most three bodies per shot */
        float to[3] = { from[0] + dir[0] * (range - travelled), from[1] + dir[1] * (range - travelled), from[2] + dir[2] * (range - travelled) };
        hit_t hit;
        const cp_ctx_t cp_before = cp_ctx;
        CP_SET(CW_SHOT, owner < 0 ? CP_ENT_PLAYER : owner);
        find_hit(g, owner, ignore, skip_vehicle, from, to, 0.0f, world, 1, 0, &hit);
        cp_ctx = cp_before;
        if (hit.kind == HIT_NONE) break;
        float at = travelled + hit.dist;
        if (hit.kind == HIT_WORLD) {
            dce_memcpy(shot->point, hit.point, sizeof(shot->point)); dce_memcpy(shot->normal, hit.normal, sizeof(shot->normal));
            shot->hit_world = 1;
            shot->material = hit_surface(&hit);   /* F-DECAL-SIZES: the bullet hole takes this material's response decal */
            hitscan_sound(g, world, d, &hit);
            break;
        }
        if (hit.kind == HIT_VEHICLE) {   /* CE fidelity F: a hull stops the shot (metal: no overpenetration), its impact damage goes to the vehicle */
            gameplay_vehicle_info_t vi;
            const int friendly = vehicle_ops->info(world->user, hit.body, &vi) && vi.faction != GP_NEUTRAL && !hostile(g, faction, vi.faction) && !friendly_damage_on(g);
            if (!friendly && d->impact_hi > 0.0f) {
                float scale = 1.0f;
                if (d->v0 != d->vf && d->dmg_dist_hi > d->dmg_dist_lo) scale = 1.0f - shz_clampf((at - d->dmg_dist_lo) / (d->dmg_dist_hi - d->dmg_dist_lo), 0.0f, 1.0f);
#if DCE_MULTIPLAYER
                if (native_hitscan_hit(g, def, owner, &hit, origin, dir, at, scale, world) == GP_HIT_NOT_NATIVE) {
#endif
                gameplay_hit_t ctx;
                fill_hit(&ctx, GP_HIT_BULLET, dir, hit.point, GP_PART_UNKNOWN, owner);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
                dmg_t dm = { .scale = 1.0f, .amount = damage_amount(g, d->impact_min, d->impact_lo, d->impact_hi, scale), .attacker = owner,
#else /* POC-ONLY BASELINE */
                dmg_t dm = { .amount = damage_amount(g, d->impact_min, d->impact_lo, d->impact_hi, scale), .attacker = owner,
#endif /* POC-ONLY END */
                             .attacker_faction = (uint8_t)faction, .slot = WPN_DAMAGE_IMPACT, .weapon = 1, .proj = d, .point_z = hit.point[2], .dir = dir };
                vehicle_cause_damage(g, hit.body, &dm, &ctx, world);
#if DCE_MULTIPLAYER
                }
#endif
            }
            dce_memcpy(shot->point, hit.point, sizeof(shot->point)); dce_memcpy(shot->normal, hit.normal, sizeof(shot->normal));
            shot->hit_world = 1;   /* the impact effect at the hull */
            hitscan_sound(g, world, d, &hit);
            break;
        }
        /* a body: projectile_collision :1545 impact damage, scaled for distance (damage range, projectiles.c:1113) */
        float scale = 1.0f;
        if (d->v0 != d->vf && d->dmg_dist_hi > d->dmg_dist_lo) scale = 1.0f - shz_clampf((at - d->dmg_dist_lo) / (d->dmg_dist_hi - d->dmg_dist_lo), 0.0f, 1.0f);
        int friendly = !hostile(g, faction, body_faction(g, hit.body)) && !friendly_damage_on(g);
        if (!friendly && d->impact_hi > 0.0f) {
#if DCE_MULTIPLAYER
            if (native_hitscan_hit(g, def, owner, &hit, origin, dir, at, scale, world) == GP_HIT_NOT_NATIVE) {
#endif
            gameplay_hit_t ctx;
            fill_hit(&ctx, GP_HIT_BULLET, dir, hit.point, hit.part, owner);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
            dmg_t dm = { .scale = 1.0f, .amount = damage_amount(g, d->impact_min, d->impact_lo, d->impact_hi, scale), .attacker = owner,
#else /* POC-ONLY BASELINE */
            dmg_t dm = { .amount = damage_amount(g, d->impact_min, d->impact_lo, d->impact_hi, scale), .attacker = owner,
#endif /* POC-ONLY END */
                         .attacker_faction = (uint8_t)faction, .slot = WPN_DAMAGE_IMPACT, .weapon = 1, .has_z = 1, .proj = d,
                         .point_z = hit.point[2], .dir = dir, .point = hit.point };
            cause_damage(g, hit.body, &dm, &ctx, owner_origin(g, owner, hit.point), GP_INVALID_ID, world);
            if (hit.body >= 0 && g->actors[hit.body].state != GP_DEAD && owner < 0 && hostile(g, GP_PLAYER_FACTION, g->actors[hit.body].faction)) {
                gameplay_actor_t *a = &g->actors[hit.body];
                a->target = -1; a->last_seen = 2.0f;
                dce_memcpy(a->last_target, g->player_pos, sizeof(a->last_target));
            }
#if DCE_MULTIPLAYER
            }
#endif
        }
        if (!got) { first = hit.body; got = 1; }
        shot->bodies++;
        hitscan_sound(g, world, d, &hit);
        emit_body_impact(g, world, def, &hit, dir, 0);
        dce_memcpy(shot->point, hit.point, sizeof(shot->point)); dce_memcpy(shot->normal, hit.normal, sizeof(shot->normal));
        const wpn_response_t *r = response_for(d, hit.material);
        if (friendly || r->default_action != WPN_RESP_OVERPENETRATE) break;   /* allies block shots; only flesh that lets it through passes */
        travelled = at; ignore = hit.body;
        for (int k = 0; k < 3; k++) from[k] = hit.point[k] + dir[k] * 0.001f;
        travelled += 0.001f;
    }
    return first;
}

/* ---- pool ---- */
static int free_projectile_slot(gameplay_t *g) {
    int slot = -1, oldest = -1;
    uint32_t oldest_serial = UINT32_MAX;
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) {
        const gameplay_projectile_t *p = &g->projectiles[i];
        if (!p->active) { slot = i; break; }
        const wpn_projectile_def_t *d = pdef(p->def);
        /* a full pool drops the oldest actor shot still flying; grenades, player shots and anything attached stay */
        if (p->owner >= 0 && !(p->flags & (GP_PF_ATTACHED | GP_PF_AT_REST)) && !(d && d->render_class == WPN_RENDER_GRENADE) && p->serial < oldest_serial) {
            oldest_serial = p->serial; oldest = i;
        }
    }
    return slot >= 0 ? slot : oldest;
}

int gameplay_fire_projectile(gameplay_t *g, unsigned def, const float origin[3], const float direction[3], int owner, int target) {
    const wpn_projectile_def_t *d = pdef(def);
    if (!d || !valid_pos(origin) || !valid_pos(direction)) return -2;
    float d2 = length2(direction);
    if (d2 < 1.0e-8f || !finite_float(d2)) return -2;
    if (owner >= GP_MAX_ACTORS) return -2;
    if (owner == -1) g->player_shot_tick = g->tick;   /* F-GRUNT-GRENADE: the player is shooting (the danger emotion) */
    int slot = free_projectile_slot(g);
    if (slot < 0) return -1;
    gameplay_projectile_t *p = &g->projectiles[slot];
    dce_memset(p, 0, sizeof(*p));
    skull_nades &= ~(1ull << (unsigned)slot);   /* #473: a new projectile is a plain one until the throw says otherwise */
    float inv = shz_inv_sqrtf(d2);
    for (int k = 0; k < 3; k++) { p->pos[k] = p->prev[k] = origin[k]; p->vel[k] = direction[k] * inv * d->v0; }
    p->active = 1; p->def = (uint8_t)def;
    p->owner = (int16_t)(owner < -1 ? GP_TARGET_NONE : owner);
    p->ignore = p->owner;   /* projectile_new :541: the shooter's own body is ignored */
    p->target = (int16_t)(target < -1 ? GP_TARGET_NONE : target);
    p->attached = GP_TARGET_NONE;
    p->faction = (uint8_t)(owner == -1 ? GP_PLAYER_FACTION : owner >= 0 ? g->actors[owner].faction : GP_NEUTRAL);
    p->serial = ++g->projectile_serial;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
    extern void gameplay_native_projectile_created(const gameplay_t *, const gameplay_projectile_t *) __attribute__((weak));
    if (mp_match && gameplay_native_projectile_created) gameplay_native_projectile_created(g,p);
#endif
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
    /* projectile_new :544-562: the detonation timer lasts the lower bound with "max time if attached", else a random time between the
     * bounds; the export holds 1 / ticks for each (0: no timer) */
    float lo_ticks = d->timer_delta_lo > 0.0f ? shz_invf(d->timer_delta_lo) : 0.0f, hi_ticks = d->timer_delta_hi > 0.0f ? shz_invf(d->timer_delta_hi) : 0.0f;
    float ticks = (d->flags & 4u) ? lo_ticks : shz_lerpf(lo_ticks, hi_ticks, frand(g));
    p->timer_delta = ticks >= 1.0f ? 1.0f / ticks : 0.0f;
    p->decel_timer = d->decel_timer_delta > 0.0f ? 0.0f : 1.0f;   /* projectile_calculate_deceleration :1210 */
    return slot;
}

int gameplay_fire_projectile_from(gameplay_t *g, unsigned def, const float origin[3], const float direction[3], int owner, int target, const gameplay_world_t *world) {
    const int slot = gameplay_fire_projectile(g, def, origin, direction, owner, target);
    if (slot >= 0 && world) {   /* projectiles.c:543-544: ignore_object_index is set once, here; a later seat change does not move it */
        gameplay_projectile_t *p = &g->projectiles[slot];
        const int sv = shooter_vehicle(world, owner);
        p->skip_vehicle = (uint8_t)(sv >= 0 && sv < 255 ? sv + 1 : 0);
        p->flags |= GP_PF_SKIP_SET;
    }
    return slot;
}

static void remove_projectile(gameplay_t *g, gameplay_projectile_t *p) { (void)g; p->active = 0; }

/* The point a homing projectile steers for: a body's centre of mass. */
static int homing_point(const gameplay_t *g, int target, float out[3]) {
    if (target == -1) {
        if (g->player.dead) return 0;
        dce_memcpy(out, g->player_pos, 3 * sizeof(float));
        out[2] += player_eye_height(g) * 0.8f;
        return 1;
    }
    if (target >= 0 && target < GP_MAX_ACTORS) {
        const gameplay_actor_t *a = &g->actors[target];
        if (!a->occupied || a->state == GP_DEAD) return 0;
        dce_memcpy(out, a->pos, 3 * sizeof(float));
        out[2] += a->height * 0.6f;
        return 1;
    }
    return 0;
}

/* v rotated about the unit axis (rotate_vector_about_axis): SH4ZAM cross, dot and sincos. The old note said sh-elf-gcc ICEs here; the classifier build at the game flags (kos-cc -O2) does not reproduce it, so check the disc build. */
static shz_vec3_t rotate_about(shz_vec3_t v, shz_vec3_t axis, float angle) {
    shz_sincos_t sc = shz_sincosf(angle);
    float c = sc.cos, sn = sc.sin;
    shz_vec3_t cr = shz_vec3_cross(axis, v);
    float along = shz_vec3_dot(axis, v) * (1.0f - c);
    return shz_vec3_init(v.x * c + cr.x * sn + axis.x * along, v.y * c + cr.y * sn + axis.y * along, v.z * c + cr.z * sn + axis.z * along);
}

/* random_vector_in_cone3d about v: a random direction within `angle` of it, the speed kept. */
static shz_vec3_t cone_about(gameplay_t *g, shz_vec3_t v, float angle) {
    float speed = vec3_length(v);
    if (speed < 1.0e-9f || angle <= 0.0f) return v;
    shz_vec3_t forward = shz_vec3_scale(v, 1.0f / speed);
    shz_vec3_t helper = shz_fabsf(forward.z) < 0.9f ? shz_vec3_init(0, 0, 1) : shz_vec3_init(1, 0, 0);
    shz_vec3_t u = shz_vec3_normalize(shz_vec3_cross(forward, helper)), w = shz_vec3_cross(forward, u);
    float tilt = angle * frand(g), around = 6.2831853f * frand(g);
    shz_sincos_t t = shz_sincosf(tilt), a = shz_sincosf(around);
    shz_vec3_t out = shz_vec3_add(shz_vec3_scale(forward, t.cos),
                                  shz_vec3_scale(shz_vec3_add(shz_vec3_scale(u, a.cos), shz_vec3_scale(w, a.sin)), t.sin));
    return shz_vec3_scale(out, speed);
}

/* Area damage around `at` (objects/damage.c area_of_effect_cause_damage :1929 and ..._to_object :2369): each body inside the cutoff
 * takes ((1 - s) * lower + random(lo, hi) * s) with s falling from 1 at the falloff radius to 0 at the cutoff, if one line of sight
 * reaches it (OpenCE casts 8 rays past a unit's core radius; the port tries the direct ray and one offset by the core). */
/* internal flag (not a jpt bit): the jpt flags alone decide who is spared (damage.c:2523-2533 tests only does_not_hurt_owner / _friends), so the port's
 * friendly-fire gate below is skipped. Used by the unit pops, whose jpts (flags 32) spare nobody. */
#define GP_AD_JPT_ONLY 0x80000000u
__attribute__((noinline)) static void area_damage(gameplay_t *g, int owner, unsigned faction, const wpn_projectile_def_t *def, const float at[3],
                        float lower, float lo, float hi, float falloff, float cutoff, float core, uint32_t flags, unsigned damage_slot,
                        const gameplay_world_t *world) {
    if (cutoff <= 0.0f) return;
    if ((skull_mask & GP_SKULL_BOOM) || area_skull) { cutoff *= 2.0f; falloff *= 2.0f; }   /* BOOM (#33): the blast reaches twice as far, the damage ramp stretched with it; a skull grenade (#473) the same, once: one test, so Boom and a skull grenade together are 2x, never 4x */
    if (area_skull) { lower *= 0.75f; lo *= 0.75f; hi *= 0.75f; }   /* #473: a skull grenade hits for 0.75 of the frag's number (real weapons.bin frag: min 80, lo 120, hi 120, falloff 1.5, cutoff 2.5 wu; the blast 5.0 wu, falloff 3.0) */
    float delta = cutoff - falloff, limit2 = cutoff * cutoff;
    uint32_t source = GP_INVALID_ID;
    if (def && def->render_class == WPN_RENDER_GRENADE && owner == -1) source = GP_DAMAGE_SOURCE_FRAG_GRENADE;
    for (int body = -1; body < GP_MAX_ACTORS; body++) {
        float centre[3], height;
        if (body < 0) {
            if (g->player.dead) continue;
            dce_memcpy(centre, g->player_pos, sizeof(centre));
            height = player_eye_height(g);
        } else {
            const gameplay_actor_t *a = &g->actors[body];
            if (!a->occupied || a->state == GP_DEAD) continue;
            if ((a->ai_flags & GP_AI_SEATED) && vehicle_ops && vehicle_ops->seat_of && vehicle_ops->info && world) {
                /* CE fidelity F: a rider is attached to its vehicle and has no cluster, so objects_in_sphere never finds it (objects.c:1987-1994); it takes the blast only
                 * through a vehicle that passes area damage to its children (damage.c:2616-2631) */
                const int vid = vehicle_ops->seat_of(world->user, body);
                gameplay_vehicle_info_t vi;
                if (vid >= 0 && vehicle_ops->info(world->user, vid, &vi) && !(vi.resist_flags & GP_RES_CHILDREN_TAKE_AREA)) continue;
            }
            dce_memcpy(centre, a->pos, sizeof(centre));
            height = a->height;
        }
        centre[2] += height * 0.5f;
        if (flags & 1u && body == owner) continue;                                  /* does not hurt owner (bit 0) */
        int friendly = !hostile(g, faction, body_faction(g, body));
        if (flags & 8u && friendly) continue;                                          /* does not hurt friends (bit 3) */
        /* Allies take explosions only with friendly fire on; the player's own blast always hurts the player (as the grenades did). */
        if (friendly && !friendly_damage_on(g) && !(body < 0 && owner == -1) && body != owner && !(flags & GP_AD_JPT_ONLY)) continue;
        float d2 = distance2(centre, at);
        if (d2 >= limit2) continue;
        float d = shz_sqrtf(d2);
        float scale = delta > 0.0f ? 1.0f - (d - falloff) / delta : 1.0f;
        scale = shz_clampf(scale, 0.0f, 1.0f);
        if (scale <= 0.0f) continue;
        if (trace(world, at, centre, 0.0f) < 0.999f) {
            int seen = 0;
            if (core > 0.0f && d > 1.0e-4f) {   /* the second ray: from a point one core radius off the blast, perpendicular to the line */
                float axis[3] = { centre[0] - at[0], centre[1] - at[1], centre[2] - at[2] };
                float off[3] = { -axis[1], axis[0], 0.0f };
                float l2 = length2(off);
                if (l2 > 1.0e-8f) {
                    float s = core * shz_inv_sqrtf(l2), from[3] = { at[0] + off[0] * s, at[1] + off[1] * s, at[2] };
                    seen = trace(world, from, centre, 0.0f) >= 0.999f;
                }
            }
            if (!seen) continue;
        }
        /* damage.c:2576: the direction is the epicenter -> the body centre, normalized (travel away from the blast); the part is NONE (gut) */
        float away[3] = { centre[0] - at[0], centre[1] - at[1], centre[2] - at[2] };
        gameplay_hit_t ctx;
        fill_hit(&ctx, GP_HIT_EXPLOSION, away, at, GP_PART_UNKNOWN, owner);
        /* the blast is not "from weapon" (ai.c:636 is for impacts and attached detonations): only the enemy-damage row reaches it; no struck
         * node, so the body's indirect damage material (damage.c:1763) */
        dmg_t dm = { .amount = damage_amount(g, lower, lo, hi, scale), .attacker = owner, .attacker_faction = faction, .slot = (uint8_t)damage_slot,
                     .proj = def, .scale = scale, .area = 1 };
        cause_damage(g, body, &dm, &ctx, owner_origin(g, owner, at), source, world);
        if (body >= 0 && owner == -1 && faction == GP_PLAYER_FACTION && g->actors[body].state != GP_DEAD && hostile(g, GP_PLAYER_FACTION, g->actors[body].faction)) {   /* #390: a hurt enemy acknowledges the player whose blast hurt it (OpenCE actor_handle_damage -> actor_stimulus_damage, ai/actor_stimulus.c:616), as the bullet, projectile and melee hits above do */
            gameplay_actor_t *a = &g->actors[body];
            a->target = -1; a->last_seen = 2.0f;
            dce_memcpy(a->last_target, g->player_pos, sizeof(a->last_target));
        }
    }
    /* CE fidelity F: the hittable vehicles in the sphere (objects_in_sphere finds the vehicle itself), measured to the nearest hull sphere. DIFFERENCE: no line of sight test for a
     * hull (damage.c:646 collision_blocked); the port's hulls are flying Banshees */
    if (vehicle_ops && vehicle_ops->distance && world) {
        for (int vid = 0; vid < vehicle_ops->count; vid++) {
            const float dist = vehicle_ops->distance(world->user, vid, at);
            if (dist < 0.0f || dist >= cutoff) continue;
            gameplay_vehicle_info_t vi;
            if (!vehicle_ops->info || !vehicle_ops->info(world->user, vid, &vi)) continue;
            const int friendly = vi.faction != GP_NEUTRAL && !hostile(g, faction, vi.faction);
            if (flags & 8u && friendly) continue;
            if (friendly && !friendly_damage_on(g) && !(flags & GP_AD_JPT_ONLY)) continue;
            float scale = delta > 0.0f ? 1.0f - (dist - falloff) / delta : 1.0f;
            scale = shz_clampf(scale, 0.0f, 1.0f);
            if (scale <= 0.0f) continue;
            gameplay_hit_t ctx;
            float none[3] = { 0.0f, 0.0f, 0.0f };
            fill_hit(&ctx, GP_HIT_EXPLOSION, none, at, GP_PART_UNKNOWN, owner);
            dmg_t dm = { .amount = damage_amount(g, lower, lo, hi, scale), .attacker = owner, .attacker_faction = faction, .slot = (uint8_t)damage_slot,
                         .proj = def, .scale = scale, .area = 1 };
            vehicle_cause_damage(g, vid, &dm, &ctx, world);
        }
    }
}

/* ---- units destroyed after dying (unit flag _unit_is_destroyed_after_dying_bit, bit 1): the carrier and the infection form ----
 * OpenCE (read 2026-10-20, paths relative to OpenCE/source): units/units.c:10421 unit_update_animation, the dying state's animation ending (or :6896 unit_ping_animation,
 * a kill with no death animation) calls unit_destroy (:2689): objects/damage.c:629 object_destroy plays the collision model's `body destroyed effect` on the unit
 * (damage_effect_new_on_object -> effects/effects.c:1741 the effect's damage part, area_of_effect_cause_damage at the object origin, owner = the unit), deletes it, and
 * units.c:1619 unit_test_spawning spawns `spawned actor count` forms once (flag _unit_spawned_actors_bit). The port: a dead unit pops when its death clip has run
 * (death_age >= death_duration, level.c sets the clip's length; one second before that), once (pop_done). The corpse is gone with the pop (object_delete): the burst
 * event tells the level so for the carrier; the infection form's body is a corpse the level already fades.
 * carrier: collision model characters\floodcarrier\floodcarrier `body destroyed effect` -> jpt! characters\floodcarrier\bdoy destroyed: radius 1.0 / 2.0, damage lower
 * 40, upper 70..85, flags 32 (detonates explosives; it does NOT spare the owner or friends: bit 0 and bit 3 are clear), instantaneous acceleration 5. Flood forms are the
 * allies of the carrier here, so the port's explosion rule spares them (friendly fire off), OpenCE does not: DEPARTURE, a popped carrier does not kill the forms
 * around it. The jpt's material modifiers (flood combat form 2.0, carrier 4.0, elite 0.4, hunter armor 0.2, sentinel 0.2) are not applied: weapons.bin carries no jpt for it. */
#define GP_POP_LIFT 0.05f   /* the effect location '' is the object origin, on the floor; the epicentre ray starts a hair above it */
static void carrier_pop(gameplay_t *g, gameplay_actor_t *a, int slot, const gameplay_world_t *world) {
    a->pop_done = 1;
    float at[3] = { a->pos[0], a->pos[1], a->pos[2] + GP_POP_LIFT };
    area_damage(g, slot, a->faction, NULL, at, 40.0f, 70.0f, 85.0f, 1.0f, 2.0f, 0.0f, GP_AD_JPT_ONLY, WPN_DAMAGE_AREA, world);   /* object_destroy first, then unit_test_spawning's draw */
    unsigned count = GP_BURST_FORMS_MIN + random_next(g) % (GP_BURST_FORMS_MAX - GP_BURST_FORMS_MIN + 1);          /* random_range(lower, upper + 1), the end exclusive (the same HYPOTHESIS as gameplay_weapon_drop_delay) */
    float info[3] = { (float)count, GP_BURST_THROW, 0.0f };
    emit(g, world, GP_EVENT_CARRIER_BURST, a->id, a->pos, info);
}

void gameplay_burst_form(gameplay_t *g, float offset[3], float velocity[3]) {
    shz_sincos_t sc = shz_sincosf(6.2831853f * frand(g));   /* real_random_range(0, 2 pi), then object_new at +0.3 up and 0.3 along it (actors.c:2886-2901) */
    offset[0] = sc.cos * 0.3f; offset[1] = sc.sin * 0.3f; offset[2] = 0.3f;
    float speed = 0.5f + 0.5f * frand(g), lift = 0.8f + 0.7f * frand(g);   /* :2933-2934 real_random_range(0.5, 1) and (0.8, 1.5), then (forward * speed, lift) * velocity */
    velocity[0] = sc.cos * speed * GP_BURST_THROW; velocity[1] = sc.sin * speed * GP_BURST_THROW; velocity[2] = lift * GP_BURST_THROW;
}

/* infection form: collision model flood_infection `body destroyed effect` -> jpt! characters\flood_infection\body destroyed: radius 0.5 / 0.75, damage 1.0 / 1.0..1.0,
 * flags 4096 = infection_form_pop (objects/damage.c:2533): it hurts only OTHER units with the inconsequential bit (the infection forms) inside the cutoff, and no one
 * else. matg difficulty `infection forms` (-0.4 easy, 0 normal, 0.5 hard, 1.0 impossible; read from the c40 matg, the same table in every map) is the toughness: above
 * 0 only the first form struck is hurt (flag _damage_damaged_one_object_bit; the objects_in_sphere order is the actor slot order here) and each form escapes with
 * toughness * 0.25. The pop of a form that dies pops the next: the chain a clump of them dies in. */
static const float infection_toughness[4] = { -0.4f, 0.0f, 0.5f, 1.0f };
static void infection_pop(gameplay_t *g, gameplay_actor_t *a, int slot, const gameplay_world_t *world) {
    a->pop_done = 1;
    const float falloff = 0.5f, cutoff = 0.75f;
    float at[3] = { a->pos[0], a->pos[1], a->pos[2] + GP_POP_LIFT }, toughness = infection_toughness[g->difficulty & 3u];
    int one = 0;
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        const gameplay_actor_t *b = &g->actors[i];
        if (i == slot || !b->occupied || b->state == GP_DEAD || !(b->aim_flags & GP_AIM_INCONSEQUENTIAL)) continue;
        float centre[3] = { b->pos[0], b->pos[1], b->pos[2] + b->height * 0.5f };
        float d2 = distance2(centre, at);
        if (d2 >= cutoff * cutoff || trace(world, at, centre, 0.0f) < 0.999f) continue;   /* the sphere, then the epicentre's line to the body (collision_blocked: no damage and no mark) */
        int can = 1;
        if (toughness > 0.0f && one) can = 0;                                         /* :2524-2527 the one-object flag */
        if (toughness > 0.0f && frand(g) < toughness * 0.25f) can = 0;                /* :2529-2535 */
        float d = shz_sqrtf(d2), scale = shz_clampf(1.0f - (d - falloff) / (cutoff - falloff), 0.0f, 1.0f);
        if (can && scale > 0.0f) {
            float away[3] = { centre[0] - at[0], centre[1] - at[1], centre[2] - at[2] };
            gameplay_hit_t ctx;
            fill_hit(&ctx, GP_HIT_EXPLOSION, away, at, GP_PART_UNKNOWN, slot);
            dmg_t dm = { .amount = damage_amount(g, 1.0f, 1.0f, 1.0f, scale), .attacker = slot, .attacker_faction = a->faction, .slot = WPN_DAMAGE_AREA, .scale = scale };
            cause_damage(g, i, &dm, &ctx, a->pos, GP_INVALID_ID, world);
        }
        if (!can || scale > 0.0f) one = 1;                                            /* :2599 infection_form && (!can_damage || did_damage) */
    }
}

/* A vehicle whose body was depleted (objects/damage.c object_damage_body :1346-1368 -> object_deplete_body :549 -> the collision model's `body depleted effect`, an effect whose
 * damage part runs area_of_effect_cause_damage at the object, effects/effects.c :1739-1759; export_vehfx.py / vehfx.h hold the numbers: the Ghost / Wraith / Banshee death
 * explosion is jpt radius 1.5 / 2.5, damage 55 + 0..10, flags 0 = it hurts the owner and the friends too). The owner is the vehicle's driver (the effect's owner object is the
 * vehicle, its player / team are the driver's, units.c:5589), the faction its team; the jpt's flags decide who is spared (GP_AD_JPT_ONLY: the port's friendly fire gate is
 * skipped, as the pops do). The blast of a blast: a vehicle in the sphere that dies in it blows in turn (OpenCE does the same), to GP_BLAST_DEPTH levels. The vehicle itself is
 * dead and no longer hittable. The riders' deaths (damage.c:583-601 unit_kill) and every effect are the level's (GP_EVENT_VEHICLE_DEATH). */
#define GP_BLAST_DEPTH 3
static int blast_depth;
static void vehicle_death_blast(gameplay_t *g, int vehicle, const gameplay_vehicle_info_t *vi, const gameplay_world_t *world) {
    gameplay_vehicle_blast_t b;
    if (!vehicle_ops || !vehicle_ops->death || !world || !vehicle_ops->death(world->user, vehicle, &b)) return;
    float to[3] = { b.cutoff, b.falloff, 0.0f };
    emit(g, world, GP_EVENT_VEHICLE_DEATH, (uint32_t)vehicle, b.pos, to);
    if (blast_depth >= GP_BLAST_DEPTH || !(b.cutoff > 0.0f)) return;
    int owner = vi->driver >= 0 ? vi->driver : GP_TARGET_NONE;
#if DCE_MULTIPLAYER
    if (vi->prop)
        owner = prop_attacker;
#endif
    blast_depth++;
    area_damage(g, owner, vi->faction, NULL, b.pos, b.lower, b.lo, b.hi, b.falloff, b.cutoff, 0.0f, (b.flags & 9u) | GP_AD_JPT_ONLY, WPN_DAMAGE_AREA, world);
    blast_depth--;
}

/* sentinel: unit flags 0x8002 hold bit 1, _unit_is_destroyed_after_dying_bit (probe_actor_kinds.py c10 / c40: `destroyed after dying True`), so it is destroyed like the
 * carrier (units.c:10393-10422, unit_destroy :2689 -> objects/damage.c:629 object_destroy): collision model characters\sentinel\sentinel `body destroyed effect` ->
 * characters\sentinel\effects\death -> jpt! characters\sentinel\explosion: radius 0.3 / 1.0, damage lower 30, upper 60..60, flags 32 (detonates explosives only: it
 * does not spare the owner or friends). All CONFIRMED from the tags by the probe. The effect location is the object origin, which for the sentinel is the CENTRE of the
 * model (pill_centered_at_origin, :674; the collision model spans z -0.20 .. +0.23 about it), so no lift: the epicentre is `pos`. Dreamcast: (1) the explosion rule spares
 * the allies of the sentinel (friendly fire off), OpenCE does not: DEPARTURE, a popped sentinel does not hurt the sentinels around it; (2) the jpt's material modifiers
 * are not applied (weapons.bin carries no jpt, like the carrier pop); (3) HYPOTHESIS: a sentinel killed in the air is dying_airborne in OpenCE (bipeds.c:1935-1944) and is
 * destroyed once the limp body has come to rest (:10347-10356); the port, which hovers, pops where it hangs when the clip has run; (4) the effect's particles and sound,
 * and the deletion of the body (object_delete), are the level's: nothing is emitted for them here (no event), the wreck stays as a corpse like a shot-dead one. */
static void sentinel_pop(gameplay_t *g, gameplay_actor_t *a, int slot, const gameplay_world_t *world) {
    a->pop_done = 1;
    area_damage(g, slot, a->faction, NULL, a->pos, 30.0f, 60.0f, 60.0f, 0.3f, 1.0f, 0.0f, GP_AD_JPT_ONLY, WPN_DAMAGE_AREA, world);
}

/* Called every tick for a dead actor: the pop at the end of the death clip. */
static void destroyed_after_dying(gameplay_t *g, gameplay_actor_t *a, int slot, const gameplay_world_t *world) {
    if (a->pop_done || (a->kind != GP_CARRIER && a->kind != GP_INFECTION && a->kind != GP_SENTINEL_K) || a->death_age < a->death_duration) return;
    if (a->kind == GP_CARRIER) carrier_pop(g, a, slot, world);
    else if (a->kind == GP_SENTINEL_K) sentinel_pop(g, a, slot, world);
    else infection_pop(g, a, slot, world);
}

/* projectile_detonate :1337. Returns 1 when it ran (the caller removes the projectile). */
__attribute__((noinline)) static void detonate(gameplay_t *g, gameplay_projectile_t *p, const wpn_projectile_def_t *d, const gameplay_world_t *world) {
    float at[3] = { p->pos[0], p->pos[1], p->pos[2] };
    float min = d->area_min, lo = d->area_lo, hi = d->area_hi, falloff = d->area_falloff, cutoff = d->area_cutoff, core = d->area_core;
    uint32_t flags = d->area_flags;
    int parent = (p->flags & GP_PF_ATTACHED) ? p->attached : GP_TARGET_NONE, super_done = 0;
    /* super combining: needles on an actor (never the player) */
    if ((d->flags & 8u) && !(p->flags & GP_PF_SUPER_DONE) && parent >= 0 &&
        parent < GP_MAX_ACTORS) {
        int count = 0;
        for (int i = 0; i < GP_MAX_PROJECTILES; i++) {
            const gameplay_projectile_t *c = &g->projectiles[i];
            count += c->active && c->def == p->def && (c->flags & GP_PF_ATTACHED) && c->attached == parent && !(c->flags & GP_PF_SUPER_DONE);
        }
        if (count > GP_COMBINE_MAX) {
            for (int i = 0; i < GP_MAX_PROJECTILES; i++) {
                gameplay_projectile_t *c = &g->projectiles[i];
                if (!c->active || c->def != p->def || !(c->flags & GP_PF_ATTACHED) || c->attached != parent || (c->flags & GP_PF_SUPER_DONE)) continue;
                if (count <= GP_COMBINE_MAX) { c->flags |= GP_PF_SUPER_DONE; c->timer *= frand(g); c->arming *= frand(g); }
                else { c->timer = 0.0f; c->arming = 0.0f; }
                count--;
            }
            min = d->super_min; lo = d->super_lo; hi = d->super_hi; falloff = d->super_falloff; cutoff = d->super_cutoff; core = 0.0f; flags = 0;
            const gameplay_actor_t *pa = &g->actors[parent];
            at[0] = pa->pos[0]; at[1] = pa->pos[1]; at[2] = pa->pos[2];   /* the parent's origin (:1394); the projectile is detached, so no attached damage */
            super_done = 1;
        }
    }
    const int skull = skull_nade(p, g);   /* #473 */
    area_skull = skull;
    area_damage(g, p->owner, p->faction, pdef(p->def), at, min, lo, hi, falloff, cutoff, core, flags, super_done ? WPN_DAMAGE_SUPER : WPN_DAMAGE_AREA, world);
    area_skull = 0;
    if (cutoff > 0.0f) {
        float info[3] = { cutoff, 0.0f, 0.0f };
        if (parent == GP_TARGET_NONE) scorch_dir_pack(p->into, info + 1);   /* into the surface it last struck (collide); stuck to a unit or combined: 0 0, down */
        emit(g, world, GP_EVENT_EXPLOSION, p->def | (skull ? GP_EXPLOSION_SKULL : 0u), at, info);
    } else if (d->render_class == WPN_RENDER_MODEL) {   /* a needle that goes off alone (no area): the level's needle detonate (fx_needle_detonate, projectiles.c:1434-1450).
        target[0] 0 = free, its direction into the struck surface in target[1..2] as a blast's (0 0 down); target[0] -1 = stuck to a unit (no scorch: CE decals
        land on structure only, decals.c decal_new) */
        float info[3] = { parent != GP_TARGET_NONE ? -1.0f : 0.0f, 0.0f, 0.0f };
        if (parent == GP_TARGET_NONE) scorch_dir_pack(p->into, info + 1);
        emit(g, world, GP_EVENT_EXPLOSION, p->def, at, info);
    }
    {   /* projectiles.c:1413 / :1435: the effect is the super detonation's when the needles combined (weapons.bin v6 sound), else the detonation effect's */
        uint32_t boom = super_done ? wpn_projectile_super_sound(d) : d->detonation_sound;
        if (boom != WPN_NONE) emit(g, world, GP_EVENT_SOUND, boom, at, at);
    }
    if (p->hit_material) {   /* :1465 the struck material's detonation effect */
        uint32_t material = response_for(d, (unsigned)p->hit_material - 1u)->detonation_sound;
        if (material != WPN_NONE) emit(g, world, GP_EVENT_SOUND, material, at, at);
        if (p->hit_material - 1u == WPN_MAT_WATER) {   /* its particles when the last surface was water (scale 0, marker forward up: :1431-1447) */
            float up[3] = { 0.0f, 0.0f, 1.0f };
            emit(g, world, GP_EVENT_PROJECTILE_WATER, GP_WATER_ID(p->def, p->owner == -1, 2, 0.0f), at, up);
        }
    }
    if (!super_done && parent != GP_TARGET_NONE && (d->attached_hi > 0.0f || d->attached_lo > 0.0f)) {   /* :1449 attached damage goes to the parent */
        /* projectiles.c:1459: the damage direction is the projectile's orientation, flying into the parent; an attached projectile has no
         * velocity left, so the port uses the line from where it stuck to the parent's centre (HYPOTHESIS) */
        gameplay_hit_t ctx;
        float into[3] = { 0.0f, 0.0f, 0.0f };
        if (parent >= 0) {
            const gameplay_actor_t *pa = &g->actors[parent];
            into[0] = pa->pos[0] - at[0]; into[1] = pa->pos[1] - at[1]; into[2] = pa->pos[2] + pa->height * 0.5f - at[2];
        }
        fill_hit(&ctx, GP_HIT_PROJECTILE, into, at, GP_PART_UNKNOWN, p->owner);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
        dmg_t dm = { .scale = 1.0f, .amount = damage_amount(g, d->attached_min, d->attached_lo, d->attached_hi, 1.0f), .attacker = p->owner,
#else /* POC-ONLY BASELINE */
        dmg_t dm = { .amount = damage_amount(g, d->attached_min, d->attached_lo, d->attached_hi, 1.0f), .attacker = p->owner,
#endif /* POC-ONLY END */
                     .attacker_faction = p->faction, .slot = WPN_DAMAGE_ATTACHED, .weapon = 1, .proj = d };   /* projectiles.c:1458: from weapon */
        cause_damage(g, parent, &dm, &ctx, owner_origin(g, p->owner, at), GP_INVALID_ID, world);
    }
}

/* projectile_collision :1501 for one hit. Updates the velocity and flags; may set the action. */
/* SH4ZAM 0.10 force-inlines more (shz_acosf and friends): at -O2 GCC 15 (SH4) dies in reload (ICE gen_reg_rtx) inside collide(). -O1 for this one cold function. */
__attribute__((noinline, optimize("O1"))) static void collide(gameplay_t *g, gameplay_projectile_t *p, const wpn_projectile_def_t *d, const hit_t *hit, shz_vec3_t *velocity,
                    const gameplay_world_t *world) {
    shz_vec3_t normal = shz_vec3_init(hit->normal[0], hit->normal[1], hit->normal[2]);
    for (int k = 0; k < 3; k++) p->into[k] = hit->kind == HIT_BODY ? 0.0f : -hit->normal[k];   /* the blast scorch probe's direction (detonate); a body: none. attach_off (shared) is set below when it sticks to one */
    float speed = vec3_length(*velocity), damage_scale = 1.0f;
    const float travel_dir[3] = { speed > 1.0e-9f ? shz_divf(velocity->x, speed) : 0.0f, speed > 1.0e-9f ? shz_divf(velocity->y, speed) : 0.0f, speed > 1.0e-9f ? shz_divf(velocity->z, speed) : 0.0f };
    if (d->vf != d->v0) damage_scale = shz_clampf((speed - d->vf) / (d->v0 - d->vf), 0.0f, 1.0f);
    int hit_unit = hit->kind == HIT_BODY;
    if (hit->kind == HIT_VEHICLE && d->impact_hi > 0.0f && vehicle_ops && vehicle_ops->info) {   /* CE fidelity F: projectile_collision :1545 impact damage on a hull */
        gameplay_vehicle_info_t vi;
        const int friendly = vehicle_ops->info(world->user, hit->body, &vi) && vi.faction != GP_NEUTRAL && !hostile(g, p->faction, vi.faction) && !friendly_damage_on(g);
        if (!friendly) {
            gameplay_hit_t ctx;
            float travel[3] = { velocity->x, velocity->y, velocity->z };
            fill_hit(&ctx, GP_HIT_PROJECTILE, travel, hit->point, GP_PART_UNKNOWN, p->owner);
            dmg_t dm = { .amount = damage_amount(g, d->impact_min, d->impact_lo, d->impact_hi, damage_scale), .attacker = p->owner,
                         .attacker_faction = p->faction, .slot = WPN_DAMAGE_IMPACT, .weapon = 1, .proj = d, .point_z = hit->point[2], .dir = ctx.dir,
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
                         .scale = damage_scale };   /* projectiles.c:1539-1560 damage.scale; the stun block reads 0 as 1 */
#else /* POC-ONLY BASELINE */
                         .scale = damage_scale > 0.0f ? damage_scale : 1.0e-6f };   /* projectiles.c:1539-1560 damage.scale; the stun block reads 0 as 1 */
#endif /* POC-ONLY END */
            vehicle_cause_damage(g, hit->body, &dm, &ctx, world);
        }
    }
    if (hit_unit && d->impact_hi > 0.0f) {
        int friendly = !hostile(g, p->faction, body_faction(g, hit->body)) && !friendly_damage_on(g);
        if (!friendly) {
            /* projectiles.c:1566: damage.direction = the velocity into the surface (travel), before the response changes it */
            gameplay_hit_t ctx;
            float travel[3] = { velocity->x, velocity->y, velocity->z };
            fill_hit(&ctx, GP_HIT_PROJECTILE, travel, hit->point, hit->part, p->owner);
            dmg_t dm = { .amount = damage_amount(g, d->impact_min, d->impact_lo, d->impact_hi, damage_scale), .attacker = p->owner,
                         .attacker_faction = p->faction, .slot = WPN_DAMAGE_IMPACT, .weapon = 1, .has_z = 1, .proj = d,
                         .point_z = hit->point[2], .dir = ctx.dir, .point = hit->point,
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
                         .scale = damage_scale };   /* projectiles.c:1559: from weapon; :1539-1560 damage.scale scales the stun increment and maximum (the amount is already scaled by damage_amount: no double scaling) */
#else /* POC-ONLY BASELINE */
                         .scale = damage_scale > 0.0f ? damage_scale : 1.0e-6f };   /* projectiles.c:1559: from weapon; :1539-1560 damage.scale scales the stun increment and maximum (the amount is already scaled by damage_amount: no double scaling) */
#endif /* POC-ONLY END */
            cause_damage(g, hit->body, &dm, &ctx, owner_origin(g, p->owner, p->pos), GP_INVALID_ID, world);
            if (hit->body >= 0 && g->actors[hit->body].state != GP_DEAD && p->owner == -1 && hostile(g, GP_PLAYER_FACTION, g->actors[hit->body].faction)) {
                gameplay_actor_t *a = &g->actors[hit->body];
                a->target = -1; a->last_seen = 2.0f;
                dce_memcpy(a->last_target, g->player_pos, sizeof(a->last_target));
            }
        }
    }
    const wpn_response_t *r = response_for(d, hit->material);
    float impact_velocity = -shz_vec3_dot(*velocity, normal) - frand(g) * r->velocity_noise;
    float cosine = speed > 1.0e-9f ? shz_vec3_dot(*velocity, normal) / speed : 0.0f;
    float impact_angle = shz_acosf(shz_clampf(cosine, -1.0f, 1.0f)) - 1.5707963f + (frand(g) * 2.0f - 1.0f) * r->angular_noise;
    unsigned response;
    int potential = 0;
    if (r->potential_action &&
        (r->angle_hi == 0.0f || (impact_angle >= r->angle_lo && impact_angle <= r->angle_hi)) &&
        (r->velocity_hi == 0.0f || (impact_velocity >= r->velocity_lo && impact_velocity <= r->velocity_hi)) &&
        (!(r->potential_flags & 1u) || hit_unit || hit->kind == HIT_VEHICLE) && frand(g) >= r->skip)   /* a vehicle is a unit too (CE fidelity F) */
        { response = r->potential_action; potential = 1; }
    else response = r->default_action;
    p->hit_material = hit->material < WPN_MATERIALS ? (uint8_t)(hit->material + 1u) : 0;
    if (skull_nade(p, g)) {   /* #473: a skull grenade goes off on first contact: a wall, a floor, a body, a hull, the water plane (it explodes on the surface). The blast sits just off the struck
        * surface: find_hit's point is the swept sphere's centre at contact (from + dir * dist) and the grenade's collision radius is 0 in every weapons.bin, so it is ON the surface; area_damage's
        * line of sight would start inside the floor or wall */
        response = WPN_RESP_DETONATE;
        for (int k = 0; k < 3; k++) p->pos[k] += hit->normal[k] * (d->collision_radius + 0.05f);
    }
    if (response == WPN_RESP_OVERPENETRATE) {
        if (hit->kind == HIT_MEDIA) {   /* :1647 through the water plane: the point goes 0.001 past it (the flag flip and the water gravity / damage range are not ported) */
            for (int k = 0; k < 3; k++) p->pos[k] -= hit->normal[k] * 0.001f;
        } else if (hit_unit) {
            *velocity = shz_vec3_scale(*velocity, 1.0f - r->initial_friction);
            p->ignore = (int16_t)hit->body;
        } else if (d->timer_delta_hi > 0.0f || d->timer_delta_lo > 0.0f) {
            p->flags |= GP_PF_COLLIDED_ONCE | GP_PF_STOPPED;
            response = WPN_RESP_ATTACH;
        } else response = WPN_RESP_DETONATE;
    }
    if (response == WPN_RESP_REFLECT) {
        float along = shz_vec3_dot(*velocity, normal);
        shz_vec3_t parallel = shz_vec3_scale(normal, along), perpendicular = shz_vec3_sub(*velocity, parallel);
        *velocity = shz_vec3_sub(shz_vec3_scale(perpendicular, 1.0f - r->perpendicular_friction), shz_vec3_scale(parallel, 1.0f - r->parallel_friction));
    } else if (response != WPN_RESP_OVERPENETRATE) *velocity = shz_vec3_init(0, 0, 0);
    if (r->angular_noise != 0.0f) *velocity = cone_about(g, *velocity, r->angular_noise);
    if (r->velocity_noise != 0.0f) {
        float magnitude = vec3_length(*velocity);
        if (magnitude > 0.0f) *velocity = shz_vec3_scale(*velocity, (magnitude + (frand(g) * 2.0f - 1.0f) * r->velocity_noise) / magnitude);
    }
    float speed2 = shz_vec3_dot(*velocity, *velocity);
    if (response != WPN_RESP_ATTACH && speed2 < d->vmin * d->vmin) p->action = GP_PA_DETONATE;
    if (speed2 < 1.0e-4f) {   /* _real_epsilon (real_math.h:17) */
        p->flags |= GP_PF_STOPPED;
        if (hit->normal[2] > 0.3f) {
            p->flags |= GP_PF_AT_REST;
            if (d->timer_delta_hi == 0.0f && d->timer_delta_lo == 0.0f) p->action = GP_PA_DETONATE;
        }
    }
    float info[3] = { hit->normal[0], hit->normal[1], hit->normal[2] };
    emit(g, world, GP_EVENT_PROJECTILE_IMPACT, p->def | (hit_unit ? 1u << 13 : 0u) | (hit->kind == HIT_MEDIA ? 1u << 14 : 0u) | (hit_surface(hit) & 63u) << 15, hit->point, info);   /* bit 13: a body was hit (level.c projectile_impact_fx: a needle on the world only); bit 14: water (no scorch: decals.c:637 decal_new_from_media_collision is empty) */
    if (hit_unit && impact_velocity > 1.0f / 120.0f) emit_body_impact(g, world, p->def, hit, travel_dir, potential);   /* :1731 the threshold of the sound below */
    if (impact_velocity > 1.0f / 120.0f && d->render_class != WPN_RENDER_GRENADE) {   /* :1731-1745 projectile_effect_new of the response's default / potential effect: the sound half of every hit (the particles are the level's); a grenade's own branch below */
        const wpn_response_t *rs = response_for(d, hit_surface(hit));
        const uint32_t impact_sound = potential ? rs->potential_sound : rs->default_sound;
        if (impact_sound != WPN_NONE) emit(g, world, GP_EVENT_SOUND, impact_sound, hit->point, hit->point);
    }
    if (hit->kind == HIT_MEDIA && impact_velocity > 1.0f / 120.0f) {   /* :1759 the water response's effect (the sound half plays above, the particles are the level's: matfx) */
        float effect_scale = 1.0f;
        if (r->scale_by == 0) effect_scale = damage_scale;   /* _projectile_material_effect_scale_damage */
        else if (r->scale_by == 1) effect_scale = impact_angle * (2.0f / 3.14159265f);   /* _angle */
        effect_scale = shz_clampf(effect_scale, 0.0f, 1.0f);
        emit(g, world, GP_EVENT_PROJECTILE_WATER, GP_WATER_ID(p->def, p->owner == -1, potential, effect_scale), hit->point, info);
    }
    if (d->render_class == WPN_RENDER_GRENADE) {   /* the grenade's own sounds (the port plays no other projectile's impact effects): projectiles.c:1705-1742 */
        uint32_t bounce = potential ? r->potential_sound : r->default_sound;
        if (impact_velocity > 1.0f / 120.0f && bounce != WPN_NONE) emit(g, world, GP_EVENT_SOUND, bounce, hit->point, hit->point);
        if (!(p->flags & GP_PF_COUNTING) && ((p->flags & GP_PF_STOPPED) || response == WPN_RESP_ATTACH) && d->started_sound != WPN_NONE)
            emit(g, world, GP_EVENT_SOUND, d->started_sound, hit->point, hit->point);
    }
    switch (response) {
    case WPN_RESP_DISAPPEAR: p->action = GP_PA_DISAPPEAR; break;
    case WPN_RESP_DETONATE: p->action = GP_PA_DETONATE; break;
    case WPN_RESP_ATTACH: {
        if (hit_unit && (d->flags & 8u)) {   /* :1800 super combining: each hit restarts the siblings' fuse; the sixth arms the explosion */
            int count = 0;
            for (int i = 0; i < GP_MAX_PROJECTILES; i++) {
                gameplay_projectile_t *c = &g->projectiles[i];
                if (!c->active || c == p || c->def != p->def || !(c->flags & GP_PF_ATTACHED) || c->attached != hit->body || (c->flags & GP_PF_SUPER_DONE)) continue;
                c->arming = 0.0f; c->timer = 0.0f;
                if (++count >= GP_COMBINE_MAX) { p->flags |= GP_PF_WILL_SUPER; break; }
            }
        }
        *velocity = shz_vec3_init(0, 0, 0);
        p->flags |= GP_PF_ATTACHED | GP_PF_AT_REST;
        dce_memcpy(p->pos, hit->point, sizeof(p->pos));
        p->attached = hit_unit ? (int16_t)hit->body : (int16_t)GP_TARGET_NONE;
        if (hit_unit) {
            const float *feet = hit->body < 0 ? g->player_pos : g->actors[hit->body].pos;
            float yaw = hit->body < 0 ? 0.0f : g->actors[hit->body].yaw;
            shz_sincos_t sc = shz_sincosf(-yaw);
            float rel[3] = { p->pos[0] - feet[0], p->pos[1] - feet[1], p->pos[2] - feet[2] };
            p->attach_off[0] = rel[0] * sc.cos - rel[1] * sc.sin; p->attach_off[1] = rel[0] * sc.sin + rel[1] * sc.cos; p->attach_off[2] = rel[2];
        }
        if (d->flags & 4u) {   /* max time if attached: the upper bound from here on */
            float ticks = d->timer_delta_hi > 0.0f ? 1.0f / d->timer_delta_hi : 0.0f;
            if (ticks >= 1.0f) p->timer_delta = 1.0f / ticks;
        }
        break;
    }
    default: break;
    }
}

/* One tick of one projectile: projectile_update :665. `budget` is the world traces left this tick; `detonations` the area scans. */
/* projectiles.c:756-817 homing: the velocity turned toward the target by the definition's guided angular velocity. */
__attribute__((noinline)) static void steer(gameplay_t *g, const gameplay_projectile_t *p, const wpn_projectile_def_t *d, shz_vec3_t v, shz_vec3_t *new_v) {
    float tp[3];
    if (p->target != GP_TARGET_NONE && d->guided_rad_per_tick > 0.0f && homing_point(g, p->target, tp)) {
        static const float guidance[4] = { 0.5f, 0.5f, 0.75f, 1.0f };   /* matg guidance vs player, a10 by difficulty: the fallback without a weapons.bin */
        float vs_player = tables_on() ? wpn_difficulty(WPN_DIFF_GUIDANCE_VS_PLAYER, g->difficulty) : guidance[g->difficulty & 3u];   /* projectiles.c:772 */
        float angular = d->guided_rad_per_tick * (p->target == -1 ? vs_player : 1.0f);
        float dx = tp[0] - p->pos[0], dy = tp[1] - p->pos[1], dz = tp[2] - p->pos[2];
        float distance = shz_sqrtf(shz_mag_sqr3f(dx, dy, dz)), wander_scale = shz_saturatef((distance - 2.0f) * 0.125f);
        /* the wander is a deterministic function of the tick and the projectile (projectiles.c:793 uses periodic_function wander) */
        float phase_a = (float)((g->tick + 3u * p->serial) & 0xffffu) * (1.0f / 90.0f), phase_b = (float)((g->tick + 7u * p->serial) & 0xffffu) * (1.0f / 90.0f);
        float pitch = 3.14159265f - shz_sinf(phase_a * 6.2831853f) * 1.5707963f, yaw = shz_sinf(phase_b * 6.2831853f) * 6.2831853f;
        float cp = shz_cosf(pitch), sp = shz_sinf(pitch), cy = shz_cosf(yaw), sy = shz_sinf(yaw);
        tp[0] += cp * cy * wander_scale; tp[1] += cp * sy * wander_scale; tp[2] += sp * wander_scale;
        shz_vec3_t to_target = shz_vec3_init(tp[0] - p->pos[0], tp[1] - p->pos[1], tp[2] - p->pos[2]);
        shz_vec3_t axis = shz_vec3_cross(v, to_target);
        float axis_len = vec3_length(axis);
        if (shz_vec3_dot(to_target, v) > 0.0f && axis_len > 1.0e-9f)
            *new_v = rotate_about(v, shz_vec3_scale(axis, 1.0f / axis_len), angular);
    }
}

typedef struct { float new_v[3], to[3], speed, final_speed; } step_t;

/* One movement step of `t` ticks (the body of projectile_update's loop before the collision test): homing :753, deceleration :822,
 * gravity :872 and the range limit :885. Fills the new velocity, the end of the segment and the speeds the collision gives back. */
__attribute__((noinline)) static void plan_step(gameplay_t *g, gameplay_projectile_t *p, const wpn_projectile_def_t *d, float t, step_t *out) {
    shz_vec3_t v = shz_vec3_init(p->vel[0], p->vel[1], p->vel[2]);
    float speed = vec3_length(v);
    shz_vec3_t new_v = v, average_v = v;
    float final_speed = speed, average_speed = speed;
    steer(g, p, d, v, &new_v);
    /* the disappear branch retires plasma rifle bolts at their final speed */
    if (p->decel_timer >= 1.0f) {
        if (speed > d->vf && d->decel != 0.0f) {
            final_speed = speed - d->decel * t;
            if (final_speed <= d->vf) {
                float fraction = (speed - d->vf) / (d->decel * t);
                final_speed = d->vf * 0.99f;
                average_speed = shz_lerpf(d->vf, (final_speed + speed) * 0.5f, fraction);
                new_v = shz_vec3_scale(new_v, final_speed / speed);
                average_v = shz_vec3_add(shz_vec3_scale(shz_vec3_add(new_v, v), fraction * 0.5f), shz_vec3_scale(new_v, 1.0f - fraction));
            } else {
                average_speed = speed - d->decel * t * 0.5f;
                new_v = shz_vec3_scale(new_v, final_speed / speed);
                average_v = shz_vec3_scale(shz_vec3_add(new_v, v), 0.5f);
            }
        } else if (d->max_range == 0.0f && d->timer_delta_hi == 0.0f && d->timer_delta_lo == 0.0f && d->vmin <= d->vf &&
                   (d->decel != 0.0f || p->odometer >= d->max_dmg_dist)) {
            p->action = GP_PA_DISAPPEAR;
        } else if (speed < d->vf && speed > 0.0f) {
            new_v = shz_vec3_scale(new_v, d->vf / speed * 0.99f);
        }
    }
    new_v.z -= d->grav_per_tick2 * gravity_scale * t;
    average_v.z -= d->grav_per_tick2 * gravity_scale * t * 0.5f;
    float distance_fraction = 1.0f;
    if (d->max_range != 0.0f && average_speed * t + p->odometer > d->max_range) {
        distance_fraction = average_speed != 0.0f ? (d->max_range - p->odometer) / (average_speed * t) : 0.0f;
        distance_fraction = shz_fmaxf(distance_fraction, 0.0f);
        p->action = GP_PA_DETONATE;
    }
    out->new_v[0] = new_v.x; out->new_v[1] = new_v.y; out->new_v[2] = new_v.z;
    out->to[0] = p->pos[0] + average_v.x * distance_fraction * t;
    out->to[1] = p->pos[1] + average_v.y * distance_fraction * t;
    out->to[2] = p->pos[2] + average_v.z * distance_fraction * t;
    out->speed = speed; out->final_speed = final_speed;
}

/* Where an attached projectile is: on its parent. */
static void follow_parent(gameplay_t *g, gameplay_projectile_t *p) {
    if (p->attached >= 0) {
        const gameplay_actor_t *a = &g->actors[p->attached];
        if (!a->occupied) p->action = GP_PA_DETONATE;   /* the parent was suspended: go off where it hangs */
        else {
            shz_sincos_t sc = shz_sincosf(a->yaw);
            p->pos[0] = a->pos[0] + p->attach_off[0] * sc.cos - p->attach_off[1] * sc.sin;
            p->pos[1] = a->pos[1] + p->attach_off[0] * sc.sin + p->attach_off[1] * sc.cos;
            p->pos[2] = a->pos[2] + p->attach_off[2];
        }
    } else if (p->attached == -1) {
        for (int k = 0; k < 3; k++) p->pos[k] = g->player_pos[k] + p->attach_off[k];
    }
}

/* A projectile stuck to a living actor: the actor screams (units.c unit_scream, action_flee.c:707 while it flees from the grenade attached
 * to it). The port has no flee action, so the event goes out every tick the projectile hangs there; the speech rules (aivox.c) drop it
 * while a scream plays, as OpenCE's repeated unit_scream calls are dropped. */
__attribute__((noinline)) static void scream_attached(gameplay_t *g, const gameplay_projectile_t *p, const gameplay_world_t *world) {
    if (p->attached < 0 || p->attached >= GP_MAX_ACTORS) return;
    const gameplay_actor_t *a = &g->actors[p->attached];
    if (!a->occupied || a->state == GP_DEAD) return;
    float info[3] = { (float)GP_SCREAM_GRENADE_ATTACHED, 0.0f, 0.0f };
    emit(g, world, GP_EVENT_ACTOR_SCREAM, a->id, a->pos, info);
}

/* J2c: actors.c:1792-1804 input.delayed_attached_projectile_index: a projectile stuck on the unit that will go off later, a grenade (the danger zone
 * projectile it is attached to) or needles that will super-detonate (_projectile_will_super_explode_bit, GP_PF_WILL_SUPER). */
int gameplay_actor_attached_delayed(const gameplay_t *g, int slot) {
    if (!g || slot < 0 || slot >= GP_MAX_ACTORS) return 0;
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) {
        const gameplay_projectile_t *p = &g->projectiles[i];
        if (!p->active || !(p->flags & GP_PF_ATTACHED) || p->attached != slot || p->action != GP_PA_NONE) continue;
        if ((p->flags & GP_PF_WILL_SUPER) || p->def == grenade_defs[0] || p->def == grenade_defs[1]) return 1;
    }
    return 0;
}

/* F-AI-GRENADE-DANGER: the grenade danger zone an actor perceives (OpenCE actor_perception.c:5365-5445 actor_perception_assess_projectile_danger: a projectile with
 * danger_radius > 0 and no parent, within danger_radius + 10 wu of the body; the nearest one; hostility 0 enemy owner, 1 owner not an enemy, 2 the actor's own, :5421-5442).
 * ADAPTATION: danger_radius is not in weapons.bin, so the two grenade defs carry the tag value (frag and plasma grenade 2.25 wu); an attached grenade (its parent is set) is the
 * "stuck on me" case and is left to gameplay_actor_attached_delayed. gameplay_live_grenades lists the pool's live ones once a tick (at most GP_GREN_LIVE, the rest are not
 * seen); gameplay_grenade_zone is the zone of one of them for one actor: out = origin x y z, velocity x y z (wu/tick), radius, hostility; 0 when it is more than radius + 10 wu away.
 * Which of them holds the actor (its line within radius + 3.5) is src/ai.c's question. */
#define GP_GRENADE_DANGER_RADIUS 2.25f
int gameplay_live_grenades(const gameplay_t *g, uint8_t live[GP_GREN_LIVE]) {
    int n = 0;
    if (!g) return 0;
    for (int i = 0; i < GP_MAX_PROJECTILES && n < GP_GREN_LIVE; i++) {
        const gameplay_projectile_t *p = &g->projectiles[i];
        if (p->active && p->action == GP_PA_NONE && !(p->flags & GP_PF_ATTACHED) && (p->def == grenade_defs[0] || p->def == grenade_defs[1]) && !skull_nade(p, g)) live[n++] = (uint8_t)i;   /* #473: a skull grenade is nobody's danger */
    }
    return n;
}
int gameplay_grenade_zone(const gameplay_t *g, const gameplay_actor_t *a, int slot, int proj, float out[9]) {
    const gameplay_projectile_t *p = &g->projectiles[proj];
    const float reach = GP_GRENADE_DANGER_RADIUS + 10.0f, dx = a->pos[0] - p->pos[0], dy = a->pos[1] - p->pos[1], dz = a->pos[2] - p->pos[2];
    if (shz_mag_sqr3f(dx, dy, dz) >= reach * reach) return 0;
    for (int k = 0; k < 3; k++) { out[k] = p->pos[k]; out[3 + k] = p->vel[k]; }
    out[6] = GP_GRENADE_DANGER_RADIUS;
    out[7] = p->owner == slot ? 2.0f : (p->faction == GP_NEUTRAL || gameplay_factions_hostile(g, a->faction, p->faction)) ? 0.0f : 1.0f;   /* an owner who is no enemy: 1 (the player's grenade carries GP_PLAYER_FACTION, :3348: a marine's friend); an enemy faction or none: 0 (:5421-5442) */
    out[8] = p->timer > 0.0f && p->timer_delta > 0.0f ? (float)(int)((1.0f - p->timer) / p->timer_delta) : -1.0f;   /* actor_perception.c:5053-5063 time_until_explosion (NONE while the detonation timer has not started) */
    return 1;
}
/* The actor's v15 perception row for the dive (not gated by the perception flag: the dive is not a sensing option; no row, or a v14 file, reads 0). */
static const wpn_percep_t *dive_row(const gameplay_actor_t *a) {
    return perception_rows_override ? (a->variant < perception_rows_override_count ? &perception_rows_override[a->variant] : NULL) : wpn_percep_at(a->variant);
}
float gameplay_grenade_dive_chance(const gameplay_actor_t *a) { const wpn_percep_t *row = dive_row(a); return row ? row->grenade_dive : 0.0f; }
float gameplay_actor_dive_distance(const gameplay_actor_t *a) { const wpn_percep_t *row = dive_row(a); return row ? row->dive_distance : 0.0f; }
/* definition->perception.notice_projectile_chance (actor_perception.c:6226-6230); no actr row (a v13 file, flat sensing): 1. */
float gameplay_notice_projectile(const gameplay_actor_t *a) {
    const wpn_percep_t *row = perception_row(a);
    return row ? row->notice_projectile : 1.0f;
}

/* Dreamcast departure (2026-10-22: "If grenade falls through just give it back to the player ... fix later high priority";
 * docs/ROADMAP.md). The player once saw a thrown grenade fall under an a10 floor and never go off; the host probes (60000 throws on the a10
 * collision, enemies and a busy trace budget included) could not reproduce it, so the cause is still open. OpenCE has no such rule. A player's
 * grenade falling fast with no ground within GP_GRENADE_LOST_DEPTH below it (the open void under the level, or a point already inside solid,
 * where the BSP point trace reports nothing) is out of the world: it goes back to the player. One trace every 15 ticks while it falls. */
#define GP_GRENADE_LOST_FALL 0.15f    /* wu per tick downward (4.5 wu/s: about a second of free fall) */
#define GP_GRENADE_LOST_DEPTH 60.0f   /* no ground this far below: out of the world (no campaign room is that deep) */
static int grenade_lost(gameplay_t *g, const gameplay_projectile_t *p, const gameplay_world_t *world) {
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
    extern int gameplay_native_client(const gameplay_t *) __attribute__((weak));
    if (mp_match && gameplay_native_client && gameplay_native_client(g)) return 0;
#endif
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
    if (p->owner != -1 || (p->flags & (GP_PF_ATTACHED | GP_PF_AT_REST)) || p->vel[2] > -GP_GRENADE_LOST_FALL || (g->tick + p->serial) % 15u)
        return 0;
    float below[3] = { p->pos[0], p->pos[1], p->pos[2] - GP_GRENADE_LOST_DEPTH };
    return trace(world, p->pos, below, 0.0f) >= 1.0f;
}

/* The last ticks of every player grenade (Dreamcast diagnostics for GRENADE LOST: the cause of the fall is still open). Module state, not saved, 8 samples a slot. */
static gameplay_grenade_sample_t grenade_trail[GP_MAX_PROJECTILES][GP_GRENADE_TRAIL];
static uint8_t grenade_trail_count[GP_MAX_PROJECTILES];
static gameplay_grenade_loss_t grenade_loss;
const gameplay_grenade_loss_t *gameplay_last_grenade_loss(void) { return &grenade_loss; }
static void grenade_trail_push(const gameplay_t *g, const gameplay_projectile_t *p, int hit_kind, unsigned material, unsigned substeps) {
    const int slot = (int)(p - g->projectiles);
    if (slot < 0 || slot >= GP_MAX_PROJECTILES) return;
    gameplay_grenade_sample_t *t = grenade_trail[slot];
    if (grenade_trail_count[slot] == GP_GRENADE_TRAIL) dce_memmove(t, t + 1, (GP_GRENADE_TRAIL - 1) * sizeof(*t));
    else grenade_trail_count[slot]++;
    gameplay_grenade_sample_t *s = &t[grenade_trail_count[slot] - 1];
    dce_memcpy(s->pos, p->pos, sizeof(s->pos)); dce_memcpy(s->vel, p->vel, sizeof(s->vel));
    s->hit_kind = (uint8_t)hit_kind; s->hit_material = (uint8_t)material; s->substeps = (uint8_t)substeps; s->deferred = p->deferred;
}

static void return_grenade(gameplay_t *g, gameplay_projectile_t *p, const gameplay_world_t *world) {
    unsigned type = p->def == grenade_defs[1] ? 1u : 0u;
    const int slot = (int)(p - g->projectiles);
    dce_memset(&grenade_loss, 0, sizeof(grenade_loss));
    grenade_loss.tick = g->tick; grenade_loss.serial = p->serial; grenade_loss.flags = p->flags; grenade_loss.type = (uint8_t)type; grenade_loss.odometer = p->odometer;
    if (slot >= 0 && slot < GP_MAX_PROJECTILES) {
        grenade_loss.count = grenade_trail_count[slot];
        dce_memcpy(grenade_loss.s, grenade_trail[slot], grenade_trail_count[slot] * sizeof(grenade_loss.s[0]));
    }
    uint8_t *count = type ? &g->player.plasma_grenades : &g->player.grenades;
    if (*count < GP_GRENADE_MAX) (*count)++;
    float info[3] = { (float)type, (float)p->hit_material, 0.0f };
    emit(g, world, GP_EVENT_GRENADE_RETURNED, p->def, p->pos, info);
    remove_projectile(g, p);
}

/* One tick of one projectile: projectile_update :665. `budget` is the world traces left this tick; `detonations` the area scans. */
__attribute__((noinline)) static void update_projectile(gameplay_t *g, gameplay_projectile_t *p, const gameplay_world_t *world, unsigned *budget, unsigned *detonations) {
    const wpn_projectile_def_t *d = pdef(p->def);
    if (!d) { p->active = 0; return; }
    dce_memcpy(p->prev, p->pos, sizeof(p->prev));
    p->arming += d->arming_delta;
    p->decel_timer += d->decel_timer_delta;
    /* :685-707 the detonation timer starts at once, after the first bounce or when at rest. "After the first bounce" is a fall through
     * in OpenCE, so it ends up as "when at rest": kept. */
    int running = (d->timer_starts == 1 || d->timer_starts == 2) ? (p->flags & GP_PF_STOPPED) != 0 : 1;
    if (p->flags & (GP_PF_COUNTING | GP_PF_ATTACHED)) running = 1;
    if (running) {
        p->flags |= GP_PF_COUNTING;
        p->timer += p->timer_delta;
        if (p->timer >= 1.0f) p->action = GP_PA_DETONATE;
    }
    if (p->flags & GP_PF_ATTACHED) {
        follow_parent(g, p);
        scream_attached(g, p, world);
    }
    float remaining = 1.0f + (float)p->deferred;   /* a projectile that waited for the trace budget moves the time it missed */
    unsigned collisions = 0;
    int traced = 0, last_kind = HIT_NONE;
    unsigned last_material = 0xFFu;
    while (remaining > 0.0f &&
           (p->action == GP_PA_NONE || (p->action == GP_PA_DETONATE && d->arming_delta != 0.0f && p->arming < 1.0f)) &&
           !(p->flags & (GP_PF_ATTACHED | GP_PF_AT_REST))) {
        if (!traced && *budget == 0) { if (p->deferred < 3) p->deferred++; return; }   /* later: one segment with a trace */
        float t = remaining;   /* the time left this tick, plus the ticks a deferred projectile missed: one segment, one trace */
        step_t step;
        plan_step(g, p, d, t, &step);
        if (collisions >= GP_PROJ_MAX_SUBSTEPS) break;   /* the port's cap: the projectile stays where it is (OpenCE detonates it at 10 collisions) */
        hit_t hit;
        int collided = 0;
        if (p->action != GP_PA_DISAPPEAR) {
            if (!traced) { traced = 1; (*budget)--; }
            if (!(p->flags & GP_PF_SKIP_SET)) {   /* made without the world (gameplay_fire_projectile): taken at its first step, before it has moved */
                const int sv = shooter_vehicle(world, p->owner);
                p->skip_vehicle = (uint8_t)(sv >= 0 && sv < 255 ? sv + 1 : 0);
                p->flags |= GP_PF_SKIP_SET;
            }
            find_hit(g, p->owner, p->ignore, (int)p->skip_vehicle - 1, p->pos, step.to, d->collision_radius, world, 1, 1, &hit);
            collided = hit.kind != HIT_NONE;
        }
        float seg = shz_sqrtf(distance2(p->pos, step.to));
        if (!collided) {
            p->odometer += seg;
            dce_memcpy(p->pos, step.to, sizeof(p->pos));
            dce_memcpy(p->vel, step.new_v, sizeof(p->vel));
            break;
        }
        float used = (seg > 1.0e-9f ? hit.dist / seg : 0.0f) * t, left = t - used;
        remaining -= used;
        step.new_v[2] += d->grav_per_tick2 * gravity_scale * left;   /* :925 give back the gravity and the deceleration of the unused part of the tick */
        if (step.final_speed != 0.0f) {
            float restored = left * d->decel + step.final_speed;
            if (restored > step.speed) restored = step.speed;
            for (int k = 0; k < 3; k++) step.new_v[k] *= restored / step.final_speed;
        }
        last_kind = hit.kind; last_material = hit.material;
        if (hit.normal[2] > 0.3f) p->flags |= GP_PF_COLLIDED_ONCE;
        p->ignore = GP_TARGET_NONE;
        p->odometer += shz_sqrtf(distance2(p->pos, hit.point));
        dce_memcpy(p->pos, hit.point, sizeof(p->pos));
        shz_vec3_t carried = shz_vec3_init(step.new_v[0], step.new_v[1], step.new_v[2]);
        collide(g, p, d, &hit, &carried, world);
        p->vel[0] = carried.x; p->vel[1] = carried.y; p->vel[2] = carried.z;
        collisions++;
        if (p->flags & GP_PF_ATTACHED) break;
    }
    if (p->owner == -1 && d->render_class == WPN_RENDER_GRENADE) grenade_trail_push(g, p, last_kind, last_material, collisions);
    p->deferred = 0;
    if (p->action == GP_PA_NONE && d->render_class == WPN_RENDER_GRENADE && grenade_lost(g, p, world)) {
        return_grenade(g, p, world);
        return;
    }
    if (p->action == GP_PA_DETONATE) {
        if (d->arming_delta != 0.0f && p->arming < 1.0f) return;   /* :1084 it goes off once armed */
        if (*detonations >= GP_MAX_DETONATIONS_PER_TICK) return;   /* the rest wait for the next tick */
        (*detonations)++;
        detonate(g, p, d, world);
        remove_projectile(g, p);
    } else if (p->action == GP_PA_DISAPPEAR) remove_projectile(g, p);
}

__attribute__((noinline)) static void update_projectiles(gameplay_t *g, const gameplay_world_t *world) {
    unsigned budget = GP_PROJ_TRACE_BUDGET, detonations = 0;
    uint64_t late = 0;   /* the ones that waited last tick go first, so no projectile starves */
    for (int i = 0; i < GP_MAX_PROJECTILES; i++) if (g->projectiles[i].active && g->projectiles[i].deferred) late |= 1ull << i;
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < GP_MAX_PROJECTILES; i++) {
            gameplay_projectile_t *p = &g->projectiles[i];
            if (p->active && ((late >> i & 1ull) != 0) == (pass == 0)) {
                const int grenade = p->def == grenade_defs[0] || p->def == grenade_defs[1];   /* the perf overlay's Collision page: a grenade or a round, by definition */
                CP_SET(grenade ? CW_GRENADE : CW_PROJ, (grenade ? CP_ENT_GRENADE0 : CP_ENT_PROJ0) + p->def);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
                extern void gameplay_native_projectile_scope(const gameplay_t *, const gameplay_projectile_t *) __attribute__((weak));
                if (mp_match && gameplay_native_projectile_scope) gameplay_native_projectile_scope(g,p);
#endif
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
                update_projectile(g, p, world, &budget, &detonations);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
                if (mp_match && gameplay_native_projectile_scope) gameplay_native_projectile_scope(g,NULL);
#endif
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
            }
        }
}

int gameplay_throw_grenade(gameplay_t *g, const float eye[3], const float direction[3]) { return gameplay_throw_grenade_power(g, eye, direction, 1.0f); }

#if DCE_MULTIPLAYER
static int throw_grenade_owner(gameplay_t *g, const float eye[3], const float direction[3], float power,
                               int owner, uint8_t *frags, uint8_t *plasmas, uint8_t *selected) {
    if (!valid_pos(eye) || !valid_pos(direction) || !finite_float(power)) return 0;
    unsigned type = *selected < GP_GRENADE_TYPES ? *selected : 0;
    uint8_t *count = type == 0 ? frags : plasmas;
    if (!*count) {
        type ^= 1u; count = type == 0 ? frags : plasmas;
        if (!*count) return 0;
    }
#else
int gameplay_throw_grenade_power(gameplay_t *g, const float eye[3], const float direction[3], float power) {
    if (g->player.dead || !valid_pos(eye) || !valid_pos(direction)) return 0;
    unsigned type = g->player.grenade_type < GP_GRENADE_TYPES ? g->player.grenade_type : 0;
    uint8_t *count = type == 0 ? &g->player.grenades : &g->player.plasma_grenades;
    if (!*count) {   /* the selected type ran out: the other one is thrown if there is one */
        type ^= 1u;
        count = type == 0 ? &g->player.grenades : &g->player.plasma_grenades;
        if (!*count) return 0;
    }
#endif
    float origin[3] = { eye[0], eye[1], eye[2] };
    {   const float flat = shz_vec2_magnitude_sqr(shz_vec2_init(direction[0], direction[1]));
        if (flat > 1e-8f) { const float inv = shz_inv_sqrtf(flat) * GP_GRENADE_RISE; origin[0] -= direction[1] * inv; origin[1] += direction[0] * inv; }   /* cross((0, 0, 1), forward) is (-fy, fx, 0) */
    }
    const wpn_projectile_def_t *d = pdef(grenade_defs[type]);
    int slot = free_projectile_slot(g);
    if (slot < 0 || !d) return 0;
    /* a grenade carries no initial velocity of its own (the thrower gives it): spawn it, then set the throw speed */
#if DCE_MULTIPLAYER
    int made = gameplay_fire_projectile(g, grenade_defs[type], origin, direction, owner, GP_TARGET_NONE);
#else
    int made = gameplay_fire_projectile(g, grenade_defs[type], origin, direction, -1, GP_TARGET_NONE);
#endif
    if (made < 0) return 0;
    float d2 = length2(direction), inv = shz_inv_sqrtf(d2);
    gameplay_projectile_t *p = &g->projectiles[made];
    if ((skull_mask & GP_SKULL_GRENADE) && type == 0) { skull_nades |= 1ull << (unsigned)made; p->arming = 1.0f; }   /* the FRAG only: the plasma grenade, which sticks, stays itself */   /* #473: armed at the throw, the detonation waits for nothing but the first contact (collide) */
    float speed = GP_GRENADE_SPEED;
    if (power < 1.0f) {   /* units.c:11957: velocity * power + aim * random(0.02, 0.046666667) * (1 - power), per tick */
        power = shz_fmaxf(power, 0.0f);
        speed = GP_GRENADE_SPEED * power + (0.02f + aif_unit(&g->rng) * 0.026666667f) * (1.0f - power);
    }
    for (int k = 0; k < 3; k++) p->vel[k] = direction[k] * inv * speed;
    if (!mp_infinite_grenades()) {
        (*count)--;
    }
#if DCE_MULTIPLAYER
    *selected = (uint8_t)type;
    if (!*count && (type == 0 ? *plasmas : *frags)) *selected = (uint8_t)(type ^ 1u);
#else
    g->player.grenade_type = (uint8_t)type;
    if (!*count && (type == 0 ? g->player.plasma_grenades : g->player.grenades)) g->player.grenade_type = (uint8_t)(type ^ 1u);   /* switch on empty */
#endif
    return 1;
}

#if DCE_MULTIPLAYER
int gameplay_throw_grenade_power(gameplay_t *g, const float eye[3], const float direction[3], float power) {
    if (!g || g->player.dead) return 0;
    return throw_grenade_owner(g, eye, direction, power, -1, &g->player.grenades, &g->player.plasma_grenades, &g->player.grenade_type);
}

int gameplay_mp_human_throw(gameplay_t *g, int owner, const float eye[3], const float direction[3], float power,
                            uint8_t *frags, uint8_t *plasmas, uint8_t *selected) {
    if (!g || !mp_match || owner < 0 || owner >= GP_MAX_ACTORS || !frags || !plasmas || !selected ||
            *frags > GP_GRENADE_MAX || *plasmas > GP_GRENADE_MAX || *selected >= GP_GRENADE_TYPES) return 0;
    const gameplay_actor_t *a = &g->actors[owner];
    if (!a->occupied || a->state == GP_DEAD || !(a->ai_flags & GP_AI_REMOTE_HUMAN)) return 0;
    return throw_grenade_owner(g, eye, direction, power, owner, frags, plasmas, selected);
}

/* A bot's grenade of `type` (0 frag, 1 plasma) at the release (units.c:11884-11994
 * unit_throw_grenade_release). It flies at the unit's grenade velocity (10 wu/s,
 * GP_GRENADE_SPEED) on the low arc to `to` (projectiles.c:1898 projectile_aim), or straight
 * at it when that speed does not reach. The owner is the bot's slot. Returns 1 when thrown. */
int gameplay_mp_bot_throw(gameplay_t *g, int slot, const float origin[3], const float to[3],
                          unsigned type) {
    if (type >= GP_GRENADE_TYPES)
        return 0;
    const wpn_projectile_def_t *d = pdef(grenade_defs[type]);
    if (!d || slot < 0 || slot >= GP_MAX_ACTORS || !valid_pos(origin) || !valid_pos(to)) return 0;
    float v[3];
    if (!grenade_arc(origin, to, GP_GRENADE_SPEED, d->grav_per_tick2 * gravity_scale, v)) {
        const float dir[3] = { to[0] - origin[0], to[1] - origin[1], to[2] - origin[2] }, l2 = length2(dir);
        if (l2 < 1e-8f) return 0;
        const float k = shz_inv_sqrtf(l2) * GP_GRENADE_SPEED;
        for (int i = 0; i < 3; i++) v[i] = dir[i] * k;
    }
    const int made = gameplay_fire_projectile(g, grenade_defs[type], origin, v, slot,
                                              GP_TARGET_NONE);
    if (made < 0) return 0;
    for (int i = 0; i < 3; i++) g->projectiles[made].vel[i] = v[i];
    return 1;
}

int gameplay_mp_dangers(const gameplay_t *g, gameplay_danger_t *out, int max) {
    int n = 0;
    for (int i = 0; i < GP_MAX_PROJECTILES && n < max; i++) {
        const gameplay_projectile_t *p = &g->projectiles[i];
        if (!p->active || (p->def != grenade_defs[0] && p->def != grenade_defs[1])) continue;
        const wpn_projectile_def_t *d = pdef(p->def);
        if (!d || !(d->area_cutoff > 0.0f)) continue;
        gameplay_danger_t *o = &out[n++];
        dce_memcpy(o->pos, p->pos, sizeof(o->pos)); dce_memcpy(o->vel, p->vel, sizeof(o->vel));
        o->radius = d->area_cutoff;
        o->attached = (p->flags & GP_PF_ATTACHED) ? p->attached : GP_TARGET_NONE;
        o->id = (uint16_t)(p->serial % 65535u + 1u);   /* one per spawn, 1..65535 */
    }
    return n;
}
#endif

int gameplay_switch_grenade(gameplay_t *g) {
    unsigned other = (g->player.grenade_type ^ 1u) & 1u;
    unsigned have = other == 0 ? g->player.grenades : g->player.plasma_grenades;
    if (!have) return 0;
    g->player.grenade_type = (uint8_t)other;
    return 1;
}

/* #140 units.c:5657-5706 (campaign: game_engine_running is false, so the plain 1/120 a tick): a camouflaged unit's active_camouflage climbs to 1, an uncamouflaged one
 * falls to 0; the bit goes at death (units.c:2815: a dead stealth Elite fades in over 4 s). The super amount (:5708-5724) is not kept: nothing in the port reads it. Dormant: not updated. */
static inline void camo_tick(gameplay_t *g, const gameplay_actor_t *a, int i) {
#if GP_ACTOR_CAMO
    if (a->state == GP_DEAD) g->actor_camo_on[i] &= (uint8_t)~GP_CAMO_ACTIVE;
    if (g->actor_camo_on[i] & GP_CAMO_ACTIVE) g->actor_camo[i] = shz_fminf(g->actor_camo[i] + 1.0f / 120.0f, 1.0f);
    else if (g->actor_camo[i] > 0.0f) g->actor_camo[i] = shz_fmaxf(g->actor_camo[i] - 1.0f / 120.0f, 0.0f);
#else
    (void)g; (void)a; (void)i;
#endif
}

/* The sighting memory of one living actor, once per tick, and its last_seen countdown. An actor perceives an enemy while last_seen > 0
 * (sense() and being shot refresh it to 2 s). The tick that starts perceiving after not doing so raises GP_EVENT_ACTOR_SIGHTED
 * (actor_stimulus.c:1040 actor_stimulus_prop_sighted): sighted_enemy for the first enemy the actor ever saw, found_enemy for one seen again
 * once out of sight GP_SIGHT_LOST_TICKS (ai_communication.c:6054 enemy_status_enabled[2]); a short loss raises nothing. The Dreamcast port has
 * no prop memory, so every enemy counts as the same prop (docs/archive/audio/AUDIO.md, Vocals). */
__attribute__((noinline)) static void track_sight(gameplay_t *g, gameplay_actor_t *a, const gameplay_world_t *world) {
    if (a->last_seen > 0.0f) {
        if (!a->sighted) {
            a->sighted = 1;
            if (!a->seen_ever || a->unseen >= GP_SIGHT_LOST_TICKS) {
                float info[3] = { a->seen_ever ? (float)GP_SIGHT_AGAIN : (float)GP_SIGHT_FIRST, a->seen_ever ? (float)a->unseen : 65535.0f, 0.0f };
                emit(g, world, GP_EVENT_ACTOR_SIGHTED, a->id, a->pos, info);
            }
            a->seen_ever = 1;
        }
        a->unseen = 0;
        a->last_seen -= actor_bombard_range(a, (int)(a - g->actors)) > 0.0f ? GP_STEP * 0.2f : GP_STEP;   /* the 2 s memory x5: see actor_bombard_range */
        if (a->last_seen <= 0.0f) { a->sighted = 0; a->unseen = 60; }   /* the two seconds of memory that just ran down */
    } else if (a->sighted) { a->sighted = 0; a->unseen = 60; }   /* the target was dropped (gameplay_suspend_actor) */
    else if (a->seen_ever && a->unseen < 0xFFFEu) a->unseen++;
}

/* The player's velocity per tick from the feet of two updates (the shots at the player lead it, actor_combat.c:2196): low-passed and
 * clamped, a teleport (a checkpoint, a cutscene) must not aim a whole burst at nothing. */
static void track_player_velocity(gameplay_t *g, const float previous[3], float dt) {
    float v[3], scale = 1.0f / (dt * 30.0f), m2 = 0.0f;
    for (int k = 0; k < 3; k++) { v[k] = (g->player_pos[k] - previous[k]) * scale; m2 += v[k] * v[k]; }
    if (m2 > 0.2f * 0.2f) { float s = 0.2f * shz_inv_sqrtf(m2); for (int k = 0; k < 3; k++) v[k] *= s; }
    for (int k = 0; k < 3; k++) g->player_vel[k] = shz_lerpf(g->player_vel[k], v[k], 0.5f);
}

/* damage.c:2096-2142 object_damage_update, the shield half, for the player: after the stun the shield gains the cyborg's recharge velocity
 * (1/120 of its maximum a tick) x the friend recharge row (:2084-2089); the stun counts down only while the shield is below full. */
static void tick_player_shield(gameplay_t *g) {
    gameplay_player_t *p = &g->player;
    float body, shield;
    if (p->shield_damage_timer >= 0) {   /* damage.c:2165-2183: ++timer, current_shield_damage -= 1/60, floor 0, the timer ends at 0 */
        if (p->shield_damage_timer < INT16_MAX) p->shield_damage_timer++;
        p->shield_damage -= GP_DAMAGE_DECAY;
        if (p->shield_damage <= 0.0f) { p->shield_damage = 0.0f; p->shield_damage_timer = -1; }
    }
    player_pools(g, 0, &body, &shield);
    /* units.c :5621-5670: the camo value climbs 1/120 a tick while the powerup runs and falls 1/120 after; players.c :2336 counts the powerup down */
    if (p->dead) { p->camo_ticks = 0; p->over_charging = 0; }
    if (p->stun_ticks) { p->stun_ticks--; if (!p->stun_ticks) p->body_stun = 0.0f; }   /* units.c :5692 */
    if (p->dead) { p->stun_ticks = 0; p->body_stun = 0.0f; }
#if DCE_MULTIPLAYER
    if (p->camo_ticks) { p->camo_ticks--; mp_camo_grow(&p->camo, &p->camo_cause, p->camo_regrowth); }   /* F15.k: units.c:5663-5701, the regrowth of the weapon in hand after a shot (src/mp_camo.h) */
#else
    if (p->camo_ticks) { p->camo_ticks--; p->camo += 1.0f / 120.0f; p->camo = shz_fminf(p->camo, 1.0f); }
#endif
    else if (p->camo > 0.0f) { p->camo -= 1.0f / 120.0f; p->camo = shz_fmaxf(p->camo, 0.0f); }
    if (p->dead) p->shield = shz_fminf(p->shield, 100.0f);
    if (!p->dead && shield > 0.0f && p->over_charging) {   /* damage.c :2043-2058 +1/30 a tick up to 3.0 */
        p->shield += 100.0f / 30.0f;
        if (p->shield >= GP_OVERSHIELD_MAX) { p->shield = GP_OVERSHIELD_MAX; p->over_charging = 0; }
    } else if (!p->dead && p->shield > 100.0f && overshield_decays) {   /* :2063-2075 the extra decays 0.00074074 of the maximum a tick (only with a game engine) */
        p->shield -= 100.0f * 0.00074074074f;
        p->shield = shz_fmaxf(p->shield, 100.0f);
    } else if (!p->dead && shield > 0.0f && p->shield < 100.0f) {
        if (p->shield_stun && !player_shield_rush) p->shield_stun--;
        else {   /* the held skull's shield rush: no stun wait, twice the recharge (gameplay_set_player_held_item) */
            const wpn_body_t *c = tables_on() ? wpn_player_body() : NULL;
            if (player_shield_rush) p->shield_stun = 0;
            p->shield += SHIELD_RECHARGE(c, GP_LEGACY_RECHARGE) * team_row(g, WPN_DIFF_ENEMY_RECHARGE, 0) * 100.0f * (player_shield_rush ? 2.0f : 1.0f);
            p->shield = shz_fminf(p->shield, 100.0f);
        }
    }
    p->hurt_delay = (float)p->shield_stun * GP_STEP;   /* seconds, for the HUD's shield-charging test */
#if WPN_H2_KINDS
    if (!p->dead) p->health = body_regen(GP_MAX_ACTORS, p->health, 100.0f, team_row(g, WPN_DIFF_ENEMY_RECHARGE, 0));
#endif
}

/* One living actor's per-tick vitality: the moving memory, the late variant link, the shield recharge (the same rule as the player's,
 * with the enemy or friend recharge row of its team). A variant tag set after the spawn and never linked is linked here. */
static void tick_actor_vitality(gameplay_t *g, gameplay_actor_t *a, int slot) {
    if (a->moving && !--a->moving) a->vel[0] = a->vel[1] = a->vel[2] = 0.0f;
    if (a->vlink == GP_VLINK_UNSET && a->variant_tag != GP_INVALID_ID) gameplay_set_actor_variant_tag(g, slot, a->variant_tag);
#if WPN_H2_KINDS
    if (a->state != GP_DEAD) a->health = body_regen(slot, a->health, a->max_body, team_row(g, WPN_DIFF_ENEMY_RECHARGE, enemy_of_player(g, a->faction)));
#endif
    if (a->vlink != GP_VLINK_LINKED || !(a->max_shield > 0.0f) || a->shield >= a->max_shield) return;
    if (a->shield_stun) { a->shield_stun--; return; }
    const wpn_body_t *b = actor_body(a);
    if (!b) return;
    a->shield += ACTOR_SHIELD_RECHARGE(b) * team_row(g, WPN_DIFF_ENEMY_RECHARGE, enemy_of_player(g, a->faction)) * a->max_shield;
    a->shield = shz_fminf(a->shield, a->max_shield);
}

/* ---- actor dormancy outside the player's PVS (PERF_PLAN phase 7), OpenCE re-verified 2026-10-19 ----
 * encounters.c:2301-2305 encounters_update calls encounters_test_activation once a second (time % TICKS_PER_SECOND); :4112 hands the players'
 * combined PVS to encounter_compute_activation_cluster_bit_vector, which sets each encounter actor's dormant_desire = its unit's cluster is not
 * in that PVS (:704-716, :778; an unknown cluster leaves the desire TRUE). actors.c:3972-4034 actor_general_update, every tick: no desire or
 * force_active (ai_force_active: encounter->force_active) -> actor_set_dormant(FALSE); else an awake actor that may sleep counts
 * become_dormant_timer and sleeps at 60. It may not sleep while its target prop is the player, an enemy, alive and acknowledged (:3991-4003;
 * the port: the target is the player and still perceived) [the transitory-action and path-destination exceptions, :3987, :4006-4025, have no
 * port state: not modelled]. actor_set_dormant (:2978-3043) resets the timer only when the actor wakes. A dormant actor skips
 * actor_action_control .. actor_unit_control (actors.c:4217-4236: no movement, no firing), its perception refresh (actor_perception.c:6178), and
 * its unit is deactivated (object_deactivate, :3030): objects.c:4662-4680 updates active objects only, so no damage decay or shield recharge.
 * Dreamcast: a cluster the port cannot find counts as visible (coarse_vis returns 1), so an actor whose feet probe lands in solid never sleeps;
 * squad disable_dormant (encounters.c:776) is not in ai.bin. */
#define GP_DORMANT_TICKS 60     /* actors.c:4030 */
#define GP_DORMANT_REFRESH 30   /* encounters.c:2301 TICKS_PER_SECOND */
/* ENEMY SLEEP (Halo: DCE DEPARTURE, 2026-10-27, docs/PERF_NOTES.md): OpenCE's desire is the PVS alone; the Dreamcast adds distance for the player's enemies:
 * past awake_range from the player an idle one wants to sleep too, so a big open map's far encounters stop thinking. Idle: no target (a far fight with allies goes on: 1:1
 * gameplay), not seated (a crew follows its vehicle), no goal (a squad the script migrates keeps walking, as OpenCE wakes an actor that starts a move, actor_moving.c:574).
 * The OpenCE rules on top stay (it may not sleep while fighting the player, damage wakes it, force active never sleeps). */
static float awake_range;
void gameplay_set_awake_range(float wu) { awake_range = finite_float(wu) && wu > 0.0f ? wu : 0.0f; }
static int freeze_ai;   /* DEBUG TOOLS > FREEZE AI (level.c, dev images): every actor dormant, whatever wakes it */
void gameplay_set_freeze_ai(int on) { freeze_ai = on != 0; }
/* The same state changes as the pickups (GP_PICKUP_CAMO: camo_ticks = GP_CAMO_TICKS; GP_PICKUP_SHIELD: over_charging, a shield of at least 1, no stun), with the
 * pickups' gates left out: the debug give works at any shield level. */
float gameplay_camo_view_alpha(unsigned camo_ticks, float minimum) {
    if (!camo_ticks) return 1.0f;
    const float left = camo_ticks >= GP_CAMO_TICKS ? 1.0f : (float)camo_ticks / (float)GP_CAMO_TICKS;   /* 1 at the pickup, 0 as it runs out */
    return shz_lerpf(1.0f, minimum, left);
}
void gameplay_debug_give(gameplay_t *g, int shield, int camo) {
    if (camo) g->player.camo_ticks = GP_CAMO_TICKS;
    if (shield) {
        g->player.over_charging = 1;
        if (g->player.shield <= 0.0f) g->player.shield = 1.0f;
        g->player.shield_stun = 0;
    }
}
static void tick_dormancy(gameplay_t *g, gameplay_actor_t *a, int slot, const gameplay_world_t *world) {
    if (freeze_ai && !(a->ai_flags & GP_AI_FORCE_ACTIVE)) { a->dormant = 1; a->state = GP_IDLE; return; }   /* a script's force active actor keeps running */
    if (!world || !world->coarse_vis) { a->dormant_desire = 0; gameplay_actor_wake(a); return; }   /* no PVS gate: never dormant */
    if (g->tick % GP_DORMANT_REFRESH == 0)
        a->dormant_desire = !world->coarse_vis(world->user, -2, slot) ||
                            (awake_range > 0.0f && enemy_of_player(g, a->faction) && a->target == -2 && !a->goal_valid && !(a->ai_flags & GP_AI_SEATED) &&
                             distance2(a->pos, g->player_pos) > awake_range * awake_range);
    if (!a->dormant_desire || (a->ai_flags & (GP_AI_FORCE_ACTIVE | GP_AI_BRAINDEAD))) { gameplay_actor_wake(a); return; }   /* braindead: actors.c:3456 */
    if (a->dormant) return;
    if (a->target == -1 && a->last_seen > 0.0f && !g->player.dead) return;   /* it is fighting the player: it may not sleep (the timer keeps its count) */
    if (++a->dormant_ticks >= GP_DORMANT_TICKS) { a->dormant = 1; a->state = GP_IDLE; }   /* no unit control while dormant */
}

#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
extern void gameplay_native_tick_boundary(const gameplay_t *, unsigned, unsigned,
                                           uint32_t, uint32_t) __attribute__((weak));
/* Observation only; no callback pointer, clock, heap or game state allocation. */
static void native_tick_boundary(const gameplay_t *g, unsigned phase, unsigned kind) {
    if (gameplay_native_tick_boundary) {
        const uint32_t pre = phase == GP_NATIVE_TICK_BEFORE ? g->tick : g->tick - 1u;
        gameplay_native_tick_boundary(g, phase, kind, pre, pre + 1u);
    }
}
#endif

#if !DCE_MULTIPLAYER
/* F-AI-RATE-TIER: who may walk at a lower rate: a living enemy of the player that walks freely. Not the aimed one (level.c's pin, #458), a rider, a command list unit, a braindead one, a flyer, one
 * in a melee, one that pushed against something (blocked), one asleep. Everything else, and everything inside actor_rate.h AR_NEAR_WU, walks every tick. */
static int rate_eligible(const gameplay_t *g, const gameplay_actor_t *a, int slot) {
    return slot != gp_rate_pin && hostile(g, a->faction, GP_PLAYER_FACTION) && !hovers(a->kind) && !(a->ai_flags & (GP_AI_SEATED | GP_AI_OBEY | GP_AI_BRAINDEAD)) &&
           a->melee_state == GP_MELEE_NONE && a->blocked < 2u && !a->dormant;
}
int gameplay_actor_draw_pose(const gameplay_t *g, int slot, float frac, float pos[3], float *yaw) {
    if (!gp_rate_on || slot < 0 || slot >= GP_MAX_ACTORS) return 0;
    const gameplay_actor_t *a = &g->actors[slot];
    if (!a->occupied || a->state == GP_DEAD) return 0;
    return ar_draw_pose(&gp_rate[slot], a->pos, g->tick, frac, pos, yaw);
}
#else
int gameplay_actor_draw_pose(const gameplay_t *g, int slot, float frac, float pos[3], float *yaw) { (void)g; (void)slot; (void)frac; (void)pos; (void)yaw; return 0; }
#endif

void gameplay_update(gameplay_t *g, float dt, const float feet[3], const gameplay_world_t *world) {
    unstick_budget = 0;   /* #256: the escapes decided this tick */
    if (!valid_pos(feet) || !finite_float(dt) || dt <= 0.0f) return;
    float previous[3] = { g->player_pos[0], g->player_pos[1], g->player_pos[2] };
    CP_PUSH(CW_OTHER, CP_ENT_NONE);
    dce_memcpy(g->player_pos, feet, sizeof(g->player_pos));
    const unsigned cap = gameplay_step_cap < 1u ? 1u : gameplay_step_cap > GP_MAX_STEPS ? GP_MAX_STEPS : gameplay_step_cap;
    if (dt > GP_STEP * cap) { g->dropped_ticks++; dt = GP_STEP * cap; }
    if (g->tick) track_player_velocity(g, previous, dt);
    g->accumulator += dt;
    unsigned steps = 0;
    while (g->accumulator + 0.000001f >= GP_STEP && steps++ < cap) {
        if (gameplay_tick_hook) gameplay_tick_hook(steps - 1u, 0);
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
        native_tick_boundary(g, GP_NATIVE_TICK_BEFORE, GP_NATIVE_TICK_SIMULATION);
#endif
        g->accumulator -= GP_STEP;
        if (g->accumulator < 0.0f) g->accumulator = 0.0f;
        g->tick++;
        gameplay_player_t *p = &g->player;
        if (p->damage_flash > 0.0f) p->damage_flash -= GP_STEP;
        tick_player_shield(g);
        allegiance_tick(g);
        for (int i = 0; i < GP_MAX_ACTORS; i++) {
            gameplay_actor_t *a = &g->actors[i];
            if (!a->occupied) continue;
            CP_SET(CW_ACTOR0 + a->kind, i);
            if (a->state == GP_DEAD) { a->death_age += GP_STEP; camo_tick(g, a, i); destroyed_after_dying(g, a, i, world); continue; }
            tick_dormancy(g, a, i, world);
            if (!a->dormant) {
                camo_tick(g, a, i);
                tick_damage(a);
                tick_actor_vitality(g, a, i);
            } else if (a->moving && !--a->moving) a->vel[0] = a->vel[1] = a->vel[2] = 0.0f;   /* dormant: the object is not updated (no decay, no recharge) */
            a->cooldown -= GP_STEP;
            if (a->flash > 0.0f) a->flash -= GP_STEP;
            if (a->hurt > 0.0f) a->hurt -= GP_STEP;
            if (!a->dormant) track_sight(g, a, world);   /* perception is frozen while dormant (actor_perception.c:6178) */
            if (!a->dormant) { defensive_crouch_update(g, a); berserk_update(g, a, i); }   /* J2a / H2: actor_emotion_update runs every tick (actors.c:4212-4234) */
        }
        for (int n = 0; n < GP_SENSE_BUDGET; n++) {
            gameplay_actor_t *a = &g->actors[g->sense_cursor];
            g->sense_cursor = (g->sense_cursor + 1) % GP_MAX_ACTORS;
            if (a->occupied && a->state != GP_DEAD && !a->dormant) { CP_SET(CW_ACTOR0 + a->kind, (int)(a - g->actors)); sense(g, a, world); }
        }
        for (int i = 0; i < GP_MAX_ACTORS; i++) {
            gameplay_actor_t *a = &g->actors[i];
            if (a->occupied && a->state == GP_DEAD && g->gren[i].wind) grenade_premature(g, a, i);   /* #385 v2: killed mid wind-up, the grenade leaves the hand (OpenCE :5992-6001) */
            if (!a->occupied || a->state == GP_DEAD || a->dormant) continue;   /* actors.c:4217: no movement or combat while dormant */
            if (g->dive[i].kind) { dive_update(g, a, i, world); continue; }   /* the dive clip owns the body: its root motion only, no step of its own, no shot, no throw, and no melee (a charge would start under the clip: the animation is busy, actor_move_animation_busy) */
            CP_SET(CW_MELEE, i);
            melee_update(g, a, i, world);
            if (a->state == GP_DEAD) continue;                /* the carrier's blow killed it */
            if (a->melee_state == GP_MELEE_SWING) continue;   /* the swing animation owns the body: no movement under its own control, no shot */
            CP_SET(CW_ACTOR0 + a->kind, i);
            actor_knock(g, a, i, world);
            CP_SET(CW_GRENADE, i);
            if (grenade_update(g, a, i, world)) continue;     /* a throw in its wind-up: no step, no shot (units.c unit_throw_grenade_begin stops the weapon) */
            CP_SET(CW_ACTOR0 + a->kind, i);
            int due = (unsigned)i % GP_MOVE_GROUPS == g->tick % GP_MOVE_GROUPS;
            gp_cur_n = gp_move_groups;
#if !DCE_MULTIPLAYER
            const int rate = gp_rate_on && gp_move_groups == 1u;   /* F-AI-RATE-TIER: this enemy's band decides whether it steps now and how many ticks the step covers */
            if (rate) due = ar_tick(&gp_rate[i], rate_eligible(g, a, i), distance2(a->pos, g->player_pos), g->tick, (unsigned)i, &gp_cur_n);
#endif
            if (due) move_actor(g, a, world);
            gp_cur_n = 1u;
            attack(g, a, i, world);
#if !DCE_MULTIPLAYER
            if (rate && due) ar_key(&gp_rate[i], a->pos, a->yaw, g->tick);   /* the step's state after the whole tick of this actor */
#endif
        }
        CP_SET(CW_OTHER, CP_ENT_NONE);
        update_projectiles(g, world);
        if (gameplay_tick_hook) gameplay_tick_hook(steps - 1u, 1);
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
        native_tick_boundary(g, GP_NATIVE_TICK_AFTER, GP_NATIVE_TICK_SIMULATION);
#endif
    }
    CP_POP();
}

#if DCE_MULTIPLAYER
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
#if defined(DCE_OPENCE) && DCE_OPENCE
void gameplay_native_forget_body(gameplay_t *g,int body) {
    if (!g || body < -1 || body>=GP_MAX_ACTORS) return;
    /* network_objects.c:2155-2225 deletes the object and its attached
     * children. This is not damage-driven object_destroy's detach lifecycle. */
    for (unsigned i=0;i<GP_MAX_PROJECTILES;i++) {
        gameplay_projectile_t *p=&g->projectiles[i];
        if (!p->active) continue;
        if ((p->flags&GP_PF_ATTACHED) && p->attached==body) {p->active=0;continue;}
        if (p->owner==body) p->owner=GP_TARGET_NONE;
        if (p->ignore==body) p->ignore=GP_TARGET_NONE;
        if (p->target==body) p->target=GP_TARGET_NONE;
    }
}
int gameplay_native_kill_fallback(gameplay_t *g,int body,const gameplay_world_t *world) {
    if (!g || !world || body < -1 || body>=GP_MAX_ACTORS) return -1;
    if (body==-1) {
        if (g->player.dead) return 0;
        g->player.health=g->player.shield=0;g->player.dead=1;
        emit(g,world,GP_EVENT_PLAYER_DEAD,GP_INVALID_ID,g->player_pos,g->player_pos);
    } else {
        gameplay_actor_t *a=&g->actors[body];
        if (!a->occupied || a->state==GP_DEAD) return 0;
        a->health=a->shield=0;a->state=GP_DEAD;a->target=GP_TARGET_NONE;
        record_death(a,NULL,1);
        emit(g,world,GP_EVENT_ACTOR_DEAD,a->id,a->pos,a->pos);
    }
    return 1;
}
int gameplay_native_replay(gameplay_t *g,const gameplay_native_replay_t *r,const gameplay_world_t *world) {
    if (!g || !r || !r->definition || !world || !valid_pos(r->origin) || !valid_pos(r->epicenter) ||
        !valid_pos(r->hit.dir) || !finite_float(r->scale) || r->scale<0.0f ||
        !finite_float(r->total) || !finite_float(r->body_damage) || !finite_float(r->shield_damage) ||
        r->target < -1 || r->target>=GP_MAX_ACTORS || r->kind>GP_NATIVE_REPLAY_KILL) return -1;
    gameplay_actor_t *a=r->target>=0?&g->actors[r->target]:NULL;
    if (a && !a->occupied) return 0;
    if (r->kind==GP_NATIVE_REPLAY_EFFECT) {
        if (a) return 0;
        g->player.damage_flash=0.5f;
        dce_memcpy(g->player.hit_source,r->origin,12);
        g->player.hit_ownerless=r->owner==GP_TARGET_NONE;
        g->player.hit_serial++;
        emit_player_hurt(g,world,GP_INVALID_ID,r->scale);
        return 1;
    }
    if (a?a->state==GP_DEAD:g->player.dead) return 0;
    dmg_t damage={.amount=r->total>0.0f?r->total:1.0f,.attacker=r->owner,
        .attacker_faction=(uint8_t)(r->owner==-1?GP_PLAYER_FACTION:
            r->owner>=0 && r->owner<GP_MAX_ACTORS?g->actors[r->owner].faction:GP_NEUTRAL),
        .def=r->definition,.dir=r->hit.dir,.point=r->origin,.point_z=r->origin[2],.has_z=1,
        .scale=r->scale,.area=(r->damage_flags&1)!=0,.weapon=(r->damage_flags&8)!=0,
        .bypass=(r->damage_flags&32)!=0,.native_authorized=1,.native_kill=1};
    if (r->kind==GP_NATIVE_REPLAY_KILL) {
        cause_damage(g,r->target,&damage,&r->hit,r->epicenter,GP_INVALID_ID,world);
        return a?a->state==GP_DEAD:g->player.dead;
    }
    /* damage.c:2744 and network_damage.c:2710: strip depletion/instant-kill;
     * health/shield and their damage accumulators arrive only in kind2. */
    if (r->definition->instantaneous_acceleration>0.0f) {
        float *into=a?g->knock_actor[r->target]:g->player.knock;
        human_damage_knock(into,a?a->pos:g->player_pos,r->epicenter,&damage,
            r->definition,1,a?1.0f/30.0f:1.0f);
        if (a) emit(g,world,GP_EVENT_HUMAN_IMPULSE,a->id,a->pos,into);
    }
    if (!a) {
        const float inc=r->definition->stun*r->scale;
        const float maximum=shz_clampf(r->definition->maximum_stun*r->scale,0.0f,1.0f);
        if (inc>0.0f) {
            g->player.body_stun=shz_fminf(maximum,g->player.body_stun+inc);
            unsigned lo=(unsigned)(stun_min_seconds*30.0f),hi=(unsigned)(stun_max_seconds*30.0f);
            unsigned ticks=g->player.stun_ticks>lo?g->player.stun_ticks:lo;
            ticks+=(unsigned)(r->definition->stun_time*30.0f);
            g->player.stun_ticks=(uint16_t)(ticks>hi?hi:ticks);
        }
        if (g->player.camo_ticks) g->player.camo=shz_fmaxf(0.0f,g->player.camo-r->definition->camo_damage);
    } else {
        gameplay_hit_t hit=r->hit;
        hit.flags&=(uint8_t)~GP_HITF_KILLED_INSTANTLY;
        if (r->damage_flags&16u) hit.flags|=GP_HITF_SILENT;
        if (r->aftermath_flags&128u) hit.flags|=GP_HITF_FORCE_HARD;
        a->hurt=0.2f;
        const float reaction[3]={r->definition->stun*r->scale,r->definition->maximum_stun*r->scale,r->definition->stun_time};
        if (reaction[0]>0.0f) emit(g,world,GP_EVENT_HUMAN_STUN,a->id,a->pos,reaction);
        if (r->body_damage>0.0f || r->shield_damage>0.0f) emit_hurt(g,a,r->body_damage,&hit,world);
        classify_ping(g,a,&hit,(r->aftermath_flags&8u)!=0,world);
    }
    return 1;
}
int gameplay_update_native_tick(gameplay_t *g, uint32_t pre_tick, const gameplay_world_t *world) {
    if (!g || !world || g->tick!=pre_tick) return 0;
    if (g->player.dead || (g->player.stun_ticks && !--g->player.stun_ticks)) {
        g->player.stun_ticks=0; g->player.body_stun=0.0f;
    }
    if (g->player.damage_flash>0.0f) g->player.damage_flash=shz_fmaxf(g->player.damage_flash-GP_STEP,0.0f);
    for (unsigned i=0;i<GP_MAX_ACTORS;i++) {
        gameplay_actor_t *a=&g->actors[i];
        if (!a->occupied) continue;
        if (a->state==GP_DEAD) a->death_age+=GP_STEP;
        if (a->flash>0.0f) a->flash=shz_fmaxf(a->flash-GP_STEP,0.0f);
        if (a->hurt>0.0f) a->hurt=shz_fmaxf(a->hurt-GP_STEP,0.0f);
    }
    update_projectiles(g,world);
    return 1;
}
#endif
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
/* OpenCE damage.c:159-166 does not run client shield simulation; distributed
 * clients advance presentation independently of received game/rules state.
 * Keep this separate from gameplay_update so no combat callback slips through. */
void gameplay_guest_own_body(gameplay_t *g, float dt, const float feet[3]) {
    if (g->player.dead || !valid_pos(feet) || !finite_float(dt) || dt <= 0.0f) return;
    const float previous[3] = { g->player_pos[0], g->player_pos[1], g->player_pos[2] };
    dce_memcpy(g->player_pos, feet, sizeof(g->player_pos));
    if (dt > GP_STEP * GP_MAX_STEPS) dt = GP_STEP * GP_MAX_STEPS;
    if (g->tick) track_player_velocity(g, previous, dt);
}

void gameplay_update_guest(gameplay_t *g, float dt) {
    if (!finite_float(dt) || dt <= 0.0f) return;
    if (dt > GP_STEP * GP_MAX_STEPS) { g->dropped_ticks++; dt = GP_STEP * GP_MAX_STEPS; }
    g->accumulator += dt;
    unsigned steps = 0;
    while (g->accumulator + 0.000001f >= GP_STEP && steps++ < GP_MAX_STEPS) {
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
        native_tick_boundary(g, GP_NATIVE_TICK_BEFORE, GP_NATIVE_TICK_PRESENTATION);
#endif
        g->accumulator -= GP_STEP;
        if (g->accumulator < 0.0f) g->accumulator = 0.0f;
        g->tick++;
        /* The host owns harm; the guest only ages an already accepted reaction. */
        if (g->player.dead || (g->player.stun_ticks && !--g->player.stun_ticks)) {
            g->player.stun_ticks = 0; g->player.body_stun = 0.0f;
        }
        if (g->player.damage_flash > 0.0f) g->player.damage_flash = shz_fmaxf(g->player.damage_flash - GP_STEP, 0.0f);
        for (unsigned i = 0; i < GP_MAX_ACTORS; i++) {
            gameplay_actor_t *a = &g->actors[i];
            if (!a->occupied) continue;
            if (a->state == GP_DEAD) a->death_age += GP_STEP;
            if (a->flash > 0.0f) a->flash = shz_fmaxf(a->flash - GP_STEP, 0.0f);
            if (a->hurt > 0.0f) a->hurt = shz_fmaxf(a->hurt - GP_STEP, 0.0f);
        }
#if DCE_MULTIPLAYER && defined(DCE_OPENCE) && DCE_OPENCE
        native_tick_boundary(g, GP_NATIVE_TICK_AFTER, GP_NATIVE_TICK_PRESENTATION);
#endif
    }
}
#endif

static int is_weapon_pickup(unsigned kind) { return kind >= GP_PICKUP_WEAPON && kind < GP_PICKUP_AMMO; }

static int spawn_pickup(gameplay_t *g, uint32_t id, uint32_t model_tag, unsigned kind, unsigned amount,
                        unsigned loaded, unsigned age_q, const float pos[3]) {
    if (id == GP_INVALID_ID || kind >= GP_PICKUP_KINDS || !valid_pos(pos)) return GP_SPAWN_INVALID;
    if (is_weapon_pickup(kind)) amount += 1;   /* reserve + 1: a weapon without spare rounds is still there */
    else if (!amount) return GP_SPAWN_INVALID;
    int slot = -1, record = -1;
    for (int i = 0; i < GP_MAX_PICKUPS; i++) {
        if (g->pickups[i].occupied && g->pickups[i].id == id) return i;
        if (!g->pickups[i].occupied && slot < 0) slot = i;
    }
    for (int i = 0; i < g->pickup_save_count; i++)
        if (g->pickup_save[i].id == id) { record = i; break; }
    if (record >= 0 && !g->pickup_save[record].remaining) return GP_SPAWN_DEAD;
    if (record < 0 && g->pickup_save_count == GP_MAX_PICKUP_SAVE) return GP_SPAWN_FULL;
    if (record < 0) {
        record = g->pickup_save_count++;
        g->pickup_save[record].id = id;
        g->pickup_save[record].remaining = amount > 65535 ? 65535 : (uint16_t)amount;
        g->pickup_save[record].model_tag = model_tag;
        g->pickup_save[record].kind = (uint8_t)kind;
        g->pickup_save[record].loaded = (uint16_t)loaded;
        g->pickup_save[record].age_q = (uint8_t)age_q;
        dce_memcpy(g->pickup_save[record].pos, pos, sizeof(g->pickup_save[record].pos));
    }
    if (slot < 0) return GP_SPAWN_FULL; /* Keep drop history until a resident slot is available. */
    gameplay_pickup_t *p = &g->pickups[slot];
    p->id = id; p->model_tag = model_tag; p->occupied = 1; p->kind = (uint8_t)kind;
    p->amount = g->pickup_save[record].remaining;
    p->loaded = g->pickup_save[record].loaded;
    p->age_q = g->pickup_save[record].age_q;
    dce_memcpy(p->pos, pos, sizeof(p->pos));
    return slot;
}

int gameplay_spawn_pickup(gameplay_t *g, uint32_t id, uint32_t model_tag,
                          unsigned kind, unsigned amount, const float pos[3]) {
    return spawn_pickup(g, id, model_tag, kind, amount, GP_LOADED_FULL, 0, pos);
}

int gameplay_spawn_weapon_pickup(gameplay_t *g, uint32_t id, uint32_t model_tag, unsigned weapon_kind,
                                 unsigned reserve, unsigned loaded, unsigned age_q, const float pos[3]) {
    if (weapon_kind >= GP_WEAPON_KINDS) return GP_SPAWN_INVALID;
    return spawn_pickup(g, id, model_tag, GP_PICKUP_WEAPON + weapon_kind, reserve, loaded > 0xFFFEu ? 0xFFFEu : loaded,
                        age_q > 255u ? 255u : age_q, pos);
}

void gameplay_remove_pickup(gameplay_t *g, int slot) {
    if (slot < 0 || slot >= GP_MAX_PICKUPS || !g->pickups[slot].occupied) return;
    gameplay_pickup_t *p = &g->pickups[slot];
    p->occupied = 0;
    p->amount = 0;
    for (unsigned k = 0; k < g->pickup_save_count; k++)
        if (g->pickup_save[k].id == p->id) { g->pickup_save[k].remaining = 0; break; }
    emit(g, NULL, GP_EVENT_PICKUP, p->id, p->pos, p->pos);
}

int gameplay_nearest_weapon(const gameplay_t *g, const float pos[3], float reach, gameplay_collected_t *out,
                            const gameplay_world_t *world) {
    if (!valid_pos(pos) || !out || g->player.dead || !finite_float(reach) || reach <= 0.0f) return -1;
    int best = -1;
    float best_d2 = reach * reach;
    for (int i = 0; i < GP_MAX_PICKUPS; i++) {
        const gameplay_pickup_t *p = &g->pickups[i];
        if (!p->occupied || !is_weapon_pickup(p->kind)) continue;
        float d2 = distance2(pos, p->pos);
        if (d2 > best_d2) continue;
        float from[3] = { pos[0], pos[1], pos[2] + player_eye_height(g) };
        float to[3] = { p->pos[0], p->pos[1], p->pos[2] + 0.12f };
        if (trace(world, from, to, 0.0f) < 0.999f) continue;
        best = i; best_d2 = d2;
    }
    if (best >= 0) {
        const gameplay_pickup_t *p = &g->pickups[best];
        out->kind = p->kind; out->amount = p->amount ? p->amount - 1u : 0u; out->id = p->id;
        out->loaded = p->loaded; out->age_q = p->age_q;
    }
    return best;
}

int gameplay_nearest_skull(const gameplay_t *g, const float pos[3], float reach, const gameplay_world_t *world) {
    if (!valid_pos(pos) || g->player.dead || !finite_float(reach) || reach <= 0.0f) return -1;
    const float centre[3] = { pos[0], pos[1], pos[2] + COLL_RADIUS + 0.5f * (g->player.crouched ? COLL_CROUCH_HEAD : COLL_HEAD) };   /* the powerups' sphere centre (gameplay_collect_inventory) */
    int best = -1;
    float best_d2 = reach * reach;
    for (int i = 0; i < GP_MAX_PICKUPS; i++) {
        const gameplay_pickup_t *p = &g->pickups[i];
        if (!p->occupied || p->kind != GP_PICKUP_SKULL) continue;
        const float d2 = distance2(centre, p->pos);
        if (d2 > best_d2) continue;
        const float from[3] = { pos[0], pos[1], pos[2] + player_eye_height(g) };
        if (trace(world, from, p->pos, 0.0f) < 0.999f) continue;   /* not through a wall (the weapon swap's sight test) */
        best = i; best_d2 = d2;
    }
    return best;
}

int gameplay_take_skull(gameplay_t *g, int slot) {
    if (slot < 0 || slot >= GP_MAX_PICKUPS || !g->pickups[slot].occupied || g->pickups[slot].kind != GP_PICKUP_SKULL) return -1;
    const int skull = (int)g->pickups[slot].amount - 1;
    gameplay_remove_pickup(g, slot);   /* leaves the pool, spends its save row, GP_EVENT_PICKUP */
    return skull;
}

#if DCE_MULTIPLAYER
static int pickup_point_valid(const float pos[3]) {
    if (!pos) return 0;
    /* Inspect storage before float arguments/arithmetic under fast-math. */
    for (unsigned k = 0; k < 3; ++k) {
        uint32_t bits; dce_memcpy(&bits, &pos[k], sizeof bits);
        if ((bits & UINT32_C(0x7f800000)) == UINT32_C(0x7f800000)) return 0;
    }
    return 1;
}
static int pickup_outside(const float item[3], const float pos[3], const float (*peer)[3], unsigned peers, float radius2) {
    if (distance2(item, pos) <= radius2) return 0;
    for (unsigned k = 0; k < peers; k++) if (distance2(item, peer[k]) <= radius2) return 0;
    return 1;
}
static void pickup_residency(gameplay_t *g, const float pos[3], const float (*peer)[3], unsigned peers, float range) {
#else
void gameplay_update_pickup_residency(gameplay_t *g, const float pos[3], float range) {
#endif
    if (!valid_pos(pos) || !finite_float(range) || range <= 0.0f) return;
    float radius2 = range * range;
    const float pack_range = shz_fmaxf(g->pickup_pack_range, range), pack2 = pack_range * pack_range;   /* packs reach further (FIREFIGHT bots) */
    unsigned drops = 0;
    for (int i = 0; i < GP_MAX_PICKUPS; i++) {
        if (!g->pickups[i].occupied) continue;
        const int pack = g->pickups[i].kind == GP_PICKUP_HEALTH || g->pickups[i].kind == GP_PICKUP_SHIELD;
#if DCE_MULTIPLAYER
        if (pickup_outside(g->pickups[i].pos, pos, peer, peers, pack ? pack2 : radius2) ||
#else
        if (distance2(g->pickups[i].pos, pos) > (pack ? pack2 : radius2) ||
#endif
            (!g->pickups[i].model_tag && drops == GP_MAX_DROP_RESIDENT))
            g->pickups[i].occupied = 0;
        else if (!g->pickups[i].model_tag) drops++;
    }
    /* Source placements are restored by their owning BSP. Only procedural drops
     * lack a placement list, so those need their own small persisted position. */
    for (unsigned i = 0; i < g->pickup_save_count && drops < GP_MAX_DROP_RESIDENT; i++) {
        const gameplay_pickup_save_t *p = &g->pickup_save[i];
#if DCE_MULTIPLAYER
        if (p->model_tag || !p->remaining || pickup_outside(p->pos, pos, peer, peers, p->kind == GP_PICKUP_HEALTH || p->kind == GP_PICKUP_SHIELD ? pack2 : radius2)) continue;
#else
        if (p->model_tag || !p->remaining || distance2(p->pos, pos) > (p->kind == GP_PICKUP_HEALTH || p->kind == GP_PICKUP_SHIELD ? pack2 : radius2)) continue;
#endif
        int present = 0;
        for (int k = 0; k < GP_MAX_PICKUPS; k++) present |= g->pickups[k].occupied && g->pickups[k].id == p->id;
        if (!present && spawn_pickup(g, p->id, p->model_tag, p->kind, is_weapon_pickup(p->kind) ? p->remaining - 1u : p->remaining,
                                     p->loaded, p->age_q, p->pos) >= 0) drops++;
    }
}

#if DCE_MULTIPLAYER
void gameplay_update_pickup_residency(gameplay_t *g, const float pos[3], float range) {
    pickup_residency(g, pos, NULL, 0, range);
}
void gameplay_update_pickup_residency_pair(gameplay_t *g, const float pos[3], const float peer[3], float range) {
    pickup_residency(g, pos, pickup_point_valid(peer) ? (const float (*)[3])peer : NULL, pickup_point_valid(peer) ? 1u : 0u, range);
}
/* Every host-simulated human keeps what lies near it resident. The caller passes checked points only. */
void gameplay_update_pickup_residency_peers(gameplay_t *g, const float pos[3], const float (*peer)[3], unsigned peers, float range) {
    pickup_residency(g, pos, peer, peers, range);
}
#endif

unsigned gameplay_actor_take_pickup(gameplay_t *g, int actor, int pickup) {
    if (!g || actor < 0 || actor >= GP_MAX_ACTORS || pickup < 0 || pickup >= GP_MAX_PICKUPS) return 0;
    gameplay_actor_t *a = &g->actors[actor];
    gameplay_pickup_t *p = &g->pickups[pickup];
    if (!a->occupied || a->state == GP_DEAD || !p->occupied) return 0;
    if (p->kind >= GP_PICKUP_GRENADE && p->kind < GP_PICKUP_GRENADE + GP_GRENADE_TYPES) {   /* F-OUTPOST-BOT-LOOT: a bot restocks the grenades of its own type, up to GP_GRENADE_MAX (actors.c:2459) */
        if (a->grenade_type != p->kind - GP_PICKUP_GRENADE || a->grenades >= GP_GRENADE_MAX) return 0;
        unsigned room = GP_GRENADE_MAX - a->grenades, grab = p->amount < room ? p->amount : room;
        if (!grab) return 0;
        a->grenades = (uint8_t)(a->grenades + grab);
        p->amount -= (uint16_t)grab;
        p->occupied = p->amount != 0;
        for (unsigned k = 0; k < g->pickup_save_count; k++)
            if (g->pickup_save[k].id == p->id) { g->pickup_save[k].remaining = p->amount; break; }
        emit(g, NULL, GP_EVENT_PICKUP, p->id, p->pos, p->pos);
        return grab;
    }
    if (p->kind != GP_PICKUP_HEALTH && p->kind != GP_PICKUP_SHIELD) return 0;
    float *value = p->kind == GP_PICKUP_HEALTH ? &a->health : &a->shield;
    const float max = p->kind == GP_PICKUP_HEALTH ? a->max_body : a->max_shield;
    if (!(max > 0.0f) || *value >= max) return 0;
    unsigned take = p->amount;
    const float per = max * 0.01f;   /* one pack unit of the player's 100 */
    const unsigned missing = (unsigned)((max - *value) / per + 0.999f);
    if (take > missing) take = missing;
    if (!take) return 0;
    *value += (float)take * per;
    *value = shz_fminf(*value, max);
    p->amount -= (uint16_t)take;
    p->occupied = p->amount != 0;
    for (unsigned k = 0; k < g->pickup_save_count; k++)
        if (g->pickup_save[k].id == p->id) { g->pickup_save[k].remaining = p->amount; break; }
    emit(g, NULL, GP_EVENT_PICKUP, p->id, p->pos, p->pos);
    return take;
}

int gameplay_collect(gameplay_t *g, const float pos[3], unsigned ammo_room,
                      gameplay_collected_t *out, const gameplay_world_t *world) {
    gameplay_inventory_room_t room;
    dce_memset(&room, 0, sizeof(room));
    for (int k = 0; k < GP_WEAPON_KINDS; k++) room.ammo[k] = room.weapon[k] = ammo_room;
    return gameplay_collect_inventory(g, pos, &room, out, world);
}

/* Reach of a weapon or equipment pickup (OpenCE players.c player_examine_nearby_objects,
 * objects.c objects_in_sphere): the unit's bounding sphere must touch the item's. The item's
 * radius is the bounding radius of the object it is placed as, from the tables below. */
#define PICKUP_RADIUS_UNRATED (-1.0f)   /* no measured radius: the old reach applies */
#define PICKUP_RADIUS_HEALTH 0.17f      /* powerups\health pack */
#define PICKUP_RADIUS_POWERUP 0.10f     /* over shield, active camouflage */
#define PICKUP_RADIUS_GRENADE 0.10f     /* frag and plasma grenade */
#define PICKUP_OLD_REACH 0.55f          /* the old reach: 0.55 wu around the floor point */

/* Halo CE weapon tags, one radius per weapon kind. */
#define PICKUP_RADIUS_PISTOL 0.10f
#define PICKUP_RADIUS_RIFLE 0.60f
#define PICKUP_RADIUS_PLASMA_PISTOL 0.20f
#define PICKUP_RADIUS_PLASMA_RIFLE 0.20f
#define PICKUP_RADIUS_SNIPER 0.4125f
#define PICKUP_RADIUS_SHOTGUN 0.20f
#define PICKUP_RADIUS_ROCKET 0.2875f
#define PICKUP_RADIUS_NEEDLER 0.20f
#define PICKUP_RADIUS_ENERGY_SWORD 0.15f   /* campaign sword: weapons\energy sword\energy sword */

/* Halo CE ammunition tags, one radius per weapon kind. */
#define PICKUP_RADIUS_AMMO_PISTOL 0.20f
#define PICKUP_RADIUS_AMMO_RIFLE 0.20f
#define PICKUP_RADIUS_AMMO_SNIPER 0.10f
#define PICKUP_RADIUS_AMMO_SHOTGUN 0.20f
#define PICKUP_RADIUS_AMMO_ROCKET 0.2875f
#define PICKUP_RADIUS_AMMO_NEEDLER 0.20f

/* Pickup radius of each weapon kind (weapon.h WPN_*). A Halo 2 kind is placed as the Halo CE
 * object it is swapped onto (tools/assets/export_netgame_h2.py H2_TO_CE). */
static const float pickup_weapon_radius[WPN_TYPES] = {
    [WPN_PISTOL] = PICKUP_RADIUS_PISTOL,
    [WPN_RIFLE] = PICKUP_RADIUS_RIFLE,
    [WPN_PLASMA_PISTOL] = PICKUP_RADIUS_PLASMA_PISTOL,
    [WPN_PLASMA_RIFLE] = PICKUP_RADIUS_PLASMA_RIFLE,
    [WPN_SNIPER] = PICKUP_RADIUS_SNIPER,
    [WPN_SHOTGUN] = PICKUP_RADIUS_SHOTGUN,
    [WPN_ROCKET] = PICKUP_RADIUS_ROCKET,
    [WPN_NEEDLER] = PICKUP_RADIUS_NEEDLER,
#if WPN_H2_KINDS == 1
    [WPN_H2_ENERGY_SWORD] = PICKUP_RADIUS_ENERGY_SWORD,
#endif
#if WPN_H2_KINDS == 12
    [WPN_H2_BATTLE_RIFLE] = PICKUP_RADIUS_PISTOL,
    [WPN_H2_MAGNUM] = PICKUP_RADIUS_PISTOL,
    [WPN_H2_SMG] = PICKUP_RADIUS_RIFLE,
    [WPN_H2_SHOTGUN] = PICKUP_RADIUS_SHOTGUN,
    [WPN_H2_SNIPER_RIFLE] = PICKUP_RADIUS_SNIPER,
    [WPN_H2_PLASMA_RIFLE] = PICKUP_RADIUS_PLASMA_RIFLE,
    [WPN_H2_NEEDLER] = PICKUP_RADIUS_NEEDLER,
    [WPN_H2_PLASMA_PISTOL] = PICKUP_RADIUS_PLASMA_PISTOL,
    [WPN_H2_CARBINE] = PICKUP_RADIUS_PLASMA_RIFLE,
    [WPN_H2_ROCKET_LAUNCHER] = PICKUP_RADIUS_ROCKET,
    [WPN_H2_BEAM_RIFLE] = PICKUP_RADIUS_SNIPER,
    [WPN_H2_ENERGY_SWORD] = PICKUP_RADIUS_SHOTGUN,   /* its own tag is 0.25 */
#endif
#if WPN_PC_KINDS == 2
    [WPN_PC_FLAMETHROWER] = PICKUP_RADIUS_SHOTGUN,
    [WPN_PC_FUELROD] = PICKUP_RADIUS_ROCKET,
#endif
};

/* Halo CE ammunition tags, by weapon kind. The Halo 2 kinds have no measured ammunition radius. */
static const float pickup_ammo_radius[WPN_CE_TYPES] = {
    [WPN_PISTOL] = PICKUP_RADIUS_AMMO_PISTOL,
    [WPN_RIFLE] = PICKUP_RADIUS_AMMO_RIFLE,
    [WPN_PLASMA_PISTOL] = PICKUP_RADIUS_UNRATED,
    [WPN_PLASMA_RIFLE] = PICKUP_RADIUS_UNRATED,
    [WPN_SNIPER] = PICKUP_RADIUS_AMMO_SNIPER,
    [WPN_SHOTGUN] = PICKUP_RADIUS_AMMO_SHOTGUN,
    [WPN_ROCKET] = PICKUP_RADIUS_AMMO_ROCKET,
    [WPN_NEEDLER] = PICKUP_RADIUS_AMMO_NEEDLER,
};

/* The bounding radius of the object an item of this pickup kind is placed as.
 * PICKUP_RADIUS_UNRATED when not measured. */
static float pickup_object_radius(unsigned kind) {
    const unsigned weapon = kind - GP_PICKUP_WEAPON;
    const unsigned ammo = kind - GP_PICKUP_AMMO;
    if (kind == GP_PICKUP_HEALTH) return PICKUP_RADIUS_HEALTH;
    if (kind == GP_PICKUP_SHIELD || kind == GP_PICKUP_CAMO) return PICKUP_RADIUS_POWERUP;
    if (kind >= GP_PICKUP_GRENADE && kind < GP_PICKUP_WEAPON) return PICKUP_RADIUS_GRENADE;
    if (kind >= GP_PICKUP_WEAPON && kind < GP_PICKUP_AMMO) return pickup_weapon_radius[weapon];
    if (kind >= GP_PICKUP_AMMO && ammo < WPN_CE_TYPES) return pickup_ammo_radius[ammo];
    return PICKUP_RADIUS_UNRATED;
}

/* The unit's bounding radius: the match body in a match, the campaign cyborg otherwise. */
static float pickup_unit_radius(void) {
    return gameplay_mp_get() ? PICKUP_UNIT_RADIUS_MATCH : PICKUP_UNIT_RADIUS_CAMPAIGN;
}

/* 1 when the item is in reach of a unit whose feet point (the floor under it) is `feet`. */
static int pickup_in_reach(const float feet[3], const gameplay_pickup_t *p) {
    const float object = pickup_object_radius(p->kind);
    if (object < 0.0f) return distance2(feet, p->pos) <= PICKUP_OLD_REACH * PICKUP_OLD_REACH;
    const float reach = pickup_unit_radius() + object;
    const float pelvis[3] = { feet[0], feet[1], feet[2] + PICKUP_UNIT_PELVIS_HEIGHT };
    return distance2(pelvis, p->pos) <= reach * reach;
}

#if DCE_MULTIPLAYER
typedef struct { const float *eye; uint8_t *frags, *plasmas; gameplay_actor_t *actor; int owner; } pickup_inventory_peer_t;
static int collect_inventory(gameplay_t *g, const float pos[3], const gameplay_inventory_room_t *room,
                                gameplay_collected_t *out, const gameplay_world_t *world, const pickup_inventory_peer_t *peer) {
    if (!valid_pos(pos) || !out || !room || (!peer && g->player.dead)) return 0;
#else
int gameplay_collect_inventory(gameplay_t *g, const float pos[3], const gameplay_inventory_room_t *room,
                                gameplay_collected_t *out, const gameplay_world_t *world) {
    if (!valid_pos(pos) || !out || !room || g->player.dead) return 0;
#endif
    for (int i = 0; i < GP_MAX_PICKUPS; i++) {
        gameplay_pickup_t *p = &g->pickups[i];
        if (!p->occupied || p->kind == GP_PICKUP_SKULL) continue;   /* #33: a skull is taken by the action button (gameplay_nearest_skull), never by walking into it */
#if DCE_MULTIPLAYER
        /* players.c player_examine_nearby_objects runs for every player. FIREFIGHT's SUPPLY is the host's alone. (#68, the dev's 877d1df3) */
        if (peer && p->kind == GP_PICKUP_SUPPLY) continue;
#endif
        if (p->kind == GP_PICKUP_HEALTH || p->kind == GP_PICKUP_SHIELD || p->kind == GP_PICKUP_CAMO) {
            /* players.c:4595 player_examine_nearby_objects: objects_in_sphere (objects.c:2378) hands over the powerup whose bounding
             * sphere touches the unit's, no sight test, and player_handle_powerup_equipment takes it at once (no button): cyborg 0.45
             * about node 0 (the pelvis), health pack 0.17, over shield 0.10 (a10 tags). The port has no node 0 for the player: the pill
             * middle stands in (level.c vehicle_body_centre). A kit on a wall or shelf is taken by walking up to it. */
#if DCE_MULTIPLAYER
            float centre[3] = { pos[0], pos[1], pos[2] + COLL_RADIUS + 0.5f * (!peer && g->player.crouched ? COLL_CROUCH_HEAD : COLL_HEAD) };
#else
            float centre[3] = { pos[0], pos[1], pos[2] + COLL_RADIUS + 0.5f * (g->player.crouched ? COLL_CROUCH_HEAD : COLL_HEAD) };
#endif
            float reach = 0.45f + (p->kind == GP_PICKUP_HEALTH ? 0.17f : 0.10f);
            if (distance2(centre, p->pos) > reach * reach) continue;
            if (gameplay_pickup_trace) printf("PICKUP contact: kind %u in the reach\n", p->kind);   /* DEBUG INFO >= 2 (level.c populate_pickups sets the flag) */
        } else {
            if (!pickup_in_reach(pos, p)) continue;
            float from[3] = { pos[0], pos[1], pos[2] + player_eye_height(g) };
#if DCE_MULTIPLAYER
            if (peer) dce_memcpy(from, peer->eye, sizeof from);
#endif
            float to[3] = { p->pos[0], p->pos[1], p->pos[2] + 0.12f };
            if (trace(world, from, to, 0.0f) < 0.999f) continue;
        }
        unsigned take = p->amount;
        if (is_weapon_pickup(p->kind)) {
            unsigned k = p->kind - GP_PICKUP_WEAPON;
            unsigned reserve = p->amount - 1u, magazine = p->loaded == GP_LOADED_FULL ? 0u : p->loaded;
            if (room->carried[k]) {   /* weapons.c:1092: a weapon of a kind the player carries gives its rounds, and stays until empty */
                unsigned pool = reserve + magazine, grab = pool < room->ammo[k] ? pool : room->ammo[k];
                if (!grab) continue;
                unsigned from_reserve = grab < reserve ? grab : reserve;
                reserve -= from_reserve;
                magazine -= grab - from_reserve;
                out->kind = GP_PICKUP_AMMO + k; out->amount = grab; out->id = p->id; out->loaded = 0; out->age_q = 0;
                p->amount = (uint16_t)(reserve + 1u);
                if (p->loaded != GP_LOADED_FULL) p->loaded = (uint16_t)magazine;
                if (!reserve && !magazine) p->amount = 0;
                p->occupied = p->amount != 0;
                for (unsigned s = 0; s < g->pickup_save_count; s++)
                    if (g->pickup_save[s].id == p->id) { g->pickup_save[s].remaining = p->amount; g->pickup_save[s].loaded = p->loaded; break; }
                emit(g, world, GP_EVENT_PICKUP, p->id, p->pos, p->pos);
                return 1;
            }
            if (!room->weapon[k]) continue;   /* two weapons carried: the swap prompt handles it */
            out->kind = p->kind; out->amount = reserve; out->id = p->id; out->loaded = p->loaded; out->age_q = p->age_q;
            p->amount = 0; p->occupied = 0;
            for (unsigned s = 0; s < g->pickup_save_count; s++)
                if (g->pickup_save[s].id == p->id) { g->pickup_save[s].remaining = 0; break; }
            emit(g, world, GP_EVENT_PICKUP, p->id, p->pos, p->pos);
            return 1;
        }
        if (p->kind == GP_PICKUP_CAMO) {   /* players.c :4455 player_handle_powerup: the camo timer; the pickup is used up whole */
#if DCE_MULTIPLAYER
            if (peer) g->over_charging[peer->owner] |= 2u; else
#endif
            g->player.camo_ticks = GP_CAMO_TICKS;
        } else if (p->kind == GP_PICKUP_SHIELD) {   /* players.c :4422 -> damage.c :531: only at a shield vitality of 1 or less */
#if DCE_MULTIPLAYER
            if (peer) {
                gameplay_actor_t *body = peer->actor;
                if (body->max_shield <= 0.0f || body->shield > body->max_shield) continue;
                g->over_charging[peer->owner] |= 1u;
                if (body->shield <= 0.0f) body->shield = 0.01f * body->max_shield;
                body->shield_stun = 0;
            } else {
#endif
            if (g->player.shield > 100.0f || g->player.shield_off) {
                if (gameplay_pickup_trace) printf("PICKUP refused: over shield gate (shield %.1f, shield_off %d)\n", (double)g->player.shield, (int)g->player.shield_off);
                continue;
            }
            g->player.over_charging = 1;
            if (g->player.shield <= 0.0f) g->player.shield = 1.0f;   /* 0.01 of the maximum */
            g->player.shield_stun = 0;
#if DCE_MULTIPLAYER
            }
#endif
        } else if (p->kind == GP_PICKUP_SUPPLY) {
            /* FIREFIGHT / OUTPOST loot (Halo: DCE DEPARTURE, src/ff_loot.h): taken whole, the level pays the SUPPLY */
        } else if (p->kind >= GP_PICKUP_AMMO) {   /* weapons.c:1096: the magazine object's rounds, up to the room left */
            unsigned room_left = room->ammo[p->kind - GP_PICKUP_AMMO];
            if (take > room_left) take = room_left;
        } else if (p->kind >= GP_PICKUP_GRENADE) {   /* players.c:4330: one at a time below the matg maximum count */
            uint8_t *count = p->kind == GP_PICKUP_GRENADE ? &g->player.grenades : &g->player.plasma_grenades;
#if DCE_MULTIPLAYER
            if (peer) count = p->kind == GP_PICKUP_GRENADE ? peer->frags : peer->plasmas;
#endif
            unsigned room_left = *count < GP_GRENADE_MAX ? GP_GRENADE_MAX - *count : 0;
            if (take > room_left) take = room_left;
            *count += (uint8_t)take;
        } else if (p->kind == GP_PICKUP_HEALTH) {
#if DCE_MULTIPLAYER
            if (peer) {   /* the actor's vitality is absolute, the pack's amount a percent */
                gameplay_actor_t *body = peer->actor;
                if (body->health >= body->max_body) continue;
                body->health += (float)take * 0.01f * body->max_body;
                body->health = shz_fminf(body->health, body->max_body);
            } else {
#endif
            if (g->player.health >= 100.0f) {
                if (gameplay_pickup_trace) printf("PICKUP refused: health gate (health %.1f, full)\n", (double)g->player.health);
                continue;
            }
            g->player.health += take;
            g->player.health = shz_fminf(g->player.health, 100.0f);
#if DCE_MULTIPLAYER
            }
#endif
        }
        if (!take) continue;
        p->amount -= (uint16_t)take;
        p->occupied = p->amount != 0;
        for (int k = 0; k < g->pickup_save_count; k++)
            if (g->pickup_save[k].id == p->id) { g->pickup_save[k].remaining = p->amount; break; }
        out->kind = p->kind; out->amount = take; out->id = p->id; out->loaded = 0; out->age_q = 0;
        emit(g, world, GP_EVENT_PICKUP, p->id, p->pos, p->pos);
#if DCE_MULTIPLAYER
        if (peer && (p->kind < GP_PICKUP_GRENADE || p->kind == GP_PICKUP_CAMO)) return 0;   /* vitality or camo, already on the body: nothing for mp_level_remote_pickup to hand over */
#endif
        return 1;
    }
    return 0;
}

#if DCE_MULTIPLAYER
int gameplay_collect_inventory(gameplay_t *g, const float pos[3], const gameplay_inventory_room_t *room,
                                gameplay_collected_t *out, const gameplay_world_t *world) {
    return collect_inventory(g, pos, room, out, world, NULL);
}
int gameplay_mp_human_collect_inventory(gameplay_t *g, int owner, const float eye[3], uint8_t *frags, uint8_t *plasmas,
                                const gameplay_inventory_room_t *room, gameplay_collected_t *out, const gameplay_world_t *world) {
    if (!g || !mp_match || owner < 0 || owner >= GP_MAX_ACTORS || !frags || !plasmas ||
            *frags > GP_GRENADE_MAX || *plasmas > GP_GRENADE_MAX || !pickup_point_valid(eye)) return 0;
    gameplay_actor_t *a = &g->actors[owner];
    if (!a->occupied || a->state == GP_DEAD || !(a->ai_flags & GP_AI_REMOTE_HUMAN) || !pickup_point_valid(a->pos)) return 0;
    if (a->max_shield > 0.0f) {   /* once a tick for a living guest: its over shield, damage.c:2043-2075, as tick_player_shield */
        if ((g->over_charging[owner] & 1u) && a->shield > 0.0f) {
            a->shield += a->max_shield / 30.0f;
            if (a->shield >= 3.0f * a->max_shield) { a->shield = 3.0f * a->max_shield; g->over_charging[owner] &= (uint8_t)~1u; }
        } else if (a->shield > a->max_shield && overshield_decays) {
            a->shield -= a->max_shield * 0.00074074074f;
            a->shield = shz_fmaxf(a->shield, a->max_shield);
        }
    }
    const pickup_inventory_peer_t peer = {eye, frags, plasmas, a, owner};
    return collect_inventory(g, a->pos, room, out, world, &peer);
}
#endif


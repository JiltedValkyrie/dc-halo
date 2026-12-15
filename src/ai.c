#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "ai.h"
#include "perf_counters.h"
#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

#define TICKS 30
#define MAX_PATH 8
#define ARRIVE_RADIUS 0.12f          /* the smallest destination tolerance: a set radius atom widens it */
#define PATH_ARRIVE 0.15f            /* a path waypoint is passed this close (actor_moving.c:2150 step_reached: 0.15 wu; was 0.35) */
#define PLAN_RETRY_TICKS 15          /* a path search that found no route is made again after half a second (it was cached for good) */
#define STUCK_WINDOW 30              /* ticks between the progress checks of a unit that is told to go somewhere */
#define STUCK_MIN_PROGRESS 0.12f     /* wu: a unit that covered less than this in a window is stuck (a hunter walks 0.55 wu in 30 ticks, a marine 1.0) */
#define STUCK_BLOCKED_TICKS 8        /* gameplay.c a->blocked: this many thwarted moves in a row is stuck at once */
#define STUCK_NEAR_BODY 1.0f         /* CROWD PROBES: wu from the body it follows inside which a blocked unit is at its target (melee), not stuck: no strike, no detour search */
static int near_body_rule;           /* CROWD PROBES: on in the campaign (level.c ai_set_near_body_rule), off by default (host tests, FIREFIGHT, MULTIPLAYER) */
void ai_set_near_body_rule(int on) { near_body_rule = on != 0; }
static uint32_t hold_mask;           /* F-D40-RUN-FREEZE: slots that do not walk (level.c run_freeze_frame); 0 by default */
void ai_set_hold_mask(uint32_t mask) { hold_mask = mask; }
#define DETOUR_LENGTH 0.9f           /* wu of the first sidestep probe; each further strike probes a step further */
#define DETOUR_MIN_REACH 0.5f        /* a detour heading must let the body walk at least this fraction of it */
#ifndef DETOUR_PARTIAL_COST
#define DETOUR_PARTIAL_COST 2.0f
#endif
#define DETOUR_TICKS 40              /* a detour is given up after this long */
#define DETOUR_MEMO_DIST 0.1f        /* #122: wu a stuck unit moves before a detour it found none of is probed again */
#define DETOUR_MEMO_TURN 0.1f        /* #122: rad its heading turns before the same */
#ifndef DETOUR_SPREAD
#define DETOUR_SPREAD 2              /* #122 DETOUR RINGS: 2 one ring of two headings a tick, the best of all six after the third (default); 1 the same, the first ring with a way round wins (rubbed more: ai_walk); 0 all six at once */
#endif
#define DETOUR_RINGS 3
#define CHASE_RANGE 4.0f             /* wu: an engaged unit with no firing position walks to its target until it is this near (gameplay.c move_actor, unchanged) */
#define CHARGE_ACCEPT_RADIUS 1.5f    /* wu: a weaponless charger paths to within this of its target (action_charge.c:771 MAX(1.5, target_range), target_range 0 without a ranged weapon) */
#define TELEPORT_DIST 2.0f           /* wu a unit cannot walk between two ticks of steering: a teleport or a checkpoint restore */
#define GIVE_UP_STRIKES 3            /* stuck this many times in a row: steer() tells its caller the destination is out of reach */
#define STUCK_TICKS 600              /* a go to that has not arrived in 20 s ends where it is told to (a unit the world blocks must not hang a script) */
#define FIRING_ARRIVE 0.3f
#define STALL_TICKS 120              /* a unit that has not come closer to its firing position in 4 s gives it up */
#define SETTLE_TICKS 10              /* action_obey.c:2574: a go to that must stop waits 10 ticks of stillness */
#define MAGIC_REFRESH_TICKS 30
#define MAGIC_LIFETIME_TICKS (60 * TICKS)
/* PERF_PLAN phase 6 item 5, OpenCE encounters.c:2293-2327 encounters_update (re-verified 2026-10-19): phase = time % ENCOUNTER_UPDATE_INTERVAL
 * (:335, TICKS_PER_SECOND / 2 = 15) and an encounter runs its status, timers, squads, platoons and FOLLOW update (:2315-2321) only on the tick
 * whose phase equals its absolute index % 15. So every encounter keeps a 15 tick cadence and the work is spread over the 15 ticks. OpenCE
 * differs from the plan here: follow runs at the same 15 tick cadence (encounter_update_follow, :2320), not the port's old 45. */
#define ENCOUNTER_UPDATE_INTERVAL 15
/* PERF_PLAN phase 8 [D]: sight rays one firing position choice may cast (best-first, OpenCE has no cap: actor_firing_position.c:2372-2424 walks
 * the sorted list until the post-evaluation bound). Dreamcast budget: a world trace is the port's dearest call; a pick that spends them all
 * keeps the best position it evaluated. */
#define PICK_TRACE_BUDGET 4
#define PICK_WALK_BUDGET 2   /* #122 DEPARTURE (timing only): body probes of one pick, the two cheapest same-cluster candidates (best first); a later one is ranked by its ray only */
#define PICK_MAX_CANDIDATES 512   /* firing positions of one encounter the pick sorts (a10: 195 at most) */

/* The rows are read in place from the file bytes, so their layout must be the file's. */
typedef char ai_atom_size_check[sizeof(ai_atom_t) == 16 ? 1 : -1];
typedef char ai_squad_size_check[sizeof(ai_squad_t) == 44 ? 1 : -1];
typedef char ai_encounter_size_check[sizeof(ai_encounter_t) == 32 ? 1 : -1];
typedef char ai_position_size_check[sizeof(ai_position_t) == 16 ? 1 : -1];

/* ---- data ---- */
int ai_load(ai_data_t *d, const char *path) {
    dce_memset(d, 0, sizeof(*d));
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = n >= 48 ? malloc((size_t)n) : NULL;
    int ok = buf && fread(buf, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    uint32_t h[12];
    if (ok) dce_memcpy(h, buf, sizeof(h));
    ok = ok && !memcmp(buf, "DCAI", 4) && (h[1] >= 1 && h[1] <= 4);
    size_t at = sizeof(h);
    static const size_t sizes[10] = { 16, 16, 12, 32, 44, 8, 16, 2, 8, 8 };
    const uint8_t *tables[10] = { 0 };
    for (int k = 0; ok && k < 10; k++) {
        size_t bytes = (size_t)h[2 + k] * sizes[k];
        if (h[2 + k] > 1000000u || at + bytes > (size_t)n) ok = 0;
        else { tables[k] = buf + at; at += bytes; }
    }
    const size_t gate_bytes = ok && h[1] >= 2 ? (size_t)h[10] * sizeof(ai_gate_t) : 0;   /* version 2: one gate row a conversation after the participants */
    const size_t tail = ok && h[1] == 4 ? 12u : ok && h[1] == 3 ? 8u : 0u;   /* version 3: firing tag u32, bombardment range f32; 4 (#272): + super ballistic range f32 */
    if (!ok || at + gate_bytes + tail != (size_t)n) { free(buf); return -1; }
    d->storage = buf;
    d->list_count = h[2]; d->atom_count = h[3]; d->point_count = h[4]; d->encounter_count = h[5]; d->squad_count = h[6];
    d->platoon_count = h[7]; d->position_count = h[8]; d->spawn_list_count = h[9];
    d->conversation_count = h[10]; d->participant_count = h[11];
    d->lists = (const ai_list_t *)tables[0]; d->atoms = (const ai_atom_t *)tables[1]; d->points = (const ai_point_t *)tables[2];
    d->encounters = (const ai_encounter_t *)tables[3]; d->squads = (const ai_squad_t *)tables[4];
    d->platoons = (const ai_platoon_t *)tables[5]; d->positions = (const ai_position_t *)tables[6]; d->spawn_lists = (const int16_t *)tables[7];
    if (tail) { dce_memcpy(&d->bombard_tag, buf + at + gate_bytes, 4); dce_memcpy(&d->bombard_range, buf + at + gate_bytes + 4, 4); }
    if (tail == 12u) dce_memcpy(&d->bombard_super_ballistic, buf + at + gate_bytes + 8, 4);
    /* #491: conversations, participants and gates (u32 / f32 rows) follow the 2 byte spawn lists, so with an odd spawn_list_count they sit 2 mod 4 and a 32 bit load
     * of them is an address error on the SH-4 (a10 b28: 233 spawn lists, ai_conversation_begin). One aligned copy of the three tables, contiguous in the file. */
    const size_t conv_bytes = (size_t)h[10] * sizeof(ai_conversation_t), part_bytes = (size_t)h[11] * sizeof(ai_participant_t);
    const size_t copy_bytes = conv_bytes + part_bytes + gate_bytes;
    uint8_t *copy = copy_bytes ? malloc(copy_bytes) : NULL;
    if (copy) {
        dce_memcpy(copy, tables[8], copy_bytes);
        d->aligned = copy;
        d->conversations = (const ai_conversation_t *)copy; d->participants = (const ai_participant_t *)(copy + conv_bytes);
        if (gate_bytes) d->gates = (const ai_gate_t *)(copy + conv_bytes + part_bytes);
    } else d->conversation_count = d->participant_count = 0;   /* no memory: no conversations rather than an unaligned table */
    printf("AI DATA ALIGN: spawn_lists %u, copied conv/part/gate %u/%u/%u B%s\n", (unsigned)h[9], (unsigned)conv_bytes, (unsigned)part_bytes, (unsigned)gate_bytes,
           copy_bytes && !copy ? " FAILED, conversations off" : "");
    return 0;
}

void ai_free(ai_data_t *d) { free(d->storage); free(d->aligned); dce_memset(d, 0, sizeof(*d)); }

/* ---- helpers ---- */
static float dist2d(const float a[3], const float b[3]) {
    return shz_vec2_distance(shz_vec2_init(a[0], a[1]), shz_vec2_init(b[0], b[1]));
}
static float dist3(const float a[3], const float b[3]) {   /* SH4ZAM has the 3D difference and its length */
    shz_vec3_t d = shz_vec3_sub(shz_vec3_init(a[0], a[1], a[2]), shz_vec3_init(b[0], b[1], b[2]));
    return shz_vec3_magnitude(d);   /* zero-safe: shz_sqrtf inside (tests/test_zero_vector.py) */
}

static const ai_squad_t *squad_of(const ai_data_t *d, const ai_unit_t *u) {
    if (u->encounter >= d->encounter_count) return NULL;
    const ai_encounter_t *e = &d->encounters[u->encounter];
    return u->squad < e->squad_count ? &d->squads[e->first_squad + u->squad] : NULL;
}

int ai_member(const ai_state_t *s, uint32_t index, uint32_t ref) {
    if (index >= s->rows || ref == CAMPAIGN_NONE) return 0;
    const ai_unit_t *u = &s->unit[index];
    uint32_t kind = ref >> 30, child = (ref >> 16) & 255u;
    if (u->encounter != (ref & 0xffffu)) return 0;
    if (kind == 0) return 1;
    if (kind == 1) return u->platoon == child;
    return kind == 2 && u->squad == child;
}

/* ai_member for every reference kind of the campaign: kind 3 (CAMP_AI_NAMED | object name) is the one spawn row of a named biped (ai_attach made it an actor of its
 * squad, the converter's NAMED_BIPEDS), which the unit's own encounter and squad do not say; the other kinds are the unit's current encounter, platoon or squad. */
static int member_of(const ai_state_t *s, const campaign_t *c, uint32_t index, uint32_t ref) {
    if (ref != CAMPAIGN_NONE && (ref >> 30) == 3u) return index < c->spawn_count && campaign_spawn_matches(c->spawns + index, ref);
    return ai_member(s, index, ref);
}

int ai_unit_held(const ai_state_t *s, uint32_t index) { return index < s->rows && (s->unit[index].flags & AI_U_HELD) != 0; }

static gameplay_actor_t *actor_of(gameplay_t *g, uint32_t index) {
    for (int k = 0; k < GP_MAX_ACTORS; k++)
        if (g->actors[k].occupied && g->actors[k].id == index) return &g->actors[k];
    return NULL;
}

static void clear_list(ai_cl_t *cl) {
    dce_memset(cl, 0, sizeof(*cl));
    cl->list = AI_NO_LIST;
    cl->cur = 255;
}

/* a unit's firing position discards (see discard_position) */
static void clear_discards(ai_unit_t *u) { u->avoid = -1; u->discarded[0] = u->discarded[1] = u->discarded[2] = 0; }

static void start_list(ai_cl_t *cl, int list) {
    clear_list(cl);
    cl->list = (int16_t)list;
}

/* ---- reset ---- */
/* The block of `rows` units and service bytes (ai.h); NULL when it cannot be made. */
static void *rows_block(uint32_t rows) { return rows ? malloc((size_t)rows * (sizeof(ai_unit_t) + 1u)) : NULL; }

int ai_state_copy(ai_state_t *dst, const ai_state_t *src) {
    if (dst == src) return 0;
    ai_unit_t *unit = dst->unit;
    const int aliased = unit && unit == src->unit;   /* a shallow copy made somewhere with `=`: dst does not own that block, src does */
    if (!unit || aliased || dst->rows != src->rows) {
        unit = rows_block(src->rows);
        if (src->rows && !unit) return -1;
        if (!aliased) free(dst->unit);
    }
    dce_memcpy(dst, src, sizeof(*dst));   /* the fields; the two pointers are set back to dst's own block below */
    dst->unit = unit; dst->service = unit ? (uint8_t *)(unit + src->rows) : NULL;
    if (src->rows) { dce_memcpy(dst->unit, src->unit, (size_t)src->rows * sizeof(ai_unit_t)); dce_memcpy(dst->service, src->service, src->rows); }
    return 0;
}

void ai_state_release(ai_state_t *s) { free(s->unit); s->unit = NULL; s->service = NULL; s->rows = 0; }

static int danger_log_count;
static uint8_t grenade_ack[GP_MAX_ACTORS];
/* #122 (a50 / grenade hitches): the steering probes of the danger walk and the position pick are the costly ones (a probe is up to AMOVE_PROBE_WORK_CAP mover calls).
 * FLEE CACHE: the escape walk found for a zone is kept while the zone stays put (its centre within FLEE_CACHE_MOVE, the same radius) and the walk still ends outside it,
 * re-probed every FLEE_CACHE_TICKS: OpenCE finds it again each tick (actions.c:3999 find_escape) and, the inputs the same, gets the same answer.
 * STEER BUDGET (DEPARTURE, timing only): AI_STEER_BUDGET danger / pick probes a tick; past it a unit keeps last tick's walk (a cached one) or tries next tick, never more than
 * STEER_MAX_WAIT ticks in a row (then it probes whatever the budget, like the corner skip's SKIP_MAX_WAIT). */
#define FLEE_CACHE_TICKS 6u
#define FLEE_CACHE_MOVE 0.1f
#define AI_STEER_BUDGET 6
#define STEER_MAX_WAIT 4
static struct { float centre[3], radius, goal[3]; uint32_t tick; uint8_t live, wait, side, confirm; } flee_cache[GP_MAX_ACTORS];   /* side / confirm: gren_escape's (padding) */
/* #122 ASYNC PICK (body_reach_start): the pick answers waited for (h: handle + 1, 0 free; position: the encounter's first_position + index; from: where the unit stood) */
static struct { int16_t h; int8_t slot; uint16_t position; float from[3]; } pick_wait[AI_PROBE_WAITS];
static uint32_t steer_tick, steer_deferred_count;
/* #122 PICK MEMO (a50 log): a unit that gave up on its position (stuck, steer 1) re-picks within 5 ticks from the same spot and walked the same blocked same-cluster
 * candidates again (4 blocked probes, 153 ms). The answers of its last PICK_MEMO probes are kept while it stands within PICK_MEMO_DIST of where they were made, PICK_MEMO_TICKS at most. */
#define PICK_MEMO 2
#define PICK_MEMO_DIST 0.5f
#define PICK_MEMO_TICKS 300u
static struct { float from[2]; uint32_t tick; uint16_t position[PICK_MEMO]; uint8_t blocked[PICK_MEMO], count; } pick_memo[GP_MAX_ACTORS];
static int pick_memo_get(int slot, uint32_t position, const float at[3]) {   /* 1 blocked, 0 walks, -1 not known */
    if (slot < 0 || slot >= GP_MAX_ACTORS) return -1;
    const shz_vec2_t dd = shz_vec2_sub(shz_vec2_init(at[0], at[1]), shz_vec2_init(pick_memo[slot].from[0], pick_memo[slot].from[1]));
    if (shz_vec2_magnitude_sqr(dd) > PICK_MEMO_DIST * PICK_MEMO_DIST || steer_tick - pick_memo[slot].tick > PICK_MEMO_TICKS) { pick_memo[slot].count = 0; return -1; }
    for (unsigned k = 0; k < pick_memo[slot].count; k++) if (pick_memo[slot].position[k] == position) return pick_memo[slot].blocked[k];
    return -1;
}
static void pick_memo_put(int slot, uint32_t position, const float at[3], int blocked) {
    if (slot < 0 || slot >= GP_MAX_ACTORS) return;
    const shz_vec2_t dd = shz_vec2_sub(shz_vec2_init(at[0], at[1]), shz_vec2_init(pick_memo[slot].from[0], pick_memo[slot].from[1]));
    if (pick_memo[slot].count && shz_vec2_magnitude_sqr(dd) > PICK_MEMO_DIST * PICK_MEMO_DIST) pick_memo[slot].count = 0;   /* #122 ASYNC PICK: an answer from another spot starts again */
    if (!pick_memo[slot].count) { pick_memo[slot].from[0] = at[0]; pick_memo[slot].from[1] = at[1]; pick_memo[slot].tick = steer_tick; }
    const unsigned k = pick_memo[slot].count < PICK_MEMO ? pick_memo[slot].count++ : (unsigned)(position % PICK_MEMO);
    pick_memo[slot].position[k] = (uint16_t)position; pick_memo[slot].blocked[k] = (uint8_t)(blocked != 0);
}
static int steer_budget_per_tick = AI_STEER_BUDGET, steer_budget_left = AI_STEER_BUDGET;
void ai_set_steer_budget(int per_tick) { steer_budget_per_tick = per_tick > 0 ? per_tick : 0; }
uint32_t ai_steer_deferred(void) { return steer_deferred_count; }
/* may the unit in `slot` spend `n` danger / pick probes now: 1 (and they are taken off the tick's budget), else 0 and its wait grows */
static int steer_take(int slot, int n) {
    uint8_t *wait = slot >= 0 && slot < GP_MAX_ACTORS ? &flee_cache[slot].wait : NULL;
    if (!steer_budget_per_tick || steer_budget_left >= n || (wait && *wait >= STEER_MAX_WAIT)) {
        steer_budget_left = steer_budget_left > n ? steer_budget_left - n : 0;
        if (wait) *wait = 0;
        return 1;
    }
    if (wait && *wait < 255) (*wait)++;
    steer_deferred_count++;
    return 0;
}
/* #441 AI UNREACHABLE (DEBUG > AI, dev images, session only, default OFF = today): OpenCE marks a target it cannot advance to UNREACHABLE for 150 ticks (action_charge.c:793-819, action_fight.c:262-303 ->
 * actor_perception_unreachable, actor_perception.c:3691-3710; cleared after 150 ticks :4351-4355) and the action fails, so the actor chooses again; its firing positions are chosen on path distance
 * (actor_firing_position.c), so a position it cannot walk to is not chosen at all. The port has no pathfinding failure (the cluster A* always finds a route), so the stand-in is the unit's own failed advance:
 * a firing position a unit gave up on (3 strikes, or no progress for STALL_TICKS) is marked unreachable FOR ITS KIND for UNR_TICKS, for every unit of the encounter (not only the one that struck: the
 * wall does not move), and pick_position skips marked positions in both passes; when every position is marked the unit HOLDS (shoots from where it stands) instead of walking at the target through the
 * wall. Host harness (b40 + b30 + a50 + a10 + a30): see docs/plans/FEATURE_GAPS.md F-AI-UNREACH-441. A restoration of OpenCE's rule, not a departure (the trigger is the port's). RAM: UNR_N x 12 B = 384 B bss. */
#define UNR_N 32
#define UNR_TICKS 150u
static int unreach_on;
static struct { uint32_t position, until; uint8_t kind, live; } unr[UNR_N];
static unsigned unr_next;
static uint32_t unr_stat[3];   /* positions marked, candidates skipped, picks that found every position marked (the unit holds) */
static uint8_t unr_all_marked;   /* the last pick_position: every candidate it had was marked */
/* #441 AI DETOUR BUDGET (a DEBUG row, default off = today; DEPARTURE perf, the port's own detour search): her Library with about 20 enemies runs 12 fps, and one stuck unit's detour ring is two
 * body probes of up to 24 mover calls (up to 40-120 ms on the console, x300 ESTIMATE), asked at once by every stuck unit. The ring is budgeted like the corner skip (F-HITCH-PROBES): DETOUR_BUDGET rings a tick
 * over all units, the rest hold where they are (as a search between two rings does) and ask again next tick; after DETOUR_MAX_WAIT ticks a unit rings whatever the budget, so none starves. */
#define DETOUR_BUDGET 1
#define DETOUR_MAX_WAIT 30
static int detour_budget_on, detour_budget_left = DETOUR_BUDGET;
static uint32_t detour_deferred_count;
void ai_set_detour_budget(int on) { detour_budget_on = on != 0; }
uint32_t ai_detour_deferred(void) { return detour_deferred_count; }
/* #441 AI SKIP ASYNC (a DEBUG row, default off = today; DEPARTURE perf, timing only): the corner skip (F-HITCH-PROBES) asks a body probe of up to 24-32 mover calls at once (110-150 ms on the
 * console, x300 ESTIMATE). With the row on it is a job the level runs AI_PROBE_TICK_CALLS mover calls a tick, oldest first, like the pick's (the same answer to the bit: actor_mover.c probe_run); the unit
 * walks the waypoint it has until the answer comes. A clear answer skips the waypoint when the unit is still within SKIP_ASYNC_DIST of where it asked (and is on the same plan and waypoint), else it is
 * dropped and asked again; a blocked answer keeps the waypoint (the sync path's phase 1). AI_SKIP_WAITS of the level's AMOVE_PROBE_JOBS jobs at most, the rest are the pick's. */
#define AI_SKIP_WAITS 2
#define SKIP_ASYNC_DIST 3.0f
#define AI_SKIP_PUMP_EXTRA 2
static int skip_async_on;
static struct { int16_t h; int8_t slot; uint8_t index, plan_gen; uint32_t key; float from[3]; } skip_wait[AI_SKIP_WAITS];
static uint32_t skip_async_stat[4];
void ai_set_skip_async(int on) { skip_async_on = on != 0; }   /* answers of jobs already out are still taken when it is switched off */
void ai_skip_async_stats(uint32_t out[4]) { for (int i = 0; i < 4; i++) out[i] = skip_async_stat[i]; }
static int infection_swarm_on;   /* #441 AI INFECTION SWARM, see charge() */
void ai_set_infection_swarm(int on) { infection_swarm_on = on != 0; }
void ai_set_unreachable(int on) { on = on != 0; if (on != unreach_on) { dce_memset(unr, 0, sizeof unr); unr_next = 0; } unreach_on = on; }
void ai_unreachable_stats(uint32_t out[3]) { dce_memcpy(out, unr_stat, sizeof unr_stat); }
static int unreach_marked(uint32_t position, unsigned kind) {
    for (int i = 0; i < UNR_N; i++)
        if (unr[i].live && unr[i].position == position && unr[i].kind == (uint8_t)kind) {
            if ((int32_t)(steer_tick - unr[i].until) >= 0) { unr[i].live = 0; continue; }   /* expired */
            return 1;
        }
    return 0;
}
static void unreach_mark(uint32_t position, unsigned kind) {
    for (int i = 0; i < UNR_N; i++)
        if (unr[i].live && unr[i].position == position && unr[i].kind == (uint8_t)kind) { unr[i].until = steer_tick + UNR_TICKS; return; }
    const unsigned i = unr_next++ % UNR_N;
    unr[i].position = position; unr[i].kind = (uint8_t)kind; unr[i].until = steer_tick + UNR_TICKS; unr[i].live = 1;
    unr_stat[0]++;
}
static uint32_t gren_ran_mask;   /* the slots whose danger_tick ran this ai_update: the others lose their notice state at the next one (ai_update) */   /* F-AI-GRENADE-DANGER: per actor slot, the notice state of the grenade zone holding it (grenade_zone); ai_reset clears it */
static uint32_t danger_logged;   /* the slots that already printed their AIDANGER row (danger_tick); ai_reset clears both: once per actor per level, 24 rows at most */
int ai_reset(ai_state_t *s, const campaign_t *c, const ai_data_t *d) {
    danger_log_count = 0; danger_logged = 0; dce_memset(grenade_ack, 0, sizeof(grenade_ack)); gren_ran_mask = 0;
    dce_memset(flee_cache, 0, sizeof(flee_cache)); dce_memset(pick_memo, 0,
        sizeof(pick_memo));   /* #122 */
    dce_memset(pick_wait, 0, sizeof(pick_wait));   /* #122 ASYNC PICK (the level drops its jobs at a load) */
    dce_memset(unr, 0, sizeof unr); unr_next = 0; unr_all_marked = 0;   /* #441 AI UNREACHABLE: a new level knows nothing */
    const uint32_t rows = (c->spawn_count + 31u) & ~31u;   /* the campaign's rows, the runtime rows included (campaign_dynamic_enable runs first) */
    ai_unit_t *unit = s->unit;
    if (!unit || s->rows != rows) {
        free(s->unit);
        unit = rows_block(rows);
    }
    dce_memset(s, 0, sizeof(*s));
    if (rows && !unit) return -1;   /* no AI state: an empty one (rows 0), and the caller fails the load */
    s->unit = unit; s->service = unit ? (uint8_t *)(unit + rows) : NULL; s->rows = rows;
    if (rows) { dce_memset(s->unit, 0, (size_t)rows * sizeof(ai_unit_t)); dce_memset(s->service, 0,
        rows); }
    for (uint32_t i = 0; i < s->rows; i++) {
        ai_unit_t *u = &s->unit[i];
        clear_list(&u->cl);
        u->position = -1; clear_discards(u); u->last_distance = 1.0e9f;
        if (i < c->spawn_count) {
            const campaign_spawn_t *sp = &c->spawns[i];
            u->encounter = (uint16_t)sp->encounter; u->squad = (uint8_t)sp->squad; u->platoon = (uint8_t)sp->platoon;
            const ai_squad_t *q = squad_of(d, u);
            if (q) u->state = q->initial;
        }
    }
    for (uint32_t e = 0; e < d->encounter_count && e < CAMPAIGN_MAX_ENCOUNTERS; e++) {
        const ai_encounter_t *enc = &d->encounters[e];
        for (uint32_t p = 0; p < enc->platoon_count && p < 8; p++)
            if (d->platoons[enc->first_platoon + p].flags & AI_PLATOON_INITIALLY_DEFENDING) s->encounter[e].defending |= (uint8_t)(1u << p);
    }
    return 0;
}

/* ---- the command list executor (action_obey.c) ---- */
static const ai_atom_t *atom_at(const ai_data_t *d, const ai_cl_t *cl, unsigned index) {
    if (cl->list < 0 || (uint32_t)cl->list >= d->list_count) return NULL;
    const ai_list_t *l = &d->lists[cl->list];
    return index < l->atom_count ? &d->atoms[l->first_atom + index] : NULL;
}

static const float *point_at(const ai_data_t *d, const ai_cl_t *cl, int index) {
    const ai_list_t *l = &d->lists[cl->list];
    return index >= 0 && (uint32_t)index < l->point_count ? d->points[l->first_point + (uint32_t)index].pos : NULL;
}

static int actor_engaged(const gameplay_actor_t *a) { return a->target != -2 && a->last_seen > 0.0f; }

/* action_obey_command_begin :1674. Returns whether the command is valid (OpenCE: a command that cannot start is skipped and its end
 * handler does not run). */
static int cl_begin(const ai_data_t *d, gameplay_t *g, const ai_world_t *w, ai_unit_t *u, gameplay_actor_t *a, int slot) {
    ai_cl_t *cl = &u->cl;
    const ai_atom_t *at = atom_at(d, cl, cl->cur);
    if (!at) return 0;
    const float *p1 = point_at(d, cl, at->point1), *p2 = point_at(d, cl, at->point2);
    switch (at->type) {
    case AI_ATOM_PAUSE:
        cl->pause = (int16_t)(at->p1 * TICKS);
        return 1;
    case AI_ATOM_GO_TO:
    case AI_ATOM_GO_TO_AND_FACE:
        if (!p1) return 0;
        cl->pause = 0;
        cl->stuck = 0;
        dce_memcpy(cl->dest, p1, sizeof(cl->dest));
        cl->flags |= AI_CL_DEST;
        cl->flags &= (uint8_t)~(AI_CL_FACE | AI_CL_ARRIVED);
        if (at->type == AI_ATOM_GO_TO_AND_FACE && p2) { dce_memcpy(cl->face, p2, sizeof(cl->face)); cl->flags |= AI_CL_FACE; }
        return 1;
    case AI_ATOM_LOOK:
    case AI_ATOM_LOOK_RANDOM:
    case AI_ATOM_LOOK_PLAYER:
    case AI_ATOM_LOOK_OBJECT: {
        float duration = at->p1;
        int target = 0;
        if (at->type == AI_ATOM_LOOK) target = p1 != NULL;
        else if (at->type == AI_ATOM_LOOK_RANDOM) {
            target = p1 && p2;
            if (at->p1 == 0.0f && at->p2 == 0.0f) duration = 2.0f;   /* the actor definition's idle look time (not read here) */
            else duration = shz_lerpf(at->p1, at->p2, (float)(slot & 7) * (1.0f / 8.0f));
        } else if (at->type == AI_ATOM_LOOK_PLAYER) target = !g->player.dead;
        if (duration > 0.0f && target) { cl->pause = (int16_t)(duration * TICKS); return 1; }
        return 0;
    }
    case AI_ATOM_MOVE_IMMEDIATE:
        cl->pause = (int16_t)(at->p1 * TICKS);
        return 1;
    case AI_ATOM_SHOOT:
        if (!p1) return 0;
        cl->pause = 60;   /* max(first burst delay, 60 ticks) :2669; the port shoots by its own rules */
        return 1;
    case AI_ATOM_GRENADE:
        if (!p1 || a->grenades == 0) return 0;
        cl->pause = 2 * TICKS;
        return 1;
    case AI_ATOM_ANIMATION_MODE:
    case AI_ATOM_CROUCH:
    case AI_ATOM_TARGETING:
    case AI_ATOM_INITIATIVE:
    case AI_ATOM_WAIT:
        return 1;
    case AI_ATOM_SET_RADIUS:
        if (!(at->p1 > 0.0f)) return 0;
        cl->radius = at->p1;
        return 1;
    case AI_ATOM_LOOP:
        return at->command >= 0 && atom_at(d, cl, (unsigned)at->command) && at->command != (int16_t)cl->cur;
    case AI_ATOM_DIE:
        a->flags &= (uint8_t)~GP_ACTOR_INVULNERABLE;
        /* action_obey die: unit_kill, the real death (units.c unit_kill -> unit_died: corpse, death clip, weapon drop). The combat world carries
         * GP_EVENT_ACTOR_DEAD to the level, which starts them (scripted context: no direction, BACK, no facing snap). */
        gameplay_damage_actor(g, slot, 1.0e6f, w ? w->combat : NULL);
        return 1;
    case AI_ATOM_TELEPORT:
        if (!p1) return 0;
        dce_memcpy(a->pos, p1, sizeof(a->pos));
        return 1;
    default:
        return 0;   /* animate, action, vocalize, vehicle, jumps, scripts and recordings: skipped (no animations or vocalisation here) */
    }
}

/* action_obey_command_perform :2502: has the current command finished? */
static int cl_perform(const ai_data_t *d, ai_unit_t *u, gameplay_actor_t *a) {
    ai_cl_t *cl = &u->cl;
    const ai_atom_t *at = atom_at(d, cl, cl->cur);
    if (!at) return 1;
    switch (at->type) {
    case AI_ATOM_PAUSE: case AI_ATOM_LOOK: case AI_ATOM_MOVE_IMMEDIATE: case AI_ATOM_LOOK_RANDOM: case AI_ATOM_LOOK_PLAYER:
    case AI_ATOM_LOOK_OBJECT: case AI_ATOM_SHOOT: case AI_ATOM_GRENADE:
        return cl->pause <= 0;
    case AI_ATOM_GO_TO:
    case AI_ATOM_GO_TO_AND_FACE: {
        float tolerance = shz_fmaxf(cl->radius, ARRIVE_RADIUS);
        int stop = at->type == AI_ATOM_GO_TO_AND_FACE || at->modifier == AI_GO_TO_STOP_AT_POINT;
        if (!(cl->flags & AI_CL_ARRIVED)) {
            int arrived = dist2d(a->pos, cl->dest) <= tolerance;
            if (a->kind == GP_MONITOR) {   /* flies (gameplay.c monitor_fly): action_obey.c:2544-2560 / :2052-2056, actors.c:1473-1498: 3D, within the set radius (else 0.5, at least 0.2), or within 0.5 more and moving away */
                const float tol = cl->radius > 0.0f ? shz_fmaxf(cl->radius, 0.2f) : 0.5f, d = dist3(a->pos, cl->dest);
                const float away = shz_vec3_dot(shz_vec3_init(a->vel[0], a->vel[1], a->vel[2]), shz_vec3_sub(shz_vec3_init(cl->dest[0], cl->dest[1], cl->dest[2]), shz_vec3_init(a->pos[0], a->pos[1], a->pos[2])));
                arrived = d < tol || (d < tol + 0.5f && away < 0.0f);
            }
            if (++cl->stuck > STUCK_TICKS && !arrived) {   /* the world blocked it: it ends where it was told to */
                dce_memcpy(a->pos, cl->dest, sizeof(a->pos));
                arrived = 1;
            }
            if (!arrived) return 0;
            cl->flags |= AI_CL_ARRIVED;
            a->goal_valid = 0;
            cl->pause = stop ? SETTLE_TICKS : 0;   /* :2569 stop at the point: ten ticks of stillness */
        }
        if (cl->flags & AI_CL_FACE)   /* the unit turns to the facing point in one tick here (OpenCE: until the facing dot is 0.984) */
            a->yaw = shz_atan2f(cl->face[1] - a->pos[1], cl->face[0] - a->pos[0]);
        return !stop || cl->pause <= 0;
    }
    case AI_ATOM_WAIT:
        if (at->modifier == AI_WAIT_TOLD_TO_ADVANCE) {
            if (cl->flags & AI_CL_TOLD) { cl->flags &= (uint8_t)~(AI_CL_TOLD | AI_CL_WAITING); return 1; }
            cl->flags |= AI_CL_WAITING;
            return 0;
        }
        return actor_engaged(a);   /* alerted / visible enemy: the unit has a target */
    default:
        return 1;
    }
}

/* action_obey_command_end :1325 */
static void cl_end(const ai_data_t *d, ai_unit_t *u, gameplay_actor_t *a, unsigned *next) {
    ai_cl_t *cl = &u->cl;
    const ai_atom_t *at = atom_at(d, cl, cl->cur);
    if (!at) return;
    switch (at->type) {
    case AI_ATOM_GO_TO:
    case AI_ATOM_GO_TO_AND_FACE:
        cl->flags &= (uint8_t)~(AI_CL_DEST | AI_CL_FACE | AI_CL_ARRIVED);
        a->goal_valid = 0;
        break;
    case AI_ATOM_LOOP: {
        int loop = 1;
        if (at->modifier == AI_LOOP_UNTIL_TOLD_TO_ADVANCE) {
            loop = !(cl->flags & AI_CL_TOLD);
            cl->flags &= (uint8_t)~AI_CL_TOLD;
            if (loop) cl->flags |= AI_CL_WAITING; else cl->flags &= (uint8_t)~AI_CL_WAITING;
        }
        if (loop && at->command != (int16_t)cl->cur && cl->loops < AI_MAX_LOOPS) {   /* beyond the limit OpenCE reports and goes on */
            *next = (unsigned)at->command;
            cl->loops++;
        }
        break;
    }
    default:
        break;
    }
}

static void cl_tick(const ai_data_t *d, ai_state_t *s, gameplay_t *g, const ai_world_t *w, ai_unit_t *u, gameplay_actor_t *a, int slot) {
    ai_cl_t *cl = &u->cl;
    if (cl->flags & AI_CL_FINISHED) return;
    if (cl->pause > 0) cl->pause--;   /* action_obey_individual_update :2889 */
    cl->last_tick = s->tick;
    int valid = cl->cur != 255 && atom_at(d, cl, cl->cur) != NULL;
    cl->loops = 0;
    for (int guard = 0; guard < 256; guard++) {
        if (valid && !cl_perform(d, u, a)) break;
        unsigned next = cl->cur == 255 ? 0u : (unsigned)cl->cur + 1u;
        if (valid) cl_end(d, u, a, &next);
        if (next >= d->lists[cl->list].atom_count) {
            cl->flags |= AI_CL_FINISHED;
            cl->flags &= (uint8_t)~(AI_CL_DEST | AI_CL_FACE | AI_CL_WAITING | AI_CL_ARRIVED);
            a->goal_valid = 0;
            break;
        }
        cl->cur = (uint8_t)next;
        valid = cl_begin(d, g, w, u, a, slot);
    }
}

/* ---- steering along the BSP's portals ----
 * WP7 (docs/PERF_NOTES.md "AI movement (WP7)"): path smoothing with the body, a 0.15 wu waypoint reach, a failed plan retried soon instead of
 * cached for ever, a replan when the stored path ran out short, and a progress-based stuck detector with a local detour. Confirmed OpenCE
 * behaviour: waypoint reach 0.15 (actor_moving.c:2150), path smoothing with a pill (path_smoothing.c:587), the movement-thwarted pass-over
 * (:2169). The detour probe is a Dreamcast substitute (HYPOTHESIS, not OpenCE): OpenCE steers round obstacles with avoidance rays
 * (actor_moving.c:1368-1458) and a pathfinding surface that this port does not have (no sbsp export), so inside one cluster a unit can only go
 * straight; when that is blocked it probes sideways with the body sweep and tries again. */
typedef struct {
    uint32_t key;
    uint8_t count, index, phase;
    uint8_t retry;          /* a plan that found no route is tried again after this many ticks */
    uint8_t strikes;        /* stuck detections in a row without a real move in between */
    uint8_t window;         /* ticks since the progress reference was taken */
    uint8_t detour_ticks;   /* > 0: the unit heads for `detour` first */
    uint8_t skip_wait;      /* F-HITCH-PROBES: ticks its corner skip waited for the tick's probe budget */
    uint8_t detour_wait;    /* #441 AI DETOUR BUDGET: ticks its detour ring waited for the tick's budget */
    uint8_t plan_gen;       /* #441 AI SKIP ASYNC: counts its plans, so an answer of an older plan is dropped */
    float ref[3];           /* where the unit stood when the window began */
    float seen[3];          /* where it stood at the previous call: a jump of TELEPORT_DIST is a teleport, a checkpoint or a landing, not walking */
    float detour[3];
    float dest[3];          /* the destination the plan was made for (a tracked body: where the target stood when it was last planned) */
    int16_t dest_cluster;   /* its cluster, -1 outside every cluster or without a nav */
    uint8_t detour_none;    /* #122: > 0: no detour was found from detour_from toward detour_base at this length (DETOUR_LENGTH units); 0: none known */
    float detour_from[3], detour_base;   /* [2] unused (dist2d) */
    uint8_t detour_ring;    /* #122 DETOUR RINGS: > 0: the next ring to probe (the search began at a strike), 0: no search */
    uint8_t detour_found;   /* the search has a way round in `detour` */
    uint8_t detour_tick;    /* steer_tick (low byte) of the search's last ring; it began at detour_from */
    float detour_len, detour_best;   /* the search's probe length and its best score */
    float pts[MAX_PATH][3];
} nav_cache_t;
static nav_cache_t nav_cache[GP_MAX_ACTORS];
static int detour_budget_take(nav_cache_t *nc) {   /* #441 AI DETOUR BUDGET, 1: this unit may probe a ring now */
    if (!detour_budget_on) return 1;
    if (detour_budget_left > 0) { detour_budget_left--; nc->detour_wait = 0; return 1; }
    if (nc->detour_wait >= DETOUR_MAX_WAIT) { nc->detour_wait = 0; return 1; }
    nc->detour_wait++;
    detour_deferred_count++;
    return 0;
}

static uint32_t dest_key(uint32_t id, const float dest[3]) {
    uint32_t h = 2166136261u ^ id;
    const uint8_t *b = (const uint8_t *)dest;
    for (int i = 0; i < 12; i++) h = (h ^ b[i]) * 16777619u;
    return h | 1u;
}

/* The key of a unit that follows a body: the destination is not part of it (the body moves, its exact bytes change every few ticks), the identity is "the unit's target". */
static uint32_t follow_key(uint32_t id) {
    uint32_t h = (2166136261u ^ id ^ 0x46464C57u) * 16777619u;
    return (h ^ (h >> 15)) | 1u;
}

static int cluster_of(const ai_world_t *w, const float p[3]);

/* #441 DETOUR MEMO (DEBUG > AI, dev images, session only, default OFF = today's code path, byte for byte): the detour a stuck unit found, or 'none', kept for every unit by (the unit's 0.25 wu cell, the
 * waypoint's 1 wu cell, the kind) for DMEMO_TICKS (30 s). The ring search costs about 4.4 body probes a strike (host harness, 36 BSPs: 54.8k of 70.1k probes); a unit that strikes where another struck
 * takes the answer. Host harness (b40 + b30 + a50): probes -34 %, arrivals 3,381 -> 3,379, encounter stuck ticks -2.7 %. NOT byte identical to the rings (the stored point is another search's): a
 * Dreamcast departure (timing / reuse; OpenCE has no detour search at all: actor_moving.c steers on the pathfinding surface, path.c path_state_build_path :837). RAM: DMEMO_N x 24 B = 2.3 KB bss. */
#define DMEMO_N 96
#define DMEMO_TICKS 900u
#define DMEMO_CELLS_PER_WU 4.0f
static int detour_memo_on;
static struct { int16_t cx, cy, cz, tx, ty; uint8_t kind, state; uint32_t tick; float pt[2]; } dmemo[DMEMO_N];   /* state 0 free, 1 a detour (pt), 2 none */
static unsigned dmemo_next;
static uint32_t dmemo_stat[3];   /* answers with a detour, answers 'none', stores */
void ai_set_detour_memo(int on) { on = on != 0; if (on != detour_memo_on) { dce_memset(dmemo, 0, sizeof dmemo); dmemo_next = 0; } detour_memo_on = on; }
void ai_detour_memo_stats(uint32_t out[3]) { dce_memcpy(out, dmemo_stat, sizeof dmemo_stat); }
static void dmemo_key(const gameplay_actor_t *a, const float from[3], const float target[3], int16_t k[5]) {
    k[0] = (int16_t)shz_floorf(from[0] * DMEMO_CELLS_PER_WU); k[1] = (int16_t)shz_floorf(from[1] * DMEMO_CELLS_PER_WU); k[2] = (int16_t)shz_floorf(a->pos[2]);   /* the height of the unit (a ring search's `from` is xy only) */
    k[3] = (int16_t)shz_floorf(target[0] + 0.5f); k[4] = (int16_t)shz_floorf(target[1] + 0.5f);
}
static int dmemo_get(const gameplay_actor_t *a, const float target[3], float pt[2]) {   /* 1 a detour (pt), 2 none, 0 not known */
    int16_t k[5];
    dmemo_key(a, a->pos, target, k);
    for (int i = 0; i < DMEMO_N; i++)
        if (dmemo[i].state && dmemo[i].cx == k[0] && dmemo[i].cy == k[1] && dmemo[i].cz == k[2] && dmemo[i].tx == k[3] && dmemo[i].ty == k[4] && dmemo[i].kind == a->kind && steer_tick - dmemo[i].tick <= DMEMO_TICKS) {
            if (dmemo[i].state == 1) { pt[0] = dmemo[i].pt[0]; pt[1] = dmemo[i].pt[1]; dmemo_stat[0]++; } else dmemo_stat[1]++;
            return dmemo[i].state;
        }
    return 0;
}
static void dmemo_put(const gameplay_actor_t *a, const float from[3], const float target[3], int found, const float pt[3]) {
    int16_t k[5];
    dmemo_key(a, from, target, k);
    const unsigned i = dmemo_next++ % DMEMO_N;
    dmemo[i].cx = k[0]; dmemo[i].cy = k[1]; dmemo[i].cz = k[2]; dmemo[i].tx = k[3]; dmemo[i].ty = k[4]; dmemo[i].kind = (uint8_t)a->kind; dmemo[i].state = found ? 1 : 2; dmemo[i].tick = steer_tick;
    if (found) { dmemo[i].pt[0] = pt[0]; dmemo[i].pt[1] = pt[1]; }
    dmemo_stat[2]++;
}
static void nav_plan(const ai_world_t *w, nav_cache_t *nc, const gameplay_actor_t *a, const float dest[3]) {
    nc->index = 0; nc->count = 0; nc->phase = 0; nc->retry = 0; nc->plan_gen++;
    dce_memcpy(nc->dest, dest, sizeof(nc->dest));
    nc->dest_cluster = (int16_t)cluster_of(w, dest);
    if (w && w->nav) {
        /* the route from the body, not from the feet: the mover leaves the feet exactly on the floor plane, where the cluster lookup (coll_point_leaf) answers
         * "solid", -1, so ai_nav_path found no route and the unit walked straight at its destination through the wall (a10 cryo tech: past door_3's jamb
         * along the bay wall). Both points are looked up AI_PATH_LIFT over the floor, as cluster_of does. */
        float from[3] = { a->pos[0], a->pos[1], a->pos[2] + AI_PATH_LIFT }, to[3] = { dest[0], dest[1], dest[2] + AI_PATH_LIFT };
        int n = ai_nav_path(w->nav, from, to, nc->pts, MAX_PATH);
        nc->count = n > 0 ? (uint8_t)n : 0;
        if (n < 0) nc->retry = PLAN_RETRY_TICKS;   /* no route (a unit slid outside every cluster for a moment): look again soon */    }
}

static ai_body_trace_actor_fn body_trace_actor_fn;
void ai_set_body_trace_actor(ai_body_trace_actor_fn fn) { body_trace_actor_fn = fn; }
/* F-HITCH-PROBES (Lead ruling 2026-11-06, docs/EXECUTIVEACTIONS.md; DEPARTURE, hardware limit): the corner skip's body probes are budgeted per tick. OpenCE smooths a path once,
 * when it is built (path.c:949), with no body sweep: the skip is the port's construct and a crowd that reaches new waypoints in one tick (d40a: 14 hitches, 70 % in amove_probe)
 * ran up to 2 x 24 mover chunks each. Past SKIP_BUDGET probes a tick the unit keeps its leg (it walks to the waypoint it has, unsmoothed) and asks again the next tick; after
 * SKIP_MAX_WAIT ticks it probes whatever the budget, so no unit starves. The stuck detour and the reachability penalty are never budgeted. ai_set_skip_budget(0): no budget. */
#define SKIP_BUDGET 4
#define SKIP_MAX_WAIT 4
static int skip_budget_per_tick = SKIP_BUDGET, skip_budget_left = SKIP_BUDGET;
static uint32_t skip_deferred_count;
void ai_set_skip_budget(int per_tick) { skip_budget_per_tick = per_tick > 0 ? per_tick : 0; }
uint32_t ai_skip_deferred(void) { return skip_deferred_count; }
int ai_probe_caller;   /* AI_PROBE_*: which steering question the body probe answers (the HITCHM row) */
static float body_reach(const ai_world_t *w, const gameplay_actor_t *a, const float from[3], const float to[3]) {   /* 0..1: how far the body gets */
    /* #383: a flyer's question is OpenCE's 3D one (actor_firing_position.c:597-621 post_evaluator_global -> ai/path.c:695 path_3d_available, actor_moving.c:1960-1970 the path):
     * from its body (its pos is the body centre) to the point itself, z kept; level.c answers it with one BSP ray, never the walk */
    const int fly = gp_kind_flies(a->kind);
    float f[3] = { from[0], from[1], fly ? from[2] : a->pos[2] + AI_PATH_LIFT }, t[3] = { to[0], to[1], fly ? to[2] : a->pos[2] + AI_PATH_LIFT };
    PERF_ADD(trace_steer);
    if (body_trace_actor_fn) return body_trace_actor_fn(w->user, a, f, t);
    return w->body_trace(w->user, f, t);
}
static int body_walk(const ai_world_t *w, const gameplay_actor_t *a, const float from[3], const float to[3]) { return body_reach(w, a, from, to) >= 0.999f; }

/* #122 ASYNC PICK (Lead ruling 2026-11-08; DEPARTURE, timing only, F-STEER-BUDGET): on the Dreamcast one mover call of a probe costs ~1.5 ms (cold cache), a 24 chunk walk ~38 ms (her
 * a50 boots: 2-4 picks a tick at the start, 76-151 ms). The position pick's reach test is a job the level runs AI_PROBE_TICK_CALLS mover calls a tick, oldest first (the same answer to
 * the bit: actor_mover.c probe_run); AI_PROBE_WAITS at once, one a unit, each at most AMOVE_PROBE_WORK_CAP calls, so an answer comes within AI_PROBE_WAITS x 32 / AI_PROBE_TICK_CALLS
 * = 128 ticks (4 s). Until it is in, the candidate has no penalty (OpenCE ranks firing positions with no body walk at all: actor_firing_position.c, on the pathfinding surface); a blocked
 * answer goes into the PICK MEMO, and for the position the unit holds it chooses again at its next timeslice. The stuck detour, the danger walk and the corner skip stay immediate
 * (a detour that waited for its answers left the unit rubbing the wall: ai_walk rubbing and arrival tests). No level hook (a host test without one): the immediate probe. */
static ai_probe_start_fn probe_start_fn;
static ai_probe_poll_fn probe_poll_fn;
static ai_probe_cancel_fn probe_cancel_fn;
static ai_probe_pump_fn probe_pump_fn;
void ai_set_body_probe_async(ai_probe_start_fn start, ai_probe_poll_fn poll, ai_probe_cancel_fn cancel, ai_probe_pump_fn pump) {
    probe_start_fn = start; probe_poll_fn = poll; probe_cancel_fn = cancel; probe_pump_fn = pump;
}
static int body_reach_start(const ai_world_t *w, const gameplay_actor_t *a, const float from[3], const float to[3]) {   /* a handle, -1 none (probe now), -2 busy */
    if (!probe_start_fn || !probe_poll_fn || !body_trace_actor_fn || !w || gp_kind_flies(a->kind)) return -1;   /* #383: a flyer's ray is asked now (body_reach) */
    float f[3] = { from[0], from[1], a->pos[2] + AI_PATH_LIFT }, t[3] = { to[0], to[1], a->pos[2] + AI_PATH_LIFT };
    PERF_ADD(trace_steer);
    return probe_start_fn(w->user, a, f, t, ai_probe_caller);
}

/* The stuck unit's way round: of six headings turned 45, 90 and 135 degrees either side of the goal, the one the body can walk for `length`
 * that ends nearest the destination. Returns 0 when every heading is blocked. #122 DETOUR RINGS: the headings of rings first .. first + count - 1 (ring 0: +-45,
 * 1: +-90, 2: +-135), scored against *best (the caller's running best, 1.0e30 at the start); out is written only for a heading that beats it. */
static int pick_detour(const ai_world_t *w, const gameplay_actor_t *a, const float target[3], const float dest[3], float length, int first, int count, float *best_io, float out[3]) {
    static const float turn[6] = { 0.7853982f, -0.7853982f, 1.5707963f, -1.5707963f, 2.3561945f, -2.3561945f };
    float base = shz_atan2f(target[1] - a->pos[1], target[0] - a->pos[0]);
    float best = *best_io;
    int found = 0;
    for (int k = first * 2; k < (first + count) * 2; k++) {
        shz_sincos_t sc = shz_sincosf(base + turn[k]);
        float end[3] = { shz_fmaf(sc.cos, length, a->pos[0]), shz_fmaf(sc.sin, length, a->pos[1]), a->pos[2] };
        float reach = body_reach(w, a, a->pos, end);
        if (reach < DETOUR_MIN_REACH) continue;   /* a heading the body only half walks (a slide along a wall) still gets it out; the goal is where it gets to */
        end[0] = shz_lerpf(a->pos[0], end[0], reach); end[1] = shz_lerpf(a->pos[1], end[1], reach);
        /* a full walk is preferred to a partial one: any heading the body walks all of beats every heading it is stopped on (the probe's reach is progress along
         * the heading, so a stopped heading's end is where it stopped; ranking it by that end alone sent a grunt into the cryo pod base it was stuck on) */
        float d = dist2d(end, dest) + (1.0f - reach) * length * DETOUR_PARTIAL_COST;
        if (d < best) { best = d; dce_memcpy(out, end, sizeof(end)); found = 1; }
    }
    *best_io = best;
    return found;
}

/* #122 DETOUR RINGS (DEPARTURE, timing only, F-STEER-BUDGET; the detour itself is a Dreamcast substitute, see the steering note): a50 boot (episode 2) showed the
 * stuck detour's six probes in one tick at 30 chunks, 55 ms. The search runs one ring of two headings a tick (+-45, then +-90, then +-135) and takes the best of all six after
 * the third (DETOUR_SPREAD 2, the same pick as all six at once), so a strike costs at most two probes a tick; the unit holds where it stands meanwhile (steer_to). Taking the
 * first ring with a way round (DETOUR_SPREAD 1) rubbed walls more (ai_walk walks 84.6 -> 127.6 thwarted per 100 wu). nc->detour holds the best so far. Returns 1: a way round
 * is in nc->detour; 0: the next ring next tick; -1: every heading blocked. */
static int detour_search(const ai_world_t *w, const gameplay_actor_t *a, nav_cache_t *nc, const float target[3], const float dest[3]) {
    for (;;) {
        if (pick_detour(w, a, target, dest, nc->detour_len, nc->detour_ring - 1, 1, &nc->detour_best, nc->detour)) nc->detour_found = 1;
        nc->detour_tick = (uint8_t)steer_tick;
        const int last = nc->detour_ring >= DETOUR_RINGS;
        nc->detour_ring = last ? 0 : (uint8_t)(nc->detour_ring + 1);
        if (nc->detour_found && (last || DETOUR_SPREAD == 1)) { nc->detour_ring = 0; return 1; }
        if (last) return -1;
        if (DETOUR_SPREAD) return 0;
    }
}

/* Sets the unit's goal toward `dest` (the next path point, or a detour). Returns 1 when the unit has given up on reaching it (stuck
 * GIVE_UP_STRIKES times in a row): a caller with an alternative (another firing position) takes it.
 * follow: dest is a BODY the unit tracks (its target prop; chase and charge). The plan, the strikes, the stuck window and a detour in progress belong to "walking at this
 * body", not to the exact bytes of the point: keyed on those bytes, a player who moves made a new key every few ticks (sense() rewrites last_target as the player moves) and
 * each key reset them, so a Flood form rubbing a wall never completed a stuck window or a detour while the player ran about. Now a tracked body that moves less than
 * FOLLOW_REPLAN_DIST changes nothing (the last leg already aims at the live `dest`); beyond it the path is planned again only when the body's CLUSTER changed (the route
 * is a chain of clusters, ai_nav_path), and a unit that had given up (stuck GIVE_UP_STRIKES times) tries again, because the body it could not reach has moved.
 * Dreamcast cost control, not an OpenCE rule: OpenCE re-paths a prop destination from actor_move_to_prop / actor_path_refresh (actor_moving.c) on the actor's timeslice
 * and keeps the actor's thwarted state (control.movement_thwarted) across it; the port's A* over the portals is the dear call, so it runs on a cluster change only. */
#define FOLLOW_REPLAN_DIST 1.0f      /* wu a tracked body moves before the unit looks at its route again */
static int steer_to(const ai_world_t *w, gameplay_actor_t *a, int slot, const float dest[3], int follow) {
    if (slot >= 0 && slot < GP_MAX_ACTORS && (hold_mask >> slot & 1u)) { a->goal_valid = 0; return 0; }   /* F-D40-RUN-FREEZE: no plan, no strike, no detour probe (a command list's walk waits) */
    nav_cache_t *nc = &nav_cache[slot];
    uint32_t key = follow ? follow_key(a->id) : dest_key(a->id, dest);
    if (nc->key == key && dist2d(a->pos, nc->seen) > TELEPORT_DIST) nc->key = 0;   /* moved by something other than its own walking: start the plan and the strikes afresh */
    nc->seen[0] = a->pos[0]; nc->seen[1] = a->pos[1];
    if (nc->key != key) {
        nc->key = key; nc->strikes = 0; nc->detour_ticks = 0; nc->window = 0; nc->detour_ring = 0;
        nc->ref[0] = a->pos[0]; nc->ref[1] = a->pos[1];
        nav_plan(w, nc, a, dest);
    } else {
        if (follow && dist3(dest, nc->dest) > FOLLOW_REPLAN_DIST) {
            if (nc->strikes >= GIVE_UP_STRIKES) { nc->strikes = 0; nc->window = 0; nc->ref[0] = a->pos[0]; nc->ref[1] = a->pos[1]; }   /* given up on a body that has since moved: try again */
            if (cluster_of(w, dest) != nc->dest_cluster) nav_plan(w, nc, a, dest);   /* another route */
            else dce_memcpy(nc->dest, dest, sizeof(nc->dest));                            /* the same route, measured from here on */
        }
        if ((nc->retry && !--nc->retry) || (nc->count == MAX_PATH && nc->index >= nc->count)) {
            nav_plan(w, nc, a, dest);   /* the failed plan is tried again; a path cut short at MAX_PATH points ran out: plan on from here */
        }
    }
    if (nc->detour_ticks) {   /* heading round an obstacle: nothing else until it is reached or the time is up */
        if (--nc->detour_ticks && dist2d(a->pos, nc->detour) >= PATH_ARRIVE) {
            dce_memcpy(a->goal, nc->detour, sizeof(a->goal));
            a->goal_valid = 1;
            return 0;
        }
        nc->detour_ticks = 0; nc->window = 0; nc->ref[0] = a->pos[0]; nc->ref[1] = a->pos[1];
    }
    while (nc->index < nc->count && dist2d(a->pos, nc->pts[nc->index]) < PATH_ARRIVE) { nc->index++; nc->phase = 0; }
    /* Path smoothing (path_smoothing.c:587): a waypoint is dropped when the BODY can walk straight to the one after it (the last waypoint: to the
     * destination). WP7: this swept a zero radius ray before, which cut corners the 0.2 wu body then rubbed against. Dreamcast: tested once on
     * every new waypoint and then every 8 ticks, not every tick (PERF_PLAN phase 7 item 4), and only while a body trace is supplied.
     * PERF_PLAN phase 6 item 4 (OpenCE re-verified 2026-10-19): OpenCE smooths a path once, when it is built (path.c:949 path_smooth, on the
     * pathfinding surface, no ray), and its per-tick steering is 2D math only (actor_moving.c:2104-2164 actor_destination_update: a step is
     * reached within 0.15 wu, or 0.25 wu across the next step while movement is thwarted). So the body sweep runs once per waypoint (a new plan
     * or a reached waypoint), never again while the unit walks the same leg; the 8 tick re-test is gone. */
    if (skip_async_on && probe_start_fn && w && w->body_trace && nc->index < nc->count && nc->phase == 0 && !gp_kind_flies(a->kind)) {   /* #441 AI SKIP ASYNC: one job a unit, the leg it has meanwhile */
        int q = -1, mine = 0;
        for (int k = 0; k < AI_SKIP_WAITS; k++) { if (skip_wait[k].h && skip_wait[k].slot == slot) mine = 1; else if (!skip_wait[k].h && q < 0) q = k; }
        if (!mine && q >= 0) {
            const float *next = (unsigned)nc->index + 1u < nc->count ? nc->pts[nc->index + 1] : dest;
            ai_probe_caller = AI_PROBE_SKIP;
            const int h = body_reach_start(w, a, a->pos, next);
            ai_probe_caller = AI_PROBE_OTHER;
            if (h >= 0) {   /* -1: it cannot, -2: every job is busy: the unit asks again next tick */
                skip_wait[q].h = (int16_t)(h + 1); skip_wait[q].slot = (int8_t)slot; skip_wait[q].index = nc->index; skip_wait[q].plan_gen = nc->plan_gen; skip_wait[q].key = nc->key;
                dce_memcpy(skip_wait[q].from, a->pos, sizeof(skip_wait[q].from));
                nc->phase = 2; skip_async_stat[0]++;
            }
        }
    } else if (w && w->body_trace && nc->index < nc->count && nc->phase == 0) {
        if (!skip_budget_per_tick || skip_budget_left > 0 || nc->skip_wait >= SKIP_MAX_WAIT) {
            nc->phase = 1; nc->skip_wait = 0;
            ai_probe_caller = AI_PROBE_SKIP;
            for (int guard = 0; guard < 2 && nc->index < nc->count; guard++) {
                const float *next = (unsigned)nc->index + 1u < nc->count ? nc->pts[nc->index + 1] : dest;
                if (skip_budget_left > 0) skip_budget_left--;
                if (!body_walk(w, a, a->pos, next)) break;
                nc->index++;
            }
            ai_probe_caller = AI_PROBE_OTHER;
        } else {   /* F-HITCH-PROBES: the tick's budget is spent: the leg it has, the skip next tick */
            if (nc->skip_wait < 255) nc->skip_wait++;
            skip_deferred_count++;
        }
    }
    const float *target = nc->index < nc->count ? nc->pts[nc->index] : dest;
    int found = 0;
    if (nc->detour_ring && ((uint8_t)((uint8_t)steer_tick - nc->detour_tick) != 1u || dist2d(a->pos, nc->detour_from) > DETOUR_MEMO_DIST))
        nc->detour_ring = 0;   /* #122 (Parity): a search the unit walked away from, or one a tick went by without, is dropped (its rings were probed from elsewhere) */
    if (nc->detour_ring && !detour_budget_take(nc)) {   /* #441 AI DETOUR BUDGET: the tick's rings are spent: the search waits (it is kept: the tick stamp is renewed), the unit holds below */
        nc->detour_tick = (uint8_t)steer_tick;
    } else if (nc->detour_ring) {   /* #122 DETOUR RINGS: the next ring of the search a strike began */
        ai_probe_caller = AI_PROBE_DETOUR;
        found = w && w->body_trace ? detour_search(w, a, nc, target, dest) : -1;
        ai_probe_caller = AI_PROBE_OTHER;
        if (detour_memo_on && found != 0) dmemo_put(a, nc->detour_from, target, found > 0, nc->detour);
        if (found < 0) { nc->detour_none = nc->strikes; nc->detour_from[0] = a->pos[0]; nc->detour_from[1] = a->pos[1]; nc->detour_base = shz_atan2f(target[1] - a->pos[1], target[0] - a->pos[0]); }
    }
    /* Stuck: the body was blocked for STUCK_BLOCKED_TICKS moves in a row (movement thwarted), or covered under STUCK_MIN_PROGRESS in a
     * STUCK_WINDOW while it was told to go. The plan is made again from where it stands, and a detour is tried. */
    /* CROWD PROBES (her perf order 2026-11-15 via Lead; DEPARTURE perf, F-CROWD-PROBES): a unit that follows a body (chase, charge) and is within STUCK_NEAR_BODY of it is
     * pressed against its target or the crowd round it, not stuck. Junior's crowd bench (20 Flood combat forms charging the player on d40f): 830 of 914 detour probes ran
     * within 1 wu of the player, and the detour search is the port's own (OpenCE has none: actor_moving.c keeps control.movement_thwarted and steers with 2D math). There the
     * unit keeps pressing in: no strike, no detour ring, its window starts again. */
    if (near_body_rule && follow && found <= 0 && dist2d(a->pos, dest) < STUCK_NEAR_BODY) { nc->window = 0; nc->ref[0] = a->pos[0]; nc->ref[1] = a->pos[1]; }
    else if (found <= 0 && (++nc->window >= STUCK_WINDOW || a->blocked >= STUCK_BLOCKED_TICKS)) {
        float moved = dist2d(a->pos, nc->ref);
        if (a->blocked >= STUCK_BLOCKED_TICKS || moved < STUCK_MIN_PROGRESS) {
            if (nc->strikes < 255) nc->strikes++;
            if (nc->strikes < GIVE_UP_STRIKES) {
                nav_plan(w, nc, a, dest);
                /* #122 (a50 log: one blocked unit, a hitch every STUCK_BLOCKED_TICKS): a unit stuck on the same spot, toward the same heading, that found no detour there at this
                 * length or a longer one, finds none again (the world has not moved: the six probes would give the same six answers); it goes on to its next strike. */
                const float base = shz_atan2f(target[1] - a->pos[1], target[0] - a->pos[0]);
                const int known_none = nc->detour_none >= nc->strikes && dist2d(a->pos, nc->detour_from) < DETOUR_MEMO_DIST && shz_fabsf(base - nc->detour_base) < DETOUR_MEMO_TURN;
                float memo_pt[2];
                const int memo_r = detour_memo_on ? dmemo_get(a, target, memo_pt) : 0;   /* #441 DETOUR MEMO */
                if (memo_r == 1) { nc->detour[0] = memo_pt[0]; nc->detour[1] = memo_pt[1]; nc->detour[2] = a->pos[2]; found = 1; }
                if (!known_none && memo_r == 0 && !nc->detour_ring && w && w->body_trace) {   /* #122 DETOUR RINGS: a new search, its first ring now */
                    nc->detour_ring = 1; nc->detour_found = 0; nc->detour_len = DETOUR_LENGTH * (float)nc->strikes; nc->detour_best = 1.0e30f;
                    nc->detour_none = 0; nc->detour_from[0] = a->pos[0]; nc->detour_from[1] = a->pos[1];   /* where it began (the memo of an earlier spot is not this one: known_none) */
                    ai_probe_caller = AI_PROBE_DETOUR;
                    if (detour_budget_take(nc)) found = detour_search(w, a, nc, target, dest);
                    else nc->detour_tick = (uint8_t)steer_tick;   /* #441 AI DETOUR BUDGET: the first ring next tick (the search is set up, the unit holds below) */
                    ai_probe_caller = AI_PROBE_OTHER;
                    if (found < 0) { nc->detour_none = nc->strikes; nc->detour_from[0] = a->pos[0]; nc->detour_from[1] = a->pos[1]; nc->detour_base = base; }
                    if (detour_memo_on && found != 0) dmemo_put(a, a->pos, target, found > 0, nc->detour);
                }
                if (found > 0) nc->detour_none = 0;
                if (found > 0) {
                    dce_memcpy(a->goal, nc->detour, sizeof(a->goal));
                    nc->detour_ticks = DETOUR_TICKS;
                    a->goal_valid = 1;
                    a->blocked = 0; nc->window = 0; nc->ref[0] = a->pos[0]; nc->ref[1] = a->pos[1];
                    return 0;
                }
                target = nc->index < nc->count ? nc->pts[nc->index] : dest;
            }
            a->blocked = 0;
        } else if (moved >= 2.0f * STUCK_MIN_PROGRESS) nc->strikes = 0;
        nc->window = 0; nc->ref[0] = a->pos[0]; nc->ref[1] = a->pos[1];
    }
    if (nc->detour_ring && !found) {   /* #122 DETOUR RINGS: the search goes on next tick; the unit holds where it is (pushing on would rub the wall it is stuck on) */
        dce_memcpy(a->goal, a->pos, sizeof(a->goal));
        a->goal_valid = 1;
        return 0;
    }
    if (found > 0) {   /* #122 DETOUR RINGS: a later ring found the way round */
        nc->detour_none = 0;
        dce_memcpy(a->goal, nc->detour, sizeof(a->goal));
        nc->detour_ticks = DETOUR_TICKS;
        a->goal_valid = 1;
        a->blocked = 0; nc->window = 0; nc->ref[0] = a->pos[0]; nc->ref[1] = a->pos[1];
        return 0;
    }
    dce_memcpy(a->goal, target, sizeof(a->goal));
    a->goal_valid = 1;
    return nc->strikes >= GIVE_UP_STRIKES;
}

static int steer(const ai_world_t *w, gameplay_actor_t *a, int slot, const float dest[3]) { return steer_to(w, a, slot, dest, 0); }

/* Danger zone of a moving vehicle (the marines that stood in a Warthog's way and were run over, b30 boot 2026-11-05). OpenCE ai/actions.c:4440-4780 actor_action_try_avoid_danger:
 * the zone is the vehicle's origin to where it is in 45 ticks (actor_perception.c:4981, a sphere of danger_radius = its bounding radius round that line); an actor whose body is within
 * danger_radius + 3.5 of the line (:4531 within_escape_radius) leaves it: actor_action_find_escape_from_danger picks the side, the actor dives (urgency < 30, dive clips) or walks off
 * (action_avoid). DEPARTURE (clips): an actor with no baked dive / evade clip (danger_dive: a10's trimmed graphs, b30's sword class, a crouched actor) escapes by the walk off, at the unit's own speed, out to
 * danger_radius + 4.5 (1 wu past the escape radius). No state: the point is made again each tick from the live line, nothing to store (bss 0). */
static void discard_position(ai_unit_t *u, int i);
static ai_vehicle_danger_fn vehicle_danger_fn;
void ai_set_vehicle_danger(ai_vehicle_danger_fn fn) { vehicle_danger_fn = fn; }
static int grenade_flee;   /* 1: units notice a live grenade and flee it (ai_set_grenade_flee) */
void ai_set_grenade_flee(int on) { grenade_flee = on != 0; }
static int grenade_probe;   /* 0: a grenade walk is checked by two rays; 1: by the mover's probe */
void ai_set_grenade_probe(int on) { grenade_probe = on != 0; }
/* #122 GREN STAGGER (2026-11-08, F-GRENADE-STAGGER; DEPARTURE, timing only): OpenCE asks every unit about the grenade each tick and finds the escape with its probes at once
 * (actions.c:4432 handle_danger_avoidance, :3999 find_escape). With the flee on and this on (the default), for a grenade's zone only (a vehicle's keeps the OpenCE path):
 * a unit not walking off asks on its own tick of GREN_STAGGER ((tick + slot) % 4), its acknowledgement counting the 4 ticks (the notice lands 28-31 ticks after sight, OpenCE 29);
 * the decision is the heading only (no probe): the walk goes to the side away from the line, and the probe that confirms it comes at the unit's next look, under the steer budget;
 * blocked: OpenCE's left, then right, of the alignment (actions.c:4048-4080: tangential round a grenade at rest), each the same way; none: it stands (:4678-4681 no safe
 * direction) until its next re-look. A walk re-looks (re-probes) every GREN_RELOOK ticks (500 ms). The dive, in the zone, is asked as before, on its look ticks. Leftover: a unit
 * reacts up to 3 ticks (100 ms) late, notices 1 tick early to 2 late, walks up to 3 ticks before its probe says the side is blocked. 0: the OpenCE timing (the F-AI-GRENADE-DANGER host tests).
 * bss 4 B: the cache's live byte keeps the state (GREN_WALK, GREN_STAND), two bytes of its padding the side and the confirm. */
#ifndef AI_GREN_STAGGER
#define AI_GREN_STAGGER 1   /* -DAI_GREN_STAGGER=0: compiled out, the OpenCE timing at the old code size (her A / B: the PARITYTEST B image; ai.o text +961 B with it in) */
#endif
#if AI_GREN_STAGGER
static int gren_stagger = 1;
void ai_set_grenade_stagger(int on) { gren_stagger = on != 0; }
#else
#define gren_stagger 0
void ai_set_grenade_stagger(int on) { (void)on; }
#endif
#define GREN_STAGGER 4u
#define GREN_RELOOK 15u
#define GREN_WALK 2u    /* flee_cache live: gren_escape's walk (1 is danger_escape's) */
#define GREN_STAND 3u   /* flee_cache live: no side walks: stands until the re-look */
static void gren_drop(int slot) { if (flee_cache[slot].live >= GREN_WALK || (flee_cache[slot].live == 1 && flee_cache[slot].side)) flee_cache[slot].live = 0; }   /* a grenade's cached walk goes, a vehicle's stays */
#if AI_GREN_STAGGER
static int gren_look(int slot) { return ((steer_tick + (uint32_t)slot) & (GREN_STAGGER - 1u)) == 0u; }
#endif
#define DANGER_PREDICT 45.0f      /* actor_perception.c:4981 */
#define DANGER_ESCAPE_MARGIN 3.5f /* actions.c:4531 */
#define DANGER_CLEAR_MARGIN 1.0f  /* past the escape radius, so the walk ends outside it */
#define DANGER_LOG_CAP 24
/* F-AI-GRENADE-DANGER: the grenade zone (gameplay_grenade_zone) goes through the same walk. OpenCE notices it per actor (actor_perception.c:6194-6260): an owner who is not an enemy
 * (hostility 1) or the actor itself (2) notices at once; an enemy's grenade after the 30-tick acknowledgement timer (:5421, counted while perceived: within ai_perception_radius 8 wu,
 * :5069-5100, with a clear line) by one roll against notice_projectile_chance (:6226-6230), a failed roll is not repeated for that zone. State: one byte a slot (32 B bss), 0 = no zone;
 * the zone is not tracked per projectile (a second grenade while the first holds the actor keeps the state). The dive: GREN_DIVE_OK (the grenade_dive_chance roll at the notice), danger_dive. */
#define GREN_COUNT 31u
#define GREN_DIVE_OK 32u   /* allow_dive_evasion of the held zone, decided at the notice (grenade_zone) */
#define GREN_ROLLED 64u
#define GREN_NOTICED 128u
#define GREN_ACK_TICKS 30u
#define GREN_PERCEIVE 8.0f
static uint8_t gren_live[GP_GREN_LIVE];   /* the live grenades of this ai_update (gameplay_live_grenades), scanned once for all actors */
static int gren_n;
/* The body's place against a zone's line (OpenCE point_to_line_distance_squared3d): ex ey ez the vector from the nearest point of the segment origin -> origin + velocity x 45 to the body,
 * hlen its horizontal length, dist its length (3D for a flying zone, 2D for a vehicle: it is on the ground), dx dy the line's horizontal delta. */
typedef struct { float ex, ey, ez, hlen, dist, dx, dy; } zone_line_t;
static void zone_line(const float pos[3], const float zone[8], int flying, zone_line_t *l) {   /* pos: the body, or a point of the escape probe (find_escape) */
    const float *o = zone, *v = zone + 3;
    const float dx = v[0] * DANGER_PREDICT, dy = v[1] * DANGER_PREDICT, dz = flying ? v[2] * DANGER_PREDICT : 0.0f, len2 = shz_vec3_magnitude_sqr(shz_vec3_init(dx, dy, dz));
    const float rx = pos[0] - o[0], ry = pos[1] - o[1], rz = flying ? pos[2] - o[2] : 0.0f;
    float t = len2 > 1.0e-8f ? shz_divf(shz_vec3_dot(shz_vec3_init(rx, ry, rz), shz_vec3_init(dx, dy, dz)), len2) : 0.0f;   /* along the line, 0..1 */
    t = shz_saturatef(t);   /* finite: a guarded divide of finite values */
    l->ex = pos[0] - shz_fmaf(dx, t, o[0]); l->ey = pos[1] - shz_fmaf(dy, t, o[1]); l->ez = shz_fmaf(-dz, t, rz);
    l->hlen = shz_vec2_magnitude(shz_vec2_init(l->ex, l->ey));
    l->dist = shz_hypotf(l->hlen, l->ez);
    l->dx = dx; l->dy = dy;
}
/* The grenade zone of this actor (OpenCE keeps one zone per actor, the nearest: actor_perception.c:5391-5394; the port asks each live grenade): `zone` is the nearest one whose line holds the actor
 * (within radius + 3.5, the reaction's test), else the nearest by origin. The notice state counts on that zone; 1 when it is noticed AND holds the actor. */
static int grenade_zone(const ai_world_t *w, gameplay_t *g, const gameplay_actor_t *a, int slot, float zone[9], unsigned steps) {   /* steps: the perceived ticks one ask counts (1; GREN_STAGGER on a staggered look) */
    float near_zone[9], hold_zone[9], near_d2 = 1.0e30f, hold_d = 1.0e30f;
    int have_near = 0, have_hold = 0;
    for (int k = 0; k < gren_n; k++) {
        float z[9];
        if (!gameplay_grenade_zone(g, a, slot, gren_live[k], z)) continue;
        const float d2 = shz_vec3_distance_sqr(shz_vec3_init(z[0], z[1], z[2]), shz_vec3_init(a->pos[0], a->pos[1], a->pos[2]));
        if (d2 < near_d2) { near_d2 = d2; dce_memcpy(near_zone, z, sizeof(z)); have_near = 1; }
        zone_line_t l;
        zone_line(a->pos, z, 1, &l);
        if (l.dist < z[6] + DANGER_ESCAPE_MARGIN && l.dist < hold_d) { hold_d = l.dist; dce_memcpy(hold_zone, z, sizeof(z)); have_hold = 1; }
    }
    if (!have_near) { grenade_ack[slot] = 0; return 0; }
    dce_memcpy(zone, have_hold ? hold_zone : near_zone, 9 * sizeof(float));
    uint8_t s = grenade_ack[slot];
    const uint8_t was = s;
    if (!(s & GREN_NOTICED)) {
        if (zone[7] > 0.5f) s |= GREN_NOTICED;   /* hostility != 0: noticed at once (:6192-6199) */
        else if (!(s & GREN_ROLLED)) {
            if (shz_vec3_distance_sqr(shz_vec3_init(zone[0], zone[1], zone[2]), shz_vec3_init(a->pos[0], a->pos[1], a->pos[2])) < GREN_PERCEIVE * GREN_PERCEIVE) {
                const float eye[3] = { a->pos[0], a->pos[1], a->pos[2] + 0.6f };
                if (!w->trace || w->trace(w->user, eye, zone) >= 0.999f) {
                    if ((s & GREN_COUNT) + steps < GREN_ACK_TICKS) s = (uint8_t)(s + steps);
                    else { s |= GREN_ROLLED; if (gameplay_random_unit(g) < gameplay_notice_projectile(a)) s |= GREN_NOTICED; }
                }
            }
        }
    }
    if ((s & GREN_NOTICED) && !(was & GREN_NOTICED) && (zone[7] > 0.5f || gameplay_random_unit(g) < gameplay_grenade_dive_chance(a))) s |= GREN_DIVE_OK;   /* actor_perception.c:6240-6256: an owner who is no enemy allows the dive, an enemy's grenade by one roll against dive from grenade chance, both at the notice */
    grenade_ack[slot] = s;
    return have_hold && (s & GREN_NOTICED) != 0;
}
/* 1 when the actor is walking out of a vehicle's or a grenade's way this tick (a->goal set); the distance of the body to the line decides. A fighting actor keeps its facing and fire (no
 * GP_AI_OBEY: gameplay.c walks to the goal and still aims, move_actor goal_valid branch). */
/* F-PARITY-EVADE: the dive (actions.c:4433 handle_danger_avoidance, a body within the danger radius). urgency = fast_vector_intersection_with_sphere (real_math.c:462) of the zone's line
 * against a sphere of the danger radius round the body, x 45 (a vehicle's zone is on the ground: its z is dropped like zone_line's). find_escape (:3999) probes the unit's dive distance
 * to its left and right of the line's alignment (the zone's reverse velocity, else the way to the zone, else the facing), picks by ledge / clear / 0.3 wu of distance, a tie by a roll;
 * should_dive (:4707-4731): a projectile when a clear side exists and urgency < 7, or urgent (urgency 0 and < 20 ticks to go); a vehicle only when urgent (urgency < 30). try_to_dive
 * (:3495) scores the six clips against the evade direction (global_dive_animation_table :673, best > -0.5, the first of a tie), turns the body along the clip and starts it.
 * DEPARTURES: the probe is the walk of the body to the evade point (body_reach), not the pill test, no height-delta rule, no ledge dive (dive_off_ledges: 0 / 8 wu, the bit is not exported);
 * the body takes the alignment facing at once (OpenCE snaps it too: units.c:8823-8831, :9309-9340, no turn rate); a back dive faces away from the evade direction so the clip moves along it
 * (OpenCE passes the evade vector for front AND back, actions.c:3633-3644: an ADAPTATION, not motion-equal if the back clip moves backward; the tag is unread); the roll is one per notice byte, OpenCE rolls once per danger zone and a nearer different grenade rebuilds the zone (actor_perception.c:5389-5408) and rolls again; no path_re_enters_danger; an actor with no such clip (a10's trimmed graphs, b30's sword class, a crouched actor: gameplay_actor_dive_ticks 0) keeps the walk-off. */
static float zone_urgency(const gameplay_actor_t *a, const float zone[8], int flying) {   /* ticks until the line reaches the body's sphere: 0 inside, 1e30 never */
    const float px = zone[0] - a->pos[0], py = zone[1] - a->pos[1], pz = flying ? zone[2] - a->pos[2] : 0.0f;
    const float vx = zone[3] * DANGER_PREDICT, vy = zone[4] * DANGER_PREDICT, vz = flying ? zone[5] * DANGER_PREDICT : 0.0f;
    const float c = shz_vec3_magnitude_sqr(shz_vec3_init(px, py, pz)) - zone[6] * zone[6];
    if (c < 0.0f) return 0.0f;
    const float b = shz_vec3_dot(shz_vec3_init(vx, vy, vz), shz_vec3_init(px, py, pz));
    if (b >= 0.0f) return 1.0e30f;
    const float q = shz_vec3_magnitude_sqr(shz_vec3_init(vx, vy, vz)), disc = b * b - q * c;
    if (disc <= 0.0f) return 1.0e30f;
    /* (-b - sqrt(disc)) / q == c / (-b + sqrt(disc)) (b < 0, c >= 0): no divide by q, which underflows shz_divf for a tiny q */
    return shz_divf(c, -b + shz_sqrtf(disc)) * DANGER_PREDICT;
}
static int danger_dive(const ai_world_t *w, gameplay_t *g, gameplay_actor_t *a, int slot, const float zone[9], int flying) {
    const float dd = gameplay_actor_dive_distance(a), radius = zone[6];
    if (dd <= 0.0f || !w->body_trace) return 0;
    const float urgency = zone_urgency(a, zone, flying);
    const int tue = flying ? (int)zone[8] : -1;
    const int urgent = flying ? (urgency == 0.0f && tue >= 0 && tue < 20) : urgency < 30.0f;
    /* #122: should_dive (:4707-4731) needs `urgent`, or a projectile with urgency < 7 (and a clear side): neither, and the two side probes below could not change the answer.
     * Leftover: the tie roll of two equal sides is not drawn then (a later gameplay_random_unit number moves by one; the outcome rules are the same). */
    if (!urgent && !(flying && urgency < 7.0f)) return 0;
    if (!steer_take(slot, 2)) return 0;   /* #122 STEER BUDGET: the dive waits a tick (the escape walk below still runs) */
    float ax = -zone[3], ay = -zone[4];   /* the alignment: away from the way the zone goes */
    float n = shz_vec2_magnitude(shz_vec2_init(ax, ay));
    if (n < 0.033333335f) { ax = zone[0] - a->pos[0]; ay = zone[1] - a->pos[1]; n = shz_vec2_magnitude(shz_vec2_init(ax, ay)); }
    shz_sincos_t sc = shz_sincosf(a->yaw);
    if (n == 0.0f) { ax = sc.cos; ay = sc.sin; n = 1.0f; }
    ax = shz_divf(ax, n); ay = shz_divf(ay, n);
    const float side_x[2] = { -ay, ay }, side_y[2] = { ax, -ax };   /* left, right of the alignment */
    int found[2], clear[2];
    float far_[2];
    for (int s = 0; s < 2; s++) {
        const float to[3] = { shz_fmaf(side_x[s], dd, a->pos[0]), shz_fmaf(side_y[s], dd, a->pos[1]), a->pos[2] };
        ai_probe_caller = AI_PROBE_DIVE;
        found[s] = body_reach(w, a, a->pos, to) >= 0.999f;
        ai_probe_caller = AI_PROBE_OTHER;
        zone_line_t l;
        zone_line(to, zone, flying, &l);
        far_[s] = l.dist;
        clear[s] = found[s] && l.dist > radius;
    }
    int side;
    if (found[0] && found[1]) {
        const float diff = far_[0] - far_[1];
        if (clear[0] > clear[1] || diff > 0.3f) side = 0;
        else if (clear[1] > clear[0] || diff < -0.3f) side = 1;
        else side = gameplay_random_unit(g) > 0.5f ? 0 : 1;
    } else if (found[0] || found[1]) side = found[0] ? 0 : 1;
    else return 0;   /* no safe direction */
    int should = urgent;
    if (flying && clear[side] && urgency < 7.0f) should = 1;
    if (!should) return 0;
    static const struct { uint8_t kind, dir; float bias; } table[6] = { { GP_DIVE_LEFT, 0, 1.5f }, { GP_DIVE_EVADE_LEFT, 0, 0.0f }, { GP_DIVE_RIGHT, 1, 1.5f }, { GP_DIVE_EVADE_RIGHT, 1, 0.0f }, { GP_DIVE_FRONT, 2, 1.5f }, { GP_DIVE_BACK, 3, 1.5f } };
    const float ex = side_x[side], ey = side_y[side];
    const shz_vec2_t ed = shz_vec2_init(ex, ey);
    const float side_d = shz_vec2_dot(ed, shz_vec2_init(-sc.sin, sc.cos)), fwd_d = shz_vec2_dot(ed, shz_vec2_init(sc.cos, sc.sin));
    const float desire[4] = { side_d, -side_d, fwd_d, -fwd_d };   /* left, right, forward, back of the body's facing */
    int best = -1;
    float best_score = -0.5f;
    for (int k = 0; k < 6; k++) {
        const float score = desire[table[k].dir] + table[k].bias;
        if (best_score < score && gameplay_actor_dive_ticks(g, a, table[k].kind)) { best = k; best_score = score; }
    }
    if (best < 0) return 0;
    float fx = ex, fy = ey;   /* the facing the clip is played from: left clip moves along the left of it, right clip the right of it */
    if (table[best].dir == 0) { fx = ey; fy = -ex; }
    else if (table[best].dir == 1) { fx = -ey; fy = ex; }
    else if (table[best].dir == 3) { fx = -ex; fy = -ey; }
    const float old_yaw = a->yaw;
    a->yaw = shz_atan2f(fy, fx);
    if (!gameplay_actor_dive(g, a, table[best].kind, w->combat)) { a->yaw = old_yaw; return 0; }
    if (danger_log_count < DANGER_LOG_CAP && !(danger_logged & (1u << slot))) { danger_logged |= 1u << slot; danger_log_count++; printf("AIDANGER: slot %d id %u dive kind %d urgency %.1f side %d %s\n", slot, (unsigned)a->id, table[best].kind, urgency > 999.0f ? 999.0 : (double)urgency, side, flying ? "grenade" : "vehicle"); }
    return 1;
}
static int danger_escape(const ai_world_t *w, gameplay_t *g, ai_unit_t *u, gameplay_actor_t *a, int slot, const float zone[9], int flying) {
    const float *v = zone + 3, radius = zone[6];
    zone_line_t l;
    zone_line(a->pos, zone, flying, &l);
    float ex = l.ex, ey = l.ey;
    const float ez = l.ez, hlen = l.hlen, dist = l.dist, escape = radius + DANGER_ESCAPE_MARGIN;
    if (dist >= escape) { if (slot >= 0 && slot < GP_MAX_ACTORS && flee_cache[slot].live == 1) flee_cache[slot].live = 0; return 0; }   /* its own entry only (a grenade walk of gren_escape stays) */
    if (dist < radius) {   /* the body is in the zone (actions.c:4504-4525 body_within_danger) */
        if (u->position >= 0) { discard_position(u, u->position); u->position = -1; }   /* :4568-4583 the position it stands for is in the zone (the port takes the destination for the body: no path_re_enters_danger) */
        if ((!flying || (grenade_ack[slot] & GREN_DIVE_OK)) && danger_dive(w, g, a, slot, zone, flying)) return 1;
    }
    if (hlen < 0.05f) {   /* on the line: the side of the vehicle's left (actor_action_find_escape_from_danger tries both) */
        ex = -l.dy; ey = l.dx;
        const float n = shz_vec2_magnitude(shz_vec2_init(ex, ey));
        if (n < 1.0e-6f) { ex = 1.0f; ey = 0.0f; } else { ex = shz_divf(ex, n); ey = shz_divf(ey, n); }
    } else { ex = shz_divf(ex, hlen); ey = shz_divf(ey, hlen); }
    const float reach = escape + DANGER_CLEAR_MARGIN, walk = shz_sqrtf(reach * reach - ez * ez) - hlen;   /* the horizontal step that ends outside the escape radius */
    int reprobe = 0;   /* the stale cached walk's re-probe already took its budget */
    if (slot >= 0 && slot < GP_MAX_ACTORS && flee_cache[slot].live == 1) {   /* #122 FLEE CACHE: the same zone, the walk found for it still ends outside it (GREN_WALK / GREN_STAND: gren_escape's) */
        const float moved2 = shz_vec3_distance_sqr(shz_vec3_init(zone[0], zone[1], zone[2]), shz_vec3_init(flee_cache[slot].centre[0], flee_cache[slot].centre[1], flee_cache[slot].centre[2]));
        zone_line_t gl;
        zone_line(flee_cache[slot].goal, zone, flying, &gl);
        const int same = moved2 <= FLEE_CACHE_MOVE * FLEE_CACHE_MOVE && zone[6] == flee_cache[slot].radius && gl.dist >= escape;
        if (same && !(reprobe = steer_tick - flee_cache[slot].tick >= FLEE_CACHE_TICKS && steer_take(slot, 1))) {   /* fresh, or stale with no budget: keep it */
            dce_memcpy(a->goal, flee_cache[slot].goal, sizeof(a->goal));
            a->goal_valid = 1;
            a->flags |= GP_ACTOR_DANGER;
            if (!(a->target != -2 && a->vis)) a->ai_flags |= GP_AI_OBEY;
            gameplay_actor_wake(a);
            return 1;
        }
        if (!same) flee_cache[slot].live = 0;
    }
    if (!reprobe && !steer_take(slot, 1)) return 0;   /* #122 STEER BUDGET: no walk this tick, the next tries again */
    for (int side = 0; side < 2; side++, ex = -ex, ey = -ey) {   /* the side away from the line first, then the other (:4678-4681 escape_direction NONE: no safe direction, stay) */
        float to[3] = { shz_fmaf(ex, walk, a->pos[0]), shz_fmaf(ey, walk, a->pos[1]), a->pos[2] };
        ai_probe_caller = AI_PROBE_REACH;
        const float reach_to = w->body_trace ? body_reach(w, a, a->pos, to) : 1.0f;
        ai_probe_caller = AI_PROBE_OTHER;
        if (reach_to < 0.999f) continue;
        dce_memcpy(a->goal, to, sizeof(a->goal));
        a->goal_valid = 1;
        a->flags |= GP_ACTOR_DANGER;   /* the walk outranks a crouching unit's halt (gameplay.c move_actor) */
        if (slot >= 0 && slot < GP_MAX_ACTORS) {   /* #122 FLEE CACHE */
            dce_memcpy(flee_cache[slot].centre, zone, sizeof(flee_cache[slot].centre)); flee_cache[slot].radius = zone[6];
            dce_memcpy(flee_cache[slot].goal, to, sizeof(flee_cache[slot].goal)); flee_cache[slot].tick = steer_tick; flee_cache[slot].live = 1; flee_cache[slot].side = (uint8_t)flying;   /* side: unused here, it marks a grenade's entry (gren_drop) */
        }
        if (!(a->target != -2 && a->vis)) a->ai_flags |= GP_AI_OBEY;   /* gameplay.c does not chase a target while a unit is ordered; a fighting actor keeps aiming */
        gameplay_actor_wake(a);
        if (danger_log_count < DANGER_LOG_CAP && !(danger_logged & (1u << slot))) { danger_logged |= 1u << slot; danger_log_count++; printf("AIDANGER: slot %d id %u dist %.1f radius %.1f speed %.2f walk %.1f side %d %s\n", slot, (unsigned)a->id, dist, radius, shz_vec3_magnitude(shz_vec3_init(v[0], v[1], v[2])) * 30.0f, walk, side, flying ? "grenade" : "vehicle"); }
        return 1;
    }
    return 0;
}
#if AI_GREN_STAGGER
/* GREN STAGGER: the walk off a grenade's zone, heading first, probe after (see gren_stagger). `look`: the unit's tick of GREN_STAGGER. */
static int gren_side(const gameplay_actor_t *a, const float zone[9], int side, float to[3]) {   /* the walk on `side`: 0 away from the line (danger_escape's point), 1 / 2 OpenCE's left / right of the alignment (actions.c:4048-4080); 0: that side is the away side again */
    zone_line_t l;
    zone_line(a->pos, zone, 1, &l);
    float ex, ey;
    if (l.hlen < 0.05f) {
        ex = -l.dy; ey = l.dx;
        const float n = shz_vec2_magnitude(shz_vec2_init(ex, ey));
        if (n < 1.0e-6f) { ex = 1.0f; ey = 0.0f; } else { ex = shz_divf(ex, n); ey = shz_divf(ey, n); }
    } else { ex = shz_divf(l.ex, l.hlen); ey = shz_divf(l.ey, l.hlen); }
    const float reach = zone[6] + DANGER_ESCAPE_MARGIN + DANGER_CLEAR_MARGIN, r2 = shz_fmaxf(reach * reach - l.ez * l.ez, 0.0f);
    float walk = shz_sqrtf(r2) - l.hlen;
    if (side) {   /* :4048-4065: the alignment is -velocity, or toward the grenade when it is slower than 1/30 a tick (then the unit's facing, then forward); :4073-4080 its perpendiculars */
        float ax = -zone[3], ay = -zone[4], n = shz_vec2_magnitude(shz_vec2_init(ax, ay));
        if (n < 0.033333335f) { ax = zone[0] - a->pos[0]; ay = zone[1] - a->pos[1]; n = shz_vec2_magnitude(shz_vec2_init(ax, ay)); }
        if (n == 0.0f) { const shz_sincos_t sc = shz_sincosf(a->yaw); ax = sc.cos; ay = sc.sin; n = 1.0f; }
        ax = shz_divf(ax, n); ay = shz_divf(ay, n);
        const float dx = side == 1 ? -ay : ay, dy = side == 1 ? ax : -ax;   /* left (-j, i), right (j, -i) */
        if (l.hlen >= 0.05f && shz_dot6f(dx, dy, 0.0f, ex, ey, 0.0f) > 0.9f) return 0;   /* a moving grenade: this perpendicular is the away side, already asked */
        const float along = shz_dot6f(dx, dy, 0.0f, l.ex, l.ey, 0.0f), off2 = shz_fmaxf(l.hlen * l.hlen - along * along, 0.0f);
        walk = shz_sqrtf(shz_fmaxf(r2 - off2, 0.0f)) - along;   /* the step along it whose end is `reach` from the line (a resting grenade: tangential, sqrt(reach^2 - ez^2 - hlen^2)) */
        ex = dx; ey = dy;
    }
    to[0] = shz_fmaf(ex, walk, a->pos[0]); to[1] = shz_fmaf(ey, walk, a->pos[1]); to[2] = a->pos[2];
    return 1;
}
static int gren_place(const gameplay_actor_t *a, const float zone[9], int slot, int side) {   /* the first walk from `side` on, heading only, its probe owed; 0: no side left, it stands (:4678-4681 no safe direction) */
    float to[3];
    flee_cache[slot].radius = zone[6]; flee_cache[slot].tick = steer_tick;
    for (; side <= 2; side++) {
        if (!gren_side(a, zone, side, to)) continue;
        dce_memcpy(flee_cache[slot].goal, to, sizeof(flee_cache[slot].goal));
        flee_cache[slot].side = (uint8_t)side; flee_cache[slot].live = GREN_WALK; flee_cache[slot].confirm = 1;
        return 1;
    }
    flee_cache[slot].live = GREN_STAND;
    return 0;
}
#define GREN_FLOOR_DROP 3.0f   /* wu under the feet where a grenade walk's end must find floor */
#define GREN_RAY_CLEAR 0.999f   /* a ray that reaches this fraction of its length is clear */
/* The cheap test of a grenade walk, as the multiplayer bots do it (no mover probe): a wall
 * ray to the end at chest height, then a floor ray under the end. A flyer needs the first. */
static int gren_goal_clear(const ai_world_t *w, const gameplay_actor_t *a, const float goal[3]) {
    if (!w->trace)
        return 1;
    const float from[3] = { a->pos[0], a->pos[1], a->pos[2] + AI_PATH_LIFT };
    const float to[3] = { goal[0], goal[1], from[2] };
    if (w->trace(w->user, from, to) < GREN_RAY_CLEAR)
        return 0;
    if (gp_kind_flies(a->kind))
        return 1;
    const float down[3] = { goal[0], goal[1], a->pos[2] - GREN_FLOOR_DROP };
    return w->trace(w->user, to, down) < GREN_RAY_CLEAR;
}
static int gren_escape(const ai_world_t *w, gameplay_t *g, ai_unit_t *u, gameplay_actor_t *a, int slot, const float zone[9], int look) {
    zone_line_t l;
    zone_line(a->pos, zone, 1, &l);
    const float radius = zone[6], escape = radius + DANGER_ESCAPE_MARGIN;
    if (l.dist >= escape) { gren_drop(slot); return 0; }
    if (l.dist < radius) {
        if (u->position >= 0) { discard_position(u, u->position); u->position = -1; }
        if (look && (grenade_ack[slot] & GREN_DIVE_OK) && danger_dive(w, g, a, slot, zone, 1)) { gren_drop(slot); return 1; }
    }
    if (flee_cache[slot].live == GREN_STAND && zone[6] == flee_cache[slot].radius) {   /* the zone that holds it (its origin may move: a grenade in flight) */
        if (steer_tick - flee_cache[slot].tick < GREN_RELOOK || !look) return 0;
        flee_cache[slot].live = 0;   /* the re-look: decide again, from the away side */
    }
    if (flee_cache[slot].live != GREN_WALK || zone[6] != flee_cache[slot].radius) {   /* the decision: the heading only (the walk starts this tick, budget or not) */
        if (!gren_place(a, zone, slot, 0)) return 0;
    } else {
        zone_line_t gl;
        zone_line(flee_cache[slot].goal, zone, 1, &gl);
        if (gl.dist < escape && !gren_place(a, zone, slot, flee_cache[slot].side)) return 0;   /* the zone moved onto the walk's end: the same side again, heading only */
    }
    const int relook = steer_tick - flee_cache[slot].tick >= GREN_RELOOK;
    const int due = look && (flee_cache[slot].confirm || relook);
    if (due && !grenade_probe) {   /* two point rays, no mover probe, no budget */
        flee_cache[slot].tick = steer_tick;
        if (gren_goal_clear(w, a, flee_cache[slot].goal)) {
            flee_cache[slot].confirm = 0;
        } else if (!gren_place(a, zone, slot, flee_cache[slot].side + 1)) {
            return 0;
        }
    } else if (due && (!w->body_trace || steer_take(slot, 1))) {   /* the mover probe */
        ai_probe_caller = AI_PROBE_REACH;
        const float r = w->body_trace ? body_reach(w, a, a->pos, flee_cache[slot].goal) : 1.0f;
        ai_probe_caller = AI_PROBE_OTHER;
        flee_cache[slot].tick = steer_tick;
        if (r >= 0.999f) flee_cache[slot].confirm = 0;
        else if (!gren_place(a, zone, slot, flee_cache[slot].side + 1)) return 0;   /* blocked: the next side, heading only again; none left: it stands */
    }
    dce_memcpy(a->goal, flee_cache[slot].goal, sizeof(a->goal));
    a->goal_valid = 1;
    a->flags |= GP_ACTOR_DANGER;
    if (!(a->target != -2 && a->vis)) a->ai_flags |= GP_AI_OBEY;
    gameplay_actor_wake(a);
    if (danger_log_count < DANGER_LOG_CAP && !(danger_logged & (1u << slot))) { danger_logged |= 1u << slot; danger_log_count++; printf("AIDANGER: slot %d id %u dist %.1f radius %.1f side %d grenade stagger\n", slot, (unsigned)a->id, l.dist, radius, flee_cache[slot].side); }
    return 1;
}
#endif
/* A vehicle's zone first (it holds the actor from bounding radius + 10 wu, the escape radius is radius + 3.5: a vehicle in range that does not hold the actor leaves the grenade
 * zone to be asked), then a grenade's. */
static int danger_tick(const ai_world_t *w, gameplay_t *g, ai_unit_t *u, gameplay_actor_t *a, int slot) {
    float zone[9];
    if (!w) return 0;
    gren_ran_mask |= 1u << slot;
    if (gameplay_actor_diving(g, a) >= 0) return 1;   /* the clip owns the body until it ends */
    zone[7] = 1.0f; zone[8] = -1.0f;   /* a vehicle's zone is noticed and allows the dive (actor_perception.c:6244-6248); vehicle_danger_fn fills the first 7 */
    if (vehicle_danger_fn && vehicle_danger_fn(w->user, a->pos, zone) && danger_escape(w, g, u, a, slot, zone, 0)) return 1;
    if (!grenade_flee) return 0;   /* #122: off by default, the grenade is ignored */
    if (!gren_stagger) {   /* the OpenCE timing */
        if (grenade_zone(w, g, a, slot, zone, 1u)) return danger_escape(w, g, u, a, slot, zone, 1);
        gren_drop(slot);   /* no zone holds it: its cached grenade walk goes (was kept, and reused at the next hold) */
        return 0;
    }
#if AI_GREN_STAGGER
    const int look = gren_look(slot), walking = flee_cache[slot].live >= GREN_WALK;
    if (!look && !walking) return 0;   /* GREN STAGGER: not this unit's tick, nothing asked (no zone, no line trace) */
    if (!grenade_zone(w, g, a, slot, zone, walking ? 1u : GREN_STAGGER)) { gren_drop(slot); return 0; }
    return gren_escape(w, g, u, a, slot, zone, look);
#else
    return 0;
#endif
}
/* The same walk at a body that moves (the unit's target): chase and charge. */
static int steer_follow(const ai_world_t *w, gameplay_actor_t *a, int slot, const float target[3]) { return steer_to(w, a, slot, target, 1); }

/* FIREFIGHT / OUTPOST (no ai.bin: ai_update never steers those units): the campaign chase's own steering for a level-driven unit, so a wave unit or an ally bot gets the
 * same portal route, body smoothing, stuck detector and sidestep detour as a campaign unit (her OUTPOST C01 boot, 2026-10-27: units bunched against the MESS HALL's walls
 * and tables). Returns 1 while a->goal is a portal waypoint or a detour, 0 on the last leg (a->goal is dest). ai_chase_forget: the slot's plan is dropped. */
int ai_chase_steer(const ai_world_t *w, gameplay_actor_t *a, int slot, const float dest[3]) {
    if (slot < 0 || slot >= GP_MAX_ACTORS) return 0;
    steer_to(w, a, slot, dest, 1);
    const nav_cache_t *nc = &nav_cache[slot];
    return nc->detour_ticks || nc->index < nc->count;
}
void ai_chase_forget(int slot) { if (slot >= 0 && slot < GP_MAX_ACTORS) nav_cache[slot].key = 0; }

/* ---- squads: firing positions (actor_firing_position.c), platoon rules and migration (encounters.c) ---- */
static uint32_t squad_mask(const ai_squad_t *q, int defending, int engaged, int state) {
    if (engaged) return q->mask[defending ? AI_MASK_DEFENDING : AI_MASK_ATTACKING];
    if (state == AI_STATE_SEARCHING) return q->mask[defending ? AI_MASK_DEFENDING_SEARCH : AI_MASK_ATTACKING_SEARCH];
    if (state == AI_STATE_GUARDING) return q->mask[defending ? AI_MASK_DEFENDING_GUARD : AI_MASK_ATTACKING_GUARD];
    return 0;
}

static int position_claimed(const ai_state_t *s, const gameplay_t *g, const gameplay_actor_t *self, int position) {
    const ai_unit_t *su = &s->unit[self->id];
    for (int k = 0; k < GP_MAX_ACTORS; k++) {
        const gameplay_actor_t *o = &g->actors[k];
        if (o == self || !o->occupied || o->state == GP_DEAD || o->id >= s->rows) continue;
        const ai_unit_t *ou = &s->unit[o->id];
        if (ou->encounter == su->encounter && ou->position == position) return 1;
    }
    return 0;
}

/* The firing position of this unit: a position of its encounter whose group is in the squad's mask, the nearest one that nobody holds,
 * and while it fights one with a clear line to its target. */
static int position_discarded(const ai_unit_t *u, int i) {
    return i == u->avoid || (u->discarded[0] && i + 1 == u->discarded[0]) || (u->discarded[1] && i + 1 == u->discarded[1]) ||
           (u->discarded[2] && i + 1 == u->discarded[2]);   /* stored as index + 1: a zeroed unit discards nothing */
}

/* actor_discard_firing_position (actor_firing_position.c:1078): the position the unit leaves, or gives up, goes to the front of its discards. */
static void discard_position(ai_unit_t *u, int i) {
    if (i < 0) return;
    u->discarded[2] = u->discarded[1]; u->discarded[1] = u->discarded[0];
    u->discarded[0] = (int16_t)(u->avoid >= 0 ? u->avoid + 1 : 0);
    u->avoid = (int16_t)i;
}

#define POSITION_HYSTERESIS 3.0f     /* wu: a unit keeps the position it holds unless another is this much better (nearer, or in sight when it is not) */
#define UNREACHABLE_PENALTY 60.0f    /* wu: a position in the unit's own cluster that the body cannot walk to in a straight line (a wall inside the cluster) */

/* The cluster of a point on the floor (feet, command list point, firing position), looked up AI_PATH_LIFT over it: at the feet themselves the lookup can land
 * on the floor plane and answer -1 (solid). */
static int cluster_of(const ai_world_t *w, const float p[3]) {
    if (!(w && w->nav && w->nav->cluster_at)) return -1;
    float q[3] = { p[0], p[1], p[2] + AI_PATH_LIFT };
    return w->nav->cluster_at(w->nav->user, q);
}

/* PERF_PLAN phase 8, OpenCE re-verified 2026-10-19: actor_firing_position.c:2362-2424 rates every candidate without a ray first
 * (firing_position_pre_evaluate, :2362), sorts them best first (qsort_4byte, :2369), then walks the sorted list and casts the line of sight only
 * there (firing_position_compute_line_of_sight, :2409), leaving the walk once no remaining pre-evaluation can beat the best one
 * (post_evaluation_bound, :2385-2401). The port's cost (lower is better) is the 2D distance less the hysteresis of the position it holds (no
 * ray), plus 1000 when it fights and the position has no line of sight to its target, plus UNREACHABLE_PENALTY for a wall inside its own
 * cluster (the two rays). The penalties only add, so walking the candidates in ascending base cost and stopping at the first base cost no
 * lower than the best full cost gives the choice that rating every candidate gave, with a fraction of the rays. Ties: the lower index, as
 * before. PICK_TRACE_BUDGET caps the rays of one pick [D, above]. */
static int pick_position(const ai_state_t *s, const ai_data_t *d, const gameplay_t *g, const ai_world_t *w, const gameplay_actor_t *a,
                         uint32_t mask, int engaged) {
    static float base[PICK_MAX_CANDIDATES];
    static uint16_t index[PICK_MAX_CANDIDATES];
    const ai_unit_t *u = &s->unit[a->id];
    const ai_encounter_t *e = &d->encounters[u->encounter];
    int best = -1, home = w && w->body_trace ? cluster_of(w, a->pos) : -1;
    unsigned marked_skipped = 0;   /* #441 */
    int sight = engaged && w && w->trace && a->target != -2;
    float to[3] = { 0.0f, 0.0f, 0.0f };
    if (sight) {
        if (a->target == -1) dce_memcpy(to, g->player_pos, sizeof(to)); else dce_memcpy(to, g->actors[a->target].pos, sizeof(to));
        to[2] += 0.5f;
    }
    for (int pass = 0; pass < 2 && best < 0; pass++) {   /* pass 1 ignores the discards: with nothing else left a discarded position is better than none */
        unsigned n = 0;
        for (uint32_t i = 0; i < e->position_count && n < PICK_MAX_CANDIDATES; i++) {   /* firing_position_pre_evaluate: no rays */
            const ai_position_t *p = &d->positions[e->first_position + i];
            if (p->group >= 32 || !((mask >> p->group) & 1u) || (!pass && position_discarded(u, (int)i)) || position_claimed(s, g, a, (int)i)) continue;
            if (unreach_on && unreach_marked(e->first_position + i, a->kind)) { unr_stat[1]++; marked_skipped++; continue; }   /* #441 AI UNREACHABLE: OpenCE never picks a position it has no path to */
            base[n] = dist2d(a->pos, p->pos) - ((int)i == u->position ? POSITION_HYSTERESIS : 0.0f);   /* the position it holds: no flip-flop */
            index[n++] = (uint16_t)i;
        }
        float best_cost = 1e30f;
        const int slot = (int)(a - g->actors);   /* #122: the steer budget's wait counter */
        int walks = 0;   /* #122: body probes of this pick (PICK_WALK_BUDGET) */
        for (int traces = 0; traces < PICK_TRACE_BUDGET;) {   /* best first: the cheapest base cost not yet walked */
            unsigned m = n;
            float lowest = 1e30f;
            for (unsigned j = 0; j < n; j++) if (base[j] < lowest) { lowest = base[j]; m = j; }
            if (m == n || lowest >= best_cost) break;   /* the bound: nothing left can beat the best */
            uint32_t i = index[m];
            base[m] = 1e31f;   /* walked */
            const ai_position_t *p = &d->positions[e->first_position + i];
            float hold = (int)i == u->position ? POSITION_HYSTERESIS : 0.0f, cost = lowest + hold;   /* the plain distance again */
            if (sight) {
                float from[3] = { p->pos[0], p->pos[1], p->pos[2] + 0.5f };
                PERF_ADD(trace_pick); traces++;
                if (w->trace(w->user, from, to) < 0.999f) cost += 1000.0f;
            }
            if (home >= 0 && cost < 1000.0f && cluster_of(w, p->pos) == home) {   /* same cluster: a blocked straight line is a wall inside it */
                int blocked = pick_memo_get(slot, e->first_position + i, a->pos);   /* #122 PICK MEMO */
                int h = -1;
                if (blocked < 0 && walks < PICK_WALK_BUDGET && probe_start_fn) {   /* #122 ASYNC PICK: one answer waited for a unit; none yet = no penalty */
                    int q = -1, mine = 0;
                    for (int k = 0; k < AI_PROBE_WAITS; k++) { if (pick_wait[k].h && pick_wait[k].slot == slot) mine = 1; else if (!pick_wait[k].h && q < 0) q = k; }
                    if (mine || q < 0) h = -2;
                    else {
                        ai_probe_caller = AI_PROBE_PICK;
                        h = body_reach_start(w, a, a->pos, p->pos);
                        ai_probe_caller = AI_PROBE_OTHER;
                        if (h >= 0) {
                            pick_wait[q].h = (int16_t)(h + 1); pick_wait[q].slot = (int8_t)slot; pick_wait[q].position = (uint16_t)(e->first_position + i);
                            dce_memcpy(pick_wait[q].from, a->pos, sizeof(pick_wait[q].from));
                            walks++;
                        }
                    }
                }
                if (h == -1 && blocked < 0 && walks < PICK_WALK_BUDGET && steer_take(slot, 1)) {
                    PERF_ADD(trace_pick); traces++; walks++;
                    ai_probe_caller = AI_PROBE_PICK;
                    blocked = body_reach(w, a, a->pos, p->pos) < 0.999f;   /* the same two points at AI_PATH_LIFT over the feet (body_reach lifts them) */
                    ai_probe_caller = AI_PROBE_OTHER;
                    pick_memo_put(slot, e->first_position + i, a->pos, blocked);
                }
                if (blocked > 0) cost += UNREACHABLE_PENALTY;
            }
            cost -= hold;
            if (cost < best_cost || (cost == best_cost && (int)i < best)) { best_cost = cost; best = (int)i; }
        }
    }
    unr_all_marked = (uint8_t)(unreach_on && best < 0 && marked_skipped > 0);   /* #441 every candidate was marked: the caller holds */
    return best;
}

/* WP7: an engaged unit with no firing position to go to walks toward the target it knows. gameplay.c move_actor does that on its own in a straight
 * line (through the walls); here it goes through the same steering as every other walk (portals, body-checked corners, stuck detour). Same trigger as
 * gameplay.c: more than CHASE_RANGE off. A unit that cannot get there (stuck three times) fights from where it stands (GP_AI_HOLD) until the target
 * has moved. */
static void chase(const ai_world_t *w, gameplay_actor_t *a, int slot, int engaged) {
    if (!engaged || dist2d(a->pos, a->last_target) <= CHASE_RANGE) { a->goal_valid = 0; return; }
    if (steer_follow(w, a, slot, a->last_target)) { a->goal_valid = 0; a->ai_flags |= GP_AI_HOLD; }
}

/* The charge action (ai/action_charge.c, goal close range) of a unit that OpenCE does not fight with (gameplay_actor_charges: the Flood: infection form and carrier
 * always_charge, the combat forms charge_in_attacking_mode while their platoon attacks, and weaponless). Confirmed (OpenCE re-read 2026-10-20):
 *   - action_charge.c never selects a firing position; only action_fight_perform (:211), action_avoid (:86) and action_uncover (:137) call
 *     actor_active_select_firing_position, and actor_move_to_prop (actor_moving.c:2340) clears current_position_index (:2360). The unit leaves its position.
 *   - a weaponless charger always advances (action_charge.c:463 `!actor_has_ranged_weapon -> advancing`), toward its target prop (actor_move_to_prop with the accept radius
 *     MAX(1.5, target_range), target_range 0 without a ranged weapon, :773 / find_target_range :155-205): here the same steering along the portals until the target is
 *     inside that radius, then gameplay.c move_actor's straight approach to the pills' touch distance (its melee charge follows the steered goal too, for a weaponless
 *     unit). GP_AI_HOLD is only set when the steering gives up (stuck three times), and gameplay.c ignores it for a weaponless unit anyway.
 *   - the infection form is a swarm actor (actr flag swarm_actor, actr flags probe c10 / c40) and OpenCE does NOT walk it with actor_move_to_prop: the whole advance block
 *     is under `!actor->meta.swarm && actor->meta.timeslice` (action_charge.c:760), the melee goal is asserted not to be a swarm's (:365 and :543, match_assert !actor->meta.swarm) and the
 *     form moves by actor_type_infection.c infection_swarm_control: _swarm_movement_towards_prop at its combat target prop while its attack delay is 0, away from it while the
 *     delay runs (:466-472), as a direct vector from the swarm component to the prop's body position (:643-657), no path; it attacks by leaping (infection_swarm_aim_jump) and
 *     attaching instead of biting (see gameplay.c "AI melee"). DIFFERENCE,
 *     a Dreamcast adaptation kept: the port has no swarm components, so the infection form takes this same portal steering and walks up and bites once per melee delay.
 *   - an armed combat form (charge_in_attacking_mode) advances while the target is beyond its desired combat range (action_charge.c:494-501: it stops advancing inside
 *     combat_range_lower_bound and starts again beyond upper_bound) or, whatever the range, when the target is farther than 0.7 wu and the line of sight is NEITHER clear
 *     NOR occluded (:505-509 `line_of_sight != clear && != occluded`; ai.h:15-19 clear, occluded, from_cover, to_cover, obstructed), with the accept
 *     radius MAX(1.5, weapon_maximum_range) (:773, find_target_range :155-205, actor_combat.c:1719): so it comes at the target until the target is inside its weapon range, and shoots from there.
 *     The port: it steers to the target until the fire model reports the target in range and in sight (gameplay_actor_t.vis: distance < maximum_firing_range and a clear ray),
 *     then holds and shoots (GP_AI_HOLD). Differences: (1) the port has no `occluded` verdict (a ray that is not clear is not clear), so a target seen through an occluder
 *     (OpenCE: not an advance reason) keeps this unit walking; (2) no lower / upper range hysteresis, one range. HYPOTHESIS: OpenCE's path already ends inside the accept
 *     radius even without a line of sight, so a form that is within its weapon range behind a wall might stand there; the port keeps walking until it sees the target. */
static void charge(const ai_world_t *w, ai_unit_t *u, gameplay_actor_t *a, int slot) {
    u->position = -1; u->reselect = 0; u->stall = 0; u->last_distance = 1.0e9f;
    if (infection_swarm_on && a->kind == GP_INFECTION) {   /* #441 AI INFECTION SWARM (a DEBUG row, default off): OpenCE moves the infection form with infection_swarm_control (actor_type_infection.c:466-472 towards_prop while its attack delay is 0), a direct vector from the swarm component to the prop's body position (:643-657): no path, no probe; the walls are the mover's. DIFFERENCE kept: no leap (the form bites from the pill's edge, gameplay.c) and no move away while its delay runs. */
        if (dist2d(a->pos, a->last_target) <= CHARGE_ACCEPT_RADIUS) { a->goal_valid = 0; return; }
        dce_memcpy(a->goal, a->last_target, sizeof(a->goal));
        a->goal_valid = 1;
        return;
    }
    if (gameplay_actor_melee_only(a)) {
        if (dist2d(a->pos, a->last_target) <= CHARGE_ACCEPT_RADIUS) { a->goal_valid = 0; return; }
        if (steer_follow(w, a, slot, a->last_target)) { a->goal_valid = 0; a->ai_flags |= GP_AI_HOLD; }
        return;
    }
    if (gameplay_actor_berserk(a)) {
        /* H2: action_charge.c:467-510, berserk: it advances beyond the upper berserk firing range and stops inside the lower one; beyond 0.7 wu with no clear line of
         * sight it advances whatever the range. Dreamcast: stateless, it advances while beyond the upper bound (the Hunter's bounds are 4 / 2 wu: OpenCE's
         * hysteresis then alternates every tick between 2 and 4 wu, the port walks through), the weapon's ai minimum target range is not read; `vis` stands for the
         * line of sight as above. */
        const float d = dist2d(a->pos, a->last_target), upper = gameplay_actor_berserk_range(a);
        if (!(d > upper) && !(d > 0.7f && !a->vis)) { a->goal_valid = 0; a->ai_flags |= GP_AI_HOLD; return; }
        if (steer_follow(w, a, slot, a->last_target)) { a->goal_valid = 0; a->ai_flags |= GP_AI_HOLD; }
        return;
    }
    if (a->vis) { a->goal_valid = 0; a->ai_flags |= GP_AI_HOLD; return; }
    if (steer_follow(w, a, slot, a->last_target)) { a->goal_valid = 0; a->ai_flags |= GP_AI_HOLD; }
}

/* ---- J2b: active cover seeking and the cower (docs/archive/feature/ENEMY_BEHAVIOUR.md "J2b"), for the actr kinds weapons.bin v7 carries a defense row for (the Jackal).
 * OpenCE jackal_decide_action (actor_type_jackal.c:55-163): actor_action_handle_active_cover_seeking (actions.c:1777-1859) takes the fighting unit, on its timeslice,
 * into the flee action with panic_type none (actor_action_try_to_seek_cover, actions.c:4408-4431: a hidden firing position, action_flee.c:149-260), and the flee
 * ends in a cowering guard (action_guard_setup_from_fleeing, action_guard.c:271-350). gameplay_actor_t.dcrouch carries the phase (GP_DCROUCH_SEEK, _COWER):
 * gameplay.c crouches the cowering body and keeps it from shooting. JACKAL_COVER 0 turns it off without a data rebuild (the lead's kill switch). ---- */
#ifndef JACKAL_COVER
#define JACKAL_COVER 1
#endif
#define COVER_RETRY_TICKS 30       /* actions.c:1820-1825: a cover attempt at most once a second */
#define COVER_DEFAULT_RANGE 6.0f   /* action_flee.c:184-185: maximum_search_range = cover_max_distance, 6 when the actr gives 0 (every Jackal actr) */

/* Whether the spot is in sight of the target: a ray from the crouched head at the spot (bipeds.c:1039 _unit_estimate_head_crouching, here the port's crouched eye)
 * to where the unit last saw its target (prop->last_visible_head_position, flee_from_last_visible_location TRUE, actor_firing_position.c:1866-1874; the port keeps
 * the point it last saw, a->last_target). post_evaluator_hide (actor_firing_position.c:715-773) rejects `clear` (and `occluded`); the port has one verdict. */
static int cover_exposed(const ai_world_t *w, const gameplay_actor_t *a, const float spot[3]) {
    float from[3] = { spot[0], spot[1], spot[2] + gameplay_actor_crouch_eye(a) };
    PERF_ADD(trace_pick);
    return w->trace(w->user, from, a->last_target) >= 0.999f;
}

/* action_flee_find_flee_position in cover mode (action_flee.c:149-260 -> actor_select_firing_position): the unit's encounter positions of its squad's groups,
 * nobody else's, not discarded, within the search range, hidden from the target; the nearest wins (pre_evaluator_combatmove's range term falls with the path
 * distance, actor_firing_position.c:484-527, and post_evaluator_hide gives every hidden verdict the port can tell the same score). Dreamcast: the 2D distance
 * stands for the path distance, the friend line-of-fire term is not rated (as pick_position), and at most PICK_TRACE_BUDGET rays, nearest first. -1: none. */
static int pick_cover(const ai_state_t *s, const ai_data_t *d, const ai_world_t *w, const gameplay_t *g, const gameplay_actor_t *a, uint32_t mask, float range) {
    static float base[PICK_MAX_CANDIDATES];
    static uint16_t index[PICK_MAX_CANDIDATES];
    if (!(w && w->trace)) return -1;   /* no line of sight to rate: no spot can be known hidden */
    const ai_unit_t *u = &s->unit[a->id];
    const ai_encounter_t *e = &d->encounters[u->encounter];
    unsigned n = 0;
    for (uint32_t i = 0; i < e->position_count && n < PICK_MAX_CANDIDATES; i++) {
        const ai_position_t *p = &d->positions[e->first_position + i];
        if (p->group >= 32 || !((mask >> p->group) & 1u) || position_discarded(u, (int)i) || position_claimed(s, g, a, (int)i)) continue;
        float dist = dist2d(a->pos, p->pos);
        if (dist > range) continue;
        base[n] = dist; index[n++] = (uint16_t)i;
    }
    for (int traces = 0; traces < PICK_TRACE_BUDGET; traces++) {
        unsigned m = n;
        float lowest = 1e30f;
        for (unsigned j = 0; j < n; j++) if (base[j] < lowest) { lowest = base[j]; m = j; }
        if (m == n) break;
        base[m] = 1e31f;
        if (!cover_exposed(w, a, d->positions[e->first_position + index[m]].pos)) return index[m];
    }
    return -1;
}

/* ---- J2c: the panic (docs/archive/feature/ENEMY_BEHAVIOUR.md "J2c"). jackal_decide_action (actor_type_jackal.c:55-75) raises stimuli.panic_type from the damage, the
 * stuck grenade and the killed friend / leader stimuli, and actor_action_handle_panic_transition (actions.c:1707-1775) turns it into actor_action_try_to_panic
 * (actions.c:3688-3711): the flee in panic mode (action_flee.c), no shot, then a panicked cower (action_guard.c:271-350) of `cowering time`. J2b's cover
 * seeking panics the same way (type 4, forced) when it finds no cover. JACKAL_PANIC 0 turns it off without a data rebuild (the lead's kill switch). ---- */
#ifndef JACKAL_PANIC
#define JACKAL_PANIC 1
#endif
#define PANIC_FAILED_TICKS 7         /* actions.c:1707-1775 last_flee_failed_time + 7 */
#define PANIC_RANGE 15.0f            /* actor_firing_position.c:1799-1804: the panic search range is 0 -> maximum_allowable_range, 15 wu on foot */
#define PANIC_FRIEND_RANGE 8.0f      /* actor_stimulus.c:727-758: the dead friend's prop->distance < 8 */
#define PANIC_LEADER_RANGE 18.0f     /* HYPOTHESIS: OpenCE only asks that the leader is one of the actor's props (no distance); the port: within its sensing range */
#define PANIC_BLIND_STATIONARY 45    /* action_flee.c:374-378 flee_stationary_ticks */
#define PANIC_HIDDEN_SCORE 12.0f     /* post_evaluator_hide from_cover (actor_firing_position.c:715-773); the port has one `hidden` verdict */
#define PANIC_REJECTED (-1000.0f)    /* HYPOTHESIS: a forced flee keeps rejected spots (allow_rejected_positions, :440-447) below every other one */

static int platoon_flees(const ai_data_t *d, uint32_t enc, unsigned platoon) {   /* ai_scenario_definitions.h:49 _platoon_flee_upon_maneuver */
    if (enc >= d->encounter_count) return 0;
    const ai_encounter_t *e = &d->encounters[enc];
    return platoon < e->platoon_count && (d->platoons[e->first_platoon + platoon].flags & AI_PLATOON_FLEE_UPON_MANEUVER);
}
static void panic_raise(ai_panic_t *pn, unsigned type) { if (type > pn->pending) pn->pending = (uint8_t)type; }

/* F-GRUNT-PANIC: the Grunt and the Elite panic by the same actions (action_flee.c, action_guard.c), their decide_action calls actor_action_handle_panic_transition with their own
 * numbers (actions.c:1707-1775: minimum type, communicate failure, force type): Jackal (actor_type_jackal.c:71) 1, no, 4; Grunt (actor_type_grunt.c:71) 1, with an Elite in its area
 * (area_friends_by_type, friends under 8 wu), 7; Elite (actor_type_elite.c:75) 9, no, 11, and never berserk. A Grunt with an Elite in its area only shouts for a panic under the force
 * type; a fleeing Grunt with an Elite close (close_friends_by_type, under 3 wu) is done fleeing (actor_type_grunt.c:99-103). The Elite raises neither the damage panic nor the platoon /
 * friend / leader ones (all under 9): only the stuck grenade (10). Dreamcast: the 3 wu is the distance alone (no line of sight test), the shared-target area rule (:1748-1760) and the
 * surprise / burning / melee-attacker sources are not ported (HYPOTHESIS, leftover difference). */
#define PANIC_AREA_ELITE_WU 8.0f
#define PANIC_CLOSE_ELITE_WU 3.0f
static unsigned panic_minimum(const gameplay_actor_t *a) { return a->kind == GP_ELITE ? 9u : 1u; }
static unsigned panic_force(const gameplay_actor_t *a) { return a->kind == GP_ELITE ? 11u : a->kind == GP_GRUNT ? 7u : AI_PANIC_NO_COVER; }
static int elite_friend_within(const gameplay_t *g, const gameplay_actor_t *a, float range) {
    for (int k = 0; k < GP_MAX_ACTORS; k++) {
        const gameplay_actor_t *f = &g->actors[k];
        if (f == a || !f->occupied || f->state == GP_DEAD || f->kind != GP_ELITE || f->faction != a->faction) continue;
        if (dist3(a->pos, f->pos) < range) return 1;
    }
    return 0;
}
static int panic_blind(unsigned type) { return type >= 9 && type <= 12; }

/* action_flee_find_flee_position in panic mode (action_flee.c:149-260 -> actor_select_firing_position): the encounter positions of the squad's defending guard
 * groups (actor_firing_position.c:1032-1033), free, not discarded, within 15 wu, rated by pre_evaluator_panic (:1405-1496) and post_evaluator_hide; the best
 * wins. A forced flee keeps rejected spots (below every other) and, with nothing in range, takes a random candidate (allow_outside_range, :2335-2356).
 * Dreamcast: the 2D distance stands for the path distance (no path cost around the target, :2245-2260), the straight walk for the path in the approach
 * test, one line-of-sight verdict, at most PICK_TRACE_BUDGET rays best first. `exclude`: a spot not to pick again (the one just reached), -1 none. */
static int pick_panic(const ai_state_t *s, const ai_data_t *d, const ai_world_t *w, gameplay_t *g, const gameplay_actor_t *a, int forced, int exclude) {
    static float score[PICK_MAX_CANDIDATES];
    static uint16_t index[PICK_MAX_CANDIDATES];
    const ai_unit_t *u = &s->unit[a->id];
    const ai_squad_t *q = squad_of(d, u);
    if (!q) return -1;
    const ai_encounter_t *e = &d->encounters[u->encounter];
    const uint32_t mask = q->mask[AI_MASK_DEFENDING_GUARD];
    const int has_target = a->target != -2 && a->last_seen > 0.0f;
    const shz_vec2_t from = shz_vec2_init(a->pos[0], a->pos[1]), target = shz_vec2_init(a->last_target[0], a->last_target[1]);
    const float target_distance = has_target ? dist2d(a->pos, a->last_target) : 0.0f;
    unsigned n = 0, outside = 0;
    for (uint32_t i = 0; i < e->position_count && n < PICK_MAX_CANDIDATES; i++) {
        const ai_position_t *p = &d->positions[e->first_position + i];
        if ((int)i == exclude || p->group >= 32 || !((mask >> p->group) & 1u) || position_discarded(u, (int)i) || position_claimed(s, g, a, (int)i)) continue;
        outside++;
        const float path = dist2d(a->pos, p->pos);
        if (path >= PANIC_RANGE) continue;
        int rejected = path < 4.0f;
        float rate = rejected ? 0.0f : path < 8.0f ? (path - 4.0f) * 2.0f : (PANIC_RANGE - path) * 8.0f / (PANIC_RANGE - 8.0f);
        if (has_target) {
            const float t = dist2d(p->pos, a->last_target);
            if (t < 4.0f) rejected = 1;
            else rate += t < 7.0f ? (t - 4.0f) * (10.0f / 3.0f) : 10.0f;
            const shz_vec2_t walk = shz_vec2_sub(shz_vec2_init(p->pos[0], p->pos[1]), from), to = shz_vec2_sub(target, from);
            const float len2 = shz_vec2_dot(walk, walk);
            const float along = len2 > 1.0e-6f ? shz_clampf(shz_divf(shz_vec2_dot(to, walk), len2), 0.0f, 1.0f) : 0.0f;
            const float closest = shz_vec2_magnitude(shz_vec2_sub(shz_vec2_add(from, shz_vec2_scale(walk, along)), target));
            const float proximity = target_distance > 1.0e-3f ? 1.0f - shz_divf(closest, target_distance * 0.8f) : 0.0f;
            if (proximity > 0.5f) rejected = 1;
            else rate += (1.0f - shz_clampf(proximity, 0.0f, 1.0f)) * 8.0f;
        }
        if (rejected && !forced) continue;
        score[n] = rejected ? rate + PANIC_REJECTED : rate;
        index[n++] = (uint16_t)i;
    }
    int best = -1;
    float best_score = -1.0e30f;
    for (int traces = 0; traces <= PICK_TRACE_BUDGET;) {   /* best first; a ray only with a target (has_target: post_evaluator_hide) */
        unsigned m = n;
        float highest = -1.0e30f;
        for (unsigned k = 0; k < n; k++) if (score[k] > highest) { highest = score[k]; m = k; }
        if (m == n || highest + (has_target ? PANIC_HIDDEN_SCORE : 0.0f) <= best_score) break;   /* the bound: nothing left can beat the best */
        const uint32_t i = index[m];
        float total = highest;
        score[m] = -1.0e31f;
        if (has_target && w && w->trace) {
            if (traces == PICK_TRACE_BUDGET) break;
            traces++;
            if (cover_exposed(w, a, d->positions[e->first_position + i].pos)) { if (!forced) continue; total += PANIC_REJECTED; }
            else total += PANIC_HIDDEN_SCORE;
        }
        if (total > best_score) { best_score = total; best = (int)i; }
    }
    if (best < 0 && forced && !n && outside) {   /* allow_outside_range: nothing in range, a random candidate */
        uint32_t pick = gameplay_random(g) % outside, k = 0;
        for (uint32_t i = 0; i < e->position_count; i++) {
            const ai_position_t *p = &d->positions[e->first_position + i];
            if ((int)i == exclude || p->group >= 32 || !((mask >> p->group) & 1u) || position_discarded(u, (int)i) || position_claimed(s, g, a, (int)i)) continue;
            if (k++ == pick) return (int)i;
        }
    }
    return best;
}

/* actor_action_try_to_panic -> action_flee_setup (action_flee.c:343-395): 1 when the unit is fleeing now. A blind panic (a stuck grenade) may stand where it is
 * (0.4: flee_stationary_ticks 45, no spot); a setup that finds no spot fails without the failure stamp (the next decision tries again). */
static int try_to_panic(ai_state_t *s, const ai_data_t *d, const ai_world_t *w, gameplay_t *g, ai_unit_t *u, gameplay_actor_t *a, int slot, unsigned type, int forced) {
    ai_panic_t *pn = &s->panic[slot];
    int pick = -1;
    if (panic_blind(type) && gameplay_random_unit(g) < 0.4f) pn->stationary = PANIC_BLIND_STATIONARY;
    else {
        pick = pick_panic(s, d, w, g, a, forced, -1);
        if (pick < 0) return 0;
        pn->stationary = 0;
    }
    a->dcrouch = (uint8_t)((a->dcrouch & (uint8_t)~GP_DCROUCH_COWER) | GP_DCROUCH_SEEK | GP_DCROUCH_PANIC);
    pn->type = (uint8_t)type; pn->forced = forced ? AI_PANIC_FORCED_TICKS : 0; pn->cower = 0;
    u->position = (int16_t)pick; u->stall = 0; u->last_distance = 1.0e9f;
    a->goal_valid = 0;
    return 1;
}

/* unable_to_flee (action_flee.c:666-680): the failure stamp, then jackal_decide_action's flee case handle_combat_status(TRUE, TRUE): the fight */
static void panic_unable(ai_state_t *s, ai_unit_t *u, gameplay_actor_t *a, int slot) {
    s->panic[slot].flee_failed = s->tick + 1;
    s->panic[slot].type = 0; s->panic[slot].forced = 0; s->panic[slot].stationary = 0;
    a->dcrouch &= (uint8_t)~(GP_DCROUCH_SEEK | GP_DCROUCH_PANIC);
    u->position = -1; u->reselect = 0;
}

/* The flee with a panic type (action_flee.c:419-448 update, :574-764 perform). 1: it owns the unit this tick. */
static int panic_flee(ai_state_t *s, const ai_data_t *d, gameplay_t *g, const ai_world_t *w, ai_unit_t *u, gameplay_actor_t *a, int slot, int slice,
                      const wpn_defense_t *df) {
    ai_panic_t *pn = &s->panic[slot];
    const ai_encounter_t *e = &d->encounters[u->encounter];
    if (pn->forced) pn->forced--;
    if (panic_blind(pn->type)) pn->forced = AI_PANIC_FORCED_TICKS;   /* :588-592 a blind panic stays forced */
    int at_spot = 0;
    if (pn->type == AI_PANIC_ATTACHED && !gameplay_actor_attached_delayed(g, slot)) at_spot = 1;   /* :637-654 the projectile is gone: the flee is over */
    else if (a->kind == GP_GRUNT && !panic_blind(pn->type) && elite_friend_within(g, a, PANIC_CLOSE_ELITE_WU)) at_spot = 1;   /* actor_type_grunt.c:99-103: an Elite close, done fleeing */
    else if (pn->stationary) { pn->stationary--; a->goal_valid = 0; return 1; }   /* stands where it is (crouched: stationary_crouch) */
    int valid = u->position >= 0 && (uint32_t)u->position < e->position_count;
    if (!at_spot && !valid) {   /* :596-606 no spot (or it was lost): find one */
        int pick = pick_panic(s, d, w, g, a, pn->forced > 0, -1);
        if (pick < 0) { panic_unable(s, u, a, slot); return 0; }
        u->position = (int16_t)pick; u->stall = 0; u->last_distance = 1.0e9f;
        valid = 1;
    }
    const float *pos = valid ? d->positions[e->first_position + (uint32_t)u->position].pos : a->pos;
    if (!at_spot && dist2d(a->pos, pos) <= FIRING_ARRIVE) {
        if (pn->forced) {   /* :608-611 forced: on to another spot */
            int pick = pick_panic(s, d, w, g, a, 1, u->position);
            if (pick < 0) { panic_unable(s, u, a, slot); return 0; }
            u->position = (int16_t)pick; u->stall = 0; u->last_distance = 1.0e9f;
            pos = d->positions[e->first_position + (uint32_t)pick].pos;
        } else at_spot = 1;
    }
    if (at_spot) {   /* :614-632 done_fleeing -> action_guard_setup_from_fleeing: a panicked cower of rand(cowering time) x 30 ticks (action_guard.c:297-303) */
        a->dcrouch = (uint8_t)((a->dcrouch & (uint8_t)~GP_DCROUCH_SEEK) | GP_DCROUCH_COWER | GP_DCROUCH_PANIC);
        pn->cower = df ? (uint16_t)(shz_lerpf(df->cower_time[0], df->cower_time[1], gameplay_random_unit(g)) * 30.0f) : 0;   /* no defense row (crew_flee): no cower */
        pn->type = 0; pn->forced = 0;
        a->goal_valid = 0;
        return 1;
    }
    /* :658-664 not forced: each timeslice an exposed spot is given up for another; none: unable to flee */
    if (!pn->forced && slice && a->target != -2 && a->last_seen > 0.0f && w && w->trace && cover_exposed(w, a, pos)) {
        int pick = pick_panic(s, d, w, g, a, 0, -1);
        if (pick < 0) { panic_unable(s, u, a, slot); return 0; }
        if (pick != u->position) { u->position = (int16_t)pick; u->stall = 0; u->last_distance = 1.0e9f; pos = d->positions[e->first_position + (uint32_t)pick].pos; }
    }
    const float distance = dist2d(a->pos, pos);
    if (distance < u->last_distance - 0.02f) { u->last_distance = distance; u->stall = 0; }
    else if (++u->stall > STALL_TICKS) { discard_position(u, u->position); u->position = -1; u->stall = 0; u->last_distance = 1.0e9f; a->goal_valid = 0; return 1; }
    if (steer(w, a, slot, pos)) { discard_position(u, u->position); u->position = -1; u->stall = 0; u->last_distance = 1.0e9f; a->goal_valid = 0; }
    return 1;
}

/* actor_stimulus_prop_just_killed (actor_stimulus.c:698-771) for the actor in slot `dead`, told to every living Jackal of its faction (a non-enemy prop): its
 * leader type -> panic 8 at `leader killed panic chance`; else a friend within 8 wu whose killer the actor sees facing it -> panic 3 at `friend killed panic
 * chance` (`more flags` 0 in every Jackal actr: no group panic). Dreamcast: the port perceives one target, so the killer counts when it is that target. */
static void panic_from_death(ai_state_t *s, gameplay_t *g, int dead) {
    const gameplay_actor_t *x = &g->actors[dead];
    for (int k = 0; k < GP_MAX_ACTORS; k++) {
        gameplay_actor_t *a = &g->actors[k];
        if (k == dead || !a->occupied || a->state == GP_DEAD || a->faction != x->faction) continue;
        const wpn_defense_t *df = gameplay_actor_panic_defense(a);
        if (!df) continue;
        ai_panic_t *pn = &s->panic[k];
        const float distance = dist3(a->pos, x->pos);
        if (df->leader_kind && df->leader_kind == x->kind + 1u && distance < PANIC_LEADER_RANGE) {
            if (pn->pending < AI_PANIC_LEADER_KILLED && gameplay_random_unit(g) < df->leader_panic_chance) panic_raise(pn, AI_PANIC_LEADER_KILLED);
            continue;
        }
        if (distance < PANIC_FRIEND_RANGE && x->death_source != GP_TARGET_NONE && x->death_source == a->target && gameplay_actor_sees_target(a) &&
            gameplay_actor_threat_facing(g, a) && pn->pending < AI_PANIC_FRIEND_KILLED && gameplay_random_unit(g) < df->friend_panic_chance)
            panic_raise(pn, AI_PANIC_FRIEND_KILLED);
    }
}

/* 1 when cover or panic owns the unit this tick (it flees to its spot or cowers there), 0: the fight goes on (squad_tick). `engaged` stands for
 * combat_status >= 2 (the port's target with a last sighting), and, at the cover spot, for >= 4 (the target is known: OpenCE edits it to `certain` on
 * arrival, action_flee.c:614-632). */
static int cover_tick(ai_state_t *s, const ai_data_t *d, gameplay_t *g, const ai_world_t *w, ai_unit_t *u, gameplay_actor_t *a, int slot, int slice,
                      uint32_t mask, int engaged) {
    const wpn_defense_t *df = gameplay_actor_panic_defense(a);
    const int shield_type = df && df->crouch_type == WPN_CROUCH_HIDE_BEHIND_SHIELD;   /* the Jackal: cover and the emerge cower; the Grunt and the Elite only panic (F-GRUNT-PANIC) */
    ai_panic_t *pn = &s->panic[slot];
    const int damaged = (a->dcrouch & GP_DCROUCH_DAMAGED) != 0;
    a->dcrouch &= (uint8_t)~GP_DCROUCH_DAMAGED;   /* actors.c:1962-1963: the stimuli last one decision */
    if (!df || !mask || (!JACKAL_COVER && !JACKAL_PANIC)) {
        a->dcrouch &= (uint8_t)~GP_DCROUCH_AI;
        pn->pending = 0; pn->type = 0; pn->forced = 0; pn->stationary = 0; pn->cower = 0;
        return 0;
    }
    const ai_encounter_t *e = &d->encounters[u->encounter];
    const float shield = a->max_shield > 0.0f ? shz_divf(a->shield, a->max_shield) : 0.0f;   /* input.shield_vitality */
    if (JACKAL_PANIC) {
        /* actions.c:1138-1175 panic from damage: hit this decision with recent body damage over the threshold (type 1); :1177-1216 a delayed projectile
         * stuck on it (type 10); then the transition (:1707-1775): a panic flee only takes the higher type, a failed flee holds the next 7 ticks off, types >= 4
         * force the flee */
        if (damaged && a->recent_body_damage > df->panic_damage_threshold) panic_raise(pn, AI_PANIC_DAMAGE);
        if (gameplay_actor_attached_delayed(g, slot)) panic_raise(pn, AI_PANIC_ATTACHED);
        unsigned type = pn->pending;
        pn->pending = 0;
        if (type < panic_minimum(a) || (a->kind == GP_ELITE && (a->ping_flags & GP_UNIT_BERSERK))) type = 0;   /* actions.c:1707: below the kind's minimum type is cleared */
        else if (type < panic_force(a) && a->kind == GP_GRUNT && elite_friend_within(g, a, PANIC_AREA_ELITE_WU)) type = 0;   /* communicate_failure: an Elite near, the Grunt only shouts */
        if (type) {
            if ((a->dcrouch & (GP_DCROUCH_SEEK | GP_DCROUCH_PANIC)) == (GP_DCROUCH_SEEK | GP_DCROUCH_PANIC)) { if (type > pn->type) pn->type = (uint8_t)type; }
            else if (!(pn->flee_failed && s->tick <= pn->flee_failed - 1 + PANIC_FAILED_TICKS)) try_to_panic(s, d, w, g, u, a, slot, type, type >= panic_force(a));
        }
    } else {
        pn->pending = 0;
        a->dcrouch &= (uint8_t)~GP_DCROUCH_PANIC;
    }
    if ((a->dcrouch & (GP_DCROUCH_SEEK | GP_DCROUCH_PANIC)) == (GP_DCROUCH_SEEK | GP_DCROUCH_PANIC)) return panic_flee(s, d, g, w, u, a, slot, slice, df);
    if (a->dcrouch & GP_DCROUCH_COWER) {
        if (a->dcrouch & GP_DCROUCH_PANIC) {
            /* action_guard.c:598-656: the panicked cower counts down and ends (the Jackal's emerge rule is for an unpanicked one, actor_type_jackal.c:94-96);
             * can_stop_guarding (actions.c:1484-1487) still lets it go at combat_status >= 6 */
            if (pn->cower) pn->cower--;
            if (!pn->cower || gameplay_actor_sees_target(a)) {
                a->dcrouch &= (uint8_t)~(GP_DCROUCH_COWER | GP_DCROUCH_PANIC);
                pn->cower = 0;
                discard_position(u, u->position); u->position = -1;   /* :617-655 the cower's firing position is discarded */
                u->reselect = 0;
                return 0;
            }
            a->goal_valid = 0;
            if (engaged) a->ai_flags |= GP_AI_HOLD;
            return 1;
        }
        if (!shield_type) { a->dcrouch &= (uint8_t)~GP_DCROUCH_COWER; u->reselect = 0; return 0; }   /* the Grunt and the Elite cower only panicked (F-GRUNT-PANIC) */
        /* actor_type_jackal.c:93-112: not panicked, not from a retreat: it cowers while the shield is under the emerge fraction (attack at combat_status >= 4, else
         * pursue), and stops cowering the tick it is back; actions.c:1472-1496 can_stop_guarding: a cowering guard leaves only at combat_status >= 6 (its target
         * visible or damaging it) -> combat_selection, the fight. Either way squad_tick picks a firing position again. */
        const float emerge = engaged ? df->emerge_attack : df->emerge_pursue;
        if (!(shield < emerge) || gameplay_actor_sees_target(a)) {
            a->dcrouch &= (uint8_t)~GP_DCROUCH_COWER;
            u->reselect = 0;
            return 0;
        }
        a->goal_valid = 0;
        if (engaged) a->ai_flags |= GP_AI_HOLD;   /* holds the spot, faces what it knows (action_guard.c:829-853, :915-927) */
        return 1;
    }
    if (!JACKAL_COVER || !shield_type) { a->dcrouch &= (uint8_t)~GP_DCROUCH_SEEK; return 0; }
    if (a->dcrouch & GP_DCROUCH_SEEK) {
        int valid = u->position >= 0 && (uint32_t)u->position < e->position_count;
        /* action_flee.c:658-664: each timeslice, a spot the target can see is given up for another (action_flee_current_position_exposed); none left:
         * unable_to_flee (:672-679) -> jackal_decide_action's flee case, handle_combat_status(TRUE, TRUE): the fight again */
        if (slice && engaged && (!valid || cover_exposed(w, a, d->positions[e->first_position + (uint32_t)u->position].pos))) {
            int pick = pick_cover(s, d, w, g, a, mask, df->max_seek_cover_distance > 0.0f ? df->max_seek_cover_distance : COVER_DEFAULT_RANGE);
            if (pick < 0) { a->dcrouch &= (uint8_t)~GP_DCROUCH_SEEK; u->reselect = 0; pn->flee_failed = s->tick + 1; return 0; }
            if (pick != u->position) { u->position = (int16_t)pick; u->stall = 0; u->last_distance = 1.0e9f; }
            valid = 1;
        }
        if (!valid) { a->goal_valid = 0; return 1; }   /* waits for its timeslice to choose a spot */
        const float *pos = d->positions[e->first_position + (uint32_t)u->position].pos;
        float distance = dist2d(a->pos, pos);
        if (distance <= FIRING_ARRIVE) {   /* action_flee.c:614-632 done_fleeing -> action_guard_setup_from_fleeing: cower TRUE */
            a->dcrouch = (uint8_t)((a->dcrouch & (uint8_t)~GP_DCROUCH_SEEK) | GP_DCROUCH_COWER);
            a->goal_valid = 0;
            if (engaged) a->ai_flags |= GP_AI_HOLD;
            return 1;
        }
        /* action_flee.c control: a move that fails discards the spot and searches again (the same stall and steering give-up as squad_tick) */
        if (distance < u->last_distance - 0.02f) { u->last_distance = distance; u->stall = 0; }
        else if (++u->stall > STALL_TICKS) { discard_position(u, u->position); u->position = -1; u->stall = 0; u->last_distance = 1.0e9f; a->goal_valid = 0; return 1; }
        if (steer(w, a, slot, pos)) { discard_position(u, u->position); u->position = -1; u->stall = 0; u->last_distance = 1.0e9f; a->goal_valid = 0; }
        return 1;
    }
    /* actions.c:1789-1849: on its timeslice, shield at or under the hide fraction, fighting (action class 3 / 4: squad_tick's fight, never under a command list),
     * combat_status >= 2, the 30 tick retry stamped before the attempt, actor_action_allow_cover_seeking (actions.c:2170-2218: recent body damage at least the
     * cover damage threshold; the hide target not visible time is 0 for every Jackal actr and not exported; no berserk Jackal, no passenger in squad_tick) */
    if (!slice || !engaged || shield > df->hide_shield_fraction) return 0;
    if (s->cover_last[slot] && s->tick - s->cover_last[slot] < COVER_RETRY_TICKS) return 0;
    s->cover_last[slot] = s->tick;
    if (df->cover_damage_threshold > 0.0f && a->recent_body_damage < df->cover_damage_threshold) return 0;
    int pick = pick_cover(s, d, w, g, a, mask, df->max_seek_cover_distance > 0.0f ? df->max_seek_cover_distance : COVER_DEFAULT_RANGE);
    if (pick < 0) {   /* :1840-1849 no cover: allow_defensive_cover -> actor_action_try_to_panic(type 4, the target, forced) */
        return JACKAL_PANIC && try_to_panic(s, d, w, g, u, a, slot, AI_PANIC_NO_COVER, 1) ? 1 : 0;
    }
    a->dcrouch |= GP_DCROUCH_SEEK;
    u->position = (int16_t)pick; u->stall = 0; u->last_distance = 1.0e9f;
    a->goal_valid = 0;
    return 1;   /* it walks from the next tick (its firing position is the cover spot now: position_claimed keeps the others off it) */
}

/* #11 (F-A10-CREW-FLEE): a squad whose initial state is fleeing (a10 containment_1's flee_crewman). OpenCE actions.c:914-918 actor_action_set_default_state uses the
 * initial state once; :980-1000 state 11 -> action_flee_setup(panic 13, no prop, forced) (action_flee.c:343-395: a forced panic flee to the defending guard groups'
 * firing positions, actor_firing_position.c:1032-1033); none found: guard at the current position, then global_default_states[11] = 8 (actions.c:689, :939-947, guard
 * the current position), which the port's unit with no state does (it stands). The flee itself is the Grunt / Jackal panic flee (pick_panic, panic_flee). Crew only:
 * cover_tick owns the other kinds' panic. 1: it owns the unit this tick. */
static int crew_flee(ai_state_t *s, const ai_data_t *d, gameplay_t *g, const ai_world_t *w, ai_unit_t *u, gameplay_actor_t *a, int slot, int slice) {
    if (u->state == AI_STATE_FLEEING) {
        if (!slice) { a->goal_valid = 0; return 1; }   /* the decision is on its timeslice (actors.c:1381) */
        u->state = AI_STATE_NONE;
        if (!try_to_panic(s, d, w, g, u, a, slot, AI_PANIC_INITIAL_FLEE, 1)) return 0;
    }
    if ((a->dcrouch & (GP_DCROUCH_SEEK | GP_DCROUCH_PANIC)) == (GP_DCROUCH_SEEK | GP_DCROUCH_PANIC)) return panic_flee(s, d, g, w, u, a, slot, slice, gameplay_actor_panic_defense(a));
    return 0;
}

/* slice: this actor has the tick's timeslice (ai_update): the only tick it may choose a firing position (phase 8). */
static void squad_tick(ai_state_t *s, const ai_data_t *d, gameplay_t *g, const ai_world_t *w, gameplay_actor_t *a, int slot, int slice) {
    ai_unit_t *u = &s->unit[a->id];
    const ai_squad_t *q = squad_of(d, u);
    if (!q) { a->goal_valid = 0; return; }
    int engaged = actor_engaged(a);
    int defending = u->platoon < 8 && ((s->encounter[u->encounter].defending >> u->platoon) & 1u);
    if (engaged && gameplay_actor_charges(a, defending)) { a->dcrouch &= (uint8_t)~GP_DCROUCH_AI; charge(w, u, a, slot); return; }   /* the charge action, not the fight action: no firing position */
    if (a->kind == GP_CREW && crew_flee(s, d, g, w, u, a, slot, slice)) return;
    uint32_t mask = squad_mask(q, defending, engaged, u->state);
    if (cover_tick(s, d, g, w, u, a, slot, slice, mask, engaged)) return;   /* J2b: the cover flee and the cower */
    if (!mask) { u->position = -1; chase(w, a, slot, engaged); return; }
    const ai_encounter_t *e = &d->encounters[u->encounter];
    if (u->reselect) u->reselect--;
    int valid = u->position >= 0 && (uint32_t)u->position < e->position_count &&
                ((mask >> d->positions[e->first_position + (uint32_t)u->position].group) & 1u);
    if ((!valid || !u->reselect) && slice) {   /* phase 8: a choice is made on the actor's timeslice only (actors.c:1381, action_fight.c:133) */
        int pick = pick_position(s, d, g, w, a, mask, engaged);
        if (pick != u->position) {
            if (valid && pick >= 0) discard_position(u, u->position);   /* actor_firing_position.c:2625: it leaves a position it could have kept */
            u->stall = 0; u->last_distance = 1.0e9f;
        }
        u->position = (int16_t)pick;
        u->reselect = (uint16_t)((engaged ? 90 : 240) + (a->id & 7u));   /* phase 8 item 3: staggered by the unit, so the timers never re-align */
        valid = pick >= 0;
    }
    if (!valid) {
        /* Waiting for its timeslice to choose a position: it stands (and shoots) instead of walking at the target and turning round again when the
         * choice comes (the straight chase gameplay.c does when goal_valid is 0). No position free at all: it goes for the target it knows. */
        if (!slice && engaged) { a->goal_valid = 0; a->ai_flags |= GP_AI_HOLD; }
        else if (unreach_on && unr_all_marked) { unr_stat[2]++; a->goal_valid = 0; if (engaged) a->ai_flags |= GP_AI_HOLD; }   /* #441: OpenCE's action fails and the actor chooses again: nothing reachable, it fights from where it stands */
        else chase(w, a, slot, engaged);
        return;
    }
    const float *pos = d->positions[e->first_position + (uint32_t)u->position].pos;
    if (dist2d(a->pos, pos) <= FIRING_ARRIVE) {
        a->goal_valid = 0;
        if (engaged) a->ai_flags |= GP_AI_HOLD;   /* it fights from here instead of chasing */
        return;
    }
    float distance = dist2d(a->pos, pos);
    if (distance < u->last_distance - 0.02f) { u->last_distance = distance; u->stall = 0; }
    else if (++u->stall > STALL_TICKS) {   /* the world blocks the way (a closed door, a drop): try another position, not this one */
        if (unreach_on) unreach_mark(e->first_position + (uint32_t)u->position, a->kind);   /* #441 */
        discard_position(u, u->position); u->position = -1; u->reselect = 30; u->stall = 0; u->last_distance = 1.0e9f;
        a->goal_valid = 0;
        return;
    }
    if (steer(w, a, slot, pos)) {   /* stuck three times in a row on the way: out of reach, take another position now, not after STALL_TICKS */
        if (unreach_on) unreach_mark(e->first_position + (uint32_t)u->position, a->kind);   /* #441 */
        discard_position(u, u->position); u->position = -1; u->reselect = 5; u->stall = 0; u->last_distance = 1.0e9f;
        a->goal_valid = 0;
    }
}

/* encounters.c:3281 encounter_test_rule: whether a platoon's rule has fired. dead / total over the units the platoon holds now. */
static int rule_fired(int rule, int dead, int total) {
    if (total <= 0) return 0;
    switch (rule) {
    case AI_RULE_ANYBODY_DEAD: return dead >= 1;
    case AI_RULE_25_DEAD: return dead * 4 >= total;
    case AI_RULE_50_DEAD: return dead * 2 >= total;
    case AI_RULE_75_DEAD: return dead * 4 >= total * 3;
    case AI_RULE_ALL_BUT_ONE_DEAD: return dead >= total - 1;
    case AI_RULE_ALL_DEAD: return dead >= total;
    case AI_RULE_75_STRENGTH: return (total - dead) * 4 <= total * 3;
    case AI_RULE_50_STRENGTH: return (total - dead) * 2 <= total;
    case AI_RULE_25_STRENGTH: return (total - dead) * 4 <= total;
    default: return 0;
    }
}

/* Whether a squad is an automatic migration target now (encounters.c:2627 squad->automatic_migration_target): the definition bit (_squad_automatic_migration_bit), flipped by the
 * squads' ai_automatic_migration_target orders (ai_script.c:1462). The state keeps the flip, so a zeroed state is the definition. */
static int squad_auto_target(const ai_state_t *s, const ai_squad_t *sq, uint32_t e, uint32_t q) {
    int flipped = q < 64u && ((s->encounter[e].auto_flip[q >> 5] >> (q & 31u)) & 1u);
    return ((sq->flags & AI_SQUAD_AUTOMATIC_MIGRATION) != 0) ^ flipped;
}

/* Whether squad `q` of encounter `e` is one of the squads an order names: the whole encounter (kind 0), the squads of a platoon (1) or one squad (2); ai_script.c ai_index_squad_iterator. */
static int squad_selected(const ai_squad_t *sq, uint32_t q, uint32_t kind, uint32_t child) {
    return kind == 0u || (kind == 1u && sq->platoon == (int16_t)child) || (kind == 2u && q == child);
}

/* Whether the actor of a unit never goes dormant: encounter->force_active (actors.c:3975) or squad->disable_dormant (encounters.c:776 sets dormant_desire FALSE, which the actor update
 * treats as force_active does, actors.c:3978; the port wakes the actor in gameplay.c for either). */
#define ENCOUNTER_REMAIN_ACTIVE_TIME 150   /* encounters.c:334 */
static int unit_force_active(const ai_state_t *s, const ai_unit_t *u) {
    if (u->encounter >= CAMPAIGN_MAX_ENCOUNTERS) return 0;
    const ai_encounter_state_t *e = &s->encounter[u->encounter];
    /* ai_link_activation: an encounter that is not active itself stays active while a linked one is (encounters.c:4144-4159: link_encounter->remain_active_timer > 0) */
    for (unsigned k = 0; k < 3 && e->link[k]; k++)
        if (e->link[k] - 1u < CAMPAIGN_MAX_ENCOUNTERS && s->encounter[e->link[k] - 1u].pvs_until > s->tick) return 1;
    return e->force_active || (u->squad < 64u && ((e->dormant_off[u->squad >> 5] >> (u->squad & 31u)) & 1u));
}

/* The blind / deaf flags of the unit's CURRENT encounter (actor->meta.encounter_index: a migrated unit takes its new encounter's state, actor_perception.c:3795). */
static uint16_t unit_senses(const ai_state_t *s, const ai_unit_t *u) {
    if (u->encounter >= CAMPAIGN_MAX_ENCOUNTERS) return 0;
    const uint8_t e = s->encounter[u->encounter].senses;
    return (uint16_t)((e & AI_SENSE_BLIND ? GP_AI_BLIND : 0) | (e & AI_SENSE_DEAF ? GP_AI_DEAF : 0));
}

void ai_senses_get(const ai_state_t *s, uint32_t blind[CAMPAIGN_MAX_ENCOUNTERS / 32], uint32_t deaf[CAMPAIGN_MAX_ENCOUNTERS / 32]) {
    for (unsigned i = 0; i < CAMPAIGN_MAX_ENCOUNTERS / 32; i++) blind[i] = deaf[i] = 0;
    for (unsigned e = 0; e < CAMPAIGN_MAX_ENCOUNTERS; e++) {
        if (s->encounter[e].senses & AI_SENSE_BLIND) blind[e >> 5] |= 1u << (e & 31u);
        if (s->encounter[e].senses & AI_SENSE_DEAF) deaf[e >> 5] |= 1u << (e & 31u);
    }
}

void ai_senses_set(ai_state_t *s, const uint32_t blind[CAMPAIGN_MAX_ENCOUNTERS / 32], const uint32_t deaf[CAMPAIGN_MAX_ENCOUNTERS / 32]) {
    for (unsigned e = 0; e < CAMPAIGN_MAX_ENCOUNTERS; e++)
        s->encounter[e].senses = (uint8_t)(((blind[e >> 5] >> (e & 31u)) & 1u ? AI_SENSE_BLIND : 0) | ((deaf[e >> 5] >> (e & 31u)) & 1u ? AI_SENSE_DEAF : 0));
}

/* ai_migrate :2558: a unit becomes a unit of squad `to` (the squad of its own index in another encounter when the reference is not a squad). */
static void migrate_unit(ai_state_t *s, const ai_data_t *d, gameplay_actor_t *a, uint32_t index, uint32_t to) {
    ai_unit_t *u = &s->unit[index];
    uint32_t kind = to >> 30, enc = to & 0xffffu, child = (to >> 16) & 255u;
    if (enc >= d->encounter_count) return;
    const ai_encounter_t *e = &d->encounters[enc];
    if (!e->squad_count) return;
    unsigned squad = child;
    if (kind != 2) {
        squad = u->squad < e->squad_count ? u->squad : 0;
        if (kind == 1)
            for (unsigned k = 0; k < e->squad_count; k++) if (d->squads[e->first_squad + k].platoon == (int16_t)child) { squad = k; break; }
    }
    if (squad >= e->squad_count) squad = 0;
    u->encounter = (uint16_t)enc; u->squad = (uint8_t)squad;
    int16_t platoon = d->squads[e->first_squad + squad].platoon;
    u->platoon = platoon >= 0 ? (uint8_t)platoon : 0;
    u->state = d->squads[e->first_squad + squad].initial;
    u->position = -1; clear_discards(u); u->reselect = 0; u->stall = 0; u->last_distance = 1.0e9f;
    if (a) a->encounter = (uint16_t)enc;
}

/* ---- scripted orders ---- */
typedef struct { gameplay_t *g; uint32_t b, extra; int op; unsigned seen; } op_ctx_t;

static void mirror_flags(const ai_unit_t *u, gameplay_actor_t *a) {
    a->flags &= (uint8_t)~GP_ACTOR_DANGER;   /* the old AI flag rebuild cleared this tick-only goal too; invulnerability and remote ownership stay separate */
    a->ai_flags = (uint16_t)((u->flags & AI_U_BRAINDEAD ? GP_AI_BRAINDEAD : 0) | (u->flags & AI_U_PLAYFIGHT ? GP_AI_PLAYFIGHT : 0) |
                            (u->flags & AI_U_IGNORED ? GP_AI_IGNORED : 0) | (u->flags & AI_U_IMPERVIOUS ? GP_AI_IMPERVIOUS : 0) | (u->flags2 & AI_U2_PREFERRED ? GP_AI_PREFERRED : 0) | (u->flags2 & AI_U2_NO_MELEE ? GP_AI_NO_MELEE : 0) | (u->flags2 & AI_U2_BERSERK ? GP_AI_FORCE_BERSERK : 0) |
                            (a->ai_flags & (GP_AI_OBEY | GP_AI_HOLD | GP_AI_SEATED | GP_AI_KEEP_YAW)));
}

static void op_unit(ai_unit_t *u, uint32_t i, op_ctx_t *x) {
    gameplay_actor_t *a = actor_of(x->g, i);
    switch (x->op) {
    case AI_OP_BRAINDEAD: if (x->extra) u->flags |= AI_U_BRAINDEAD; else u->flags &= (uint8_t)~AI_U_BRAINDEAD; break;
    case AI_OP_PLAYFIGHT: if (x->extra) u->flags |= AI_U_PLAYFIGHT; else u->flags &= (uint8_t)~AI_U_PLAYFIGHT; break;
    case AI_OP_FREE: u->flags |= AI_U_FREE; break;
    case AI_OP_DISREGARD: if (x->extra) u->flags |= AI_U_IGNORED; else u->flags &= (uint8_t)~AI_U_IGNORED; break;
    case AI_OP_PREFER_TARGET: if (x->extra) u->flags2 |= AI_U2_PREFERRED; else u->flags2 &= (uint8_t)~AI_U2_PREFERRED; break;
    case AI_OP_BERSERK: if (x->extra) u->flags2 |= AI_U2_BERSERK; else u->flags2 &= (uint8_t)~AI_U2_BERSERK; if (a) gameplay_actor_script_berserk(a, x->extra != 0); break;
    case AI_OP_IMPERVIOUS: if (x->extra) u->flags |= AI_U_IMPERVIOUS; else u->flags &= (uint8_t)~AI_U_IMPERVIOUS; break;
    case AI_OP_TIMER_EXPIRE: if (u->flags & AI_U_HELD) u->release_tick = 0; break;   /* released on the next tick */
    case AI_OP_TRY_FIGHT: if (a) a->prefer = (int16_t)(x->b & 0xffffu); break;
    case AI_OP_TRY_FIGHT_PLAYER: if (a) a->prefer = GP_PREFER_PLAYER; break;
    case AI_OP_TRY_FIGHT_NOTHING: if (a) a->prefer = GP_PREFER_NONE; break;
    case AI_OP_COMMAND_LIST: start_list(&u->cl, (int)x->extra); break;
    case AI_OP_ADVANCE: if (u->cl.list >= 0) { u->cl.flags |= AI_CL_TOLD; u->cl.flags &= (uint8_t)~AI_CL_WAITING; } break;
    case AI_OP_COMMAND_LIST_UNIT:
        if (x->seen++ == (x->extra >> 16) - 1u) start_list(&u->cl, (int)(x->extra & 0xffffu));
        break;
    default: break;
    }
    if (a) mirror_flags(u, a);
}

static void platoon_bits(const ai_data_t *d, uint32_t ref, uint8_t *mask_out, unsigned *encounter) {
    uint32_t kind = ref >> 30, child = (ref >> 16) & 255u, enc = ref & 0xffffu;
    *encounter = enc;
    *mask_out = 0;
    if (enc >= d->encounter_count) return;
    unsigned count = d->encounters[enc].platoon_count > 8 ? 8 : d->encounters[enc].platoon_count;
    if (kind == 1) { if (child < 8) *mask_out = (uint8_t)(1u << child); }
    else *mask_out = (uint8_t)((1u << count) - 1u);   /* the whole encounter: every platoon */
}

void ai_op(ai_state_t *s, const ai_data_t *d, const campaign_t *c, gameplay_t *g, int op, uint32_t a, uint32_t b, uint32_t extra) {
    op_ctx_t x = { g, b, extra, op, 0 };
    unsigned enc;
    uint8_t bits;
    switch (op) {
    case AI_OP_MAGIC_SEE:
    case AI_OP_MAGIC_SEE_PLAYERS:
        for (int k = 0; k < AI_MAX_PAIRS; k++) {
            ai_pair_t *m = &s->magic[k];
            if (m->until <= s->tick || (m->a == a && m->b == (op == AI_OP_MAGIC_SEE ? b : CAMPAIGN_NONE))) {
                m->a = a; m->b = op == AI_OP_MAGIC_SEE ? b : CAMPAIGN_NONE; m->until = s->tick + MAGIC_LIFETIME_TICKS;
                break;
            }
        }
        return;
    case AI_OP_PLAYFIGHT:
        platoon_bits(d, a, &bits, &enc);
        if (enc < CAMPAIGN_MAX_ENCOUNTERS) s->encounter[enc].playfight = (uint8_t)(extra != 0);
        break;
    case AI_OP_DEFEND: case AI_OP_ATTACK:
        platoon_bits(d, a, &bits, &enc);
        if (enc < CAMPAIGN_MAX_ENCOUNTERS) {
            if (op == AI_OP_DEFEND) s->encounter[enc].defending |= bits; else s->encounter[enc].defending &= (uint8_t)~bits;
            s->encounter[enc].rule_done |= bits;   /* an explicit order settles the platoon: its defend rule no longer toggles it */
        }
        return;
    case AI_OP_MANEUVER_ENABLE:
        platoon_bits(d, a, &bits, &enc);
        if (enc < d->encounter_count && enc < CAMPAIGN_MAX_ENCOUNTERS) {
            if (extra) s->encounter[enc].maneuver_off &= (uint8_t)~bits; else s->encounter[enc].maneuver_off |= bits;
        }
        return;
    case AI_OP_LINK_ACTIVATION: {   /* ai_scripting_link_activation (ai_script.c:3732) -> encounter_link_activation (encounters.c:1418): add the link once, at most 3 per encounter */
        const uint32_t e = a & 0xffffu, l = extra & 0xffffu;
        if (e >= d->encounter_count || e >= CAMPAIGN_MAX_ENCOUNTERS || l >= d->encounter_count || l >= CAMPAIGN_MAX_ENCOUNTERS) return;
        ai_encounter_state_t *st = &s->encounter[e];
        unsigned k = 0;
        while (k < 3 && st->link[k] && st->link[k] != l + 1u) k++;
        if (k < 3) st->link[k] = (uint16_t)(l + 1u);
        return;
    }
    case AI_OP_FOLLOW_DISTANCE: {   /* ai_scripting_follow_distance (ai_script.c:1508): encounter->follow_target_distance = distance, the float bits in extra (ai_script.c:1521) */
        const uint32_t e = a & 0xffffu;
        if (e < d->encounter_count && e < CAMPAIGN_MAX_ENCOUNTERS) dce_memcpy(&s->encounter[e].follow_distance, &extra, sizeof(float));
        return;
    }
    case AI_OP_RETREAT:
        platoon_bits(d, a, &bits, &enc);
        if (enc >= d->encounter_count || enc >= CAMPAIGN_MAX_ENCOUNTERS) return;
        bits &= (uint8_t)~s->encounter[enc].maneuver_off;   /* encounters.c:3940: a platoon with maneuver_disable does not maneuver */
        s->encounter[enc].maneuvering |= bits;
        for (uint32_t i = 0; i < c->spawn_count && i < s->rows; i++) {   /* encounters.c:3912: to the squad's maneuver squad */
            ai_unit_t *u = &s->unit[i];
            if (!campaign_spawn_alive(c, i) || u->encounter != enc || u->platoon >= 8 || !((bits >> u->platoon) & 1u)) continue;
            const ai_squad_t *q = squad_of(d, u);
            gameplay_actor_t *ma = actor_of(g, i);
            /* J2c: actor_stimulus_maneuvering (actor_stimulus.c:1068-1097): a platoon flagged flee upon maneuvering panics its units (type 6, forced) */
            if (JACKAL_PANIC && ma && ma->state != GP_DEAD && platoon_flees(d, enc, u->platoon) && gameplay_actor_panic_defense(ma))
                panic_raise(&s->panic[ma - g->actors], AI_PANIC_PLATOON);
            if (q && q->maneuver_to >= 0) migrate_unit(s, d, ma, i, 0x80000000u | ((uint32_t)q->maneuver_to << 16) | enc);
        }
        return;
    case AI_OP_AUTO_MIGRATION: {   /* ai_script.c:1462 ai_scripting_automatic_migration_target: every squad of the reference gets squad->automatic_migration_target = extra */
        const uint32_t e = a & 0xffffu, kind = a >> 30, child = (a >> 16) & 255u;
        if (e >= d->encounter_count || e >= CAMPAIGN_MAX_ENCOUNTERS || kind > 2u) return;
        const ai_encounter_t *ed = &d->encounters[e];
        for (uint32_t q = 0; q < ed->squad_count && q < 64u; q++) {
            const ai_squad_t *sq = &d->squads[ed->first_squad + q];
            if (!squad_selected(sq, q, kind, child)) continue;
            if (squad_auto_target(s, sq, e, q) != (extra != 0)) s->encounter[e].auto_flip[q >> 5] ^= 1u << (q & 31u);
        }
        return;
    }
    case AI_OP_ALLOW_DORMANT: {   /* ai_script.c:1363 ai_scripting_allow_dormant: squad->disable_dormant = !allow for every squad of the reference */
        const uint32_t e = a & 0xffffu, kind = a >> 30, child = (a >> 16) & 255u;
        if (e >= d->encounter_count || e >= CAMPAIGN_MAX_ENCOUNTERS || kind > 2u) return;
        const ai_encounter_t *ed = &d->encounters[e];
        for (uint32_t q = 0; q < ed->squad_count && q < 64u; q++) {
            if (!squad_selected(&d->squads[ed->first_squad + q], q, kind, child)) continue;
            if (extra) s->encounter[e].dormant_off[q >> 5] &= ~(1u << (q & 31u)); else s->encounter[e].dormant_off[q >> 5] |= 1u << (q & 31u);
        }
        return;
    }
    case AI_OP_RENEW:   /* ai_script.c:3353 ai_scripting_renew: body and shield vitality back to full (grenades are not refilled), for the living actors of the reference */
        for (uint32_t i = 0; i < c->spawn_count && i < s->rows; i++) {
            gameplay_actor_t *ra;
            if (!campaign_spawn_alive(c, i) || !member_of(s, c, i, a) || !(ra = actor_of(g, i)) || ra->state == GP_DEAD) continue;
            if (ra->max_body > 0.0f) ra->health = ra->max_body;
            if (ra->max_shield > 0.0f) ra->shield = ra->max_shield;
        }
        return;
    case AI_OP_LAND: return;   /* ai_land does it: it needs a writable campaign */
    case AI_OP_ACTIVE: s->inactive = (uint8_t)(extra == 0); return;   /* ai_globals_ai_active */
    case AI_OP_FOLLOW:
        if (a != CAMPAIGN_NONE && (a & 0xffffu) < CAMPAIGN_MAX_ENCOUNTERS) s->encounter[a & 0xffffu].follow = (uint8_t)(extra != 0);   /* 1 players, 0 none (ai_script.c:1457, :1503) */
        return;
    case AI_OP_FOLLOW_AI:   /* ai_script.c:1570-1583: ai_reference != NONE; the target NONE -> _follow_target_none, else _follow_target_ai with the reference */
        if (a != CAMPAIGN_NONE && (a & 0xffffu) < CAMPAIGN_MAX_ENCOUNTERS) {
            s->encounter[a & 0xffffu].follow = extra == CAMPAIGN_NONE ? 0u : 2u;
            s->encounter[a & 0xffffu].follow_ref = extra;
        }
        return;
    case AI_OP_SET_BLIND: case AI_OP_SET_DEAF: {   /* ai_script.c:1707 / :1681: ai_reference != NONE -> encounter_set_blind / _deaf(ai_reference & 0xffff) (encounters.c:1097, :1107; only once the AI is initialised for the map) */
        const uint32_t e = a & 0xffffu;
        if (a == CAMPAIGN_NONE || e >= CAMPAIGN_MAX_ENCOUNTERS) return;
        const uint8_t bit = op == AI_OP_SET_BLIND ? AI_SENSE_BLIND : AI_SENSE_DEAF;
        if (extra) s->encounter[e].senses |= bit; else s->encounter[e].senses &= (uint8_t)~bit;
        for (uint32_t i = 0; i < c->spawn_count && i < s->rows; i++) {   /* the resident actors of that encounter now, not at the next ai_update */
            gameplay_actor_t *ra;
            if (s->unit[i].encounter != e || !campaign_spawn_alive(c, i) || !(ra = actor_of(g, i))) continue;
            ra->ai_flags = (uint16_t)((ra->ai_flags & ~(GP_AI_BLIND | GP_AI_DEAF)) | unit_senses(s, &s->unit[i]));
        }
        return;
    }
    case AI_OP_FORCE_ACTIVE:   /* ai_script.c:1588-1607: the reference's encounter, encounter->force_active (PERF_PLAN phase 7: no dormancy) */
        if ((a & 0xffffu) < CAMPAIGN_MAX_ENCOUNTERS) s->encounter[a & 0xffffu].force_active = (uint8_t)(extra != 0);
        return;
    case AI_OP_MIGRATE:
        for (uint32_t i = 0; i < c->spawn_count && i < s->rows; i++)
            if (campaign_spawn_alive(c, i) && member_of(s, c, i, a)) migrate_unit(s, d, actor_of(g, i), i, b);
        return;
    default:
        break;
    }
    for (uint32_t i = 0; i < c->spawn_count && i < s->rows; i++)
        if (campaign_spawn_alive(c, i) && member_of(s, c, i, a)) op_unit(&s->unit[i], i, &x);
}

_Static_assert(AI_OP_LAND == CAMP_AI_OP_LAND, "campaign.h CAMP_AI_OP_LAND must equal AI_OP_LAND");
_Static_assert(AI_OP_SPAWN_ACTOR == CAMP_AI_OP_SPAWN_ACTOR, "campaign.h CAMP_AI_OP_SPAWN_ACTOR must equal AI_OP_SPAWN_ACTOR");
_Static_assert(AI_OP_TELEPORT == CAMP_AI_OP_TELEPORT, "campaign.h CAMP_AI_OP_TELEPORT must equal AI_OP_TELEPORT");

void ai_land(const ai_state_t *s, campaign_t *c, gameplay_t *g, uint32_t ref, uint32_t flag) {
    if (flag >= c->point_count || flag >= 0xffffu) return;
    for (uint32_t i = 0; i < c->spawn_count && i < s->rows; i++) {
        if (!campaign_spawn_alive(c, i) || !member_of(s, c, i, ref)) continue;
        float at[3];
        c->landing[i] = (uint16_t)(flag + 1u);
        campaign_spawn_start_pos(c, i, at);
        gameplay_actor_t *a = actor_of(g, i);
        if (a) { dce_memcpy(a->pos, at, sizeof(at)); dce_memset(a->vel, 0, sizeof(a->vel)); }
        for (unsigned k = 0; k < g->persistent_count; k++)
            if (g->persistent[k].id == i) dce_memcpy(g->persistent[k].pos, at, sizeof(at));
    }
}

void ai_teleport(const ai_state_t *s, campaign_t *c, gameplay_t *g, uint32_t ref, uint32_t flag_word) {
    /* flag_word: the cutscene flag in the low 16 bits; the high 16 bits are (n + 1) for `(list_get (ai_actors ref) n)` (hs_object_teleport of that one unit), 0 for every unit of the reference */
    const uint32_t flag = flag_word & 0xffffu;
    const int only = (flag_word >> 16) ? campaign_nth_living_spawn(c, ref, (flag_word >> 16) - 1u) : -1;
    if (flag >= c->point_count || ((flag_word >> 16) && only < 0)) return;
    const campaign_point_t *p = &c->points[flag];
    for (uint32_t i = 0; i < c->spawn_count && i < s->rows; i++) {
        if (only >= 0 ? (uint32_t)only != i : (!campaign_spawn_alive(c, i) || !member_of(s, c, i, ref))) continue;
        dce_memcpy(c->spawns[i].pos, p->pos, sizeof(p->pos)); c->spawns[i].yaw = p->yaw; c->landing[i] = 0;
        gameplay_actor_t *a = actor_of(g, i);
        if (a) { dce_memcpy(a->pos, p->pos, sizeof(p->pos)); a->yaw = p->yaw; dce_memset(a->vel, 0, sizeof(a->vel)); }
        for (unsigned k = 0; k < g->persistent_count; k++)
            if (g->persistent[k].id == i) { dce_memcpy(g->persistent[k].pos, p->pos, sizeof(p->pos)); g->persistent[k].yaw = p->yaw; }
    }
}

void ai_place_unit(ai_state_t *s, const ai_data_t *d, const campaign_t *c, uint32_t spawn) {
    if (spawn >= c->spawn_count || spawn >= s->rows) return;
    const campaign_spawn_t *sp = &c->spawns[spawn];
    ai_unit_t fresh;
    dce_memset(&fresh, 0, sizeof(fresh));
    fresh.encounter = (uint16_t)sp->encounter; fresh.squad = (uint8_t)sp->squad; fresh.platoon = (uint8_t)sp->platoon;
    clear_list(&fresh.cl);
    if (spawn < d->spawn_list_count && d->spawn_lists[spawn] >= 0) start_list(&fresh.cl, d->spawn_lists[spawn]);   /* the starting location's command list */
    fresh.position = -1; clear_discards(&fresh); fresh.last_distance = 1.0e9f;
    const ai_squad_t *q = squad_of(d, &fresh);
    if (q) {
        fresh.state = q->initial;
        if (q->flags & AI_SQUAD_DELAY_FOREVER) { fresh.flags |= AI_U_HELD; fresh.release_tick = -1; }
        else if (q->delay > 0.0f) { fresh.flags |= AI_U_HELD; fresh.release_tick = s->tick + (int32_t)(q->delay * TICKS); }
        if (q->flags & AI_SQUAD_MAGIC_SIGHT_AFTER_TIMER) fresh.flags |= AI_U_WAKE_SIGHT;
    }
    s->unit[spawn] = fresh;
}

void ai_place_spawned(ai_state_t *s, const ai_data_t *d, const campaign_t *c, uint32_t spawn) {
    if (spawn >= c->spawn_count || spawn >= s->rows) return;
    const campaign_spawn_t *sp = &c->spawns[spawn];
    ai_unit_t fresh;
    dce_memset(&fresh, 0, sizeof(fresh));
    fresh.encounter = (uint16_t)sp->encounter; fresh.squad = (uint8_t)sp->squad; fresh.platoon = (uint8_t)sp->platoon;
    clear_list(&fresh.cl);
    fresh.position = -1; clear_discards(&fresh); fresh.last_distance = 1.0e9f;
    const ai_squad_t *q = squad_of(d, &fresh);
    if (q) fresh.state = q->initial;
    s->unit[spawn] = fresh;
}

void ai_place_clone(ai_state_t *s, const ai_data_t *d, const campaign_t *c, uint32_t spawn, uint32_t parent) {
    ai_place_spawned(s, d, c, spawn);
    if (spawn >= c->spawn_count || spawn >= s->rows) return;
    if (parent < d->spawn_list_count && d->spawn_lists[parent] >= 0) start_list(&s->unit[spawn].cl, d->spawn_lists[parent]);   /* the starting location's command list */
}

int ai_command_list_status(const ai_state_t *s, const ai_data_t *d, const campaign_t *c, uint32_t ref) {
    int result = 0;
    for (uint32_t i = 0; i < c->spawn_count && i < s->rows; i++) {
        if (!campaign_spawn_alive(c, i) || !member_of(s, c, i, ref)) continue;
        const ai_cl_t *cl = &s->unit[i].cl;
        int status = 0;
        if (cl->list >= 0 && (uint32_t)cl->list < d->list_count) {
            if (cl->flags & AI_CL_FINISHED) status = 1;
            else status = (cl->flags & AI_CL_WAITING) ? 2 : 3;
        }
        if (!status && cl->last_tick && cl->last_tick + 150 >= s->tick) status = 1;   /* ai_script.c:4467 */
        if (status > result) result = status;
    }
    return result;
}

/* ai_scripting_assess_status (ai_script.c:4578) of one actor, from the port's actor model (the reading of each OpenCE test is in docs/archive/campaign/CAMPAIGN_RUNTIME.md "ai_status"):
 * 0 inactive, 1 mode below combat, 2 combat mode without combat status, 3 no target above an orphan, 4 a target that is not visible, 5 a visible enemy, 6 and it shoots.
 * Stand down: no enemy seen for ENCOUNTER_ENEMY_MEMORY_TICKS 450 + post_combat_delay_timer 120 ticks (encounters.c:337, :1030-1067, :3119) -> encounter_stand_down :2027 -> alert action
 * (actions.c:2595-2602, :2035-2038) -> mode below combat, status 1, before any target test (ai_script.c:4586). DIFFERENCE: per unit, not per encounter (a member that sees keeps its
 * whole encounter active there); the maximum over a reference comes to the same once all are unseen. Dormant: its encounter out of the players' PVS is deactivated (encounters.c:4114-4148,
 * :2707-2722), meta.active FALSE, status 0. DIFFERENCE: the port's dormancy is per unit (its body's cluster), so it can read 0 a little earlier: never a soft lock. */
#define GP_STAND_DOWN_TICKS 570u
static int actor_status(const gameplay_actor_t *a) {
    if (a->state == GP_DEAD) return 0;                 /* meta.active is FALSE for a dead actor: the iterator skips it, status 0 */
    if (a->dormant) return 0;
    if (actor_engaged(a)) return a->fire.state != AIF_NONE ? 6 : 5;   /* actor_perception: a visible enemy; shoot_at_target while the fire state runs (a burst, a pause, a hold) */
    if (a->seen_ever && a->unseen >= GP_STAND_DOWN_TICKS) return 1;
    if (a->target != GP_TARGET_NONE) return 4;         /* it keeps a target it does not see now (acknowledged enemy): below _actor_target_visible_enemy */
    if (a->seen_ever) return 3;                        /* combat mode, combat_status set, the target gone: below _actor_target_definite_orphan */
    return 1;                                          /* never met an enemy: idle or alert, mode < _actor_mode_combat */
}

/* ai_scripting_status (ai_script.c:2988): the maximum status over the living actors of the reference. A squad that is still in its delay has no actors yet (encounters.c
 * creates them when the delay ends); a living unit with no resident actor (more than the 32 nearest, gameplay.c) has no state the port keeps, so it counts as idle (1). */
int ai_status(const ai_state_t *s, const campaign_t *c, const gameplay_t *g, uint32_t ref) {
    int result = 0;
    for (uint32_t i = 0; i < c->spawn_count && i < s->rows; i++) {
        if (!campaign_spawn_alive(c, i) || !member_of(s, c, i, ref) || (s->unit[i].flags & AI_U_HELD)) continue;
        int status = 1;
        for (int k = 0; k < GP_MAX_ACTORS; k++)
            if (g->actors[k].occupied && g->actors[k].id == i) { status = actor_status(&g->actors[k]); break; }
        if (status > result) result = status;
    }
    return result;
}

int ai_conversation_begin(const ai_state_t *s, const ai_data_t *d, const campaign_t *c, uint32_t conversation) {
    if (conversation >= d->conversation_count) return 1;
    const ai_conversation_t *cv = &d->conversations[conversation];
    for (uint32_t k = 0; k < cv->participant_count && cv->first_participant + k < d->participant_count; k++) {
        const ai_participant_t *p = &d->participants[cv->first_participant + k];
        if (p->encounter == 0xffffffffu || p->optional) continue;
        int found = 0;
        for (uint32_t i = 0; i < c->spawn_count && i < s->rows && !found; i++)
            found = campaign_spawn_alive(c, i) && s->unit[i].encounter == p->encounter && !(s->unit[i].flags & AI_U_HELD);
        if (!found) return 5;
    }
    return 1;
}

void ai_set_boarding(ai_state_t *s, uint32_t spawn, int on) {
    if (spawn >= s->rows) return;
    if (on) s->unit[spawn].flags |= AI_U_BOARD; else s->unit[spawn].flags &= (uint8_t)~AI_U_BOARD;
}

/* ---- 9c P3: vehicle encounters (ai_script.c :3063 ai_scripting_vehicle_encounter, actors.c :1638-1717 actor_input_update) ---- */
int ai_vehicle_target(const ai_data_t *d, uint32_t ref, int *encounter, int *squad) {
    *encounter = *squad = -1;
    if (!d || ref == CAMPAIGN_NONE) return 0;                     /* :3085 ai_reference != NONE */
    const uint32_t enc = ref & 0xffffu, kind = ref >> 30, child = (ref >> 16) & 255u;
    if (enc >= d->encounter_count) return 0;                      /* :3090 VALID_INDEX(encounter_index, ai_encounters.count) */
    const ai_encounter_t *e = &d->encounters[enc];
    uint32_t q = 0;                                               /* :3096: an encounter reference means squad 0 */
    if (kind == 1u) {                                             /* :3102-3126: a platoon reference: its first squad, else squad 0 */
        for (q = 0; q < e->squad_count; q++) if (d->squads[e->first_squad + q].platoon == (int16_t)child) break;
        if (q >= e->squad_count) q = 0;
    } else if (kind == 2u) q = child;                             /* :3127 */
    else if (kind != 0u) return 0;                                /* :3131 unreachable in OpenCE; a named biped's reference here */
    if (q >= e->squad_count) return 0;                            /* :3135 VALID_INDEX(squad_index, squads.count) */
    *encounter = (int)enc; *squad = (int)q;
    return 1;
}

int ai_unit_group(const ai_state_t *s, uint32_t spawn, unsigned *encounter, unsigned *squad, unsigned *platoon) {
    if (!s || spawn >= s->rows) return 0;
    const ai_unit_t *u = &s->unit[spawn];
    if (encounter) *encounter = u->encounter;
    if (squad) *squad = u->squad;
    if (platoon) *platoon = u->platoon;
    return 1;
}

int ai_vehicle_should_migrate(const ai_state_t *s, const ai_data_t *d, uint32_t spawn, unsigned encounter, unsigned squad) {
    if (!s || !d || spawn >= s->rows) return 0;
    const ai_unit_t *u = &s->unit[spawn];
    if (u->encounter != encounter) return 1;                      /* :1642-1647 */
    if (u->squad == squad) return 0;                              /* :1649 fake_squad_index != NONE (always set with the encounter here) && squad differs */
    if (encounter < CAMPAIGN_MAX_ENCOUNTERS && encounter < d->encounter_count && s->encounter[encounter].follow) {   /* :1655 encounter->follow_target_type > 0 */
        const ai_encounter_t *e = &d->encounters[encounter];
        if (u->squad < e->squad_count && squad < e->squad_count &&
            squad_auto_target(s, &d->squads[e->first_squad + u->squad], encounter, u->squad) && squad_auto_target(s, &d->squads[e->first_squad + squad], encounter, squad))
            return 0;                                             /* :1667-1671 both squads are automatic migration targets */
    }
    return 1;
}

void ai_change_encounter(ai_state_t *s, const ai_data_t *d, gameplay_t *g, uint32_t spawn, unsigned encounter, unsigned squad) {
    if (!s || !d || spawn >= s->rows || encounter > 0xffffu || squad > 255u) return;
    migrate_unit(s, d, g ? actor_of(g, spawn) : NULL, spawn, 0x80000000u | (uint32_t)squad << 16 | encounter);   /* actor_change_encounter: the squad of that encounter */
}

int ai_walk_to(const ai_world_t *w, gameplay_actor_t *a, int slot, const float dest[3]) { return steer(w, a, slot, dest); }

void ai_apply_actor(const ai_state_t *s, uint32_t spawn, gameplay_actor_t *a) {
    if (spawn >= s->rows) return;
    const ai_unit_t *u = &s->unit[spawn];
#if DCE_MULTIPLAYER
    /* a match's populate_actors runs this every 8 ticks on each body: without this a guest's human lost its mark (and its AI guard, gameplay.c attack) 6 ticks after a spawn and fired as a bot */
    const uint16_t mp_keep = a->ai_flags & GP_AI_REMOTE_HUMAN ? (uint16_t)(a->ai_flags & (GP_AI_REMOTE_HUMAN | GP_AI_BRAINDEAD)) : (uint16_t)0;
#endif
    a->ai_flags &= GP_AI_SEATED;   /* populate_actors calls this for a RESIDENT unit too (gameplay_spawn returns its slot): the seat belongs to the vehicle table, as in
                                    * the per-tick rule below (units.c unit_enter_seat: a unit stays seated until unit_exit_seat_end). A fresh spawn starts zeroed (gameplay_spawn) */
    mirror_flags(u, a);
    if (unit_force_active(s, u)) a->ai_flags |= GP_AI_FORCE_ACTIVE;
    a->ai_flags |= unit_senses(s, u);
#if DCE_MULTIPLAYER
    a->ai_flags |= mp_keep;
#endif
    a->encounter = u->encounter;
}

/* ---- per tick ---- */
/* PERF_PLAN phase 6 item 5: each magic-sight pair refreshes on its own phase of the 30 tick period (pair k when (tick + k) % 30 == 0), so the
 * pairs no longer all scan the 32 actors on the same tick. Same cadence per pair. The refresh itself is a port construct (OpenCE's
 * ai_magically_see_* acts once, at the call, actors.c:3536-3545). */
static void magic_sight(ai_state_t *s, gameplay_t *g) {
    for (int k = 0; k < AI_MAX_PAIRS; k++) {
        ai_pair_t *m = &s->magic[k];
        if (m->until <= s->tick || (s->tick + k) % MAGIC_REFRESH_TICKS != 0) continue;
        for (int ai = 0; ai < GP_MAX_ACTORS; ai++) {
            gameplay_actor_t *a = &g->actors[ai];
            if (!a->occupied || a->state == GP_DEAD || a->id >= s->rows || (s->unit[a->id].flags & AI_U_BRAINDEAD)) continue;
            if (!ai_member(s, a->id, m->a)) continue;
            if (m->b == CAMPAIGN_NONE) {   /* ai_magically_see_players */
                if (g->player.dead) continue;
                gameplay_actor_wake(a);   /* actors.c:3540-3543: magic sight of a player wakes a dormant actor */
                a->target = -1; a->last_seen = 6.0f;
                dce_memcpy(a->last_target, g->player_pos, sizeof(a->last_target));
                continue;
            }
            int best = -1;
            float best_d = 1e30f;
            for (int bi = 0; bi < GP_MAX_ACTORS; bi++) {
                const gameplay_actor_t *b = &g->actors[bi];
                if (!b->occupied || b->state == GP_DEAD || b->id >= s->rows) continue;
                if (!ai_member(s, b->id, m->b)) continue;
                float dd = dist2d(a->pos, b->pos);
                if (dd < best_d) { best_d = dd; best = bi; }
            }
            if (best < 0) continue;
            a->target = (int16_t)best; a->last_seen = 6.0f;
            dce_memcpy(a->last_target, g->actors[best].pos, sizeof(a->last_target));
            a->last_target[2] += g->actors[best].height * 0.6f;
        }
    }
}

/* encounters.c:3607 encounter_update_follow, follow_target_players with one player (the port has no second one, no ai follow target): the units of the squads that carry the definition's
 * automatic migration bit ("present") move to the migrating squad (automatic_migration_target set) whose firing positions are nearest the player. The groups a squad is measured by are
 * its platoon's attacking or defending ones (all three of: plain, search, guard); distances are 3D from the firing position to the player's feet (object_get_origin). The migration
 * needs a living unit in a present squad and at least one group, and it happens when no migrating squad has a unit left, or the best squad is nearer than the farthest living
 * migrating one by the tolerance (encounter->follow_target_distance: ai_follow_distance, AI_OP_FOLLOW_DISTANCE; encounters.c:3862, 2 wu when unset). */
static void follow_tick(ai_state_t *s, const ai_data_t *d, const campaign_t *c, gameplay_t *g, uint32_t phase) {
    for (uint32_t e = phase; e < d->encounter_count && e < CAMPAIGN_MAX_ENCOUNTERS; e += ENCOUNTER_UPDATE_INTERVAL) {
        if (!s->encounter[e].follow || (s->encounter[e].follow == 1 && g->player.dead)) continue;
        const ai_encounter_t *enc = &d->encounters[e];
        const uint32_t squads = enc->squad_count < 64u ? enc->squad_count : 64u;
        uint32_t current_count[64], squad_groups[64], all_groups = 0;
        uint8_t present[64], migrating[64];
        dce_memset(current_count, 0, sizeof(current_count)); dce_memset(present, 0, sizeof(present)); dce_memset(migrating, 0, sizeof(migrating)); dce_memset(squad_groups, 0, sizeof(squad_groups));
        for (uint32_t i = 0; i < c->spawn_count && i < s->rows; i++) {   /* squad->current_count: the living actors (a squad still in its delay has none) */
            const ai_unit_t *u = &s->unit[i];
            if (u->encounter == e && u->squad < squads && campaign_spawn_alive(c, i) && !(u->flags & AI_U_HELD)) current_count[u->squad]++;
        }
        uint32_t living = 0;
        for (uint32_t q = 0; q < squads; q++) {
            const ai_squad_t *sq = &d->squads[enc->first_squad + q];
            if (!(sq->flags & AI_SQUAD_AUTOMATIC_MIGRATION)) continue;
            present[q] = 1; living += current_count[q];
            if (!squad_auto_target(s, sq, e, q)) continue;
            migrating[q] = 1;
            const int defending = sq->platoon >= 0 && sq->platoon < 8 && ((s->encounter[e].defending >> sq->platoon) & 1u);
            squad_groups[q] = defending ? sq->mask[AI_MASK_DEFENDING] | sq->mask[AI_MASK_DEFENDING_SEARCH] | sq->mask[AI_MASK_DEFENDING_GUARD]
                                        : sq->mask[AI_MASK_ATTACKING] | sq->mask[AI_MASK_ATTACKING_SEARCH] | sq->mask[AI_MASK_ATTACKING_GUARD];
            all_groups |= squad_groups[q];
        }
        if (!living || !all_groups) continue;
        float group_d2[32];
        for (int k = 0; k < 32; k++) group_d2[k] = 1.0e30f;
        shz_vec3_t follow = shz_vec3_init(g->player_pos[0], g->player_pos[1], g->player_pos[2]);
        if (s->encounter[e].follow == 2) {   /* _follow_target_ai (encounters.c:3648-3661, :3736-3774): every living actor of the reference is a target, and with several the last one found (a present squad exists, so every distance is finite) wins */
            int found = 0;
            for (uint32_t i = 0; i < c->spawn_count && i < s->rows; i++) {
                const gameplay_actor_t *ta;
                if (!member_of(s, c, i, s->encounter[e].follow_ref) || !campaign_spawn_alive(c, i) || !(ta = actor_of(g, i)) || ta->state == GP_DEAD) continue;
                follow = shz_vec3_init(ta->pos[0], ta->pos[1], ta->pos[2]);
                found = 1;
            }
            if (!found) continue;
        }
        for (uint32_t p = 0; p < enc->position_count; p++) {
            const ai_position_t *pos = &d->positions[enc->first_position + p];
            if (pos->group >= 32 || !((all_groups >> pos->group) & 1u)) continue;
            const float d2 = shz_vec3_distance_sqr(shz_vec3_init(pos->pos[0], pos->pos[1], pos->pos[2]), follow);
            if (d2 < group_d2[pos->group]) group_d2[pos->group] = d2;
        }
        float best = 1.0e30f, current = -1.0e30f;
        int best_squad = -1, current_squad = -1;
        for (uint32_t q = 0; q < squads; q++) {
            if (!migrating[q]) continue;
            float squad_d2 = 1.0e30f;
            for (int k = 0; k < 32; k++) if (((squad_groups[q] >> k) & 1u) && group_d2[k] < squad_d2) squad_d2 = group_d2[k];
            if (squad_d2 < best) { best = squad_d2; best_squad = (int)q; }
            if (current_count[q] && squad_d2 > current) { current = squad_d2; current_squad = (int)q; }
        }
        if (best_squad < 0) continue;
        const float tolerance = s->encounter[e].follow_distance > 0.0f ? s->encounter[e].follow_distance : 2.0f;   /* encounters.c:3862 */
        if (current_squad >= 0 && !(shz_sqrtf(best) < shz_sqrtf(current) - tolerance)) continue;
        for (uint32_t i = 0; i < c->spawn_count && i < s->rows; i++) {
            ai_unit_t *u = &s->unit[i];
            if (!campaign_spawn_alive(c, i) || (u->flags & AI_U_HELD) || u->encounter != e || u->squad >= squads || !present[u->squad] || u->squad == (uint32_t)best_squad) continue;
            migrate_unit(s, d, actor_of(g, i), i, 0x80000000u | ((uint32_t)best_squad << 16) | e);
        }
    }
}

static void platoon_tick(ai_state_t *s, const ai_data_t *d, const campaign_t *c, uint32_t phase) {
    for (uint32_t e = phase; e < d->encounter_count && e < CAMPAIGN_MAX_ENCOUNTERS; e += ENCOUNTER_UPDATE_INTERVAL) {
        const ai_encounter_t *enc = &d->encounters[e];
        for (uint32_t p = 0; p < enc->platoon_count && p < 8; p++) {
            const ai_platoon_t *pl = &d->platoons[enc->first_platoon + p];
            if (pl->defend_rule == AI_RULE_NEVER || ((s->encounter[e].rule_done >> p) & 1u)) continue;
            int total = 0, dead = 0;
            for (uint32_t i = 0; i < c->spawn_count && i < s->rows; i++) {
                const ai_unit_t *u = &s->unit[i];
                if (u->encounter != e || u->platoon != p || !campaign_spawn_placed(c, i)) continue;
                total++;
                dead += !campaign_spawn_alive(c, i);
            }
            if (rule_fired(pl->defend_rule, dead, total)) {   /* encounters.c:3527: the platoon changes between attacking and defending */
                s->encounter[e].defending ^= (uint8_t)(1u << p);
                s->encounter[e].rule_done |= (uint8_t)(1u << p);
            }
        }
    }
}

void ai_update(ai_state_t *s, const ai_data_t *d, const campaign_t *c, gameplay_t *g, const ai_world_t *w) {
    s->tick++;
    skip_budget_left = skip_budget_per_tick;   /* F-HITCH-PROBES: the tick's corner-skip probes */
    detour_budget_left = DETOUR_BUDGET;        /* #441 AI DETOUR BUDGET: the tick's detour rings */
    steer_budget_left = steer_budget_per_tick; steer_tick = s->tick;   /* #122: the tick's danger / pick probes */
    if (probe_pump_fn && w) {   /* #122 ASYNC PICK: the jobs' mover calls of this tick, then the answers that came in */
        int pump_calls = AI_PROBE_TICK_CALLS;
        for (int q = 0; q < AI_SKIP_WAITS; q++) if (skip_wait[q].h) { pump_calls += AI_SKIP_PUMP_EXTRA; break; }   /* #441 AI SKIP ASYNC: a skip job in flight gets AI_SKIP_PUMP_EXTRA more mover calls a tick (3 in all, about 4.5 ms on the console): the answer comes before the unit has walked its next leg */
        probe_pump_fn(w->user, pump_calls);
        for (int q = 0; q < AI_PROBE_WAITS; q++) {
            if (!pick_wait[q].h) continue;
            float reach = 1.0f;
            const int r = probe_poll_fn(w->user, pick_wait[q].h - 1, &reach);
            if (r == 0) continue;
            const int slot = pick_wait[q].slot;
            pick_wait[q].h = 0;
            if (r < 0 || slot < 0 || slot >= GP_MAX_ACTORS) continue;
            const int blocked = reach < 0.999f;
            pick_memo_put(slot, pick_wait[q].position, pick_wait[q].from, blocked);
            const gameplay_actor_t *o = &g->actors[slot];
            if (blocked && o->occupied && o->id < s->rows && dist2d(o->pos, pick_wait[q].from) < PICK_MEMO_DIST) {   /* the position it holds is walled off from here: it chooses again at its next timeslice */
                ai_unit_t *ou = &s->unit[o->id];
                if (ou->position >= 0 && ou->encounter < d->encounter_count && d->encounters[ou->encounter].first_position + (uint32_t)ou->position == pick_wait[q].position) ou->reselect = 0;
            }
        }
    }
    if (probe_pump_fn && w) {   /* #441 AI SKIP ASYNC: the corner skip answers that came in */
        for (int q = 0; q < AI_SKIP_WAITS; q++) {
            if (!skip_wait[q].h) continue;
            float reach = 1.0f;
            const int r = probe_poll_fn(w->user, skip_wait[q].h - 1, &reach);
            if (r == 0) continue;
            const int slot = skip_wait[q].slot;
            skip_wait[q].h = 0;
            if (r < 0 || slot < 0 || slot >= GP_MAX_ACTORS) continue;
            nav_cache_t *nc = &nav_cache[slot];
            const gameplay_actor_t *o = &g->actors[slot];
            if (nc->key != skip_wait[q].key || nc->plan_gen != skip_wait[q].plan_gen || nc->index != skip_wait[q].index || nc->phase != 2 || !o->occupied) continue;   /* the plan or the waypoint moved on */
            if (dist2d(o->pos, skip_wait[q].from) > SKIP_ASYNC_DIST) { nc->phase = 0; skip_async_stat[3]++; continue; }   /* it walked on: ask again from here */
            if (reach >= 0.999f) { nc->index++; nc->phase = 0; skip_async_stat[1]++; }   /* the sync skip's index++; its next waypoint is asked next tick */
            else { nc->phase = 1; skip_async_stat[2]++; }                                    /* blocked: the waypoint stays (the sync break, phase 1) */
        }
    }
    if (!d->storage) return;
    if (s->inactive) {
        /* ai.c:1946-1969 ai_update with ai_active FALSE: no conversations, encounters or actors update; actors_freeze (once) zeroes every actor's control data, so nothing moves,
         * aims or fires. The port's per-actor combat lives in gameplay.c, which stops sensing, moving and firing for a braindead unit (actors.c:3444): the same freeze, mirrored here
         * on every tick (the flag is the unit's own, so the actors come back as they were when the AI is switched on again). Squad delays and timers do not run (encounters_update). */
        for (int k = 0; k < GP_MAX_ACTORS; k++) {
            gameplay_actor_t *a = &g->actors[k];
            if (!a->occupied || a->id >= c->spawn_count || a->id >= s->rows || a->state == GP_DEAD) continue;
            a->ai_flags |= GP_AI_BRAINDEAD;
            a->goal_valid = 0;
        }
        return;
    }
    for (uint32_t i = 0; i < c->spawn_count && i < s->rows; i++) {   /* squad delays end (placed or not: held units have no actor) */
        ai_unit_t *u = &s->unit[i];
        if ((u->flags & AI_U_HELD) && u->release_tick >= 0 && s->tick >= u->release_tick) u->flags &= (uint8_t)~AI_U_HELD;
    }
    uint32_t phase = (uint32_t)s->tick % ENCOUNTER_UPDATE_INTERVAL;   /* phase 6 item 5: one fifteenth of the encounters each tick */
    platoon_tick(s, d, c, phase);
    follow_tick(s, d, c, g, phase);
    magic_sight(s, g);   /* each pair on its own phase */
    /* J2c: an actor that died since the last tick is told to the living (actor_stimulus_prop_just_killed, actors.c:3520 the death scream) */
    for (int k = 0; k < GP_MAX_ACTORS; k++) {
        const gameplay_actor_t *a = &g->actors[k];
        const uint32_t bit = 1u << k;
        if (!a->occupied || a->state != GP_DEAD) { s->dead_seen &= ~bit; continue; }
        if (s->dead_seen & bit) continue;
        s->dead_seen |= bit;
        if (JACKAL_PANIC) panic_from_death(s, g, k);
    }
    /* actors.c:4249-4251 actors_update: the timeslice bookkeeping of the tick (phase 8) */
    s->service_last = s->service_now; s->service_now = 0;
    int given = 0;
    gren_n = grenade_flee ? gameplay_live_grenades(g, gren_live) : 0;   /* #122 F-GRENADE-FLEE-OFF: no scan while the flee is off */
    for (int k = 0; k < GP_MAX_ACTORS; k++) if (!(gren_ran_mask & (1u << k))) { grenade_ack[k] = 0; gren_drop(k); }   /* a unit that did not ask last tick (boarding, dormant, the monitor, seated) starts its acknowledgement over */
    gren_ran_mask = 0;
    for (int k = 0; k < GP_MAX_ACTORS; k++) {
        gameplay_actor_t *a = &g->actors[k];
        if (!a->occupied) { grenade_ack[k] = 0; flee_cache[k].live = 0; continue; }   /* a slot's grenade notice state and cached danger walk die with its actor */
        if (a->id >= c->spawn_count || a->id >= s->rows) continue;
        ai_unit_t *u = &s->unit[a->id];
        if (a->state == GP_DEAD) { a->goal_valid = 0; grenade_ack[k] = 0; flee_cache[k].live = 0; continue; }
        a->ai_flags &= GP_AI_SEATED;   /* the seat belongs to the vehicle table (level.c), not to the squad logic */
        mirror_flags(u, a);
        if (!a->dormant_desire && u->encounter < CAMPAIGN_MAX_ENCOUNTERS) s->encounter[u->encounter].pvs_until = s->tick + ENCOUNTER_REMAIN_ACTIVE_TIME;   /* in the players' PVS: the encounter is active (encounters.c:4133-4136) */
        if (unit_force_active(s, u)) a->ai_flags |= GP_AI_FORCE_ACTIVE;
        a->ai_flags |= unit_senses(s, u);   /* ai_set_blind / ai_set_deaf of the unit's encounter */
        if (a->ai_flags & GP_AI_SEATED) { a->goal_valid = 0; continue; }   /* a rider takes no orders: no command list, no firing position, no chase (units.c unit_enter_seat) */
        if (u->flags & AI_U_WAKE_SIGHT) {   /* squad_magic_sight_after_timer: a released squad knows where the player is */
            u->flags &= (uint8_t)~AI_U_WAKE_SIGHT;
            if (!g->player.dead) { gameplay_actor_wake(a); a->target = -1; a->last_seen = 6.0f; dce_memcpy(a->last_target, g->player_pos, sizeof(a->last_target)); }
        }
        if (u->flags & AI_U_BRAINDEAD) { a->goal_valid = 0; continue; }
        const int listed = u->cl.list >= 0 && (uint32_t)u->cl.list < d->list_count && !(u->cl.flags & AI_CL_FINISHED);
        if ((hold_mask >> k & 1u) && !listed) { a->goal_valid = 0; a->ai_flags |= GP_AI_HOLD; continue; }   /* F-D40-RUN-FREEZE: holds and faces its target (gameplay.c), no danger walk, no firing position */
        if (!(u->flags & AI_U_BOARD) && !a->dormant && a->kind != GP_MONITOR && danger_tick(w, g, u, a, k)) continue;   /* a moving vehicle's or a live grenade's danger zone: walk out of its way (the boarding unit walks to that vehicle); a fighting actor too (the dive path has no class test, OpenCE actions.c:4684-4764; only the walk-off fallback :4767-4783 does, the port's walk is the fallback of an actor with no dive clip) */
        if (u->flags & AI_U_BOARD) {
            /* action_vehicle (ai/action_vehicle.c action_vehicle_perform :775): the unit walks to its seat and does nothing else, a command list, a firing position and a chase
             * are other actions (actions.c actor_action_change replaces the action). The destination is the level's (vehicle.c vehicle_board_step); a unit with no walk any more
             * (it sat down, failed, or the checkpoint restored a flag the vehicle table does not know) goes back to its squad. */
            float dest[3];
            const int walk = w && w->board_dest ? w->board_dest(w->user, a->id, dest) : 0;
            if (walk == 1) {
                a->ai_flags |= GP_AI_OBEY;   /* gameplay.c does not chase a target while a unit is ordered */
                gameplay_actor_wake(a);      /* actor_moving.c:2250-2258: an order to move wakes a dormant actor */
                steer(w, a, k, dest);
                continue;
            }
            if (walk == 2) { a->goal_valid = 0; continue; }   /* the walk exists but its first step has not found the spot yet: stand */
            u->flags &= (uint8_t)~AI_U_BOARD;
        }
        /* actors.c:1381-1419 actor_get_timeslice: every updated actor's service timer grows; the one most starved for more than 15 ticks (and
         * longer than the most starved of the last tick) gets the tick's single timeslice. Only then does it choose a firing position
         * (action_fight.c:133 and the other actions' perform: `if (actor->meta.timeslice)`). Dormant actors keep competing, as in OpenCE. */
        int slice = 0;
        if (s->service[a->id] < 255) s->service[a->id]++;
        if (!given && s->service[a->id] > s->service_last && s->service[a->id] > 15) { s->service[a->id] = 0; given = slice = 1; }
        else if (s->service[a->id] > s->service_now) s->service_now = s->service[a->id];
        if (u->cl.list >= 0 && (uint32_t)u->cl.list < d->list_count && !(u->cl.flags & AI_CL_FINISHED)) {
            cl_tick(d, s, g, w, u, a, k);
            a->ai_flags |= GP_AI_OBEY;
            if (u->cl.flags & AI_CL_FACE) a->ai_flags |= GP_AI_KEEP_YAW;   /* cl_perform writes the yaw (go to and face): move_actor must not turn the unit to its target */
            if ((u->cl.flags & AI_CL_DEST) && !(u->cl.flags & AI_CL_ARRIVED)) {
                gameplay_actor_wake(a);   /* actor_moving.c:2250-2258 actor_move_to_*: an order to move wakes a dormant actor (phase 7) */
                if (a->kind == GP_MONITOR) { dce_memcpy(a->goal, u->cl.dest, sizeof(a->goal)); a->goal_valid = 1; }   /* flies (gameplay.c monitor_fly): no ground path */
                else steer(w, a, k, u->cl.dest);
            } else a->goal_valid = 0;
            continue;
        }
        if (a->dormant) continue;   /* phase 7: no firing position, no steering while dormant (actors.c:4217-4236) */
        squad_tick(s, d, g, w, a, k, slice);
    }
}

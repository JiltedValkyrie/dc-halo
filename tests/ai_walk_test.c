/* AI movement harness (WP7): the REAL src/gameplay.c + src/ai.c + src/ai_nav.c + src/collision.c over the real a10a collision BSP, nav portals
 * and ai.bin. world->move is level.c actor_move (pos[2] += COLL_RADIUS; coll_slide_height(.., COLL_HEAD); coll_ground(.4); pos[2] -= COLL_RADIUS), the OLD mover.
 * AI_MOVER=bip (the default when the BSP's .dcm exists) runs the actors on OpenCE's biped mover as level.c does (src/actor_mover.c: world->move_actor = amove_step, the
 * steering probes = amove_probe of the actor's row, the gravity settle pass); AI_MOVER=old runs the old path for the A/B numbers of docs/PERF_NOTES.md.
 * Not modelled: door panels (devices_trace), the render side (level.c). Placed scenery (objcoll) only when AI_PROPS is set (K2-C3):
 *   AI_PROPS="<objcoll.pak>|<objfeat.pak>|<scenery.txt: model_tag x y z yaw pitch roll per line>"
 * loads the BSP's props the way level.c does (objcoll_load + objcoll_load_features + objcoll_add + objcoll_build, coll_set_extra(objcoll_trace)) before the mover loads, so the
 * actors walk their legs and encounters with the props as features of collision_move_pill (AI_MOVER=bip) or as the old sphere sweep (AI_MOVER=old).
 *
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/ai_walk_test.c src/ai.c src/ai_nav.c src/campaign.c
 *       src/gameplay.c src/weapon.c src/collision.c src/actor_mover.c src/bipmove.c src/objcoll.c -lm
 *   ai_walk_test <a10a.dcc> <a10a.dcb> <a10a.dcv> <ai.bin>
 *
 * Prints "KEY value" lines (tests/test_ai_walk.py parses them; docs/PERF_NOTES.md "AI movement (WP7)" keeps the baseline table). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif
#include "ai.h"
#include "actor_mover.h"
#include "collision.h"
#include "objcoll.h"

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)

#define PI_F 3.14159265358979f
#define LEG_TIMEOUT 900            /* 30 s */
#define MAX_LEGS 90
#define BODY_R COLL_RADIUS

/* ---- the level: BSP portals + leaf->cluster table (src/level.c load_assets) ---- */
static uint8_t *dcb;
static uint32_t counts[7], offsets[7];
static ai_nav_portal_t nav_portals[AI_NAV_MAX_PORTALS];
static ai_nav_t nav;
static int16_t *leaf_clusters;
static uint32_t leaf_cluster_count;

static uint8_t *slurp(const char *path, long *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc((size_t)n);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(buf); return NULL; }
    fclose(f);
    if (size) *size = n;
    return buf;
}

static int cluster_of(void *user, const float p[3]) {
    (void)user;
    if (!leaf_clusters) return -1;
    int leaf = coll_point_leaf(p);
    return leaf >= 0 && (uint32_t)leaf < leaf_cluster_count ? leaf_clusters[leaf] : -1;
}

/* K2-C3: AI_PROPS (see the header). Returns the number of instances placed, -1 on a load failure. */
static void prop_rotation(float yaw, float pitch, float roll, float *r) {
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    r[0] = cy * cp; r[1] = cy * sp * sr - sy * cr; r[2] = cy * sp * cr + sy * sr;
    r[3] = sy * cp; r[4] = sy * sp * sr + cy * cr; r[5] = sy * sp * cr - cy * sr;
    r[6] = -sp;     r[7] = cp * sr;                r[8] = cp * cr;
}
static int load_props(const char *spec) {
    char pak[1024], feat[1024], scenery[1024];
    if (sscanf(spec, "%1023[^|]|%1023[^|]|%1023s", pak, feat, scenery) != 3) return -1;
    if (objcoll_load(pak) || objcoll_load_features(feat)) return -1;
    FILE *f = fopen(scenery, "r");
    if (!f) return -1;
    int tag, placed = 0;
    float p[6];
    while (fscanf(f, "%d %f %f %f %f %f %f", &tag, p, p + 1, p + 2, p + 3, p + 4, p + 5) == 7) {
        int e = objcoll_find_model((uint32_t)tag);
        if (e < 0) continue;
        float r[9];
        prop_rotation(p[3], p[4], p[5], r);
        objcoll_add(e, p, r, 1.0f, 0);
        placed++;
    }
    fclose(f);
    objcoll_build();
    coll_set_extra(objcoll_trace);
    return placed;
}

static int load_level(const char *dcc, const char *dcb_path, const char *dcv_path) {
    if (coll_load(dcc) != 0) return -1;
    long n;
    dcb = slurp(dcb_path, &n);
    if (!dcb || memcmp(dcb, "DCBS", 4)) return -1;
    memcpy(counts, dcb + 8, sizeof(counts));
    memcpy(offsets, dcb + 64, sizeof(offsets));
    if (!counts[5] || counts[5] > AI_NAV_MAX_PORTALS) return -1;
    for (uint32_t i = 0; i < counts[5]; i++) {
        const uint8_t *r = dcb + offsets[5] + i * 28u;   /* bsp_portal: int16 front, back; u32 first_vert, vert_count; float centroid[3]; u32 pad */
        memcpy(&nav_portals[i].front, r, 2);
        memcpy(&nav_portals[i].back, r + 2, 2);
        memcpy(nav_portals[i].centroid, r + 12, 12);
    }
    nav.portals = nav_portals; nav.portal_count = (int)counts[5]; nav.cluster_count = (int)counts[1]; nav.cluster_at = cluster_of;
    long vn;
    uint8_t *dcv = slurp(dcv_path, &vn);
    if (!dcv || memcmp(dcv, "DCPV", 4)) return -1;
    uint32_t head[3];
    memcpy(head, dcv, 12);
    size_t at = 12 + (size_t)head[1] * head[2] * 4;
    uint32_t lf[2];
    if (at + 8 > (size_t)vn) return -1;
    memcpy(lf, dcv + at, 8);
    if (memcmp(&lf[0], "DCLF", 4) || at + 8 + (size_t)lf[1] * 2 > (size_t)vn) return -1;
    leaf_clusters = malloc((size_t)lf[1] * 2);
    memcpy(leaf_clusters, dcv + at + 8, (size_t)lf[1] * 2);
    leaf_cluster_count = lf[1];
    free(dcv);
    return 0;
}

/* ---- the combat world, as level.c builds it ---- */
/* host cost of the body moves (x86-64, the host clock: NOT Dreamcast time): the step of an actor, and the stateless steering probes */
static double now_us(void) {
#ifdef _WIN32
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c);
    return 1.0e6 * (double)c.QuadPart / (double)f.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return 1.0e6 * (double)t.tv_sec + 1.0e-3 * (double)t.tv_nsec;
#endif
}
static double step_us_total, probe_us_total;
static unsigned long step_timed, probe_timed, probe_steps_max, probe_over_100;
static double probe_us_max;
static unsigned long blocked_calls, move_calls, thwarted_calls;   /* thwarted: blocked AND under half the step made (wall rubbing, not a clean slide) */
static unsigned long shots;
#ifdef BIPMOVE_STATS
/* -DBIPMOVE_STATS: the mover's own counters (bipmove.h) summed per kind of call (platform independent), plus the worst single call by host time. */
typedef struct { unsigned long n; bipmove_stats_t sum; bipmove_stats_t worst_us_cnt; double worst_us; } mv_stat_t;
static mv_stat_t mv_step, mv_probe;
static bipmove_stats_t mv_snap;
static void mv_begin(void) { mv_snap = bipmove_stats; }
static void mv_end(mv_stat_t *m, double us) {
    bipmove_stats_t d;
    unsigned long *a = (unsigned long *)&d, *b = (unsigned long *)&bipmove_stats, *c = (unsigned long *)&mv_snap, *t = (unsigned long *)&m->sum;
    for (unsigned i = 0; i < sizeof d / sizeof(unsigned long); i++) { a[i] = b[i] - c[i]; t[i] += a[i]; }
    m->n++;
    if (us > m->worst_us) { m->worst_us = us; m->worst_us_cnt = d; }
}
static void mv_print(const char *tag, const mv_stat_t *m) {
    const double n = m->n ? (double)m->n : 1.0;
    printf("mv_%s_n %lu\n", tag, m->n);
    printf("mv_%s_per_call calls %.2f nodes %.1f leaves %.1f leaf_items %.1f plane_matches %.1f surface_tests %.1f surf_decodes %.2f leaf_decodes %.2f vert_decodes %.1f spheres %.2f cyls %.2f prisms %.2f feat_tests %.1f move_iters %.2f\n", tag,
           (double)m->sum.calls / n, (double)m->sum.node_visits / n, (double)m->sum.leaves / n, (double)m->sum.leaf_items / n, (double)m->sum.plane_matches / n, (double)m->sum.surface_tests / n,
           (double)m->sum.surface_decodes / n, (double)m->sum.leaf_decodes / n, (double)m->sum.vertex_decodes / n, (double)m->sum.f_spheres / n, (double)m->sum.f_cylinders / n, (double)m->sum.f_prisms / n,
           (double)m->sum.feature_tests / n, (double)m->sum.move_iterations / n);
    const bipmove_stats_t *w = &m->worst_us_cnt;
    printf("mv_%s_worst_us %.1f calls %lu nodes %lu leaf_items %lu surface_tests %lu surf_decodes %lu leaf_decodes %lu vert_decodes %lu feat_tests %lu move_iters %lu\n", tag, m->worst_us, w->calls, w->node_visits, w->leaf_items,
           w->surface_tests, w->surface_decodes, w->leaf_decodes, w->vertex_decodes, w->feature_tests, w->move_iterations);
}
#endif
static int verbose;
static float w_trace(void *user, const float a[3], const float b[3], float radius) {
    (void)user;
    coll_trace_t t;
    coll_trace(a, b, radius, &t);
    return t.fraction;
}
static int in_probe;   /* set while a steering probe runs (it is timed on its own) */
static int w_move(void *user, float pos[3], const float delta[3]) {
    (void)user;
    float before[2] = { pos[0], pos[1] };
    double t0 = now_us();
    pos[2] += BODY_R;
    int blocked = coll_slide_height(pos, delta, COLL_HEAD);
    coll_ground(pos, 0.4f);
    pos[2] -= BODY_R;
    if (!in_probe) { step_us_total += now_us() - t0; step_timed++; }
    move_calls++;
    blocked_calls += (unsigned long)blocked;
    float made = sqrtf((pos[0] - before[0]) * (pos[0] - before[0]) + (pos[1] - before[1]) * (pos[1] - before[1]));
    float want = sqrtf(delta[0] * delta[0] + delta[1] * delta[1]);
    thwarted_calls += made < 0.5f * want;   /* by progress alone, as gameplay.c a->blocked */
    return blocked;
}
/* Shot-time facing (the "enemies face away from the player to shoot" report): per shot, the angle between the shooter's body yaw and the
 * direction from the shooter to game.player_pos, bucketed over 45 / 90 / 135 degrees. Categories: held (GP_AI_HOLD), moving (a->moving > 0),
 * other (standing, no hold flag). The phase says which scenario fired it. */
enum { PH_FIGHT, PH_FIGHTGRUNT, PH_FIGHTHOLD, PH_ENC, PH_COUNT };
enum { CAT_HELD, CAT_MOVING, CAT_OTHER, CAT_COUNT };
typedef struct { long n, gt45, gt90, gt135; long dir[4]; } shot_face_t;
static shot_face_t shot_face[PH_COUNT][CAT_COUNT];
static int shot_phase;
static const gameplay_t *shot_game;
static float wrap(float a);
static float deg(float rad);
static void w_event(void *user, unsigned kind, uint32_t id, const float pos[3], const float to[3]) {
    (void)user; (void)pos; (void)to;
    if (kind != GP_EVENT_ACTOR_SHOT) return;
    shots++;
    if (!shot_game) return;
    for (int i = 0; i < GP_MAX_ACTORS; i++) {
        const gameplay_actor_t *a = &shot_game->actors[i];
        if (!a->occupied || a->id != id) continue;
        float off = fabsf(deg(wrap(atan2f(shot_game->player_pos[1] - a->pos[1], shot_game->player_pos[0] - a->pos[0]) - a->yaw)));
        shot_face_t *s = &shot_face[shot_phase][(a->ai_flags & GP_AI_HOLD) ? CAT_HELD : a->moving > 0 ? CAT_MOVING : CAT_OTHER];
        if (s == &shot_face[shot_phase][CAT_MOVING]) s->dir[a->move_dir & 3]++;
        if (getenv("DBG_SHOT") && s == &shot_face[shot_phase][CAT_MOVING] && off > 90.0f)
            fprintf(stderr, "DBGSHOT ph %d kind %d dir %d off %.0f yaw %.0f vel %.0f aimtgt %.0f seen %.2f blocked %d\n", shot_phase, a->kind, a->move_dir, off, deg(a->yaw),
                    deg(atan2f(a->vel[1], a->vel[0])), deg(atan2f(a->last_target[1] - a->pos[1], a->last_target[0] - a->pos[0])), a->last_seen, a->blocked);
        s->n++; s->gt45 += off > 45.0f; s->gt90 += off > 90.0f; s->gt135 += off > 135.0f;
        break;
    }
}
/* level.c actor_move_slot: the actor in `slot` on the OpenCE mover (the door and scenery post clips are not modelled here), else the old move */
static int w_move_slot(void *user, int slot, float pos[3], const float delta[3]) {
    if (!amove_on() || slot < 0 || slot >= GP_MAX_ACTORS) return w_move(user, pos, delta);
    const gameplay_actor_t *a = &shot_game->actors[slot];
    amove_body_t who = { a->id, a->variant_tag, a->kind, 0, a->yaw };
    float before[2] = { pos[0], pos[1] };
#ifdef BIPMOVE_STATS
    mv_begin();
#endif
    double t0 = now_us();
    int blocked = amove_step((unsigned)slot, &who, shot_game->tick, pos, delta);
    step_us_total += now_us() - t0; step_timed++;
#ifdef BIPMOVE_STATS
    mv_end(&mv_step, now_us() - t0);
#endif
    move_calls++;
    blocked_calls += (unsigned long)blocked;
    float made = sqrtf((pos[0] - before[0]) * (pos[0] - before[0]) + (pos[1] - before[1]) * (pos[1] - before[1]));
    float want = sqrtf(delta[0] * delta[0] + delta[1] * delta[1]);
    thwarted_calls += made < 0.5f * want;
    return blocked;
}
static const gameplay_world_t combat = { .trace = w_trace, .move = w_move, .event = w_event };
static int settle_slot_of(void *user, unsigned body, amove_slot_t *out) {
    (void)user;
    if (body >= GP_MAX_ACTORS) return 0;
    gameplay_actor_t *a = &((gameplay_t *)shot_game)->actors[body];
    if (!a->occupied || a->state == GP_DEAD || a->dormant) return 0;
    out->pos = a->pos; out->who = (amove_body_t){ a->id, a->variant_tag, a->kind, 0, a->yaw };
    return 1;
}

/* level.c actor_fall_kills: a body past the tag's maximum falling velocity is killed (bipeds.c:838-851), after the update. */
static unsigned long fell_kills;
static void fall_kills(gameplay_t *g) {
    for (int i = 0; i < GP_MAX_ACTORS; i++)
        if (amove_fell((unsigned)i) && g->actors[i].occupied && g->actors[i].state != GP_DEAD) { fell_kills++; gameplay_damage_actor(g, i, 10000, &combat); }
}

/* The ai_world_t trace: a point ray (level.c ai_trace). */
static float ai_trace_cb(void *user, const float a[3], const float b[3]) { return w_trace(user, a, b, 0.0f); }
#ifdef AI_PATH_LIFT
/* level.c ai_body_trace: the real body move from a to b (both spheres, the step up, the slide); the fraction of the way it got */
static float ai_body_cb(void *user, const float a[3], const float b[3]) {
    float pos[3] = { a[0], a[1], a[2] - AI_PATH_LIFT }, delta[3] = { b[0] - a[0], b[1] - a[1], 0.0f };
    float length = sqrtf(delta[0] * delta[0] + delta[1] * delta[1]);
    if (length < 1.0e-4f) return 1.0f;
    unsigned long keep_b = blocked_calls, keep_m = move_calls, keep_t = thwarted_calls;
    double t0 = now_us();
    in_probe = 1;
    w_move(user, pos, delta);
    in_probe = 0;
    probe_us_total += now_us() - t0; probe_timed++;
    blocked_calls = keep_b; move_calls = keep_m; thwarted_calls = keep_t;   /* a probe is not a step of the unit */
    float made = sqrtf((pos[0] - a[0]) * (pos[0] - a[0]) + (pos[1] - a[1]) * (pos[1] - a[1]));
    return made >= 0.999f * length ? 1.0f : made / length;
}
/* level.c ai_body_trace_actor: with the OpenCE mover the stateless probe of THIS actor's biped row */
static float ai_body_actor_cb(void *user, const gameplay_actor_t *actor, const float a[3], const float b[3]) {
    if (!amove_on()) return ai_body_cb(user, a, b);
    float pos[3] = { a[0], a[1], a[2] - AI_PATH_LIFT }, delta[3] = { b[0] - a[0], b[1] - a[1], 0.0f };
    float length = sqrtf(delta[0] * delta[0] + delta[1] * delta[1]);
    if (length < 1.0e-4f) return 1.0f;
    amove_body_t who = { actor->id, actor->variant_tag, actor->kind, 0, actor->yaw };
    amove_frame_t fr;
    amove_frame_read_reset(&fr);
#ifdef BIPMOVE_STATS
    mv_begin();
#endif
    double t0 = now_us();
    float reach = 1.0f;
    amove_probe_reach(&who, pos, delta, &reach);   /* the share of the walk along the slope; a drop counts as blocked */
    double us = now_us() - t0;
#ifdef BIPMOVE_STATS
    mv_end(&mv_probe, us);
#endif
    probe_us_total += us; probe_timed++;
    amove_frame_read_reset(&fr);
    if (fr.probe_steps > probe_steps_max) probe_steps_max = fr.probe_steps;
    if (fr.probe_steps > 100) probe_over_100++;
    if (us > probe_us_max) probe_us_max = us;
    return reach >= 0.999f ? 1.0f : reach;
}
/* #122 ASYNC: level.c's job queue (aiq_*) without the door clip: AMOVE_PROBE_JOBS jobs, oldest first. AI_ASYNC=0: the immediate probes. */
static struct { int live, done, job, caller; unsigned gen, seq; float reach; double us; float pos0[3], delta0[3]; amove_body_t who0; } tq[AMOVE_PROBE_JOBS];
static unsigned long async_checked, async_mismatch;   /* #441: the jobs' answers walked again as the immediate probe: the same bits */
static unsigned tq_gen, tq_seq;
static unsigned long async_answers;
static double async_us_max;
static int t_start(void *user, const gameplay_actor_t *actor, const float a[3], const float b[3], int caller) {
    (void)user;
    if (!actor || !amove_on()) return -1;
    float pos[3] = { a[0], a[1], a[2] - AI_PATH_LIFT }, delta[3] = { b[0] - a[0], b[1] - a[1], 0.0f };
    if (sqrtf(delta[0] * delta[0] + delta[1] * delta[1]) < 1.0e-4f) return -1;
    int q = -1;
    for (int k = 0; k < AMOVE_PROBE_JOBS && q < 0; k++) if (!tq[k].live) q = k;
    if (q < 0) return -2;
    amove_body_t who = { actor->id, actor->variant_tag, actor->kind, 0, actor->yaw };
    const int job = amove_probe_job_start(&who, pos, delta);
    if (job < 0) return -2;
    tq_gen = (tq_gen + 1u) & 0xfffu;
    tq[q].live = 1; tq[q].done = 0; tq[q].job = job; tq[q].gen = tq_gen; tq[q].seq = tq_seq++; tq[q].us = 0.0;
    tq[q].caller = caller; memcpy(tq[q].pos0, pos, sizeof pos); memcpy(tq[q].delta0, delta, sizeof delta); tq[q].who0 = who;
    return q | (int)tq_gen << 2;
}
static int t_entry(int h) { const int q = h & 3; return h >= 0 && tq[q].live && tq[q].gen == (unsigned)(h >> 2) ? q : -1; }
static int t_poll(void *user, int h, float *reach) {
    (void)user;
    const int q = t_entry(h);
    if (q < 0) return -1;
    if (!tq[q].done) return 0;
    *reach = tq[q].reach; tq[q].live = 0;
    return 1;
}
static void t_cancel(void *user, int h) { (void)user; const int q = t_entry(h); if (q < 0) return; if (!tq[q].done) amove_probe_job_drop(tq[q].job); tq[q].live = 0; }
static void t_pump(void *user, int calls) {
    (void)user;
    while (calls > 0) {
        int q = -1;
        for (int pass = 0; pass < 2 && q < 0; pass++)   /* level.c aiq_pump: the pick's jobs first, the corner skip's (AI_PROBE_SKIP) after them, each oldest first */
            for (int k = 0; k < AMOVE_PROBE_JOBS; k++) if (tq[k].live && !tq[k].done && (tq[k].caller == AI_PROBE_SKIP) == (pass == 1) && (q < 0 || tq[k].seq - tq[q].seq > 0x80000000u)) q = k;
        if (q < 0) break;
        double t0 = now_us();
        const int used = amove_probe_job_run(tq[q].job, calls);
        float pos[3], r = 1.0f;
        if (amove_probe_job_done(tq[q].job)) {
            amove_probe_job_take(tq[q].job, pos, &r); tq[q].reach = r >= 0.999f ? 1.0f : r; tq[q].done = 1; async_answers++;
            {   /* untimed: the answer against the immediate probe of the same question, bit for bit */
                float sp[3] = { tq[q].pos0[0], tq[q].pos0[1], tq[q].pos0[2] }, sr = 1.0f;
                amove_probe_reach(&tq[q].who0, sp, tq[q].delta0, &sr);
                const float sync_reach = sr >= 0.999f ? 1.0f : sr;
                async_checked++;
                if (memcmp(&sync_reach, &tq[q].reach, sizeof sync_reach)) async_mismatch++;
            }
        }
        const double us = now_us() - t0;
        tq[q].us += us; probe_us_total += us;
        if (us > async_us_max) async_us_max = us;
        if (tq[q].done) probe_timed++;
        if (used <= 0 && !tq[q].done) { amove_probe_job_drop(tq[q].job); tq[q].reach = 0.0f; tq[q].done = 1; }
        calls -= used > 0 ? used : 1;
    }
}
static const ai_world_t ai_world_default = { NULL, &nav, ai_trace_cb, &combat, ai_body_cb, NULL };
#else
static const ai_world_t ai_world_default = { NULL, &nav, ai_trace_cb, &combat, NULL, NULL };
#endif

static float dist2d(const float a[3], const float b[3]) { float dx = a[0] - b[0], dy = a[1] - b[1]; return sqrtf(dx * dx + dy * dy); }
static float wrap(float a) { while (a > PI_F) a -= 2 * PI_F; while (a < -PI_F) a += 2 * PI_F; return a; }
static float deg(float rad) { return rad * (180.0f / PI_F); }

/* A feet position on the floor under a firing position, or 0 when it is in solid / outside every cluster. */
static int floor_pos(const float in[3], float out[3]) {
    float body[3] = { in[0], in[1], in[2] + BODY_R + 0.05f };
    if (coll_point_leaf(body) < 0 || !coll_ground(body, 2.0f)) return 0;
    if (coll_point_leaf(body) < 0 || cluster_of(NULL, body) < 0) return 0;
    out[0] = body[0]; out[1] = body[1]; out[2] = body[2] - BODY_R;
    return 1;
}

/* ---- the scenario state ---- */
static campaign_t campaign;
static campaign_spawn_t spawns[8];
static gameplay_t game;
static ai_state_t state;
static ai_squad_t one_squad[1];
static ai_encounter_t one_enc[1];
static ai_platoon_t one_platoon[1];
static ai_position_t one_pos[1];

typedef struct {
    int legs, arrived;
    long ticks;                 /* ticks run (arrived legs: ticks to arrive) */
    long arrive_ticks;
    long moved_ticks;           /* ticks the position changed */
    long still_ticks;           /* ticks with a goal where the position did not change */
    long longest_still;
    long hop_runs;              /* number of still runs of 2+ ticks between moves (the 7.5 Hz hops) */
    long blocked;               /* world->move calls that came back blocked */
    long thwarted;              /* of those: under half the step made (the body is rubbing a wall) */
    long move_calls;
    long coll_points, coll_boxes, coll_faces;   /* collision cost proxies (coll_stats_t): the host-side stand-in for CPU time */
    long ai_ticks;
    long yaw_ticks_gt30, yaw_ticks_gt90;
    double yaw_total_deg;
    float yaw_max_deg;
    long face_off_ticks;        /* moved with the body facing > 60 deg away from the motion */
    long slide_idle_old;        /* moved while state != GP_MOVE: legs show idle under the pre-WP7 clip rule */
    long slide_idle_new;        /* moved while moving == 0: legs show idle under the movement rule */
    long slide_by_update;       /* of those: gameplay_update moved it (a body moved without its throttle: a slide bug) */
    long slide_by_settle;       /* of those: the settle pass moved it (an airborne body coasting off an edge, biped_update_physics every tick) */
    long end_airborne;          /* legs that end with the body still in the air (the arrival tick fell inside a coast) */
    long end_unlanded;          /* of those: still in the air 2 s later (no throttle, the settle pass only). #46: the a10a ones sit on a 45 degree corner facet (normal k 0.577, under
                                 * minimum_normal_k: unsupported) beside a wall that clips the fall, OpenCE's biped physics (bipmove.c); they slide off in 32-34 ticks */
    long state_flips;           /* GP_MOVE <-> GP_ATTACK changes while travelling */
    long windows, crawl_windows;   /* 8 tick windows of travel, and those that covered under 40% of the distance the actor's speed allows */
    long travel_ticks;          /* ticks with a goal set and the leg not yet done */
    long travel_state_not_move; /* of those: state != GP_MOVE (the pre-WP7 clip rule shows idle legs) */
    long travel_not_moving;     /* of those: moving == 0 (the movement rule shows idle legs) */
    long ok_travel_ticks, ok_not_moving, ok_state_not_move;   /* the same, over the legs that arrived only (a leg to a position behind a wall is not walking) */
    long shots;
    double path_len;            /* distance walked */
    double straight;            /* straight line A -> B (arrived legs) */
} metrics_t;

static void show(const char *tag, const metrics_t *m) {
    double n = m->legs ? (double)m->legs : 1.0;
    printf("%s_legs %d\n%s_arrived %d\n%s_arrive_ticks_mean %.1f\n", tag, m->legs, tag, m->arrived, tag, m->arrived ? (double)m->arrive_ticks / m->arrived : 0.0);
    printf("%s_moved_ratio %.3f\n", tag, m->moved_ticks + m->still_ticks ? (double)m->moved_ticks / (double)(m->moved_ticks + m->still_ticks) : 0.0);
    printf("%s_longest_still %ld\n%s_blocked %ld\n%s_blocked_per_100_moved %.1f\n", tag, m->longest_still, tag, m->blocked, tag,
           m->moved_ticks ? 100.0 * (double)m->blocked / (double)m->moved_ticks : 0.0);
    printf("%s_thwarted %ld\n%s_thwarted_per_100_moves %.1f\n", tag, m->thwarted, tag, m->move_calls ? 100.0 * (double)m->thwarted / (double)m->move_calls : 0.0);
    /* F-AI-SPEED: per distance walked; a move a tick at 2.2x the step halves the moves of the same route, so the per-move rate rose while every wall contact count fell */
    printf("%s_thwarted_per_100_wu %.1f\n", tag, m->path_len > 0 ? 100.0 * (double)m->thwarted / m->path_len : 0.0);
    printf("%s_yaw_deg_per_leg %.0f\n%s_yaw_max_deg %.1f\n%s_yaw_ticks_gt30 %ld\n%s_yaw_ticks_gt90 %ld\n", tag, m->yaw_total_deg / n, tag, m->yaw_max_deg, tag,
           m->yaw_ticks_gt30, tag, m->yaw_ticks_gt90);
    printf("%s_face_off_ticks %ld\n%s_slide_idle_old %ld\n%s_slide_idle_new %ld\n%s_state_flips %ld\n%s_shots %ld\n", tag, m->face_off_ticks, tag,
           m->slide_idle_old, tag, m->slide_idle_new, tag, m->state_flips, tag, m->shots);
    printf("%s_travel_ticks %ld\n%s_travel_state_not_move %ld\n%s_travel_not_moving %ld\n", tag, m->travel_ticks, tag, m->travel_state_not_move, tag,
           m->travel_not_moving);
    printf("%s_move_calls %ld\n%s_coll_points_per_tick %.1f\n%s_coll_boxes_per_tick %.1f\n", tag, m->move_calls, tag,
           m->ai_ticks ? (double)m->coll_points / (double)m->ai_ticks : 0.0, tag, m->ai_ticks ? (double)m->coll_boxes / (double)m->ai_ticks : 0.0);
    printf("%s_slide_by_update %ld\n%s_slide_by_settle %ld\n%s_end_airborne %ld\n", tag, m->slide_by_update, tag, m->slide_by_settle, tag, m->end_airborne);
    printf("%s_end_unlanded %ld\n", tag, m->end_unlanded);
    printf("%s_ok_travel_ticks %ld\n%s_ok_not_moving %ld\n%s_ok_state_not_move %ld\n", tag, m->ok_travel_ticks, tag, m->ok_not_moving, tag, m->ok_state_not_move);
    printf("%s_windows %ld\n%s_crawl_windows %ld\n", tag, m->windows, tag, m->crawl_windows);
    printf("%s_path_over_straight %.2f\n", tag, m->straight > 0 ? m->path_len / m->straight : 0.0);
}

/* A synthetic encounter of one squad with the single position B (every mask), or the real tables of an encounter. */
static ai_data_t synthetic(const float b[3]) {
    memset(one_squad, 0, sizeof(one_squad));
    one_squad[0].platoon = 0; one_squad[0].maneuver_to = -1; one_squad[0].initial = AI_STATE_GUARDING;
    for (int k = 0; k < 7; k++) one_squad[0].mask[k] = 1u;
    one_enc[0] = (ai_encounter_t){ 0, 1, 0, 1, 0, 1, 0, 0 };
    one_platoon[0] = (ai_platoon_t){ 0, AI_RULE_NEVER, 0, 0 };
    one_pos[0] = (ai_position_t){ { b[0], b[1], b[2] }, 0, 0, 0 };
    ai_data_t d;
    memset(&d, 0, sizeof(d));
    d.storage = (void *)1;
    d.encounter_count = 1; d.squad_count = 1; d.platoon_count = 1; d.position_count = 1;
    d.encounters = one_enc; d.squads = one_squad; d.platoons = one_platoon; d.positions = one_pos;
    return d;
}

static void new_campaign(unsigned spawn_count, const uint16_t *enc, const uint8_t *squad, const uint8_t *platoon) {
    memset(&campaign, 0, sizeof(campaign));
    memset(spawns, 0, sizeof(spawns));
    for (unsigned i = 0; i < spawn_count; i++) {
        spawns[i].id = i; spawns[i].encounter = enc[i]; spawns[i].squad = squad[i]; spawns[i].platoon = platoon[i]; spawns[i].bsp = 0;
        campaign.state.spawn_active[0] |= 1u << i;
    }
    campaign.spawns = spawns; campaign.spawn_count = spawn_count;
}

static const float far_player[3] = { 10000.0f, 10000.0f, 0.0f };
#define STEP_BINS 400   /* 0.0005 wu bins up to 0.2 wu */
static long step_hist[GP_FLOODCOMBAT][STEP_BINS];   /* F-AI-SPEED: update steps of a unit under throttle, per kind; the most common one is a free step = the clip's wu/s over 30 */
static float coast_drop_max;                         /* the deepest a settle-pass coast went under the last ground */
static float step_mode(unsigned kind) {
    int best = 1;
    for (int i = 1; i < STEP_BINS; i++) if (step_hist[kind][i] > step_hist[kind][best]) best = i;
    return (best + 0.5f) * 0.0005f;
}
static int slide_case_shown;             /* the first settle-pass coast is printed once (SLIDE_CASE) */

/* One actor from A to the single firing position B. player: NULL = nobody sees it (a patrol), else the player's feet (engaged, shooting). */
static void run_leg(const float A[3], const float B[3], const float *player, unsigned kind, metrics_t *m, int phase, int hold_after) {
    shot_phase = phase;
    int hold_left = -1;   /* after arriving: keep running (and shooting) for hold_after ticks, the unit holds its firing position */
    static const uint16_t enc0[1] = { 0 };
    static const uint8_t zero[1] = { 0 };
    ai_data_t d = synthetic(B);
    new_campaign(1, enc0, zero, zero);
    amove_reset_all();
    gameplay_init(&game, 1, 12345);
    game.player.god_mode = 1;
    float feet[3] = { far_player[0], far_player[1], far_player[2] };
    if (player) memcpy(feet, player, sizeof(feet));
    memcpy(game.player_pos, feet, sizeof(feet));
    int slot = gameplay_spawn(&game, 0, 0, 100, kind, GP_COVENANT, A, 0.0f);
    CHECK(slot == 0);
    gameplay_actor_t *a = &game.actors[0];
    a->yaw = atan2f(B[1] - A[1], B[0] - A[0]);
    ai_reset(&state, &campaign, &d);
    ai_apply_actor(&state, 0, a);
    unsigned long b0 = blocked_calls, c0 = move_calls, s0 = shots, th0 = thwarted_calls;
    coll_stats_t cs;
    coll_stats_read_reset(&cs);
    float prev[3] = { a->pos[0], a->pos[1], a->pos[2] }, prev_yaw = a->yaw;
    long leg_travel = 0, leg_not_moving = 0, leg_state_not_move = 0;
    float win_start[3] = { a->pos[0], a->pos[1], a->pos[2] };
    float speed = gameplay_walk_speed(kind);   /* F-AI-SPEED: the clip's wu/s (was the old relative 0.55 / 0.75 / 1.0 of a 1.0 wu/s walk) */
    float ground_z = a->pos[2];   /* the height of the last tick under throttle: the drop of a coast is measured from it */
    int prev_state = a->state, still_run = 0, arrived = 0;
    long t;
    m->legs++;
    m->straight += dist2d(A, B);
    for (t = 0; t < LEG_TIMEOUT; t++) {
        if (player && t % 30 == 0) {   /* ai_magically_see_players: ai_script.c / ai.c magic_sight */
            a->target = -1; a->last_seen = 6.0f; memcpy(a->last_target, game.player_pos, sizeof(a->last_target));
        }
        ai_update(&state, &d, &campaign, &game, &ai_world_default);
        gameplay_update(&game, GP_STEP, feet, &combat);
        const float pre_settle[3] = { a->pos[0], a->pos[1], a->pos[2] };
        amove_settle(game.tick, settle_slot_of, NULL);   /* level.c actor_settle */
        fall_kills(&game);
        float moved = dist2d(a->pos, prev), by_update = dist2d(pre_settle, prev);
        if (a->moving && by_update > 1e-5f && kind < GP_FLOODCOMBAT) step_hist[kind][by_update < 0.2f ? (int)(by_update / 0.0005f) : STEP_BINS - 1]++;
        int travelling = a->goal_valid || a->moving;
        if (moved > 1e-5f) {
            m->moved_ticks++;
            m->path_len += moved;
            m->slide_idle_old += a->state != GP_MOVE;
            m->slide_idle_new += a->moving == 0;
            if (!a->moving) {
                if (by_update > 1e-5f) m->slide_by_update++;
                else {
                    m->slide_by_settle++;
                    if (ground_z - a->pos[2] > coast_drop_max) coast_drop_max = ground_z - a->pos[2];
                    if (!slide_case_shown++)
                        printf("SLIDE_CASE phase %d A(%.2f %.2f %.2f) t %ld pos(%.3f %.3f %.3f) airborne %d drop %.3f moved %.4f\n", phase, A[0], A[1], A[2], t, a->pos[0], a->pos[1],
                               a->pos[2], amove_airborne(0), ground_z - a->pos[2], moved);
                }
            }
            float heading = atan2f(a->pos[1] - prev[1], a->pos[0] - prev[0]);
            if (fabsf(deg(wrap(a->yaw - heading))) > 60.0f) m->face_off_ticks++;
            if (still_run >= 2) m->hop_runs++;
            if (still_run > m->longest_still) m->longest_still = still_run;
            still_run = 0;
        } else if (a->goal_valid) { m->still_ticks++; still_run++; }
        float dyaw = fabsf(deg(wrap(a->yaw - prev_yaw)));
        m->yaw_total_deg += dyaw;
        if (dyaw > m->yaw_max_deg) m->yaw_max_deg = dyaw;
        m->yaw_ticks_gt30 += dyaw > 30.0f;
        m->yaw_ticks_gt90 += dyaw > 90.0f;
        if (a->goal_valid && dist2d(a->pos, B) > 0.3f) {
            m->travel_ticks++;
            m->travel_state_not_move += a->state != GP_MOVE;
            m->travel_not_moving += a->moving == 0;
            leg_travel++; leg_not_moving += a->moving == 0; leg_state_not_move += a->state != GP_MOVE;
        }
        if (travelling && ((prev_state == GP_MOVE && a->state == GP_ATTACK) || (prev_state == GP_ATTACK && a->state == GP_MOVE))) m->state_flips++;
        if ((verbose > 2 ? t < 100 : verbose > 1 && t % 30 == 0) && a->goal_valid) printf("  t%ld pos(%.3f %.3f %.3f) goal(%.2f %.2f) yaw %.0f st %d mv %d\n", t, a->pos[0], a->pos[1], a->pos[2], a->goal[0], a->goal[1], deg(a->yaw), a->state, a->moving);
        if (t % 8 == 7) {
            if (a->goal_valid && dist2d(a->pos, B) > 0.6f) {
                m->windows++;
                m->crawl_windows += dist2d(a->pos, win_start) < 0.4f * speed * 8 * GP_STEP;
            }
            memcpy(win_start, a->pos, sizeof(win_start));
        }
        prev_state = a->state;
        if (a->moving && !(amove_on() && amove_airborne(0))) ground_z = a->pos[2];
        memcpy(prev, a->pos, sizeof(prev)); prev_yaw = a->yaw;
        if (hold_left >= 0) { if (--hold_left < 0) { t++; break; } continue; }
        if (dist2d(a->pos, B) <= 0.3f) {
            arrived = 1;
            if (hold_after > 0) { hold_left = hold_after; continue; }
            t++; break;
        }
    }
    if (still_run > m->longest_still) m->longest_still = still_run;
    if (amove_on() && amove_falling(0)) {
        m->end_airborne++;
        for (int k = 0; k < 60 && amove_falling(0); k++) { game.tick++; amove_settle(game.tick, settle_slot_of, NULL); }
        m->end_unlanded += amove_falling(0);
    }
    m->ticks += t;
    if (arrived) { m->arrived++; m->arrive_ticks += t; m->ok_travel_ticks += leg_travel; m->ok_not_moving += leg_not_moving; m->ok_state_not_move += leg_state_not_move; }
    m->blocked += (long)(blocked_calls - b0);
    m->thwarted += (long)(thwarted_calls - th0);
    m->move_calls += (long)(move_calls - c0);
    coll_stats_read_reset(&cs);
    m->coll_points += (long)cs.point_traces; m->coll_boxes += (long)cs.sheet_boxtests; m->coll_faces += (long)cs.sheet_facetests;
    m->ai_ticks += t;
    m->shots += (long)(shots - s0);
    if (verbose)
        printf("LEG %s A(%.2f %.2f %.2f) B(%.2f %.2f %.2f) kind %u %s ticks %ld blocked %lu left %.2f E(%.2f %.2f %.2f)\n", player ? "fight" : "walk", A[0], A[1], A[2], B[0], B[1],
               B[2], kind, arrived ? "ok" : "NOARRIVE", t, blocked_calls - b0, dist2d(a->pos, B), a->pos[0], a->pos[1], a->pos[2]);
}

/* Sums two metric sets (the longest / the largest take the maximum). */
static void add(metrics_t *dst, const metrics_t *src) {
    dst->legs += src->legs; dst->arrived += src->arrived; dst->ticks += src->ticks; dst->arrive_ticks += src->arrive_ticks;
    dst->moved_ticks += src->moved_ticks; dst->still_ticks += src->still_ticks; dst->hop_runs += src->hop_runs; dst->blocked += src->blocked; dst->thwarted += src->thwarted;
    dst->move_calls += src->move_calls; dst->coll_points += src->coll_points; dst->coll_boxes += src->coll_boxes; dst->coll_faces += src->coll_faces;
    dst->ai_ticks += src->ai_ticks; dst->windows += src->windows; dst->crawl_windows += src->crawl_windows; dst->travel_ticks += src->travel_ticks;
    dst->travel_state_not_move += src->travel_state_not_move; dst->ok_travel_ticks += src->ok_travel_ticks; dst->ok_not_moving += src->ok_not_moving; dst->ok_state_not_move += src->ok_state_not_move; dst->travel_not_moving += src->travel_not_moving;
    dst->yaw_ticks_gt30 += src->yaw_ticks_gt30; dst->yaw_ticks_gt90 += src->yaw_ticks_gt90; dst->yaw_total_deg += src->yaw_total_deg;
    dst->face_off_ticks += src->face_off_ticks; dst->slide_idle_old += src->slide_idle_old; dst->slide_idle_new += src->slide_idle_new;
    dst->slide_by_update += src->slide_by_update; dst->slide_by_settle += src->slide_by_settle; dst->end_airborne += src->end_airborne; dst->end_unlanded += src->end_unlanded;
    dst->state_flips += src->state_flips; dst->shots += src->shots; dst->path_len += src->path_len; dst->straight += src->straight;
    if (src->longest_still > dst->longest_still) dst->longest_still = src->longest_still;
    if (src->yaw_max_deg > dst->yaw_max_deg) dst->yaw_max_deg = src->yaw_max_deg;
}

/* ---- legs from the real ai.bin: firing positions of one encounter that are in a10a and joined by portals ---- */
typedef struct { float a[3], b[3], player[3]; int has_player, portals; } leg_t;
static leg_t legs[MAX_LEGS];
static unsigned leg_count;

static int los(const float a[3], const float b[3]) {
    float from[3] = { a[0], a[1], a[2] + 0.5f }, to[3] = { b[0], b[1], b[2] + 0.5f };
    return w_trace(NULL, from, to, 0.0f) >= 0.999f;
}

static void collect_legs(const ai_data_t *d, unsigned *valid_positions, unsigned *valid_encounters) {
    static float pts[64][3];
    for (uint32_t e = 0; e < d->encounter_count; e++) {
        const ai_encounter_t *enc = &d->encounters[e];
        unsigned n = 0;
        for (uint32_t i = 0; i < enc->position_count && n < 64; i++) {
            if (floor_pos(d->positions[enc->first_position + i].pos, pts[n])) n++;
        }
        *valid_positions += n;
        *valid_encounters += n >= 2;
        for (unsigned i = 0; i < n && leg_count < MAX_LEGS; i++) {
            unsigned j = (i + 1 + (e % 3)) % n;   /* a different partner per encounter */
            if (j == i) continue;
            float path[8][3];
            int portals = ai_nav_path(&nav, pts[i], pts[j], path, 8);
            if (portals < 0) continue;
            float dd = dist2d(pts[i], pts[j]);
            if (dd < 1.5f || dd > 40.0f) continue;
            leg_t *l = &legs[leg_count];
            memcpy(l->a, pts[i], 12); memcpy(l->b, pts[j], 12);
            l->has_player = 0; l->portals = portals;
            /* a witness for the shooting variant: another firing position of the encounter in sight of both ends within 14 wu */
            for (unsigned k = 0; k < n && !l->has_player; k++) {
                if (k == i || k == j) continue;
                if (dist2d(pts[k], pts[i]) < 4 || dist2d(pts[k], pts[i]) > 13 || dist2d(pts[k], pts[j]) > 13) continue;
                if (los(pts[k], pts[i]) && los(pts[k], pts[j])) { memcpy(l->player, pts[k], 12); l->has_player = 1; }
            }
            leg_count++;
        }
    }
}

/* ---- the real encounters: squads, masks and firing groups, engaged by a player standing on a position of another encounter ---- */
typedef struct { long switches, reversals, stuck_ticks, thwarted, blocked, moved_ticks, ticks, shots, actors, hold_ticks, runs; double path; } enc_metrics_t;

static void run_encounter(const ai_data_t *d, uint32_t e, unsigned variant, enc_metrics_t *m) {
    const ai_encounter_t *enc = &d->encounters[e];
    float pts[64][3];
    unsigned n = 0;
    for (uint32_t i = 0; i < enc->position_count && n < 64; i++) if (floor_pos(d->positions[enc->first_position + i].pos, pts[n])) n++;
    if (n < 3 || enc->squad_count == 0) return;
    /* a player position: a valid position of another encounter in sight of position 0 within 5..14 wu, else skip */
    float spots[6][3], player[3];
    unsigned spot_count = 0;
    for (uint32_t o = 0; o < d->encounter_count && spot_count < 6; o++) {
        if (o == e) continue;
        for (uint32_t i = 0; i < d->encounters[o].position_count && spot_count < 6; i++) {
            float q[3];
            if (!floor_pos(d->positions[d->encounters[o].first_position + i].pos, q)) continue;
            float dd = dist2d(q, pts[0]);
            if (dd >= 5.0f && dd <= 16.0f && los(q, pts[0])) memcpy(spots[spot_count++], q, 12);
        }
    }
    if (!spot_count) return;
    shot_phase = PH_ENC;
    memcpy(player, spots[0], 12);   /* the player walks from spot to spot every 5 s: the line of sight to the firing positions changes */
    uint16_t encs[3]; uint8_t sq[3], pl[3];
    unsigned count = enc->squad_count < 3 ? enc->squad_count : 3;
    for (unsigned k = 0; k < count; k++) {
        encs[k] = (uint16_t)e; sq[k] = (uint8_t)k;
        int16_t p = d->squads[enc->first_squad + k].platoon;
        pl[k] = p >= 0 ? (uint8_t)p : 0;
    }
    new_campaign(count, encs, sq, pl);
    amove_reset_all();
    gameplay_init(&game, 1, 777);
    game.player.god_mode = 1;
    memcpy(game.player_pos, player, 12);
    for (unsigned k = 0; k < count; k++) {
        int slot = gameplay_spawn(&game, k, (uint16_t)e, 100, GP_MARINE, GP_COVENANT, pts[(k + variant * 2) % n], 0.0f);   /* a variant starts the squad elsewhere in the encounter */
        CHECK(slot >= 0);
    }
    ai_reset(&state, &campaign, d);
    for (unsigned k = 0; k < count; k++) ai_apply_actor(&state, k, &game.actors[k]);
    float prev[8][3], win[8][3];
    int last_heading_valid[8] = { 0 };
    float last_heading[8] = { 0 };
    int16_t last_pos[8];
    for (unsigned k = 0; k < count; k++) { memcpy(prev[k], game.actors[k].pos, 12); memcpy(win[k], game.actors[k].pos, 12); last_pos[k] = -1; }
    unsigned long b0 = blocked_calls, s0 = shots, th0 = thwarted_calls;
    for (long t = 0; t < 900; t++) {
        if (t % 150 == 0) { memcpy(player, spots[(t / 150 + variant) % spot_count], 12); memcpy(game.player_pos, player, 12); }
        if (t % 30 == 0)
            for (unsigned k = 0; k < count; k++) {
                gameplay_actor_t *a = &game.actors[k];
                a->target = -1; a->last_seen = 6.0f; memcpy(a->last_target, game.player_pos, sizeof(a->last_target));
            }
        ai_update(&state, d, &campaign, &game, &ai_world_default);
        gameplay_update(&game, GP_STEP, player, &combat);
        amove_settle(game.tick, settle_slot_of, NULL);
        fall_kills(&game);
        for (unsigned k = 0; k < count; k++) {
            gameplay_actor_t *a = &game.actors[k];
            if (a->state == GP_DEAD) continue;
            float moved = dist2d(a->pos, prev[k]);
            m->path += moved;
            m->hold_ticks += (a->ai_flags & GP_AI_HOLD) != 0;
            m->moved_ticks += moved > 1e-5f;
            if (state.unit[k].position != last_pos[k]) { if (last_pos[k] >= 0) m->switches++; last_pos[k] = state.unit[k].position; }
            memcpy(prev[k], a->pos, 12);
            if (t % 15 == 14) {   /* a 0.5 s window: heading reversal and no progress while a goal is set */
                float wd = dist2d(a->pos, win[k]);
                if (wd >= 0.3f) {
                    float h = atan2f(a->pos[1] - win[k][1], a->pos[0] - win[k][0]);
                    if (last_heading_valid[k] && fabsf(deg(wrap(h - last_heading[k]))) > 120.0f) m->reversals++;
                    last_heading[k] = h; last_heading_valid[k] = 1;
                } else if (a->goal_valid) m->stuck_ticks += 15;
                memcpy(win[k], a->pos, 12);
            }
        }
        m->ticks++;
    }
    m->blocked += (long)(blocked_calls - b0);
    m->thwarted += (long)(thwarted_calls - th0);
    m->shots += (long)(shots - s0);
    m->actors += count; m->runs++;
}

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage: ai_walk_test a10a.dcc a10a.dcb a10a.dcv ai.bin\n"); return 2; }
    if (load_level(argv[1], argv[2], argv[3]) != 0) { fprintf(stderr, "level load failed\n"); return 2; }
    {
        const char *props = getenv("AI_PROPS");
        int placed = props ? load_props(props) : 0;
        printf("props_placed %d\n", placed);
        CHECK(placed >= 0);
    }
    {   /* the mover: AI_MOVER=old keeps the old path, else the .dcm next to the .dcc (a BSP without one runs the old path, as level.c does) */
        const char *want = getenv("AI_MOVER");
        char dcm[1024];
        snprintf(dcm, sizeof dcm, "%s", argv[1]);
        size_t n = strlen(dcm);
        if (n > 4) memcpy(dcm + n - 4, ".dcm", 4);
        amove_set_enabled(!(want && !strcmp(want, "old")));
        int rc = amove_load(dcm);
        gameplay_set_move_actor(w_move_slot);          /* level.c load_assets: registered, w_move_slot falls back to w_move when the mover is off */
        ai_set_body_trace_actor(ai_body_actor_cb);
        { const char *as = getenv("AI_ASYNC"); if (!as || strcmp(as, "0")) ai_set_body_probe_async(t_start, t_poll, t_cancel, t_pump); }   /* #122 */
        printf("mover_bip %d\n", amove_on());
        const char *budget = getenv("AI_SKIP_BUDGET");   /* F-HITCH-PROBES: the corner skip's probes a tick; 0 = no budget (unset: the game's default) */
        if (budget) ai_set_skip_budget(atoi(budget));
        if (getenv("AI_MOVE_GROUPS")) gameplay_set_move_groups((unsigned)atoi(getenv("AI_MOVE_GROUPS")));   /* #441 DEBUG AI MOVE HZ: n = round(30 / Hz); unset = every tick */
        if (getenv("AI_DETOUR_MEMO")) ai_set_detour_memo(1);
        if (getenv("AI_DETOUR_BUDGET")) ai_set_detour_budget(1);
        if (getenv("AI_SKIP_ASYNC")) ai_set_skip_async(1);   /* #441 DEBUG AI SKIP ASYNC (the corner skip as a job) */   /* #441 DEBUG AI DETOUR BUDGET */
        if (getenv("AI_UNREACHABLE")) ai_set_unreachable(1);   /* #441 DEBUG AI UNREACHABLE */   /* #441 DEBUG AI DETOUR MEMO */
        if (want && !strcmp(want, "bip")) CHECK(rc == 0);
    }
    shot_game = &game;
    verbose = argc > 5 ? (!strcmp(argv[5], "-vvv") ? 3 : !strcmp(argv[5], "-vv") ? 2 : 1) : 0;
    ai_data_t real;
    if (ai_load(&real, argv[4]) != 0) { fprintf(stderr, "ai.bin load failed\n"); return 2; }
    unsigned valid_positions = 0, valid_encounters = 0;
    collect_legs(&real, &valid_positions, &valid_encounters);
    printf("valid_positions %u\nvalid_encounters %u\nleg_count %u\n", valid_positions, valid_encounters, leg_count);
    CHECK(leg_count >= 10);

    metrics_t walk = { 0 }, walk_multi = { 0 }, walk_single = { 0 }, fight = { 0 }, fight_grunt = { 0 };
    unsigned fight_legs = 0;
    for (unsigned i = 0; i < leg_count; i++) {
        if (argc > 6 && (unsigned)atoi(argv[6]) != i) continue;   /* debugging: one leg only */
        metrics_t one = { 0 };
        run_leg(legs[i].a, legs[i].b, NULL, GP_MARINE, &one, PH_FIGHT, 0);
        add(&walk, &one);
        add(legs[i].portals > 0 ? &walk_multi : &walk_single, &one);
        if (legs[i].has_player) { run_leg(legs[i].a, legs[i].b, legs[i].player, GP_MARINE, &fight, PH_FIGHT, 0); fight_legs++; }
        if (legs[i].has_player) run_leg(legs[i].a, legs[i].b, legs[i].player, GP_GRUNT, &fight_grunt, PH_FIGHTGRUNT, 0);
        if (legs[i].has_player) {   /* the unit arrives at its position and keeps shooting for 5 s (not part of the movement metrics above) */
            metrics_t hold = { 0 };
            run_leg(legs[i].a, legs[i].b, legs[i].player, GP_MARINE, &hold, PH_FIGHTHOLD, 150);
        }
    }
    printf("fight_leg_count %u\n", fight_legs);
    show("walk", &walk);
    show("walkm", &walk_multi);   /* legs through at least one portal */
    show("walks", &walk_single);  /* legs inside one cluster */
    show("fight", &fight);
    show("fightgrunt", &fight_grunt);

    enc_metrics_t em = { 0 };
    unsigned runs = 0;
    for (uint32_t e = 0; e < real.encounter_count; e++) {
        long before = em.actors;
        for (unsigned variant = 0; variant < 4; variant++) run_encounter(&real, e, variant, &em);
        runs += em.actors != before;
    }
    printf("enc_encounters %u\nenc_runs %ld\nenc_actors %ld\nenc_hold_ticks %ld\nenc_position_switches %ld\nenc_reversals %ld\nenc_stuck_ticks %ld\nenc_blocked %ld\nenc_moved_ticks %ld\nenc_path %.0f\nenc_shots %ld\n",
           runs, em.runs, em.actors, em.hold_ticks, em.switches, em.reversals, em.stuck_ticks, em.blocked, em.moved_ticks, em.path, em.shots);
    printf("enc_thwarted %ld\n", em.thwarted);
    {   /* shot-time facing: shot_<phase>_<category>_{n,gt45,gt90,gt135}; see the enum comment above w_event */
        static const char *const phase_name[PH_COUNT] = { "fight", "fightgrunt", "fighthold", "enc" };
        static const char *const cat_name[CAT_COUNT] = { "held", "moving", "other" };
        for (int p = 0; p < PH_COUNT; p++) {
            shot_face_t all = { 0 };
            for (int c = 0; c < CAT_COUNT; c++) {
                const shot_face_t *s = &shot_face[p][c];
                printf("shot_%s_%s_n %ld\nshot_%s_%s_gt45 %ld\nshot_%s_%s_gt90 %ld\nshot_%s_%s_gt135 %ld\n", phase_name[p], cat_name[c], s->n, phase_name[p], cat_name[c],
                       s->gt45, phase_name[p], cat_name[c], s->gt90, phase_name[p], cat_name[c], s->gt135);
                for (int k = 0; k < 4 && c == CAT_MOVING; k++) printf("shot_%s_moving_dir%d %ld\n", phase_name[p], k, s->dir[k]);
                all.n += s->n; all.gt45 += s->gt45; all.gt90 += s->gt90; all.gt135 += s->gt135;
            }
            printf("shot_%s_all_n %ld\nshot_%s_all_gt45 %ld\nshot_%s_all_gt90 %ld\nshot_%s_all_gt135 %ld\n", phase_name[p], all.n, phase_name[p], all.gt45, phase_name[p],
                   all.gt90, phase_name[p], all.gt135);
        }
    }
    CHECK(runs >= 3);
    printf("fell_kills %lu\n", fell_kills);
    printf("step_mode_marine %.4f\nstep_mode_grunt %.4f\ncoast_drop_max %.3f\n", step_mode(GP_MARINE), step_mode(GP_GRUNT), coast_drop_max);
#ifdef BIPMOVE_STATS
    mv_print("step", &mv_step);
    mv_print("probe", &mv_probe);
#endif
    printf("probe_steps_max %lu\nprobe_over_100_steps %lu\nprobe_us_max %.1f\n", probe_steps_max, probe_over_100, probe_us_max);
    { uint32_t um[3], dm[3]; ai_unreachable_stats(um); ai_detour_memo_stats(dm); printf("unreach_marked %u\nunreach_skipped %u\nunreach_holds %u\nmemo_found %u\nmemo_none %u\nmemo_stores %u\n", um[0], um[1], um[2], dm[0], dm[1], dm[2]); }
    printf("step_calls %lu\nstep_us_mean %.2f\nprobe_calls %lu\nprobe_us_mean %.2f\nmover_resets %lu\n", step_timed, step_timed ? step_us_total / (double)step_timed : 0.0,
           probe_timed, probe_timed ? probe_us_total / (double)probe_timed : 0.0, (unsigned long)amove_total_resets);
    printf("async_answers %lu\nasync_slice_us_max %.1f\n", async_answers, async_us_max);   /* #122: the jobs' answers and the costliest tick slice */
    { uint32_t sa[4]; ai_skip_async_stats(sa); printf("skip_async_started %u\nskip_async_applied %u\nskip_async_blocked %u\nskip_async_stale %u\nasync_checked %lu\nasync_mismatch %lu\n", sa[0], sa[1], sa[2], sa[3], async_checked, async_mismatch); }
    printf("detour_deferred %lu\n", (unsigned long)ai_detour_deferred());   /* #441 AI DETOUR BUDGET: detour rings put off a tick */
    printf("skip_deferred %lu\n", (unsigned long)ai_skip_deferred());   /* F-HITCH-PROBES: corner skips the budget put off a tick */
    printf(failed ? "FAILED\n" : "ok\n");
    return failed != 0;
}

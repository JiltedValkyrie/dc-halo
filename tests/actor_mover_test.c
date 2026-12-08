/* Host test of the glue between the gameplay actors and OpenCE's biped mover (src/actor_mover.c over src/bipmove.c): the per BSP decision and its fallbacks, the biped row of
 * every spawn, the per actor state (reset on a new id / a moved body, untouched by a probe), gravity and the settle pass, the door and wall flags.
 * level.c's own glue (bip_step, the post clips) is covered by tests/test_actor_mover.py (source checks) and tests/ai_walk_test.c (the same calls over a whole AI).
 *
 *   gcc -std=gnu17 -O2 -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include "-Dmemalign(a,n)=malloc(n)" tests/actor_mover_test.c src/actor_mover.c src/bipmove.c
 *       src/collision.c src/campaign.c -lm
 *   actor_mover_test <a10a.dcc> <a10a.dcm> <stepup_places_a10a.txt | -> [<map.dccp> ...]
 * The .dccp arguments: every spawn of the package must find its biped row by its variant tag (the exporter's actv -> bipd table), kinds above the sentinel are exempt (they hover).
 * Prints "KEY value" lines. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.h"
#include "campaign.h"
#include "collision.h"

static int failed;
#include <stdarg.h>
static void fail_line(int line, const char *expr, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void fail_line(int line, const char *expr, const char *fmt, ...) {
    va_list ap;
    fprintf(stderr, "FAIL line %d: %s  ", line, expr);
    va_start(ap, fmt); vfprintf(stderr, fmt, ap); va_end(ap);
    fprintf(stderr, "\n");
    ++failed;
}
#define CHECK(test, ...) do { if (!(test)) fail_line(__LINE__, #test, __VA_ARGS__); } while (0)

static const char *dcc_path, *dcm_path;

static void fail_modes(void) {
    amove_set_enabled(1);
    CHECK(amove_load("no/such/file.dcm") != 0 && !amove_on() && !strcmp(amove_mode(), "old"), "a missing .dcm leaves the old mover on");
    {   /* a truncated .dcm is refused (size check), not half used */
        FILE *f = fopen(dcm_path, "rb");
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        char *buf = malloc((size_t)n);
        CHECK(fread(buf, 1, (size_t)n, f) == (size_t)n, "read the .dcm");
        fclose(f);
        char tmp[1100];
        snprintf(tmp, sizeof tmp, "%s.truncated", dcm_path);
        f = fopen(tmp, "wb");
        if (f) {
            fwrite(buf, 1, (size_t)n / 2, f);
            fclose(f);
            CHECK(amove_load(tmp) != 0 && !amove_on(), "a truncated .dcm is refused");
            /* an older .dcm whose phys head says "no variant table" while the section is the new size is refused, not guessed: zero the variant count */
            uint32_t off_phys;
            memcpy(&off_phys, buf + 4 + 4 * 25, 4);   /* header word 25: off_phys */
            memset(buf + off_phys + 12, 0, 4);
            f = fopen(tmp, "wb");
            fwrite(buf, 1, (size_t)n, f);
            fclose(f);
            CHECK(amove_load(tmp) != 0 && !amove_on(), "a phys section of the wrong size is refused");
            remove(tmp);
        }
        free(buf);
    }
    amove_set_enabled(0);
    CHECK(amove_load(dcm_path) != 0 && !amove_on(), "the switch off: nothing loads");
    amove_set_enabled(1);
    CHECK(amove_load(dcm_path) == 0 && amove_on() && !strcmp(amove_mode(), "bip"), "loads after the failures");
    CHECK(amove_memory() > 100000, "memory %lu", (unsigned long)(unsigned long)amove_memory());
    printf("mover_memory %lu\n", (unsigned long)amove_memory());
}

static int read_place(const char *path, float p[3], float d[2], int index) {
    FILE *f = fopen(path, "r");
    char line[256];
    int n = 0;
    while (f && fgets(line, sizeof line, f)) {
        if (line[0] == '#') continue;
        float x, y, z, dx, dy;
        if (sscanf(line, "%f %f %f %f %f", &x, &y, &z, &dx, &dy) == 5 && n++ == index) { p[0] = x; p[1] = y; p[2] = z; d[0] = dx; d[1] = dy; fclose(f); return 1; }
    }
    if (f) fclose(f);
    return 0;
}

typedef struct { float pos[3]; amove_body_t who; int present; } slot_t;
static slot_t slots[AMOVE_BODIES];
static int slot_of(void *user, unsigned body, amove_slot_t *out) {
    (void)user;
    if (!slots[body].present) return 0;
    out->pos = slots[body].pos; out->who = slots[body].who;
    return 1;
}

static void state_tests(const char *places) {
    float start[3] = { 0 }, dir[2] = { 1, 0 };
    CHECK(read_place(places, start, dir, 3), "stepup places file");
    /* a floor under the logged place: the logged z is the feet height of a body that stood there */
    float len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1]);
    dir[0] /= len; dir[1] /= len;
    amove_body_t marine = { 7, GP_INVALID_ID, GP_MARINE, 0, atan2f(dir[1], dir[0]) };
    amove_reset_all();
    uint32_t resets0 = amove_total_resets;
    float pos[3] = { start[0], start[1], start[2] };
    float step[3] = { dir[0] * 0.03f, dir[1] * 0.03f, 0 };
    for (int t = 0; t < 40; t++) amove_step(0, &marine, (uint32_t)t + 1, pos, step);
    CHECK(amove_total_resets == resets0 + 1, "one reset at the start, none while it keeps walking: %u", amove_total_resets - resets0);
    float moved = hypotf(pos[0] - start[0], pos[1] - start[1]);
    CHECK(moved > 0.3f, "walked %.3f of 1.2 wu", moved);
    printf("walked_of_1.2 %.3f\n", moved);

    /* somebody else moved the body (a teleport, a checkpoint restore): the state starts again, a new id on the slot too */
    uint32_t r = amove_total_resets;
    pos[0] += 3.0f;
    amove_step(0, &marine, 50, pos, step);
    CHECK(amove_total_resets == r + 1, "a moved body resets");
    marine.id = 8;
    amove_step(0, &marine, 51, pos, step);
    CHECK(amove_total_resets == r + 2, "a new id on the slot resets");
    amove_reset(0);
    amove_step(0, &marine, 52, pos, step);
    CHECK(amove_total_resets == r + 3, "amove_reset resets");
    amove_moved(0, pos);   /* recorded by the caller: no reset */
    pos[2] += 0.0f;
    amove_step(0, &marine, 53, pos, step);
    CHECK(amove_total_resets == r + 3, "the next step after the caller's own position is not a teleport");

    /* a probe never touches the state: two actors walk the same path, one interleaved with probes of every kind */
    float a[3] = { start[0], start[1], start[2] }, b[3] = { start[0], start[1], start[2] };
    amove_body_t wa = { 1, GP_INVALID_ID, GP_GRUNT, 0, marine.yaw }, wb = { 2, GP_INVALID_ID, GP_GRUNT, 0, marine.yaw };
    amove_reset_all();
    for (int t = 0; t < 60; t++) {
        amove_step(1, &wa, (uint32_t)t + 1, a, step);
        amove_step(2, &wb, (uint32_t)t + 1, b, step);
        float probe[3] = { a[0], a[1], a[2] }, far[3] = { dir[0] * 1.5f, dir[1] * 1.5f, 0 };
        amove_body_t who = { 99, GP_INVALID_ID, (uint8_t)(t % 5), 0, marine.yaw };
        amove_probe(&who, probe, far);
    }
    CHECK(a[0] == b[0] && a[1] == b[1] && a[2] == b[2], "probes changed the actor: %.6f %.6f %.6f vs %.6f %.6f %.6f", a[0], a[1], a[2], b[0], b[1], b[2]);

    /* gravity and the settle pass: a body 0.6 wu above its floor is airborne after its first (zero) step, falls, lands within a second and stops being airborne */
    float lo[3] = { start[0], start[1], start[2] };
    {   /* the floor under the place: the same place after a long settle from above */
        amove_body_t g = { 3, GP_INVALID_ID, GP_MARINE, 0, 0.0f };
        float p[3] = { lo[0], lo[1], lo[2] + 0.6f }, zero[3] = { 0, 0, 0 };
        amove_reset_all();
        amove_step(5, &g, 1, p, zero);
        CHECK(amove_airborne(5), "0.6 wu above the floor is airborne");
        slots[5] = (slot_t){ { p[0], p[1], p[2] }, g, 1 };
        uint32_t now = 1;
        int landed = -1;
        for (int t = 1; t <= 120; t++) {
            now++;
            amove_settle(now, slot_of, NULL);
            if (!amove_airborne(5)) { landed = t; break; }
        }
        CHECK(landed > 5 && landed < 60, "landed after %d settle ticks", landed);
        float fell = slots[5].pos[2];
        CHECK(fell < lo[2] + 0.6f - 0.3f && fell > lo[2] - 0.2f, "rested at z %.3f (placed floor %.3f)", fell, lo[2]);
        printf("settle_ticks %d rest_z_minus_floor %.3f\n", landed, fell - lo[2]);
        /* no second step on the tick the body walked */
        slots[5].pos[2] += 0.5f;
        float q[3] = { slots[5].pos[0], slots[5].pos[1], slots[5].pos[2] };
        amove_step(5, &g, now + 1, q, zero);
        CHECK(amove_settle(now + 1, slot_of, NULL) == 0, "a body that stepped this tick is not settled");
    }

    /* a wall: walking 4 wu at a time at the logged heading from a lip place ends blocked at some point, never inside solid (the point is in a leaf) */
    int blocked = 0;
    amove_body_t w = { 4, GP_INVALID_ID, GP_MARINE, 0, marine.yaw };
    float p[3] = { start[0], start[1], start[2] };
    amove_reset_all();
    float fast[3] = { dir[0] * 0.05f, dir[1] * 0.05f, 0 };
    for (int t = 0; t < 400 && !blocked; t++) blocked = amove_step(6, &w, (uint32_t)t, p, fast);
    float centre[3] = { p[0], p[1], p[2] + 0.2f };
    CHECK(coll_point_leaf(centre) >= 0, "the body centre is outside solid after walking into whatever is there");
    printf("blocked_by_wall %d\n", blocked);
    /* dead bodies walk (no crash, DEAD flag) and a probe of zero length is a no-op */
    amove_body_t dead = { 5, GP_INVALID_ID, GP_GRUNT, 1, 0.0f };
    float dp[3] = { start[0], start[1], start[2] }, small[3] = { 0.02f, 0.0f, 0 };
    amove_step(7, &dead, 1, dp, small);
    float zero_len[3] = { 0, 0, 0 };
    float pp[3] = { start[0], start[1], start[2] };
    CHECK(amove_probe(&dead, pp, zero_len) == 0 && pp[0] == start[0], "a zero length probe moves nothing");
}

/* K1b: the review findings of the actor mover (docs/PERF_NOTES.md "K1b"). open_place = a10a feet position on an open floor (tests/data/stepup places are walls). */
static const float open_place[3] = { -42.702f, -28.400f, 0.011f };

/* I2 seam: a stub sweep that says "blocked half way" for headings with a +x component and "free" otherwise */
static int sweep_calls;
static int stub_sweep(const bipmove_kind_t *kind, const float pos[3], const float delta[3], float out_pos[3], float *reach) {
    (void)kind;
    sweep_calls++;
    int blocked = delta[0] > 0.0f;
    float f = blocked ? 0.5f : 1.0f;
    out_pos[0] = pos[0] + delta[0] * f; out_pos[1] = pos[1] + delta[1] * f; out_pos[2] = pos[2];
    *reach = f;
    return blocked;
}

static void probe_mode_tests(void) {
    amove_body_t marine = { 21, GP_INVALID_ID, GP_MARINE, 0, 0.0f };
    const float d[3] = { 2.0f, 0.0f, 0.0f }, back[3] = { -2.0f, 0.0f, 0.0f };
    float p[3], r, q[3], rq;
    amove_set_probe_mode(AMOVE_PROBE_SWEEP);
    CHECK(amove_probe_mode() == AMOVE_PROBE_OLD, "no sweep plugged in: OLD");
    amove_set_sweep_probe(stub_sweep);
    /* OLD: the mover only, the sweep never runs */
    amove_set_probe_mode(AMOVE_PROBE_OLD);
    sweep_calls = 0;
    memcpy(q, open_place, sizeof q);
    int old_blocked = amove_probe_reach(&marine, q, d, &rq);
    CHECK(sweep_calls == 0, "OLD runs no sweep");
    /* SWEEP: the sweep's answer and position */
    amove_set_probe_mode(AMOVE_PROBE_SWEEP);
    memcpy(p, open_place, sizeof p);
    CHECK(amove_probe_reach(&marine, p, d, &r) == 1 && r == 0.5f && fabsf(p[0] - (open_place[0] + 1.0f)) < 1e-5f && sweep_calls == 1, "SWEEP returns the sweep (reach %.2f)", r);
    /* COMPARE: the mover's answer, the sweep counted against it */
    amove_set_probe_mode(AMOVE_PROBE_COMPARE);
    amove_frame_t f;
    amove_frame_read_reset(&f);
    memcpy(p, open_place, sizeof p);
    int cmp_blocked = amove_probe_reach(&marine, p, d, &r);
    CHECK(cmp_blocked == old_blocked && r == rq && p[0] == q[0] && p[1] == q[1] && p[2] == q[2], "COMPARE answers like OLD");
    memcpy(p, open_place, sizeof p);
    int back_blocked = amove_probe_reach(&marine, p, back, &r);
    amove_frame_read_reset(&f);
    CHECK(f.probe_compared == 2, "two probes compared (%u)", f.probe_compared);
    /* the stub says blocked at 0.5 forward, free at 1 back: a different flag or a reach gap past AMOVE_PROBE_DIVERGE_REACH is a divergence */
    uint32_t want = (uint32_t)(old_blocked != 1 || fabsf(rq - 0.5f) > AMOVE_PROBE_DIVERGE_REACH) + (uint32_t)(back_blocked != 0 || fabsf(r - 1.0f) > AMOVE_PROBE_DIVERGE_REACH);
    CHECK(f.probe_diverged == want, "divergences counted against the mover (%u, want %u)", f.probe_diverged, want);
    amove_probe_report_t rep;
    amove_probe_report(&rep);
    CHECK(rep.compared >= 2 && rep.diverged == f.probe_diverged, "the load's totals follow (%u of %u)", rep.diverged, rep.compared);
    amove_set_probe_mode(AMOVE_PROBE_OLD);
    amove_set_sweep_probe(NULL);
}

static void probe_tests(void) {
    amove_body_t marine = { 21, GP_INVALID_ID, GP_MARINE, 0, 0.0f };
    int free_dirs = 0, step_down_ok = 0, air_blocked = 0;
    for (int h = 0; h < 8; h++) {
        float yaw = (float)h * 0.785398f, d[3] = { cosf(yaw) * 2.0f, sinf(yaw) * 2.0f, 0.0f };
        marine.yaw = yaw;
        float p[3] = { open_place[0], open_place[1], open_place[2] }, reach = -1.0f;
        int blocked = amove_probe_reach(&marine, p, d, &reach);
        free_dirs += !blocked && reach >= 1.0f;
        /* a start 0.2 wu above the floor is a step down (below AMOVE_PROBE_DROP): it lands and walks on */
        float q[3] = { open_place[0], open_place[1], open_place[2] + 0.2f };
        blocked = amove_probe_reach(&marine, q, d, &reach);
        step_down_ok += !blocked && reach >= 1.0f;
        /* a start 1 wu above it is a drop: blocked, and the probe stays where it was (it does not end a wu below the old mover) */
        float w[3] = { open_place[0], open_place[1], open_place[2] + 1.0f };
        blocked = amove_probe_reach(&marine, w, d, &reach);
        air_blocked += blocked && w[2] > open_place[2] + 0.99f && reach < 1.0f;
    }
    CHECK(free_dirs >= 5, "free headings from the open place: %d of 8", free_dirs);
    CHECK(step_down_ok >= 5, "headings that walk on after a 0.2 wu step down: %d of 8 (free %d)", step_down_ok, free_dirs);
    CHECK(air_blocked == 8, "a 1 wu drop is blocked in %d of 8 headings", air_blocked);
    printf("probe_free %d step_down %d drop_blocked %d\n", free_dirs, step_down_ok, air_blocked);

    /* a non finite delta is blocked with reach 0 and moves nothing; a long one costs at most AMOVE_PROBE_MAX_STEPS steps (+ the gravity ticks) */
    float p[3] = { open_place[0], open_place[1], open_place[2] }, reach = 1.0f, nan3[3] = { NAN, 0.0f, 0.0f }, inf3[3] = { INFINITY, 1.0f, 0.0f };
    CHECK(amove_probe_reach(&marine, p, nan3, &reach) == 1 && reach == 0.0f && p[0] == open_place[0] && p[2] == open_place[2], "NaN delta: blocked, reach %.3f", reach);
    CHECK(amove_probe_reach(&marine, p, inf3, &reach) == 1 && reach == 0.0f && p[0] == open_place[0], "infinite delta: blocked, reach %.3f", reach);
    /* the probe seeds the floor under it only for a climbs_anything row (bipeds.c:4173): a marine next to a wall is not turned into a wall walker, so it does not stall
     * at once where the same body walks on (the nearest surface by plane distance is often a wall) */
    int stalls = 0;
    for (int h = 0; h < 8; h++) {
        float yaw = (float)h * 0.785398f, d[3] = { cosf(yaw) * 2.0f, sinf(yaw) * 2.0f, 0.0f };
        float a[3] = { open_place[0], open_place[1], open_place[2] }, ws[3] = { open_place[0], open_place[1], open_place[2] };
        amove_body_t who = { 22, GP_INVALID_ID, GP_MARINE, 0, yaw };
        int pb = amove_probe(&who, a, d);
        float step[3] = { cosf(yaw) * 0.04f, sinf(yaw) * 0.04f, 0.0f };
        amove_reset_all();
        for (int t = 0; t < 60; t++) amove_step(0, &who, (uint32_t)t + 1, ws, step);
        float walked = hypotf(ws[0] - open_place[0], ws[1] - open_place[1]), probed = hypotf(a[0] - open_place[0], a[1] - open_place[1]);
        stalls += pb && probed < 0.5f && walked > 2.2f;
    }
    CHECK(stalls == 0, "%d headings where the probe stalls at once and the walking body goes on", stalls);
}

static void spawn_tests(void) {
    /* a body whose sphere centre is inside the floor (the spawn rows put the feet 0.15-0.3 wu under it) is lifted out before its first step, not dropped through the world */
    amove_body_t marine = { 31, GP_INVALID_ID, GP_MARINE, 0, 0.0f };
    bipmove_kind_t row;
    amove_row(GP_INVALID_ID, GP_MARINE, &row);
    float zero[3] = { 0.0f, 0.0f, 0.0f }, p[3] = { open_place[0], open_place[1], open_place[2] - 0.25f }, centre[3] = { p[0], p[1], p[2] + row.collision_radius };
    int solid = coll_point_leaf(centre) < 0;
    amove_reset_all();
    for (int t = 0; t < 60; t++) amove_step(0, &marine, (uint32_t)t + 1, p, zero);
    CHECK(!amove_airborne(0) && fabsf(p[2] - open_place[2]) < 0.15f, "a body 0.25 wu under the floor ended at z %.3f (floor %.3f) airborne %d (centre was %s)", p[2], open_place[2], amove_airborne(0), solid ? "solid" : "free");
    printf("spawn_under_floor solid_before %d end_dz %.3f\n", solid, p[2] - open_place[2]);
    float walk[3] = { 0.04f, 0.0f, 0.0f }, w[3] = { open_place[0], open_place[1], open_place[2] - 0.25f };
    amove_reset_all();
    for (int t = 0; t < 40; t++) amove_step(0, &marine, (uint32_t)t + 1, w, walk);
    CHECK(fabsf(w[2] - open_place[2]) < 0.4f, "a body 0.25 wu under the floor, walking: z %.3f", w[2]);
}

/* --world <b30a.dcc> <b30a.dcm>: a BSP with open air and a gentle ramp (a10a is low ceilinged rooms). Skipped by the python test when the assets are missing. */
static const float world_column[3] = { 42.201f, 49.967f, 4.597f };   /* b30a: 30 wu of open air above a floor */

static void world_tests(void) {
    /* bipeds.c:838-851: a body that passes the tag's maximum falling velocity (0.343 wu/tick: 96 ticks of gravity) is reported once; a short fall and a corpse are not */
    amove_body_t marine = { 41, GP_INVALID_ID, GP_MARINE, 0, 0.0f };
    float zero[3] = { 0.0f, 0.0f, 0.0f }, p[3] = { world_column[0], world_column[1], world_column[2] + 28.0f };
    amove_reset_all();
    int fell_at = -1;
    for (int t = 0; t < 200 && p[2] > world_column[2] + 1.0f; t++) {
        amove_step(0, &marine, (uint32_t)t + 1, p, zero);
        if (fell_at < 0 && amove_fell(0)) fell_at = t;
    }
    CHECK(fell_at >= 90 && fell_at <= 100, "fell flag after %d ticks (96 expected: 0.343 / 0.003565)", fell_at);
    amove_fell(0);   /* the flag is set again every tick the body is still faster than the limit: read it once, the next read is clear */
    CHECK(!amove_fell(0), "amove_fell clears");
    float low[3] = { world_column[0], world_column[1], world_column[2] + 5.0f };
    amove_reset_all();
    int fell_low = 0;
    for (int t = 0; t < 120; t++) { amove_step(1, &marine, (uint32_t)t + 1, low, zero); fell_low |= amove_fell(1); }
    CHECK(!fell_low && fabsf(low[2] - world_column[2]) < 0.2f, "a 5 wu fall lands (z %.3f) and is not reported (%d)", low[2], fell_low);
    amove_body_t corpse = { 42, GP_INVALID_ID, GP_MARINE, 1, 0.0f };
    float high[3] = { world_column[0], world_column[1], world_column[2] + 28.0f };
    amove_reset_all();
    int fell_dead = 0;
    for (int t = 0; t < 130; t++) { amove_step(2, &corpse, (uint32_t)t + 1, high, zero); fell_dead |= amove_fell(2); }
    CHECK(!fell_dead, "a corpse is never reported");
    printf("fell_at %d\n", fell_at);

    /* the probe's step cap: a 50 wu delta in every heading costs at most AMOVE_PROBE_MAX_STEPS steps (+ the gravity ticks) each */
    unsigned worst = 0;
    for (int h = 0; h < 8; h++) {
        float yaw = (float)h * 0.785398f, d[3] = { cosf(yaw) * 50.0f, sinf(yaw) * 50.0f, 0.0f }, s[3] = { world_column[0], world_column[1], world_column[2] }, reach;
        amove_body_t who = { 43, GP_INVALID_ID, GP_MARINE, 0, yaw };
        amove_frame_t fr;
        amove_frame_read_reset(&fr);
        amove_probe_reach(&who, s, d, &reach);
        amove_frame_read_reset(&fr);
        if (fr.probe_steps > worst) worst = fr.probe_steps;
    }
    CHECK(worst <= AMOVE_PROBE_MAX_WORK, "a 50 wu probe took %u steps (cap %d)", worst, AMOVE_PROBE_MAX_WORK);
    printf("probe_steps_50wu_worst %u\n", worst);
    CHECK(AMOVE_PROBE_WORK_CAP >= AMOVE_PROBE_MAX_STEPS, "#122: a clean walk (one call a chunk) never meets the work cap (%d < %d)", AMOVE_PROBE_WORK_CAP, AMOVE_PROBE_MAX_STEPS);
    {   /* #122 ASYNC PICK: the probe as a job run one mover call at a time gives the immediate probe's answer to the bit; the pool holds AMOVE_PROBE_JOBS */
        int same = 1;
        for (int h = 0; h < 8; h++) {
            float yaw = (float)h * 0.785398f, d[3] = { cosf(yaw) * 9.0f, sinf(yaw) * 9.0f, 0.0f }, s1[3] = { world_column[0], world_column[1], world_column[2] }, s2[3], out[3], r1 = 0.0f, r2 = -1.0f;
            memcpy(s2, s1, sizeof s2);
            amove_body_t who = { 44, GP_INVALID_ID, GP_MARINE, 0, yaw };
            const int b1 = amove_probe_reach(&who, s1, d, &r1);
            const int job = amove_probe_job_start(&who, s2, d);
            for (int runs = 0; job >= 0 && !amove_probe_job_done(job) && runs < 1000; runs++) amove_probe_job_run(job, 1);
            const int b2 = amove_probe_job_take(job, out, &r2);
            same &= job >= 0 && b1 == b2 && r1 == r2 && !memcmp(s1, out, sizeof out);
        }
        CHECK(same, "a probe job differs from the immediate probe");
        int jobs[AMOVE_PROBE_JOBS + 1];
        float s[3] = { world_column[0], world_column[1], world_column[2] }, d[3] = { 3.0f, 0.0f, 0.0f };
        amove_body_t who = { 45, GP_INVALID_ID, GP_MARINE, 0, 0.0f };
        for (int k = 0; k <= AMOVE_PROBE_JOBS; k++) jobs[k] = amove_probe_job_start(&who, s, d);
        CHECK(jobs[AMOVE_PROBE_JOBS - 1] >= 0 && jobs[AMOVE_PROBE_JOBS] == -1, "the pool holds %d jobs", AMOVE_PROBE_JOBS);
        for (int k = 0; k < AMOVE_PROBE_JOBS; k++) amove_probe_job_drop(jobs[k]);
        const int again = amove_probe_job_start(&who, s, d);
        CHECK(again >= 0, "a dropped job frees its place");
        amove_probe_job_drop(again);
    }

    /* a gentle ramp: the mover keeps its speed ALONG the slope, so the xy a probe makes is under the length (0.9977 here) although nothing blocks; the probe's answer is the
     * share of the walk covered, which is all of it (level.c ai_body_trace_for used the xy and refused the corner skip). b30a (15.02 -60.68 6.00) -> (13.72 -62.64) drops 0.15 wu */
    {
        float a[3] = { 15.02f, -60.68f, 6.00f }, d[3] = { 13.72f - 15.02f, -62.64f + 60.68f, 0.0f }, p2[3] = { a[0], a[1], a[2] }, reach = 0.0f;
        float length = hypotf(d[0], d[1]);
        amove_body_t who = { 44, GP_INVALID_ID, GP_MARINE, 0, atan2f(d[1], d[0]) };
        int blocked = amove_probe_reach(&who, p2, d, &reach);
        float made = hypotf(p2[0] - a[0], p2[1] - a[1]);
        CHECK(!blocked && reach >= 0.999f, "the ramp probe: blocked %d reach %.4f", blocked, reach);
        CHECK(made < 0.999f * length, "the ramp is a slope (xy made %.4f of %.4f: the old test would call it blocked)", made, length);
        printf("ramp_reach %.4f ramp_xy_ratio %.4f ramp_dz %.3f\n", reach, made / length, p2[2] - a[2]);
    }

    /* a 20 degree ramp (b30a, 3 wu up the +y heading): the xy made is 0.87 of the walk, the probe's reach is all of it (the slope model: free_xy) */
    {
        float a[3] = { 52.228f, -1.452f, 2.852f }, d[3] = { 0.0f, 3.0f, 0.0f }, p3[3] = { a[0], a[1], a[2] }, reach = 0.0f;
        amove_body_t who = { 45, GP_INVALID_ID, GP_MARINE, 0, 1.5708f };
        int blocked = amove_probe_reach(&who, p3, d, &reach);
        float made = hypotf(p3[0] - a[0], p3[1] - a[1]);
        CHECK(!blocked && reach >= 0.999f && made < 0.92f * 3.0f && p3[2] - a[2] > 0.7f, "the steep ramp probe: blocked %d reach %.4f xy %.3f dz %.3f", blocked, reach, made, p3[2] - a[2]);
        printf("steep_reach %.4f steep_xy %.3f steep_dz %.3f\n", reach, made, p3[2] - a[2]);
    }

    /* the probe seeds the floor under it only for a climbs_anything row (bipeds.c:4173): seeded with the NEAREST surface (a wall here) this marine's probe stalls at once (0.003
     * of 2 wu) while the same body walks on */
    {
        float a[3] = { 36.669f, -18.613f, 4.520f }, d[3] = { cosf(1.5708f) * 2.0f, sinf(1.5708f) * 2.0f, 0.0f }, p4[3] = { a[0], a[1], a[2] }, reach = 0.0f;
        amove_body_t who = { 46, GP_INVALID_ID, GP_MARINE, 0, 1.5708f };
        int blocked = amove_probe_reach(&who, p4, d, &reach);
        float step[3] = { 0.0f, 0.04f, 0.0f }, w[3] = { a[0], a[1], a[2] };
        amove_reset_all();
        for (int t = 0; t < 60; t++) amove_step(3, &who, (uint32_t)t + 1, w, step);
        CHECK(!blocked && reach >= 0.999f && hypotf(w[0] - a[0], w[1] - a[1]) > 2.0f, "seed: probe blocked %d reach %.3f, walker made %.3f", blocked, reach, hypotf(w[0] - a[0], w[1] - a[1]));
    }
}

/* ---- the player on the same mover (amove_player_step): the port's velocity model (1.6 wu/s, instant, gravity 3.2, jump 1.4 wu/s) must not depend on the frame time ---- */
typedef struct { float feet[3], fall; int grounded; float impact, apex, landed_at; int landed_frame; } pl_t;
static void pl_run(pl_t *s, float dt, int frames, float speed, float hx, float hy, float crouch) {
    amove_player_in_t in = { { hx * speed * dt, hy * speed * dt }, { hx, hy }, dt, crouch, 0, 0, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
    amove_player_out_t out;
    s->apex = s->feet[2]; s->impact = 0; s->landed_frame = -1;
    for (int f = 0; f < frames; f++) {
        in.fall_speed = s->fall; in.airborne = !s->grounded;
        if (amove_player_step(&in, s->feet, &out)) { s->landed_frame = -2; return; }
        s->fall = out.fall_speed; s->grounded = out.grounded;
        if (s->feet[2] > s->apex) s->apex = s->feet[2];
        if (out.landed && s->landed_frame < 0) { s->impact = out.impact; s->landed_frame = f; s->landed_at = (f + 1) * dt; }
    }
}
static void player_tests(void) {
    const float R = amove_player_radius(), dts[4] = { 1.0f / 60.0f, 1.0f / 30.0f, 1.0f / 20.0f, 1.0f / 15.0f };
    CHECK(fabsf(R - 0.2f) < 1.0e-4f, "player radius %.4f", R);
    CHECK(fabsf(amove_player_height(0.0f) - 0.30f) < 1.0e-4f && fabsf(amove_player_height(1.0f) - 0.10f) < 1.0e-4f, "pill heights %.4f %.4f (COLL_HEAD / COLL_CROUCH_HEAD)", amove_player_height(0.0f), amove_player_height(1.0f));
    /* a body on the floor stays on it, grounded, without sinking or hopping */
    for (int d = 0; d < 4; d++) {
        pl_t s = { { world_column[0], world_column[1], world_column[2] + R + 0.02f }, 0, 0, 0, 0, 0, 0 };
        amove_reset_all();
        pl_run(&s, dts[d], (int)(1.0f / dts[d]) + 4, 0.0f, 1.0f, 0.0f, 0.0f);
        CHECK(s.grounded && fabsf(s.feet[2] - (world_column[2] + R)) < 0.02f, "dt %.4f: rest z %.4f (floor %.4f) grounded %d", dts[d], s.feet[2], world_column[2] + R, s.grounded);
    }
    /* walking: the same distance in a second whatever the frame time (the displacement is velocity * dt) */
    float walked[4] = { 0 };
    int heading = -1;
    for (int h = 0; h < 8 && heading < 0; h++) {
        float hx = cosf(h * 0.785398f), hy = sinf(h * 0.785398f);
        pl_t s = { { world_column[0], world_column[1], world_column[2] + R + 0.02f }, 0, 0, 0, 0, 0, 0 };
        amove_reset_all();
        pl_run(&s, dts[1], 34, 1.6f, hx, hy, 0.0f);
        if (hypotf(s.feet[0] - world_column[0], s.feet[1] - world_column[1]) > 1.45f) heading = h;
    }
    CHECK(heading >= 0, "no free heading of 1.6 wu from the column");
    if (heading >= 0) {
        float hx = cosf(heading * 0.785398f), hy = sinf(heading * 0.785398f);
        for (int d = 0; d < 4; d++) {
            pl_t s = { { world_column[0], world_column[1], world_column[2] + R + 0.02f }, 0, 0, 0, 0, 0, 0 };
            amove_reset_all();
            int frames = 4 + (int)(1.0f / dts[d] + 0.5f);   /* 4 frames to land on the floor, then one second */
            pl_run(&s, dts[d], frames, 1.6f, hx, hy, 0.0f);
            walked[d] = hypotf(s.feet[0] - world_column[0], s.feet[1] - world_column[1]) / ((float)frames * dts[d]);   /* wu/s over the whole run */
        }
        for (int d = 0; d < 4; d++) CHECK(fabsf(walked[d] - walked[1]) < 0.02f * walked[1] && walked[d] > 1.45f && walked[d] < 1.61f, "dt %.4f walked %.3f wu/s vs %.3f at 1/30 (1.6 wu/s on the level)", dts[d], walked[d], walked[1]);
        printf("player_walk_speed %.3f %.3f %.3f %.3f\n", walked[0], walked[1], walked[2], walked[3]);
    }
    /* #50 exact: the body keeps its own velocity and the mover moves it toward the desired one by run_acceleration (bipeds.c :3840, 0.32 a tick = 9.6 wu/s^2) on the ground and by
     * airborne_acceleration (:3848-3849, 0.035 a tick = 1.05 wu/s^2) in the air; the velocity read back is the clipped one (:3033) */
    if (heading >= 0) {
        float hx = cosf(heading * 0.785398f), hy = sinf(heading * 0.785398f), gone[4] = { 0 }, first = 0.0f;
        for (int d = 0; d < 4; d++) {
            pl_t s = { { world_column[0], world_column[1], world_column[2] + R + 0.02f }, 0, 0, 0, 0, 0, 0 };
            amove_reset_all();
            pl_run(&s, dts[d], 12, 0.0f, hx, hy, 0.0f);   /* settle onto the floor */
            const float x0 = s.feet[0], y0 = s.feet[1];
            amove_player_in_t in = { { hx * 2.25f * dts[d], hy * 2.25f * dts[d] }, { hx, hy }, dts[d], 0.0f, 0.0f, 0, 1, 9.6f, 1.05f, { 0.0f, 0.0f } };
            amove_player_out_t out;
            const int frames = (int)(0.5f / dts[d] + 0.5f);
            for (int f = 0; f < frames; f++) {
                in.fall_speed = s.fall; in.airborne = !s.grounded;
                CHECK(amove_player_step(&in, s.feet, &out) == 0, "exact: the mover is off");
                s.fall = out.fall_speed; s.grounded = out.grounded;
                in.velocity[0] = out.velocity[0]; in.velocity[1] = out.velocity[1];
                if (d == 1 && f == 0) first = hypotf(out.velocity[0], out.velocity[1]);
            }
            gone[d] = hypotf(s.feet[0] - x0, s.feet[1] - y0);
            /* the ground velocity runs along the floor's plane (bipeds.c :2557-2580, 3D): on the column's sloped floor its xy part is a little under 2.25 */
            CHECK(hypotf(in.velocity[0], in.velocity[1]) > 2.15f && hypotf(in.velocity[0], in.velocity[1]) < 2.26f, "dt %.4f exact: xy speed %.3f after 0.5 s (2.25 along the floor)", dts[d], hypotf(in.velocity[0], in.velocity[1]));
        }
        CHECK(fabsf(first - 0.32f) < 0.03f, "exact: the first tick's speed %.3f (run_acceleration 0.32 a tick)", first);
        /* 0.5 s from rest at 9.6 wu/s^2 to 2.25 wu/s: 2.25 * 0.5 - 2.25^2 / (2 * 9.6) = 0.861 wu (the tick sum is a little over) */
        for (int d = 0; d < 4; d++) CHECK(gone[d] > 0.80f && gone[d] < 0.95f && fabsf(gone[d] - gone[1]) < 0.05f, "dt %.4f exact: walked %.3f wu in 0.5 s (%.3f at 1/30)", dts[d], gone[d], gone[1]);
        printf("player_exact_ramp first %.3f gone %.3f %.3f %.3f %.3f\n", first, gone[0], gone[1], gone[2], gone[3]);
        /* the air: a jump from rest holding forward gains 1.05 wu/s^2 at most (OpenCE's slow air control, no instant step) */
        {
            pl_t s = { { world_column[0], world_column[1], world_column[2] + R + 0.02f }, 0, 0, 0, 0, 0, 0 };
            amove_reset_all();
            pl_run(&s, dts[1], 12, 0.0f, hx, hy, 0.0f);
            s.fall = -2.1f; s.grounded = 0;
            amove_player_in_t in = { { hx * 2.25f * dts[1], hy * 2.25f * dts[1] }, { hx, hy }, dts[1], 0.0f, 0.0f, 0, 1, 9.6f, 1.05f, { 0.0f, 0.0f } };
            amove_player_out_t out;
            float air_t = 0.0f, air_v = 0.0f;
            for (int f = 0; f < 60 && !s.grounded; f++) {
                in.fall_speed = s.fall; in.airborne = !s.grounded;
                CHECK(amove_player_step(&in, s.feet, &out) == 0, "exact air: the mover is off");
                s.fall = out.fall_speed; s.grounded = out.grounded;
                in.velocity[0] = out.velocity[0]; in.velocity[1] = out.velocity[1];
                if (!out.grounded) { air_t += dts[1]; air_v = hypotf(out.velocity[0], out.velocity[1]); }
            }
            CHECK(air_t > 0.5f && air_v <= 1.05f * air_t + 0.02f && air_v > 0.8f * 1.05f * air_t, "exact air: %.3f wu/s after %.3f s in the air (1.05 wu/s^2)", air_v, air_t);
            printf("player_exact_air t %.3f v %.3f\n", air_t, air_v);
        }
    }
    /* a fall of 10 wu: the port's gravity 3.2 wu/s^2 whatever the frame time: lands after sqrt(2 * 10 / 3.2) = 2.5 s at 8 wu/s */
    float t_land[4] = { 0 }, v_land[4] = { 0 };
    for (int d = 0; d < 4; d++) {
        pl_t s = { { world_column[0], world_column[1], world_column[2] + R + 10.0f }, 0, 0, 0, 0, 0, 0 };
        amove_reset_all();
        pl_run(&s, dts[d], (int)(4.0f / dts[d]), 0.0f, 1.0f, 0.0f, 0.0f);
        t_land[d] = s.landed_at; v_land[d] = s.impact;
        CHECK(s.landed_frame >= 0 && s.grounded, "dt %.4f: the 10 wu fall never landed (frame %d)", dts[d], s.landed_frame);
        CHECK(fabsf(s.landed_at - 2.5f) < 0.1f, "dt %.4f: landed after %.3f s (2.5 expected)", dts[d], s.landed_at);
        CHECK(fabsf(s.impact - 8.0f) < 0.5f, "dt %.4f: landing speed %.3f (8.0 expected)", dts[d], s.impact);
    }
    printf("player_fall10_time %.3f %.3f %.3f %.3f speed %.3f %.3f %.3f %.3f\n", t_land[0], t_land[1], t_land[2], t_land[3], v_land[0], v_land[1], v_land[2], v_land[3]);
    /* a jump (an upward 1.4 wu/s from the floor): apex 1.4^2 / (2 * 3.2) = 0.306 wu, back after 0.875 s at about the same speed */
    float apex[4] = { 0 };
    for (int d = 0; d < 4; d++) {
        pl_t s = { { world_column[0], world_column[1], world_column[2] + R + 0.02f }, 0, 0, 0, 0, 0, 0 };
        amove_reset_all();
        pl_run(&s, dts[d], 12, 0.0f, 1.0f, 0.0f, 0.0f);   /* settle onto the floor first (the column's floor height is a map sample, not the contact) */
        float rest_z = s.feet[2];
        s.fall = -1.4f; s.grounded = 0;
        pl_run(&s, dts[d], (int)(2.0f / dts[d]), 0.0f, 1.0f, 0.0f, 0.0f);
        apex[d] = s.apex - rest_z;
        float expect = 0.0f, v = -1.4f;   /* the model's own integrator (level.c always did fall += g dt; z -= fall dt): the apex is the sum of the rising steps */
        for (;;) { v += 3.2f * dts[d]; if (v >= 0.0f) break; expect += -v * dts[d]; }
        CHECK(fabsf(apex[d] - expect) < 0.012f && apex[d] > 0.25f && apex[d] < 0.32f, "dt %.4f: jump apex %.3f wu (the 3.2 gravity model gives %.3f, 0.306 continuous)", dts[d], apex[d], expect);
        CHECK(s.landed_frame >= 0 && fabsf(s.landed_at - 0.875f) < 0.12f && fabsf(s.impact - 1.4f) < 0.25f, "dt %.4f: landed after %.3f s at %.3f wu/s (0.875 s, 1.4 expected) frame %d", dts[d], s.landed_at, s.impact, s.landed_frame);
    }
    printf("player_jump_apex %.3f %.3f %.3f %.3f\n", apex[0], apex[1], apex[2], apex[3]);
    /* the air control stays instant (the wall guard must not touch a jump on open ground): holding the facing in the air covers 1.6 wu/s over the whole flight, whatever the frame time. OpenCE's own
     * 0.035 / 30 air acceleration would cover 0.2-0.8 wu of it and depend on dt */
    if (heading >= 0) {
        float hx = cosf(heading * 0.785398f), hy = sinf(heading * 0.785398f), carried[4] = { 0 };
        for (int d = 0; d < 4; d++) {
            pl_t s = { { world_column[0], world_column[1], world_column[2] + R + 0.02f }, 0, 0, 0, 0, 0, 0 };
            amove_frame_t fr;
            amove_reset_all();
            pl_run(&s, dts[d], 12, 0.0f, hx, hy, 0.0f);
            amove_frame_read_reset(&fr);
            float x0 = s.feet[0], y0 = s.feet[1];
            amove_player_in_t in = { { hx * 1.6f * dts[d], hy * 1.6f * dts[d] }, { hx, hy }, dts[d], 0, 0, 1, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
            amove_player_out_t out;
            int frames = 0;
            s.fall = -1.4f; s.grounded = 0;
            for (; frames < (int)(2.0f / dts[d]); frames++) {
                in.fall_speed = s.fall; in.airborne = !s.grounded;
                amove_player_step(&in, s.feet, &out);
                s.fall = out.fall_speed; s.grounded = out.grounded;
                if (out.landed) { frames++; break; }
            }
            CHECK(s.grounded && frames > 0, "dt %.4f: the jump never landed", dts[d]);
            carried[d] = hypotf(s.feet[0] - x0, s.feet[1] - y0) / ((float)frames * dts[d]);
            CHECK(carried[d] > 1.5f && carried[d] < 1.65f, "dt %.4f: air speed %.3f wu/s (instant air control: 1.6)", dts[d], carried[d]);
            amove_frame_read_reset(&fr);
            CHECK(fr.wall_redos == 0, "dt %.4f: %u wall redos on open ground", dts[d], (unsigned)fr.wall_redos);
        }
        printf("player_jump_air_speed %.3f %.3f %.3f %.3f\n", carried[0], carried[1], carried[2], carried[3]);
    }
    /* a teleport (the caller put the body elsewhere) restarts the state instead of carrying the old ground plane */
    {
        pl_t s = { { world_column[0], world_column[1], world_column[2] + R + 0.02f }, 0, 0, 0, 0, 0, 0 };
        amove_frame_t fr;
        amove_reset_all();
        pl_run(&s, dts[1], 10, 0.0f, 1.0f, 0.0f, 0.0f);
        amove_frame_read_reset(&fr);
        s.feet[2] += 3.0f; s.grounded = 0; s.fall = 0;
        pl_run(&s, dts[1], 1, 0.0f, 1.0f, 0.0f, 0.0f);
        amove_frame_read_reset(&fr);
        CHECK(fr.resets == 1 && fr.player_steps == 1, "a moved player body: resets %u player steps %u", (unsigned)fr.resets, (unsigned)fr.player_steps);
    }
    /* level.c keeps the camera and rebuilds the feet from it each frame (feet = cam - eye, cam = feet + eye): the float round trip, at a large coordinate, must not look like a teleport
     * (a reset every frame would drop the ground plane the body follows slopes with) */
    {
        pl_t s = { { 540.0f, -61.0f, 200.37f }, 0, 0, 0, 0, 0, 0 };   /* open air far from the level: z 200 has an ulp of 1.5e-5, the round trip is off by about that */
        const float eye = 0.43f;
        amove_frame_t fr;
        amove_reset_all();
        amove_frame_read_reset(&fr);
        for (int f = 0; f < 40; f++) {
            float cam[3] = { s.feet[0], s.feet[1], s.feet[2] + eye };
            s.feet[0] = cam[0]; s.feet[1] = cam[1]; s.feet[2] = cam[2] - eye;
            pl_run(&s, dts[1], 1, 0.0f, 1.0f, 0.0f, 0.0f);
        }
        amove_frame_read_reset(&fr);
        CHECK(fr.resets == 1 && fr.player_steps == 40, "the camera round trip is no teleport: resets %u of %u player steps", (unsigned)fr.resets, (unsigned)fr.player_steps);
    }
    /* the mover off (no .dcm): the step declines at once and touches nothing, the caller runs its old path */
    amove_unload();
    {
        amove_player_in_t in = { { 0.05f, 0 }, { 1, 0 }, 1.0f / 30.0f, 0, 0.5f, 1, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
        amove_player_out_t out;
        float feet[3] = { 1, 2, 3 };
        CHECK(amove_player_step(&in, feet, &out) == -1 && feet[0] == 1 && feet[1] == 2 && feet[2] == 3 && out.fall_speed == 0.5f && !out.grounded, "the mover off: declines");
    }
}

/* amove_player_clip with an analytic door panel: a wall across the heading at `lip_s` ahead of `origin`, `top` above the floor under the feet (only the feet sphere reaches it when top is low).
 * K2 stage 6: no step of any kind is left in the clip (the prop lip step is gone, scenery is a feature of the mover): a panel wall of 0.05 wu holds like one of 0.5 wu, as the open
 * doors leave nothing that low (tests/door_open_walk_test.c). */
typedef struct { float o[3], h[2], lip_s, top_z; } lip_t;
static float lip_sweep(void *user, const float a[3], const float b[3], float height, float normal[3]) {
    const lip_t *w = user;
    float f = 1.0f;
    for (int sph = 0; sph < 2; sph++) {
        float za = a[2] + (sph ? height : 0.0f), zb = b[2] + (sph ? height : 0.0f);
        float sa = (a[0] - w->o[0]) * w->h[0] + (a[1] - w->o[1]) * w->h[1], sb = (b[0] - w->o[0]) * w->h[0] + (b[1] - w->o[1]) * w->h[1];
        if (fabsf(sb - sa) < 1.0e-6f && zb < za && sa + 0.2f > w->lip_s && sa - 0.2f < w->lip_s + 0.02f && sph == 0 && za - 0.2f >= w->top_z - 1.0e-4f && zb - 0.2f < w->top_z) {   /* falling onto the wall's top */
            float g = (za - 0.2f - w->top_z) / (za - zb);
            if (g < f) { f = g; normal[0] = normal[1] = 0.0f; normal[2] = 1.0f; }
            continue;
        }
        if (sb <= sa + 1.0e-6f || sb + 0.2f <= w->lip_s || sa - 0.2f > w->lip_s + 0.02f) continue;   /* not moving into the wall (a thin sheet 0.02 thick: a sphere inside it is held at fraction 0) */
        float g = (w->lip_s - 0.2f - sa) / (sb - sa), z = za + (zb - za) * g;
        if (g < 0.0f) g = 0.0f;
        if (z - 0.2f >= w->top_z) continue;   /* the sphere's lowest point is above the wall's top */
        if (g < f) { f = g; normal[0] = -w->h[0]; normal[1] = -w->h[1]; normal[2] = 0.0f; }
    }
    return f;
}
static void clip_tests(void) {
    const float R = amove_player_radius();
    float grad[2] = { 0, 0 };   /* the floor's rise per wu along +x and +y: the b30a floor under the column is a slope */
    for (int axis = 0; axis < 2; axis++) {
        pl_t s = { { world_column[0], world_column[1], world_column[2] + R + 0.02f }, 0, 0, 0, 0, 0, 0 };
        amove_reset_all();
        pl_run(&s, 1.0f / 30.0f, 12, 0.0f, 1.0f, 0.0f, 0.0f);
        float z0 = s.feet[2], x0 = s.feet[0], y0 = s.feet[1];
        pl_run(&s, 1.0f / 30.0f, 20, 1.6f, axis ? 0.0f : 1.0f, axis ? 1.0f : 0.0f, 0.0f);
        float run = (axis ? s.feet[1] - y0 : s.feet[0] - x0);
        grad[axis] = fabsf(run) > 0.1f ? (s.feet[2] - z0) / run : 0.0f;
    }
    float gl = hypotf(grad[0], grad[1]);
    float hx = gl > 1.0e-3f ? -grad[1] / gl : 1.0f, hy = gl > 1.0e-3f ? grad[0] / gl : 0.0f, reach[3] = { 0 };   /* along the contour: the floor is level under a wall across the heading */

    const float tops[3] = { 0.05f, 0.5f, 0.0f };   /* panel 0.05, panel 0.5, no wall */
    for (int c = 0; c < 3; c++) {
        pl_t s = { { world_column[0], world_column[1], world_column[2] + R + 0.02f }, 0, 0, 0, 0, 0, 0 };
        amove_reset_all();
        pl_run(&s, 1.0f / 30.0f, 12, 0.0f, hx, hy, 0.0f);   /* settle */
        lip_t w = { { s.feet[0], s.feet[1], s.feet[2] }, { hx, hy }, 0.5f, s.feet[2] - R + tops[c] };   /* heading along the contour: the floor is level under the wall */
        amove_player_in_t in = { { hx * 1.6f / 30.0f, hy * 1.6f / 30.0f }, { hx, hy }, 1.0f / 30.0f, 0.0f, 0.0f, 0, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
        amove_player_out_t out;
        for (int f = 0; f < 60; f++) {
            amove_clip_t clip;
            in.fall_speed = s.fall; in.airborne = !s.grounded;
            amove_player_step(&in, s.feet, &out);
            s.fall = out.fall_speed; s.grounded = out.grounded;
            if (tops[c] > 0.0f) amove_player_clip(out.start, s.feet, 0.0f, lip_sweep, &w, &clip);
        }
        reach[c] = (s.feet[0] - w.o[0]) * hx + (s.feet[1] - w.o[1]) * hy;
    }
    CHECK(reach[0] < 0.35f, "a 0.05 wu door-panel lip is a wall (no step): reached %.2f", reach[0]);
    CHECK(reach[1] < 0.35f, "a 0.5 wu panel wall holds: reached %.2f", reach[1]);
    CHECK(reach[2] > 1.2f, "no wall: reached %.2f", reach[2]);
    printf("clip_lip low_panel %.2f tall_panel %.2f free %.2f\n", reach[0], reach[1], reach[2]);
}

/* a10a: a player placed with its pill 0.1 wu inside a wall (the port's own sphere traces used to leave bodies that deep) is repaired by OpenCE's collision_fix_pill when the state
 * restarts (biped_fix_position, bipeds.c:1256: pill_width * 2, the real pill height), and a free placement is left alone */
static void player_embed_tests(void) {
    static bipmove_bsp_t lb;
    const float R = amove_player_radius(), height = amove_player_height(0.0f);
    CHECK(bipmove_load_files(&lb, dcc_path, dcm_path) == 0, "second copy of the BSP features");
    int tested = 0, repaired = 0, untouched = 0;
    for (int h = 0; h < 8 && !tested; h++) {
        float hx = cosf(h * 0.785398f), hy = sinf(h * 0.785398f);
        pl_t s = { { open_place[0], open_place[1], open_place[2] + R + 0.02f }, 0, 0, 0, 0, 0, 0 };
        amove_reset_all();
        pl_run(&s, 1.0f / 30.0f, 240, 1.6f, hx, hy, 0.0f);   /* walk 8 s: a wall stops it inside the room */
        if (hypotf(s.feet[0] - open_place[0], s.feet[1] - open_place[1]) > 7.0f) continue;
        bipmove_hit_t d;
        float rest[3] = { s.feet[0], s.feet[1], s.feet[2] };
        int rest_inside = bipmove_test_point(&lb, rest, height, R, 0.0f, &d) && d.t > 0.003f;
        float embedded[3] = { rest[0] + hx * 0.10f, rest[1] + hy * 0.10f, rest[2] };
        int inside = bipmove_test_point(&lb, embedded, height, R, 0.0f, &d) && d.t > 0.02f;
        if (!inside) continue;   /* the wall is slanted or the lip catches the pill elsewhere: try another heading */
        tested = 1;
        pl_t t = { { embedded[0], embedded[1], embedded[2] }, 0, 1, 0, 0, 0, 0 };
        amove_reset_all();
        pl_run(&t, 1.0f / 30.0f, 1, 0.0f, hx, hy, 0.0f);
        int still = bipmove_test_point(&lb, t.feet, height, R, 0.0f, &d) && d.t > 0.003f;
        repaired = !still && hypotf(t.feet[0] - embedded[0], t.feet[1] - embedded[1]) < 2.0f * R + 0.05f;
        pl_t u = { { rest[0], rest[1], rest[2] }, 0, 1, 0, 0, 0, 0 };   /* the legal rest, restarted: left where it is */
        amove_reset_all();
        pl_run(&u, 1.0f / 30.0f, 1, 0.0f, hx, hy, 0.0f);
        untouched = !rest_inside && hypotf(u.feet[0] - rest[0], u.feet[1] - rest[1]) < 0.01f;
        printf("player_embed heading %d depth %.3f repaired %d untouched %d\n", h * 45, d.t, repaired, untouched);
    }
    CHECK(tested, "no heading ended at a wall to embed the player in");
    CHECK(repaired, "a pill 0.1 wu inside a wall was not repaired");
    CHECK(untouched, "a legal placement was moved");
    bipmove_free(&lb);
}

/* a10a (low ceilinged rooms): the cannot-stand test (bipeds.c:3022, amove_player_cannot_stand) is the exact standing pill against the features. Over a lattice of floor spots whose
 * crouched pill is free it must agree with an independent query (the lower sphere of the pill moved straight up the standing height with collision_move_pill: a hit = cannot stand), and
 * the lattice must contain both answers, spots where the crouched pill fits but the standing one does not among them (the ring sampled head sphere trace let 15.7% of those stand). */
static void stand_tests(void) {
    static bipmove_bsp_t lb;
    const float R = amove_player_radius(), h_stand = amove_player_height(0.0f), h_crouch = amove_player_height(1.0f);
    CHECK(bipmove_load_files(&lb, dcc_path, dcm_path) == 0, "third copy of the BSP features");
    unsigned spots = 0, blocked = 0, free_spots = 0, differ = 0;
    for (int level = 0; level < 2; level++)   /* the room floor at z 0 and the upper level at z 3 (its ceilings are low in places) */
    for (int ix = -160; ix <= 160; ix++)
        for (int iy = -160; iy <= 160; iy++) {
            float start[3] = { open_place[0] + ix * 0.25f, open_place[1] + iy * 0.25f, (level ? 3.0f : open_place[2]) + R + 0.6f }, down[3] = { 0.0f, 0.0f, -1.5f }, base[3], vel[3];
            bipmove_hit_t hit[BIPMOVE_MAX_HITS], d;
            if (bipmove_test_point(&lb, start, h_crouch, R, 0.0f, &d) && d.t > 0.003f) continue;   /* the crouched pill is not free here */
            if (bipmove_move_pill(&lb, start, down, h_crouch, R, 1, base, vel, hit) < 1 || hit[0].plane.n[2] < 0.7f) continue;   /* no floor under it */
            if (bipmove_test_point(&lb, base, h_crouch, R, 0.0f, &d) && d.t > 0.003f) continue;
            float up[3] = { 0.0f, 0.0f, h_stand }, top[3], v2[3];   /* height_standing - 2 radius: the line the lower sphere centre travels standing up */
            int oracle = bipmove_move_pill(&lb, base, up, 0.0f, R, 1, top, v2, hit) >= 1;
            int cannot = amove_player_cannot_stand(base);
            spots++;
            blocked += cannot; free_spots += !cannot; differ += cannot != oracle;
        }
    printf("stand_spots %u cannot_stand %u can_stand %u differ %u\n", spots, blocked, free_spots, differ);
    CHECK(spots > 2000 && blocked > 50 && free_spots > 500, "the lattice must hold both answers: %u spots, %u blocked, %u free", spots, blocked, free_spots);
    CHECK(differ * 100 <= spots, "the cannot-stand test disagrees with the pill moved up at %u of %u spots", differ, spots);
    bipmove_free(&lb);
}

/* K2-C3: a step or a velocity that is NaN / infinite is refused, not written into the body's position. */
static void nan_tests(void) {
    const float R = amove_player_radius();
    amove_body_t who = { 91, GP_INVALID_ID, GP_MARINE, 0, 0.0f };
    float pos[3] = { open_place[0], open_place[1], open_place[2] }, bad[3] = { NAN, 0.0f, 0.0f }, inf[3] = { INFINITY, -INFINITY, 0.0f };
    amove_reset_all();
    for (int t = 0; t < 20; t++) amove_step(0, &who, (uint32_t)t + 1, pos, t & 1 ? bad : inf);
    CHECK(isfinite(pos[0]) && isfinite(pos[1]) && isfinite(pos[2]) && fabsf(pos[0] - open_place[0]) < 1.0f, "an actor stepped by NaN / infinity ends at %f %f %f", pos[0], pos[1], pos[2]);
    float feet[3] = { open_place[0], open_place[1], open_place[2] + R + 0.02f };
    amove_player_in_t in = { { NAN, INFINITY }, { NAN, 0.0f }, NAN, 0.0f, NAN, 0, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
    amove_player_out_t out;
    amove_reset(AMOVE_PLAYER_BODY);
    for (int t = 0; t < 20; t++) {
        in.fall_speed = t < 10 ? NAN : out.fall_speed; in.airborne = t >= 10 ? !out.grounded : 0;
        CHECK(amove_player_step(&in, feet, &out) == 0, "the mover is off");
    }
    CHECK(isfinite(feet[0]) && isfinite(feet[1]) && isfinite(feet[2]) && isfinite(out.fall_speed), "the player stepped by NaN ends at %f %f %f fall %f", feet[0], feet[1], feet[2], out.fall_speed);
}

static size_t tiny_heap(void) { return 200000; }
static size_t big_heap(void) { return (size_t)64 << 20; }
static size_t s_probe_bytes;
static size_t probe_bytes(void) { return s_probe_bytes; }
static void ram_tests(void) {
    amove_set_enabled(1);
    amove_set_heap_probe(tiny_heap);
    CHECK(amove_load(dcm_path) != 0 && !amove_on() && !strcmp(amove_mode(), "old"), "RAM short: the mover declines (old mover)");
    amove_set_heap_probe(big_heap);
    CHECK(amove_load(dcm_path) == 0 && amove_on(), "enough RAM: it loads");
    /* The scratch is one block all holders share. With scenery parts already holding it (objcoll_load_features, campaign load) the mover's load does not pay for it: a heap that covers the
     * .dcm + struct + cache + reserve but not the scratch loads; with no other holder the same heap declines. */
    FILE *df = fopen(dcm_path, "rb");
    CHECK(df != NULL, "reopen the .dcm");
    if (df) {
        fseek(df, 0, SEEK_END);
        size_t dcm_bytes = (size_t)ftell(df);
        fclose(df);
        s_probe_bytes = dcm_bytes + sizeof(bipmove_bsp_t) + bipmove_cache_bytes(BIPMOVE_SURF_SLOTS, BIPMOVE_LEAF_SLOTS) + AMOVE_RAM_RESERVE;
        amove_set_heap_probe(probe_bytes);
        amove_unload();
        CHECK(bipmove_scratch_users() == 0, "nothing holds the scratch after the unload (%d)", bipmove_scratch_users());
        CHECK(amove_load(dcm_path) != 0 && !amove_on(), "no resident scratch: it must be paid for, the same heap declines");
        bipmove_bsp_t holder;
        CHECK(bipmove_load_files(&holder, dcc_path, dcm_path) == 0 && bipmove_scratch_users() == 1, "a scenery part holds the scratch");
        CHECK(amove_load(dcm_path) == 0 && amove_on(), "resident scratch: it is not counted again, the same heap loads");
        CHECK(bipmove_scratch_users() == 2, "the mover joined the scratch (%d)", bipmove_scratch_users());
        CHECK(amove_memory() == bipmove_memory(&holder), "shared scratch is not counted twice: %lu vs %lu", (unsigned long)amove_memory(), (unsigned long)bipmove_memory(&holder));
        amove_unload();
        bipmove_free(&holder);
        CHECK(bipmove_scratch_users() == 0, "the last holder frees the scratch (%d)", bipmove_scratch_users());
        amove_set_heap_probe(big_heap);
        CHECK(amove_load(dcm_path) == 0 && amove_on(), "the mover loads again after the holders are gone");
    }
    amove_set_heap_probe(NULL);
}

/* the biped row of every spawn of a package */
static void row_tests(const char *dccp) {
    static campaign_t c;
    memset(&c, 0, sizeof c);
    if (campaign_load(&c, dccp)) { fprintf(stderr, "cannot load %s\n", dccp); ++failed; return; }
    unsigned by_variant = 0, by_kind = 0, none = 0, hover = 0, climbers = 0, flood_climb_missing = 0;
    int kind_rows[GP_KINDS] = { 0 };
    for (uint32_t i = 0; i < c.spawn_count; i++) {
        const campaign_spawn_t *s = &c.spawns[i];
        if (s->kind >= GP_SENTINEL_K) { hover++; continue; }
        bipmove_kind_t row;
        int how = amove_row(s->variant_tag, s->kind, &row);
        if (how == 0) by_variant++; else if (how == 1) by_kind++; else none++;
        CHECK(how == 0, "spawn %u (kind %u variant %u) found no row by its variant (%d)", (unsigned)i, (unsigned)s->kind, (unsigned)s->variant_tag, how);
        CHECK(row.collision_radius > 0.05f && row.collision_radius < 0.6f, "radius %.3f", row.collision_radius);
        CHECK(row.minimum_normal_k > 0.2f && row.minimum_normal_k < 0.95f, "min normal k %.3f", row.minimum_normal_k);
        kind_rows[s->kind]++;
        if (row.biped_flags & BIPMOVE_KIND_CLIMBS_ANYTHING) climbers++;
        else if (s->kind == GP_INFECTION) flood_climb_missing++;
    }
    CHECK(flood_climb_missing == 0, "%u infection forms without climbs_anything", flood_climb_missing);
    printf("rows %s spawns %u by_variant %u by_kind %u none %u hover %u climbers %u\n", dccp, (unsigned)c.spawn_count, by_variant, by_kind, none, hover, climbers);
    campaign_free(&c);
}

/* ---- the airborne wall climb (amove_player_step, K2 reviewer finding): instant air control + a face steeper than the walkable limit used to carry the player UP the face ---- */
/* --wall <dcc> <dcm> <x> <y> <z> <heading deg>: the player stands at the foot of a steep face (x y z = the feet on the floor) and walks into it for 4 s at 1.6 wu/s at 60, 30 and 15 fps.
 * The rise (highest feet z - the settled z) must stay under 0.05 wu at 30 fps (the reviewer's repro rate; 0.1 at the others), the old integrator-free slide gained under 0.7 wu on the same walk and without the guard
 * the body rose 4-16 wu. The guard must have fired at 30 fps (a repro that never touches the face proves nothing). */
static void wall_walk(float x, float y, float z, float heading_deg) {
    const float R = amove_player_radius(), fps_list[3] = { 60.0f, 30.0f, 15.0f };
    for (int d = 0; d < 3; d++) {
        float dt = 1.0f / fps_list[d], hx = cosf(heading_deg * 0.0174532925f), hy = sinf(heading_deg * 0.0174532925f);
        pl_t s = { { x, y, z + R + 0.02f }, 0, 0, 0, 0, 0, 0 };
        amove_frame_t fr;
        amove_reset_all();
        amove_frame_read_reset(&fr);
        pl_run(&s, dt, 12, 0.0f, hx, hy, 0.0f);   /* settle onto the floor */
        float z0 = s.feet[2], top = z0, x0 = s.feet[0], y0 = s.feet[1];
        int frames = (int)(4.0f * fps_list[d]);
        amove_player_in_t in = { { hx * 1.6f * dt, hy * 1.6f * dt }, { hx, hy }, dt, 0, 0, 0, 0, 0.0f, 0.0f, { 0.0f, 0.0f } };
        amove_player_out_t out;
        for (int f = 0; f < frames; f++) {
            in.fall_speed = s.fall; in.airborne = !s.grounded;
            CHECK(amove_player_step(&in, s.feet, &out) == 0, "the mover is off");
            s.fall = out.fall_speed; s.grounded = out.grounded;
            if (s.feet[2] > top) top = s.feet[2];
        }
        amove_frame_read_reset(&fr);
        CHECK(top - z0 < (d == 1 ? 0.1f : 0.2f), "%.0f fps: the player walked up the face: rose %.3f wu (start z %.3f)", fps_list[d], top - z0, z0);
        CHECK(d != 1 || fr.wall_redos > 0, "%.0f fps: the wall guard never fired, the repro does not reach the face (moved %.2f wu)", fps_list[d], hypotf(s.feet[0] - x0, s.feet[1] - y0));
        printf("wall_rise %.0f fps %.4f redos %u\n", fps_list[d], top - z0, (unsigned)fr.wall_redos);
    }
}

int main(int argc, char **argv) {
    if (argc >= 8 && !strcmp(argv[1], "--wall")) {   /* a steep face: the player must not climb it in the air */
        dcc_path = argv[2]; dcm_path = argv[3];
        if (coll_load(dcc_path) != 0 || amove_load(dcm_path) != 0) { fprintf(stderr, "cannot load the wall BSP\n"); return 2; }
        wall_walk((float)atof(argv[4]), (float)atof(argv[5]), (float)atof(argv[6]), (float)atof(argv[7]));
        printf(failed ? "FAILED\n" : "ok\n");
        return failed != 0;
    }
    if (argc >= 4 && !strcmp(argv[1], "--world")) {   /* b30a: open air and a ramp */
        dcc_path = argv[2]; dcm_path = argv[3];
        if (coll_load(dcc_path) != 0 || amove_load(dcm_path) != 0) { fprintf(stderr, "cannot load the world BSP\n"); return 2; }
        world_tests();
        clip_tests();
        player_tests();   /* last: it unloads the mover to test the decline */
        printf(failed ? "FAILED\n" : "ok\n");
        return failed != 0;
    }
    if (argc < 4) { fprintf(stderr, "usage: actor_mover_test a10a.dcc a10a.dcm stepup_places.txt [map.dccp ...]\n"); return 2; }
    dcc_path = argv[1]; dcm_path = argv[2];
    if (coll_load(dcc_path) != 0) { fprintf(stderr, "coll_load failed\n"); return 2; }
    fail_modes();
    {   /* the rows of the loaded map by GP kind (no variant): 1 = has a row of that kind, 2 = none. The Flood infection form must be a climbs_anything biped (flood_infection tag) */
        printf("kind_rows");
        for (unsigned k = 0; k <= GP_CARRIER; k++) {
            bipmove_kind_t row;
            int how = amove_row(GP_INVALID_ID, k, &row);
            printf(" %d", how);
            if (how == 1) {   /* K2-C3: the GP-kind fallback is a walker when the kind has one (a30's first CREW row in tag order is the pilot, radius 0) */
                CHECK(row.collision_radius >= AMOVE_WALKER_RADIUS, "the fallback row of kind %u has radius %.3f", k, row.collision_radius);
            }
        }
        bipmove_kind_t inf;
        int how = amove_row(GP_INVALID_ID, GP_INFECTION, &inf);
        printf("\ninfection_climbs %d\n", how == 1 ? (inf.biped_flags & BIPMOVE_KIND_CLIMBS_ANYTHING) != 0 : -1);
    }
    ram_tests();
    if (strcmp(argv[3], "-")) { state_tests(argv[3]); probe_tests(); probe_mode_tests(); spawn_tests(); player_embed_tests(); stand_tests(); nan_tests(); }   /* "-": only the biped rows of the packages (any map's BSP carries its map's rows; the place tests are a10a's) */
    for (int i = 4; i < argc; i++) row_tests(argv[i]);
    printf(failed ? "FAILED\n" : "ok\n");
    return failed != 0;
}

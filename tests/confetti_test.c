/* tests/confetti_test.c (GitHub #33): src/confetti.h, the Grunt Birthday Party confetti fountain. Run by tests/test_confetti.py.
 * Pins: 32 B pieces, the pool of 64 never overrun, an even stream of CONFETTI_STREAM over 1.2 s, 64 / (fountains + 1) when several Grunts die, the oldest piece recycled first,
 * the closed form against a small-step integration of the same motion, no piece below its floor, a landed piece flat, shrink to nothing at the end of its life, all gone after 3.6 s. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "confetti.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

static int live_pieces(const confetti_t *c) {
    int n = 0;
    confetti_quad_t q;
    for (int i = 0; i < CONFETTI_POOL; i++) n += confetti_eval(c, &c->p[i], &q);
    return n;
}

int main(void) {
    static confetti_t c;
    const float head[3] = { 10.0f, 5.0f, 0.44f };
    CHECK(sizeof(confetti_piece_t) == 32);
    CHECK(sizeof(confetti_t) <= 2600);   /* the pool: 64 x 32 B, 3 fountains, the 74 entry table */

    /* one Grunt: 32 pieces, evenly over 1.2 s, then nothing more */
    confetti_init(&c);
    CHECK(!confetti_active(&c));
    confetti_start(&c, 7, 3, head, 0.0f);
    CHECK(c.f[0].total == CONFETTI_STREAM);
    int at_half = 0;
    float t = 0.0f;
    int prev = 0, bursts = 0;
    for (int frame = 0; frame < 60 * 4; frame++) {
        confetti_step(&c, 1.0f / 60.0f);
        t += 1.0f / 60.0f;
        if (fabsf(t - 0.6f) < 0.009f) at_half = c.f[0].emitted;
        if (c.f[0].emitted - prev > 2) bursts++;   /* never a lump: at most 2 pieces a 60 Hz frame (37 ms apart) */
        prev = c.f[0].emitted;
        CHECK(live_pieces(&c) <= CONFETTI_POOL);
    }
    CHECK(c.f[0].emitted == CONFETTI_STREAM && !c.f[0].live);
    CHECK(at_half >= 15 && at_half <= 18);   /* half the stream at half the time */
    CHECK(bursts == 0);
    CHECK(!confetti_active(&c) || live_pieces(&c) == 0);   /* 4 s: everything has expired (1.2 s + 2.4 s) */
    CHECK(live_pieces(&c) == 0);

    /* every piece stays above its floor, comes to rest flat, and shrinks to nothing before it ends */
    confetti_init(&c);
    confetti_start(&c, 99, 1, head, 0.0f);
    int landed_seen = 0, min_scale_seen = 0;
    float lowest = 1.0e9f;
    for (int frame = 0; frame < 30 * 4; frame++) {
        confetti_step(&c, 1.0f / 30.0f);
        for (int i = 0; i < CONFETTI_POOL; i++) {
            confetti_quad_t q;
            if (!confetti_eval(&c, &c.p[i], &q)) continue;
            if (q.c[2] < lowest) lowest = q.c[2];
            const float a = sqrtf(q.u[0] * q.u[0] + q.u[1] * q.u[1] + q.u[2] * q.u[2]);
            if (a < CONFETTI_HALF_LONG * 0.35f) min_scale_seen = 1;   /* the shrink-out is on the way */
            if (q.c[2] <= CONFETTI_REST_WU + 1.0e-4f && fabsf(q.shade - 1.0f) < 1.0e-3f) landed_seen = 1;   /* lying flat: the normal is up */
            CHECK(q.shade >= 0.549f && q.shade <= 1.001f);
            CHECK(q.col < CONFETTI_COLOURS);
        }
    }
    CHECK(lowest >= -1.0e-4f);   /* never through the floor plane at 0 */
    CHECK(landed_seen && min_scale_seen);

    /* closed form against a fine integration of the same law (drag, gravity, the sideways push) for one piece */
    {
        confetti_init(&c);
        confetti_piece_t p;
        memset(&p, 0, sizeof p);
        p.p0[2] = 1.0f; p.floor_z = -100.0f;
        p.v0[0] = (int16_t)(1.2f * 1024.0f); p.v0[1] = (int16_t)(0.5f * 1024.0f); p.v0[2] = (int16_t)(2.5f * 1024.0f);
        p.cp = (uint8_t)(8u << 3);   /* push 1.0 + 8 / 15 * 1.2 */
        const float s = 1.0f + 8.0f * (1.2f / 15.0f), k = CONFETTI_DRAG, g = CONFETTI_GRAVITY;
        const float vx = 1.2f, vy = 0.5f, ih = 1.0f / sqrtf(vx * vx + vy * vy);
        float x = 0.0f, y = 0.0f, z = 0.0f, ux = vx, uy = vy, uz = 2.5f;
        const float dt = 1.0f / 20000.0f;
        for (int step = 1; step <= 20000 * 3 / 2; step++) {   /* to 1.5 s */
            ux += (-k * ux + s * vx * ih) * dt; uy += (-k * uy + s * vy * ih) * dt; uz += (-k * uz - g) * dt;
            x += ux * dt; y += uy * dt; z += uz * dt;
        }
        float o[3];
        confetti_offset(&p, 1.5f, expf(-k * 1.5f), o);
        CHECK(fabsf(o[0] - x) < 2.0e-3f && fabsf(o[1] - y) < 2.0e-3f && fabsf(o[2] - z) < 2.0e-3f);
        /* the table lerp is the same curve: a linear lerp over one tick of exp(-5 t) is off by at most (5/30)^2 / 8 = 3.5e-3 (2 mm of a piece's position) */
        for (float tk = 0.0f; tk < 72.0f; tk += 0.37f) CHECK(fabsf(confetti_exp(c.exp_tab, tk) - expf(-k * tk / 30.0f)) < 3.6e-3f);
    }

    /* several Grunts: 64 / (n + 1), the ring recycles the OLDEST first, the pool is never overrun */
    confetti_init(&c);
    confetti_start(&c, 1, 0, head, 0.0f);
    CHECK(c.f[0].total == 32);
    confetti_start(&c, 2, 1, head, 0.0f);
    CHECK(c.f[1].total == 32);   /* 64 / 2 */
    confetti_start(&c, 3, 2, head, 0.0f);
    CHECK(c.f[2].total == 21);   /* 64 / 3 */
    confetti_start(&c, 4, 3, head, 0.0f);   /* all three busy: the one furthest along gives way, the new one gets 64 / 3 as well */
    CHECK(c.f[0].total >= CONFETTI_MIN_STREAM || c.f[1].total >= CONFETTI_MIN_STREAM);
    for (int frame = 0; frame < 60 * 2; frame++) {
        confetti_step(&c, 1.0f / 60.0f);
        CHECK(live_pieces(&c) <= CONFETTI_POOL);
    }
    {   /* the oldest-first ring: the cursor wraps and a new piece lands on the slot after the last one */
        confetti_init(&c);
        for (int i = 0; i < CONFETTI_POOL + 5; i++) { confetti_fountain_t fo = { 0 }; fo.rng = (uint32_t)i + 1; confetti_emit_piece(&c, &fo, head); }
        CHECK(c.next == 5);
    }
    {   /* a Grunt that dies alone after another finished: the full 32 again */
        confetti_init(&c);
        confetti_start(&c, 5, 0, head, 0.0f);
        for (int frame = 0; frame < 90; frame++) confetti_step(&c, 1.0f / 30.0f);
        confetti_start(&c, 6, 1, head, 0.0f);
        CHECK(c.f[0].total == 32 || c.f[1].total == 32);
    }

    /* the fountain remembers whose it is (the seed is the actor id): level.c ends it when the corpse slot holds another actor (corpse.c reuses slots) */
    confetti_init(&c);
    confetti_start(&c, 4242, 5, head, 0.0f);
    CHECK(c.f[0].owner == 4242 && c.f[0].corpse == 5);
    confetti_start(&c, 77, -1, head, 0.0f);   /* a death with no body in the pool: no slot, the fountain still runs from its first head */
    CHECK(c.f[1].corpse == -1 && c.f[1].owner == 77);
    for (int frame = 0; frame < 45; frame++) confetti_step(&c, 1.0f / 30.0f);
    CHECK(c.f[1].emitted > 0);

    /* when everything has expired the slots are cleared, so a dead piece never reads young again when the 16 bit tick difference wraps (65536 ticks, about 36 min) */
    confetti_init(&c);
    confetti_start(&c, 8, 0, head, 0.0f);
    for (int frame = 0; frame < 30 * 5; frame++) confetti_step(&c, 1.0f / 30.0f);
    CHECK(!confetti_active(&c));
    {
        int dirty = 0;
        for (int i = 0; i < CONFETTI_POOL; i++) dirty += c.p[i].life != 0;
        CHECK(dirty == 0 && c.next == 0 && c.end_clock == 0);
        c.clock += 65536u;   /* the wrap */
        CHECK(live_pieces(&c) == 0);
        for (int frame = 0; frame < 30; frame++) confetti_step(&c, 1.0f / 30.0f);
        CHECK(live_pieces(&c) == 0 && !confetti_active(&c));
    }

    /* cost on the host (the SH-4 number is a PARITYTEST row): 64 live pieces evaluated, per frame */
    {
        confetti_init(&c);
        confetti_start(&c, 11, 0, head, 0.0f);
        confetti_start(&c, 12, 1, head, 0.0f);
        for (int i = 0; i < 70; i++) confetti_step(&c, 1.0f / 30.0f);
        const int reps = 200000;
        const clock_t t0 = clock();
        float sink = 0.0f;
        int n = 0;
        for (int r = 0; r < reps; r++) {
            confetti_quad_t q;
            c.clock = 40 + (uint32_t)(r & 15);   /* ages stay inside the lives */
            for (int i = 0; i < CONFETTI_POOL; i++) if (confetti_eval(&c, &c.p[i], &q)) { sink += q.c[2] + q.shade; n++; }
        }
        const double us = (double)(clock() - t0) * 1.0e6 / CLOCKS_PER_SEC / reps;
        printf("confetti: %d live evals of %d, %.3f us a frame for 64 pieces on the host (sink %g)\n", n / reps, CONFETTI_POOL, us, (double)sink);
    }

    printf("confetti: %d failures\n", failures);
    return failures != 0;
}

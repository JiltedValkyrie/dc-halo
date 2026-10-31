/* tests/framefar_test: the FRAME FAR controller (src/framefar.h): step 0 = the FP hands' armour detail (first down, last up, her ruling 2026-10-29), then
 * one character a step with dwell, furthest first, arms last down / first up, sticky set by
 * character key (no clamp to the ones seen, prune after 5 s unseen, forget / keep_listed for gone characters), restore only with headroom > cost + 1.5 ms,
 * back-off, a zero struct safe without framefar_reset, and a replay of a jittery a50-like frame-time trace against the old wall-time rule (level.c before perf-T). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "framefar.h"
#include "dyndist.h"

#define CHECK(c, msg) do { if (!(c)) { printf("framefar_test: FAIL %s (line %d)\n", msg, __LINE__); exit(1); } } while (0)
#define DT (1.0f / 30.0f)

static int hands_pass = 1;   /* run / next_change: the hands' armour pass would be drawn (framefar_step hands_drawn) */
static void see(framefar_t *f, unsigned count, unsigned cost_us) {   /* ids 1..count in view, id k at distance k (k = count the furthest) */
    for (unsigned k = 1; k <= count; k++) framefar_note(f, k, (float)(k * k), cost_us);
}
static float run(framefar_t *f, unsigned count, unsigned cost_us, float ms, float seconds, int arms, int may) {   /* returns the seconds to the first change, or -1 */
    float first = -1.0f;
    for (float t = 0; t < seconds; t += DT) {
        see(f, count, cost_us);
        if (framefar_step(f, ms, DT, arms, hands_pass, may) && first < 0) first = t;
    }
    return first;
}
static float next_change(framefar_t *f, unsigned count, float ms, int arms) {   /* steps frame by frame to the next change: its seconds, or -1 within 2 s */
    for (float t = DT; t < 2.0f; t += DT) {
        see(f, count, 1000);
        if (framefar_step(f, ms, DT, arms, hands_pass, 1)) return t;
    }
    return -1.0f;
}

/* ---- the old rule, as level.c had it (wall time between opaque passes, +2 a slow frame, -1 after 15 fast frames, re-ranked and clamped every frame) ---- */
typedef struct { unsigned n, calm; int arms_low; } old_t;
static void old_step(old_t *o, float wall_ms, unsigned seen, int arms) {
    if (!arms) o->arms_low = 0;
    if (o->n > seen) o->n = seen;
    if (wall_ms > 34.0f) { if (o->n >= seen && arms) o->arms_low = 1; else o->n += 2; o->calm = 0; }
    else if (wall_ms < 30.0f && (o->n || o->arms_low) && ++o->calm >= 15u) { if (o->arms_low) o->arms_low = 0; else o->n--; o->calm = 0; }
    if (o->n > seen) o->n = seen;
}

static uint32_t rng = 12345u;
static float frand(void) { rng = rng * 1664525u + 1013904223u; return (float)(rng >> 8) / 16777216.0f; }   /* 0..1 */

#define CHARS 12
#define NEAR_MS 1.4f
#define FAR_MS 0.35f
#define VBLANK_MS 33.37f
/* One replay: 60 s of an a50-like crowd at 30 CAP. AI / gameplay work jitters +-1.5 ms a frame with a 4 ms spike now and then; the characters' distances
 * wobble (rank swaps) and one is hidden for a frame now and then. mode 0 = old rule (input wall time), 1 = framefar.h (input work). Returns state flips
 * (a character drawn in both frames that changed near <-> far, plus the arms); *missed = frames over one vblank. base_ms: the rest of the frame's work. */
static unsigned replay(int mode, float base_ms, unsigned *missed) {
    rng = 777u;
    framefar_t f; framefar_reset(&f);
    old_t o = { 0, 0, 0 };
    int prev_state[CHARS + 1], prev_arms = 0;
    for (int k = 0; k <= CHARS; k++) prev_state[k] = -1;
    float last_work = 30.0f, pre_prev = 0.0f;
    unsigned flips = 0, miss = 0;
    for (int frame = 0; frame < 1800; frame++) {
        const float pre = (frand() - 0.5f) * 3.0f + (frand() < 0.02f ? 4.0f : 0.0f);   /* AI noise this frame */
        int vis[CHARS + 1];
        float d2[CHARS + 1];
        unsigned seen = 0;
        for (int k = 1; k <= CHARS; k++) {
            vis[k] = frand() >= 0.03f;
            const float d = 10.0f + (float)k * 2.0f + (frand() - 0.5f) * 3.0f;
            d2[k] = d * d;
            if (vis[k]) seen++;
        }
        /* the controller step (last frame's work / wall time) */
        const unsigned slots = last_work <= VBLANK_MS ? 1u : 2u;
        const float wall = (float)slots * VBLANK_MS + (slots == 1u ? pre - pre_prev : 0.0f);
        int state[CHARS + 1];
        if (mode == 0) {
            old_step(&o, wall, seen, 1);
            /* the n furthest seen */
            for (int k = 1; k <= CHARS; k++) {
                unsigned further = 0;
                for (int j = 1; j <= CHARS; j++) if (vis[j] && j != k && d2[j] > d2[k]) further++;
                state[k] = vis[k] ? (further < o.n) : -1;
            }
        } else {
            framefar_step(&f, last_work, wall * 0.001f, 1, 1, 1);
            for (int k = 1; k <= CHARS; k++) state[k] = vis[k] ? framefar_in(&f, (unsigned)k) : -1;
        }
        const int arms = mode == 0 ? o.arms_low : f.arms_low;
        float work = base_ms + pre + (arms ? 0.0f : 0.3f);
        for (int k = 1; k <= CHARS; k++) {
            if (!vis[k]) continue;
            work += state[k] ? FAR_MS : NEAR_MS;
            if (mode == 1) framefar_note(&f, (unsigned)k, d2[k], (unsigned)((NEAR_MS - FAR_MS) * 1000.0f));
            if (prev_state[k] >= 0 && prev_state[k] != state[k]) flips++;
        }
        if (arms != prev_arms) flips++;
        prev_arms = arms;
        for (int k = 1; k <= CHARS; k++) if (state[k] >= 0) prev_state[k] = state[k];
        if (work > VBLANK_MS) miss++;
        last_work = work;
        pre_prev = pre;
    }
    *missed = miss;
    return flips;
}

int main(void) {
    framefar_t f;

    /* down: step 0 the hand detail, then one character a step, the furthest first, a dwell between steps, the arms last; then saturated */
    framefar_reset(&f);
    const float t0 = run(&f, 5, 1000, 36.0f, 0.2f, 1, 1);
    CHECK(t0 < 0 && f.n == 0 && !f.hands_shed, "no drop before 0.25 s over");
    run(&f, 5, 1000, 36.0f, 0.1f, 1, 1);
    CHECK(f.hands_shed && f.n == 0 && !f.arms_low && f.flips == 1u, "step 0: the first slow decision sheds the hand detail, no character far");
    CHECK(!f.sat, "hand detail shed, characters still near: not saturated");
    float gap = next_change(&f, 5, 36.0f, 1);
    CHECK(gap >= FF_DWELL_S - 0.1f && f.n == 1 && framefar_in(&f, 5) && f.hands_shed, "the first character only on a later decision (a dwell after the hand step) = the furthest");
    gap = next_change(&f, 5, 36.0f, 1);
    CHECK(gap >= FF_DWELL_S - 0.01f && f.n == 2 && framefar_in(&f, 4), "dwell, then the second = the next furthest");
    CHECK(!f.arms_low && !f.sat, "arms wait while a character is near");
    for (int k = 0; k < 3; k++) next_change(&f, 5, 36.0f, 1);
    CHECK(f.n == 5 && !f.arms_low, "every character far before the arms");
    next_change(&f, 5, 36.0f, 1);
    CHECK(f.arms_low && f.sat && f.hands_shed && f.flips == 7u, "the arms last, then saturated (hand detail + 5 characters + arms)");

    /* sticky: an unseen character keeps its far state (no clamp to the ones seen); pruned only after 5 s unseen */
    for (float t = 0; t < 2.0f; t += DT) { see(&f, 2, 1000); framefar_step(&f, 30.5f, DT, 1, 1, 0); }
    CHECK(f.n == 5 && framefar_in(&f, 5), "unseen characters stay far for now");
    for (float t = 0; t < 3.5f; t += DT) { see(&f, 2, 1000); framefar_step(&f, 30.5f, DT, 1, 1, 0); }
    CHECK(f.n == 2 && framefar_in(&f, 1) && framefar_in(&f, 2), "pruned after 5 s unseen, the seen ones kept");

    /* up: the arms first, then the nearest far one; each needs 4 s of room */
    const float tu = run(&f, 2, 1000, 20.0f, 6.0f, 1, 1);
    CHECK(tu > 3.9f && tu < 4.5f && !f.arms_low && f.n == 2, "the arms back first, after 4 s");
    run(&f, 2, 1000, 20.0f, 4.5f, 1, 1);
    CHECK(f.n == 1 && framefar_in(&f, 2) && !framefar_in(&f, 1), "then the nearest far character");
    CHECK(f.hands_shed, "hand detail held while a character is far");
    run(&f, 2, 1000, 20.0f, 4.5f, 1, 1);
    CHECK(f.n == 0 && f.hands_shed, "the last character back; the hand detail still waits");
    run(&f, 2, 1000, 20.0f, 4.5f, 1, 1);
    CHECK(f.n == 0 && !f.arms_low && !f.hands_shed, "the hand detail back LAST");

    /* the gate: no restore while dyndist_s1_may_recover says no */
    framefar_reset(&f);
    run(&f, 3, 1000, 36.0f, 0.65f, 0, 1);
    CHECK(f.n == 1 && f.hands_shed, "the hand detail, then one far");
    run(&f, 3, 1000, 15.0f, 30.0f, 0, 0);
    CHECK(f.n == 1 && f.hands_shed, "held while the one budget's later stages are down");

    /* PIN: a restore never happens while headroom (30 ms - EMA) <= its cost + 1.5 ms */
    for (float cost = 0.0f; cost <= 8.0f; cost += 0.5f)
        for (float ema = 18.0f; ema <= FF_SLOW_MS; ema += 0.25f) {   /* over FF_SLOW_MS it drops instead */
            framefar_reset(&f);
            f.hands_shed = 1;   /* step 0 taken: this pin is about the characters */
            run(&f, 2, (unsigned)(cost * 1000.0f), 36.0f, 0.3f, 0, 1);
            f.ema_ms = ema;   /* settled at the test value (the EMA lag would drop a second one) */
            CHECK(f.n == 1, "seeded one far");
            const int fits = FF_BUDGET_MS - ema > cost + FF_MARGIN_MS;
            run(&f, 2, (unsigned)(cost * 1000.0f), ema, 30.0f, 0, 1);
            if (!fits) CHECK(f.n == 1, "never restored when headroom < cost + 1.5 ms");
            else CHECK(f.n == 0, "restored when the headroom covers the cost");
        }
    /* PIN: the hand detail too, with its own cost (FF_HANDS_TRIS x FF_US_PER_VERT, a model number): never back without headroom > cost + 1.5 ms */
    for (float ema = 18.0f; ema <= FF_SLOW_MS; ema += 0.25f) {
        framefar_reset(&f);
        run(&f, 0, 0, 36.0f, 0.3f, 0, 1);
        f.ema_ms = ema;
        CHECK(f.hands_shed && f.n == 0, "seeded: hand detail shed");
        const int fits = FF_BUDGET_MS - ema > (float)FF_HANDS_COST_US * 0.001f + FF_MARGIN_MS;
        run(&f, 0, 0, ema, 30.0f, 0, 1);
        if (!fits) CHECK(f.hands_shed, "hand detail never back when headroom < its cost + 1.5 ms");
        else CHECK(!f.hands_shed, "hand detail back when the headroom covers its cost");
    }
    CHECK(FF_HANDS_COST_US > 1500u && FF_HANDS_COST_US < 2000u, "990 tris x 1.75 us: about 1.7 ms");

    /* the arms too, with their own cost */
    framefar_reset(&f);
    f.arms_cost_us = 3000;
    run(&f, 0, 0, 36.0f, 0.65f, 1, 1);
    CHECK(f.arms_low && f.hands_shed && f.sat, "hand detail first, then the arms low with nobody in view: saturated");
    run(&f, 0, 0, 26.0f, 30.0f, 1, 1);   /* headroom 4 ms < 3 + 1.5 */
    CHECK(f.arms_low && f.hands_shed, "arms held: headroom under their cost + 1.5 ms");
    run(&f, 0, 0, 25.0f, 5.0f, 1, 1);    /* headroom 5 ms > 4.5 */
    CHECK(!f.arms_low && f.hands_shed, "arms back with room; the hand detail after them");
    run(&f, 0, 0, 25.0f, 4.5f, 1, 1);
    CHECK(!f.hands_shed, "then the hand detail");
    run(&f, 0, 0, 36.0f, 0.4f, 0, 1);
    CHECK(!f.arms_low, "hidden arms never count as dropped");

    /* back-off: a drop within 8 s of a restore doubles the wait (to 16 s at most); 30 s without a drop gives 4 s back */
    framefar_reset(&f);
    f.hands_shed = 1;   /* step 0 taken: the characters' back-off */
    run(&f, 3, 1000, 36.0f, 0.4f, 0, 1);
    run(&f, 3, 1000, 20.0f, 4.5f, 0, 1);
    CHECK(f.n == 0, "restored");
    run(&f, 3, 1000, 36.0f, 0.8f, 0, 1);   /* the EMA climbs from 20 ms: over 31 after about 0.4 s, the drop 0.25 s later */
    CHECK(f.n == 1 && f.need_s == 8.0f, "drop right after a restore: wait 8 s");
    CHECK(run(&f, 3, 1000, 20.0f, 7.5f, 0, 1) < 0 && f.n == 1, "no restore before 8 s");
    run(&f, 3, 1000, 20.0f, 1.0f, 0, 1);
    CHECK(f.n == 0, "restore after 8 s");
    run(&f, 3, 1000, 36.0f, 0.8f, 0, 1);
    run(&f, 3, 1000, 20.0f, 16.5f, 0, 1);
    run(&f, 3, 1000, 36.0f, 0.8f, 0, 1);
    CHECK(f.need_s == 16.0f, "capped at 16 s");
    run(&f, 3, 1000, 30.0f, 31.0f, 0, 1);   /* the dead band: no drop for 30 s */
    CHECK(f.need_s == 4.0f, "30 s calm: back to 4 s");

    /* hitches: a frame over 100 ms is skipped (no EMA, no aging) */
    framefar_reset(&f);
    run(&f, 3, 1000, 20.0f, 1.0f, 0, 1);
    const float ema = f.ema_ms;
    see(&f, 3, 1000);
    framefar_step(&f, 400.0f, 0.4f, 0, 1, 1);
    CHECK(f.ema_ms == ema && f.seen_n == 0, "hitch frame skipped, notes consumed");
    /* notes from two passes count once */
    framefar_note(&f, 9, 1.0f, 100); framefar_note(&f, 9, 1.0f, 100);
    CHECK(f.seen_n == 1, "a second pass notes the same character once");

    /* a zero struct (level.c's static ff_ctl when DYNAMIC is on from the start, never reset): sustained 40 ms work drops the characters and the arms and
     * never gives one back (before the lazy prime: need_s 0 restored every dwell, 75 flips in 20 s) */
    {
        framefar_t z;
        memset(&z, 0, sizeof(z));
        unsigned restores = 0;
        for (float t = 0; t < 20.0f; t += DT) {
            see(&z, 3, 1000);
            const unsigned before = z.n; const int arms_before = z.arms_low, hands_before = z.hands_shed;
            framefar_step(&z, 40.0f, DT, 1, 1, 1);
            if (z.n < before || (arms_before && !z.arms_low) || (hands_before && !z.hands_shed)) restores++;
        }
        CHECK(z.ready && z.need_s >= FF_UP_S, "a zero struct is primed on its first step");
        CHECK(z.flips <= 5u, "zero struct under sustained load: few flips (the hand detail + 3 characters + the arms)");
        CHECK(restores == 0u, "zero struct: never a restore without headroom");
        CHECK(z.n == 3 && z.arms_low && z.hands_shed && z.sat, "zero struct: everything dropped, saturated");
    }

    /* forget / keep_listed: a gone character's key leaves the set at once (a reused actor row or body slot never inherits a far state) */
    framefar_reset(&f);
    run(&f, 4, 1000, 36.0f, 1.45f, 0, 1);
    CHECK(f.n == 4 && f.hands_shed, "the hand detail, then four far");
    framefar_forget(&f, 3);
    CHECK(f.n == 3 && !framefar_in(&f, 3), "forget drops that key only");
    framefar_forget(&f, 99);
    CHECK(f.n == 3, "forget of a key not in the set: no change");
    CHECK(f.hands_shed, "forget drops a character key, never the hand step");
    {
        const uint16_t live[1] = { 4 };
        framefar_keep_listed(&f, 2, live, 1);   /* keys >= 2 must be listed: 2 goes, 4 stays, 1 (a static key) is kept */
        CHECK(f.n == 2 && framefar_in(&f, 1) && framefar_in(&f, 4) && !framefar_in(&f, 2), "keep_listed drops the unlisted dynamic keys only");
        framefar_keep_listed(&f, 2, live, 0);
        CHECK(f.n == 1 && framefar_in(&f, 1), "keep_listed with none listed: every dynamic key goes");
    }

    /* PIN (mutation: hands_up without f->n == 0): a far character out of view (unseen < FF_PRUNE_S) still holds the hand detail, whatever the headroom */
    framefar_reset(&f);
    run(&f, 1, 1000, 36.0f, 0.65f, 0, 1);
    CHECK(f.hands_shed && f.n == 1, "seeded: hand detail shed, one far");
    run(&f, 0, 0, 20.0f, 4.8f, 0, 1);   /* nobody in view, 10 ms of headroom for 4.8 s: the hand step's FF_UP_S is long past */
    CHECK(f.n == 1 && f.hands_shed, "a far character unseen < 5 s: the hand detail stays shed");
    run(&f, 0, 0, 20.0f, 4.5f, 0, 1);   /* pruned at 5 s, then the hand detail's own wait */
    CHECK(f.n == 0 && !f.hands_shed, "once the far set is empty the hand detail comes back");

    /* the hands' armour pass not drawn (ARMOUR DETAIL off, arms hidden, no detail map: hands_drawn 0): no step 0, no dwell for it, the characters first;
     * saturation does not wait on it; no restore step for it */
    hands_pass = 0;
    framefar_reset(&f);
    run(&f, 3, 1000, 36.0f, 0.3f, 1, 1);
    CHECK(f.n == 1 && framefar_in(&f, 3) && f.flips == 1u, "no pass: the first slow decision takes the furthest character");
    CHECK(f.hands_shed, "no pass: hands_shed follows the far set (off if the pass comes back now)");
    run(&f, 3, 1000, 36.0f, 0.8f, 1, 1);
    CHECK(f.n == 3 && f.arms_low && f.sat && f.flips == 4u, "no pass: 3 characters + the arms, saturated, no step 0");
    run(&f, 3, 1000, 20.0f, 18.0f, 1, 1);
    CHECK(f.n == 0 && !f.arms_low && !f.hands_shed && f.flips == 8u, "no pass: the arms and 3 characters back, no restore step for the hand detail");
    framefar_reset(&f);
    framefar_step(&f, 20.0f, DT, 0, 0, 1);
    CHECK(f.sat && !f.hands_shed, "no pass, no arms, nobody in view: saturated at once (S2 not held back by step 0)");
    framefar_reset(&f);
    framefar_step(&f, 20.0f, DT, 0, 1, 1);
    CHECK(!f.sat, "the pass drawn: not saturated until step 0 is taken");
    framefar_reset(&f);
    run(&f, 3, 1000, 36.0f, 0.3f, 0, 1);   /* no pass: one far */
    hands_pass = 1;
    f.ema_ms = 30.5f;   /* settled in the dead band */
    run(&f, 3, 1000, 30.5f, 2.0f, 0, 0);   /* the pass comes back (zoom out) with a character far; dead band, held */
    CHECK(f.n == 1 && f.hands_shed, "the pass back while a character is far: the hand detail stays shed (first down, last up kept)");

    /* level.c's wiring (frame_far_frame + dd_frame): DYNAMIC off resets the controller every frame and never sheds; on, the hand step reaches dyndist_s1_active
     * whether or not DRAW DISTANCE is DYNAMIC (dd_ctl is only given S1's inputs then) */
    {
        dyndist_t d;
        dyndist_reset(&d);
        for (int dyn = 0; dyn < 2; dyn++) {
            framefar_reset(&f);
            int ever = 0;
            for (float t = 0; t < 3.0f; t += DT) {
                if (!dyn) framefar_reset(&f);   /* frame_far_frame with frame_far_on 0: frame_far_level_reset, nothing stepped */
                else { see(&f, 3, 1000); framefar_step(&f, 40.0f, DT, 1, 1, 1); }
                dyndist_stages(&d, dyn, f.sat, 0, 0);
                dyndist_s1_shed(&d, f.hands_shed);
                ever |= dyndist_s1_active(&d);
            }
            if (!dyn) CHECK(!ever && !f.hands_shed && f.flips == 0u, "DYNAMIC off: the hand detail is never shed");
            else CHECK(ever && dyndist_s1_active(&d), "DYNAMIC on, slow: the hand detail shed (dyndist_s1_active)");
        }
        /* frame_far_hands_live 0 (FIREFIGHT / OUTPOST, paused, a cutscene, the gallery): the shed is not reported, the pass draws; live again: shed again */
        CHECK(f.hands_shed, "seeded: shed");
        int live = 0;
        dyndist_s1_shed(&d, f.hands_shed && live);
        CHECK(!dyndist_s1_active(&d), "not campaign play: the shed is cleared");
        live = 1;
        dyndist_s1_shed(&d, f.hands_shed && live);
        CHECK(dyndist_s1_active(&d), "campaign play again: shed");
        dyndist_stages(&d, 0, 0, 0, 0);
        CHECK(!dyndist_s1_active(&d), "OBJECT DETAIL not DYNAMIC (s1_on 0): never active");
    }

    /* the replay: jittery AI work at 30 CAP; the new rule flips at least 10x less, at the price of a few more missed vblanks (about 1-2% of frames:
     * it holds characters near until the work EMA is over FF_SLOW_MS and restores only with FF_MARGIN_MS spare) */
    unsigned miss_old, miss_new;
    for (int heavy = 0; heavy < 2; heavy++) {   /* a50-like (all near about 31 ms) and a heavier crowd (all near about 35 ms) */
        const float base_ms = heavy ? 18.0f : 14.0f;
        const unsigned flips_old = replay(0, base_ms, &miss_old), flips_new = replay(1, base_ms, &miss_new);
        printf("replay 60 s, rest %.0f ms: old rule %u flips, %u missed; framefar.h %u flips, %u missed\n", base_ms, flips_old, miss_old, flips_new, miss_new);
        CHECK(flips_old > 100u, "the old rule pops (the bug reproduces)");
        CHECK(flips_new * 10u < flips_old, "at least 10x fewer flips");
        CHECK(flips_new <= 60u, "at most about one change a second");
        CHECK(miss_new < 1800u / 10u, "under 10% missed vblanks");
        CHECK(miss_new <= 1800u / 50u, "the trade-off stays about 1-2% of frames (framefar.h, docs/archive/graphics/CULLING.md)");
    }

    printf("framefar_test: ok\n");
    return 0;
}

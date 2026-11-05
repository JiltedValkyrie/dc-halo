/* Host test for src/vmu_cortana.h:  gcc -std=c11 -Wall -Wextra -Isrc tests/vmu_cortana_test.c -o build/vmu-cortana-test */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "vmu_cortana.h"

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

enum { SCREEN_ID = 5 };   /* any id: the note helper only stores it */
int main(void) {
    CHECK(sizeof(vmu_cortana_frames[0]) == 48 * 32 / 8);          /* one LCD: 192 bytes a frame */
    CHECK(sizeof(vmu_cortana_frames) == (size_t)VMU_CORTANA_FRAME_COUNT * 192);
    CHECK(VMU_CORTANA_FRAME_COUNT <= 20 && ((uintptr_t)vmu_cortana_frames[0] % 4) == 0);   /* tiny, and aligned for vmu_draw_lcd_rotated */
    for (int f = 0; f < VMU_CORTANA_FRAME_COUNT; f++) {
        int lit = 0;
        for (int i = 0; i < 192; i++) for (int b = 0; b < 8; b++) lit += (vmu_cortana_frames[f][i] >> b) & 1;
        CHECK(lit > 120 && lit < 48 * 32 - 300);                  /* neither blank nor black */
        for (int g = 0; g < f; g++) CHECK(memcmp(vmu_cortana_frames[f], vmu_cortana_frames[g], 192));   /* every frame is its own picture */
    }
    for (int a = 0; a < CORTANA_ACT_COUNT; a++) {
        CHECK(cortana_seq[a].count > 0 && cortana_seq[a].count <= CORTANA_SEQ_MAX);
        for (int i = 0; i < cortana_seq[a].count; i++) CHECK(cortana_seq[a].step[i].frame < VMU_CORTANA_FRAME_COUNT && cortana_seq[a].step[i].ms >= 50);
        CHECK(cortana_seq_ms(a) < 5000);
        for (int i = 0; i < cortana_seq[a].count; i++) CHECK(cortana_seq[a].step[i].ms >= VMU_ANIM_MS);   /* no step shorter than the game's tick */
        if (a == CORTANA_ACT_SWIRL)
            for (int i = 0; i < cortana_seq[a].count; i++) CHECK(cortana_seq[a].step[i].ms > CORTANA_TICK_WORST_MS);   /* longer than the worst real gap */
        /* A sampler ticking every VMU_ANIM_MS, at any phase, sees every frame of the action. */
        for (unsigned phase = 0; phase < VMU_ANIM_MS; phase++) {
            int hit[VMU_CORTANA_FRAME_COUNT] = { 0 };
            for (unsigned t = phase; t < cortana_seq_ms(a); t += VMU_ANIM_MS) {
                unsigned r = t;
                for (int i = 0; i < cortana_seq[a].count; i++) { if (r < cortana_seq[a].step[i].ms) { hit[cortana_seq[a].step[i].frame] = 1; break; } r -= cortana_seq[a].step[i].ms; }
            }
            for (int i = 0; i < cortana_seq[a].count; i++) {
                if (i == 0 && phase > 0) continue;   /* a late first tick can start inside the first step: its frame comes back later or is idle */
                CHECK(hit[cortana_seq[a].step[i].frame]);
            }
        }
    }
    /* Run ten simulated minutes at 100 ms: every frame shows, the gaps between actions stay 2 to 6 s, blinks most of the time, every other action now and then. */
    vmu_cortana_t s;
    memset(&s, 0, sizeof(s));
    int seen[VMU_CORTANA_FRAME_COUNT] = { 0 }, changes = 0, prev = -1, actions = 0, last_act = -1, count[CORTANA_ACT_COUNT] = { 0 };
    uint32_t prev_end = 0, shortest_gap = 1u << 30, longest_gap = 0;
    for (uint32_t t = 5000; t < 5000 + 600000; t += 100) {
        int f = vmu_cortana_frame(&s, t);
        CHECK(f >= 0 && f < VMU_CORTANA_FRAME_COUNT);
        seen[f] = 1;
        if (f != prev) changes++;
        prev = f;
        if (s.action >= 0 && (s.action != last_act || s.start_ms != prev_end - cortana_seq_ms(last_act))) {   /* a new action began */
            if (prev_end) { uint32_t g = s.start_ms - prev_end; if (g < shortest_gap) shortest_gap = g; if (g > longest_gap) longest_gap = g; }
            CHECK(s.action == CORTANA_ACT_BLINK || s.action != last_act);   /* a special never comes twice running */
            count[s.action]++;
            last_act = s.action;
            prev_end = s.start_ms + cortana_seq_ms(s.action);
            actions++;
        }
    }
    for (int f = 0; f < VMU_CORTANA_FRAME_COUNT; f++) CHECK(seen[f]);
    CHECK(actions > 100 && shortest_gap >= CORTANA_GAP_MIN_MS && longest_gap < CORTANA_GAP_MIN_MS + CORTANA_GAP_SPAN_MS);   /* a gap of 2 to 6 s between actions */
    CHECK(changes > 100 && changes < 6000);                      /* it animates, but does not flicker every call */
    /* The same time gives the same frame, and a long clock jump does not stick. */
    CHECK(count[CORTANA_ACT_BLINK] * 2 > actions);                 /* she mostly blinks */
    for (int a = 1; a < CORTANA_ACT_COUNT; a++) CHECK(count[a] >= 1 && count[a] * 4 < actions);   /* the others are rare but do come */
    CHECK(vmu_cortana_frame(&s, 700000) == vmu_cortana_frame(&s, 700000));
    int f = vmu_cortana_frame(&s, 100000000u);
    CHECK(f >= 0 && f < VMU_CORTANA_FRAME_COUNT);
    /* The state machine itself, ticked like level.c does (every VMU_ANIM_MS) at three phases: every swirl and settle frame shows. */
    static const unsigned phases[3] = { 0, 37, VMU_ANIM_MS - 1 };
    for (int p = 0; p < 3; p++) {
        vmu_cortana_t m;
        memset(&m, 0, sizeof(m));
        int shown[VMU_CORTANA_FRAME_COUNT] = { 0 };
        for (uint32_t t = 1000 + phases[p]; t < 1000 + 600000; t += VMU_ANIM_MS) shown[vmu_cortana_frame(&m, t)] = 1;
        for (int i = 0; i < cortana_seq[CORTANA_ACT_SWIRL].count; i++) CHECK(shown[cortana_seq[CORTANA_ACT_SWIRL].step[i].frame]);
    }
    /* Jittered ticks, as the game really has them (VMU_ANIM_MS plus a frame of 0 to 50 ms): every swirl and settle step is seen, over several seeds and start phases. */
    for (uint32_t seed = 1; seed <= 8; seed++) {
        vmu_cortana_t m;
        memset(&m, 0, sizeof(m));
        uint32_t rng = seed * 2246822519u, t = 1000 + seed * 13;
        int shown[VMU_CORTANA_FRAME_COUNT] = { 0 };
        for (; t < 1000 + 1200000; ) {
            shown[vmu_cortana_frame(&m, t)] = 1;
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            t += VMU_ANIM_MS + rng % 51;
        }
        for (int i = 0; i < cortana_seq[CORTANA_ACT_SWIRL].count; i++) CHECK(shown[cortana_seq[CORTANA_ACT_SWIRL].step[i].frame]);
        /* every single swirl, not just one of them: walk the sequence alone with random start phases */
        for (int run = 0; run < 300; run++) {
            int hit[VMU_CORTANA_FRAME_COUNT] = { 0 };
            unsigned total = cortana_seq_ms(CORTANA_ACT_SWIRL), at = 0;
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            at = rng % VMU_ANIM_MS;
            for (;;) {
                unsigned r = at;
                if (r >= total) break;
                for (int i = 0; i < cortana_seq[CORTANA_ACT_SWIRL].count; i++) { if (r < cortana_seq[CORTANA_ACT_SWIRL].step[i].ms) { hit[cortana_seq[CORTANA_ACT_SWIRL].step[i].frame] = 1; break; } r -= cortana_seq[CORTANA_ACT_SWIRL].step[i].ms; }
                rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
                at += VMU_ANIM_MS + rng % 51;
            }
            /* the steps after the first tick: each must have been hit (the first step is hit only if the start tick falls in it, which it does since at < 160) */
            for (int i = 0; i < cortana_seq[CORTANA_ACT_SWIRL].count; i++) CHECK(hit[cortana_seq[CORTANA_ACT_SWIRL].step[i].frame]);
        }
    }
    /* A write the maple layer drops (frame busy) is not noted, so the same frame is written again on the next call. */
    {
        int showing = -1, showing_frame = -1, lcd = -1, writes = 0, fails_left = 3;
        for (int step = 0; step < 6; step++) {
            int fr = 7;
            if (showing == SCREEN_ID && showing_frame == fr) continue;   /* the same skip test vmu_screens_show uses */
            int ok = fails_left > 0 ? (fails_left--, 0) : 1;
            if (ok) { lcd = fr; writes++; }
            vmu_lcd_note(ok, &showing, &showing_frame, SCREEN_ID, fr);
        }
        CHECK(lcd == 7 && writes == 1 && showing_frame == 7);   /* three drops, then one write, then nothing more */
    }
    printf("vmu_cortana_test: ok (%d frames, %d actions, gaps %u..%u ms)\n", VMU_CORTANA_FRAME_COUNT, actions, (unsigned)shortest_gap, (unsigned)longest_gap);
    return 0;
}

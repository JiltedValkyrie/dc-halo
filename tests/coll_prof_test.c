/* Host test for src/coll_prof.h: the Collision page's accounts. Context charging (exclusive, nested parts), the entity table (hash, overflow, top five), the 120 frame window
 * (average, worst frame, entries a frame), a NULL account leaving phys_split exactly as before, and the cost of counting (printed, bounded). */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "coll_prof.h"

cp_ctx_t cp_ctx = { CW_OTHER, CP_ENT_NONE };
static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static cp_t cp;
static phys_split_t sp;

static void fresh(void) {
    memset(&cp, 0, sizeof(cp));
    memset(&sp, 0, sizeof(sp));
    phys_split_reset(&sp, 0);
    cp_ctx.who = CW_OTHER; cp_ctx.ent = CP_ENT_NONE;
}

static void charging(void) {
    fresh();
    const unsigned marine = CW_ACTOR0 + 1, grunt = CW_ACTOR0 + 2;
    /* a marine's walk step 1000..1300 with a hit scan trace nested at 1100..1150 (the shot's context while it runs) */
    CP_SET(marine, 3);
    unsigned outer = cp_phys_enter(&cp, &sp, PS_WALK, 1000);
    CHECK(outer == PS_OUT);
    CP_SET(CW_SHOT, 3);
    unsigned inner = cp_phys_enter(&cp, &sp, PS_TRACE, 1100);
    CHECK(inner == PS_WALK);
    cp_phys_enter(&cp, &sp, inner, 1150);
    cp_phys_enter(&cp, &sp, outer, 1300);                   /* the caller set the shot's context before the nested trace: the walk keeps its own owner */
    CHECK(cp.cell_us[marine][PS_WALK] == 150 + 100);        /* 100 before the trace (charged when it began) and 150 after */
    CHECK(cp.cell_us[CW_SHOT][PS_TRACE] == 50);
    CHECK(cp.cell_calls[marine][PS_WALK] == 1 && cp.cell_calls[CW_SHOT][PS_TRACE] == 1);   /* the return into the walk is not an entry */
    CHECK(cp.who_frame[marine] == 250 && cp.who_frame[CW_SHOT] == 50);
    CHECK(cp.part_frame[PS_WALK] == 250 && cp.part_frame[PS_TRACE] == 50 && cp.total_frame == 300);
    /* the phys_split numbers are the ones it gives alone */
    CHECK(sp.us[PS_WALK] == 250 && sp.us[PS_TRACE] == 50);
    /* the entity table: slot 3 owns all 300 us, in two kinds */
    cp_ent_t *e = cp_ents_find(&cp.ents, 3);
    CHECK(e && e->frame == 300 && e->calls == 2);          /* its walk and its shot */
    /* the outside is never charged, an out of range part is the outside */
    cp_phys_enter(&cp, &sp, PS_PARTS + 4, 2000);
    cp_phys_enter(&cp, &sp, PS_OUT, 5000);
    CHECK(cp.total_frame == 300);
    /* a context past the table reads as other */
    CP_SET(200, CP_ENT_NONE);
    cp_phys_enter(&cp, &sp, PS_SIGHT, 6000);
    cp_phys_enter(&cp, &sp, PS_OUT, 6040);
    CHECK(cp.cell_us[CW_OTHER][PS_SIGHT] == 40);
    /* no entity: nothing in the table for it */
    const unsigned n_before = cp.ents.n;
    CP_SET(grunt, CP_ENT_NONE);
    cp_phys_enter(&cp, &sp, PS_PROBE, 7000);
    cp_phys_enter(&cp, &sp, PS_OUT, 7100);
    CHECK(cp.ents.n == n_before && cp.cell_us[grunt][PS_PROBE] == 100);
}

static void null_account(void) {
    phys_split_t a, b;
    memset(&a, 0, sizeof(a)); memset(&b, 0, sizeof(b));
    phys_split_reset(&a, 0); phys_split_reset(&b, 0);
    static cp_t c2;
    memset(&c2, 0, sizeof(c2));
    unsigned seq[][2] = { { PS_WALK, 10 }, { PS_TRACE, 20 }, { PS_WALK, 35 }, { PS_PROBE, 40 }, { PS_OUT, 90 }, { PS_SIGHT, 100 }, { PS_OUT, 130 } };
    for (unsigned i = 0; i < sizeof(seq) / sizeof(seq[0]); i++) {
        unsigned ra = cp_phys_enter(NULL, &a, seq[i][0], seq[i][1]), rb = cp_phys_enter(&c2, &b, seq[i][0], seq[i][1]);
        CHECK(ra == rb);
    }
    CHECK(!memcmp(&a, &b, sizeof(a)));   /* the counting never touches phys_split */
}

static void ents_table(void) {
    static cp_ents_t t;
    memset(&t, 0, sizeof(t));
    for (unsigned f = 0; f < 10; f++) {
        for (unsigned k = 1; k <= 8; k++) cp_ents_add(&t, k, k * 100u + (k == 5 && f == 3 ? 5000u : 0u), 1, k);
        cp_ents_frame_end(&t);
    }
    CHECK(t.n == 8 && t.dropped == 0 && t.frames == 10);
    for (unsigned f = 10; f < CP_WINDOW; f++) {
        for (unsigned k = 1; k <= 8; k++) cp_ents_add(&t, k, k * 100u, 1, k);
        cp_ents_frame_end(&t);
    }
    CHECK(t.frames == 0 && t.pub_frames == CP_WINDOW && t.top_n == CP_TOP);
    CHECK(t.top[0].key == 8 && t.top[0].avg_us == 800 && t.top[0].calls_x10 == 10 && t.top[0].aux == 80);   /* 1 entry a frame = 1.0; aux 8 a frame = 80 in tenths */
    CHECK(t.top[1].key == 7 && t.top[2].key == 6 && t.top[3].key == 5 && t.top[4].key == 4);
    CHECK(t.top[3].avg_us == 500 + 5000 / 120 && t.top[3].max_us == 5500);       /* entity 5's one 5000 us spike: 541 on average, 5500 worst frame */
    /* the window restarted */
    CHECK(t.n == 0 && t.frames == 0);
    /* a full table refuses new keys (counted), keeps the old ones counting */
    for (unsigned k = 0; k < CP_ENT_CAP + 20; k++) cp_ents_add(&t, 1000 + k, 10, 1, 0);
    CHECK(t.n == CP_ENT_CAP && t.dropped == 20);
    cp_ents_add(&t, 1000, 10, 1, 0);
    CHECK(cp_ents_find(&t, 1000)->frame == 20);
}

static void window(void) {
    fresh();
    const unsigned marine = CW_ACTOR0 + 1;
    for (unsigned f = 0; f < CP_WINDOW; f++) {
        const uint64_t base = 1000000u + (uint64_t)f * 20000u;
        CP_SET(marine, 2);
        cp_phys_enter(&cp, &sp, PS_WALK, base);
        cp_phys_enter(&cp, &sp, PS_OUT, base + (f == 7 ? 4000u : 1000u));   /* 1000 us a frame, 4000 on frame 7 */
        CP_SET(CW_PROJ, CP_ENT_PROJ0 + 4);
        cp_phys_enter(&cp, &sp, PS_TRACE, base + 5000u);
        cp_phys_enter(&cp, &sp, PS_OUT, base + 5500u);
        cp_frame_end(&cp);
    }
    CHECK(cp.valid && cp.out.frames == CP_WINDOW);
    CHECK(cp.out.avg_us[marine] == (119u * 1000u + 4000u) / 120u);   /* 1025 */
    CHECK(cp.out.max_us[marine] == 4000 && cp.out.max_us[CW_PROJ] == 500);
    CHECK(cp.out.calls_x10[marine] == 10 && cp.out.calls_x10[CW_PROJ] == 10);        /* one entry a frame = 1.0 */
    CHECK(cp.out.part_avg_us[PS_WALK] == 1025 && cp.out.part_avg_us[PS_TRACE] == 500);
    CHECK(cp.out.total_avg_us == 1525 && cp.out.total_max_us == 4500);
    CHECK(cp.out.cell_n == 2 && cp.out.cell[0].who == marine && cp.out.cell[0].part == PS_WALK && cp.out.cell[1].who == CW_PROJ);
    CHECK(cp.ents.top_n == 2 && cp.ents.top[0].key == 2 && cp.ents.top[1].key == (unsigned)(CP_ENT_PROJ0 + 4));
    CHECK(cp.ents.top[0].max_us == 4000 && cp.ents.top[0].calls_x10 == 10);
    CHECK(cp.out.ops_per_frame == 4);                                                  /* two charges and two entries a frame */
    /* the window started again */
    CHECK(cp.total_sum == 0 && cp.ents.n == 0 && cp.ents.frames == 0 && cp.cell_us[marine][PS_WALK] == 0);
}

static void names(void) {
    CHECK(!strcmp(cp_who_name(CW_PLAYER), "player"));
    CHECK(!strcmp(cp_who_name(CW_ACTOR0), "crew") && !strcmp(cp_who_name(CW_ACTOR0 + CP_ACTOR_KINDS - 1), "monitor"));
    CHECK(!strcmp(cp_who_name(CW_PROJ), "projectiles") && !strcmp(cp_who_name(CW_SETTLE), "gravity (settle)") && !strcmp(cp_who_name(CW_SHOT), "shots (hit scan)"));
    CHECK(!strcmp(cp_who_name(CW_OTHER), "other / unset") && !strcmp(cp_who_name(CW_WHO), "?"));
    for (unsigned w = 0; w < CW_WHO; w++) CHECK(w == CW_ACTOR0 || cp_who_name(w)[0]);
    CHECK(!strcmp(cp_part_name(PS_WALK), "walk step") && !strcmp(cp_part_name(PS_PARTS), "?"));
    CHECK(sizeof(cp_t) < 8192);   /* resident only while the tab is up (heap): 5.5 KB here, 7.9 KB with the page's rows */
}

/* The cost of counting, on the host: ns per cp_phys_enter against phys_split_enter alone. The console is slower by some factor; the page measures its own on the console. */
static void cost(void) {
    fresh();
    CP_SET(CW_ACTOR0 + 2, 5);
    enum { N = 2000000 };
    clock_t t0 = clock();
    uint64_t now = 0;
    for (unsigned i = 0; i < N; i++) { now += 7; phys_split_enter(&sp, (i & 1) ? PS_OUT : PS_WALK, now); }
    clock_t t1 = clock();
    for (unsigned i = 0; i < N; i++) { now += 7; cp_ctx.ent = (int16_t)(i >> 5 & 31); cp_phys_enter(&cp, &sp, (i & 1) ? PS_OUT : PS_WALK, now); if ((i & 4095u) == 0) cp_frame_end(&cp); }
    clock_t t2 = clock();
    const double base = (double)(t1 - t0) * 1.0e9 / CLOCKS_PER_SEC / N, with = (double)(t2 - t1) * 1.0e9 / CLOCKS_PER_SEC / N;
    printf("coll_prof_test: host cost phys_split_enter %.1f ns, with the Collision page counting %.1f ns (+%.1f ns an enter)\n", base, with, with - base);
    CHECK(with - base < 600.0);   /* very generous: the point is that it is nanoseconds, a frame has a few hundred enters */
}

int main(void) {
    charging();
    null_account();
    ents_table();
    window();
    names();
    cost();
    if (failures) { printf("coll_prof_test: %d failure(s)\n", failures); return 1; }
    printf("coll_prof_test: ok\n");
    return 0;
}

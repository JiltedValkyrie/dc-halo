/* Host test of src/hero512.h (the cutscene-only 512 px Chief / Cortana base maps' policy). Built by tests/test_hero512.py. */
#include <stdio.h>

#include "hero512.h"
#include "texcap.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

int main(void) {
    const size_t bytes = 89u * 1024u;
    /* scope: cutscene and not Performance */
    CHECK(hero512_scope(0, 1) && !hero512_scope(1, 1) && !hero512_scope(0, 0) && !hero512_scope(1, 0), "scope");
    /* the global cap and the Performance cap are untouched (the 512 maps are their own pak entries, never capped by texcap) */
    CHECK(TEXCAP_MAX_SIDE == 256 && TEXCAP_SIDE == 128, "texcap constants");
    for (int perf = 0; perf < 2; perf++)
        for (int scope = TEXCAP_SCOPE_NONE; scope <= TEXCAP_SCOPE_LANDSCAPE; scope++)
            CHECK(texcap_limit(perf, scope) == (perf && scope != TEXCAP_SCOPE_NONE ? 128u : 256u), "limit %d %d", perf, scope);

    hero512_t s = { 0, 0 };
    /* far away: nothing */
    CHECK(!hero512_step(&s, 3.0f, 1u << 20, bytes, HERO512_RESERVE_CINEMA), "far stays out");
    /* at 1.2 wu (inside FAR, outside NEAR): still out */
    CHECK(!hero512_step(&s, 1.2f, 1u << 20, bytes, HERO512_RESERVE_CINEMA), "between near and far stays out");
    /* near but no room: out; with room (bytes + reserve exactly): in */
    CHECK(!hero512_step(&s, 0.8f, bytes + HERO512_RESERVE_CINEMA - 1, bytes, HERO512_RESERVE_CINEMA), "no room");
    CHECK(hero512_step(&s, 0.8f, bytes + HERO512_RESERVE_CINEMA, bytes, HERO512_RESERVE_CINEMA), "room");
    /* the in-level cutscene reserve is larger */
    hero512_t t = { 0, 0 };
    CHECK(!hero512_step(&t, 0.5f, bytes + HERO512_RESERVE_LEVEL - 1, bytes, HERO512_RESERVE_LEVEL), "level reserve");
    CHECK(hero512_step(&t, 0.5f, bytes + HERO512_RESERVE_LEVEL, bytes, HERO512_RESERVE_LEVEL), "level room");
    /* hysteresis: resident stays between 1 and 1.5 wu, however long */
    for (int i = 0; i < 100; i++) CHECK(hero512_step(&s, 1.4f, 0, bytes, HERO512_RESERVE_CINEMA), "stays at 1.4 (%d)", i);
    /* beyond 1.5 wu: leaves only after HERO512_FAR_FRAMES in a row */
    for (int i = 0; i < HERO512_FAR_FRAMES - 1; i++) CHECK(hero512_step(&s, 2.0f, 0, bytes, HERO512_RESERVE_CINEMA), "still resident %d", i);
    CHECK(!hero512_step(&s, 2.0f, 0, bytes, HERO512_RESERVE_CINEMA), "left after %d frames", HERO512_FAR_FRAMES);
    /* a close frame in between resets the count */
    s.resident = 1; s.far_frames = 0;
    for (int i = 0; i < HERO512_FAR_FRAMES - 1; i++) hero512_step(&s, 2.0f, 0, bytes, HERO512_RESERVE_CINEMA);
    CHECK(hero512_step(&s, 1.0f, 0, bytes, HERO512_RESERVE_CINEMA) && s.far_frames == 0, "a near frame resets");
    for (int i = 0; i < HERO512_FAR_FRAMES - 1; i++) CHECK(hero512_step(&s, 2.0f, 0, bytes, HERO512_RESERVE_CINEMA), "still resident after reset %d", i);
    /* not drawn at all (negative): leaves after the same count, and never comes in */
    s.resident = 1; s.far_frames = 0;
    for (int i = 0; i < HERO512_FAR_FRAMES - 1; i++) hero512_step(&s, -1.0f, 0, bytes, HERO512_RESERVE_CINEMA);
    CHECK(!hero512_step(&s, -1.0f, 0, bytes, HERO512_RESERVE_CINEMA), "unseen leaves");
    CHECK(!hero512_step(&s, -1.0f, 1u << 20, bytes, HERO512_RESERVE_CINEMA), "unseen never enters");
    /* the 255 frame counter saturates */
    s.resident = 0; s.far_frames = 254;
    hero512_step(&s, -1.0f, 0, bytes, HERO512_RESERVE_CINEMA);
    CHECK(s.far_frames <= 255, "counter");

    if (failures) return 1;
    printf("hero512_test: ok\n");
    return 0;
}

/* Host test of src/hero512.h (the cutscene-only 512 px base maps of every character: the size switch, the twin side and bytes, the budget and the order). Built by tests/test_hero512.py. */
#include <stdio.h>

#include "hero512.h"
#include "texcap.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

int main(void) {
    /* scope: cutscene and not Performance */
    CHECK(hero512_scope(0, 1) && !hero512_scope(1, 1) && !hero512_scope(0, 0) && !hero512_scope(1, 0), "scope");
    /* the global cap and the Performance cap are untouched (the twins are their own pak entries, never capped by texcap) */
    CHECK(TEXCAP_MAX_SIDE == 256 && TEXCAP_SIDE == 128, "texcap constants");
    for (int perf = 0; perf < 2; perf++)
        for (int scope = TEXCAP_SCOPE_NONE; scope <= TEXCAP_SCOPE_LANDSCAPE; scope++)
            CHECK(texcap_limit(perf, scope) == (perf && scope != TEXCAP_SCOPE_NONE ? 128u : 256u), "limit %d %d", perf, scope);

    /* THE switch: the size rule per character, quality (the texture cap) and ladder step */
    for (int c = HERO_CHIEF1; c <= HERO_LEAD; c++)
        for (int cap = 0; cap < 2; cap++)
            for (int step = 0; step < 3; step++) {
                const unsigned want = (c == HERO_CHIEF2 || c == HERO_OTHER || cap || step >= HERO512_LADDER_TIGHT) ? 0u : 512u;   /* settings diet: the main characters only */
                CHECK(hero_base_tex_size(c, cap, step) == want, "hero_base_tex_size(%d, %d, %d) = %u, want %u", c, cap, step, hero_base_tex_size(c, cap, step), want);
            }
    CHECK(hero_base_tex_size(HERO_CHIEF2, 0, 0) == 0, "the Halo 2 Chief stays at his 256 map");
    CHECK(hero_base_tex_size(HERO_LEAD, 0, 0) == 512 && hero_base_tex_size(HERO_CHIEF1, 0, 0) == 512 && hero_base_tex_size(HERO_CORTANA, 0, 0) == 512, "the main characters: 512 on Balanced");
    CHECK(hero_base_tex_size(HERO_OTHER, 0, 0) == 0, "settings diet (her order 2026-11-15): every other character keeps its gameplay map (256 px at most)");

    /* the twin's side: never more pixels than the original */
    CHECK(hero512_twin_side(512, 512) == 512 && hero512_twin_side(1024, 1024) == 512, "512 square, capped at 512");
    CHECK(hero512_twin_side(512, 256) == 256 && hero512_twin_side(256, 512) == 256 && hero512_twin_side(256, 256) == 256, "half and quarter areas: 256");
    CHECK(hero512_twin_side(128, 128) == 128 && hero512_twin_side(128, 256) == 128 && hero512_twin_side(128, 64) == 64 && hero512_twin_side(64, 64) == 64, "smaller originals");
    CHECK(hero512_twin_side(8, 8) == 0 && hero512_twin_side(0, 512) == 0, "under 16: none");
    for (unsigned w = 16; w <= 1024; w <<= 1)
        for (unsigned h = 16; h <= 1024; h <<= 1) {
            const unsigned s = hero512_twin_side(w, h);
            CHECK(s * s <= w * h && s <= 512 && (s == 512 || (2 * s) * (2 * s) > w * h), "side %u for %ux%u", s, w, h);
        }

    /* the bytes of a VQ map with its chain (the pak's own numbers: the Chief's 512 and 256 maps and a 128 actor map) */
    CHECK(hero512_twin_bytes(512) == 89430u && hero512_twin_bytes(256) == 23894u && hero512_twin_bytes(128) == 7510u, "bytes %u %u %u",
          hero512_twin_bytes(512), hero512_twin_bytes(256), hero512_twin_bytes(128));

    /* the budget: each map only if it fits, with the reserve kept; the pool shrinks as maps are taken */
    hero512_budget_t b = { 3u * 89430u + HERO512_RESERVE_CINEMA, HERO512_RESERVE_CINEMA, 5, 0 };
    unsigned taken = 0;
    for (int i = 0; i < 5; i++)
        if (hero512_fits(&b, 89430u)) { hero512_admit(&b, 89430u); taken++; }
    CHECK(taken == 3 && b.loaded == 3 && b.free_vram == HERO512_RESERVE_CINEMA, "three of five fit (%u, free %zu)", taken, b.free_vram);
    CHECK(!hero512_fits(&b, 1u), "nothing fits on the reserve");
    hero512_budget_t c = { 89430u + HERO512_RESERVE_LEVEL - 1u, HERO512_RESERVE_LEVEL, 1, 0 };
    CHECK(!hero512_fits(&c, 89430u), "one byte short: lowered");
    c.free_vram++;
    CHECK(hero512_fits(&c, 89430u), "exactly the bytes and the reserve: taken");
    /* a smaller map may still fit after a bigger one was refused (the list goes on) */
    hero512_budget_t d = { 30000u + HERO512_RESERVE_CINEMA, HERO512_RESERVE_CINEMA, 2, 0 };
    CHECK(!hero512_fits(&d, 89430u) && hero512_fits(&d, 23894u), "a 256 map fits where the 512 did not");

    /* the order: the Chief and Cortana, then the featured heroes, then the rest; the larger first inside a tier */
    CHECK(hero512_rank_key(0, 0.1f) < hero512_rank_key(1, 5.0f) && hero512_rank_key(1, 0.1f) < hero512_rank_key(2, 5.0f), "tiers come first");
    CHECK(hero512_rank_key(2, 1.2f) < hero512_rank_key(2, 0.4f), "the bigger on screen first");
    CHECK(hero512_rank_key(2, -3.0f) == hero512_rank_key(2, 0.0f) && hero512_rank_key(2, 1000.0f) == hero512_rank_key(2, 60.0f), "radius clamped");

    if (failures) return 1;
    printf("hero512_test: ok\n");
    return 0;
}

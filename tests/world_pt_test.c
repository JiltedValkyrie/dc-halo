/* #92 host test of src/world_pt.h: which arena opens the PT bin, which chunk it draws, the header bits, the vertex budget, the load gate. */
#include <stdio.h>
#include "world_pt.h"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

int main(void) {
    /* the arena: IVORY TOWER in a match, nothing else */
    CHECK(world_pt_map(1, 0, "cyclotron"));
    CHECK(!world_pt_map(0, 0, "cyclotron"));   /* FIREFIGHT / campaign on the arena: no */
    CHECK(!world_pt_map(1, 1, "cyclotron"));   /* the reload that gave it up */
    CHECK(!world_pt_map(1, 0, "lockout"));
    CHECK(!world_pt_map(1, 0, "midship"));
    CHECK(!world_pt_map(1, 0, "zanzibar"));
    CHECK(!world_pt_map(1, 0, "bloodgulch"));
    CHECK(!world_pt_map(1, 0, "cyclotron2"));
    CHECK(!world_pt_map(1, 0, NULL));
    /* the chunk: kind 3 only, never glass or a sliding surface, nothing with the bin closed */
    CHECK(world_pt_chunk(1, 3, 0, 0, 2));   /* ARGB4444 */
    CHECK(world_pt_chunk(1, 3, 0, 0, 0));   /* ARGB1555 */
    CHECK(!world_pt_chunk(1, 3, 0, 0, WORLD_PT_FMT_565));   /* b18: an RGB565 card has no alpha to cut (cyclotron palm_frond) */
    CHECK(!world_pt_chunk(1, 3, 0, 0, 3));   /* bump */
    for (unsigned k = 0; k < 8; k++) if (k != 3) CHECK(!world_pt_chunk(1, k, 0, 0, 2));
    CHECK(!world_pt_chunk(1, 3, 1, 0, 2));
    CHECK(!world_pt_chunk(1, 3, 0, 1, 2));
    CHECK(!world_pt_chunk(0, 3, 0, 0, 2));
    /* the header: the TR list type (2) becomes PT (4), z write on, every other bit kept */
    uint32_t cmd = 0x80840000u | (2u << 24) | 0x1au, mode1 = 0x40000000u | (1u << 26) | 0x0123u;
    world_pt_bits(&cmd, &mode1);
    CHECK(((cmd >> 24) & 7u) == 4u);
    CHECK((cmd & ~(7u << 24)) == (0x80840000u | 0x1au));
    CHECK(!(mode1 & (1u << 26)));
    CHECK(mode1 == (0x40000000u | 0x0123u));
    /* the budget: 27,900 TR less 7,500 (list / 4) + 1,800 cards + 2,000 detail = 16,600; the TR list after the worst modifier charge keeps 3,800 */
    const uint32_t b = world_pt_budget(27900u, 30000u, 1800u, 2000u);
    CHECK(b == 16600u);
    CHECK(27900u - 30000u / 4u - b == 1800u + 2000u);
    CHECK(world_pt_budget(1000u, 30000u, 1800u, 2000u) == 0u);
    /* the load gate */
    CHECK(world_pt_keep(0, 0, 0));
    CHECK(!world_pt_keep(1, 0, 0));
    CHECK(!world_pt_keep(0, 1, 0));
    CHECK(!world_pt_keep(0, 0, 1));
    if (!fails) printf("world_pt_test: ok\n");
    return fails != 0;
}

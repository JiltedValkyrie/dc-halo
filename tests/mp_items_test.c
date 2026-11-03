/* Host test of src/mp_items.h (MULTIPLAYER netgame items, F15): the Slayer spots of a synthetic mpgame.bin, their periods (own time, the collection's,
 * 30 s), the refill ticks, and random_item's weighted roll (game_engine.c:8802, math/random_math.c:202). Run by tests/test_mp_engine.py. */
#include <stdio.h>
#include <string.h>
#include "mp_items.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

/* header, 0 starts, 0 flags, 5 items, 3 collections, 4 permutations, 3 paths */
enum { ITEMS = 5, COLLS = 3, PERMS = 4, PATHS = 3 };
static _Alignas(4) uint8_t buf[sizeof(mp_netgame_header_t) + ITEMS * 32 + COLLS * 8 + PERMS * 8 + PATHS * MP_NETGAME_PATH_BYTES];

static uint32_t make(void) {
    memset(buf, 0, sizeof(buf));
    mp_netgame_header_t h = { { 'M', 'P', 'G', '1' }, 1, 0, 0, ITEMS, COLLS, PERMS, PATHS, 0 };
    memcpy(buf, &h, sizeof(h));
    uint8_t *p = buf + sizeof(h);
    const mp_netgame_item_t items[ITEMS] = {
        { { 1, 2, 3 }, 0, { MP_GT_ALL, 0, 0, 0 }, -1, 0, 0, 0 },              /* own time 0, collection 0 (its 15 s) */
        { { 4, 5, 6 }, 0, { MP_GT_SLAYER, 0, 0, 0 }, -1, 45, 0, 1 },          /* own time 45 s */
        { { 7, 8, 9 }, 0, { MP_GT_CTF, 0, 0, 0 }, -1, 0, 0, 1 },              /* CTF only: not a Slayer spot */
        { { 0, 0, 0 }, 0, { MP_GT_ALL_NORMAL, 0, 0, 0 }, -1, 0, 0, 2 },       /* collection 2 has no time: 30 s */
        { { 0, 0, 0 }, 0, { MP_GT_ALL, 0, 0, 0 }, -1, 0, 0, -1 },             /* no collection: no spot */
    };
    memcpy(p, items, sizeof(items)); p += sizeof(items);
    const mp_netgame_coll_t colls[COLLS] = { { 0, 1, 15, 0 }, { 1, 2, 0, 0 }, { 3, 1, 0, 0 } };
    memcpy(p, colls, sizeof(colls)); p += sizeof(colls);
    const mp_netgame_perm_t perms[PERMS] = { { 1.0f, 0, 0 }, { 3.0f, 1, 0 }, { 1.0f, 2, 0 }, { 10.0f, 2, 0 } };
    memcpy(p, perms, sizeof(perms)); p += sizeof(perms);
    strcpy((char *)p, "weapons\\pistol\\pistol"); p += MP_NETGAME_PATH_BYTES;
    strcpy((char *)p, "weapons\\shotgun\\shotgun"); p += MP_NETGAME_PATH_BYTES;
    strcpy((char *)p, "weapons\\sniper rifle\\sniper rifle");
    return (uint32_t)sizeof(buf);
}

int main(void) {
    mp_netgame_t ng;
    CHECK(mp_netgame_parse(buf, make(), &ng) == 0);
    static mp_items_t s;
    mp_items_build(&s, &ng, MP_GT_SLAYER);
    CHECK(s.count == 3 && s.dropped == 0);
    CHECK(s.spot[0].item == 0 && s.spot[1].item == 1 && s.spot[2].item == 3);
    CHECK(s.spot[0].placement == -1);
    CHECK(s.spot[0].period == 15 * 30);   /* the collection's spawn time */
    CHECK(s.spot[1].period == 45 * 30);   /* the row's own */
    CHECK(s.spot[2].period == 30 * 30);   /* neither: 30 s */
    mp_items_build(&s, &ng, MP_GT_CTF);
    CHECK(s.count == 2 && s.spot[0].item == 0 && s.spot[1].item == 2);   /* ALL and CTF; ALL_NORMAL excludes CTF */

    /* refill ticks: the start, then every period */
    const mp_item_spot_t sp = { 0, -1, 450 };
    CHECK(mp_item_spot_due(&sp, 0) && !mp_item_spot_due(&sp, 1) && !mp_item_spot_due(&sp, 449) && mp_item_spot_due(&sp, 450) && mp_item_spot_due(&sp, 900));

    /* the roll: a single permutation always; weights 3 : 1 about three quarters / a quarter; none -> -1 */
    uint32_t seed = 12345u;
    for (int k = 0; k < 100; k++) CHECK(mp_item_roll(&ng, 0, &seed) == 0);
    int pick[3] = { 0, 0, 0 };
    for (int k = 0; k < 4000; k++) { const int r = mp_item_roll(&ng, 1, &seed); CHECK(r == 1 || r == 2); if (r >= 0 && r < 3) pick[r]++; }
    CHECK(pick[1] > 2800 && pick[1] < 3200 && pick[2] > 800 && pick[2] < 1200);
    CHECK(mp_item_roll(&ng, -1, &seed) == -1 && mp_item_roll(&ng, COLLS, &seed) == -1);
    /* OpenCE's arithmetic: seed 0 -> 1013904223, its high half 15470; range 4 -> 15470 * 4 >> 16 = 0 -> the collection's first permutation (weight 3 takes 0 below 0) */
    seed = 0;
    CHECK(mp_item_roll(&ng, 1, &seed) == 1 && seed == 1013904223u);

    printf("mp_items: %d failures\n", failures);
    return failures != 0;
}

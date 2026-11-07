/* Host test of src/mp_items.h (MULTIPLAYER netgame items, F15): the Slayer spots of a synthetic mpgame.bin, their periods (own time, the collection's,
 * 30 s), the refill ticks, and random_item's weighted roll (game_engine.c:9015, math/random_math.c:202). Run by tests/test_mp_engine.py. */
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

    /* F-MP-ZANZIBAR (#52): the cap. Zanzibar has 65 Slayer rows (the 65th is the active camouflage), every one of them a spot; 72 is the cap, rows past it are dropped and counted */
    {
        enum { MANY = 75 };
        static _Alignas(4) uint8_t big[sizeof(mp_netgame_header_t) + MANY * 32 + 8 + 8 + MP_NETGAME_PATH_BYTES];
        memset(big, 0, sizeof(big));
        const mp_netgame_header_t h = { { 'M', 'P', 'G', '1' }, 1, 0, 0, MANY, 1, 1, 1, 0 };
        memcpy(big, &h, sizeof(h));
        uint8_t *q = big + sizeof(h);
        for (int i = 0; i < MANY; i++) {
            const mp_netgame_item_t it = { { (float)i, 0, 0 }, 0, { i == 70 ? MP_GT_CTF : MP_GT_ALL, 0, 0, 0 }, -1, 30, 0, 0 };   /* item 70: CTF only, not a Slayer row */
            memcpy(q, &it, sizeof(it)); q += sizeof(it);
        }
        const mp_netgame_coll_t coll = { 0, 1, 0, 0 };
        memcpy(q, &coll, sizeof(coll)); q += sizeof(coll);
        const mp_netgame_perm_t perm = { 1.0f, 0, 0 };
        memcpy(q, &perm, sizeof(perm)); q += sizeof(perm);
        strcpy((char *)q, "weapons\\pistol\\pistol");
        mp_netgame_t big_ng;
        CHECK(mp_netgame_parse(big, (uint32_t)sizeof(big), &big_ng) == 0);
        static mp_items_t m;
        mp_items_build(&m, &big_ng, MP_GT_SLAYER);
        CHECK(MP_ITEMS_MAX == 72);
        CHECK(m.count == MP_ITEMS_MAX && m.dropped == 2);   /* 74 Slayer rows (item 70 is CTF only): 72 kept, 2 dropped */
        CHECK(m.spot[69].item == 69 && m.spot[70].item == 71 && m.spot[71].item == 72);   /* scenario order, the CTF row skipped */
        /* a 65-row map (Zanzibar) keeps every row, the last one included */
        mp_netgame_header_t h65 = h; h65.items = 65;
        static _Alignas(4) uint8_t small[sizeof(big)];
        memcpy(small, big, sizeof(big));
        memcpy(small + sizeof(h) + 65 * 32, big + sizeof(h) + MANY * 32, 8 + 8 + MP_NETGAME_PATH_BYTES);
        memcpy(small, &h65, sizeof(h65));
        mp_netgame_t ng65;
        CHECK(mp_netgame_parse(small, (uint32_t)(sizeof(h) + 65 * 32 + 8 + 8 + MP_NETGAME_PATH_BYTES), &ng65) == 0);
        mp_items_build(&m, &ng65, MP_GT_SLAYER);
        CHECK(m.count == 65 && m.dropped == 0 && m.spot[64].item == 64);   /* rows 0..64 are all ALL (the CTF-only row 70 is past them) */
    }

    printf("mp_items: %d failures\n", failures);
    return failures != 0;
}

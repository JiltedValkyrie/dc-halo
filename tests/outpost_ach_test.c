/* Host test of src/outpost_ach.h (#51 OUTPOST achievements): which saved progress earns which of the 11 rows, and the legend mask's file round trip (a 548 byte file reads with none).
 * gcc -std=c11 -Wall -Wextra -Werror -I src tests/outpost_ach_test.c src/outpost_vmu.c */
#include <stdio.h>
#include "outpost_ach.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void) {
    ops_t o;
    ops_default(&o);
    CHECK(oach_mask(&o) == 0u);   /* a new file earns nothing (the reward entry id 20 starts TRUSTED but is not recruited) */
    o.bot[OPS_ROSTER_REWARD].affinity = OAF_SIM_START;
    CHECK(oach_mask(&o) == 0u);
    for (unsigned n = 1; n <= OA_CHAIN_MARK_V; n++) ops_chain_clear(&o, n, 1, 3);   /* the story's tier: C05 MARK V */
    CHECK((oach_mask(&o) & 3u) == 1u && (oach_mask(&o) >> 5 & 1u));   /* Suit Up, A Room with a Door (the chain opens the base) */
    for (unsigned n = OA_CHAIN_MARK_V + 1u; n < OA_CHAIN_MARK_VI; n++) ops_chain_clear(&o, n, 1, 3);
    CHECK((oach_mask(&o) & 3u) == 1u);
    ops_chain_clear(&o, OA_CHAIN_MARK_VI, 1, 3);
    CHECK((oach_mask(&o) & 3u) == 3u && !(oach_mask(&o) >> 2 & 1u));
    for (unsigned n = 1; n <= OPC_CONTRACTS; n++) ops_chain_clear(&o, n, 1, 3);
    CHECK(oach_mask(&o) >> 2 & 1u);   /* The Long Watch */
    CHECK(!(oach_mask(&o) >> 3 & 1u) && !(oach_mask(&o) >> 4 & 1u));
    ops_chain_legend(&o, 7);
    CHECK((oach_mask(&o) >> 3 & 1u) && !(oach_mask(&o) >> 4 & 1u) && o.legend == 1u << 6);
    { ops_t p; ops_default(&p); ops_chain_legend(&p, 7); CHECK(p.legend == 0u); }   /* not cleared: not Legendary either */
    for (unsigned n = 1; n <= OPC_CONTRACTS; n++) ops_chain_legend(&o, n);
    CHECK(o.legend == OPC_ALL && (oach_mask(&o) >> 4 & 1u));   /* The Weld Holds */
    o.base[OBA_COMMS] = OBA_LEVELS;
    CHECK((oach_mask(&o) >> 6 & 1u) && !(oach_mask(&o) >> 7 & 1u));
    for (unsigned f = 0; f < OPS_FACILITIES; f++) o.base[f] = OBA_LEVELS;
    CHECK(oach_mask(&o) >> 7 & 1u);
    o.earned = OACH_MILLION - 1u;
    CHECK(!(oach_mask(&o) >> 8 & 1u));
    o.earned = OACH_MILLION;
    CHECK(oach_mask(&o) >> 8 & 1u);
    o.bot[3].state = OPS_BOT_UNLOCKED; o.bot[3].affinity = 95;   /* not recruited: no trust row */
    CHECK(!(oach_mask(&o) >> 9 & 1u));
    o.bot[3].state = OPS_BOT_RECRUITED; o.bot[3].affinity = 44;
    CHECK(!(oach_mask(&o) >> 9 & 1u));
    o.bot[3].affinity = 45;
    CHECK(!(oach_mask(&o) >> 9 & 1u) && !(oach_mask(&o) >> 10 & 1u));   /* TRUSTED earns neither */
    /* bot 3 FLINT: flirts, interested in women; bot 2 QUILL: on the NEVER list (flirt 0); bot 4 SALVE: flirts, interested in men */
    o.gender = OAF_GENDER_FEMALE;
    o.bot[3].affinity = 70;
    CHECK(!(oach_mask(&o) >> 9 & 1u) && (oach_mask(&o) >> 10 & 1u));   /* CLOSE, romance ON, flirt-capable with this player: Crush Crush */
    o.flags &= (uint8_t)~OPS_F_ROMANCE;
    CHECK(!(oach_mask(&o) >> 10 & 1u));   /* romance OFF at that moment: no */
    o.flags |= OPS_F_ROMANCE;
    o.gender = OAF_GENDER_MALE;
    CHECK(!(oach_mask(&o) >> 10 & 1u));   /* FLINT is interested in women: a male player does not count */
    o.gender = OAF_GENDER_FEMALE;
    o.bot[3].affinity = 0;
    o.bot[2].state = OPS_BOT_RECRUITED; o.bot[2].affinity = 80;
    CHECK(!(oach_mask(&o) >> 10 & 1u) && !(oach_mask(&o) >> 9 & 1u));   /* CLOSE on a NEVER-list recruit: no */
    o.bot[2].affinity = 95;
    CHECK((oach_mask(&o) >> 9 & 1u) && !(oach_mask(&o) >> 10 & 1u));   /* BONDED NEVER-list: row 9 only */
    o.bot[2].affinity = 0;
    o.bot[3].affinity = 89;
    CHECK(!(oach_mask(&o) >> 9 & 1u) && (oach_mask(&o) >> 10 & 1u));
    o.bot[3].affinity = 90;
    CHECK((oach_mask(&o) >> 9 & 1u) && (oach_mask(&o) >> 10 & 1u));   /* BONDED and flirt-capable: both */
    CHECK(oach_mask(&o) == (1u << OACH_ROWS) - 1u);

    /* the legend mask round trips; a file of 548 bytes (before it) reads with none; a legend bit never outlives its clear */
    {
        uint8_t f[OPS_FILE_BYTES];
        ops_t g;
        CHECK(OPS_USED_BYTES == 552 && OPS_LEGEND_OFF == 548);
        CHECK(ops_pack(&o, f) == OPS_FILE_BYTES && ops_unpack(&g, f, OPS_FILE_BYTES) == 0 && g.legend == o.legend && memcmp(&g, &o, sizeof(g)) == 0);
        ops_t old = o;
        old.legend = 0;
        ops_pack(&old, f);
        ops_put16(f + 6, OPS_TRAIN_END);   /* a 548 byte file: the crc covers what the header says */
        ops_put32(f + 8, ops_crc(f + OPS_HEADER_BYTES, OPS_TRAIN_END - 0u));
        ops_unpack(&g, f, OPS_FILE_BYTES);
        CHECK(g.legend == 0u);
        ops_t h = o;
        h.chain = 1u; h.legend = OPC_ALL;
        ops_sanitize(&h);
        CHECK(h.legend == 1u);
    }
    if (failures) return 1;
    printf("outpost_ach_test: ok\n");
    return 0;
}

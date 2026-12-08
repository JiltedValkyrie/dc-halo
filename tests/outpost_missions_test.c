/* Host test of src/outpost_missions.h (OUTPOST O6: the 8 mission arenas, the open graph, the picks, the briefings) and firefight.h's arena rows and picks.
 * gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/outpost_missions_test.c -lm */
#include <stdio.h>
#include <string.h>
#include "outpost_missions.h"
#include "outpost_save.h"
#include "firefight_waves.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d %s: ", __FILE__, __LINE__, #c); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

static int line_ok(const char *s) {
    if (!s || !*s || strlen(s) > OPM_LINE) return 0;
    for (const char *c = s; *c; c++) if (!((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || strchr(" .,:'!?-", *c))) return 0;
    return 1;
}

int main(void) {
    /* the rows: 8 flat arenas, O6's six after PURGATORY and TERMINUS, each reachable by one pick whose name is the row's */
    CHECK(FF_ARENAS == 8 && OPM_ARENAS == OPS_ARENAS && OPM_SIDES == OPS_SIDES && OPM_SIDES == FF_SIDES && OPM_CONTRACTS == 24, "sizes");
    for (int row = 0; row < FF_ARENAS; row++) {
        const int pick = ff_row_pick(row);
        CHECK(pick >= 0 && pick < FF_PICKS && ff_pick_flat_row(pick) == row && !strcmp(ff_pick_names[pick], ff_arenas[row].name), "row %d pick %d", row, pick);
        const ff_arena_t *a = &ff_arenas[row];
        CHECK(a->ring_r > FF_CLEAR_R && a->ring_r < a->radius - 2.0f && a->spawn_r < a->radius - 1.0f && a->spawn_r > a->ring_r + 3.0f, "%s radii", a->name);
        CHECK(row == FF_ARENA_TERMINUS ? a->mayhem && a->gravity_scale == 0.5f : !a->mayhem && a->gravity_scale == 1.0f, "%s rules", a->name);
        CHECK(ff_arena_music(row) == (row == FF_ARENA_TERMINUS ? FF_ARENA_TERMINUS : FF_ARENA_PURGATORY), "%s music", a->name);
    }
    for (int pick = 2; pick < FF_PICK_FLAT2; pick++) CHECK(ff_pick_flat_row(pick) < 0, "real-level pick %d", pick);
    CHECK(!strcmp(ff_pick_names[2], "BEACHHEAD") && !strcmp(ff_pick_names[FF_PICK_FLAT2], "LANDFALL") && !strcmp(ff_pick_names[5], "WHITEOUT") && FF_PICKS == FF_PICK_FLAT2 + FF_ARENAS - 2 + 4 && FF_PICK_H2 == FF_PICK_FLAT2 + FF_ARENAS - 2 && !strcmp(ff_pick_names[FF_PICK_H2], "LOCKOUT") && !strcmp(ff_pick_names[FF_PICK_H2 + 1], "ZANZIBAR"), "the real-level picks keep their numbers, the Halo 2 war game follows the flat ones");
    CHECK(ff_arenas[FF_ARENA_LANDFALL].radius == 13.0f && ff_arenas[FF_ARENA_SALT_PAN].radius == 18.0f, "plan 3.4 sizes");
    CHECK(ff_arenas[FF_ARENA_DEAD_LIGHT].floor_rgb[0] < 0.1f && ff_arenas[FF_ARENA_DEAD_LIGHT].floor_rgb[2] < 0.1f, "DEAD LIGHT is night");

    /* the missions: plan 3.4's order and names, the 3.4 sample lines, every line at most 38 plain characters */
    static const char *const names[OPM_ARENAS] = { "LANDFALL", "SALT PAN", "KESTREL YARD", "VARGA RING", "LOW CAIRN", "DEAD LIGHT", "PURGATORY", "TERMINUS" };
    for (unsigned m = 0; m < OPM_ARENAS; m++) {
        const opm_arena_t *a = &opm_arenas[m];
        CHECK(!strcmp(a->name, names[m]) && !strcmp(ff_arenas[a->row].name, a->name), "mission %u %s", m, a->name);
        CHECK(line_ok(a->brief[0]) && line_ok(a->brief[1]) && line_ok(a->debrief[0]) && (!a->debrief[1] || line_ok(a->debrief[1])), "%s lines", a->name);
        const char *b[3];
        opm_briefing(m, FF_SIDE_QUARANTINE, b);
        CHECK(b[0] == a->brief[0] && b[1] == a->brief[1] && b[2] == opm_side_brief[FF_SIDE_QUARANTINE], "%s briefing", a->name);
    }
    for (unsigned s = 0; s < OPM_SIDES; s++) CHECK(line_ok(opm_side_brief[s]), "side %u", s);
    CHECK(!strcmp(opm_arenas[OPM_KESTREL_YARD].brief[1], "REEF KNOWS WHERE EVERY BEAM IS.") && !strcmp(opm_arenas[OPM_TERMINUS].brief[1], "NOBODY LEAVES."), "the plan's samples");
    { const char *b[3]; opm_briefing(OPM_ARENAS, OPM_SIDES, b); CHECK(!b[0] && !b[1] && !b[2], "out of range"); }

    /* the contract bit is HALOPOST's */
    for (unsigned a = 0; a < OPM_ARENAS; a++) for (unsigned s = 0; s < OPM_SIDES; s++) CHECK(opm_bit(a, s) == ops_contract_bit(a, s) && opm_bit(a, s) == 1u << (a * 3 + s), "bit %u %u", a, s);
    CHECK(opm_bit(OPM_ARENAS, 0) == 0 && opm_bit(0, OPM_SIDES) == 0, "out of range bits");

    /* the open graph */
    CHECK(opm_open_mask(0) == 1u, "start: LANDFALL only (%x)", opm_open_mask(0));
    {
        uint32_t c = 0;
        for (unsigned a = 0; a < OPM_TERMINUS; a++) {
            CHECK(opm_open(c, a) && !opm_open(c, a + 1u), "before clearing %u", a);
            c |= opm_bit(a, a % OPM_SIDES);   /* one side each, a different one */
        }
        CHECK(opm_open(c, OPM_TERMINUS) && opm_open_mask(c) == 0xFFu, "TERMINUS after 1 to 7 (%x)", opm_open_mask(c));
        CHECK(opm_cleared_count(c) == 7, "7 of 24");
        CHECK(!opm_open(c & ~opm_bit(OPM_SALT_PAN, OPM_SALT_PAN % OPM_SIDES), OPM_TERMINUS), "TERMINUS needs every one of 1 to 7");
        CHECK(!opm_open(c, OPM_ARENAS), "out of range");
    }
    {   /* a mask that skips an arena (an older save, a hand edit): the next is closed, TERMINUS too, the one after it still opens from its own predecessor */
        const uint32_t c = opm_bit(OPM_LANDFALL, 0) | opm_bit(OPM_KESTREL_YARD, 1) | opm_bit(OPM_VARGA_RING, 2) | opm_bit(OPM_LOW_CAIRN, 0) | opm_bit(OPM_DEAD_LIGHT, 0) | opm_bit(OPM_PURGATORY, 0);
        CHECK(opm_open(c, OPM_SALT_PAN) && !opm_open(c, OPM_KESTREL_YARD) && opm_open(c, OPM_VARGA_RING) && !opm_open(c, OPM_TERMINUS), "skip %x", opm_open_mask(c));
    }
    CHECK(opm_cleared_count((1u << OPM_CONTRACTS) - 1u) == 24, "all 24");

    /* the picks: LANDFALL is the beach where the host has it, else the flat row; every mission round-trips; the other real-level arenas are no mission */
    {
        const unsigned b30 = (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | 0xFC0u;   /* flat two, LANDFALL beach, HIGH GROUND, O6's flat rows */
        const unsigned c40 = (1u << 0) | (1u << 1) | (1u << 4) | (1u << 5) | 0xFC0u;
        CHECK(opm_pick(OPM_LANDFALL, b30) == 2 && opm_pick(OPM_LANDFALL, c40) == FF_PICK_FLAT2, "LANDFALL %d %d", opm_pick(OPM_LANDFALL, b30), opm_pick(OPM_LANDFALL, c40));
        for (unsigned m = 0; m < OPM_ARENAS; m++) {
            CHECK(opm_of_pick(opm_pick(m, b30)) == (int)m && opm_of_pick(opm_pick(m, c40)) == (int)m, "mission %u", m);
            CHECK(opm_pick(m, c40) == ff_row_pick(opm_arenas[m].row), "flat pick %u", m);
        }
        CHECK(opm_of_pick(3) < 0 && opm_of_pick(4) < 0 && opm_of_pick(5) < 0 && opm_of_pick(-1) < 0 && opm_of_pick(FF_PICKS) < 0, "free play picks");
        CHECK(opm_picks_open(0, b30) == 1u << 2 && opm_picks_open(0, c40) == 1u << FF_PICK_FLAT2, "start picks %x %x", opm_picks_open(0, b30), opm_picks_open(0, c40));
        const uint32_t two = opm_bit(OPM_LANDFALL, 0) | opm_bit(OPM_SALT_PAN, 1);
        CHECK(opm_picks_open(two, c40) == ((1u << FF_PICK_FLAT2) | (1u << (FF_PICK_FLAT2 + 1)) | (1u << (FF_PICK_FLAT2 + 2))), "after two %x", opm_picks_open(two, c40));
        CHECK(opm_picks_open(0, 0) == 0, "a host offering nothing");
    }
    printf(failures ? "outpost_missions_test: %d FAILED\n" : "outpost_missions_test: ok\n", failures);
    return failures != 0;
}

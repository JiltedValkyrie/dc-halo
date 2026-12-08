/* Host test of src/outpost_chain.h (OUTPOST M3: the 27 contracts, the linear open rule, the sides and stars, the unlocks by contract) against the baked pieces (arena_bake.py: the resident rows and the arenas files).
 * gcc -std=c11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/outpost_chain_test.c -lm   (DCE_ARENAS_DIR names tools/assets/outpost_arenas) */
#include <stdio.h>
#include <string.h>
#include "firefight.h"
#include "firefight_waves.h"
#include "outpost_chain.h"
#include "outpost_roster_data.h"
#include "outpost_save.h"
#include "outpost_run.h"
#include "firefight_arena_set.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d %s: ", __FILE__, __LINE__, #c); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

static int text_ok(const char *s) {
    if (!s || !*s || strlen(s) > OPC_LINE) return 0;
    for (const char *c = s; *c; c++) if (!((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || strchr(" ,.'-", *c))) return 0;
    return 1;
}

int main(void) {
    CHECK(OPC_CONTRACTS == 27 && OPS_CHAIN == OPC_CONTRACTS && OPC_ALL == 0x7FFFFFFu && OPC_UNLOCK_BASE == OPR_UNLOCK_BASE && OPC_UNLOCK_UPGRADE == OPR_UNLOCK_UPGRADE, "sizes");
    ffas_init();
    unsigned sims = 0, seen_unlock[OPR_COUNT + 1] = { 0 }, base = 0, upgrade = 0, h2_used = 0;
    for (unsigned n = 1; n <= OPC_CONTRACTS; n++) {
        const opc_contract_t *c = opc_get(n);
        CHECK(c && text_ok(c->level) && text_ok(c->place) && c->map && c->side < OPC_SIDES && c->stars >= 1 && c->stars <= 4, "row %u", n);
        CHECK(c->disc == (n <= OPC_DISC1_LAST ? 1u : 2u), "contract %u disc", n);
        if (n > 1) CHECK(c->stars + 1u >= opc_get(n - 1u)->stars, "contract %u: stars fall by more than one", n);   /* never more than 1 down from the neighbour */
        if (c->flags & OPC_F_SIM) {   /* a Halo 2 simulation: a Halo 2 pick, no bsp of its own, hosted beside a Halo CE host of its disc */
            sims++;
            CHECK(!c->bsp && c->pick >= FF_PICK_H2 && c->pick < FF_PICKS && !(h2_used >> c->pick & 1u), "contract %u SIM pick %u", n, c->pick);
            h2_used |= 1u << c->pick;
            CHECK(!strcmp(c->map, c->disc == 1 ? "b30" : "c40"), "contract %u SIM host", n);
            CHECK(c->unlock == OPC_UNLOCK_NONE || (n == 14 && c->unlock == OPC_UNLOCK_UPGRADE), "a SIM contract unlocks no one (WAR GAMES 2 gives the facility slot)");
            continue;
        }
        CHECK(c->bsp != NULL, "contract %u bsp", n);
        const ff_bsp_arena_t *a = NULL;   /* the baked piece: a file piece by its contract number, a free-play piece by its row */
        for (unsigned i = 0; i < ffas_n && !a; i++)
            if (ffas_list[i]->contract == n || (c->pick != FF_PICK_CONTRACT && ffas_list[i]->pick == c->pick && !strcmp(ffas_list[i]->map, c->map) && !strcmp(ffas_list[i]->bsp, c->bsp))) a = ffas_list[i];
        CHECK(a != NULL, "contract %u (%s) has no baked piece", n, c->place);
        if (a) {
            CHECK(!strcmp(a->map, c->map) && !strcmp(a->bsp, c->bsp), "contract %u: %s/%s against %s/%s", n, c->map, c->bsp, a->map, a->bsp);
            CHECK(c->pick == a->pick, "contract %u pick %u vs %u", n, c->pick, a->pick);
            if (a->pick == FF_PICK_CONTRACT) CHECK(!strcmp(a->name, c->place), "contract %u: %s against %s", n, c->place, a->name);   /* a free-play row's name is its ARENA row's (LANDFALL ..), the place here */
            CHECK(a->contract == n, "contract %u: the piece carries %u", n, a->contract);
        }
        CHECK(opc_of_pick(c->map, c->pick) == (c->pick == FF_PICK_CONTRACT ? 0u : n), "contract %u opc_of_pick", n);
    }
    CHECK(sims == 4, "four SIM contracts (WAR GAMES 1 to 4)");
    /* the sides of her ruling (section 11): 1 to 14 COVENANT, 343 GUILTY SPARK, THE LIBRARY and WAR GAMES 3 FLOOD, the rest QUARANTINE */
    for (unsigned n = 1; n <= OPC_CONTRACTS; n++) {
        const unsigned want = n <= 14 ? OPC_COVENANT : n <= 19 ? OPC_FLOOD : OPC_QUARANTINE;
        CHECK(opc_get(n)->side == want, "contract %u side", n);
    }
    CHECK(opc_get(27)->flags == (OPC_F_MAYHEM | OPC_F_REWARD) && opc_get(27)->stars == 4, "the last run");
    /* the story's table (docs/archive/outpost/OUTPOST_STORY_M4.md section 2): who each contract unlocks */
    {
        static const char *const who[OPC_CONTRACTS + 1] = { NULL, "KILN", "QUILL", "TALLOW", "MOTHBALL", "#BASE", NULL, "SPUD", "HOLLER", "FLINT", "SLOE", "PAPER", "TORQUE", "NAILS", "#SLOT", "HASP", "BISCUIT", "LANTERN", "SALVE", NULL, "JUNEBUG", "CINDER", "BRIGAND", "GANTRY", NULL, NULL, NULL, "CHIEF" };
        for (unsigned n = 1; n <= OPC_CONTRACTS; n++) {
            const unsigned u = opc_get(n)->unlock;
            if (!who[n]) CHECK(u == OPC_UNLOCK_NONE, "contract %u unlocks nothing", n);
            else if (who[n][0] == '#') CHECK(u == (who[n][1] == 'B' ? OPC_UNLOCK_BASE : OPC_UNLOCK_UPGRADE), "contract %u", n);
            else CHECK(u >= 1 && u <= OPR_COUNT && !strcmp(opr_rows[u - 1].callsign, who[n]), "contract %u unlocks %s", n, who[n]);
        }
        CHECK(opc_get(6)->pick == 14 && opc_get(14)->pick == 13 && opc_get(19)->pick == 12 && opc_get(25)->pick == 15, "WAR GAMES 1 to 4 are MIDSHIP, ZANZIBAR, LOCKOUT, IVORY TOWER");
        CHECK(!strcmp(ff_pick_names[opc_get(6)->pick], "MIDSHIP") && !strcmp(ff_pick_names[opc_get(14)->pick], "ZANZIBAR") && !strcmp(ff_pick_names[opc_get(19)->pick], "LOCKOUT") && !strcmp(ff_pick_names[opc_get(25)->pick], "IVORY TOWER"), "SIM names");
        CHECK(!strcmp(opc_get(5)->place, "THE RUBBLE"), "contract 5");
    }
    CHECK(opc_stars(1) == 1 && opc_stars(22) == 4 && opc_stars(0) == 0 && opc_stars(28) == 0, "stars");
    /* the unlocks: every roster person but REEF (id 1, there from the start) once, the BASE once, a facility slot once; the reward is the last contract's */
    for (unsigned n = 1; n <= OPC_CONTRACTS; n++) {
        const unsigned u = opc_get(n)->unlock;
        if (u == OPC_UNLOCK_NONE) continue;
        if (u == OPC_UNLOCK_BASE) base++;
        else if (u == OPC_UNLOCK_UPGRADE) upgrade++;
        else { CHECK(u >= 2 && u <= OPR_COUNT, "contract %u unlock %u", n, u); if (u >= 1 && u <= OPR_COUNT) seen_unlock[u]++; }
    }
    for (unsigned id = 2; id <= OPR_COUNT; id++) CHECK(seen_unlock[id] == 1, "roster id %u unlocked %u times", id, seen_unlock[id]);
    CHECK(opc_unlocking(0) == 0 && opc_unlocking(1) == 1 && opc_unlocking(2) == 2 && opc_unlocking(OPR_COUNT - 1) == OPC_CONTRACTS && opc_unlocking(OPR_COUNT) == 0, "opc_unlocking: REEF none, KILN and QUILL by contracts 1 and 2, the reward by 27");
    for (unsigned id = 2; id <= OPR_COUNT; id++) CHECK(opc_get(opc_unlocking(id - 1u))->unlock == id, "opc_unlocking row %u", id - 1u);
    CHECK(base == 1 && upgrade == 1 && seen_unlock[1] == 0 && opc_get(27)->unlock == 21 && (opr_rows[20].flags & OPR_F_REWARD), "base %u upgrade %u", base, upgrade);
    for (unsigned c = 0; c < OPR_CONTRACTS; c++) {   /* the old table (arena x side) unlocks the same set */
        const unsigned u = opr_contract_unlock[c];
        if (u >= 2 && u <= OPR_COUNT) CHECK(seen_unlock[u] >= 1, "old unlock %u is not on the chain", u);
    }
    /* linear: contract n opens when n - 1 is cleared, and only then; the disc 2 chain needs disc 1's clears from the same mask */
    CHECK(opc_open(0, 1) && !opc_open(0, 2) && !opc_open(0, 15) && !opc_open(0, 0) && !opc_open(OPC_ALL, 28), "open from nothing");
    uint32_t m = 0;
    for (unsigned n = 1; n <= OPC_CONTRACTS; n++) {
        CHECK(opc_next(m) == n && opc_open(m, n) && (n == OPC_CONTRACTS || !opc_open(m, n + 1u)), "step %u", n);
        CHECK(opc_playable(m, n, opc_get(n)->disc) && !opc_playable(m, n, 3u - opc_get(n)->disc), "contract %u is playable on its own disc only", n);
        m |= opc_bit(n);
        CHECK(opc_cleared_count(m) == n && opc_done(m, n) && (n == OPC_CONTRACTS || opc_open(m, n + 1u)), "cleared %u", n);
    }
    CHECK(m == OPC_ALL && opc_next(m) == 0, "all cleared");
    CHECK(!opc_open(1u << 4, 2) && opc_open(1u << 4, 6) && !opc_open(1u << 4, 7), "only n - 1 opens n (5 alone opens 6)");
    CHECK(opc_bit(0) == 0 && opc_bit(28) == 0 && opc_bit(1) == 1u && opc_bit(27) == 1u << 26, "bits");
    {   /* the list states: nothing cleared, disc 1: 1 is AVAILABLE, 2 .. 14 LOCKED, the whole disc 2 OTHER_DISC; after 14 the disc 2 chain opens at 15 (disc 2) and disc 1's clears show CLEARED on either disc */
        for (unsigned n = 1; n <= OPC_CONTRACTS; n++) {
            const int want1 = n == 1 ? OPC_ST_AVAILABLE : n <= 14 ? OPC_ST_LOCKED : OPC_ST_OTHER_DISC, want2 = n <= 14 ? OPC_ST_OTHER_DISC : n == 15 ? OPC_ST_LOCKED : OPC_ST_LOCKED;
            CHECK(opc_state(0, n, 1) == want1 && opc_state(0, n, 2) == want2, "state %u", n);
        }
        const uint32_t d1 = (1u << 14) - 1u;
        CHECK(opc_state(d1, 15, 2) == OPC_ST_AVAILABLE && opc_state(d1, 15, 1) == OPC_ST_OTHER_DISC && opc_state(d1, 14, 1) == OPC_ST_CLEARED && opc_state(d1, 14, 2) == OPC_ST_CLEARED && opc_state(d1, 16, 2) == OPC_ST_LOCKED, "disc 2 opens after disc 1");
        CHECK(opc_state(0, 0, 1) == OPC_ST_LOCKED && opc_state(0, 28, 1) == OPC_ST_LOCKED, "out of range");
    }
    for (unsigned pick = 0; pick < FF_PICKS; pick++) {   /* the ARENA row keeps the flat rooms (0, 1, 6..11); the real-level picks 2..5 and the Halo 2 picks 12..15 are contract arenas */
        const int want = (pick >= 2 && pick <= 5) || (pick >= FF_PICK_H2 && pick < FF_PICK_H2 + 4);
        CHECK(opc_pick_is_contract(pick) == want, "pick %u", pick);
    }
    CHECK(!opc_pick_is_contract(FF_PICK_CONTRACT) && !opc_pick_is_contract(200), "file pieces are not picks");
    CHECK(opc_get(OPS_CHAIN_BASE)->unlock == OPC_UNLOCK_BASE, "OPS_CHAIN_BASE is the BASE's contract");
    { ops_t b; ops_default(&b); CHECK(!ops_base_open(&b), "closed"); ops_chain_clear(&b, OPS_CHAIN_BASE - 1, 1, 3); CHECK(!ops_base_open(&b), "4 does not open it"); ops_chain_clear(&b, OPS_CHAIN_BASE, 1, 3); CHECK(ops_base_open(&b), "contract 5 opens the BASE"); }
    CHECK(opc_ff_side(OPC_COVENANT) == FF_SIDE_COVENANT && opc_ff_side(OPC_FLOOD) == FF_SIDE_FLOOD && opc_ff_side(OPC_QUARANTINE) == FF_SIDE_QUARANTINE && OPC_PICK_FILE == FF_PICK_CONTRACT, "ff sides");
    /* QUARANTINE's fixed make-up (section 11): every QUARANTINE row sums to 100, KEYES (23, 24) has no sentinel share, the others some; the other sides carry none. GUESTS: a known unit from a wave 2..10. */
    for (unsigned n = 1; n <= OPC_CONTRACTS; n++) {
        const opc_contract_t *c = opc_get(n);
        const unsigned sum = c->mix[OPC_MIX_COVENANT] + c->mix[OPC_MIX_FLOOD] + c->mix[OPC_MIX_SENTINEL];
        if (c->side == OPC_QUARANTINE) {
            CHECK(sum == 100 && c->mix[OPC_MIX_COVENANT] && c->mix[OPC_MIX_FLOOD] && opc_quarantine_mix(n) == c->mix, "contract %u mix", n);
            CHECK(!strcmp(c->level, "KEYES") ? c->mix[OPC_MIX_SENTINEL] == 0 : c->mix[OPC_MIX_SENTINEL] > 0, "contract %u sentinels", n);
        } else CHECK(sum == 0 && !opc_quarantine_mix(n), "contract %u has no mix", n);
        for (unsigned g = 0; g < OPC_GUEST_SLOTS; g++)
            CHECK(c->guest[g].unit < OPC_GUESTS && (c->guest[g].unit == OPC_G_NONE ? c->guest[g].wave == 0 : c->guest[g].wave >= 2 && c->guest[g].wave <= 10), "contract %u guest %u", n, g);
    }
    CHECK(opc_get(14)->guest[0].unit == OPC_G_COMMANDER && opc_get(14)->guest[0].wave == 8, "C14: the sword commander from wave 8");
    CHECK(opc_get(26)->guest[0].unit == OPC_G_SPECOPS_PLASMA && opc_get(27)->guest[0].unit == OPC_G_SPECOPS_PLASMA && opc_get(27)->guest[0].wave == 5, "the Maw: Spec Ops elites from wave 5");
    for (unsigned g = 1; g < OPC_GUESTS; g++) CHECK(strstr(opc_guest_variants[g], "elite") != NULL, "guest %u is an elite", g);
    /* the award by unlock id is the old award by arena x side, number for number; a chain contract's first clear unlocks its own row once */
    {
        ops_t o1, o2; orun_result_t r1, r2;
        for (unsigned k = 0; k < OPR_CONTRACTS; k++) {
            ops_default(&o1); ops_default(&o2);
            orun_award(&o1, 12345, 10, 1, 0, 1, k, &r1);
            orun_award_unlock(&o2, 12345, 10, 1, 0, 1, opr_unlock_of(k), &r2);
            CHECK(!memcmp(&r1, &r2, sizeof(r1)) && !memcmp(&o1, &o2, sizeof(o1)), "award %u", k);
        }
        ops_default(&o1);
        orun_award_unlock(&o1, 5000, 10, 1, 0, 1, opc_get(3)->unlock, &r1);   /* contract 3 unlocks roster id 11, TALLOW (row 10) */
        CHECK(r1.unlocked == 10 && o1.bot[10].state == OPS_BOT_UNLOCKED && !r1.base_opened && !strcmp(opr_rows[10].callsign, "TALLOW"), "contract 3 unlock");
        orun_award_unlock(&o1, 5000, 10, 1, 0, 0, opc_get(4)->unlock, &r1);   /* not a first clear: nothing */
        CHECK(r1.unlocked == -1 && o1.bot[15].state == OPS_BOT_LOCKED, "no unlock on a replay");
        orun_award_unlock(&o1, 5000, 10, 1, 0, 1, opc_get(5)->unlock, &r1);
        CHECK(r1.base_opened == 1 && r1.unlocked == -1, "contract 5 opens the BASE");
        orun_award_unlock(&o1, 5000, 10, 1, 0, 1, opc_get(14)->unlock, &r1);
        CHECK(r1.upgrade_slot == 1, "contract 14 gives the facility slot");
    }
    if (failures) { printf("outpost_chain_test: %d failures\n", failures); return 1; }
    printf("outpost_chain_test: ok\n");
    return 0;
}

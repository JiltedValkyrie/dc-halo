/* Host test of src/outpost_armour.h (tests/test_outpost_armour.py builds and runs it). */
#include <stdio.h>
#include <string.h>
#include "outpost_armour.h"
#include "outpost_chain.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

int main(void) {
    {   /* her rule 2026-10-27: MARK V at C05 (THE RUBBLE), MARK VI at C15 (THE SWAMP), from the chain mask (contract n = bit n - 1) */
        const uint32_t c4 = 0xFu, c5 = 0x1Fu, c14 = 0x3FFFu, c15 = 0x7FFFu;
        CHECK(OA_CHAIN_MARK_V == 5 && OA_CHAIN_MARK_VI == 15, "unlock contracts");
        CHECK(!strcmp(opc_get(OA_CHAIN_MARK_V)->place, "THE RUBBLE") && !strcmp(opc_get(OA_CHAIN_MARK_VI)->place, "THE SWAMP") && OA_CHAIN_MARK_VI == OPC_DISC1_LAST + 1, "C05 THE RUBBLE, C15 THE SWAMP (the first of disc 2)");
        CHECK(oa_tier_of_chain(0) == 0 && oa_tier_of_chain(c4) == 0 && oa_tier_of_chain(c5) == 1 && oa_tier_of_chain(c14) == 1 && oa_tier_of_chain(c15) == 2 && oa_tier_of_chain(0x7FFFFFFu) == 2, "tier from the chain");
        CHECK(oa_tier_of_chain(1u << 4) == 1 && oa_tier_of_chain(1u << 14) == 2 && oa_tier_of_chain(~(1u << 4 | 1u << 14)) == 0, "only C05 and C15 count; C15 alone (an odd save) is MARK VI");
        CHECK(oa_tier_for(0, 0) == 0 && oa_tier_for(c5, 0) == 1 && oa_tier_for(c15, 1) == 2 && oa_tier_for(0, 1) == 1 && oa_tier_for(c5, 2) == 2 && oa_tier_for(0, 9) == 0, "the save's tier byte is a floor (never demoted); a bad byte reads 0");
        CHECK(oa_armour_up(oa_tier_for(c4, 0), oa_tier_for(c5, 0), 1) == 1 && oa_armour_up(oa_tier_for(c14, 0), oa_tier_for(c15, 0), 1) == 2 && oa_armour_up(1, 1, 1) == -1 && oa_armour_up(0, 2, 1) == 2, "armour up on the clear that crosses C05 / C15");
        CHECK(oa_armour_up(1, 2, 0) == -1 && oa_armour_up(0, 2, 0) == 1, "no second model: MARK V at most, no page for MARK VI");
        CHECK(oa_service_percent(0, 0) == 0 && oa_service_percent(0x3u, 0) == 40 && oa_service_percent(c5, 1) == 0 && oa_service_percent(c5 | 0x3E0u, 1) == 50 && oa_service_percent(c15, 2) == 100 && oa_service_percent(0, 1) == 0, "service bar");
        CHECK(oa_next_contract(0) == 5 && oa_next_contract(1) == 15 && oa_next_contract(2) == 0, "next");
    }
    CHECK(oa_shown_tier(2, 0) == 1 && oa_shown_tier(2, 1) == 2 && oa_shown_tier(1, 0) == 1 && oa_shown_tier(0, 0) == 0 && oa_shown_tier(9, 1) == 2, "shown tier");
    CHECK(oa_add_earned(10, 5) == 15 && oa_add_earned(OA_EARNED_MAX - 1, 5) == OA_EARNED_MAX && oa_add_earned(OA_EARNED_MAX, 1) == OA_EARNED_MAX, "earned saturates, never goes down");
    for (int female = 0; female < 2; female++) {
        const oa_body_t v = oa_body(OA_VOLUNTEER, female, "MAY");
        CHECK(ob_bodies[v.body].cls == (female ? OB_CLASS_MARINE_F : OB_CLASS_MARINE_M) && !v.spartan && !v.alt_body, "volunteer is a marine %d", female);
        CHECK(!oa_takes_colour(&v), "marine has no colour copy");
        const oa_body_t m5 = oa_body(OA_MARK_V, female, "MAY");
        CHECK(m5.body == (female ? OB_SPARTAN_F : OB_SPARTAN_M) && m5.spartan && !m5.alt_body && oa_takes_colour(&m5), "mark v %d", female);
        const oa_body_t m6 = oa_body(OA_MARK_VI, female, "MAY");
        CHECK(m6.alt_body == !female && m6.body == (female ? OB_SPARTAN_F_MARK_VI : OB_SPARTAN_M), "mark vi %d", female);
        CHECK(oa_takes_colour(&m6), "the Mark VI takes the player's swatch like the Mark V");
    }
    CHECK(oa_body(0, 0, "MAY").body == oa_body(0, 0, "MAY").body, "stable");
    int seen[OB_BODIES] = { 0 };
    for (char a = 'A'; a <= 'Z'; a++) { const char t[3] = { a, 'X', '1' }; seen[oa_body(0, 1, t).body] = 1; }
    CHECK(seen[OB_MARINE_F_LAURA] + seen[OB_MARINE_F_LORRAINE] + seen[OB_MARINE_F_MICHELLE] >= 2, "heads vary");
    for (int i = 0; i < OB_BODIES; i++) if (seen[i]) CHECK(ob_bodies[i].cls == OB_CLASS_MARINE_F, "female volunteer only wears a female marine");
    {   /* the player's 8 swatches: distinct recruit palette entries, never a companion's colour, rows inside the recruit range */
        unsigned seen = 0;
        for (unsigned k = 0; k < OB_PLAYER_SWATCHES; k++) {
            const uint8_t idx = ob_player_swatch[k], row = ob_player_row(k);
            CHECK(idx < OB_RECRUIT_COLOURS && !(seen & (1u << idx)), "swatch %u", k);
            seen |= 1u << idx;
            const uint32_t c = ob_recruit_palette[idx];
            CHECK(c != OB_BLUE && c != OB_RED && c != OB_WHITE, "swatch %u is a companion's colour", k);
            CHECK(row == OB_RECRUIT_ROW0 + idx && row < OB_COMPANION_ROW0, "swatch row %u", k);
        }
        CHECK(ob_player_row(OB_PLAYER_SWATCHES) == OB_NO_CC_ROW, "no swatch past 8");
        for (unsigned k = 0; k < OB_PLAYER_SWATCHES; k++) CHECK(ob_player_swatch_nearest(ob_recruit_palette[ob_player_swatch[k]]) == k, "nearest of swatch %u is itself", k);
        CHECK(ob_player_swatch_nearest(0xff101010u) == 0 && ob_player_swatch_nearest(0xffffd040u) == 1, "nearest: black is charcoal, yellow is gold");
        static const char *tags[] = { "MAY", "ZED", "A1B", "REEF", "KILN", "QUILL", "XYZ" };
        for (unsigned i = 0; i < sizeof(tags) / sizeof(tags[0]); i++) {
            const uint8_t row = ob_tag_row(tags[i]);
            const uint32_t c = ob_recruit_palette[row - OB_RECRUIT_ROW0];
            CHECK(row >= OB_RECRUIT_ROW0 && row < OB_COMPANION_ROW0 && c != OB_BLUE && c != OB_RED && c != OB_WHITE && ob_tag_row(tags[i]) == row, "tag row %s", tags[i]);
        }
    }
    {   /* the campaign setting: ignored in OUTPOST, read outside it */
        const oa_body_t m6 = oa_body(OA_MARK_VI, 0, "MAY"), m5 = oa_body(OA_MARK_V, 0, "MAY");
        CHECK(oa_alt_chief_wanted(1, 0, &m6) == 1 && oa_alt_chief_wanted(1, 1, &m5) == 0 && oa_alt_chief_wanted(0, 1, &m5) == 1 && oa_alt_chief_wanted(0, 0, &m6) == 0, "setting ignored in OUTPOST");
    }
    if (fails) { printf("outpost_armour_test: %d FAILED\n", fails); return 1; }
    printf("outpost_armour_test: ok\n");
    return 0;
}

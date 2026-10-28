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
        const oa_body_t v = oa_body(OA_VOLUNTEER, female, "MAYA");
        CHECK(ob_bodies[v.body].cls == (female ? OB_CLASS_MARINE_F : OB_CLASS_MARINE_M) && !v.spartan && !v.alt_body, "volunteer is a marine %d", female);
        CHECK(!oa_takes_colour(&v), "marine has no colour copy");
        const oa_body_t m5 = oa_body(OA_MARK_V, female, "MAYA");
        CHECK(m5.body == (female ? OB_SPARTAN_F : OB_SPARTAN_M) && m5.spartan && !m5.alt_body && oa_takes_colour(&m5), "mark v %d", female);
        const oa_body_t m6 = oa_body(OA_MARK_VI, female, "MAYA");
        CHECK(m6.alt_body == !female && m6.body == (female ? OB_SPARTAN_F_MARK_VI : OB_SPARTAN_M), "mark vi %d", female);
        CHECK(oa_takes_colour(&m6), "the Mark VI takes the player's swatch like the Mark V");
    }
    CHECK(oa_body(0, 0, "MAYA").body == oa_body(0, 0, "MAYA").body, "stable");
    int seen[OB_BODIES] = { 0 };
    for (char a = 'A'; a <= 'Z'; a++) { const char t[4] = { a, 'X', '1', 'Q' }; seen[oa_body(0, 1, t).body] = 1; }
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
        static const char *tags[] = { "MAYA", "ZEDX", "A1B2", "REEF", "KILN", "QUILL", "XYZ9" };
        for (unsigned i = 0; i < sizeof(tags) / sizeof(tags[0]); i++) {
            const uint8_t row = ob_tag_row(tags[i]);
            const uint32_t c = ob_recruit_palette[row - OB_RECRUIT_ROW0];
            CHECK(row >= OB_RECRUIT_ROW0 && row < OB_COMPANION_ROW0 && c != OB_BLUE && c != OB_RED && c != OB_WHITE && ob_tag_row(tags[i]) == row, "tag row %s", tags[i]);
        }
    }
    {   /* the campaign setting: ignored in OUTPOST, read outside it */
        const oa_body_t m6 = oa_body(OA_MARK_VI, 0, "MAYA"), m5 = oa_body(OA_MARK_V, 0, "MAYA");
        CHECK(oa_alt_chief_wanted(1, 0, &m6) == 1 && oa_alt_chief_wanted(1, 1, &m5) == 0 && oa_alt_chief_wanted(0, 1, &m5) == 1 && oa_alt_chief_wanted(0, 0, &m6) == 0, "setting ignored in OUTPOST");
    }
    {   /* GRUNT (Halo: DCE DEPARTURE): a banned or reserved callsign (LOSR itself is reserved) is drawn as the pink Covenant grunt, whatever the gender and tier; the saved tag is never touched.
         * The tags are unterminated char[4], as the save carries them; shorter ones are NUL padded. */
        static const char refused[][4] = { { 'L', 'O', 'S', 'R' }, { 'A', 'N', 'A', 'L' }, { 'N', 'C', 'S', 'T' }, { 'F', 'A', 'G', 'G' }, { 'F', 'A', 'G', 0 }, { 'N', 'I', 'G', 'R' },
                                           { 'R', 'A', 'P', 'E' }, { 'P', 'E', 'D', 'O' }, { 'R', 'E', 'E', 'F' }, { 'K', 'I', 'L', 'N' }, { 'H', 'A', 'S', 'P' }, { 'F', '-', 'A', 'G' }, { 'F', 'A', 'G', 'S' },
                                           { 'a', 'n', 'a', 'l' }, { 'l', 'o', 's', 'r' }, { 'f', '-', 'a', 'g' }, { 'K', 'i', 'l', 'n' } };
        static const char clean[][4] = { { 'M', 'A', 'Y', 'A' }, { 'C', 'O', 'O', 'L' }, { 'C', 'U', 'M', '1' }, { 'S', 'G', '-', '1' }, { 'A', '1', 'B', '2' }, { 'W', 'X', 'Y', 'Z' } };
        static const unsigned tiers[] = { 0, 1, 2, 9 };   /* 9: a garbage tier (the save's byte, before oa_shown_tier) */
        for (unsigned t = 0; t < sizeof(refused) / sizeof(refused[0]); t++) {
            char name[5] = { refused[t][0], refused[t][1], refused[t][2], refused[t][3], 0 };
            CHECK(oc_class(name) >= OC_BANNED, "%s is refused by the callsign rules", name);
            for (int female = 0; female < 2; female++) for (unsigned k = 0; k < sizeof(tiers) / sizeof(tiers[0]); k++) {
                char tag[4];
                memcpy(tag, refused[t], 4);
                const oa_body_t g = oa_body(tiers[k], female, tag);
                CHECK(g.body == OB_GRUNT && g.grunt == 1 && !g.alt_body && !g.spartan, "%s female %d tier %u is the grunt", name, female, tiers[k]);
                CHECK(!oa_takes_colour(&g) && !oa_alt_chief_wanted(1, 1, &g) && !oa_alt_chief_wanted(1, 0, &g), "%s: no swatch, no alternate Chief (even with the campaign setting on)", name);
                CHECK(ob_bodies[g.body].row == 8u && ob_body_scale(g.body) > 0.5f && ob_body_scale(g.body) < 0.95f, "%s: the grunt row at its real size", name);
                CHECK(!memcmp(tag, refused[t], 4), "%s: oa_body rewrote the tag", name);   /* the saved callsign stays what it was */
            }
            CHECK(!strcmp(oc_label(name), "LOSR"), "%s: the label the others read is LOSR", name);
        }
        for (unsigned t = 0; t < sizeof(clean) / sizeof(clean[0]); t++) {
            char name[5] = { clean[t][0], clean[t][1], clean[t][2], clean[t][3], 0 };
            CHECK(oc_class(name) < OC_BANNED && !strcmp(oc_label(name), name), "%s is not refused", name);
            for (int female = 0; female < 2; female++) for (unsigned k = 0; k < sizeof(tiers) / sizeof(tiers[0]); k++) {
                const oa_body_t b = oa_body(tiers[k], female, clean[t]);
                CHECK(b.body != OB_GRUNT && !b.grunt, "%s female %d tier %u must not be the grunt", name, female, tiers[k]);
                CHECK(ob_body_scale(b.body) == 1.0f, "%s: drawn at the Chief's size", name);
            }
        }
        /* the two ways of asking agree: oc_label says LOSR (or the tag changed) exactly when oa_body says grunt, over every tag of the shape ?? + "AG" */
        for (char a = 'A'; a <= 'Z'; a++) for (char b = 'A'; b <= 'Z'; b++) {
            const char tag[4] = { a, b, 'A', 'G' };
            const char nm[5] = { a, b, 'A', 'G', 0 };
            CHECK((oa_body(1, 0, tag).body == OB_GRUNT) == (strcmp(oc_label(nm), nm) != 0), "%s: grunt and LOSR disagree", nm);
        }
        CHECK(oa_body(1, 0, NULL).body == OB_SPARTAN_M, "no tag: not refused");
    }
    if (fails) { printf("outpost_armour_test: %d FAILED\n", fails); return 1; }
    printf("outpost_armour_test: ok\n");
    return 0;
}

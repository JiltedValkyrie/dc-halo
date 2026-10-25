/* tests/outpost_codex_test <fonts.pak>: src/outpost_persona.h (the people's facts) and src/outpost_codex.h (the 21 codex cards, the reward entry's text): every card complete and plain ASCII,
 * the lengths the CODEX page can wrap, the shape of the cast (11 Spartans, 9 marines, 8 women, 12 men; voices, interests, flirts), the main companions read from firefight_bots.h, the reward
 * text inside the reader's column with the real font. */
#include <stdio.h>
#include <string.h>
#include "font.h"
#include "outpost_codex.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static int plain(const char *s) {
    if (!s || !*s) return 0;
    for (; *s; s++) if ((unsigned char)*s < 0x20 || (unsigned char)*s > 0x7e) return 0;
    return 1;
}
static int bits(unsigned v) { int n = 0; for (; v; v &= v - 1u) n++; return n; }

int main(int argc, char **argv) {
    if (argc < 2 || font_load(argv[1]) != 0) { printf("usage: outpost_codex_test fonts.pak\n"); return 2; }

    /* the cards: complete, plain, bounded, each its own */
    size_t longest[8] = { 0 };
    for (int id = 0; id < OCX_CARDS; id++) {
        ocx_card_t c;
        CHECK(ocx_card(id, &c));
        const char *f[9] = { c.full, c.rank_role, c.hometown, c.relationship, c.driving, c.saying, c.fight_tell, c.backstory, c.namesake };
        for (int k = 0; k < 9; k++) {
            CHECK(plain(f[k]));
            if (k) { const size_t n = strlen(f[k]); if (n > longest[k - 1]) longest[k - 1] = n; }
            if (!plain(f[k])) printf("  card %d field %d\n", id, k);
        }
        CHECK((id == OPX_SIM && c.age == 0) || (id != OPX_SIM && c.age >= 18 && c.age <= 70));
        CHECK(strlen(c.full) <= 24 && strlen(c.rank_role) <= 64 && strlen(c.hometown) <= 48 && strlen(c.relationship) <= 120 && strlen(c.driving) <= 90 && strlen(c.saying) <= 50 &&
              strlen(c.fight_tell) <= 150 && strlen(c.backstory) <= 700 && strlen(c.namesake) <= 440);
        if (id >= 3 && id < OPX_SIM) {
            char want[32];
            snprintf(want, sizeof(want), "So %s ", opx_people[id].callsign);
            CHECK(strstr(c.namesake, want) != NULL);    /* every namesake ends on the callsign's trait */
            CHECK(strstr(c.backstory, "Chief") == NULL || id == 9);   /* the Chief is a name in stories, only one bot claims to have served in sight of him */
        }
        for (int o = 0; o < id; o++) {
            ocx_card_t d;
            ocx_card(o, &d);
            CHECK(strcmp(c.full, d.full) != 0 && strcmp(c.backstory, d.backstory) != 0 && strcmp(c.namesake, d.namesake) != 0);
        }
    }
    printf("longest: rank %zu home %zu rel %zu drive %zu say %zu tell %zu back %zu name %zu\n", longest[0], longest[1], longest[2], longest[3], longest[4], longest[5], longest[6], longest[7]);
    ocx_card_t bad;
    CHECK(!ocx_card(-1, &bad) && !ocx_card(OCX_CARDS, &bad));
    /* ids 0..2 are the main companions' own text */
    for (int id = 0; id < FFB_BOTS; id++) {
        ocx_card_t c;
        ocx_card(id, &c);
        CHECK(c.full == ffb_people[id].full && c.backstory == ffb_people[id].backstory && c.namesake == ffb_people[id].namesake && c.age == ffb_people[id].age);
        CHECK(!strcmp(opx_people[id].callsign, ffb_people[id].name) && opx_people[id].talk == ffb_people[id].talk);
    }
    CHECK(strstr(ffb_people[1].backstory, "on the ring when it fell") != NULL);   /* KILN was on the ring (the story draft's liberty 12) */

    /* the cast */
    int spartans = 0, marines = 0, women = 0, men = 0, voices[OPX_VOICES] = { 0 }, flirts = 0;
    for (int id = 0; id < OPX_SIM; id++) {
        const opx_person_t *p = &opx_people[id];
        CHECK(plain(p->callsign) && strlen(p->callsign) <= 8 && p->kind != OPX_K_SIM && p->voice < OPX_VOICES && p->talk >= 1 && p->talk <= 4);
        if (p->kind == OPX_K_SPARTAN) spartans++; else marines++;
        if (p->gender == OPX_FEMALE) women++; else men++;
        voices[p->voice]++;
        CHECK(bits(p->interests) >= 3 && bits(p->interests) <= 4);
        CHECK((p->flirt != 0) == (p->interested_in != 0) && p->interested_in <= 3u);
        flirts += p->flirt;
        CHECK(p->unlock_arena >= (id == 0 ? 0 : 1) && p->unlock_arena <= 7);
        CHECK(plain(p->skill));
        for (int o = 0; o < id; o++) CHECK(strcmp(p->callsign, opx_people[o].callsign) != 0);
    }
    CHECK(spartans == 11 && marines == 9 && women == 8 && men == 12);
    for (int v = 0; v < OPX_VOICES; v++) CHECK(voices[v] >= 3 && voices[v] <= 4);
    CHECK(flirts >= 6 && flirts <= 10);
    CHECK(opx_people[OPX_SIM].kind == OPX_K_SIM && opx_people[OPX_SIM].interests == 0 && opx_people[OPX_SIM].flirt == 0 && opx_people[OPX_SIM].unlock_arena == 8 && !strcmp(opx_people[OPX_SIM].callsign, OCX_SIM_NAME));
    /* no bot is unlocked twice; the 19 unlocks fill the plan's table: every arena 1..7 with its three sides, KESTREL YARD and PURGATORY one short (the base and a facility slot) */
    int per[9][3] = { { 0 } }, total = 0;
    for (int id = 1; id < OPX_SIM; id++) {
        const opx_person_t *p = &opx_people[id];
        CHECK(p->unlock_side <= OPX_SIDE_FORERUNNER);
        per[p->unlock_arena][p->unlock_side]++;
        total++;
    }
    for (int a = 1; a <= 7; a++) for (int s = 0; s < 3; s++) CHECK(per[a][s] <= 1);
    CHECK(total == 19 && per[3][OPX_SIDE_FORERUNNER] == 0 && per[7][OPX_SIDE_FORERUNNER] == 0);
    for (int a = 1; a <= 7; a++) if (a != 3 && a != 7) for (int s = 0; s < 3; s++) CHECK(per[a][s] == 1);

    /* archetypes -> voices: all six voices are reachable */
    int seen[OPX_VOICES] = { 0 };
    for (int a = 0; a < OPX_ARCHETYPES; a++) seen[opx_archetype_voice[a]] = 1;
    for (int v = 0; v < OPX_VOICES; v++) CHECK(seen[v]);

    /* the profile's choices */
    for (int i = 0; i < OPX_INTERESTS; i++) CHECK(plain(opx_interest_name[i]) && strlen(opx_interest_name[i]) <= 16);
    for (int b = 0; b < OPX_BACKSTORY; b++) {
        CHECK(plain(opx_backstory_title[b]));
        for (int o = 0; o < OPX_B_OPTIONS; o++) CHECK(plain(opx_backstory_option[b][o]) && strlen(opx_backstory_option[b][o]) <= 30);
    }
    CHECK(OPX_INTERESTS == 16 && OPX_I(OPX_I_QUIET) == 0x8000u);

    /* the reward entry's text fits the reader's column (266 px, the small face at 100 %), is upper case, and says what the story says */
    CHECK(OCX_SIM_UNLOCK_LINES >= 5);
    int saw_record = 0, saw_sim = 0;
    for (int i = 0; i < OCX_SIM_UNLOCK_LINES; i++) {
        const char *l = ocx_sim_unlock[i];
        CHECK(plain(l) && strlen(l) <= 40 && font_width_scaled(FONT_SMALL, l, 100) <= 266);
        for (const char *q = l; *q; q++) CHECK(!(*q >= 'a' && *q <= 'z'));
        if (strstr(l, "RECORD")) saw_record = 1;
        if (strstr(l, "CHIEF (SIM)")) saw_sim = 1;
    }
    CHECK(saw_record && saw_sim);
    CHECK(font_width_scaled(FONT_SMALL, OCX_SIM_LOCKED_HINT, 100) <= 266);

    if (failures) { printf("outpost_codex_test: %d failures\n", failures); return 1; }
    printf("outpost_codex_test: ok\n");
    return 0;
}

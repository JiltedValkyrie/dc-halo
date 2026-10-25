/* Host test of src/outpost_roster_data.h (tests/test_outpost_roster.py builds and runs it with the path of a freshly built outpost_roster.bin). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "outpost_bodies.h"
#include "outpost_roster_data.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = (size_t)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = (uint8_t *)malloc(*n ? *n : 1);
    if (fread(d, 1, *n, f) != *n) { fclose(f); free(d); return NULL; }
    fclose(f);
    return d;
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: outpost_roster_test outpost_roster.bin\n"); return 2; }

    /* the table: ids, unique callsigns, 8 women / 12 men among the 20 recruitable, each id has exactly one unlock source */
    unsigned women = 0, men = 0, spartans = 0, marines = 0, starts = 0;
    for (unsigned i = 0; i < OPR_COUNT; i++) {
        const opr_row_t *r = &opr_rows[i];
        CHECK(r->id == i + 1, "id of row %u is %u", i, r->id);
        for (unsigned j = 0; j < i; j++) CHECK(strcmp(r->callsign, opr_rows[j].callsign), "callsign %s twice", r->callsign);
        CHECK(r->talk >= 1 && r->talk <= 4 && r->drive_skill <= 3 && r->flirt <= 1, "%s ranges", r->callsign);
        const unsigned bits = (unsigned)__builtin_popcount(r->interests);
        CHECK(i == OPR_COUNT - 1 ? bits == 0 : bits >= 3 && bits <= 4, "%s has %u interests", r->callsign, bits);
        if (i < OPR_RECRUITABLE) { if (opr_is_female(r)) women++; else men++; if (opr_is_spartan(r)) spartans++; else marines++; }
        /* the voice follows the gender: women the two female banks, men the six male ones, the reward the CE Chief's */
        if (i < OPR_RECRUITABLE) CHECK(opr_is_female(r) ? r->voice_bank <= OPR_VOICE_MARINE_SASSY : r->voice_bank >= OPR_VOICE_MARINE_PEREZ && r->voice_bank <= OPR_VOICE_SGT_CAUTIOUS, "%s voice", r->callsign);
        else CHECK(r->voice_bank == OPR_VOICE_CE_CHIEF_HURT && (r->flags & OPR_F_REWARD), "reward row");
        /* its source: the start, or a contract slot whose table entry is this id */
        unsigned sources = 0;
        for (unsigned c = 0; c < OPR_CONTRACTS; c++) if (opr_unlock_of(c) == r->id) sources++;
        if (r->unlock_arena == OPR_NONE) { starts++; CHECK(sources == 0, "%s is the start and also unlocked", r->callsign); }
        else if (r->unlock_side == OPR_NONE) CHECK(sources == OPR_SIDE_FORERUNNER + 1u && opr_unlock_of(opr_contract(r->unlock_arena, 0)) == r->id, "%s any-side source", r->callsign);
        else CHECK(sources == 1 && opr_unlock_of(opr_contract(r->unlock_arena, r->unlock_side)) == r->id, "%s has %u sources", r->callsign, sources);
    }
    CHECK(women == 8 && men == 12, "women %u men %u", women, men);
    CHECK(spartans == 11 && marines == 9, "spartans %u marines %u", spartans, marines);
    CHECK(starts == 1 && opr_rows[0].unlock_arena == OPR_NONE, "REEF is the only start");
    CHECK(opr_unlock_of(opr_contract(OPR_ARENA_KESTREL_YARD, OPR_SIDE_FORERUNNER)) == OPR_UNLOCK_BASE, "BASE slot");
    CHECK(opr_unlock_of(opr_contract(OPR_ARENA_PURGATORY, OPR_SIDE_FORERUNNER)) == OPR_UNLOCK_UPGRADE, "upgrade slot");
    CHECK(opr_unlock_of(OPR_CONTRACTS) == 0, "past the slots");
    for (unsigned c = 0; c < OPR_CONTRACTS; c++) CHECK(opr_unlock_of(c) != 0, "slot %u opens nothing", c);

    /* the screen words: one per enum value */
    CHECK(sizeof(opr_skill_names) / sizeof(opr_skill_names[0]) == OPR_SKILLS && !strcmp(opr_skill_names[OPR_SKILL_MARKSMAN], "MARKSMAN"), "skill names");
    CHECK(sizeof(opr_arena_names) / sizeof(opr_arena_names[0]) == OPR_ARENAS && !strcmp(opr_arena_names[OPR_ARENA_KESTREL_YARD], "KESTREL YARD"), "arena names");
    CHECK(sizeof(opr_weapon_names) / sizeof(opr_weapon_names[0]) == OPR_WEAPON_NEEDLER + 1u && sizeof(opr_side_names) / sizeof(opr_side_names[0]) == 3u, "weapon / side names");
    CHECK(sizeof(opr_interest_names) / sizeof(opr_interest_names[0]) == 16u && sizeof(opr_drive_names) / sizeof(opr_drive_names[0]) == 3u, "interest / drive names");
    CHECK(!strcmp(opr_kind_tag[OPR_KIND_SP], "SP") && !strcmp(opr_kind_tag[OPR_KIND_MAR], "MAR") && !strcmp(opr_gender_tag[OPR_GENDER_F], "F"), "tags");

    /* the companions keep the FIREFIGHT slots' colours and the bodies' header (outpost_bodies.h) */
    for (unsigned k = 0; k < 3; k++) {
        CHECK(!strcmp(opr_rows[k].callsign, ob_companions[k].callsign), "companion %u", k);
        CHECK((opr_rows[k].flags & OPR_F_FIXED_COLOUR) && opr_rows[k].argb == ob_companions[k].argb, "companion %u colour", k);
    }

    /* the file: parses to the table, text for every field, truncation and damage refused */
    size_t n = 0;
    uint8_t *d = slurp(argv[1], &n);
    CHECK(d != NULL, "cannot read %s", argv[1]);
    if (!d) return 2;
    opr_row_t rows[OPR_COUNT];
    const uint8_t *pool = NULL;
    size_t pool_size = 0;
    CHECK(opr_parse(d, n, rows, &pool, &pool_size) == 0, "parse");
    if (pool) {
        CHECK(pool_size > 0 && pool_size < 0x10000, "pool %zu", pool_size);
        for (unsigned i = 0; i < OPR_COUNT; i++) {
            opr_row_t a = rows[i], b = opr_rows[i];
            a.text_off = b.text_off = 0;
            CHECK((!strcmp(a.callsign, b.callsign) && a.id == b.id && a.kind == b.kind && a.gender == b.gender && a.age == b.age && a.skill == b.skill
                  && a.pref_weapon == b.pref_weapon && a.drive_pref == b.drive_pref && a.drive_skill == b.drive_skill && a.voice_bank == b.voice_bank && a.talk == b.talk
                  && a.flirt == b.flirt && a.interested_in == b.interested_in && a.unlock_arena == b.unlock_arena && a.unlock_side == b.unlock_side && a.flags == b.flags
                  && a.argb == b.argb && a.interests == b.interests), "row %u differs from the table", i);
            for (unsigned f = 0; f < OPR_S_COUNT; f++) {
                const char *t = opr_text(pool, pool_size, &rows[i], f);
                CHECK(t != NULL && (const uint8_t *)t >= pool && (const uint8_t *)t < pool + pool_size, "text %u/%u outside the pool", i, f);
            }
            CHECK(opr_text(pool, pool_size, &rows[i], OPR_S_COUNT)[0] == 0, "past the last string");
        }
        printf("full %s | %s | %s\n", opr_text(pool, pool_size, &rows[0], OPR_S_FULL), opr_text(pool, pool_size, &rows[1], OPR_S_FULL), opr_text(pool, pool_size, &rows[2], OPR_S_FULL));
        printf("fight_tell FLINT %s\n", opr_text(pool, pool_size, &rows[3], OPR_S_FIGHT_TELL));
    }
    opr_row_t scratch[OPR_COUNT];
    const uint8_t *p2;
    size_t s2;
    for (size_t cut = 0; cut < n; cut += (cut < 900 ? 7 : 211)) CHECK(opr_parse(d, cut, scratch, &p2, &s2) != 0, "short file %zu accepted", cut);
    uint8_t *e = (uint8_t *)malloc(n);
    memcpy(e, d, n);
    e[0] = 'X';
    CHECK(opr_parse(e, n, scratch, &p2, &s2) != 0, "magic");
    memcpy(e, d, n); e[4] = 2;
    CHECK(opr_parse(e, n, scratch, &p2, &s2) != 0, "version");
    memcpy(e, d, n); e[5] = 20;
    CHECK(opr_parse(e, n, scratch, &p2, &s2) != 0, "count");
    memcpy(e, d, n); e[OPR_HEADER_BYTES + 3 * OPR_ROW_BYTES + 9] = 9;
    CHECK(opr_parse(e, n, scratch, &p2, &s2) != 0, "id");
    memcpy(e, d, n); e[OPR_HEADER_BYTES + 5 * OPR_ROW_BYTES] = 'a';
    CHECK(opr_parse(e, n, scratch, &p2, &s2) != 0, "callsign case");
    memcpy(e, d, n); e[OPR_HEADER_BYTES + 5 * OPR_ROW_BYTES + 13] = OPR_SKILLS;
    CHECK(opr_parse(e, n, scratch, &p2, &s2) != 0, "skill");
    memcpy(e, d, n); e[OPR_HEADER_BYTES + 5 * OPR_ROW_BYTES + 30] = 0xFF; e[OPR_HEADER_BYTES + 5 * OPR_ROW_BYTES + 31] = 0xFF;
    CHECK(opr_parse(e, n, scratch, &p2, &s2) != 0, "text offset past the pool");
    memcpy(e, d, n); e[n - 1] = 'x';   /* the pool's last string loses its NUL */
    CHECK(opr_parse(e, n, scratch, &p2, &s2) != 0, "unterminated pool");
    memcpy(e, d, n); e[8] = 0;   /* pool_off */
    CHECK(opr_parse(e, n, scratch, &p2, &s2) != 0, "pool_off");
    free(e);
    free(d);
    if (fails) { printf("outpost_roster_test: %d FAILED\n", fails); return 1; }
    printf("outpost_roster_test: ok\n");
    return 0;
}

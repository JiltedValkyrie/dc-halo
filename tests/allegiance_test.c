/* ai_allegiance / ai_allegiance_remove (docs/CAMPAIGN_RUNTIME.md "Lane B, wave 2"): the CAMP_ALLEGIANCE event row, the level glue that applies it, and the save word that keeps it.
 *
 * The level glue (script_allegiance, allegiance_pack, allegiance_apply) is src/level.c's own text: tests/test_campaign_allegiance.py slices it out of the file into
 * level_allegiance_block.h in a temporary directory and builds this file with that directory on the include path.
 *   gcc -std=gnu17 -O2 -ffast-math -Wall -Wextra -Werror -Isrc -Ithird_party/sh4zam/include -I<dir with level_allegiance_block.h> -Dmemalign(a,n)=malloc(n) \
 *       tests/allegiance_test.c src/campaign.c src/savegame.c src/gameplay.c src/weapon.c src/collision.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm
 * Prints "team N faction F" for the ten game teams (the Python test compares them with convert_campaign.py TEAM_FACTION), CAMP_ALLEGIANCE, then "allegiance: ok". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "campaign.h"
#include "gameplay.h"
#include "savegame.h"

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)

static gameplay_t gameplay;
#include "level_allegiance_block.h"

/* ---- the level glue ---- */
static int hostile(unsigned a, unsigned b) { return gameplay_factions_hostile(&gameplay, a, b); }

static void fresh(void) { gameplay_init(&gameplay, 1, 7); }

static void test_start_state(void) {
    fresh();
    for (unsigned a = GP_HUMAN; a < GP_FACTIONS; a++)
        for (unsigned b = GP_HUMAN; b < GP_FACTIONS; b++)
            CHECK(hostile(a, b) == (a != b));   /* game_allegiance_initialize_for_new_map: only the diagonal is friendly */
    CHECK(allegiance_pack(&gameplay) == 0);
    CHECK(!hostile(GP_NEUTRAL, GP_HUMAN) && !hostile(GP_HUMAN, GP_NEUTRAL));
}

static void test_script(void) {
    fresh();
    script_allegiance(5, 1, 1);                       /* c20: ai_allegiance sentinel player */
    CHECK(!hostile(GP_HUMAN, GP_SENTINEL) && !hostile(GP_SENTINEL, GP_HUMAN));
    CHECK(hostile(GP_COVENANT, GP_SENTINEL) && hostile(GP_FLOOD, GP_SENTINEL) && hostile(GP_HUMAN, GP_COVENANT) && hostile(GP_HUMAN, GP_FLOOD));   /* nothing else moved */
    CHECK(allegiance_pack(&gameplay) == (1u << 2));   /* pair 2 = human + sentinel */
    script_allegiance(1, 2, 1); script_allegiance(2, 1, 1); script_allegiance(0, 1, 1); script_allegiance(7, 3, 1); script_allegiance(1, 0, 1);   /* player+human: one faction; default and unused7 teams: neutral */
    script_allegiance(10, 1, 1); script_allegiance(1, 10, 1); script_allegiance(0xffffffffu, 1, 1);                                                     /* past the teams */
    CHECK(allegiance_pack(&gameplay) == (1u << 2) && hostile(GP_HUMAN, GP_COVENANT));
    /* c10: player+sentinel, human+sentinel (one pair here), player+human, player+flood, then the flood pair is removed again */
    fresh();
    script_allegiance(1, 5, 1); script_allegiance(2, 5, 1); script_allegiance(1, 2, 1); script_allegiance(1, 4, 1);
    CHECK(!hostile(GP_HUMAN, GP_SENTINEL) && !hostile(GP_HUMAN, GP_FLOOD) && hostile(GP_FLOOD, GP_SENTINEL) && hostile(GP_COVENANT, GP_HUMAN));
    CHECK(allegiance_pack(&gameplay) == ((1u << 1) | (1u << 2)));   /* human+flood, human+sentinel */
    script_allegiance(1, 4, 0);                                     /* ai_allegiance_remove player flood */
    CHECK(hostile(GP_HUMAN, GP_FLOOD) && hostile(GP_FLOOD, GP_HUMAN) && !hostile(GP_HUMAN, GP_SENTINEL));
    CHECK(allegiance_pack(&gameplay) == (1u << 2));
    script_allegiance(3, 5, 1);                                     /* covenant + sentinel */
    CHECK(!hostile(GP_COVENANT, GP_SENTINEL) && allegiance_pack(&gameplay) == ((1u << 2) | (1u << 5)));   /* pair 5 = covenant + sentinel */
    script_allegiance(3, 5, 0);
    CHECK(hostile(GP_COVENANT, GP_SENTINEL));
}

/* marine_suicidal (c10): OpenCE team unused6 (game.h index 6) is friendly to itself only (game_allegiance.c:142), so it is the sixth faction, hostile to every other team. No script allies it. */
static void test_unused6(void) {
    fresh();
    CHECK(gameplay_faction_of_team(6) == GP_UNUSED6 && gameplay_faction_of_team(7) == GP_NEUTRAL && GP_UNUSED6 == CAMPAIGN_FACTION_LAST);
    for (unsigned f = GP_HUMAN; f < GP_UNUSED6; f++) CHECK(hostile(GP_UNUSED6, f) && hostile(f, GP_UNUSED6));
    CHECK(!hostile(GP_UNUSED6, GP_UNUSED6) && !hostile(GP_UNUSED6, GP_NEUTRAL) && !hostile(GP_NEUTRAL, GP_UNUSED6));
    script_allegiance(6, 1, 1);                                     /* a script could ally it: pair 3 = human + unused6 */
    CHECK(!hostile(GP_UNUSED6, GP_HUMAN) && allegiance_pack(&gameplay) == (1u << 3) && hostile(GP_UNUSED6, GP_SENTINEL));
    script_allegiance(6, 5, 1);                                     /* sentinel + unused6 = the last pair, pair 9 */
    CHECK(allegiance_pack(&gameplay) == ((1u << 3) | (1u << 9)));
    script_allegiance(6, 1, 0);
    CHECK(hostile(GP_UNUSED6, GP_HUMAN) && allegiance_pack(&gameplay) == (1u << 9));
}

static void test_pack_and_apply(void) {
    for (unsigned bits = 0; bits < (1u << SAVE_ALLEGIANCE_PAIRS); bits++) {
        fresh();
        allegiance_apply(&gameplay, bits);
        CHECK(allegiance_pack(&gameplay) == bits);
        unsigned pair = 0;
        for (unsigned a = GP_HUMAN; a < GP_FACTIONS; a++)
            for (unsigned b = a + 1; b < GP_FACTIONS; b++, pair++)
                CHECK(hostile(a, b) == !((bits >> pair) & 1u) && hostile(b, a) == hostile(a, b));
    }
    fresh();
    allegiance_apply(&gameplay, 0xffffu);   /* bits above the ten are ignored: never a faction past the table */
    CHECK(allegiance_pack(&gameplay) == (1u << SAVE_ALLEGIANCE_PAIRS) - 1u);
    allegiance_apply(&gameplay, 0);         /* and apply clears what the state had: a load replaces the allegiance */
    CHECK(allegiance_pack(&gameplay) == 0);
}

/* The checkpoint is a copy of the whole gameplay_t (level.c save_checkpoint gameplay_copy; restore_checkpoint copies it back): the allegiance rides in it. */
static void test_checkpoint(void) {
    static gameplay_t checkpoint;
    fresh();
    script_allegiance(5, 1, 1);
    gameplay_copy(&checkpoint, &gameplay);   /* level.c save_checkpoint */
    script_allegiance(4, 1, 1);
    script_allegiance(5, 1, 0);
    CHECK(hostile(GP_HUMAN, GP_SENTINEL) && !hostile(GP_HUMAN, GP_FLOOD));
    gameplay_copy(&gameplay, &checkpoint);   /* a retry: the script returns to its instant too, so it makes the later pairs again */
    CHECK(!hostile(GP_HUMAN, GP_SENTINEL) && hostile(GP_HUMAN, GP_FLOOD));
}

/* A saved game: save_build writes allegiance_pack(&checkpoint.combat), save_apply allegiance_apply()s it into the fresh gameplay_init. */
static void test_save(void) {
    static uint8_t buffer[SAVE_MAX_BYTES + 64];
    save_t *a = calloc(1, sizeof(*a)), *b = calloc(1, sizeof(*b));
    fresh();
    script_allegiance(5, 1, 1); script_allegiance(4, 1, 1); script_allegiance(3, 4, 1);
    a->package_id = 77; a->allegiance = allegiance_pack(&gameplay);
    CHECK(a->allegiance == ((1u << 1) | (1u << 2) | (1u << 4)));   /* human+flood, human+sentinel, covenant+flood */
    size_t size = save_pack(a, buffer, sizeof(buffer));
    CHECK(size > 0 && save_unpack(b, buffer, size) == SAVE_OK && b->allegiance == a->allegiance);
    gameplay_init(&gameplay, 1, 7);          /* what save_apply does: a clean combat state, then the saved pairs */
    allegiance_apply(&gameplay, b->allegiance);
    CHECK(!hostile(GP_HUMAN, GP_SENTINEL) && !hostile(GP_HUMAN, GP_FLOOD) && !hostile(GP_COVENANT, GP_FLOOD) && hostile(GP_COVENANT, GP_SENTINEL) && hostile(GP_FLOOD, GP_SENTINEL));
    free(a); free(b);
}

/* ---- the event row ---- */
typedef struct { char magic[4]; uint32_t version, bytes, hash, count[9], flags, reserved[2]; } test_header_t;
static const campaign_spawn_t *pkg_spawns;   /* the spawn rows of the next load_package (none by default) */
static unsigned pkg_spawn_count;
static int load_package(campaign_t *c, const campaign_track_t *tracks, unsigned track_count, const campaign_instruction_t *code, unsigned code_count,
                        const campaign_predicate_t *predicates, unsigned predicate_count) {
    static float globals[CAMPAIGN_MAX_GLOBALS];
    char path[512];
    const char *dir = getenv("TEMP");
    size_t body_size = pkg_spawn_count * sizeof(campaign_spawn_t) + track_count * sizeof(*tracks) + code_count * sizeof(*code) + predicate_count * sizeof(*predicates) + sizeof(globals);
    unsigned char *body = malloc(body_size), *at = body;
    test_header_t h;
    uint32_t hash = 2166136261u;
    if (!dir) dir = getenv("TMPDIR");
    if (!dir) dir = "/tmp";
    snprintf(path, sizeof(path), "%s/campaign_allegiance_test.dccp", dir);
    memset(globals, 0, sizeof(globals));
    if (pkg_spawn_count) { memcpy(at, pkg_spawns, pkg_spawn_count * sizeof(campaign_spawn_t)); at += pkg_spawn_count * sizeof(campaign_spawn_t); }
    memcpy(at, tracks, track_count * sizeof(*tracks)); at += track_count * sizeof(*tracks);
    memcpy(at, code, code_count * sizeof(*code)); at += code_count * sizeof(*code);
    memcpy(at, predicates, predicate_count * sizeof(*predicates)); at += predicate_count * sizeof(*predicates);
    memcpy(at, globals, sizeof(globals));
    for (size_t i = 0; i < body_size; ++i) hash = (hash ^ body[i]) * 16777619u;
    memset(&h, 0, sizeof(h));
    memcpy(h.magic, "DCAM", 4); h.version = CAMPAIGN_VERSION; h.bytes = (uint32_t)(64 + body_size); h.hash = hash;
    h.count[3] = pkg_spawn_count; h.count[5] = track_count; h.count[6] = code_count; h.count[7] = predicate_count; h.count[8] = CAMPAIGN_MAX_GLOBALS;
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (!file) { free(body); return -2; }
    fwrite(&h, 1, sizeof(h), file); fwrite(body, 1, body_size, file); fclose(file);
    free(body);
    int result = campaign_load(c, path);
    remove(path);
    return result;
}

static void test_event_row(void) {
    static campaign_track_t one[1] = {{0, 3, 0, "a"}};
    static campaign_instruction_t code[3] = {{CAMP_OP_WAIT, 0, 1, 0, -1}, {CAMP_OP_EVENT, CAMP_ALLEGIANCE, 1, 5, 1.0f}, {CAMP_OP_END, 0, 0, 0, 0}};
    static const campaign_predicate_t wait[1] = {{CAMP_P_CONST, 0, 1}};
    campaign_t c = {0};
    struct { uint32_t team_a, team_b; float value; int ok; } rows[] = {
        {1, 5, 1.0f, 1}, {5, 1, 1.0f, 1}, {1, 4, 0.0f, 1}, {2, 5, 1.0f, 1}, {0, 0, 1.0f, 1}, {9, 9, 0.0f, 1},   /* any two game teams, create or remove */
        {10, 1, 1.0f, 0}, {1, 10, 1.0f, 0}, {0xffffffffu, 1, 1.0f, 0}, {1, 0xffffu, 0.0f, 0},                   /* past the ten teams */
        {1, 5, 0.5f, 0}, {1, 5, 2.0f, 0}, {1, 5, -1.0f, 0},                                                     /* create or remove only */
    };
    for (unsigned i = 0; i < sizeof(rows) / sizeof(rows[0]); ++i) {
        code[1].b = rows[i].team_a; code[1].c = rows[i].team_b; code[1].value = rows[i].value;
        CHECK(load_package(&c, one, 1, code, 3, wait, 1) == (rows[i].ok ? 0 : -1));
        campaign_free(&c);
    }
    /* a good row runs: the event arrives with the teams and the flag, the ack takes it, the campaign state keeps nothing of it */
    code[1].b = 1; code[1].c = 5; code[1].value = 1.0f;
    CHECK(load_package(&c, one, 1, code, 3, wait, 1) == 0);
    campaign_start(&c, 1);
    static const float at[3] = {0, 0, 0};
    campaign_update(&c, 1.0f / 30.0f, at);
    const campaign_event_t *e = campaign_event(&c);
    CHECK(e && e->type == CAMP_ALLEGIANCE && e->arg == 1 && e->aux == 5 && e->value == 1.0f);
    if (e) CHECK(campaign_ack(&c, e->id) == 0);
    campaign_free(&c);
    CHECK(CAMP_ALLEGIANCE == CAMP_VEHICLE + 1 && CAMPAIGN_GAME_TEAMS == 10);
}

/* CAMPAIGN_VERSION 6: a spawn row's faction runs GP_NEUTRAL..GP_UNUSED6 (5); a faction past it is refused at load. */
static void test_spawn_faction(void) {
    static campaign_track_t one[1] = {{0, 2, 0, "a"}};
    static campaign_instruction_t code[2] = {{CAMP_OP_WAIT, 0, 1, 0, -1}, {CAMP_OP_END, 0, 0, 0, 0}};
    static const campaign_predicate_t wait[1] = {{CAMP_P_CONST, 0, 1}};
    static campaign_spawn_t row;
    campaign_t c = {0};
    memset(&row, 0, sizeof(row));
    row.encounter = 0; row.kind = GP_MARINE;
    pkg_spawns = &row; pkg_spawn_count = 1;
    for (uint32_t faction = 0; faction <= CAMPAIGN_FACTION_LAST + 2; faction++) {
        row.faction = faction;
        CHECK(load_package(&c, one, 1, code, 2, wait, 1) == (faction <= CAMPAIGN_FACTION_LAST ? 0 : -1));
        campaign_free(&c);
    }
    pkg_spawns = NULL; pkg_spawn_count = 0;
    CHECK(CAMPAIGN_FACTION_LAST == 5 && CAMPAIGN_VERSION == 6 && CAMPAIGN_MAX_TRACKS == 192);
}

int main(void) {
    for (int team = 0; team < CAMPAIGN_GAME_TEAMS; team++) printf("team %d faction %d\n", team, gameplay_faction_of_team(team));
    printf("CAMP_ALLEGIANCE %d\n", CAMP_ALLEGIANCE);
    test_start_state();
    test_script();
    test_unused6();
    test_pack_and_apply();
    test_checkpoint();
    test_save();
    test_event_row();
    test_spawn_faction();
    if (failed) { printf("allegiance: FAILED\n"); return 1; }
    printf("allegiance: ok\n");
    return 0;
}

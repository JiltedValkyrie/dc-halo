/* Host test for src/outpost_voice.c (tests/test_outpost_voice.py compiles and runs it with a DCOV fixture made by tools/assets/h2snd.py pack_dcov).
 * The sound core is faked: a budget, resident bytes, a block index, sfx_preload_block that fails whole when the block does not fit.
 *   outpost_voice_test.exe <good.bin> <truncated.bin> <bad_magic.bin> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "outpost_voice.h"
#include "sfx.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* ---- fake sound core ---- */
static uint32_t budget = 1000000, resident;
static int duration_ms = 600, loads;
static char loaded[16][17];
typedef struct { const char *name; uint32_t first, count, bytes; } fake_block_t;
/* the fixture's blocks: voice v full = ov_v<v>_f (index 2v), trimmed = ov_v<v>_t (index 2v+1), sizes the fixture file says */
static fake_block_t blocks[32];
static unsigned block_total;
uint32_t sfx_budget_bytes(void) { return budget; }
uint32_t sfx_resident_bytes(void) { return resident; }
uint32_t sfx_duration_ms(uint32_t tag) { (void)tag; return (uint32_t)duration_ms; }
int sfx_block_find(const char *name, sfx_block_t *out) {
    for (unsigned i = 0; i < block_total; i++)
        if (!strcmp(blocks[i].name, name)) {
            if (out) { memset(out, 0, sizeof(*out)); strncpy(out->name, name, 16); out->first = blocks[i].first; out->count = blocks[i].count; }
            return (int)i;
        }
    return -1;
}
int sfx_preload_block(uint32_t first, uint32_t count) {
    for (unsigned i = 0; i < block_total; i++)
        if (blocks[i].first == first && blocks[i].count == count) {
            if (resident + blocks[i].bytes > budget) return -1;   /* fails whole */
            resident += blocks[i].bytes;
            if (loads < 16) strncpy(loaded[loads], blocks[i].name, 16);
            loads++;
            return (int)count;
        }
    return -1;
}

static uint8_t *read_all(const char *path, unsigned *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = (unsigned)ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n);
    if (fread(b, 1, *n, f) != *n) { fclose(f); free(b); return NULL; }
    fclose(f);
    return b;
}

static void make_blocks(void) {
    block_total = 0;
    for (unsigned v = 0; v < ov_voice_count(); v++)
        for (unsigned f = 0; f < OV_FORMS; f++) {
            const ov_voice_t *vo = ov_voice(v);
            blocks[block_total] = (fake_block_t){ vo->form[f].block, block_total * 4u, 4u, vo->form[f].bytes };
            block_total++;
        }
}

static void reset_core(void) { resident = 0; loads = 0; budget = 1000000; duration_ms = 600; }

int main(int argc, char **argv) {
    if (argc < 4) { printf("usage: outpost_voice_test good truncated bad_magic\n"); return 2; }
    unsigned n = 0, n2 = 0, n3 = 0;
    uint8_t *good = read_all(argv[1], &n), *trunc = read_all(argv[2], &n2), *bad = read_all(argv[3], &n3);
    CHECK(good && trunc && bad, "fixtures");

    /* ---- the table ---- */
    CHECK(ov_parse(trunc, n2) == -1 && ov_voice_count() == 0, "a truncated table is refused");
    CHECK(ov_parse(bad, n3) == -1 && ov_voice_count() == 0, "a bad magic is refused");
    CHECK(ov_parse(NULL, 0) == -1, "null");
    CHECK(ov_parse(good, n) == 0 && ov_voice_count() == 3, "three fixture voices, got %u", ov_voice_count());
    CHECK(!strcmp(ov_voice(0)->name, "marine_perez") && ov_voice(0)->gender == 0, "voice 0");
    CHECK(ov_voice(2)->gender == 1, "voice 2 is female");
    CHECK(ov_voice(0)->form[0].tags[OV_HURT] == 1000 && ov_voice(0)->form[1].tags[OV_TAUNT] == 0, "tags: full has taunt, trimmed has none");
    CHECK(ov_voice(3) == NULL, "out of range");
    CHECK(ov_load("no/such/file.bin") == -1 && ov_voice_count() == 0, "a missing file leaves it silent");

    /* ---- seeds: stable, within the gender ---- */
    for (uint32_t s = 0; s < 100; s++) {
        CHECK(ov_pick(0, s) < OV_MALE_COUNT && ov_pick(1, s) >= OV_FEMALE_FIRST && ov_pick(1, s) < OV_VOICES, "pick %u", (unsigned)s);
        CHECK(ov_pick(0, s) == ov_pick(0, s), "stable");
    }
    unsigned seen = 0;
    for (uint32_t s = 0; s < 12; s++) seen |= 1u << ov_pick(0, s);
    CHECK(seen == 0x3Fu, "every male voice is reachable: %x", seen);

    /* ---- load, plenty of room: everyone full ---- */
    ov_parse(good, n); make_blocks(); reset_core();
    uint8_t cast[OV_CAST] = { 0, 1, 2, OV_NONE };
    ov_set_cast(cast);
    CHECK(ov_prepare() == 3 && ov_ready(0) == 1 && ov_ready(1) == 1 && ov_ready(2) == 1 && ov_ready(3) == 0, "all full");
    CHECK(loads == 3 && !strcmp(loaded[0], ov_voice(0)->form[0].block), "the player's block loads first");

    /* ---- no cast: loads nothing (the default until the OUTPOST layer sets one) ---- */
    ov_parse(good, n); make_blocks(); reset_core();
    uint8_t none[OV_CAST] = { OV_NONE, OV_NONE, OV_NONE, OV_NONE };
    ov_set_cast(none);
    CHECK(ov_prepare() == 0 && loads == 0, "an empty cast loads nothing");
    CHECK(ov_say(0, OV_HURT, 100) == 0, "and says nothing");

    /* ---- the budget guard: the vehicle sound's room is never taken. fixture sizes: full 40000, trimmed 8000 (voice 0), 30000 / 6000 (1), 50000 / 9000 (2) ---- */
    ov_parse(good, n); make_blocks(); reset_core();
    ov_set_cast(cast);
    /* room for voice 0 full + margin, voice 1 trimmed + margin, nothing for voice 2 */
    resident = 0; budget = 40000 + OV_GUARD_MARGIN;
    CHECK(ov_prepare() == 1 && ov_ready(0) == 1 && ov_ready(1) == 0 && ov_ready(2) == 0, "only the player's voice fits: %u %u %u", ov_ready(0), ov_ready(1), ov_ready(2));
    ov_parse(good, n); make_blocks(); reset_core(); ov_set_cast(cast);
    budget = 40000 + 6000 + OV_GUARD_MARGIN + 4000;   /* voice 1 trimmed fits (26,384 >= 22,384), voice 2 trimmed does not (20,384 < 25,384) */
    CHECK(ov_prepare() == 2 && ov_ready(0) == 1 && ov_ready(1) == 2 && ov_ready(2) == 0, "voice 1 falls back to its trimmed block: %u %u %u", ov_ready(0), ov_ready(1), ov_ready(2));
    CHECK(resident == 40000 + 6000 && resident + OV_GUARD_MARGIN <= budget, "the margin is left free");
    ov_parse(good, n); make_blocks(); reset_core(); ov_set_cast(cast);
    budget = 1000;   /* the vehicle sound took everything: silent, nothing loaded */
    CHECK(ov_prepare() == 0 && loads == 0 && ov_say(0, OV_HURT, 10) == 0, "no room: silent");
    ov_parse(good, n); make_blocks(); reset_core(); ov_set_cast(cast);
    resident = 2000000; budget = 1000000;   /* resident above the budget must not wrap */
    CHECK(ov_prepare() == 0 && loads == 0, "over budget does not wrap");
    /* the order of loss: the highest slot first */
    ov_parse(good, n); make_blocks(); reset_core();
    uint8_t order[OV_CAST] = { 2, 0, 1, OV_NONE };   /* player voice 2 (50000), bots 0 (40000), 1 (30000) */
    ov_set_cast(order);
    budget = 50000 + 8000 + OV_GUARD_MARGIN + 3000;   /* the second seat gets its trimmed block (free 27,384 >= 24,384), the third does not (19,384 < 22,384) */
    CHECK(ov_prepare() == 2 && ov_ready(0) == 1 && ov_ready(1) == 2 && ov_ready(2) == 0, "player full (%u), bot 1 trimmed (%u), bot 2 silent (%u)", ov_ready(0), ov_ready(1), ov_ready(2));
    /* a block missing from the index is silent */
    ov_parse(good, n); make_blocks(); reset_core(); ov_set_cast(cast);
    block_total = 0;
    CHECK(ov_prepare() == 0 && loads == 0, "blocks the index does not name stay unloaded");
    /* two characters with one voice share it: one block read */
    ov_parse(good, n); make_blocks(); reset_core();
    uint8_t twin[OV_CAST] = { 0, 0, OV_NONE, OV_NONE };
    ov_set_cast(twin);
    CHECK(ov_prepare() == 1 && loads == 1 && ov_ready(0) == 1 && ov_ready(1) == 1, "shared voice loads once");
    CHECK(ov_say(0, OV_HURT, 100) == 1000 && ov_say(1, OV_HURT, 100) == 1000, "both characters speak with it");

    /* ---- speaking ---- */
    ov_parse(good, n); make_blocks(); reset_core(); ov_set_cast(cast); ov_prepare();
    duration_ms = 600;   /* 18 ticks */
    CHECK(ov_say(0, OV_HURT, 100) == 1000, "hurt");
    CHECK(ov_say(0, OV_HURT, 105) == 0, "the same line inside its cooldown (45 ticks)");
    CHECK(ov_say(0, OV_DEATH, 106) == 1001, "a death cuts a pain off");
    CHECK(ov_say(0, OV_HURT, 107) == 0, "a pain does not cut a death off");
    CHECK(ov_say(0, OV_HURT, 200) == 1000, "later, after both ended");
    CHECK(ov_say(0, OV_TAUNT, 400) == 1006 && ov_say(0, OV_TAUNT, 430) == 0 && ov_say(0, OV_TAUNT, 400 + 300 + 20) == 1006, "taunt cooldown 300 ticks");
    CHECK(ov_say(1, OV_SIGHTED, 100) == 2003 && ov_say(0, OV_SIGHTED, 100) == 1003, "each character has its own clock");
    CHECK(ov_say(0, OV_EVENTS, 100) == 0 && ov_say(OV_CAST, OV_HURT, 100) == 0 && ov_say(3, OV_HURT, 100) == 0, "bad arguments and an empty seat are silent");
    /* the trimmed form: a voice with only four events */
    ov_parse(good, n); make_blocks(); reset_core(); ov_set_cast(cast);
    budget = 40000 + 6000 + OV_GUARD_MARGIN + 4000;   /* voice 1 trimmed fits (26,384 >= 22,384), voice 2 trimmed does not (20,384 < 25,384) */
    ov_prepare();
    CHECK(ov_ready(1) == 2 && ov_say(1, OV_HURT, 50) != 0 && ov_say(1, OV_TAUNT, 50) == 0, "a trimmed voice speaks hurt, not taunt");
    CHECK(ov_say(1, OV_TAUNT, 50) == 0 && ov_say(1, OV_KILL, 50) == 0, "and no kill cheer");
    /* priorities and cooldowns: death first, nothing silent forever */
    for (unsigned e = 0; e < OV_EVENTS; e++) CHECK(ov_priority(e) > 0 && ov_priority(OV_DEATH) >= ov_priority(e), "priority %u", e);
    CHECK(ov_priority(OV_EVENTS) == 0 && ov_cooldown_ticks(OV_EVENTS) == 0 && ov_cooldown_ticks(OV_DEATH) == 0, "ranges");

    /* ---- the allies' events ---- */
    unsigned who[2], what[2];
    CHECK(ov_from_ally_event(OV_FFA_BOT_DOWN, 2, 1, who, what) == 2 && who[0] == 2 && what[0] == OV_HURT && who[1] == 1 && what[1] == OV_ALLYDOWN, "a bot down: it cries, a mate calls it");
    CHECK(ov_from_ally_event(OV_FFA_PLAYER_DOWN, 0, 3, who, what) == 2 && who[0] == 0 && what[0] == OV_HURT && who[1] == 3 && what[1] == OV_ALLYDOWN, "the player down");
    CHECK(ov_from_ally_event(OV_FFA_BOT_DOWN, 1, 0, who, what) == 1, "nobody else alive: no call");
    CHECK(ov_from_ally_event(OV_FFA_BOT_DEAD, 3, 0, who, what) == 1 && who[0] == 3 && what[0] == OV_DEATH, "dead");
    CHECK(ov_from_ally_event(OV_FFA_PLAYER_DEAD, 0, 0, who, what) == 1 && who[0] == 0 && what[0] == OV_DEATH, "the player dead");
    CHECK(ov_from_ally_event(OV_FFA_BOT_REVIVED, 2, 0, who, what) == 1 && who[0] == 2 && what[0] == OV_THANKS, "revived thanks");
    CHECK(ov_from_ally_event(OV_FFA_PLAYER_REVIVED, 0, 0, who, what) == 1 && what[0] == OV_THANKS, "the player revived");
    CHECK(ov_from_ally_event(OV_FFA_BOT_KILL, 1, 0, who, what) == 1 && what[0] == OV_KILL, "a bot kill cheer");
    CHECK(ov_from_ally_event(OV_FFA_REVIVING, 1, 0, who, what) == 0 && ov_from_ally_event(OV_FFA_FRIENDLY_FIRE, 1, 0, who, what) == 0, "no line for the others");
    CHECK(ov_from_ally_event(OV_FFA_BOT_DOWN, 9, 0, who, what) == 0, "a bad slot");

    free(good); free(trunc); free(bad);
    if (failures) { printf("outpost_voice_test: %d failures\n", failures); return 1; }
    printf("outpost_voice_test: ok\n");
    return 0;
}

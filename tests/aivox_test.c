/* Host test of src/aivox.c: the OpenCE unit speech rules (unit_test_speech priorities, override and queue tables), the pain timers
 * (the minor timer that counts down twice, the major one that never does), death / scream / sighted / idle speech, the scripted-line
 * gate, the team clocks and repeat delays, distance volume and pan, and the three live voices.
 * The sfx seam is faked: the test defines the sfx_* functions aivox.c calls.
 *   gcc -std=gnu17 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/aivox_test.c src/aivox.c -lm -o out/aivox_test.exe
 * Optional argument: a DCAV file written by tools/assets/aivox.py (tests/test_aivox.py) to check the two sides agree. */
#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "aivox.h"
#include "sfx.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; fprintf(stderr, "FAIL line %d: ", __LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

/* ---- fake sfx ---- */
typedef struct { uint32_t tag; int vol, pan, chan; } play_t;
static play_t plays[256];
static int nplays, next_chan = 10, stops[64], nstops;
static uint32_t durations_ms;   /* sfx_duration_ms result, 0: unknown */
static struct { char name[17]; uint32_t first, count; int in_area; int loads; } blocks[8];
static int nblocks;

int sfx_block_find(const char *name, sfx_block_t *out) {
    for (int i = 0; i < nblocks; i++)
        if (!strcmp(blocks[i].name, name)) {
            if (out) { memset(out, 0, sizeof(*out)); strcpy(out->name, name); out->first = blocks[i].first; out->count = blocks[i].count; }
            return i;
        }
    return -1;
}
int sfx_block_in_area(uint32_t i) { return i < (uint32_t)nblocks && blocks[i].in_area; }
int sfx_preload_block(uint32_t first, uint32_t count) {
    for (int i = 0; i < nblocks; i++) if (blocks[i].first == first) { blocks[i].loads++; return (int)count; }
    return -1;
}
int sfx_play(uint32_t tag, int volume, int pan) {
    plays[nplays] = (play_t){ tag, volume, pan, next_chan++ };
    return plays[nplays++].chan;
}
void sfx_stop(int chan) { stops[nstops++] = chan; }
uint32_t sfx_duration_ms(uint32_t tag) { (void)tag; return durations_ms; }

/* ---- a small DCAV table: voice 0 "grunt" (all slots), voice 1 "elite" (no 10/11/39), pool voices 2 and 3 ("mar_a", "mar_b") ---- */
enum { TAG_BASE = 1000 };
static uint8_t blob[4096];
static size_t blob_size;
static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }

typedef struct { uint8_t voc, exact; uint16_t ticks; } slotdef_t;
static void build_table(void) {
    static const slotdef_t grunt[] = { {0, 1, 60}, {1, 1, 60}, {6, 1, 30}, {7, 1, 40}, {8, 0, 30}, {10, 1, 50}, {11, 1, 50}, {14, 0, 50}, {15, 1, 60},
                                       {18, 0, 50}, {19, 0, 60}, {39, 1, 40}, {96, 1, 40}, {101, 1, 40}, {108, 1, 60}, {109, 1, 60}, {110, 1, 45} };
    static const slotdef_t elite[] = { {6, 1, 30}, {7, 0, 30}, {14, 1, 50}, {15, 1, 60}, {108, 1, 60}, {110, 0, 60} };
    static const slotdef_t marine[] = { {6, 1, 30}, {7, 1, 30}, {14, 1, 50}, {15, 1, 50}, {96, 1, 40}, {101, 1, 40}, {108, 1, 50} };
    const slotdef_t *defs[4] = { grunt, elite, marine, marine };
    const unsigned counts[4] = { sizeof(grunt) / sizeof(*grunt), sizeof(elite) / sizeof(*elite), sizeof(marine) / sizeof(*marine), sizeof(marine) / sizeof(*marine) };
    const char *names[4] = { "v_grunt", "v_elite", "v_mar_a", "v_mar_b" };
    const unsigned pools[4] = { 0, 0, 1, 1 };
    unsigned slots = 0;
    for (int v = 0; v < 4; v++) slots += counts[v];
    memset(blob, 0, sizeof(blob));
    memcpy(blob, "DCAV", 4);
    put32(blob + 4, 1); put32(blob + 8, 4); put32(blob + 12, slots); put32(blob + 16, 4);
    uint8_t *p = blob + 20;
    unsigned first = 0;
    for (int v = 0; v < 4; v++, p += 24) {
        memcpy(p, names[v], strlen(names[v]));
        put16(p + 16, first); put16(p + 18, counts[v]);
        p[20] = (uint8_t)pools[v];
        p[21] = v >= 2 ? AIVOX_VOICE_ALLY : 0;   /* the marines are human allies: tier T4a, aivox_prepare_allies */
        first += counts[v];
    }
    for (int v = 0; v < 4; v++)
        for (unsigned i = 0; i < counts[v]; i++, p += 8) {
            put32(p, TAG_BASE + (unsigned)v * 200 + defs[v][i].voc);
            put16(p + 4, defs[v][i].ticks);
            p[6] = defs[v][i].voc; p[7] = defs[v][i].exact;
        }
    /* variants: actv 7000 grunt (idle 3-7 s, combat 2-5 s), 7001 elite (idle 4-8 s, none combat), 7002 marines (pool 1, never idle) */
    memset(p, 0, 12); put32(p, 7000); p[4] = 0; p[5] = 0; p[6] = 30; p[7] = 70; p[8] = 20; p[9] = 50; p += 12;
    memset(p, 0, 12); put32(p, 7001); p[4] = 1; p[5] = 0; p[6] = 40; p[7] = 80; p += 12;
    memset(p, 0, 12); put32(p, 7002); p[4] = AIVOX_NO_VOICE; p[5] = 1; p += 12;
    memset(p, 0, 12); put32(p, 7003); p[4] = 0; p[5] = 0; p += 12;   /* a grunt that never chatters: the speech tests are not disturbed by idle remarks */
    blob_size = (size_t)(p - blob);
}

/* gameplay.c is not linked: humans, the player and the covenant are all enemies of the others (game_team_is_enemy for the factions the test uses) */
int gameplay_factions_hostile(const gameplay_t *g, unsigned a, unsigned b) { (void)g; return a != b && a != GP_NEUTRAL && b != GP_NEUTRAL && !((a == GP_HUMAN && b == GP_PLAYER) || (a == GP_PLAYER && b == GP_HUMAN)); }

/* ---- the world ---- */
static gameplay_t game;
static aivox_t av;
static aivox_listener_t ears = { { 0, 0, 0 }, { 0, -1, 0 }, { 1, 0, 0 } };   /* at the origin looking +x, right is -y (level.c right_axis) */

static void fresh(void) {
    memset(&game, 0, sizeof(game));
    memset(plays, 0, sizeof(plays)); nplays = 0; nstops = 0; next_chan = 10; durations_ms = 0;
    memset(&av, 0, sizeof(av));
    CHECK(aivox_parse(&av, blob, blob_size) == 0, "table parses");
    for (int i = 0; i < 4; i++) av.voices[i].ready = 1;
    av.rng = 12345;
    av.now = 100000;   /* the team clocks start at 0: a level that ran for a while */
}
static int spawn(int slot, uint32_t id, uint32_t variant, int faction, float x, float y) {
    gameplay_actor_t *a = &game.actors[slot];
    memset(a, 0, sizeof(*a));
    a->occupied = 1; a->id = id; a->variant_tag = variant; a->faction = (uint8_t)faction; a->state = GP_IDLE;
    a->pos[0] = x; a->pos[1] = y; a->height = 0.6f; a->target = GP_TARGET_NONE;
    return slot;
}
static aivox_who_t who(int slot) {
    const gameplay_actor_t *a = &game.actors[slot];
    return (aivox_who_t){ slot, a->id, a->variant_tag, a->faction };
}
static void run(unsigned ticks) {   /* ticks of game time; gameplay.tick advances one by one */
    for (unsigned i = 0; i < ticks; i++) { game.tick++; aivox_update(&av, game.tick, &game, &ears, NULL); }
}
static int played_tag(int i) { return (int)plays[i].tag; }

/* ---- tests ---- */
static void test_parse(const char *file) {
    fresh();
    CHECK(av.voice_count == 4 && av.slot_count == 17 + 6 + 7 + 7 && av.variant_count == 4, "counts %u %u %u", av.voice_count, av.slot_count, av.variant_count);
    CHECK(!strcmp(av.voices[0].block, "v_grunt") && av.voices[2].pool == 1, "voice rows");
    CHECK(av.slots[av.voices[1].first + 1].exact == 0 && av.slots[av.voices[1].first + 1].voc == 7, "elite 7 is a fallback");
    uint8_t bad[sizeof(blob)];
    memcpy(bad, blob, blob_size);
    aivox_t t;
    memset(&t, 0, sizeof(t));
    CHECK(aivox_parse(&t, bad, blob_size - 1) == -1 && !t.loaded, "short table refused");
    bad[4] = 2;
    CHECK(aivox_parse(&t, bad, blob_size) == -1, "version 2 refused");
    memcpy(bad, blob, blob_size);
    put16(bad + 20 + 18, 200);   /* voice 0 claims 200 slots */
    CHECK(aivox_parse(&t, bad, blob_size) == -1, "voice past the slots refused");
    CHECK(aivox_load(&t, "no/such/aivox.bin") == -1 && !t.loaded, "missing file: silent");
    if (file) {
        aivox_t f;
        memset(&f, 0, sizeof(f));
        CHECK(aivox_load(&f, file) == 0, "the exporter's DCAV loads (%s)", file);
        CHECK(f.voice_count > 0 && f.slot_count > 0 && f.variant_count > 0, "exporter table not empty");
    }
}

static void test_speech_rules(void) {
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 5, 0);
    aivox_unit_t *u = &av.units[0];
    memset(u, 0, sizeof(*u));
    u->voice = 0;
    int slot;
    CHECK(aivox_test_speech(&av, u, AIVOX_PAIN, 1, 0, 6, 0, &slot) == AIVOX_PLAY_IMMEDIATE && slot >= 0, "silent unit speaks at once");
    CHECK(aivox_test_speech(&av, u, AIVOX_PAIN, 1, 0, 3, 0, &slot) == AIVOX_PLAY_NONE && slot == -1, "no slot 3: nothing");
    CHECK(aivox_test_speech(&av, u, AIVOX_PAIN, 0, 0, 8, 0, &slot) == AIVOX_PLAY_NONE, "8 is a fallback: no lookup refuses it");
    CHECK(aivox_test_speech(&av, u, AIVOX_PAIN, 1, 0, 8, 0, &slot) == AIVOX_PLAY_IMMEDIATE, "8 with lookup plays the baked fallback");
    CHECK(aivox_test_speech(&av, u, AIVOX_PAIN, 1, 0, 6, 1, &slot) == AIVOX_PLAY_NONE, "a dead unit speaks only at death priority");
    CHECK(aivox_test_speech(&av, u, AIVOX_DEATH, 1, 0, 14, 1, &slot) == AIVOX_PLAY_IMMEDIATE, "dead unit, death line");
    /* a unit mid-sentence */
    u->cur.prio = AIVOX_SHOUT; u->played = 1; u->sound_timer = 20; u->post_delay = 24;
    CHECK(aivox_test_speech(&av, u, AIVOX_SHOUT, 0, 1, 108, 0, &slot) == AIVOX_PLAY_QUEUE, "a shout queues behind a shout when nothing waits (OpenCE :365: priority > queued)");
    CHECK(aivox_test_speech(&av, u, AIVOX_PAIN, 1, 0, 6, 0, &slot) == AIVOX_PLAY_NONE, "pain waits behind a shout (override pain < shout), no queue asked");
    CHECK(aivox_test_speech(&av, u, AIVOX_INVOLUNTARY, 1, 0, 7, 0, &slot) == AIVOX_PLAY_IMMEDIATE_DEQUEUE, "involuntary overrides a shout (:296)");
    CHECK(aivox_test_speech(&av, u, AIVOX_SCREAM, 1, 0, 11, 0, &slot) == AIVOX_PLAY_IMMEDIATE_DEQUEUE, "scream overrides a shout");
    CHECK(aivox_test_speech(&av, u, AIVOX_DEATH, 1, 0, 14, 1, &slot) == AIVOX_PLAY_IMMEDIATE_DEQUEUE, "death overrides everything");
    u->cur.prio = AIVOX_PAIN; u->sound_timer = 10; u->post_delay = 7;
    CHECK(aivox_test_speech(&av, u, AIVOX_SHOUT, 0, 1, 108, 0, &slot) == AIVOX_PLAY_IMMEDIATE_DEQUEUE, "a shout overrides a pain");
    u->cur.prio = AIVOX_SCREAM; u->sound_timer = 10; u->post_delay = 7;
    CHECK(aivox_test_speech(&av, u, AIVOX_SHOUT, 0, 1, 108, 0, &slot) == AIVOX_PLAY_QUEUE, "a shout queues behind a scream (17 < 120 ticks)");
    u->sound_timer = 200;
    CHECK(aivox_test_speech(&av, u, AIVOX_SHOUT, 0, 1, 108, 0, &slot) == AIVOX_PLAY_NONE, "a long line is too far off to queue behind");
    u->sound_timer = 10;
    u->queued.prio = AIVOX_SHOUT;
    CHECK(aivox_test_speech(&av, u, AIVOX_SHOUT, 0, 1, 108, 0, &slot) == AIVOX_PLAY_NONE, "one queued shout is enough");
    /* played, finished and silent: pain may cut a line whose sound ended (:296) */
    memset(u, 0, sizeof(*u));
    u->voice = 0; u->cur.prio = AIVOX_SHOUT; u->played = 1; u->sound_timer = 0; u->post_delay = 12;
    CHECK(aivox_test_speech(&av, u, AIVOX_INVOLUNTARY, 1, 0, 7, 0, &slot) == AIVOX_PLAY_IMMEDIATE_DEQUEUE, "involuntary over a finished shout");
    u->cur.prio = AIVOX_IDLE;
    CHECK(aivox_test_speech(&av, u, AIVOX_PAIN, 1, 0, 6, 0, &slot) == AIVOX_PLAY_IMMEDIATE_DEQUEUE, "pain over an idle remark");
}

static void test_pain_timers(void) {
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 5, 0);
    aivox_who_t w = who(0);
    aivox_hurt(&av, &w, 0.1f, 0.1f);
    run(1);
    CHECK(nplays == 1 && played_tag(0) == TAG_BASE + 6, "minor pain plays pain_body_minor (%d)", nplays ? played_tag(0) : -1);
    aivox_unit_t *u = &av.units[0];
    CHECK(u->minor_sounds == 1 && u->minor_timer <= 30 && u->minor_timer >= 28, "minor timer armed (%d)", u->minor_timer);
    /* the minor timer counts down twice per tick: 30 -> clear in 15 ticks; a second hit before that is ignored */
    run(10);
    aivox_hurt(&av, &w, 0.15f, 0.05f);
    run(1);
    CHECK(nplays == 1, "a second minor pain within 15 ticks is ignored (%d plays)", nplays);
    run(40);   /* past the 15 ticks and past the first line (30 ticks + 7) */
    CHECK(u->minor_timer == 0 && u->cur.prio == AIVOX_NONE, "the minor timer ran out and the unit is silent (%d)", u->minor_timer);
    aivox_hurt(&av, &w, 0.2f, 0.05f);
    run(1);
    CHECK(nplays == 2 && u->minor_sounds >= 1, "after it, minor pain plays again (%d plays, %d sounds)", nplays, u->minor_sounds);
    /* three minor sounds, then no more until the decay (22 ticks each) lowers the count */
    u->minor_sounds = 3; u->minor_timer = 0; u->cur.prio = AIVOX_NONE;
    aivox_hurt(&av, &w, 0.2f, 0.05f);
    run(1);
    CHECK(nplays == 2, "three minor sounds are the limit");
    u->minor_decay = 1;
    run(1);
    CHECK(u->minor_sounds == 2 && u->minor_decay == 22, "the decay timer lowers the count and re-arms (%d, %d)", u->minor_sounds, u->minor_decay);
    /* major pain (recent damage >= 0.6) is involuntary, cries out once: the major timer never counts down */
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 5, 0);
    w = who(0);
    aivox_hurt(&av, &w, 0.7f, 0.2f);
    run(1);
    CHECK(nplays == 1 && played_tag(0) == TAG_BASE + 7, "major pain");
    CHECK(av.units[0].major_timer == 60 && av.units[0].cur.prio == AIVOX_INVOLUNTARY, "involuntary, major timer 60");
    run(200);
    CHECK(av.units[0].major_timer == 60, "the major timer never counts down (the original game's quirk)");
    aivox_hurt(&av, &w, 0.9f, 0.2f);
    run(1);
    CHECK(nplays == 1, "no second cry");
    /* a shield-only hit on an undamaged unit is pain_shield: the grunt has its own 8 as a baked fallback of 6 */
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 5, 0);
    w = who(0);
    aivox_hurt(&av, &w, 0.0f, 0.0f);
    run(1);
    CHECK(nplays == 1 && played_tag(0) == TAG_BASE + 8, "shield pain (%d)", nplays ? played_tag(0) : -1);
    /* a unit already speaking only sometimes (40 %) pains again; with the roll forced below it passes */
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 5, 0);
    av.units[0].id = 1; av.units[0].voice = 0; av.units[0].cur.prio = AIVOX_SHOUT; av.units[0].played = 1; av.units[0].sound_timer = 30; av.units[0].post_delay = 24;
    w = who(0);
    int spoke = 0;
    for (int t = 0; t < 40; t++) {
        av.units[0].minor_timer = 0; av.units[0].minor_sounds = 0;
        int before = nplays;
        av.units[0].cur.prio = AIVOX_IDLE; av.units[0].played = 1; av.units[0].sound_timer = 30; av.units[0].post_delay = 5;
        av.units[0].live = -1;
        aivox_hurt(&av, &w, 0.2f, 0.1f);
        run(60);   /* the clip ends: a live voice is free again */
        spoke += nplays > before;
    }
    CHECK(spoke > 5 && spoke < 30, "pain while speaking passes about 40%% of the time (%d of 40)", spoke);
}

static void test_death_and_scream(void) {
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 5, 0);
    aivox_who_t w = who(0);
    aivox_death_t quiet = { 0, 0, 0 };
    game.actors[0].state = GP_DEAD;
    aivox_die(&av, &w, &quiet);
    run(1);
    CHECK(nplays == 1 && played_tag(0) == TAG_BASE + 14, "unaware death is death_quiet (%d)", nplays ? played_tag(0) : -1);
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 5, 0);
    w = who(0);
    game.actors[0].state = GP_DEAD;
    aivox_death_t violent = { 1, 0, 0 }, fly = { 1, 1, 0 }, head = { 1, 0, 1 };
    aivox_die(&av, &w, &violent);
    run(1);
    CHECK(played_tag(0) == TAG_BASE + 15, "aware death is death_violent");
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 5, 0);
    game.actors[0].state = GP_DEAD;
    w = who(0);
    aivox_die(&av, &w, &fly);
    run(1);
    CHECK(played_tag(0) == TAG_BASE + 19, "explosive death is death_flying");
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 5, 0);
    game.actors[0].state = GP_DEAD;
    w = who(0);
    aivox_die(&av, &w, &head);
    run(1);
    CHECK(played_tag(0) == TAG_BASE + 18, "headshot death is death_instant");
    /* a death cuts a pain that is playing; the unit's new line takes over the channel of its earlier speech sound
     * (sound_manager.c sound_find_channel :2240 + prioritize_sounds :3719 sound_stop), so the pain clip is stopped while it plays */
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 5, 0);
    w = who(0);
    aivox_hurt(&av, &w, 0.1f, 0.1f);
    run(2);
    game.actors[0].state = GP_DEAD;
    aivox_die(&av, &w, &violent);
    run(1);
    CHECK(nplays == 2 && played_tag(1) == TAG_BASE + 15 && av.units[0].cur.prio == AIVOX_DEATH, "death over pain (%d plays)", nplays);
    CHECK(nstops == 1, "the earlier line of the same unit is stopped (%d stops)", nstops);
    CHECK(av.units[0].voice < AIVOX_MAX_VOICES && av.voice_pain[av.units[0].voice] == 1 && av.voice_death[av.units[0].voice] == 1, "#111: the VOCALS row counts one pain and one death for the voice");
    aivox_vocals_row(&av);   /* #111: the row prints (stdout) */
    /* the elite has no 14 fallback problem: its own 14 exists; a unit with no death sound is silent */
    fresh();
    spawn(0, 1, 7001, GP_COVENANT, 5, 0);
    game.actors[0].state = GP_DEAD;
    w = who(0);
    aivox_die(&av, &w, &quiet);
    run(1);
    CHECK(nplays == 1 && played_tag(0) == TAG_BASE + 200 + 14, "elite death_quiet");
    /* scream: the voice needs the slot itself (:640). The elite has none of 10/11/39 */
    fresh();
    spawn(0, 1, 7001, GP_COVENANT, 5, 0);
    w = who(0);
    aivox_scream(&av, &w);
    run(1);
    CHECK(nplays == 0, "an elite never screams (no slot)");
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 5, 0);
    w = who(0);
    int pain = 0, grenade = 0;
    for (int k = 0; k < 24; k++) {
        av.units[0].cur.prio = AIVOX_NONE; av.units[0].queued.prio = AIVOX_NONE; av.units[0].sound_timer = 0; av.units[0].post_delay = 0;
        int before = nplays;
        aivox_scream(&av, &w);
        run(60);   /* the clip ends: a live voice is free again */
        if (nplays > before) { pain += played_tag(nplays - 1) == TAG_BASE + 11; grenade += played_tag(nplays - 1) == TAG_BASE + 39; }
    }
    CHECK(pain > 4 && grenade > 4 && pain + grenade == nplays, "scream is hurt_enemy_grenade or scream_pain, about half each (%d, %d)", pain, grenade);
    /* the attached grenade's scream repeats every tick but a scream playing is not cut by the next one */
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 5, 0);
    w = who(0);
    for (int k = 0; k < 40; k++) { aivox_scream(&av, &w); run(1); }
    CHECK(nplays >= 1 && nplays <= 2, "screams while screaming are dropped (%d plays in 40 ticks of a 50 tick line)", nplays);
}

/* ai_handle_death -> ai_communication_event(death): a friend within 10 wu speaks 96, and 101 when the player killed it (ai_communication.c :1131-1137) */
static void test_friend_died(void) {
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 8, 0);            /* the dying grunt */
    spawn(1, 2, 7003, GP_COVENANT, 6, 0);            /* a friend 2 wu away */
    spawn(2, 3, 7003, GP_COVENANT, 30, 0);           /* a friend far away: never */
    spawn(3, 4, 7003, GP_HUMAN, 7, 0);               /* an enemy of the dead unit nearby: never */
    game.actors[0].state = GP_DEAD;
    aivox_who_t w = who(0);
    aivox_friend_died(&av, &w, -1, AIVOX_HOSTILITY_ENEMY);   /* the player killed it */
    run(1);
    CHECK(nplays == 0, "the witness waits 0.8 s before it speaks");
    run(40);
    CHECK(nplays == 1 && (played_tag(0) == TAG_BASE + 96 || played_tag(0) == TAG_BASE + 101), "a friend within range speaks friend died / killed by player (%d plays, tag %d)", nplays, nplays ? played_tag(0) : -1);
    CHECK(av.units[1].cur.prio == AIVOX_TALK, "a talk priority line");
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 8, 0);
    spawn(1, 2, 7003, GP_COVENANT, 6, 0);
    game.actors[0].state = GP_DEAD;
    w = who(0);
    int only96 = 1;
    for (int k = 0; k < 12; k++) {
        av.units[1].cur.prio = AIVOX_NONE; av.units[1].queued.prio = AIVOX_NONE; av.units[1].sound_timer = 0; av.units[1].post_delay = 0;
        for (int u = 0; u < 3; u++) { av.usage[u + 2 > 4 ? 4 : u + 2][1].last_spoken = AIVOX_NONE_TIME; av.usage[u + 2 > 4 ? 4 : u + 2][1].disable_until = AIVOX_NONE_TIME; }
        av.last_talk[1] = av.last_chatter[1] = 0;
        int before = nplays;
        aivox_friend_died(&av, &w, GP_TARGET_NONE, AIVOX_HOSTILITY_NONE);   /* a fall: no killer */
        run(80);
        if (nplays > before && played_tag(nplays - 1) != TAG_BASE + 96) only96 = 0;
    }
    CHECK(nplays > 0 && only96, "without a player killer only the plain friend-died line is a possibility (%d plays)", nplays);
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 8, 0);
    game.actors[0].state = GP_DEAD;
    w = who(0);
    aivox_friend_died(&av, &w, -1, AIVOX_HOSTILITY_ENEMY);
    run(60);
    CHECK(nplays == 0, "nobody to witness: silent, and the dead unit does not speak it");
}

/* ai_dialogue_triggers false / a cinematic (ai.c:566, cinematics.c:192): no communication line (ai_communication.c :6198) and no idle chatter (:3041); pain and death speak on */
static void test_dialogue_triggers_off(void) {
    fresh();
    game.dialogue_triggers_off = 1;
    spawn(0, 1, 7003, GP_COVENANT, 6, 0);
    spawn(1, 2, 7000, GP_COVENANT, 6, 1);   /* a grunt that chatters (idle 3-7 s) */
    aivox_who_t w = who(0);
    aivox_sighted(&av, &w, GP_SIGHT_FIRST, 65535);
    run(300);   /* 10 s: the chatterer's idle timer would have fired */
    CHECK(nplays == 0, "triggers off: no sighted line, no idle chatter (%d plays)", nplays);
    game.actors[0].state = GP_DEAD;
    aivox_death_t how = { 1, 0, 0 };
    aivox_die(&av, &w, &how);
    run(2);
    CHECK(nplays == 1, "triggers off: the death sound still plays (%d)", nplays);
    game.dialogue_triggers_off = 0;
    spawn(2, 3, 7003, GP_COVENANT, 7, 0);
    w = who(2);
    aivox_sighted(&av, &w, GP_SIGHT_FIRST, 65535);
    run(40);
    CHECK(nplays >= 2, "triggers on again: the sighted line plays (%d)", nplays);
}

static void test_sighted(void) {
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 6, 0);
    aivox_who_t w = who(0);
    aivox_sighted(&av, &w, GP_SIGHT_FIRST, 65535);
    run(1);
    CHECK(nplays == 1 && (played_tag(0) == TAG_BASE + 108 || played_tag(0) == TAG_BASE + 109), "first sighting is 108 or 109 (%d)", nplays ? played_tag(0) : -1);
    int first = played_tag(0);
    CHECK(av.units[0].cur.prio == AIVOX_SHOUT && av.units[0].post_delay == 24, "a shout with the 24 tick pause");
    CHECK(av.usage[first == TAG_BASE + 108 ? 0 : 1][1].disable_until != AIVOX_NONE_TIME, "its repeat delay is armed for the covenant team");
    /* a second grunt of the same team sighting at once: the same line is disabled for 10 s, the other usage may be picked */
    spawn(1, 2, 7003, GP_COVENANT, 7, 0);
    w = who(1);
    aivox_sighted(&av, &w, GP_SIGHT_FIRST, 65535);
    run(40);   /* the team shout clock delays it by up to a second */
    CHECK(nplays == 2 && played_tag(1) != first, "the same usage is disabled for its team, the other plays (%d, %d)", played_tag(1), first);
    /* a third finds both disabled */
    spawn(2, 3, 7003, GP_COVENANT, 8, 0);
    w = who(2);
    aivox_sighted(&av, &w, GP_SIGHT_FIRST, 65535);
    run(40);
    CHECK(nplays == 2, "both first-sighting lines are disabled for the team");
    /* the human team has its own repeat state */
    spawn(3, 4, 7002, GP_HUMAN, 6, 1);
    w = who(3);
    aivox_sighted(&av, &w, GP_SIGHT_FIRST, 65535);
    run(40);
    CHECK(nplays == 3 && (played_tag(2) == TAG_BASE + 400 + 108 || played_tag(2) == TAG_BASE + 600 + 108), "a marine says 108 (%d)", played_tag(2));
    /* after 10 s the usage is free again (repeat 10 s from the end of the line minus 45 ticks) */
    run(30 * 12);
    spawn(4, 5, 7003, GP_COVENANT, 9, 0);
    w = who(4);
    int before = nplays;
    aivox_sighted(&av, &w, GP_SIGHT_FIRST, 65535);
    run(1);
    CHECK(nplays == before + 1, "the repeat delay ran out");
    /* found_enemy (110) only after 180 ticks out of sight: the gameplay event carries that, the usage needs the exact slot */
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 6, 0);
    w = who(0);
    aivox_sighted(&av, &w, GP_SIGHT_AGAIN, 400);
    run(1);
    CHECK(nplays == 1 && played_tag(0) == TAG_BASE + 110, "found_enemy is 110");
    fresh();
    spawn(0, 1, 7001, GP_COVENANT, 6, 0);   /* the elite's 110 is a baked fallback of 108: the usage has no lookup flag */
    w = who(0);
    aivox_sighted(&av, &w, GP_SIGHT_AGAIN, 400);
    run(1);
    CHECK(nplays == 0, "no lookup for a communication line");
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 6, 0);
    w = who(0);
    aivox_sighted(&av, &w, GP_SIGHT_AGAIN, 100);
    run(1);
    CHECK(nplays == 0, "seen again after less than 180 ticks: enemy status 'lost' fails");
    /* out of the 30 wu range of the player: the rating is 0 and nobody speaks */
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 31, 0);
    w = who(0);
    aivox_sighted(&av, &w, GP_SIGHT_FIRST, 65535);
    run(1);
    CHECK(nplays == 0 && av.units[0].cur.prio == AIVOX_NONE, "beyond communication_player_absolute_range nothing is said");
    /* a scripted line drops sighted speech but not pain */
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 6, 0);
    w = who(0);
    aivox_set_scripted(&av, 1);
    aivox_sighted(&av, &w, GP_SIGHT_FIRST, 65535);
    aivox_hurt(&av, &w, 0.1f, 0.1f);
    run(1);
    CHECK(nplays == 1 && played_tag(0) == TAG_BASE + 6, "scripted dialogue: no shout, pain still plays (%d plays)", nplays);
    /* a sighted shout waits for the team shout clock: two shouts of one team are at least 30/45 ticks apart (delay, never refusal) */
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 6, 0);
    spawn(1, 2, 7003, GP_COVENANT, 6, 1);
    av.last_shout[1] = av.now + 20;   /* a shout was heard 20 ticks into the future of the clock: 30 - (now - last) remains */
    w = who(0);
    aivox_sighted(&av, &w, GP_SIGHT_FIRST, 65535);
    run(1);
    CHECK(av.units[0].cur.prio == AIVOX_SHOUT && av.units[0].pre_delay > 0 && av.units[0].pre_delay <= 30,
          "the speech is delayed by the shout clock (pre_delay %d)", av.units[0].pre_delay);
    run(40);
    CHECK(nplays == 1, "and plays once it ran down");
    CHECK(av.last_shout[1] >= av.now - 40 + 1, "the clock follows the line");
}

static void test_idle(void) {
    fresh();
    spawn(0, 1, 7000, GP_COVENANT, 6, 0);
    run(1);
    int t0 = av.units[0].idle_timer;
    CHECK(t0 >= 90 && t0 <= 210, "noncombat idle timer is 3-7 s (%d ticks)", t0);
    run(220);
    CHECK(nplays >= 1 && (played_tag(0) == TAG_BASE + 0 || played_tag(0) == TAG_BASE + 1), "the grunt chatters (%d plays)", nplays);
    CHECK(av.units[0].cur.prio == AIVOX_NONE || av.units[0].cur.prio == AIVOX_IDLE, "idle priority");
    /* marines never speak idle (bounds 0/0), and the elite has no combat bounds */
    fresh();
    av.voices[2].ready = av.voices[3].ready = 1;
    spawn(0, 1, 7002, GP_HUMAN, 6, 0);
    run(600);
    CHECK(nplays == 0, "marines never chatter");
    fresh();
    spawn(0, 1, 7001, GP_COVENANT, 6, 0);
    run(400);
    CHECK(nplays == 0, "the elite has no slot 0 or 1 in the table: silent (%d)", nplays);
    /* combat idle: a grunt that sees an enemy (last_seen) uses the 2-5 s bounds and slot 1 */
    fresh();
    spawn(0, 1, 7000, GP_COVENANT, 6, 0);
    game.actors[0].target = -1; game.actors[0].last_seen = 5.0f;
    run(2);
    int t1 = av.units[0].idle_timer;
    CHECK(av.units[0].idle_combat == 1 && t1 >= 60 - 2 && t1 <= 150, "combat idle bounds 2-5 s (%d)", t1);
    run(160);
    CHECK(nplays >= 1 && played_tag(0) == TAG_BASE + 1, "combat idle remark is slot 1 (%d plays)", nplays);
    /* a dead actor does not chatter */
    fresh();
    spawn(0, 1, 7000, GP_COVENANT, 6, 0);
    game.actors[0].state = GP_DEAD;
    run(400);
    CHECK(nplays == 0, "the dead are silent");
}

static void test_listener(void) {
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 2.5f, 0);
    aivox_who_t w = who(0);
    aivox_hurt(&av, &w, 0.1f, 0.1f);
    run(1);
    CHECK(nplays == 1 && plays[0].vol == 255 && plays[0].pan >= 126 && plays[0].pan <= 130, "inside 3 wu full volume, centre pan (%d, %d)", plays[0].vol, plays[0].pan);
    /* mono clip on a 3D channel: DirectSound inverse distance min / d beyond 3 wu (not the 2D linear ramp), cut past 20 wu */
    CHECK(fabsf(aivox_volume(6.0f) - 0.5f) < 1e-4f && fabsf(aivox_volume(12.0f) - 0.25f) < 1e-4f && aivox_volume(20.0f) > 0.14f &&
          aivox_volume(20.5f) == 0.0f && aivox_volume(25.0f) == 0.0f && aivox_volume(1.0f) == 1.0f, "volume min/d from 3 wu, cut past 20 wu");
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 0.0f, -6.0f);   /* y negative is the listener's right */
    w = who(0);
    aivox_hurt(&av, &w, 0.1f, 0.1f);
    run(1);
    /* the head sits a little above the feet, so allow for the rise: 6 wu away is 0.5 +- a few percent; pan = 128 + 0.75 * 127 */
    CHECK(nplays == 1 && plays[0].vol >= 120 && plays[0].vol <= 130 && plays[0].pan >= 218 && plays[0].pan <= 226, "half volume, panned right 0.75 (%d, %d)", plays[0].vol, plays[0].pan);
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 0.0f, -1.5f);   /* inside the minimum distance the pan shrinks toward the centre (d / min) */
    w = who(0);
    aivox_hurt(&av, &w, 0.1f, 0.1f);
    run(1);
    CHECK(nplays == 1 && plays[0].vol == 255 && plays[0].pan > 128 + 40 && plays[0].pan < 128 + 55, "inside 3 wu the pan is shrunk by d / 3 (%d)", plays[0].pan);
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 25.0f, 0);
    w = who(0);
    aivox_hurt(&av, &w, 0.1f, 0.1f);
    run(1);
    CHECK(nplays == 0 && av.units[0].cur.prio == AIVOX_PAIN && av.stats_dropped == 1, "beyond 20 wu: not played, the speech state still runs");
    run(100);
    CHECK(av.units[0].cur.prio == AIVOX_NONE, "and finishes (sound %d + pause 7 ticks)", 30);
    /* the player rating: close and facing is the best */
    float head[3] = { 2, 0, 0 };
    CHECK(fabsf(aivox_player_rating(head, &ears, NULL) - 3.2f) < 0.01f, "rating inside 3 wu and facing: 2 + 0.5 + 0.7 (%f)", aivox_player_rating(head, &ears, NULL));
    float far_head[3] = { 40, 0, 0 };
    CHECK(aivox_player_rating(far_head, &ears, NULL) == 0.0f, "beyond 30 wu: 0");
    float mid[3] = { 0, 20, 0 };
    CHECK(fabsf(aivox_player_rating(mid, &ears, NULL) - 1.0f) < 1e-4f, "beyond 15 wu: 1.0");
}

static float blocked(void *user, const float from[3], const float to[3]) { (void)user; (void)from; (void)to; return 0.0f; }

static void test_live_voices(void) {
    fresh();
    for (int i = 0; i < 5; i++) spawn(i, (uint32_t)(i + 1), 7003, GP_COVENANT, 4.0f + (float)i, 0);
    for (int i = 0; i < 5; i++) { aivox_who_t w = who(i); aivox_hurt(&av, &w, 0.1f, 0.1f); }
    run(1);
    CHECK(nplays == 3 && av.stats_dropped == 2, "three live voices, the other two lines are dropped (%d played, %d dropped)", nplays, av.stats_dropped);
    /* a death takes a voice from a pain that still plays, and stops that channel */
    spawn(5, 6, 7003, GP_COVENANT, 5, 1);
    game.actors[5].state = GP_DEAD;
    aivox_who_t w = who(5);
    aivox_death_t d = { 1, 0, 0 };
    aivox_die(&av, &w, &d);
    run(1);
    CHECK(nplays == 4 && nstops == 1 && played_tag(3) == TAG_BASE + 15, "death steals a voice (%d plays, %d stops)", nplays, nstops);
    /* lines that ended free their voice without a stop */
    run(120);
    int before = nplays, stopped = nstops;
    aivox_who_t w0 = who(0);
    aivox_hurt(&av, &w0, 0.1f, 0.1f);
    run(1);
    CHECK(nplays == before + 1 && nstops == stopped, "a finished voice is reused without sfx_stop");
    aivox_silence(&av);
    CHECK(nstops > stopped, "silence stops what still plays");
    /* clip length from the sfx index bounds the live record */
    fresh();
    durations_ms = 300;
    spawn(0, 1, 7003, GP_COVENANT, 4, 0);
    aivox_who_t w1 = who(0);
    aivox_hurt(&av, &w1, 0.1f, 0.1f);
    run(1);
    CHECK(av.live[0].chan >= 0 && av.live[0].end - av.now <= 12, "the live record ends with the clip (%d ticks)", av.live[0].end - av.now);
    /* a blocked view lowers the rating, not below the base */
    float head[3] = { 5, 0, 0 };
    aivox_world_t wall = { blocked, NULL };
    float open = aivox_player_rating(head, &ears, NULL), shut = aivox_player_rating(head, &ears, &wall);
    CHECK(fabsf(open - shut - 0.5f) < 1e-4f, "line of sight is worth 0.5 (%f vs %f)", open, shut);
}

static void test_residency_and_pending(void) {
    fresh();
    for (int i = 0; i < 4; i++) av.voices[i].ready = 0;
    strcpy(blocks[0].name, "v_grunt"); blocks[0].first = 100; blocks[0].count = 5; blocks[0].in_area = 1;
    strcpy(blocks[1].name, "v_elite"); blocks[1].first = 200; blocks[1].count = 5; blocks[1].in_area = 0;   /* not in this BSP's area */
    strcpy(blocks[2].name, "v_mar_a"); blocks[2].first = 300; blocks[2].count = 5; blocks[2].in_area = 1;
    nblocks = 3;                                                                                          /* v_mar_b is not in the index at all */
    int ready = aivox_prepare(&av);
    CHECK(ready == 1 && av.voices[0].ready && !av.voices[1].ready && !av.voices[2].ready && !av.voices[3].ready, "prepare loads the enemy blocks of this area (%d)", ready);
    CHECK(blocks[2].loads == 0, "the allies wait for aivox_prepare_allies (T4a)");
    ready = aivox_prepare_allies(&av);
    CHECK(ready == 1 && av.voices[2].ready && !av.voices[3].ready && av.voices[0].ready, "prepare_allies loads the ally blocks of this area (%d)", ready);
    CHECK(blocks[0].loads == 1 && blocks[1].loads == 0 && blocks[2].loads == 1, "one preload per resident block");
    /* the elite is not resident: silent. Marines pick the one resident pool voice */
    spawn(0, 1, 7001, GP_COVENANT, 5, 0);
    spawn(1, 2, 7002, GP_HUMAN, 5, 1);
    aivox_who_t w = who(0), m = who(1);
    aivox_hurt(&av, &w, 0.1f, 0.1f);
    aivox_hurt(&av, &m, 0.1f, 0.1f);
    run(1);
    CHECK(nplays == 1 && played_tag(0) == TAG_BASE + 400 + 6, "only the resident marine voice speaks (%d plays)", nplays);
    /* an unknown actor variant has no voice */
    spawn(2, 3, 9999, GP_COVENANT, 5, 0);
    w = who(2);
    aivox_hurt(&av, &w, 0.1f, 0.1f);
    run(1);
    CHECK(nplays == 1, "unknown variant: silent");
    /* the event queue holds AIVOX_MAX_PENDING; extra events are dropped, a death is not */
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 5, 0);
    w = who(0);
    for (int i = 0; i < AIVOX_MAX_PENDING + 10; i++) aivox_hurt(&av, &w, 0.1f, 0.1f);
    CHECK(av.pending_count == AIVOX_MAX_PENDING, "pending is bounded (%u)", av.pending_count);
    aivox_death_t d = { 1, 0, 0 };
    aivox_die(&av, &w, &d);
    CHECK(av.pending_count == AIVOX_MAX_PENDING && av.pending[AIVOX_MAX_PENDING - 1].type == 1, "a death takes the place of the oldest event");
    /* no table: everything is a no-op */
    aivox_t empty;
    memset(&empty, 0, sizeof(empty));
    aivox_hurt(&empty, &w, 0.1f, 0.1f);
    aivox_update(&empty, 5, &game, &ears, NULL);
    CHECK(empty.pending_count == 0 && nplays == 0, "without a table nothing queues or plays");
    /* a slot reused by another actor drops the old unit's state and events */
    fresh();
    spawn(0, 1, 7003, GP_COVENANT, 5, 0);
    w = who(0);
    aivox_hurt(&av, &w, 0.1f, 0.1f);
    spawn(0, 2, 7003, GP_COVENANT, 5, 0);
    run(1);
    CHECK(nplays == 0, "an event for an actor that left the slot is dropped");
    CHECK(av.units[0].id == 2, "the unit follows the slot's actor");
    /* gameplay_init starts the tick clock over: no crash, no runaway catch-up */
    game.tick = 0;
    aivox_update(&av, 0, &game, &ears, NULL);
    run(2);
    int32_t before_now = av.now;
    aivox_update(&av, 100000, &game, &ears, NULL);
    CHECK(av.now - before_now <= AIVOX_MAX_TICKS, "catching up is capped (%d ticks)", av.now - before_now);
}

int main(int argc, char **argv) {
    build_table();
    test_parse(argc > 1 ? argv[1] : NULL);
    test_speech_rules();
    test_pain_timers();
    test_death_and_scream();
    test_sighted();
    test_friend_died();
    test_dialogue_triggers_off();
    test_idle();
    test_listener();
    test_live_voices();
    test_residency_and_pending();
    if (failures) { fprintf(stderr, "%d failures\n", failures); return 1; }
    printf("ok\n");
    return 0;
}

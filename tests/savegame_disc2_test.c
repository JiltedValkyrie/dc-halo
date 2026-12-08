/* Host: cc -std=gnu17 -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/savegame_disc2_test.c src/savegame.c -lm; run: <exe> <map index> <tracks> <spawns> <devices>
 * Disc 2 bring-up (c40, d20): a map's save against the 14208 byte cap, measured like tests/savegame_b40_test.c. "Late game": every spawn placed once, 300 alive (or all),
 * every track asleep, two encounters blind and one deaf, every device and 32 groups changed, 200 units asked. No vehicle table (VEHICLES False). */
#include "savegame.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)

int main(int argc, char **argv) {
    static uint8_t buffer[SAVE_MAX_BYTES * 2];
    if (argc != 5) { fprintf(stderr, "usage: %s map tracks spawns devices\n", argv[0]); return 2; }
    const unsigned map = (unsigned)atoi(argv[1]), tracks = (unsigned)atoi(argv[2]), spawns = (unsigned)atoi(argv[3]), devices = (unsigned)atoi(argv[4]);
    save_t *a = calloc(1, sizeof(*a)), *b = calloc(1, sizeof(*b));
    campaign_snapshot_t *c = &a->script;
    unsigned i;
    CHECK(tracks <= CAMPAIGN_MAX_TRACKS && spawns <= CAMPAIGN_MAX_SPAWNS && devices <= SAVE_MAX_DEVICES);
    a->map = (uint8_t)map; a->difficulty = 2; a->bsp = 1; a->package_id = 0xd15c2d15u;
    a->track_count = tracks; a->spawn_count = spawns;
    c->bsp = 1; c->difficulty = 2; c->status = CAMP_PLAYING; c->generation = a->package_id;
    for (i = 0; i < tracks; ++i) { c->pc[i] = 70000 + i * 13; c->wait[i] = 0.25f * (float)(i + 1); c->delay_target[i] = 1.5f + (float)i; }
    for (i = 0; i < CAMPAIGN_MAX_CONVERSATIONS; ++i) c->conv_status[i] = (uint8_t)(1 + i % 6);
    for (i = 0; i < CAMPAIGN_MAX_GLOBALS; ++i) c->globals[i] = (float)(i + 1);
    for (i = 0; i < spawns; ++i) { c->spawn_original_count[i] = 1; c->spawn_body_vitality[i] = i < 300 ? 1.0f : 0.0f; }
    for (i = 0; i < 40; ++i) { c->spawn_flags[i * 7 % spawns] = 1; c->spawn_health[i * 7 % spawns] = 40.0f; }
    for (i = 0; i < (spawns + 31) / 32; ++i) { c->spawn_active[i] = 0xffffffffu; c->spawn_dead[i] = 0x55555555u; }
    for (i = 0; i < devices; ++i) { c->door_power[i] = 1.0f; c->door_position[i] = i % 3 ? 0.0f : 1.0f; }
    for (i = 0; i < 32; ++i) c->sound_tags[i] = CAMPAIGN_NONE;
    a->actor_count = SAVE_MAX_ACTORS;
    for (i = 0; i < a->actor_count; ++i) a->actors[i] = (save_actor_t){ i, { 1, 2, 3 }, 1, 50, 25, 0, 1 };
    a->blind[0] = 0x00000104u; a->blind[1] = 1u << 31; a->deaf[0] = 1u << 7;
    a->device_count = devices; a->group_count = 32; a->collected_count = 60;
    for (i = 0; i < a->device_count; ++i) a->devices[i] = (save_device_t){ (uint16_t)i, 1.0f, 1.0f, 0 };
    for (i = 0; i < a->group_count; ++i) a->groups[i] = (save_group_t){ (uint16_t)i, 1.0f, 1 };
    size_t size = save_pack(a, buffer, sizeof(buffer));
    CHECK(size > 0 && size <= SAVE_MAX_BYTES);
    CHECK(save_unpack(b, buffer, size) == SAVE_OK && b->device_count == devices && b->group_count == 32 && b->actor_count >= 40);
    CHECK(!memcmp(b->blind, a->blind, sizeof(a->blind)) && !memcmp(b->deaf, a->deaf, sizeof(a->deaf)));
    CHECK(!memcmp(b->script.pc, c->pc, sizeof(c->pc)) && !memcmp(b->script.spawn_original_count, c->spawn_original_count, sizeof(c->spawn_original_count)));
    printf("map %u late game: %zu of %d bytes, %u of %u units kept, %u tracks, %u spawns, %u devices\n", map, size, SAVE_MAX_BYTES, b->actor_count, a->actor_count, tracks, spawns, devices);
    for (i = 0; i < spawns; ++i) { c->spawn_body_vitality[i] = 0.5f; c->spawn_flags[i] = 3; c->spawn_health[i] = 40.0f; }
    size = save_pack(a, buffer, sizeof(buffer));
    printf("map %u absolute worst: %zu bytes (0 means refused)\n", map, size);
    CHECK(size == 0 || size <= SAVE_MAX_BYTES);
    free(a); free(b);
    printf("savegame disc 2 checks: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}

/* Host: cc -std=gnu17 -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/savegame_compat_test.c src/savegame.c -lm
 * run: <exe> write <file> <map>   writes the save of fill() for map index <map> (how tests/fixtures/save_v6_map*.bin were made, with the v0.3.0 savegame.c)
 *      <exe> check <file> <map>   the save of fill() packs to exactly the bytes of <file> and <file> unpacks to fill()'s fields
 *      <exe> disc2                a disc 2 save (map 7) keeps the blind / deaf bits of encounters 64..95 (CAMPAIGN_MAX_ENCOUNTERS 96)
 * The a10 .. b40 files (map index < CAMPAIGN_DISC2_MAP) keep the SAVE_VERSION 6 layout of the v0.3.0 tester image: the blind / deaf arrays are written 64 encounters wide. */
#include "savegame.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)

static void fill(save_t *a, unsigned map) {
    campaign_snapshot_t *c = &a->script;
    unsigned i;
    memset(a, 0, sizeof(*a));
    a->map = (uint8_t)map; a->difficulty = 2; a->bsp = 1; a->package_id = 0x5a5e0006u; a->allegiance = 5;
    a->track_count = 40; a->spawn_count = 300;
    c->bsp = 1; c->difficulty = 2; c->status = CAMP_PLAYING; c->generation = a->package_id; c->random_seed = 1234567u;
    for (i = 0; i < 40; ++i) { c->pc[i] = 900 + i * 7; c->wait[i] = (i % 3) ? 0.5f * (float)i : 0.0f; c->delay_target[i] = (i % 4) ? 2.0f + (float)i : -1.0f; }
    for (i = 0; i < 10; ++i) c->conv_status[i] = (uint8_t)(i % 7);
    for (i = 0; i < 20; ++i) c->globals[i] = (float)i * 1.5f;
    for (i = 0; i < 300; ++i) { c->spawn_original_count[i] = (uint16_t)(i % 3); c->spawn_body_vitality[i] = (i % 5) ? 1.0f : 0.25f; }
    for (i = 0; i < 300 / 32; ++i) { c->spawn_active[i] = 0x0f0f0f0fu ^ i; c->spawn_dead[i] = 0x01010101u << (i & 3); }
    for (i = 0; i < 12; ++i) { c->door_power[i * 3] = 1.0f; c->door_position[i * 3] = 0.5f; }
    for (i = 0; i < 32; ++i) c->sound_tags[i] = CAMPAIGN_NONE;
    for (i = 0; i < 3; ++i) a->eye[i] = 10.0f * (float)(i + 1);
    a->yaw = 1.25f; a->health = 0.75f; a->shield = 1.0f; a->grenades = 2; a->weapon_kind = 1; a->armed = 1;
    a->actor_count = 30;
    for (i = 0; i < a->actor_count; ++i) a->actors[i] = (save_actor_t){ i * 3, { (float)i, 2, 3 }, 0.5f, 40, 10, (uint8_t)(i % 2), 1 };
    a->device_count = 5;
    for (i = 0; i < a->device_count; ++i) a->devices[i] = (save_device_t){ (uint16_t)(i * 9), 1.0f, 0.5f, 0 };
    a->group_count = 3;
    for (i = 0; i < a->group_count; ++i) a->groups[i] = (save_group_t){ (uint16_t)i, 0.25f, 1 };
    a->collected_count = 4;
    for (i = 0; i < a->collected_count; ++i) a->collected[i] = 0x10000u + i;
    a->blind[0] = 0x00000104u; a->blind[1] = 1u << 31; a->deaf[0] = 1u << 7; a->deaf[1] = 3u;   /* encounters 2, 8, 63, 7, 32, 33: below 64, the width of a disc 1 file */
}

int main(int argc, char **argv) {
    static uint8_t buffer[SAVE_MAX_BYTES], file[SAVE_MAX_BYTES + 1];
    save_t *a = calloc(1, sizeof(*a)), *b = calloc(1, sizeof(*b));
    if (argc >= 4 && !strcmp(argv[1], "write")) {
        fill(a, (unsigned)atoi(argv[3]));
        size_t size = save_pack(a, buffer, sizeof(buffer));
        FILE *f = fopen(argv[2], "wb");
        CHECK(size > 0 && f && fwrite(buffer, 1, size, f) == size);
        if (f) fclose(f);
        printf("wrote %zu bytes\n", size);
    } else if (argc >= 4 && !strcmp(argv[1], "check")) {
        FILE *f = fopen(argv[2], "rb");
        size_t n = f ? fread(file, 1, sizeof(file), f) : 0;
        if (f) fclose(f);
        fill(a, (unsigned)atoi(argv[3]));
        size_t size = save_pack(a, buffer, sizeof(buffer));
        CHECK(n > 0 && file[4] == 6 && buffer[4] == SAVE_VERSION);                  /* the v0.3.0 file is version 6, today's is 10 (the player team's pairs, the incident counters, the begin_random masks, the resume rows) */
        CHECK(size == n + 12);                                                         /* twelve bytes longer: the player's allegiance records, the begin_random site count (#359), then the resume byte (#391 R2) at the end of the body */
        CHECK(!memcmp(buffer, file, 4) && !memcmp(buffer + 5, file + 5, 15) && !memcmp(buffer + 28, file + 28, n - 28));   /* identical to the v0.3.0 file but for the version, the body size, the checksum and the tail */
        CHECK(!memcmp(buffer + size - 10, "\0\0\0\0\0\0\0\0\0\0", 10));                                     /* fill() arms no record */
        CHECK(save_unpack(b, file, n) == SAVE_OK);                                     /* and the v0.3.0 file loads (SAVE_MIN_VERSION) */
        CHECK(b->map == a->map && b->actor_count == a->actor_count && b->device_count == a->device_count && b->track_count == a->track_count);
        CHECK(!memcmp(b->blind, a->blind, sizeof(a->blind)) && !memcmp(b->deaf, a->deaf, sizeof(a->deaf)));
        CHECK(!memcmp(b->script.pc, a->script.pc, sizeof(a->script.pc)) && !memcmp(b->script.spawn_active, a->script.spawn_active, sizeof(a->script.spawn_active)));
        printf("checked %zu bytes\n", n);
#if CAMPAIGN_MAX_ENCOUNTERS > 64   /* built against the v0.3.0 headers (which made the fixtures) this mode does not exist */
    } else if (argc >= 2 && !strcmp(argv[1], "disc2")) {
        fill(a, 7);
        a->blind[2] = 1u << 31; a->deaf[2] = 1u;   /* encounters 95 and 64 */
        a->script.timer_reference = 1234; a->script.timer_ticks = 10800; a->script.timer_flash_cutoff = 900; a->script.timer_x = -20; a->script.timer_y = 40;
        a->script.timer_corner = 1; a->script.timer_paused = 1; a->script.timer_enabled = 1;   /* the d40 HUD timer: a disc 2 file keeps it */
        size_t size = save_pack(a, buffer, sizeof(buffer));
        CHECK(size > 0 && save_unpack(b, buffer, size) == SAVE_OK);
        CHECK(!memcmp(b->blind, a->blind, sizeof(a->blind)) && !memcmp(b->deaf, a->deaf, sizeof(a->deaf)));
        CHECK(b->script.timer_reference == 1234 && b->script.timer_ticks == 10800 && b->script.timer_flash_cutoff == 900 && b->script.timer_x == -20 && b->script.timer_y == 40 &&
              b->script.timer_corner == 1 && b->script.timer_paused == 1 && b->script.timer_enabled == 1);
        fill(a, 4);
        size_t disc1 = save_pack(a, buffer, sizeof(buffer));
        fill(a, 7);
        CHECK(size == disc1 + 8 + (CAMPAIGN_MAX_SPAWNS - CAMPAIGN_DISC1_SPAWNS) / 8 + 2 * 4 * (CAMPAIGN_MAX_SPAWNS - CAMPAIGN_DISC1_SPAWNS) / 32 + 16);   /* + the HUD timer's 16 bytes */   /* one more blind and deaf word; the spawn bitmap and the active / dead words of 448 more rows */
        printf("disc 2: %zu bytes, disc 1: %zu bytes\n", size, disc1);
#endif
    } else { fprintf(stderr, "usage\n"); return 2; }
    free(a); free(b);
    printf("savegame compat checks: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}

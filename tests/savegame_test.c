/* Host: cc -std=gnu17 -Isrc -Ithird_party/sh4zam/include tests/savegame_test.c src/savegame.c -lm */
#include "savegame.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); ++failed; } } while (0)

static save_t *sample(void) {
    save_t *s = calloc(1, sizeof(*s));
    campaign_snapshot_t *c = &s->script;
    unsigned i;
    s->map = 0; s->difficulty = 2; s->won = 0; s->bsp = 3; s->package_id = 0xabcdef12u;
    s->track_count = 72; s->spawn_count = 233;
    for (i = 0; i < 72; ++i) { c->pc[i] = 1000 + i * 7; c->delay_target[i] = -1.0f; c->wait[i] = i % 5 == 0 ? 1.5f * i : 0.0f; }
    c->delay_target[4] = 30.0f;
    for (i = 0; i < 128; ++i) c->globals[i] = i % 3 == 0 ? (float)i : 0.0f;
    c->bsp = 3; c->stage = 2; c->difficulty = 2; c->status = CAMP_PLAYING; c->objective = 27; c->generation = s->package_id; c->random_seed = 99;
    c->nav[1].used = 1; c->nav[1].flag = 40; c->nav[1].arrow = 1; c->nav[1].z = 0.5f;
    c->help_show = 1; c->help_message = 12; c->action_flags = 33;
    for (i = 0; i < 245; ++i) { c->door_position[i] = i % 4 == 0 ? 1.0f : 0.0f; c->door_power[i] = i % 7 == 0 ? 0.0f : 1.0f; }
    for (i = 0; i < 233; ++i) { c->spawn_body_vitality[i] = i % 3 ? 1.0f : 0.5f; c->spawn_original_count[i] = (uint16_t)(i % 2); c->spawn_flags[i] = (uint8_t)(i % 6 == 0); }
    c->spawn_active[0] = 0xff00ff00u; c->spawn_dead[1] = 5u; c->object_touched[3] = 7u; c->object_alive[3] = 5u;
    c->spawn_health[12] = 33.0f; c->conv_status[4] = 6; c->conv_status[58] = 5;   /* a30 reaches conversation 58 */
    c->dormant[0] = 0x80000011u; c->dormant[3] = 0x20000000u;                       /* tracks 0, 4, 31 and 125 still asleep */
    for (i = 0; i < 32; ++i) c->sound_tags[i] = CAMPAIGN_NONE;
    s->eye[0] = -12.5f; s->eye[1] = 4.0f; s->eye[2] = 1.7f; s->yaw = 1.25f; s->pitch = -0.2f; s->head = 0.65f;
    s->armed = 1; s->hud_hide = 8; s->hud_blink = 2; s->look_invert = 1; s->max_body = 100; s->max_shield = 75;
    s->music = 2905; s->music_alt = 1; s->music_volume = 200;
    s->health = 80; s->shield = 33; s->grenades = 2; s->plasma_grenades = 1; s->grenade_type = 1; s->weapon_kind = WPN_RIFLE;
    s->slots[WPN_PISTOL] = (save_slot_t){ 1, 0, 12, 48, 0.1f, 0.2f };
    s->slots[WPN_RIFLE] = (save_slot_t){ 1, 0, 60, 120, 0.0f, 0.0f };
    s->actor_count = 150;
    for (i = 0; i < s->actor_count; ++i) s->actors[i] = (save_actor_t){ 5000 + i, { (float)i, (float)i * 2, 0.5f }, 0.3f * i, 40, 20, (uint8_t)(i % 9 == 0), (uint8_t)(i % 4) };
    s->device_count = 120;
    for (i = 0; i < s->device_count; ++i) s->devices[i] = (save_device_t){ (uint16_t)(i * 3), 1.0f, 1.0f, (uint8_t)(i & 1) };
    s->group_count = 60;
    for (i = 0; i < s->group_count; ++i) s->groups[i] = (save_group_t){ (uint16_t)(i * 5), 0.25f * (float)(i & 3), (uint8_t)(i & 3) };
    s->collected_count = 40;
    for (i = 0; i < s->collected_count; ++i) s->collected[i] = 9000 + i * 3;
    return s;
}

static void test_round_trip(void) {
    static uint8_t buffer[SAVE_MAX_BYTES + 64];
    save_t *a = sample(), *b = calloc(1, sizeof(*b));
    size_t size = save_pack(a, buffer, sizeof(buffer));
    CHECK(size > 0 && size <= SAVE_MAX_BYTES);
    printf("save: %zu bytes (%zu VMU blocks with the file overhead), %u units\n", size, (size + SAVE_FILE_OVERHEAD + SAVE_BLOCK - 1) / SAVE_BLOCK, a->actor_count);
    CHECK(save_unpack(b, buffer, size) == SAVE_OK);
    CHECK(b->map == a->map && b->difficulty == 2 && b->bsp == 3 && b->package_id == a->package_id && !b->won);
    CHECK(!memcmp(b->script.pc, a->script.pc, sizeof(uint32_t) * 72));
    CHECK(!memcmp(b->script.wait, a->script.wait, sizeof(float) * 72) && !memcmp(b->script.delay_target, a->script.delay_target, sizeof(float) * 72));
    CHECK(!memcmp(b->script.globals, a->script.globals, sizeof(a->script.globals)));
    CHECK(!memcmp(b->script.door_position, a->script.door_position, sizeof(a->script.door_position)));
    CHECK(!memcmp(b->script.door_power, a->script.door_power, sizeof(a->script.door_power)));
    CHECK(!memcmp(b->script.spawn_active, a->script.spawn_active, sizeof(a->script.spawn_active)) && !memcmp(b->script.spawn_dead, a->script.spawn_dead, sizeof(a->script.spawn_dead)));
    CHECK(!memcmp(b->script.object_touched, a->script.object_touched, sizeof(a->script.object_touched)) && !memcmp(b->script.object_alive, a->script.object_alive, sizeof(a->script.object_alive)));
    CHECK(!memcmp(b->script.spawn_body_vitality, a->script.spawn_body_vitality, sizeof(a->script.spawn_body_vitality)));
    CHECK(!memcmp(b->script.spawn_original_count, a->script.spawn_original_count, sizeof(a->script.spawn_original_count)));
    CHECK(!memcmp(b->script.spawn_flags, a->script.spawn_flags, sizeof(a->script.spawn_flags)) && b->script.spawn_health[12] == 33.0f);
    CHECK(b->script.stage == 2 && b->script.objective == 27 && b->script.random_seed == 99 && b->script.generation == a->package_id && b->script.help_message == 12);
    CHECK(b->script.nav[1].used == 1 && b->script.nav[1].flag == 40 && b->script.nav[1].z == 0.5f && b->script.conv_status[4] == 6);
    CHECK(b->script.conv_status[58] == 5 && !memcmp(b->script.conv_status, a->script.conv_status, sizeof(a->script.conv_status)));
    CHECK(!memcmp(b->script.dormant, a->script.dormant, sizeof(a->script.dormant)) && b->script.dormant[0] == 0x80000011u && b->script.dormant[3] == 0x20000000u);
    CHECK(b->script.sound_tags[0] == CAMPAIGN_NONE && b->script.sound_remaining[0] == 0.0f);
    CHECK(b->eye[0] == -12.5f && b->yaw == 1.25f && b->head == 0.65f && b->armed && b->hud_hide == 8 && b->look_invert == 1);
    CHECK(b->music == 2905 && b->music_alt == 1 && b->music_volume == 200 && b->health == 80 && b->shield == 33 && b->grenade_type == 1);
    CHECK(b->weapon_kind == WPN_RIFLE && b->slots[WPN_PISTOL].mag == 12 && b->slots[WPN_RIFLE].reserve == 120 && b->slots[WPN_PISTOL].heat == 0.1f);
    CHECK(b->actor_count == 150 && !memcmp(b->actors, a->actors, sizeof(save_actor_t) * 150));
    CHECK(b->device_count == 120 && !memcmp(b->devices, a->devices, sizeof(save_device_t) * 120));
    CHECK(b->group_count == 60 && !memcmp(b->groups, a->groups, sizeof(save_group_t) * 60));
    CHECK(b->collected_count == 40 && !memcmp(b->collected, a->collected, sizeof(uint32_t) * 40));
    save_info_t info;
    CHECK(save_peek(&info, buffer, size) == SAVE_OK && info.map == 0 && info.difficulty == 2 && info.bsp == 3 && info.package_id == a->package_id);
    free(a); free(b);
}

static void test_damage(void) {
    static uint8_t buffer[SAVE_MAX_BYTES + 64], copy[SAVE_MAX_BYTES + 64];
    save_t *a = sample(), *b = calloc(1, sizeof(*b));
    size_t size = save_pack(a, buffer, sizeof(buffer));
    memcpy(copy, buffer, size);
    CHECK(save_unpack(b, copy, size - 1) == SAVE_BAD_FORMAT);
    copy[size / 2] ^= 0x10;
    CHECK(save_unpack(b, copy, size) == SAVE_BAD_CRC && save_peek(NULL, copy, size) == SAVE_BAD_CRC);
    memcpy(copy, buffer, size);
    copy[0] = 'X';
    CHECK(save_unpack(b, copy, size) == SAVE_BAD_FORMAT);
    memcpy(copy, buffer, size);
    copy[4] = SAVE_VERSION + 1;
    CHECK(save_unpack(b, copy, size) == SAVE_BAD_FORMAT);
    memcpy(copy, buffer, size);
    copy[6] = 9;   /* a difficulty beyond Legendary in the header */
    CHECK(save_unpack(b, copy, size) == SAVE_CORRUPT);
    CHECK(save_unpack(b, buffer, 10) == SAVE_BAD_FORMAT);
    free(a); free(b);
}

static void test_size_cap(void) {
    static uint8_t buffer[SAVE_MAX_BYTES * 2];
    save_t *a = sample(), *b = calloc(1, sizeof(*b));
    unsigned i;
    /* a worst case: every unit slot, every device and group changed, every float array busy */
    a->actor_count = SAVE_MAX_ACTORS;
    for (i = 0; i < a->actor_count; ++i) a->actors[i] = (save_actor_t){ i, { 1, 2, 3 }, 1, 50, 25, 0, 1 };
    a->device_count = SAVE_MAX_DEVICES;
    for (i = 0; i < a->device_count; ++i) a->devices[i] = (save_device_t){ (uint16_t)i, 0.5f, 0.5f, 1 };
    a->group_count = SAVE_MAX_GROUPS;
    for (i = 0; i < a->group_count; ++i) a->groups[i] = (save_group_t){ (uint16_t)i, 0.5f, 1 };
    for (i = 0; i < CAMPAIGN_MAX_OBJECTS; ++i) { a->script.door_position[i] = 0.5f; a->script.door_power[i] = 0.5f; }
    size_t size = save_pack(a, buffer, sizeof(buffer));
    /* devices and groups alone are over the cap: the file is refused rather than cut mid-record */
    CHECK(size == 0);
    a->device_count = 160; a->group_count = 100;
    size = save_pack(a, buffer, sizeof(buffer));
    CHECK(size > 0 && size <= SAVE_MAX_BYTES);
    CHECK(save_unpack(b, buffer, size) == SAVE_OK && b->actor_count < SAVE_MAX_ACTORS && b->actor_count > 0);   /* the farthest units were dropped to fit */
    printf("save cap: %u of %u units kept in %zu bytes\n", b->actor_count, a->actor_count, size);
    free(a); free(b);
}

/* Vehicles spec D2 (P-A3): the a30 worst case against the 14208 byte VMU cap. Every one of the 160 tracks is running at a distinct pc with a
 * wait and a sleep target, all 64 conversations have a status, 256 spawns are placed, the doors and groups are busy and 32 units are alive.
 * The file must fit as it is, or save_pack must drop units to make it fit; it must never refuse a state whose devices and groups alone fit. */
static void test_a30_worst_case(void) {
    static uint8_t buffer[SAVE_MAX_BYTES * 2];
    save_t *a = sample(), *b = calloc(1, sizeof(*b));
    campaign_snapshot_t *c = &a->script;
    unsigned i;
    a->track_count = CAMPAIGN_MAX_TRACKS; a->spawn_count = 256;
    for (i = 0; i < CAMPAIGN_MAX_TRACKS; ++i) { c->pc[i] = 70000 + i * 13; c->wait[i] = 0.25f * (float)(i + 1); c->delay_target[i] = 1.5f + (float)i; }
    for (i = 0; i < CAMPAIGN_MAX_CONVERSATIONS; ++i) c->conv_status[i] = (uint8_t)(1 + i % 6);
    for (i = 0; i < CAMPAIGN_MAX_TRACKS / 32; ++i) c->dormant[i] = 0xa5a5a5a5u;
    for (i = 0; i < CAMPAIGN_MAX_GLOBALS; ++i) c->globals[i] = (float)(i + 1);
    for (i = 0; i < 256; ++i) { c->spawn_body_vitality[i] = 0.5f; c->spawn_original_count[i] = 2; c->spawn_flags[i] = 3; c->spawn_health[i] = 40.0f; }
    for (i = 0; i < CAMPAIGN_MAX_SPAWNS / 32; ++i) { c->spawn_active[i] = 0xffffffffu; c->spawn_dead[i] = 0x0f0f0f0fu; }
    for (i = 0; i < 61; ++i) { c->door_position[i] = 0.5f; c->door_power[i] = 0.5f; }   /* a30 has 4 machines and 61 named objects */
    a->actor_count = 32;
    a->device_count = 4; a->group_count = 8; a->collected_count = 40;
    size_t size = save_pack(a, buffer, sizeof(buffer));
    CHECK(size > 0 && size <= SAVE_MAX_BYTES);
    CHECK(save_unpack(b, buffer, size) == SAVE_OK && b->track_count == CAMPAIGN_MAX_TRACKS);
    CHECK(b->actor_count == 32);   /* nothing had to be dropped */
    CHECK(!memcmp(b->script.pc, a->script.pc, sizeof(c->pc)) && !memcmp(b->script.wait, a->script.wait, sizeof(c->wait)));
    CHECK(!memcmp(b->script.delay_target, a->script.delay_target, sizeof(c->delay_target)));
    CHECK(!memcmp(b->script.conv_status, a->script.conv_status, sizeof(c->conv_status)) && !memcmp(b->script.dormant, a->script.dormant, sizeof(c->dormant)));
    printf("a30 worst case: %zu of %d bytes (%u tracks, %u conversations, %u units)\n", size, SAVE_MAX_BYTES, a->track_count, CAMPAIGN_MAX_CONVERSATIONS, a->actor_count);
    /* a full a10 sized unit list on top: units are the part that gives way, the script and device state is kept whole */
    a->actor_count = SAVE_MAX_ACTORS;
    for (i = 0; i < a->actor_count; ++i) a->actors[i] = (save_actor_t){ i, { 1, 2, 3 }, 1, 50, 25, 0, 1 };
    size = save_pack(a, buffer, sizeof(buffer));
    CHECK(size > 0 && size <= SAVE_MAX_BYTES);
    CHECK(save_unpack(b, buffer, size) == SAVE_OK && b->actor_count > 0 && b->actor_count <= SAVE_MAX_ACTORS);
    CHECK(!memcmp(b->script.pc, a->script.pc, sizeof(c->pc)) && b->group_count == 8 && b->device_count == 4);
    printf("a30 worst case with %u units asked: %u kept in %zu bytes\n", SAVE_MAX_ACTORS, b->actor_count, size);
    free(a); free(b);
}

int main(void) {
    test_round_trip();
    test_damage();
    test_size_cap();
    test_a30_worst_case();
    printf("savegame checks: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}

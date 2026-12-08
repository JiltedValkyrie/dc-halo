/* Host: cc -std=gnu17 -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/savegame_test.c src/savegame.c -lm */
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
    s->allegiance = (1u << 2) | (1u << 5);   /* human+sentinel and flood+sentinel allied by a script (level.c allegiance_pack) */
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
    c->random_mask[3] = 5u; c->random_mask[63] = 0x8001u;                           /* #359: two begin_random sites part way through */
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
    /* F11: a ship mid path with its squad aboard, a truck on the ground, a Pelican carrying a jeep */
    s->vehicle_count = 3;
    s->vehicles[0] = (save_vehicle_t){ .slot = 0, .placement = 7, .type = 3, .enterable = 1, .parent = 0, .parent_seat = 0xff, .door_state = 1, .door_tick = 17, .path_state = 1, .path_mode = 0,
                                       .path_index = 9, .path_tick = 412, .path_key = 33, .flags = 2, .serial = 5, .rider_count = 3,
                                       .com = { 10.5f, -3.25f, 40.0f }, .forward = { 0, 1, 0 }, .up = { 0, 0, 1 }, .path_kpos = { 1, 2, 3 }, .path_off = { 0.5f, 0, -0.25f } };
    for (i = 0; i < 3; ++i) s->vehicles[0].riders[i] = (save_rider_t){ (uint8_t)(i + 2), 2, (uint16_t)(100 + i) };
    s->vehicles[1] = (save_vehicle_t){ .slot = 2, .placement = 1, .type = 0, .enterable = 1, .parent_seat = 0xff, .pilot = 0, .flags = 0, .serial = 6, .rider_count = 1,
                                       .driver_seat = 1, .com = { -5, 6, 7.5f }, .forward = { 1, 0, 0 }, .up = { 0, 0, 1 }, .vel = { 0.01f, 0, -0.002f } };
    s->vehicles[1].riders[0] = (save_rider_t){ 0, 2, 77 };
    s->vehicles[2] = (save_vehicle_t){ .slot = 5, .placement = 3, .type = 2, .enterable = 1, .parent = 0, .parent_seat = 0xff, .serial = 7, .rider_count = 1, .com = { 1, 1, 1 }, .forward = { 0, 1, 0 }, .up = { 0, 0, 1 } };
    s->vehicles[2].riders[0] = (save_rider_t){ 0, 3, 5 };   /* the cargo seat: the vehicle in slot 4 */
    s->vehicles[2].flags = SAVE_VEH_DAMAGED | SAVE_VEH_FLY_LIST;   /* CE fidelity F: a hurt Banshee flying a live command list (the conditional fields) */
    s->vehicles[2].body = 0.35f; s->vehicles[2].fly_list = 2; s->vehicles[2].fly_atom = 3; s->vehicles[2].fly_radius = 2.0f;
    s->vehicles[1].rider_count = 2; s->vehicles[1].riders[1] = (save_rider_t){ 1, 1, 1 };   /* the player in the second seat of the truck */
    s->board_count = 2;
    s->board[0] = (save_board_t){ 301, 2, 1 }; s->board[1] = (save_board_t){ 77, 0, 15 };   /* marines walking to a seat */
    return s;
}

static void test_round_trip(void) {
    static uint8_t buffer[SAVE_MAX_BYTES + 64];
    save_t *a = sample(), *b = calloc(1, sizeof(*b));
    size_t size = save_pack(a, buffer, sizeof(buffer));
    CHECK(size > 0 && size <= SAVE_MAX_BYTES);
    printf("save: %zu bytes (%zu VMU blocks with the file overhead), %u units\n", size, (size + SAVE_FILE_OVERHEAD + SAVE_BLOCK - 1) / SAVE_BLOCK, a->actor_count);
    CHECK(save_unpack(b, buffer, size) == SAVE_OK);
    CHECK(b->map == a->map && b->difficulty == 2 && b->bsp == 3 && b->package_id == a->package_id && !b->won && b->allegiance == a->allegiance);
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
    CHECK(!memcmp(b->script.random_mask, a->script.random_mask, sizeof(a->script.random_mask)) && b->script.random_mask[63] == 0x8001u);
    CHECK(b->script.sound_tags[0] == CAMPAIGN_NONE && b->script.sound_remaining[0] == 0.0f);
    CHECK(b->eye[0] == -12.5f && b->yaw == 1.25f && b->head == 0.65f && b->armed && b->hud_hide == 8 && b->look_invert == 1);
    CHECK(b->music == 2905 && b->music_alt == 1 && b->music_volume == 200 && b->health == 80 && b->shield == 33 && b->grenade_type == 1);
    CHECK(b->weapon_kind == WPN_RIFLE && b->slots[WPN_PISTOL].mag == 12 && b->slots[WPN_RIFLE].reserve == 120 && b->slots[WPN_PISTOL].heat == 0.1f);
    CHECK(b->actor_count == 150 && !memcmp(b->actors, a->actors, sizeof(save_actor_t) * 150));
    CHECK(b->device_count == 120 && !memcmp(b->devices, a->devices, sizeof(save_device_t) * 120));
    CHECK(b->group_count == 60 && !memcmp(b->groups, a->groups, sizeof(save_group_t) * 60));
    CHECK(b->collected_count == 40 && !memcmp(b->collected, a->collected, sizeof(uint32_t) * 40));
    CHECK(b->vehicle_count == 3 && a->vehicle_count == 3);
    for (unsigned v = 0; v < 3; ++v) {   /* field by field: the rows hold padding, so no memcmp over the struct */
        const save_vehicle_t *x = &a->vehicles[v], *y = &b->vehicles[v];
        CHECK(x->slot == y->slot && x->placement == y->placement && x->type == y->type && x->flags == y->flags && x->serial == y->serial);
        CHECK(!memcmp(x->com, y->com, 12) && !memcmp(x->forward, y->forward, 12) && !memcmp(x->up, y->up, 12) && !memcmp(x->vel, y->vel, 12));
        CHECK(x->enterable == y->enterable && x->parent == y->parent && x->parent_seat == y->parent_seat && x->door_state == y->door_state && x->door_tick == y->door_tick);
        CHECK(x->driver_seat == y->driver_seat && x->gunner_seat == y->gunner_seat && x->pilot == y->pilot && x->path_state == y->path_state);
        CHECK(x->path_state == 0 || (x->path_mode == y->path_mode && x->path_index == y->path_index && x->path_tick == y->path_tick && x->path_key == y->path_key &&
                                    !memcmp(x->path_kpos, y->path_kpos, 12) && !memcmp(x->path_off, y->path_off, 12)));
        CHECK(x->rider_count == y->rider_count);
        for (unsigned r = 0; r < x->rider_count && r < SAVE_MAX_RIDERS; ++r) CHECK(x->riders[r].seat == y->riders[r].seat && x->riders[r].kind == y->riders[r].kind && x->riders[r].ref == y->riders[r].ref);
    }
    CHECK(b->vehicles[1].rider_count == 2 && b->vehicles[1].riders[1].kind == 1 && b->vehicles[1].riders[1].seat == 1);
    CHECK(b->vehicles[2].body == 0.35f && b->vehicles[2].fly_list == 2 && b->vehicles[2].fly_atom == 3 && b->vehicles[2].fly_radius == 2.0f);   /* CE fidelity F */
    CHECK(b->vehicles[1].body == 1.0f && b->vehicles[1].fly_list == -1);   /* no flag bits: the fields are not in the file, the reader's defaults (a version 6 row) */
    CHECK(b->board_count == 2 && !memcmp(b->board, a->board, sizeof(save_board_t) * 2));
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
    a->track_count = CAMPAIGN_MAX_TRACKS; a->spawn_count = 256; a->vehicle_count = 0;   /* the sample carries three vehicles; the worst case first without a table, then with one */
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
    {   /* F11 (work item H): the vehicle table on top. a30's table peaks at 8 vehicles (VEHICLE_MAX 10): a dropship with 8 riders, a Pelican with 12 and a jeep in its cargo seat, two more ships, three
         * trucks. The measured price must leave the script and the 32 units whole. */
        const size_t without = size;
        a->vehicle_count = 8;
        for (i = 0; i < 8; ++i) {
            a->vehicles[i] = (save_vehicle_t){ .slot = (uint8_t)i, .placement = (uint16_t)(i + 1), .type = (uint16_t)(i % 4), .enterable = 1, .parent_seat = 0xff, .path_state = i < 5, .path_mode = 1, .path_index = (uint16_t)(i + 1),
                                               .path_tick = (uint16_t)(100 * i), .path_key = (uint16_t)(7 * i), .serial = i + 1, .flags = 2, .door_state = 1, .door_tick = 3, .pilot = 1,
                                               .com = { 1.5f * i, 2, 3 }, .forward = { 0, 1, 0 }, .up = { 0, 0, 1 }, .vel = { 0.1f, 0.2f, 0.3f }, .path_kpos = { 1, 2, 3 }, .path_off = { 4, 5, 6 } };
            a->vehicles[i].rider_count = i == 0 ? 8 : i == 1 ? 12 : 2;
            for (unsigned r = 0; r < a->vehicles[i].rider_count; ++r) a->vehicles[i].riders[r] = (save_rider_t){ (uint8_t)r, 2, (uint16_t)(1 + i * 16 + r) };
        }
        size = save_pack(a, buffer, sizeof(buffer));
        CHECK(size > without && size <= SAVE_MAX_BYTES);
        CHECK(save_unpack(b, buffer, size) == SAVE_OK && b->actor_count == 32 && b->vehicle_count == 8 && !memcmp(b->script.pc, a->script.pc, sizeof(c->pc)));
        printf("a30 worst case with 8 vehicles and 30 riders: %zu of %d bytes (+%zu for the table), 32 units kept\n", size, SAVE_MAX_BYTES, size - without);
        /* and the absolute worst table: 10 vehicles, every seat taken (160 riders), all on a path */
        a->vehicle_count = 10;
        for (i = 0; i < 10; ++i) {
            a->vehicles[i] = a->vehicles[i % 8];
            a->vehicles[i].slot = (uint8_t)i; a->vehicles[i].path_state = 1; a->vehicles[i].rider_count = SAVE_MAX_RIDERS;
            for (unsigned r = 0; r < SAVE_MAX_RIDERS; ++r) a->vehicles[i].riders[r] = (save_rider_t){ (uint8_t)r, 2, (uint16_t)(1 + i * 16 + r) };
        }
        size = save_pack(a, buffer, sizeof(buffer));
        CHECK(size > 0 && size <= SAVE_MAX_BYTES);
        CHECK(save_unpack(b, buffer, size) == SAVE_OK && b->actor_count > 0 && b->vehicle_count == 10);
        printf("a30 worst case with a full table (10 vehicles, 160 riders): %zu of %d bytes, %u units kept\n", size, SAVE_MAX_BYTES, b->actor_count);
        /* CE fidelity G0: VEHICLE_MAX 36 (b40_a holds 35 placements). On top of a30's worst script state a full table does not fit the 30 blocks:
         * save_pack drops the empty vehicle rows first, then the farthest units, then the other rows the player does not ride (last first); the
         * player's vehicle always stays and the file still packs (before, it would not save at all). */
        a->vehicle_count = SAVE_MAX_VEHICLES;
        for (i = 0; i < SAVE_MAX_VEHICLES; ++i) {
            a->vehicles[i] = a->vehicles[i % 8];
            a->vehicles[i].slot = (uint8_t)i; a->vehicles[i].path_state = 0; a->vehicles[i].rider_count = i % 3 ? 1 : 0;
            a->vehicles[i].riders[0] = (save_rider_t){ 0, (uint8_t)(i == 7 ? 1 : 2), (uint16_t)(1 + i) };   /* row 7: the player */
        }
        size = save_pack(a, buffer, sizeof(buffer));
        CHECK(size > 0 && size <= SAVE_MAX_BYTES);
        CHECK(save_unpack(b, buffer, size) == SAVE_OK && b->vehicle_count > 0 && b->vehicle_count < SAVE_MAX_VEHICLES);
        {
            int player_row = 0, empty_rows = 0;
            for (unsigned k = 0; k < b->vehicle_count; ++k) { player_row |= b->vehicles[k].slot == 7 && b->vehicles[k].riders[0].kind == 1; empty_rows += b->vehicles[k].rider_count == 0; }
            CHECK(player_row && empty_rows == 0);   /* the player's vehicle stays, the empty rows went first */
        }
        printf("a full G0 table on a30's worst script state: %u of %d vehicle rows kept, %u units, %zu of %d bytes\n", b->vehicle_count, SAVE_MAX_VEHICLES, b->actor_count, size, SAVE_MAX_BYTES);
        a->vehicle_count = 0;
        size = save_pack(a, buffer, sizeof(buffer));
    }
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

/* Work item H review: the a50 worst case against the 14208 byte cap (docs/archive/feature/SAVEGAME.md said it was not measured). a50 compiles to 139 tracks, 689 spawns, 216 devices and 26 scenario groups.
 * "Late game": every spawn has been placed once (a generation count each), 300 are alive (vitality), every device is busy (door_power is written for EVERY valid device by level.c, so a
 * power of 1.0 costs 6 bytes each), all 139 tracks wait with a sleep target, 216 devices and 100 groups differ from the scenario, 8 vehicles with 40 riders. The script and the
 * devices must stay whole and units must still be kept; only the units give way. The absolute worst (every sparse spawn array full) is over the cap: the file is refused, never cut. */
static void test_a50_worst_case(void) {
    static uint8_t buffer[SAVE_MAX_BYTES * 2];
    save_t *a = sample(), *b = calloc(1, sizeof(*b));
    campaign_snapshot_t *c = &a->script;
    unsigned i;
    memset(c, 0, sizeof(*c));
    a->track_count = 139; a->spawn_count = 689; a->vehicle_count = 0;
    for (i = 0; i < 139; ++i) { c->pc[i] = 70000 + i * 13; c->wait[i] = 0.25f * (float)(i + 1); c->delay_target[i] = 1.5f + (float)i; }
    for (i = 139; i < CAMPAIGN_MAX_TRACKS; ++i) c->delay_target[i] = -1.0f;
    for (i = 0; i < CAMPAIGN_MAX_CONVERSATIONS; ++i) c->conv_status[i] = (uint8_t)(1 + i % 6);
    for (i = 0; i < CAMPAIGN_MAX_GLOBALS; ++i) c->globals[i] = (float)(i + 1);
    for (i = 0; i < 689; ++i) { c->spawn_original_count[i] = 1; c->spawn_body_vitality[i] = i < 300 ? 1.0f : 0.0f; }
    for (i = 0; i < 40; ++i) { c->spawn_flags[i * 7] = 1; c->spawn_health[i * 7] = 40.0f; }
    for (i = 0; i < CAMPAIGN_MAX_SPAWNS / 32; ++i) { c->spawn_active[i] = 0xffffffffu; c->spawn_dead[i] = 0x55555555u; }
    for (i = 0; i < 216; ++i) { c->door_power[i] = 1.0f; c->door_position[i] = i % 3 ? 0.0f : 1.0f; }
    for (i = 0; i < 32; ++i) c->sound_tags[i] = CAMPAIGN_NONE;
    a->actor_count = SAVE_MAX_ACTORS;
    for (i = 0; i < a->actor_count; ++i) a->actors[i] = (save_actor_t){ i, { 1, 2, 3 }, 1, 50, 25, 0, 1 };
    a->device_count = 216; a->group_count = 100; a->collected_count = 60;
    for (i = 0; i < a->device_count; ++i) a->devices[i] = (save_device_t){ (uint16_t)i, 1.0f, 1.0f, 0 };
    for (i = 0; i < a->group_count; ++i) a->groups[i] = (save_group_t){ (uint16_t)i, 1.0f, 1 };
    a->vehicle_count = 8;
    for (i = 0; i < 8; ++i) {
        a->vehicles[i] = (save_vehicle_t){ .slot = (uint8_t)i, .placement = (uint16_t)i, .type = (uint16_t)(i % 4), .enterable = 1, .parent_seat = 0xff, .path_state = 1, .path_mode = 1, .path_index = (uint16_t)(i + 1),
                                           .path_tick = 100, .serial = i + 1, .flags = 2, .com = { 1, 2, 3 }, .forward = { 0, 1, 0 }, .up = { 0, 0, 1 }, .vel = { 0.1f, 0.2f, 0.3f }, .path_kpos = { 1, 2, 3 }, .path_off = { 4, 5, 6 } };
        a->vehicles[i].rider_count = 5;
        for (unsigned r = 0; r < 5; ++r) a->vehicles[i].riders[r] = (save_rider_t){ (uint8_t)r, 2, (uint16_t)(1 + i * 16 + r) };
    }
    size_t size = save_pack(a, buffer, sizeof(buffer));
    CHECK(size > 0 && size <= SAVE_MAX_BYTES);
    CHECK(save_unpack(b, buffer, size) == SAVE_OK && b->vehicle_count == 8 && b->device_count == 216 && b->group_count == 100 && b->actor_count >= 40);
    CHECK(!memcmp(b->script.spawn_original_count, c->spawn_original_count, sizeof(c->spawn_original_count)) && !memcmp(b->script.door_power, c->door_power, sizeof(c->door_power)));
    CHECK(!memcmp(b->script.pc, c->pc, sizeof(c->pc)) && !memcmp(b->script.spawn_body_vitality, c->spawn_body_vitality, sizeof(c->spawn_body_vitality)));
    printf("a50 late game: %zu of %d bytes, %u of %u units kept, 8 vehicles, 216 devices\n", size, SAVE_MAX_BYTES, b->actor_count, a->actor_count);
    /* every sparse spawn array full on all 689 spawns (nothing in play does this): refused, never cut */
    for (i = 0; i < 689; ++i) { c->spawn_body_vitality[i] = 0.5f; c->spawn_flags[i] = 3; c->spawn_health[i] = 40.0f; }
    size = save_pack(a, buffer, sizeof(buffer));
    printf("a50 absolute worst: %zu bytes (0 means refused)\n", size);
    CHECK(size == 0 || size <= SAVE_MAX_BYTES);
    free(a); free(b);
}

/* SAVE_VERSION 5: the packed per spawn arrays round-trip every combination, including the ones that differ from the default (a placed living unit is 1.0, anything else 0.0). */
static void test_spawn_packing(void) {
    static uint8_t buffer[SAVE_MAX_BYTES + 64];
    save_t *a = sample(), *b = calloc(1, sizeof(*b));
    campaign_snapshot_t *c = &a->script;
    unsigned i;
    memset(c->spawn_active, 0, sizeof(c->spawn_active)); memset(c->spawn_dead, 0, sizeof(c->spawn_dead));
    memset(c->spawn_body_vitality, 0, sizeof(c->spawn_body_vitality)); memset(c->spawn_original_count, 0, sizeof(c->spawn_original_count)); memset(c->spawn_flags, 0, sizeof(c->spawn_flags));
    a->spawn_count = CAMPAIGN_MAX_SPAWNS;
    a->map = 7;   /* a disc 2 map (c40): its file holds every row (savegame.c save_spawn_rows; a disc 1 map holds 768) */
    c->spawn_active[0] = 0x0000003fu; c->spawn_dead[0] = 0x00000008u;   /* 0..5 placed, 3 dead */
    c->spawn_body_vitality[0] = 1.0f; c->spawn_original_count[0] = 1;                     /* the common case: nothing but the default */
    c->spawn_body_vitality[1] = 0.25f; c->spawn_original_count[1] = 2;                    /* a hurt unit placed twice: a byte count and a float */
    c->spawn_body_vitality[2] = 0.0f; c->spawn_original_count[2] = 300;                   /* alive in the bits with vitality 0, a short count */
    c->spawn_body_vitality[3] = 0.0f; c->spawn_original_count[3] = 1; c->spawn_flags[3] = 5;   /* dead: the default 0.0 */
    c->spawn_body_vitality[4] = 1.0f;                                                     /* placed with a zero count (an automatic unit) */
    c->spawn_body_vitality[7] = 1.0f; c->spawn_flags[7] = 4;                              /* not placed but 1.0 and flags */
    c->spawn_original_count[CAMPAIGN_MAX_SPAWNS - 1] = 65535; c->spawn_flags[CAMPAIGN_MAX_SPAWNS - 1] = 255;
    for (i = 0; i < CAMPAIGN_MAX_SPAWNS; ++i) { c->spawn_health[i] = 0.0f; }
    c->spawn_health[3] = 12.0f;
    size_t size = save_pack(a, buffer, sizeof(buffer));
    CHECK(size > 0 && save_unpack(b, buffer, size) == SAVE_OK);
    CHECK(!memcmp(b->script.spawn_body_vitality, c->spawn_body_vitality, sizeof(c->spawn_body_vitality)));
    CHECK(!memcmp(b->script.spawn_original_count, c->spawn_original_count, sizeof(c->spawn_original_count)));
    CHECK(!memcmp(b->script.spawn_flags, c->spawn_flags, sizeof(c->spawn_flags)) && b->script.spawn_health[3] == 12.0f);
    free(a); free(b);
}

/* ai_allegiance (docs/archive/campaign/CAMPAIGN_RUNTIME.md "Lane B, wave 2"): the allied pairs ride in the header word (SAVE_VERSION 6: ten pairs of the five fighting factions, the sixth faction unused6 added four). The word is
 * outside the body checksum like the rest of the header: only the range is checked. */
/* SAVE_VERSION 6: ai_set_blind / ai_set_deaf ride as two bit arrays of the encounters at the end of the body (16 bytes); a version 5 file is refused. */
static void test_senses(void) {
    static uint8_t buffer[SAVE_MAX_BYTES + 64], copy[SAVE_MAX_BYTES + 64];
    save_t *a = sample(), *b = calloc(1, sizeof(*b));
    size_t size = save_pack(a, buffer, sizeof(buffer)), plain = size;
    CHECK(plain > 0 && save_unpack(b, buffer, plain) == SAVE_OK && !b->blind[0] && !b->blind[1] && !b->deaf[0] && !b->deaf[1]);
    a->blind[0] = 0x80000001u; a->blind[1] = 0x00000003u; a->deaf[0] = 0x00000010u; a->deaf[1] = 0x80000000u;
    size = save_pack(a, buffer, sizeof(buffer));
    CHECK(size == plain && save_unpack(b, buffer, size) == SAVE_OK);   /* a bit array of fixed size: the same length whatever is set */
    CHECK(!memcmp(b->blind, a->blind, sizeof(a->blind)) && !memcmp(b->deaf, a->deaf, sizeof(a->deaf)));
    memcpy(copy, buffer, size);
    copy[4] = 5;   /* the version before this one */
    CHECK(save_unpack(b, copy, size) == SAVE_BAD_FORMAT);
    CHECK(SAVE_VERSION == 10 && SAVE_MIN_VERSION == 6 && CAMPAIGN_DISC1_ENCOUNTERS / 32 == 2 && CAMPAIGN_MAX_ENCOUNTERS / 32 == 3);   /* sample() is a disc 1 map: 64 encounters of bits (tests/test_encounter_cap.py: disc 2 has 96) */
    free(a); free(b);
}

/* A file as an older version wrote it: the last `cut` bytes of the body cut (version 6 / 7: the incident counters, the begin_random count and the resume byte, 12; version 8: the
 * count and the resume byte, 2; version 9: the resume byte, 1),
 * the header's size and checksum made again, the version set. */
static size_t legacy(uint8_t *out, const uint8_t *in, size_t size, unsigned version, size_t cut) {
    const size_t n = size - cut, body = n - 28;
    uint32_t crc;
    memcpy(out, in, n);
    out[4] = (uint8_t)version;
    out[20] = (uint8_t)body; out[21] = (uint8_t)(body >> 8); out[22] = (uint8_t)(body >> 16); out[23] = (uint8_t)(body >> 24);
    crc = save_crc32(out + 28, body);
    out[24] = (uint8_t)crc; out[25] = (uint8_t)(crc >> 8); out[26] = (uint8_t)(crc >> 16); out[27] = (uint8_t)(crc >> 24);
    return n;
}

static void test_allegiance(void) {
    static uint8_t buffer[SAVE_MAX_BYTES + 64], copy[SAVE_MAX_BYTES + 64];
    save_t *a = sample(), *b = calloc(1, sizeof(*b));
    size_t size;
    memset(a->script.random_mask, 0, sizeof(a->script.random_mask));   /* no begin_random part way through: the body ends with its one count byte */
    for (unsigned bits = 0; bits < (1u << SAVE_ALLEGIANCE_PAIRS); ++bits) {   /* every combination of the fifteen pairs (ten of the fighting factions, then the player with each) */
        a->allegiance = (uint16_t)bits;
        size = save_pack(a, buffer, sizeof(buffer));
        CHECK(size > 0 && save_unpack(b, buffer, size) == SAVE_OK && b->allegiance == bits);
        CHECK(buffer[18] == (bits & 255u) && buffer[19] == (bits >> 8));   /* the header's reserved word: offset 18, little endian */
    }
    a->allegiance = 1u << SAVE_ALLEGIANCE_PAIRS;   /* a sixteenth pair does not exist: refused, never written */
    CHECK(save_pack(a, buffer, sizeof(buffer)) == 0);
    a->allegiance = 0;
    size = save_pack(a, buffer, sizeof(buffer));
    memcpy(copy, buffer, size);
    copy[19] = (uint8_t)((1u << SAVE_ALLEGIANCE_PAIRS) >> 8);   /* a damaged word is out of range */
    CHECK(save_unpack(b, copy, size) == SAVE_CORRUPT && save_peek(NULL, copy, size) == SAVE_CORRUPT);
    memcpy(copy, buffer, size);
    copy[19] = 0x80;
    CHECK(save_unpack(b, copy, size) == SAVE_CORRUPT);
    memcpy(copy, buffer, size);                     /* no allegiance: a zero word */
    CHECK(copy[4] == SAVE_VERSION && copy[18] == 0 && copy[19] == 0 && save_unpack(b, copy, size) == SAVE_OK && b->allegiance == 0);
    /* a version 6 file (before the player had a team of its own): its ten bits are the marines' pairs; the player is a friend of the marines and shares every pair of them.
     * Version 6 and 7 files have no incident counters (ten bytes at the end of the body, SAVE_VERSION 8). */
    a->allegiance = 0;
    size = save_pack(a, buffer, sizeof(buffer));
    size_t old = legacy(copy, buffer, size, 6, 12);
    CHECK(save_unpack(b, copy, old) == SAVE_OK && b->allegiance == (1u << 10) && b->allegiance_rec[0] == 0 && b->allegiance_rec[1] == 0);   /* the old start state: the player and the marines friends only */
    copy[18] = 0x05;                                                                          /* human+covenant, human+sentinel */
    CHECK(save_unpack(b, copy, old) == SAVE_OK && b->allegiance == (0x05u | 1u << 10 | (0x05u << 11)));
    copy[18] = 0xff; copy[19] = 0x03;                                                         /* a version 6 word has ten bits only */
    CHECK(save_unpack(b, copy, old) == SAVE_OK && b->allegiance == (0x3ffu | 1u << 10 | (0x0fu << 11)));
    copy[19] = 0x04;
    CHECK(save_unpack(b, copy, old) == SAVE_CORRUPT);
    old = legacy(copy, buffer, size, 7, 12);
    CHECK(save_unpack(b, copy, old) == SAVE_OK && b->allegiance == 0 && b->allegiance_rec[0] == 0);   /* a version 7 word is the fifteen pairs as they are */
    memcpy(copy, buffer, size);
    old = legacy(copy, buffer, size, 8, 2);
    CHECK(save_unpack(b, copy, old) == SAVE_OK && !b->script.random_mask[3]);                /* a version 8 file has no begin_random masks: every site starts clear */
    memcpy(copy, buffer, size);
    old = legacy(copy, buffer, size, 9, 1);
    CHECK(save_unpack(b, copy, old) == SAVE_OK && !b->resume.valid);                          /* #391 R2: a version 9 file has no resume rows: its own package only */
    memcpy(copy, buffer, size);
    copy[4] = 11;
    CHECK(save_unpack(b, copy, size) == SAVE_BAD_FORMAT);                                     /* a file from the future */
    /* SAVE_VERSION 8: the player's incident counters ride at the end of the body */
    a->allegiance = 0;
    a->allegiance_rec[0] = 3; a->allegiance_incidents[0] = 6; a->allegiance_decay[0] = 1234;
    a->allegiance_rec[1] = 1; a->allegiance_incidents[1] = 2; a->allegiance_decay[1] = 77;
    size = save_pack(a, buffer, sizeof(buffer));
    CHECK(size > 0 && save_unpack(b, buffer, size) == SAVE_OK && b->allegiance_rec[0] == 3 && b->allegiance_incidents[0] == 6 && b->allegiance_decay[0] == 1234 &&
          b->allegiance_rec[1] == 1 && b->allegiance_incidents[1] == 2 && b->allegiance_decay[1] == 77);
    for (unsigned k = 0; k < 10; k++) {
        if (k == 4 || k == 8) continue;   /* a damaged counter byte is refused: the checksum already covers it, so patch it and fix the checksum */
        memcpy(copy, buffer, size);
        const size_t at = size - 12 + k;
        copy[at] = (k < 2) ? 4 : (k & 1) ? 0xff : 0x7f;   /* flags past 3; a negative or absurd count */
        const size_t body = size - 28;
        uint32_t crc = save_crc32(copy + 28, body);
        copy[24] = (uint8_t)crc; copy[25] = (uint8_t)(crc >> 8); copy[26] = (uint8_t)(crc >> 16); copy[27] = (uint8_t)(crc >> 24);
        CHECK(save_unpack(b, copy, size) == SAVE_CORRUPT);
    }
    /* SAVE_VERSION 9 (#359): the begin_random sites part way through, a count then site, mask each; a count or site past CAMPAIGN_RANDOM_SITES is refused */
    a->script.random_mask[0] = 0x0005u; a->script.random_mask[CAMPAIGN_RANDOM_SITES - 1] = 0x8000u;
    const size_t two = save_pack(a, buffer, sizeof(buffer));
    CHECK(two == size + 6 && save_unpack(b, buffer, two) == SAVE_OK && !memcmp(b->script.random_mask, a->script.random_mask, sizeof(a->script.random_mask)));
    for (unsigned k = 0; k < 2; k++) {
        memcpy(copy, buffer, two);
        copy[two - 8 + k] = k ? CAMPAIGN_RANDOM_SITES : CAMPAIGN_RANDOM_SITES + 1;   /* k 0: the count, k 1: the first site */
        const uint32_t crc = save_crc32(copy + 28, two - 28);
        copy[24] = (uint8_t)crc; copy[25] = (uint8_t)(crc >> 8); copy[26] = (uint8_t)(crc >> 16); copy[27] = (uint8_t)(crc >> 24);
        CHECK(save_unpack(b, copy, two) == SAVE_CORRUPT);
    }
    free(a); free(b);
}

/* SAVE_VERSION 10 (#391 R2): the resume rows, a valid byte, the table key, the live and at-END track bits, then offset + code hash of each live track */
static void test_resume_rows(void) {
    static uint8_t buffer[SAVE_MAX_BYTES + 64], copy[SAVE_MAX_BYTES + 64];
    save_t *a = sample(), *b = calloc(1, sizeof(*b));
    const size_t plain = save_pack(a, buffer, sizeof(buffer));
    CHECK(plain > 0 && buffer[plain - 1] == 0 && save_unpack(b, buffer, plain) == SAVE_OK && !b->resume.valid);   /* none: one zero byte */
    campaign_resume_t *r = &a->resume;
    r->valid = 1; r->table_key = 0x12345678u;
    r->live[0] = 1u << 2 | 1u << 5; r->at_end[0] = 1u << 3; r->rel[2] = 7; r->hash[2] = 0xdeadbeefu; r->rel[5] = 300; r->hash[5] = 0x01020304u;
    const size_t size = save_pack(a, buffer, sizeof(buffer));
    CHECK(size == plain + 4 + 2 * CAMPAIGN_MAX_TRACKS / 8 + 2 * 6);
    CHECK(save_unpack(b, buffer, size) == SAVE_OK && b->resume.valid && b->resume.table_key == 0x12345678u && b->resume.live[0] == r->live[0] && b->resume.at_end[0] == r->at_end[0]);
    CHECK(b->resume.rel[2] == 7 && b->resume.hash[2] == 0xdeadbeefu && b->resume.rel[5] == 300 && b->resume.hash[5] == 0x01020304u && !b->resume.rel[3]);
    memcpy(copy, buffer, size);
    const size_t bits = size - 2 * 6 - 2 * CAMPAIGN_MAX_TRACKS / 8;   /* the live words */
    copy[bits + (CAMPAIGN_MAX_TRACKS / 8) - 1] = 0x80;   /* a live bit past the file's tracks (sample has fewer than 192) */
    const uint32_t crc = save_crc32(copy + 28, size - 28);
    copy[24] = (uint8_t)crc; copy[25] = (uint8_t)(crc >> 8); copy[26] = (uint8_t)(crc >> 16); copy[27] = (uint8_t)(crc >> 24);
    CHECK(a->track_count < CAMPAIGN_MAX_TRACKS && save_unpack(b, copy, size) == SAVE_CORRUPT);
    free(a); free(b);
}

int main(void) {
    test_allegiance();
    test_resume_rows();
    test_senses();
    test_spawn_packing();
    test_a50_worst_case();
    test_round_trip();
    test_damage();
    test_size_cap();
    test_a30_worst_case();
    printf("savegame checks: %s\n", failed ? "FAILED" : "passed");
    return failed ? 1 : 0;
}

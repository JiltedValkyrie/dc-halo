/* The campaign save (ROADMAP M6, docs/archive/feature/SAVEGAME.md): the last checkpoint written to a VMU file when the player quits to the title or wins a map
 * (OpenCE game_state_save_to_persistent_storage, game_state.c:390), read back by the title's CONTINUE (game_state_try_and_load_from_persistent_storage,
 * game_state.c:1004). The format is versioned and written field by field, never a struct dump; zero valued array entries are not stored. The
 * (de)serialiser is pure and host-tested (tests/savegame_test.c); the VMU file calls follow under _arch_dreamcast. */
#ifndef HALO_SAVEGAME_H
#define HALO_SAVEGAME_H

#include <stddef.h>
#include <stdint.h>
#include "campaign.h"
#include "weapon.h"

#define SAVE_VERSION 10                          /* 2: dormant-track bits after the conversation statuses (CAMPAIGN_VERSION 5, 160 tracks, 64 conversations); 3: 768 spawn rows (the spawn bit arrays are 24 words); 4: the vehicle table (F11, work item H); 5 (also the player's seat and the boarding walks): the per spawn arrays packed as a bitmap and one control byte each (a50 fits); 6 (CAMPAIGN_VERSION 6): 192 tracks, ten allegiance pairs (a sixth faction, unused6) and the blind / deaf encounter bit arrays after the boarding table; 7: the player's own team (allegiance word of fifteen pairs, a version 6 file is expanded on read, SAVE_MIN_VERSION); 8: the incident counters of the player's allegiances (ten bytes at the end of the body, a version 6 or 7 file has none); 9: the begin_random run masks after them (a count byte, then site byte + 16-bit mask for each site part way through, #359); 10: the script's resume rows after them (#391 R2: a byte valid, then the table key, the live and at-END track bits, and pc offset + code hash of each live track) */
#define SAVE_WEAPON_KINDS 8                      /* the weapon slots in a save: the eight campaign kinds, the same in both ELFs (the multiplayer ELF's Halo 2 kinds are never saved) */
_Static_assert(SAVE_WEAPON_KINDS == WPN_CE_TYPES, "a save holds the campaign weapon kinds");
#define SAVE_ALLEGIANCE_PAIRS 15                 /* save_t.allegiance: one bit for each unordered pair of the five fighting factions (human, covenant, flood, sentinel, unused6) then the player with each of them (SAVE_VERSION 7; a version 6 file has the first ten) */
#define SAVE_MIN_VERSION 6                       /* the oldest file save_unpack reads: version 6 has no player team, its allegiance word is expanded on read */
#define SAVE_BLOCK 512
#define SAVE_MAX_BLOCKS 30                       /* the plan: 30 VMU blocks or fewer, the file header and icon included */
#define SAVE_FILE_OVERHEAD 1152                  /* vmu_pkg header (128) + one 32x32 4 bit icon (512 + palette 32), rounded up with the eyecatcher-free package */
#define SAVE_MAX_BYTES (SAVE_MAX_BLOCKS * SAVE_BLOCK - SAVE_FILE_OVERHEAD)
#define SAVE_MAX_ACTORS 200                      /* units with a record (alive or not yet met), nearest the player first */
#define SAVE_MAX_DEVICES 640                     /* == CAMPAIGN_MAX_OBJECTS == devices.h DEVICE_NAMES (level.c asserts it) */
#define SAVE_MAX_GROUPS 1312                     /* == devices.h DEVICE_GROUPS */
#define SAVE_MAX_COLLECTED 256                   /* placed pickups the player has taken (the others are put out again by the level) */
#define SAVE_MAX_VEHICLES 36                     /* == vehicle.h VEHICLE_MAX (save_world.c asserts it); G0 raised both from 10. The rows are written per created vehicle (u8 count, u8 slot): the format and SAVE_VERSION do not change */
#define SAVE_MAX_RIDERS 16                       /* == vehicle.h VEHICLE_MAX_SEATS */
#define SAVE_MAX_BOARD 16                        /* == vehicle.h VEHICLE_BOARD_MAX (save_world.c asserts it) */
#define SAVE_FILE_NAME "HALOSAV"
#define SAVE_VEH_DAMAGED (1u << 6)                  /* == vehicle.h VEH_F_DAMAGED (save_world.c asserts it): the row carries `body` */
#define SAVE_VEH_FLY_LIST (1u << 7)                 /* == vehicle.h VEH_F_FLY_LIST: the row carries fly_list, fly_atom, fly_radius */

typedef struct { uint32_t id; float pos[3], yaw, health, shield; uint8_t dead, waypoint; } save_actor_t;
typedef struct { uint16_t name; float position, power; uint8_t mflags; } save_device_t;   /* a device whose state differs from the scenario's */
typedef struct { uint16_t index; float value; uint8_t flags; } save_group_t;
typedef struct { uint8_t owned, overheated; uint16_t mag, reserve; float heat, age; } save_slot_t;
/* One created vehicle of the table (vehicles spec F11, docs/archive/feature/SAVEGAME.md "Vehicles"): where it is and what it is doing, by field. The player rides as kind 1 (ref 1; he sits again after Continue,
 * as game_state_revert puts him back), a unit rides by its spawn id (kind 2) and a cargo vehicle by the table slot + 1 of its carrier's seat (kind 3). For kind 1 the driver_seat / gunner_seat
 * fields say that his seat is the driver / gunner seat. The velocity is kept for a falling wreck; a driven truck restarts at rest. */
typedef struct { uint8_t seat, kind; uint16_t ref; } save_rider_t;
typedef struct { uint16_t spawn; uint8_t vehicle, seat; } save_board_t;   /* a marine on his way to a seat (ai_go_to_vehicle): spawn id + 1, the table slot and the seat index */
typedef struct {
    uint8_t slot, enterable, parent, parent_seat;   /* parent_seat: the carrier's seat index (0xff none), parent: the carrier's slot + 1 */
    uint8_t door_state, driver_seat, gunner_seat, pilot, pilot_seat, path_state, path_mode, rider_count;
    uint16_t placement, type, door_tick, path_index, path_tick, path_key;
    uint32_t flags, serial;
    float com[3], forward[3], up[3], vel[3], path_kpos[3], path_off[3];   /* the path fields only travel while a path plays */
    /* CE fidelity F: written only when its flag bit is set (vehicle.h VEH_F_DAMAGED / VEH_F_FLY_LIST), so a SAVE_VERSION 6 file without them reads the same */
    float body, fly_radius;                     /* VEH_F_DAMAGED: the body vitality; VEH_F_FLY_LIST: the live command list's radius */
    int16_t fly_list;                           /* VEH_F_FLY_LIST: the scenario command list a fighter's pilot flies, and its next atom */
    uint8_t fly_atom, pad_f;
    save_rider_t riders[SAVE_MAX_RIDERS];
} save_vehicle_t;

typedef struct {
    /* the header */
    uint8_t map, difficulty, won;                /* map.h index; won: the map was won (Continue then has no checkpoint to resume) */
    uint8_t chunk;                               /* F-BSP-CHUNKS: header flags bit 1, the player was in a30_a's cave half (0 the outside or a whole BSP) */
    uint16_t bsp;
    uint32_t package_id;                         /* campaign_t.package_id of the build that wrote it: a save never loads into another package */
    uint16_t allegiance;                         /* the pairs a mission script allied (ai_allegiance, level.c allegiance_pack): bit n set = pair n is not at war (the pair order is
                                                  * human+covenant, human+flood, human+sentinel, human+unused6, covenant+flood, covenant+sentinel, covenant+unused6, flood+sentinel, flood+unused6,
                                                  * sentinel+unused6, then player+human, player+covenant, player+flood, player+sentinel, player+unused6; the map's start state is bit 10 only);
                                                  * below 1 << SAVE_ALLEGIANCE_PAIRS */
    /* SAVE_VERSION 8: the player's allegiance records with the humans [0] and the sentinels [1] (gameplay.h gameplay_allegiance_t): bit 0 the record exists, bit 1 it is broken;
     * the incidents counted and the ticks to the next one forgotten. Ten bytes at the end of the body; a version 6 / 7 file has none (every record absent). */
    uint8_t allegiance_rec[2];
    int16_t allegiance_incidents[2], allegiance_decay[2];
    /* the script: the checkpoint's campaign state (sounds in flight are not kept) */
    campaign_snapshot_t script;
    campaign_resume_t resume;                    /* SAVE_VERSION 10 (#391 R2): how another build of the map resumes the script (campaign_resume_remap); valid 0 in an older file */
    uint16_t track_count, spawn_count;
    /* the level */
    float eye[3], yaw, pitch, head;
    uint8_t armed, hud_hide, hud_blink, input_off, cinematic_on;
    int8_t look_invert;                          /* -1 the profile's setting, else the script's override */
    float max_body, max_shield;
    uint32_t music, music_alt;                   /* the looping sound tag (CAMPAIGN_NONE: none) and whether it plays its alternate */
    uint8_t music_volume;
    /* the player */
    float health, shield;
    uint8_t grenades, plasma_grenades, grenade_type, shield_off;
    uint8_t weapon_kind;
    save_slot_t slots[SAVE_WEAPON_KINDS];
    /* the world: units (their persistent records), devices, device groups */
    uint16_t actor_count, device_count, group_count, collected_count, vehicle_count, board_count;
    save_actor_t actors[SAVE_MAX_ACTORS];
    save_device_t devices[SAVE_MAX_DEVICES];
    save_group_t groups[SAVE_MAX_GROUPS];
    uint32_t collected[SAVE_MAX_COLLECTED];     /* gameplay pickup ids with nothing left */
    save_vehicle_t vehicles[SAVE_MAX_VEHICLES]; /* the created vehicles of the checkpoint's BSP (save_world.c fills and applies them) */
    save_board_t board[SAVE_MAX_BOARD];         /* the marines walking to a seat of those vehicles */
    uint32_t blind[CAMPAIGN_MAX_ENCOUNTERS / 32], deaf[CAMPAIGN_MAX_ENCOUNTERS / 32];   /* ai_set_blind / ai_set_deaf: encounter n = bit n (ai.h ai_senses_get); the last 16 bytes of the body */
} save_t;

typedef struct { uint8_t map, difficulty, won, chunk; uint16_t bsp; uint32_t package_id; } save_info_t;

enum { SAVE_OK = 0, SAVE_BAD_FORMAT = -1, SAVE_BAD_CRC = -2, SAVE_CORRUPT = -3, SAVE_TOO_BIG = -4 };

/* Writes the save into out (capacity bytes); returns the size, or 0 when it does not fit SAVE_MAX_BYTES / capacity. The nearest
 * save->actor_count units come first: the caller sorts them, pack drops the tail until the whole file fits. */
size_t save_pack(save_t *save, uint8_t *out, size_t capacity);
/* SAVE_OK and *save filled, SAVE_BAD_FORMAT (magic, version, size), SAVE_BAD_CRC or SAVE_CORRUPT (a count or value out of range). */
int save_unpack(save_t *save, const uint8_t *data, size_t size);
/* The header alone, after the checksum of the whole file. Same results as save_unpack. */
int save_peek(save_info_t *info, const uint8_t *data, size_t size);
uint32_t save_crc32(const uint8_t *data, size_t size);

#ifdef _arch_dreamcast
/* The VMU file. Write: SAVE_VMU_OK, SAVE_VMU_NONE (no memory card), SAVE_VMU_FULL (not enough free blocks), SAVE_VMU_ERROR.
 * Read: the bytes in a malloc'd block (free it), or NULL. */
enum { SAVE_VMU_OK = 0, SAVE_VMU_NONE = -1, SAVE_VMU_FULL = -2, SAVE_VMU_ERROR = -3 };
int save_vmu_write(const uint8_t *data, size_t size);
uint8_t *save_vmu_read(size_t *size);
#endif

#endif

/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Native content admission, pinned to OpenCE 899219cc; MP_OPENCE=1 only.
 * This validates settings and LOCAL provenance, never peer attestation or
 * actual precache/load completion. The caller retains ownership of the immutable
 * sidecar and gives each connection a new, nonzero generation (no reuse).
 */
#ifndef DCE_OPENCE_CONTENT_H
#define DCE_OPENCE_CONTENT_H
#include "opence_session.h"

#define OPENCE_CONTENT_HEADER 128u
#define OPENCE_CONTENT_MAX_TAGS 65535u
#define OPENCE_CONTENT_MAX_DAMAGES 48u
#define OPENCE_CONTENT_MAX_PROJECTILES 32u
#define OPENCE_CONTENT_NONE UINT32_MAX

/* ON_FOOT: vehicles NONE, AR/pistol, no map weapons. ON_FOOT_WEAPONS: vehicles NONE, map weapons ON. */
enum opence_profile { OPENCE_PROFILE_SLAYER = 1, OPENCE_PROFILE_ON_FOOT = 2, OPENCE_PROFILE_ON_FOOT_WEAPONS = 3 };
#define OPENCE_STOCK_MAPS 13u
/* One stock map (src/net/opence_stock_maps.inc). A custom or unknown map has no row: refused, never guessed. */
typedef struct {
    const char *folder, *scenario;
    uint8_t source_sha256[32];
    uint8_t mp_index, vehicles, map_weapon_gap, static_targets;
} opence_stock_map_t;
const opence_stock_map_t *opence_content_stock_map(unsigned index);
/* NULL: this session's map is not a stock map we bake (custom map pack, other version's map). */
const opence_stock_map_t *opence_content_session_map(const opence_session_t *s);
/* @pc trial, test images only (mk/mp.mk sets DCE_XP_PC_MAPS from the PARITYTEST name; a release build compiles none of it): a Halo PC
 * retail host's stock map, "maps_pc\<folder>.pc" (Chupathingy map family 3). session_pc: 3 for such a session, else 0. pc_biped: that
 * map's PC cyborg_mp tag id (the only PC tag a Dreamcast definition binds), 0 for none. */
#ifndef DCE_XP_PC_MAPS
#define DCE_XP_PC_MAPS 0
#endif
#if DCE_XP_PC_MAPS
int opence_content_session_pc(const opence_session_t *s);
int32_t opence_content_pc_biped(const opence_stock_map_t *map);
#endif
const opence_stock_map_t *opence_content_folder_map(const char *folder);
const opence_stock_map_t *opence_content_source_map(const uint8_t source_sha256[32]);
enum opence_capability {
    OPENCE_CAP_UNITS = 1u, OPENCE_CAP_MOVEMENT = 2u,
    OPENCE_CAP_INVENTORY = 4u, OPENCE_CAP_DAMAGE = 8u,
    OPENCE_CAP_DEATH_RESPAWN_SCORE = 16u, OPENCE_CAP_WEAPON_TIMING = 32u,
    OPENCE_CAP_GRENADES = 64u, OPENCE_CAP_MELEE = 128u,
    OPENCE_CAP_EQUIPMENT_POWERUPS = 256u, OPENCE_CAP_DROPPED_WEAPONS = 512u,
    OPENCE_CAP_MAP_WEAPONS = 1024u, OPENCE_CAP_VEHICLES = 2048u,
    OPENCE_CAP_ALL = 4095u
};
/* No native gameplay capability is implemented merely by linking this module. */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
/* The POC links actual movement, inventory, weapons and report owners.
 * This is implementation selection, NOT a claim of hardware/live acceptance. */
#if defined(DCE_XP_VEHICLES) && DCE_XP_VEHICLES
/* XP_VEHICLES (default off): native vehicles are bound (src/net/opence_vehicles.h), so a map with placed vehicles is admitted. */
#define OPENCE_CONTENT_GAME_CAPABILITIES OPENCE_CAP_ALL
#else
#define OPENCE_CONTENT_GAME_CAPABILITIES (OPENCE_CAP_ALL & ~OPENCE_CAP_VEHICLES)
#endif
#else
#define OPENCE_CONTENT_GAME_CAPABILITIES 0u
#endif
enum opence_content_result {
    OPENCE_CONTENT_OK = 0, OPENCE_CONTENT_BAD_STATE = -1,
    OPENCE_CONTENT_BAD_MAP = -2, OPENCE_CONTENT_BAD_RULES = -3,
    OPENCE_CONTENT_BAD_ROSTER = -4, OPENCE_CONTENT_MISSING_CAPABILITY = -5,
    OPENCE_CONTENT_BAD_SIDECAR = -6
};
/* 16 B output. required/missing remain available when capabilities block. */
typedef struct {
    uint32_t required, missing, profile, revision;
} opence_profile_t;
/* Read exactly size bytes at offset, return 1 on success. Loading worker only:
 * no filesystem work belongs in the frame loop. No allocation is performed. */
typedef int (*opence_content_read_fn)(void *ctx, uint32_t offset,
                                     void *out, size_t size);
/* 20 B view, no resident tag table. Preserve callback bytes until view discarded.
 * source digest is retained in the ticket, not duplicated here. */
typedef struct {
    uint32_t tags, damages, projectiles, crc, bytes;
} opence_content_t;
/* Exactly 108 B (16 roster rows, the static assert below). Copy by value; never mutate. Current() checks revision, roster,
 * admission seed AND caller generation, preventing revision-1 reconnect reuse.
 * source_sha256 describes local source bytes, NOT a hash supplied by the host. */
typedef struct {
    uint8_t source_sha256[32];
    uint32_t generation, revision, admission_seed, sidecar_crc, settings_crc;
    uint8_t slots[OPENCE_XP_PLAYERS], machines[OPENCE_XP_PLAYERS], controllers[OPENCE_XP_PLAYERS];
    uint8_t count; /* the roster's players, 2..OPENCE_XP_PLAYERS: slots/machines/controllers[0..count) */
    uint8_t local_slot, machine, profile, legacy, delta, reserved[2]; /* legacy: a v41 or Delta host (no compact kinds); delta: that host's version, 43 or 44, else 0 (the 12 byte distributed header, its epoch) */
} opence_load_ticket_t;

unsigned opence_content_min_players(const opence_session_t *s);   /* L4: 1 on a dedicated host, else 2 */
int opence_content_variant_refused(const opence_settings_t *s);   /* 1: CTF's single flag game or an Oddball ball type other than the normal ball (refused) */
int opence_content_profile(const opence_session_t *s, unsigned profile,
                           uint32_t implemented, opence_profile_t *out);
/* expected_hashes = provisioned SHA256(source map), measured SHA256(tagindex.bin),
 * measured SHA256(weapons.bin). The FIRST digest comes from the independent
 * build/pipeline record whose exporter verified the actual private source map;
 * the original map need not be on the disc. Never obtain that first digest by
 * reading the sidecar being checked. Runtime computes the LAST TWO from actual
 * staged files. Stage this sidecar before generating DPM1, then verify the whole
 * staged manifest, including it, before admission. Preserve that immutable
 * verified bundle and its pipeline provenance through the ticket's lifetime.
 * These external worker/pipeline prerequisites are NOT performed here.
 * Open compares digests, validates all rows + payload CRC and exact size.
 * This is not cryptographic authentication of the remote map (v41 and v42 have none).
 * scratch is 128 caller-owned bytes; current expected_hashes need 96 transient
 * bytes. The exporter has already checked each damage record against source.
 */
int opence_content_open(opence_content_t *out, opence_content_read_fn read,
                        void *ctx, uint32_t file_size,
                        const uint8_t expected_hashes[96], uint8_t scratch[128]);
/* Full salted native IDs, NEVER truncated to the low tag-index bits. */
int opence_content_tag(const opence_content_t *v, opence_content_read_fn read,
                       void *ctx, uint32_t native_id, const char class_name[4],
                       uint32_t *dce_index);
int opence_content_damage(const opence_content_t *v, opence_content_read_fn read,
                          void *ctx, unsigned damage_record, uint32_t *native_id);
int opence_content_projectile(const opence_content_t *v, opence_content_read_fn read,
                              void *ctx, unsigned projectile_record,
                              uint32_t *native_id, uint32_t damage_ids[4]);
/* Make only from a validated profile and immutable, opened sidecar. The same
 * callback/context MUST still expose the exact bytes checked by open: ticket
 * rereads the source digest and cannot detect concurrent replacement. Still
 * does NOT call precache_complete/load_complete or claim game objects exist. */
int opence_content_ticket(opence_load_ticket_t *out, const opence_session_t *s,
                          uint32_t generation, const opence_profile_t *profile,
                          const opence_content_t *v, opence_content_read_fn read,
                          void *ctx);
/* Private world probe ONLY. Same exact content/settings/roster checks, but
 * missing gameplay capabilities do not prevent loading presentation assets.
 * Does not change profile.missing or certify gameplay/readiness. */
int opence_content_world_ticket(opence_load_ticket_t *, const opence_session_t *,
                                 uint32_t, const opence_profile_t *,
                                 const opence_content_t *, opence_content_read_fn, void *);
/* The teams of an admitted roster, in settings order (the ticket's slots order): Team Slayer (returns 1) each player's
 * host team, 0 red / 1 blue (players[i][30]); free for all (returns 0) each player's own slot, as OpenCE's free for all
 * gives every player a team of their own. The authority reads team scores with these; the level draws them. */
int opence_content_teams(const opence_session_t *s, uint8_t team[OPENCE_XP_PLAYERS]);
/* A host roster name (network_player.name: 12 UTF-16LE units, players[i][0..23]) as the HUD's text: printable ASCII kept,
 * anything else '?', stopped at the first 0; at most OPENCE_CONTENT_NAME characters, always terminated. An empty name
 * reads "Player". */
#define OPENCE_CONTENT_NAME 12u
void opence_content_name(const uint8_t wide[24], char out[OPENCE_CONTENT_NAME + 1u]);
/* A settings update that changed only teams (the host's lobby balance) while this console loads: the ticket takes the new
 * revision (returns 1). Anything else that changed (rules, map, roster, a player's machine) returns 0 and changes nothing. */
int opence_content_ticket_rebind(opence_load_ticket_t *t, const opence_session_t *s, uint32_t generation);
int opence_content_ticket_current(const opence_load_ticket_t *ticket,
                                  const opence_session_t *s, uint32_t generation);

#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
_Static_assert(sizeof(opence_load_ticket_t) == 156, "native load ticket budget (32 rows)");
#else
_Static_assert(sizeof(opence_load_ticket_t) == 108, "native load ticket budget (16 roster rows; 8 were 84 B)");
#endif
_Static_assert(sizeof(opence_profile_t) == 16, "native profile budget");
_Static_assert(sizeof(opence_content_t) == 20, "native content view budget");
#endif

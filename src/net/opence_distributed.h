/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Native OpenCE 899219cc distributed wire subset; NOT linked into the game.
 * No sockets, allocation, object table, clocks, readiness or gameplay authority.
 * Header/entry layouts cite the pinned upstream source in the implementation.
 */
#ifndef DCE_OPENCE_DISTRIBUTED_H
#define DCE_OPENCE_DISTRIBUTED_H

#include <stddef.h>
#include <stdint.h>
#include "dce_compact.h"

#define OPENCE_DIST_TCP_MAX 4095u
#define OPENCE_DIST_UDP_MAX 1200u
#define OPENCE_DIST_OBJECT_BYTES 132u
#define OPENCE_DIST_UNIT_MAX 63u
#define OPENCE_DIST_INPUT_BYTES 52u
#define OPENCE_DIST_HIT_BYTES 108u

enum opence_dist_result {
    OPENCE_DIST_INVALID = -1, OPENCE_DIST_ROUTE = -2,
    OPENCE_DIST_UNSUPPORTED = -3, OPENCE_DIST_END = 0, OPENCE_DIST_OK = 1
};
enum opence_dist_transport { OPENCE_DIST_TCP, OPENCE_DIST_UDP };
enum opence_dist_direction { OPENCE_DIST_FROM_HOST, OPENCE_DIST_FROM_CLIENT };
enum opence_dist_kind {
    OPENCE_DIST_PREDICTION = 1, OPENCE_DIST_UNITS = 2,
    OPENCE_DIST_STATISTICS = 3, OPENCE_DIST_INVENTORIES = 4,
    OPENCE_DIST_OBJECTS = 5, OPENCE_DIST_OBJECT_STATES = 6,
    OPENCE_DIST_RULES = 7, OPENCE_DIST_SYNCHRONIZED = 8,
    OPENCE_DIST_READY = 9, OPENCE_DIST_DAMAGE = 10, OPENCE_DIST_HITS = 11,
    OPENCE_DIST_VEHICLE_PREDICTION = 12, OPENCE_DIST_PICKUPS = 13,
    OPENCE_DIST_INPUTS = 14, OPENCE_DIST_ACTIONS = 15,
    OPENCE_DIST_BATCH = 16, OPENCE_DIST_NOTICE = 17, OPENCE_DIST_PINGS = 19,
    OPENCE_DIST_AIM_ASSIST = 90, OPENCE_DIST_SHIELD_EFFECTS = 91,
    OPENCE_DIST_CLIENT_BUILD = 92, OPENCE_DIST_FIRE_ORIGINS = 93, /* OpenCE network_distributed.h:151; 8 B entry, network_damage.c:361-369 */
    /* network version 42 (dce_compact.h): the host's compact forms. 96, 98, 99 and 100 are read here; 97 (kills) and 101
     * (relayed actions) are host presentation this client ignores. */
    OPENCE_DIST_COMPACT_OBJECTS = 96, OPENCE_DIST_COMPACT_KILLS = 97, OPENCE_DIST_COMPACT_STATE = 98,
    OPENCE_DIST_COMPACT_UNITS = 99, OPENCE_DIST_COMPACT_OBJECT_STATES = 100, OPENCE_DIST_COMPACT_ACTIONS = 101
};
enum opence_unit_flag {
    OPENCE_UNIT_ALIVE = 1, OPENCE_UNIT_PLACED = 2,
    OPENCE_UNIT_FRIENDLY_FIRE = 4, OPENCE_UNIT_VEHICLE_KILL = 8,
    OPENCE_UNIT_DEPLETED = 16, OPENCE_UNIT_CHARGING = 32,
    OPENCE_UNIT_OVERCHARGING = 64, OPENCE_UNIT_PREDICTED = 128
};
enum opence_unit_part {
    OPENCE_UNIT_RIDING = 1, OPENCE_UNIT_UP = 2, OPENCE_UNIT_DAMAGE = 4,
    OPENCE_UNIT_POWERUPS = 8, OPENCE_UNIT_CAMOUFLAGE = 16,
    OPENCE_UNIT_KILLER = 32
};

typedef struct {
    const uint8_t *entries;
    size_t size;
    int32_t tick;
    uint8_t kind, count;
} opence_dist_view_t;

typedef struct {
    const uint8_t *frame;
    size_t size, cursor;
    int32_t tick; /* Outer tick; each batch entry retains its own tick too. */
    uint8_t batch, transport, direction, failed;
} opence_dist_iter_t;

typedef struct {
    uint8_t change, flags, owner_player, shader_permutation;
    int32_t object_id, definition_id; /* Full native IDs, including salt. */
    int16_t owner_team, variant;
    float position[3], forward[3], up[3], velocity[3], angular_velocity[3];
    float colors[4][3];
    uint8_t region_permutations[8];
} opence_object_change_t;

/* Quantized fields stay lossless. Position is float; normals /32767,
 * velocity /1024 world units per tick, vitality/damage /16384,
 * camouflage /255. Flags/parts preserve whether a value was transmitted.
 * Defaults below are native codec defaults, NEVER inferred weapon timers.
 * No dead unit ID exists on this wire. Caller resolves life through objects.
 */
typedef struct {
    int32_t unit_id, vehicle_id;
    float position[3];
    int16_t velocity[3], forward[3], up[3], seat, predicted_tick;
    uint16_t body, shield, damage[4];
    int16_t powerup_ticks[2];
    uint8_t player, flags, parts, killer, unit_flags, camouflage;
} opence_unit_state_t;

typedef struct {
    uint8_t player, bsp, coop_no_friendly_fire;
    int32_t client_tick, observed_host_tick;
    uint32_t controls;
    float yaw, pitch, throttle[2], trigger;
    int16_t weapon, grenade, zoom;
    uint16_t buttons[4]; /* newest first; real completed ticks only */
} opence_player_input_t;

typedef struct {
    int32_t definition_id;
    uint32_t flags;
    uint8_t owner_player;
    int16_t owner_team;
    int32_t owner_object_id;
    float origin[3], epicenter[3], direction[3];
    float scale, multiplier, material_effect_scale;
    int16_t material_type;
} opence_damage_t;

typedef struct {
    int32_t target_id;
    opence_damage_t damage;
    float target_position[3], normal[3];
    int16_t node, region, material;
    uint8_t has_normal;
    int32_t observed_host_tick;
} opence_hit_report_t;

/* Native has four slots and TWO magazines per slot. No reload, cooldown,
 * charge, heat or overheat timers are sent. age /65535 is not a timer. */
typedef struct {
    int32_t unit_id, weapon_ids[4];
    int16_t rounds_total[4][2], rounds_loaded[4][2];
    uint16_t age[4];
    int8_t grenades[2], current_weapon;
} opence_inventory_t;

typedef struct {
    int16_t player, sort_key, games_played, games_won, kills_in_a_row;
    int16_t multiple_kills, last_kill_time, kills[4], assists[4];
    int16_t friendly_fire_kills, deaths, suicides;
    int32_t shots_fired, shots_hit, seconds_online;
    int16_t killed_teammate_since_death, custom_data_size;
    uint8_t multiplayer[6]; /* Native game-type union; not a new kill event. */
} opence_player_statistics_t;

/* Host update is separate from sender tick. Angles retain low16 turn units:
 * yaw unsigned /65536 turns, pitch signed /65536 turns. Throttle /127,
 * trigger /255. Button histories inherit newer entry where parts omit them. */
typedef struct {
    int32_t host_update;
    uint16_t buttons[4];
    int16_t yaw, pitch;
    int8_t weapon, grenade, zoom, throttle[2];
    uint8_t player, parts, trigger;
} opence_relayed_action_t;

typedef struct {
    int32_t object_id;
    float position[3];
    int16_t forward[3], up[3], velocity[3], angular_velocity[3];
    int16_t predicted_tick;
    uint8_t flags; /* bit4 says light state transmitted; bit5 says on */
} opence_object_state_t;

enum opence_damage_event_kind {
    OPENCE_DAMAGE_PLAYER_EFFECT, OPENCE_DAMAGE_AFTERMATH,
    OPENCE_DAMAGE_KILL, OPENCE_DAMAGE_STATIC
};
typedef struct {
    uint8_t kind, player, kill_flags;
    int32_t object_id;
    opence_damage_t damage;
    uint32_t being_damaged_flags;
    float shield_damage, body_damage, body_multiplier, total_damage;
    int16_t body_part, node, region, material;
    int32_t killer_score;
} opence_damage_event_t;

enum opence_rules_context { OPENCE_RULES_UNKNOWN, OPENCE_RULES_STANDARD_SLAYER, OPENCE_RULES_CTF, OPENCE_RULES_KING, OPENCE_RULES_ODDBALL, OPENCE_RULES_RACE };
/* #542: the CTF game state (Chupathingy pin 93e5a61c source/game/game_engine_ctf.c ctf_network_state, 0x38 B after the 4 B postgame prefix). Indices by team: red 0, blue 1.
 * flag_id: the host's flag weapon objects (NONE -1), flag_team their owner team. The event counters change once a host event
 * (grabs / returns by the flag's team, captures by the scoring team); the player bytes are absolute player numbers, 255 NONE. */
typedef struct {
    int32_t postgame_state, score[2], flag_id[2], swap_timer;   /* swap_timer: the single flag game's ticks to the next swap (0 otherwise) */
    int16_t flag_team[2];
    uint8_t warning[2], captures[2], capturers[2], grabs[2], grabbers[2], returns[2], returners[2];
} opence_ctf_state_t;
/* #544: the King state (Chupathingy pin 93e5a61c source/game/game_engine_king.h king_globals, 1436 B at 128 slots after the 4 B postgame prefix).
 * score[i]: the host's score (ticks on the hill) of roster slot i's team (free for all: the player's own team). on_the_hill and the hill's state
 * are not taken: a client works them out from what it sees (game_engine_king_read_network_state). */
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
#define OPENCE_KING_SLOTS 32u
#else
#define OPENCE_KING_SLOTS 16u
#endif
typedef struct { int32_t postgame_state, hill_id, score[OPENCE_KING_SLOTS]; } opence_king_state_t;
/* #543: the Oddball state (Chupathingy pin 93e5a61c source/game/game_engine_oddball.c oddball_network_state, 1108 B at 128 slots after the 4 B postgame
 * prefix). Scores in ticks, by roster slot: team (the slot's host team) and individual (the slot's player). Balls by index: the spawn timer, the carrier
 * (absolute player, 255 none), and the host's reset and pass counters (oddball_events). */
#define OPENCE_ODDBALL_BALLS 16u
typedef struct {
    int32_t postgame_state, team_score[OPENCE_KING_SLOTS], individual_score[OPENCE_KING_SLOTS], spawn_timer[OPENCE_ODDBALL_BALLS];
    uint8_t owner[OPENCE_ODDBALL_BALLS], resets, touched_resets, transfers, transfer_player;
} opence_oddball_state_t;
/* #545: the Race state (Chupathingy pin 93e5a61c source/game/game_engine_race.c race_network_state, 2704 B at 128 slots after the 4 B postgame prefix).
 * Flags by the host's flag index (the netgame flag's team_index after race_flags_make_unique, 0..31; -1 none). By roster slot: the first flag, the flags
 * touched this lap (a bit per flag index), the team's laps (the slot's host team; free for all the player's own), the host's event counters (touches,
 * laps, best laps: each change is one event) and the race statistics (lap times in ticks, laps completed). */
typedef struct {
    int32_t postgame_state, rally_flag;
    uint32_t done_mask;
    int32_t first_flag[OPENCE_KING_SLOTS], team_laps[OPENCE_KING_SLOTS];
    uint32_t lap_bits[OPENCE_KING_SLOTS];
    int16_t last_lap_time[OPENCE_KING_SLOTS], best_lap_time[OPENCE_KING_SLOTS], laps_completed[OPENCE_KING_SLOTS];
    uint8_t touches[OPENCE_KING_SLOTS], laps[OPENCE_KING_SLOTS], best_laps[OPENCE_KING_SLOTS];
} opence_race_state_t;
typedef struct {
    int32_t postgame_state, team_score, individual_score;
    uint16_t speed; /* /16384; zero means no player, not speed zero */
    uint8_t target; /* 255 NONE */
} opence_slayer_player_t;
typedef struct { uint16_t milliseconds; uint8_t player; } opence_player_ping_t;
typedef struct { uint16_t block_mouse; } opence_aim_assist_policy_t;
enum opence_shield_effect {
    OPENCE_SHIELD_STOCK, OPENCE_SHIELD_GLOW, OPENCE_SHIELD_LIGHT_SHOW,
    OPENCE_SHIELD_OVERSHIELD, OPENCE_SHIELD_GLOW_OVERSHIELD,
    OPENCE_SHIELD_LIGHT_SHOW_OVERSHIELD, OPENCE_SHIELD_PLAYERS
};
typedef struct { uint16_t effects; } opence_shield_effects_policy_t;
enum opence_pickup_kind {
    OPENCE_PICKUP_WEAPON, OPENCE_PICKUP_AMMUNITION, OPENCE_PICKUP_GRENADE,
    OPENCE_PICKUP_EQUIPMENT, OPENCE_PICKUP_POWERUP
};
typedef struct {
    int32_t definition_id;
    int16_t count;
    uint8_t player, kind;
} opence_pickup_t;
typedef struct { char text[160]; } opence_host_notice_t;
/* network_damage.c362-369: offset from the actual unit camera, scale4096.
 * Host accepts only owned player and distance<=0.4wu. Native client sends
 * changed offsets immediately, unchanged every8ticks, BEFORE hit reports. */
typedef struct { uint8_t player; int16_t offset[3]; } opence_fire_origin_t;

/* Network version 42 reliable streams (reliable, host to client, one TCP connection): what the compact object
 * changes and game states build up across messages. The state is the largest game state this client plays (Race's 2708 B)
 * in 2720; a context generation byte opens each message, and a change of it starts both afresh. */
#define OPENCE_COMPACT_STATE_BYTES 2720u
#define OPENCE_COMPACT_STATE_SLAYER 1412u
#define OPENCE_COMPACT_STATE_CTF 60u
#define OPENCE_COMPACT_STATE_KING 1440u
#define OPENCE_COMPACT_STATE_ODDBALL 1112u   /* #543: 4 + 128 x 4 + 128 x 4 + 16 x 4 + 16 + 4 */
#define OPENCE_COMPACT_STATE_RACE 2708u      /* #545: 4 + 1552 (race_globals) + 128 x 3 + 128 x 2 x 3 */
typedef struct {
    struct dce_change_context change;
    uint16_t state_size;
    uint8_t generation, valid, failed, reserved;
    uint8_t state[OPENCE_COMPACT_STATE_BYTES];
} opence_compact_t;
void opence_compact_reset(opence_compact_t *c);
/* kind 96: begin (the generation byte; INVALID if this stream already failed or the frame is cut), then
 * view.count calls of opence_dist_compact_object with offset starting at 0. A call returns OK with out filled,
 * ROUTE (-2) for a record that was read whole but is not a valid object (skipped, the stream goes on), or INVALID:
 * the stream is broken and every later message of this generation is refused. Validation as opence_dist_object. */
int opence_dist_compact_begin(const opence_dist_view_t *view, opence_compact_t *c);
int opence_dist_compact_object(const opence_dist_view_t *view, size_t *offset, opence_compact_t *c,
                               opence_object_change_t *out);
/* kind 98: the state the message makes (c->state, c->state_size), OK or INVALID */
int opence_dist_compact_state(const opence_dist_view_t *view, opence_compact_t *c);

/* Network version 42 datagram forms (dce_compact.h): the host's unit states (kind 99) and object states (kind 100) as delta
 * chains. Each record is decoded against the chain this client holds for it and rewritten as the legacy entry (kind 2 unit,
 * kind 6 object state, 44 B), which the existing validation and application then read. A delta whose base is not held is
 * dropped and *need_keys is set: the next input asks the host for keys (bit 0 of its pad byte). Kind 101 (relayed actions)
 * is read by no part of this client and ignored. Records are walked with *offset starting at 0. Returns OK (*out_size is the
 * entry's bytes, 0 when the record was dropped), ROUTE for a record read whole but not a valid unit or object (skipped), or
 * INVALID: the record is malformed, the rest of the message cannot be found. */
#define OPENCE_COMPACT_UNIT_CHAINS 16u
#define OPENCE_COMPACT_UNIT_LEGACY_MAX 64u
#define OPENCE_COMPACT_OBJECT_LEGACY 44u
int opence_dist_compact_unit(const opence_dist_view_t *view, size_t *offset, struct dce_unit_chain *chains,
                             uint8_t *out, size_t *out_size, uint8_t *need_keys);
/* the table index (0..0x7fff) of the object record at offset, without consuming it */
int opence_dist_compact_object_index(const opence_dist_view_t *view, size_t offset, uint16_t *index);
/* chain NULL: none held for it (a key is read and not kept, a delta is dropped) */
int opence_dist_compact_object_state(const opence_dist_view_t *view, size_t *offset, struct dce_object_chain *chain,
                                     uint8_t *out, size_t *out_size, uint8_t *need_keys);

/* One COMPLETE TCP frame or UDP datagram, not an arbitrary TCP chunk.
 * init validates all framing/routes/shapes, including every batch submessage,
 * before returning OK. Only the explicitly enumerated subset is supported.
 * Input bytes must stay immutable/alive until iteration ends. next is bounded
 * by datagram/frame size; no recursive batch and no tick rejection here.
 * Peer identity, admission, sender clock windows, per-kind ordering and all
 * gameplay/content validation belong to the caller. A view is not acceptance.
 */
int opence_dist_init(opence_dist_iter_t *it, const void *frame, size_t size,
                     enum opence_dist_transport transport,
                     enum opence_dist_direction direction);
int opence_dist_next(opence_dist_iter_t *it, opence_dist_view_t *view);

/* Decode a selected fixed-size object entry. Output unchanged on failure. */
int opence_dist_object(const opence_dist_view_t *view, size_t index,
                       opence_object_change_t *out);
/* Decode one unit at *offset; increment only on success. Initialize offset=0,
 * call exactly view.count times, then require offset==view.size. Whole unit
 * sequence shape is prevalidated by init, fields by this decoder. Output and
 * offset unchanged on failure. kind1 predictions use the same native layout.
 */
int opence_dist_unit(const opence_dist_view_t *view, size_t *offset,
                     opence_unit_state_t *out);

/* Fixed-entry readers preserve wire values and leave output unchanged on
 * failure. Actual native tag/model/magazine bounds remain caller validation.
 * All four weapon slots, both magazines and all statistic fields retained. */
int opence_dist_inventory(const opence_dist_view_t *view, size_t index,
                          opence_inventory_t *out);
int opence_dist_statistics(const opence_dist_view_t *view, size_t index,
                           opence_player_statistics_t *out);
int opence_dist_object_state(const opence_dist_view_t *view, size_t index,
                             opence_object_state_t *out);
int opence_dist_damage(const opence_dist_view_t *view, size_t index,
                       opence_damage_event_t *out);
int opence_dist_ping(const opence_dist_view_t *view, size_t index,
                     opence_player_ping_t *out);
/* Mandatory host choices, decoded only; renderer/input policy application
 * remains explicit. Before receipt native uses block_mouse=1 and stock
 * shields; codec does NOT synthesize those as host-received policy. */
int opence_dist_aim_assist(const opence_dist_view_t *view, opence_aim_assist_policy_t *out);
int opence_dist_shield_effects(const opence_dist_view_t *view, opence_shield_effects_policy_t *out);
int opence_dist_pickup(const opence_dist_view_t *view, size_t index, opence_pickup_t *out);
/* Native presentation text only; not instructions, commands or game state.
 * Nonprintable/non-ASCII bytes become '?' like native. No logging/UI here. */
int opence_dist_notice(const opence_dist_view_t *view, opence_host_notice_t *out);
/* Start offset=0; first successful action consumes the message's four-byte
 * host-update prefix too. Read count entries and require offset==view.size. */
int opence_dist_action(const opence_dist_view_t *view, size_t *offset,
                       opence_relayed_action_t *out);
/* No128-slot copies. Caller explicitly establishes standard Slayer through
 * validated session/content settings; kind7/size alone CANNOT prove game mode
 * or exclude Infection/mods. UNKNOWN fails. Team and player indices separate.
 * This selects one row without synthesizing postgame/respawn countdowns. */
int opence_dist_slayer(const opence_dist_view_t *view, unsigned player_index,
                       unsigned team_index, enum opence_rules_context context,
                       opence_slayer_player_t *out);
/* #542: the whole CTF state (60 B), context OPENCE_RULES_CTF from the session's engine; OK, UNSUPPORTED (other context) or INVALID */
int opence_dist_ctf(const opence_dist_view_t *view, enum opence_rules_context context, opence_ctf_state_t *out);
/* #544: the King state (1440 B), context OPENCE_RULES_KING; team[0..count): the host team of each roster slot (count <= OPENCE_KING_SLOTS) */
int opence_dist_king(const opence_dist_view_t *view, enum opence_rules_context context, const uint8_t *team, unsigned count, opence_king_state_t *out);
/* #543: the Oddball state (1112 B), context OPENCE_RULES_ODDBALL; roster[i] / team[i]: roster slot i's player and host team (count <= OPENCE_KING_SLOTS) */
int opence_dist_oddball(const opence_dist_view_t *view, enum opence_rules_context context, const uint8_t *roster, const uint8_t *team, unsigned count,
                        opence_oddball_state_t *out);
/* #545: the Race state (2708 B), context OPENCE_RULES_RACE; roster[i] / team[i]: roster slot i's player and host team (count <= OPENCE_KING_SLOTS) */
int opence_dist_race(const opence_dist_view_t *view, enum opence_rules_context context, const uint8_t *roster, const uint8_t *team, unsigned count,
                     opence_race_state_t *out);

/* Entry encoders return exactly 52/108, or zero without writing on failure.
 * Typed inputs must not overlap destination bytes.
 * Hit input MUST come from an actual collision/damage event with verified tag
 * and life mapping. Encoding checks numbers/shape; it cannot establish native
 * ownership, hit geometry, weapon rate, history, tag group or host acceptance.
 */
size_t opence_dist_encode_input(void *dst, size_t cap,
                                const opence_player_input_t *input);
/* Native client on-foot prediction body. Actual living unit/pose only; no
 * riding, host prediction echo or invented vitality. Optional parts derive
 * from nondefault values exactly as distributed_unit_state_write1769-1844.
 * Quantized axes/velocity are caller's actual state; no normalization here. */
size_t opence_dist_encode_prediction(void *dst, size_t cap,
                                     const opence_unit_state_t *unit);
size_t opence_dist_encode_hit(void *dst, size_t cap,
                              const opence_hit_report_t *hit);
/* Exactly8bytes, pad zero, signed quantized offset. UDP client route only.
 * Caller checks unquantized reach and packs real camera-to-shot offset. */
size_t opence_dist_encode_fire_origin(void *dst, size_t cap,
                                      const opence_fire_origin_t *origin);
/* Wrap validated entry bytes in one native frame; count ready=1 requests
 * native object retry without entries. Does not encode UDP batches. Supports
 * payload==dst+8 via memmove. Do not alias iterator/typed structs with output.
 */
size_t opence_dist_frame(void *dst, size_t cap, uint8_t kind, uint8_t count,
                         int32_t tick, const void *payload, size_t size,
                         enum opence_dist_transport transport,
                         enum opence_dist_direction direction);

/* Chupathingy Delta 42..44 (opence_distributed.c, network_rules.c:1113-1244). set_delta: the host's network version for the unit parts (pose bit 6
 * from 42, deck bit 7 from 43); 0 = the stock/our-own layouts. epoch_strip: in place, a host frame of the 12-byte header to the 8-byte one the rest
 * of this file reads; 0 returned = nothing for the world (event OPENCE_EPOCH_TAKEN: a boundary set *epoch; DROPPED: another epoch or a kind not
 * played; BAD: shorter than a header). epoch_stamp: a client frame (8-byte header) to out with the client's epoch; 0 = does not fit. */
enum { OPENCE_EPOCH_DROPPED, OPENCE_EPOCH_TAKEN, OPENCE_EPOCH_BAD };
void opence_dist_set_delta(unsigned version);
size_t opence_dist_epoch_strip(uint8_t *frame, size_t size, int stream, uint32_t *epoch, int *event);
size_t opence_dist_epoch_stamp(const uint8_t *frame, size_t size, uint8_t *out, size_t room, uint32_t epoch);

#endif

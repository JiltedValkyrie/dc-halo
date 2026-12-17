/* SPDX-License-Identifier: AGPL-3.0-or-later */
#include "opence_content.h"
#include <string.h>
#include <stdio.h>
#include "../dce_mem.h"

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (unsigned)p[1] << 8); }
static uint32_t le32(const uint8_t *p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static uint32_t crc_more(uint32_t crc, const uint8_t *p, size_t n) {
    while (n--) {
        crc ^= *p++;
        for (unsigned k = 0; k < 8; ++k)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return crc;
}
/* The bitwise CRC-32 over the settings' 562 B costs about 0.15-0.2 ms (ESTIMATE) and ran every menu frame while a native session is pending (ticket_current from opence_lobby.c,
 * menu_net.c, menu.c; PR #222-#226 perf re-review N1). The settings change only with a session revision, but a caller may edit them in place, so the cache is keyed by what is
 * hashed, not by the revision alone: a 64-bit FNV-1a over the same bytes (about 562 steps, a few us) picks the last CRC back up. Parity: a 32-bit key would return a stale CRC on a
 * collision (about 2^-32 a change); 64 bits make that 2^-64, and the CRC is a consistency check between two consoles, not authentication. One entry, 13 B of BSS, game thread only (the
 * transport worker never asks); a different settings block recomputes and replaces it. */
/* Every settings byte but the players' team_index (players[i][30]): the host assigns and balances teams in the lobby,
 * after this console may already be loading the map (opence_content_ticket_rebind), and teams change no content. */
static uint32_t settings_crc(const opence_settings_t *s) {
    static uint64_t cached_key;
    static uint32_t cached_crc;
    static uint8_t cached;
    const uint8_t *b = (const uint8_t *)s;
    uint64_t key = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < sizeof(*s); ++i) key = (key ^ b[i]) * UINT64_C(1099511628211);
    if (cached && key == cached_key) return cached_crc;
    uint32_t c = crc_more(UINT32_MAX, s->map_rules, sizeof(s->map_rules));
    c = crc_more(c, s->ending, sizeof(s->ending));
    for (unsigned i = 0; i < OPENCE_SESSION_PLAYERS; ++i) {   /* every byte but team_index (players[i][30]) */
        c = crc_more(c, s->players[i], 30);
        c = crc_more(c, s->players[i] + 31, 1);
    }
    c = ~crc_more(c, s->player_slots, sizeof(s->player_slots));
    cached_key = key; cached_crc = c; cached = 1;
    return c;
}
static int session_valid(const opence_session_t *s) {
    return s && s->settings_valid && s->revision &&
        s->settings_bytes == opence_session_settings_size(s) &&
        s->phase >= OPENCE_LOBBY && s->phase <= OPENCE_LOADED;
}
/* game_engine.c:6214 build_game_variant_slayer, :4257 options_default;
 * game_modes.c:215 options_default; game_engine.h:247 options layout.
 * Name is presentation-only. Every subsequent byte, including reserved bytes,
 * must match. On-foot is a deliberately explicit HOST configuration: the same
 * Slayer rules with vehicles NONE, custom AR/pistol, no map weapons. It is not
 * native default Slayer and does NOT remove grenades or equipment (:9100).
 */
static const opence_stock_map_t stock_maps[OPENCE_STOCK_MAPS] = {
#include "opence_stock_maps.inc"
};
const opence_stock_map_t *opence_content_stock_map(unsigned index) {
    return index < OPENCE_STOCK_MAPS ? &stock_maps[index] : NULL;
}
const opence_stock_map_t *opence_content_folder_map(const char *folder) {
    if (folder) for (unsigned i = 0; i < OPENCE_STOCK_MAPS; ++i)
        if (!strcmp(folder, stock_maps[i].folder)) return &stock_maps[i];
    return NULL;
}
const opence_stock_map_t *opence_content_source_map(const uint8_t digest[32]) {
    if (digest) for (unsigned i = 0; i < OPENCE_STOCK_MAPS; ++i)
        if (!memcmp(digest, stock_maps[i].source_sha256, 32)) return &stock_maps[i];
    return NULL;
}
#if DCE_XP_PC_MAPS
/* @pc trial: Chupathingy peer.md "Map identity", family 3 is "maps_pc\<file>.pc" on the legacy wire. A Halo PC retail host's stock map is
 * ours by folder; its tag ids are not (salted ids of a different tag list: opence_world_pc_map binds the player biped only). The map
 * version (map_rules +0) is the first 32 bits of the PC file's hash, never ours: it is not compared for this family. */
static int lower_is(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; ++i) if ((char)(a[i] >= 'A' && a[i] <= 'Z' ? a[i] | 0x20 : a[i]) != b[i]) return 0;
    return 1;
}
static const opence_stock_map_t *pc_map(const uint8_t *map_rules) {
    const char *name = (const char *)map_rules + 4;
    if (!lower_is(name, "maps_pc\\", 8)) return NULL;
    for (unsigned i = 0; i < OPENCE_STOCK_MAPS; ++i) {
        const size_t n = strlen(stock_maps[i].folder);
        if (!lower_is(name + 8, stock_maps[i].folder, n) || !lower_is(name + 8 + n, ".pc", 4)) continue;
        for (unsigned k = 4 + 8 + (unsigned)n + 4; k < 132; ++k) if (map_rules[k]) return NULL;
        return &stock_maps[i];
    }
    return NULL;
}
int opence_content_session_pc(const opence_session_t *s) { return session_valid(s) && pc_map(s->settings.map_rules) ? 3 : 0; }
/* characters\cyborg_mp\cyborg_mp in each Halo PC retail map (cache version 7, build 01.00.00.0564), read from the tag index. */
int32_t opence_content_pc_biped(const opence_stock_map_t *map) {
    static const struct { const char *folder; uint32_t id; } pc[] = {
        {"beavercreek", 0xe692051eu}, {"bloodgulch", 0xe2070093u}, {"boardingaction", 0xe692051eu}, {"carousel", 0xe6740500u},
        {"chillout", 0xe65f04ebu}, {"damnation", 0xe69c0528u}, {"hangemhigh", 0xe66204eeu}, {"longest", 0xe66b04f7u},
        {"prisoner", 0xe1940020u}, {"putput", 0xe65104ddu}, {"ratrace", 0xe19f002bu}, {"sidewinder", 0xe1da0066u}, {"wizard", 0xe19b0027u},
    };
    if (map) for (unsigned i = 0; i < sizeof pc / sizeof pc[0]; ++i)
        if (!strcmp(map->folder, pc[i].folder)) return (int32_t)pc[i].id;
    return 0;
}
#endif
const opence_stock_map_t *opence_content_session_map(const opence_session_t *s) {
#if DCE_XP_PC_MAPS
    if (session_valid(s) && pc_map(s->settings.map_rules)) return pc_map(s->settings.map_rules);   /* family 3: no map version compare */
#endif
    if (!session_valid(s) || le32(s->settings.map_rules)) return NULL;
    /* Whole 128 B name: exact path, then all zero. Never a prefix or a display name. */
    const char *name = (const char *)s->settings.map_rules + 4;
    for (unsigned i = 0; i < OPENCE_STOCK_MAPS; ++i) {
        const size_t n = strlen(stock_maps[i].scenario) + 1;
        if (memcmp(name, stock_maps[i].scenario, n)) continue;
        for (unsigned k = 4 + (unsigned)n; k < 132; ++k) if (s->settings.map_rules[k]) return NULL;
        return &stock_maps[i];
    }
    return NULL;
}
/* Host-owned values (broadband): the host runs score, clock, respawns and postgame, the client enforces none of them
 * (opence_level_authority.inc mp_native_rules takes the host's scores and postgame; a respawn is the host's new unit).
 * These may differ from the stock Slayer bytes; every other byte must match. Offsets: universal_variant from
 * map_rules+156 (game_engine.h:66, after the 4-byte engine index), game_variant_options from ending+8 (game_engine.h:247).
 *   variant +20 respawn_time_growth  long, 0..30 s of ticks: the host's respawn timer
 *   variant +24 respawn_time         long, 0..60 s of ticks: the host's respawn timer (Quick Slay: 90)
 *   variant +28 suicide_penalty      long, 0..60 s of ticks: the host's respawn timer after a suicide (stock 300)
 *   variant +40 score_to_win         long, 1..999: the host ends the game (Quick Slay: 10)
 *   variant +52 no_death_bonus       0/1: the host's scoring
 *   variant +53 no_kill_penalty      0/1: the host's scoring
 *   options +0  time_limit           short minutes, 0..120: the host's clock (Quick Slay: 5)
 *   options +4  friendly_fire_penalty short seconds 0..60: the host's respawn timer (free for all: never applied)
 *   options +6  vehicle_respawn_time short seconds 0..600: no vehicle in an on-foot profile, the host's when there are
 * Team Slayer (broadband, 2026-11-10): the host owns the teams, their scores and friendly fire; the client draws the
 * teams the host's settings give (each player's team_index, players[i][30], 0 red / 1 blue: opence_content_teams).
 *   variant +4  teams                0/1: Team Slayer (OpenCE build_game_variant_team_slayer: teams, respawn 300, score 50)
 *   options +2  friendly_fire        short 0..3: the host's damage rule
 *   options +8  auto_team_balance    0/1: the host's lobby
 *   options +38 force_team_spawns    0/1: the host picks spawns
 * Still refused: lives, health, weapon/vehicle sets, the loadout and map weapons (starting equipment the
 * client cannot honour), radar and other presentation flags, kill_in_order, every mode/Infection/Gun Game byte and
 * any unknown byte. The modem keeps the exact stock or Quick Slay bytes (free for all). */
enum { HOST_OWNED_VARIANT_LONGS = 4, HOST_OWNED_OPTION_SHORTS = 3 };
static const struct { uint8_t at; uint32_t most; } host_owned_variant[HOST_OWNED_VARIANT_LONGS] = {
    { 20, 900u }, { 24, 1800u }, { 28, 1800u }, { 40, 999u } };
static const struct { uint8_t at; uint16_t most; } host_owned_option[HOST_OWNED_OPTION_SHORTS] = {
    { 0, 120u }, { 4, 60u }, { 6, 600u } };
/* CTF (#542, engine 1): the host runs the flags, captures and scoring, so its ctf_variant (Chupathingy source/game/game_engine.h, variant +52..+59) is the host's:
 *   +52 assault 0 only (the single flag game swaps the flag's team: not drawn), +53 reset_on_capture, +54 flag_must_reset, +55 flag_at_home_to_score 0/1,
 *   +56 single_flag_time (long ticks, 0..65535: the single flag game, decision 2026-12-10; the host swaps the flag's team, the client follows its state).
 *   +8 bit 5 (generic starting equipment, CTF Pro) taken: the host gives every weapon (its inventories).
 *   +60..+75 is unused union space in Chupathingy's layout (its ctf_variant is 8 B; the union is oddball_variant's 24 B): never
 *   compared, in any profile (OpenCE alone puts points_per_capture and kills_score there; the host scores either way). */
static int ctf_engine(const opence_settings_t *s) { return le32(s->map_rules + 156) == 1u; }
/* King (#544, engine 4): the host runs the hill, its moves and the scores. Its king_variant (Chupathingy source/game/game_engine.h) is +52 moving_hill alone, the
 * shared host-owned byte; +53 is pad (OpenCE's multi_hill: 0/1 like +53 of every type). King, Crazy King and Team King differ only in host-owned values
 * (teams, respawn, suicide, moving_hill). King Pro adds generic starting equipment (+8 bit 5, 0x20): taken, as the host gives every weapon (its inventories). */
static int king_engine(const opence_settings_t *s) { return le32(s->map_rules + 156) == 4u; }
/* Oddball (#543, engine 3): the host runs the ball, its carrier and the scores. Its oddball_variant (Chupathingy source/game/game_engine.h, +52..+75) is
 * +52 random_start and +53 ball_spawn_delay (the shared host-owned bytes, 0/1), then speed_with_ball +56, trait_with_ball +60, trait_without_ball +64,
 * ball_type +68, ball_spawn_count +72: the stock values only (slow carrier, no traits, one normal ball). Oddball and Team Oddball are admitted; the
 * magic and terminator types (Reverse Tag, Accumulation, Juggernaut, Stalker), more balls or other traits or speeds are refused: a trait or speed changes
 * this console's own movement and damage prediction, and a token type has no ball object. Team Oddball's generic starting equipment (+8 bit 5): taken. */
static int oddball_engine(const opence_settings_t *s) { return le32(s->map_rules + 156) == 3u; }
/* Race (#545, engine 5): the host runs the laps, the flags touched and the scores. Its race_variant (Chupathingy source/game/game_engine.h) is +52 race_type
 * (long: 0 in order, 1 any order, 2 rally; the shared host-owned byte, here 0..2, +53..+55 zero) and +56 team_scoring (long, stock 0: the lowest lap
 * count of a team's players). Race, Rally, Team Race and Team Rally differ only in host-owned values (teams, score, race_type). The warthog set (+48 2) is
 * the vehicle rule of every profile, as CTF's. */
static int race_engine(const opence_settings_t *s) { return le32(s->map_rules + 156) == 5u; }
/* A refused variant of an admitted game type (decision 2026-12-10: the lobby line names it as a mode, not as a rule): CTF's Assault (+52), or an Oddball ball type
 * other than the normal ball (+68: Reverse Tag, Accumulation, Juggernaut, Stalker). */
int opence_content_variant_refused(const opence_settings_t *s) {
    return s && ((ctf_engine(s) && s->map_rules[156 + 52]) || (oddball_engine(s) && le32(s->map_rules + 156 + 68)));
}
static int host_owned_variant_byte(const opence_settings_t *s, unsigned i) {
    for (unsigned k = 0; k < HOST_OWNED_VARIANT_LONGS; ++k)
        if (i >= host_owned_variant[k].at && i < host_owned_variant[k].at + 4u) return 1;
    if (ctf_engine(s) && i >= 53 && i < 60) return 1;   /* +56..+59: single_flag_time */
    return i == 4 || i == 52 || i == 53;
}
static int host_owned_option_byte(unsigned i) {
    for (unsigned k = 0; k < HOST_OWNED_OPTION_SHORTS; ++k)
        if (i >= host_owned_option[k].at && i < host_owned_option[k].at + 2u) return 1;
    return i == 2 || i == 3 || i == 8 || i == 38;
}
/* The first clause of the rules check that failed, kept for one serial row per lobby:
 * kind V (a variant byte), O (an option byte), R (a range at a settings offset), H (a host-owned
 * value out of range). */
typedef struct {
    char kind;
    unsigned at;
    unsigned have;
    unsigned want;
} rules_fail_t;
static rules_fail_t rules_fail_last;

static int rules_fail(char kind, unsigned at, unsigned have, unsigned want) {
    rules_fail_last.kind = kind;
    rules_fail_last.at = at;
    rules_fail_last.have = have;
    rules_fail_last.want = want;
    return 0;
}

static int host_owned_values_fit(const opence_settings_t *s) {
    for (unsigned k = 0; k < HOST_OWNED_VARIANT_LONGS; ++k)
        if (le32(s->map_rules + 156 + host_owned_variant[k].at) > host_owned_variant[k].most) return 0;
    if (!le32(s->map_rules + 156 + 40)) return 0; /* a score to win of 0 is not a Slayer the host can end */
    if (s->map_rules[156 + 52] > (race_engine(s) ? 2 : 1) || s->map_rules[156 + 53] > 1 || s->map_rules[156 + 4] > 1) return 0;
    if (race_engine(s) && s->map_rules[156 + 53]) return 0;   /* #545: race_type is a long, 0..2 */
    if (ctf_engine(s) && (s->map_rules[156 + 52] || !s->map_rules[156 + 4] || s->map_rules[156 + 54] > 1 || s->map_rules[156 + 55] > 1 ||
                          le32(s->map_rules + 156 + 56) > 0xFFFFu)) return 0;   /* single_flag_time fits mp_variant_t.ctf_single_flag */
    if (le16(s->ending + 8 + 2) > 3 || s->ending[8 + 8] > 1 || s->ending[8 + 38] > 1) return 0;
    for (unsigned k = 0; k < HOST_OWNED_OPTION_SHORTS; ++k)
        if (le16(s->ending + 8 + host_owned_option[k].at) > host_owned_option[k].most) return 0;
    return 1;
}
static int host_owned_values_fit_diag(const opence_settings_t *s) {
    return host_owned_values_fit(s) || rules_fail('H', 0, 0, 0);
}
/* loose: the host-owned bytes (host_owned_variant_byte / host_owned_option_byte) are not compared; their ranges are checked
 * by host_owned_values_fit first. Every other byte must be the stock (or Quick Slay) one. */
static int rules_check(const opence_settings_t *s, unsigned profile, int loose, unsigned dedicated, int stock) {
    static const uint8_t variant[80] = {
        [0] = 2, [8] = 3, [28] = 0x2c, [29] = 1,
        [38] = 0x80, [39] = 0x3f, [40] = 15, [48] = 2, [76] = 1
    };
    /* #542: Chupathingy (pin 93e5a61c) build_game_variant_ctf, source/game/game_engine.c:7389: teams, nav point radar, respawn 300, suicide 150, score 3 */
    static const uint8_t variant_ctf[80] = {
        [0] = 1, [4] = 1, [8] = 3, [12] = 1, [24] = 0x2c, [25] = 1, [28] = 150,
        [38] = 0x80, [39] = 0x3f, [40] = 3, [48] = 2, [76] = 1
    };
    /* #544: Chupathingy (pin 93e5a61c) build_game_variant_king, source/game/game_engine.c:6692: nav point radar, respawn 150, suicide 150, score 2 minutes */
    static const uint8_t variant_king[80] = {
        [0] = 4, [8] = 3, [12] = 1, [24] = 150, [28] = 150,
        [38] = 0x80, [39] = 0x3f, [40] = 2, [48] = 2, [76] = 1
    };
    /* #543: Chupathingy (pin 93e5a61c) build_game_variant_oddball, source/game/game_engine.c:6985: nav point radar, respawn 150, suicide 150, score 2 minutes,
     * vehicles none, ball_spawn_delay, one ball */
    static const uint8_t variant_oddball[80] = {
        [0] = 3, [8] = 3, [12] = 1, [24] = 150, [28] = 150,
        [38] = 0x80, [39] = 0x3f, [40] = 2, [48] = 1, [53] = 1, [72] = 1, [76] = 1
    };
    /* #545: Chupathingy (pin 93e5a61c) build_game_variant_race, source/game/game_engine.c:7529 (rally :7561, team_race :7593, team_rally :7625): nav point
     * radar, respawn 0, suicide 300, score 3 laps, the warthog set, race_type 0, team_scoring 0 */
    static const uint8_t variant_race[80] = {
        [0] = 5, [8] = 3, [12] = 1, [28] = 0x2c, [29] = 1,
        [38] = 0x80, [39] = 0x3f, [40] = 3, [48] = 2, [76] = 1
    };
    static const uint8_t options[44] = {
        [10] = 2, [11] = 2, [25] = 2, [26] = 3,
        [30] = 1, [31] = 150, [32] = 200, [33] = 5, [34] = 10,
        [35] = 1, [37] = 1
    };
    /* F-XP-SHORT-SLAYER: the host's "Quick Slay" preset is the stock rules with exactly three
     * values changed: universal_variant.respawn_time 90 ticks (3 s) at compact +24, score_to_win 10
     * at +40, game_variant_options.time_limit 5 min at options +0 (game_engine.h:66 universal_variant,
     * game_engine.h:247 options). All three, whole 32-bit / 16-bit values, or none: any other value
     * (a partial preset, a high byte, a different limit) stays on the stock bytes and is refused.
     * The host owns score, clock and postgame (opence_level_authority.inc:mp_native_rules); the
     * client enforces no limit, so nothing but this check consumes these values. */
    const int ctf = ctf_engine(s);
    const int king = king_engine(s);
    const int oddball = oddball_engine(s);
    const int race = race_engine(s);
    const unsigned short_slayer = !ctf && !king && !oddball && !race && le32(s->map_rules + 156 + 24) == 90u &&
        le32(s->map_rules + 156 + 40) == 10u && le16(s->ending + 8) == 5u;
    for (unsigned i = 0; i < sizeof(variant); ++i) {
        if (loose && host_owned_variant_byte(s, i)) continue;
        if (ctf && i >= 60 && i < 76) continue;   /* #542: unused union space on a Chupathingy CTF host (above) */
        uint8_t wanted = ctf ? variant_ctf[i] : king ? variant_king[i] : oddball ? variant_oddball[i] : race ? variant_race[i] : variant[i];
        if ((ctf || king || oddball) && i == 8) wanted |= s->map_rules[156 + 8] & 0x20u;   /* #544: CTF Pro's and King Pro's generic equipment bit (above) */
        if (profile != OPENCE_PROFILE_SLAYER && i == 48) wanted = 1;
        if (short_slayer && i == 24) wanted = 90;
        if (short_slayer && i == 40) wanted = 10;
        if (s->map_rules[156 + i] != wanted)
            return rules_fail('V', i, s->map_rules[156 + i], wanted);
    }
    for (unsigned i = 0; i < sizeof(options); ++i) {
        if (loose && host_owned_option_byte(i)) continue;
        uint8_t wanted = options[i];
        if (short_slayer && i == 0) wanted = 5;
        if (profile == OPENCE_PROFILE_ON_FOOT &&
            (i == 10 || i == 11 || i == 24 || i == 27)) wanted = 1;
        if (profile == OPENCE_PROFILE_ON_FOOT_WEAPONS) {
            /* game_engine.h:247: vehicle_set[2] NONE, no_map_weapons off, loadout
             * category or custom. The host owns every object it then creates. */
            if (i == 10 || i == 11) wanted = 1;
            if (i == 24 && s->ending[8 + i] == 1) wanted = 1;
        }
        if (s->ending[8 + i] != wanted)
            return rules_fail('O', i, s->ending[8 + i], wanted);
    }
    /* [236] is Chupathingy's cooperative_flags (bit 0 no player collisions, bit 1 no ally damage; network_server_manager.c:5415-5433): bits 0 and 1
     * taken, any other bit refused (Lead 12-03, networking is Chupathingy only; was OpenCE's "dedicated" 4). A dedicated host (opence_session_dedicated:
     * the advertisement or the list) is a machine with no player, so one more machine. [238] is what the host would admit, not who is here: the roster
     * check holds the match to the session's cap (opence_session_player_cap). */
    /* #503 DEPARTURE, non-Delta only (Lead 12-04, revert of the 12-03 call for non-Delta hosts): a stock OpenCE dedicated server sets [236] = 4 (server_director.c:518-519); b32 loaded
     * on it, b34 refused it (profile=3 BAD_RULES, no PRECACHE, no start). Non-Delta (v41, untagged v42): 0, 4, or Chupathingy's bits 0-1; Delta keeps bits 0-1 only.
     * Value 4 is a player-less machine too. */
    if (stock && s->map_rules[236] == 4u) dedicated = 1u;
    if ((s->map_rules[236] & ~3u) && !(stock && s->map_rules[236] == 4u))
        return rules_fail('R', 236, s->map_rules[236], 3);
    if (s->map_rules[237] > 2)
        return rules_fail('R', 237, s->map_rules[237], 2);
    if (s->map_rules[238] < 2 || s->map_rules[238] > 128)
        return rules_fail('R', 238, s->map_rules[238], 128);
    if (s->map_rules[239] > 2)
        return rules_fail('R', 239, s->map_rules[239], 2);
    if (le16(s->map_rules + 240) > 3)
        return rules_fail('R', 240, le16(s->map_rules + 240), 3);
    const unsigned most = OPENCE_SESSION_PLAYERS + dedicated;
    if (le16(s->map_rules + 242) < 1 || le16(s->map_rules + 242) > most)
        return rules_fail('R', 242, le16(s->map_rules + 242), most);
    return 1;
}
static int rules_match(const opence_settings_t *s, unsigned profile, unsigned dedicated, int stock) { return rules_check(s, profile, 0, dedicated, stock); }
/* rules_match with the host-owned values free (within their ranges), compared in place: no copy of the settings (a copy
 * was 562 B of game-thread stack plus a 562 B memcpy per admission check; the lobby re-checks its ticket every frame). */
static int rules_match_loose(const opence_settings_t *s, unsigned profile, unsigned dedicated, int stock) {
    return host_owned_values_fit_diag(s) && rules_check(s, profile, 1, dedicated, stock);
}
/* L4 (Chupathingy LOBBY rules, main 254bbf11): a dedicated host starts with 1 player (dedicated.c:449-456; its own player-less machine is the 2nd,
 * network_server_manager.c:4155-4195); a player host needs 2 (nsm.c:5530, :4160-4163). Dedicated: the advertisement's flag or the list's hosting only
 * (opence_session_dedicated; Lead 12-03: Chupathingy's [236] is cooperative_flags, never "dedicated"). */
unsigned opence_content_min_players(const opence_session_t *s) {
    return opence_session_dedicated(s) || (!opence_session_delta(s) && s->settings_valid && s->settings.map_rules[236] == 4u) ? 1u : 2u;   /* #503: stock [236] = 4 is dedicated too */
}
/* One serial row for a refused rule set, again only when the failing clause changes: the clause
 * and the raw values (have, want), the session's player cap and the compiled player limit. */
static void rules_log_refusal(const opence_session_t *s, unsigned strict_kind, unsigned strict_at) {
    static rules_fail_t shown;
    static unsigned shown_strict;
    const rules_fail_t *f = &rules_fail_last;
    const unsigned strict = (strict_kind << 16) | strict_at;
    if (shown.kind == f->kind && shown.at == f->at && shown.have == f->have &&
        shown.want == f->want && shown_strict == strict)
        return;
    shown = *f;
    shown_strict = strict;
    printf("LOBBY rules refused: last clause %c at %u, have %u, want at most %u;"
           " first clause %c at %u; player cap %u, session players %u, dedicated %u\n",
           f->kind, f->at, f->have, f->want, (char)strict_kind, strict_at,
           opence_session_player_cap(s), (unsigned)OPENCE_SESSION_PLAYERS,
           (unsigned)opence_session_dedicated(s));
}

int opence_content_profile(const opence_session_t *s, unsigned profile,
                           uint32_t implemented, opence_profile_t *out) {
    if (!out) return OPENCE_CONTENT_BAD_STATE;
    dce_memset(out, 0, sizeof(*out));
    if (!session_valid(s)) return OPENCE_CONTENT_BAD_STATE;
    const opence_settings_t *v = &s->settings;
    const opence_stock_map_t *map = opence_content_session_map(s);
    if (!map) return OPENCE_CONTENT_BAD_MAP;
    if (profile != OPENCE_PROFILE_SLAYER && profile != OPENCE_PROFILE_ON_FOOT &&
        profile != OPENCE_PROFILE_ON_FOOT_WEAPONS)
        return OPENCE_CONTENT_BAD_RULES;
    const unsigned dedicated = (unsigned)opence_session_dedicated(s);
    const int stock = !opence_session_delta(s);
    if (!rules_match(v, profile, dedicated, stock)) {
        const rules_fail_t first = rules_fail_last;
        const int loose = opence_session_player_cap(s) > OPENCE_XP_MODEM_PLAYERS &&
                          rules_match_loose(v, profile, dedicated, stock);
        if (!loose) {
            rules_log_refusal(s, (unsigned)first.kind, first.at);
            return OPENCE_CONTENT_BAD_RULES;
        }
    }
    /* The minimum (opence_content_min_players) to the session's cap of players (a modem: 2), one machine each, one of them this console's. */
    const unsigned count = v->player_count;
    if (count < opence_content_min_players(s) || count > opence_session_player_cap(s) || s->player_count != count || s->machine >= 128)
        return OPENCE_CONTENT_BAD_ROSTER;
    unsigned local = 0;
    for (unsigned i = 0; i < count; ++i) {
        if (v->player_slots[i] >= 128 || v->players[i][31] != v->player_slots[i] ||
            v->players[i][28] >= 128 || v->players[i][29] != 0)
            return OPENCE_CONTENT_BAD_ROSTER;
        local += v->players[i][28] == s->machine;
        for (unsigned k = 0; k < i; ++k)
            if (v->player_slots[k] == v->player_slots[i] || v->players[k][28] == v->players[i][28])
                return OPENCE_CONTENT_BAD_ROSTER;
    }
    if (local != 1) return OPENCE_CONTENT_BAD_ROSTER;
    /* Team Slayer: every player on red (0) or blue (1); the host's two teams within maximum_teams ([239] <= 2, rules_match). */
    if (v->map_rules[156 + 4])
        for (unsigned i = 0; i < count; ++i) if (v->players[i][30] > 1) return OPENCE_CONTENT_BAD_ROSTER;
    out->profile = profile; out->revision = s->revision;
    out->required = OPENCE_CAP_ALL;
    if (profile == OPENCE_PROFILE_ON_FOOT)
        out->required &= ~(OPENCE_CAP_MAP_WEAPONS | OPENCE_CAP_VEHICLES);
    /* A map with no placed vehicle needs no vehicle code, whatever the variant's set. */
    if (profile == OPENCE_PROFILE_ON_FOOT_WEAPONS || !map->vehicles)
        out->required &= ~OPENCE_CAP_VEHICLES;
    out->missing = out->required & ~implemented;
    /* A map weapon with no Dreamcast record can be picked up: same refusal as an absent capability. */
    if (map->map_weapon_gap && (out->required & OPENCE_CAP_MAP_WEAPONS))
        out->missing |= OPENCE_CAP_MAP_WEAPONS;
    return out->missing ? OPENCE_CONTENT_MISSING_CAPABILITY : OPENCE_CONTENT_OK;
}
static uint32_t damage_offset(const opence_content_t *v) { return 128u + v->tags * 12u; }
static uint32_t projectile_offset(const opence_content_t *v) { return damage_offset(v) + v->damages * 8u; }
int opence_content_tag(const opence_content_t *v, opence_content_read_fn read,
                       void *ctx, uint32_t native_id, const char cls[4], uint32_t *index) {
    uint8_t row[12];
    if (!v || !read || !index || !cls || native_id == OPENCE_CONTENT_NONE ||
        v->tags > OPENCE_CONTENT_MAX_TAGS) return 0;
    /* Index bits select a candidate row, never establish identity. The entire
     * salted ID must match, so a stale salt can never bind a new object tag. */
    uint32_t candidate = native_id & 0xffffu;
    if (candidate >= v->tags || !read(ctx, 128u + candidate * 12u, row, sizeof(row)) ||
        le32(row) != native_id || le32(row + 4) != candidate || memcmp(row + 8, cls, 4)) return 0;
    *index = candidate; return 1;
}
int opence_content_damage(const opence_content_t *v, opence_content_read_fn read,
                          void *ctx, unsigned record, uint32_t *native_id) {
    uint8_t row[8]; uint32_t unused;
    if (!v || !read || !native_id || record >= v->damages ||
        v->tags > OPENCE_CONTENT_MAX_TAGS || v->damages > OPENCE_CONTENT_MAX_DAMAGES ||
        !read(ctx, damage_offset(v) + record * 8u, row, sizeof(row)) ||
        le32(row + 4) != record ||
        !opence_content_tag(v, read, ctx, le32(row), "jpt!", &unused)) return 0;
    *native_id = le32(row); return 1;
}
int opence_content_projectile(const opence_content_t *v, opence_content_read_fn read,
                              void *ctx, unsigned record, uint32_t *native_id, uint32_t ids[4]) {
    uint8_t row[24]; uint32_t unused;
    if (!v || !read || !native_id || !ids || record >= v->projectiles ||
        v->tags > OPENCE_CONTENT_MAX_TAGS || v->damages > OPENCE_CONTENT_MAX_DAMAGES ||
        v->projectiles > OPENCE_CONTENT_MAX_PROJECTILES ||
        !read(ctx, projectile_offset(v) + record * 24u, row, sizeof(row)) ||
        le32(row + 20) != record ||
        !opence_content_tag(v, read, ctx, le32(row), "proj", &unused)) return 0;
    for (unsigned i = 0; i < 4; ++i) {
        uint32_t id = le32(row + 4 + i * 4);
        if (id != OPENCE_CONTENT_NONE && !opence_content_tag(v, read, ctx, id, "jpt!", &unused)) return 0;
        if (id != OPENCE_CONTENT_NONE) {
            unsigned found = 0;
            for (unsigned d = 0; d < v->damages; ++d) {
                uint32_t mapped;
                if (!opence_content_damage(v, read, ctx, d, &mapped)) return 0;
                if (mapped == id) { found = 1; break; }
            }
            if (!found) return 0;
        }
    }
    *native_id = le32(row);
    for (unsigned i = 0; i < 4; ++i) ids[i] = le32(row + 4 + i * 4);
    return 1;
}
int opence_content_open(opence_content_t *out, opence_content_read_fn read,
                        void *ctx, uint32_t bytes, const uint8_t hashes[96], uint8_t b[128]) {
    opence_content_t v;
    if (!out) return 0;
    dce_memset(out, 0, sizeof(*out));
    if (!read || !hashes || !b || bytes < 128 || !read(ctx, 0, b, 128) ||
        memcmp(b, "OCCT", 4) || le16(b + 4) != 1 || le16(b + 6) != 128 ||
        le32(b + 28) || memcmp(b + 32, hashes, 96)) return 0;
    v.tags = le32(b + 8); v.damages = le32(b + 12); v.projectiles = le32(b + 16);
    v.crc = le32(b + 20); v.bytes = le32(b + 24);
    if (!v.tags || v.tags > OPENCE_CONTENT_MAX_TAGS || v.damages > OPENCE_CONTENT_MAX_DAMAGES ||
        v.projectiles > OPENCE_CONTENT_MAX_PROJECTILES || v.bytes != bytes ||
        projectile_offset(&v) + v.projectiles * 24u != bytes) return 0;
    uint32_t crc = UINT32_MAX;
    for (uint32_t off = 128; off < bytes;) {
        uint32_t n = bytes - off; if (n > 128) n = 128;
        if (!read(ctx, off, b, n)) return 0;
        crc = crc_more(crc, b, n); off += n;
    }
    if (~crc != v.crc) return 0;
    for (uint32_t i = 0; i < v.tags; ++i) {
        if (!read(ctx, 128u + i * 12u, b, 12)) return 0;
        uint32_t id = le32(b);
        if (id == OPENCE_CONTENT_NONE || le32(b + 4) != i) return 0;
        /* Exporter proves the complete class/path permutation against DCTI.
         * Native Xbox tag indices are unique; retain full salt during lookup. */
        if ((id & 0xffffu) != le32(b + 4)) return 0;
        for (unsigned j = 8; j < 12; ++j) if (b[j] < 32 || b[j] > 126) return 0;
    }
    uint32_t id, ids[4];
    for (uint32_t i = 0; i < v.damages; ++i) {
        if (!opence_content_damage(&v, read, ctx, i, &id)) return 0;
        for (uint32_t j = 0; j < i; ++j) {
            uint32_t other;
            if (!opence_content_damage(&v, read, ctx, j, &other) || other == id) return 0;
        }
    }
    for (uint32_t i = 0; i < v.projectiles; ++i) {
        if (!opence_content_projectile(&v, read, ctx, i, &id, ids)) return 0;
        for (uint32_t j = 0; j < i; ++j) {
            if (!read(ctx, projectile_offset(&v) + j * 24u, b, 4) || le32(b) == id) return 0;
        }
    }
    *out = v; return 1;
}
static void ticket_roster(opence_load_ticket_t *t, const opence_session_t *s) {
    t->count = (uint8_t)s->settings.player_count;
    for (unsigned i = 0; i < t->count; ++i) {
        t->slots[i] = s->settings.player_slots[i];
        t->machines[i] = s->settings.players[i][28];
        t->controllers[i] = s->settings.players[i][29];
        if (t->machines[i] == s->machine) t->local_slot = t->slots[i];
    }
}
int opence_content_ticket(opence_load_ticket_t *out, const opence_session_t *s,
                          uint32_t generation, const opence_profile_t *p,
                          const opence_content_t *v, opence_content_read_fn read, void *ctx) {
    opence_profile_t checked;
    if (!out) return 0;
    dce_memset(out, 0, sizeof(*out));
    if (!generation || !p || !v || !read || !session_valid(s) || p->revision != s->revision ||
        p->missing || opence_content_profile(s, p->profile, p->required, &checked) ||
        memcmp(p, &checked, sizeof(checked)) || !v->tags || v->bytes < 128) return 0;
    if (!read(ctx, 32, out->source_sha256, 32)) return 0;
    out->generation = generation; out->revision = s->revision;
    out->admission_seed = s->admission_seed; out->sidecar_crc = v->crc;
    out->settings_crc = settings_crc(&s->settings);
    out->machine = s->machine; out->profile = (uint8_t)p->profile;
    out->legacy = opence_session_legacy_forms(s) ? 1u : 0u;
    out->delta = s->delta_version;
    ticket_roster(out, s);
    return 1;
}
int opence_content_ticket_rebind(opence_load_ticket_t *t, const opence_session_t *s, uint32_t generation) {
    if (!t || !generation || !session_valid(s) || t->generation != generation || t->revision == s->revision ||
        t->admission_seed != s->admission_seed || t->machine != s->machine || t->settings_crc != settings_crc(&s->settings) ||
        t->count != s->settings.player_count || t->legacy != (opence_session_legacy_forms(s) ? 1 : 0) || t->delta != s->delta_version) return 0;
    for (unsigned i = 0; i < t->count; ++i)
        if (t->slots[i] != s->settings.player_slots[i] || t->machines[i] != s->settings.players[i][28] ||
            t->controllers[i] != s->settings.players[i][29]) return 0;
    if (s->settings.map_rules[156 + 4])   /* Team Slayer: the new teams are red or blue */
        for (unsigned i = 0; i < t->count; ++i) if (s->settings.players[i][30] > 1) return 0;
    t->revision = s->revision;
    return 1;
}
void opence_content_name(const uint8_t wide[24], char out[OPENCE_CONTENT_NAME + 1u]) {
    unsigned n = 0;
    if (!out) return;
    if (wide) for (; n < OPENCE_CONTENT_NAME; ++n) {
        const unsigned cp = wide[n * 2u] | (unsigned)wide[n * 2u + 1u] << 8;
        if (!cp) break;
        out[n] = cp >= 32u && cp < 127u ? (char)cp : '?';
    }
    out[n] = 0;
    if (!n) dce_memcpy(out, "Player", 7);
}
int opence_content_teams(const opence_session_t *s, uint8_t team[OPENCE_XP_PLAYERS]) {
    if (!s || !team) return 0;
    const unsigned teams = s->settings.map_rules[156 + 4] ? 1u : 0u;
    for (unsigned i = 0; i < OPENCE_XP_PLAYERS; ++i)
        team[i] = i < s->settings.player_count ? (uint8_t)(teams ? s->settings.players[i][30] & 1u : s->settings.player_slots[i]) : 0u;
    return (int)teams;
}
int opence_content_ticket_current(const opence_load_ticket_t *t, const opence_session_t *s, uint32_t generation) {
    opence_profile_t p;
    if (!t || !generation || !session_valid(s) || t->generation != generation ||
        t->revision != s->revision || t->admission_seed != s->admission_seed || t->machine != s->machine ||
        t->settings_crc != settings_crc(&s->settings) || t->reserved[0] || t->reserved[1] ||
        t->legacy != (opence_session_legacy_forms(s) ? 1 : 0) || t->delta != s->delta_version ||
        opence_content_profile(s, t->profile, OPENCE_CAP_ALL, &p)) return 0;
    if (t->count != s->settings.player_count) return 0;
    for (unsigned i = 0; i < t->count; ++i)
        if (t->slots[i] != s->settings.player_slots[i] || t->machines[i] != s->settings.players[i][28] ||
            t->controllers[i] != s->settings.players[i][29]) return 0;
    for (unsigned i = 0; i < t->count; ++i)
        if (s->settings.players[i][28] == s->machine) return t->local_slot == t->slots[i];
    return 0;
}
int opence_content_world_ticket(opence_load_ticket_t *out, const opence_session_t *s,
        uint32_t generation, const opence_profile_t *profile, const opence_content_t *v,
        opence_content_read_fn read, void *ctx) {
    opence_profile_t actual, checked;
    if (!profile || opence_content_profile(s,profile->profile,
            profile->required & ~profile->missing,&actual)!=
            (profile->missing?OPENCE_CONTENT_MISSING_CAPABILITY:OPENCE_CONTENT_OK) ||
        memcmp(profile,&actual,sizeof actual)) return 0;
    /* Reuse exact ticket validation without mutating the retained capability
     * assessment. This function grants loader scope, never gameplay scope. */
    checked=*profile; checked.missing=0;
    return opence_content_ticket(out,s,generation,&checked,v,read,ctx);
}

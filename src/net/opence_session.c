/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Wire-only native session adapter; see opence_session.h for integration gates.
 * Settings source: network_game_manager.h; field codec: network_messages.c.
 * This file sits outside the game makefile's top-level C wildcard and is not added
 * to mk/mp.mk: no runtime change or CROSSPLAY menu availability is claimed.
 */
#include "opence_session.h"
#include <string.h>
#include "../dce_mem.h"
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
#include <stdio.h>
#endif

#define MACHINES_AT 276u
#define PLAYERS_COUNT_AT (MACHINES_AT + 128u * 68u)
#define PLAYERS_AT (PLAYERS_COUNT_AT + 2u)
#define ENDING_AT 13080u

static uint16_t be16(const uint8_t *p) { return (uint16_t)((unsigned)p[0] << 8 | p[1]); }
static uint16_t le16(const uint8_t *p) { return (uint16_t)((unsigned)p[1] << 8 | p[0]); }
static uint32_t be32(const uint8_t *p) { return (uint32_t)be16(p) << 16 | be16(p + 2); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)le16(p + 2) << 16 | le16(p); }
static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static int fail(opence_session_t *s, unsigned error) {
    s->phase = OPENCE_FAILED; s->error = (uint8_t)error;
    dce_memset(s->token, 0, sizeof s->token);
    return -1;
}
static int name_copy(char *dst, size_t capacity, const char *src) {
    size_t n = 0;
    if (!src || !src[0]) return 0;
    while (n < capacity && src[n]) {
        if ((unsigned char)src[n] < 32u || (unsigned char)src[n] > 126u) return 0;
        n++;
    }
    if (n == capacity) return 0;
    dce_memcpy(dst, src, n); return 1; /* destination was zeroed */
}
int opence_session_init(opence_session_t *s, const char *machine_name,
                        const char *player_name, const uint8_t token[16]) {
    if (!s) return 0;
    dce_memset(s, 0, sizeof *s);
    s->machine = 255; s->countdown = -1;
    if (!token || !name_copy(s->machine_name, sizeof s->machine_name, machine_name) ||
        !name_copy(s->player_name, sizeof s->player_name, player_name)) {
        fail(s, OPENCE_ERROR_STATE); return 0;
    }
    dce_memcpy(s->token, token, sizeof s->token); return 1;
}
#if defined(DCE_CHUPATHINGY) && DCE_CHUPATHINGY
int opence_session_init_version(opence_session_t *s, const char *machine,
        const char *player, const uint8_t token[16], unsigned version) {
    if (!opence_session_init(s, machine, player, token)) return 0;
    if (version != 32 && version != OPENCE_SESSION_NETWORK_LEGACY && version != OPENCE_SESSION_NETWORK_DCE) { fail(s, OPENCE_ERROR_STATE); return 0; }
    s->network_version = (uint16_t)version;
    return 1;
}
#endif
void opence_session_close(opence_session_t *s) {
    if (!s) return;
    dce_memset(s, 0, sizeof *s); s->phase = OPENCE_CLOSED; s->machine = 255;
}
const char *opence_settings_map(const opence_settings_t *s) { return (const char *)s->map_rules + 4; }
uint32_t opence_settings_engine(const opence_settings_t *s) { return le32(s->map_rules + 156); }
static int machine_present(const opence_session_t *s, unsigned machine) {
    return machine < 128 && (s->machines[machine >> 3] & (1u << (machine & 7)));
}
int opence_session_local_player(const opence_session_t *s) {
    if (!s || !s->settings_valid) return -1;
    for (unsigned i = 0; i < s->settings.player_count; i++)
        if (s->settings.players[i][28] == s->machine) return s->settings.player_slots[i];
    return -1;
}
static int terminated(const uint8_t *p, unsigned n, unsigned step) {
    for (unsigned i = 0; i < n; i += step)
        if (!p[i] && (step == 1 || !p[i + 1])) return 1;
    return 0;
}
static int settings_byte(opence_session_t *s, unsigned at, uint8_t value) {
    opence_settings_t *p = &s->pending_settings;
    if (at < 30u) {   /* C4: the game name's first 15 wide characters (the 16th is its NUL): the low byte printable ASCII, any other character '?' */
        char *c = &p->name[at >> 1];
        if (!(at & 1u)) *c = (char)(value >= 32u && value < 127u ? value : value ? '?' : 0);
        else if (value) *c = '?';   /* a wide character past ASCII */
    } else if (at >= 32 && at < MACHINES_AT) p->map_rules[at - 32] = value;
    else if (at >= MACHINES_AT && at < PLAYERS_COUNT_AT) {
        unsigned i = (at - MACHINES_AT) % 68;
        s->entry[i] = value;
        if (i == 67) {
            unsigned machine = s->entry[64];
            if (machine == 255) return 1;
            if (machine >= 128 || machine_present(s, machine)) return 0;
            s->machines[machine >> 3] |= (uint8_t)(1u << (machine & 7));
            s->machine_count++;
        }
    } else if (at == PLAYERS_COUNT_AT) s->player_count = value;
    else if (at == PLAYERS_COUNT_AT + 1) s->player_count |= (uint16_t)value << 8;
    else if (at >= PLAYERS_AT && at < PLAYERS_AT + 128u * 32u) {
        unsigned i = (at - PLAYERS_AT) % 32;
        s->entry[i] = value;
        if (i == 31) {
            unsigned machine = s->entry[28], slot = (at - PLAYERS_AT) / 32;
            if (machine == 255) return 1;
            if (!machine_present(s, machine) || s->entry[29] >= 4 || s->entry[31] != slot ||
                !terminated(s->entry, 24, 2)) return 0;
            if (p->player_count >= opence_session_player_cap(s)) return -1;
            for (unsigned k = 0; k < p->player_count; k++)
                if (p->players[k][28] == machine && p->players[k][29] == s->entry[29]) return 0;
            dce_memcpy(p->players[p->player_count], s->entry, 32);
            p->player_slots[p->player_count++] = (uint8_t)slot;
        }
    } else if (at >= ENDING_AT && at < opence_session_settings_size(s) - 4u && at < ENDING_AT + sizeof p->ending) p->ending[at - ENDING_AT] = value;   /* a Delta record (13,200 B) carries 64 bytes past the 4 of local data that nothing here uses: read and left */
    return 1;
}
static int settings_fragment(opence_session_t *s, const uint8_t *payload, size_t size) {
    /* After the load began the host still sends its roster changes as whole settings (a player joining or leaving the running
     * game): read and checked, then left for the match's own messages (ADD/REMOVE_PLAYER_INGAME) instead of failing the session.
     * The loaded match keeps the settings it loaded with. */
    if (s->phase != OPENCE_ADMITTED && s->phase != OPENCE_LOBBY &&
        ((s->phase != OPENCE_LOADING && s->phase != OPENCE_LOADED) || s->match_over))   /* the next game's settings still end it */
        return fail(s, OPENCE_ERROR_STATE);
    if (size != 6u + OPENCE_SESSION_FRAGMENT_BYTES) return fail(s, OPENCE_ERROR_SETTINGS);
    unsigned total = be16(payload), offset = be16(payload + 2), length = be16(payload + 4);
    if (total != opence_session_settings_size(s) || !length || length > OPENCE_SESSION_FRAGMENT_BYTES ||
        offset + length > total) return fail(s, OPENCE_ERROR_SETTINGS);
    if (!offset) {
        dce_memset(&s->pending_settings, 0, sizeof s->pending_settings);
        dce_memset(s->machines, 0, sizeof s->machines);
        s->settings_bytes = s->machine_count = s->player_count = 0;
        /* settings_bytes blocks readiness while the replacement is incomplete.
         * A byte-identical repeat (native host sends one before BEGIN_GAME)
         * preserves completed checks; a changed committed record revokes them. */
    }
    if (offset != s->settings_bytes) return fail(s, OPENCE_ERROR_SETTINGS);
    for (unsigned i = 0; i < length; i++) {
        int result = settings_byte(s, offset + i, payload[6 + i]);
        if (result <= 0) return fail(s, result < 0 ? OPENCE_ERROR_CAPACITY : OPENCE_ERROR_SETTINGS);
    }
    s->settings_bytes = (uint16_t)(offset + length);
    if (s->settings_bytes != total) return 0;
    opence_settings_t *p = &s->pending_settings;
    const uint8_t *h = p->map_rules;
    unsigned minimum = h[237], maximum = h[238], local_players = 0;
    if (!maximum || maximum > 128 || minimum > maximum || s->player_count > maximum ||
        s->player_count != p->player_count || le16(h + 242) != s->machine_count ||
        !machine_present(s, s->machine) || !terminated(h + 4, 128, 1) || !terminated(h + 132, 24, 2))
        return fail(s, OPENCE_ERROR_SETTINGS);
    for (unsigned i = 0; i < p->player_count; i++)
        if (p->players[i][28] == s->machine) {
            if (p->players[i][29] != 0) return fail(s, OPENCE_ERROR_CAPACITY);
            local_players++;
        }
    if (local_players > 1) return fail(s, OPENCE_ERROR_CAPACITY);
    const int late_load = s->phase == OPENCE_LOADING && s->late_begin && !s->loaded_revision;
    if ((s->phase == OPENCE_LOADING || s->phase == OPENCE_LOADED) && !late_load) { s->late_settings++; return 0; }
    if (!s->settings_valid || memcmp(&s->settings, p, sizeof *p)) {
        s->content_revision = s->loaded_revision = 0; s->precached = s->start_requested = 0;
        s->revision++; if (!s->revision) s->revision = 1;
    }
    s->settings = *p; s->settings_valid = 1; if (!late_load) s->phase = OPENCE_LOBBY;
    return 1;
}
static int process(opence_session_t *s, opence_session_event_t *e) {
    unsigned type = (be16(s->frame) >> 2) & 3;
    if (s->phase == OPENCE_IDLE) return fail(s, OPENCE_ERROR_STATE);
    if (type == 2) { e->kind = OPENCE_EVENT_DISTRIBUTED; return 1; }
    if (s->frame[2] != 1) return fail(s, OPENCE_ERROR_CODEC);
    unsigned kind = s->frame[s->frame_size - 1];
    const uint8_t *p = s->frame + 3;
    size_t n = s->frame_size - 4;
    e->packet_kind = kind; e->kind = OPENCE_EVENT_PACKET;
    s->last_kind = (uint8_t)kind; /* diagnostics: the packet a failure came on */
    switch (kind) {
    case 4:
        if (s->phase != OPENCE_JOINING || n != 6 || be16(p + 4) >= 128) return fail(s, OPENCE_ERROR_STATE);
        s->admission_seed = be32(p); s->machine = (uint8_t)be16(p + 4); s->phase = OPENCE_ADMITTED;
        dce_memset(s->token, 0, sizeof s->token); e->kind = OPENCE_EVENT_ACCEPTED; break;
    case 5: /* Chupathingy network_client_message_handler.c:1047-1075 (handle_message_server_machine_rejected; pin 93e5a61c): joining or pregame (both of ours) */
        if ((s->phase != OPENCE_JOINING && s->phase != OPENCE_ADMITTED && s->phase != OPENCE_LOBBY) || n != 2) return fail(s, OPENCE_ERROR_STATE);
        s->rejection_reason = (int16_t)be16(p); s->phase = OPENCE_REJECTED;
        dce_memset(s->token, 0, sizeof s->token); e->kind = OPENCE_EVENT_REJECTED; break;
    case 6: {
        int done = settings_fragment(s, p, n);
        if (done < 0) return -1;
        if (done) e->kind = OPENCE_EVENT_SETTINGS;
        break;
    }
    case 7: /* :1062 pregame: settings may still be arriving */
        if (s->phase != OPENCE_LOBBY && s->phase != OPENCE_ADMITTED) {   /* C14: outside pregame a 7 is ignored, never fatal (Chupathingy network_client_message_handler.c:1536-1579 checks the state before it decodes, pin 93e5a61c) */
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
            static uint16_t said; if (!(said & 1u << s->phase)) { said |= (uint16_t)(1u << s->phase); printf("XPCOUNT ignored: packet 7 outside pregame (phase=%u)\n", (unsigned)s->phase); }   /* once a phase */
#endif
            break;
        }
        if (n != 2) return fail(s, OPENCE_ERROR_STATE);
        s->countdown = (int16_t)be16(p); e->kind = OPENCE_EVENT_COUNTDOWN; break;
    case 8:
        if (s->phase != OPENCE_LOBBY || n != 2 || s->settings_bytes != opence_session_settings_size(s))
            return fail(s, OPENCE_ERROR_STATE);
        /* The host's game is already running (Chupathingy network_client_message_handler.c:1666-1727 handle_message_server_begin_game: a client in pregame loads at once, game_has_started): it
         * begins before this console precached, or before the settings show its player. A late begin: the load runs, the
         * settings that add its player still apply, the content check completes in LOADING (opence_session_precache_complete). */
        if (!s->precached || s->content_revision != s->revision || opence_session_local_player(s) < 0) s->late_begin = 1;
        s->late_join_tick = be16(p); s->phase = OPENCE_LOADING; s->countdown = -1;   /* C7: the lobby count ends at begin (the host sends no NONE) */
        e->kind = OPENCE_EVENT_BEGIN; break;
    case 9:
        if (n != 4) return fail(s, OPENCE_ERROR_FRAME);
        s->phase = OPENCE_CLOSED; e->kind = OPENCE_EVENT_CLOSED; break;
    case 10:
        if (n != 4) return fail(s, OPENCE_ERROR_FRAME);
        break;
    case 23: case 30: case 31: s->match_over = 1; break;   /* game over, pregame, postgame exit: no more in-game settings */
    case 11: case 20: case 21: case 22:
        /* Explicit opaque event: integration must implement these before it
         * can claim gameplay/rematch. Do not treat them as DCE snapshots. */
        break;
    default: return fail(s, OPENCE_ERROR_CODEC);
    }
    return 1;
}
uint16_t opence_session_failed_kind; /* diagnostics: kind | phase << 8 | error << 12 of the last failed packet (the session is cleared after) */
int opence_session_feed(opence_session_t *s, const void *bytes, size_t size,
                        size_t *consumed, opence_session_event_t *e) {
    if (consumed) *consumed = 0;
    if (e) dce_memset(e, 0, sizeof *e);
    if (!s || !consumed || !e || (!bytes && size)) return -1;
    if (s->phase >= OPENCE_REJECTED) return -1;
    const uint8_t *p = bytes;
    while (*consumed < size) {
        unsigned target = s->used < 2 ? 2 : s->frame_size;
        size_t take = target - s->used;
        if (take > size - *consumed) take = size - *consumed;
        dce_memcpy(s->frame + s->used, p + *consumed, take);
        s->used = (uint16_t)(s->used + take); *consumed += take;
        if (s->used == 2 && !s->frame_size) {
            unsigned header = be16(s->frame), type = (header >> 2) & 3, length = header >> 4;
            if ((header & 3) || (type != 2 && type != 3) || length < (type == 2 ? 8u : 4u) ||
                length > OPENCE_SESSION_FRAME_MAX) return fail(s, OPENCE_ERROR_FRAME);
            s->frame_size = (uint16_t)length;
        }
        if (s->frame_size && s->used == s->frame_size) {
            e->frame = s->frame; e->size = s->frame_size;
            int result = process(s, e);
            if (result < 0) opence_session_failed_kind = (uint16_t)(s->last_kind | (unsigned)s->phase << 8 | (unsigned)s->error << 12);
            s->used = s->frame_size = 0;
            return result;
        }
    }
    return 0;
}
int opence_session_precache_complete(opence_session_t *s, uint32_t revision, unsigned checks) {
    const int late = s && s->phase == OPENCE_LOADING && s->late_begin;
    if (!s || (s->phase != OPENCE_LOBBY && !late) || !s->settings_valid || !revision || revision != s->revision ||
        s->settings_bytes != opence_session_settings_size(s) || checks != OPENCE_CONTENT_ALL ||
        !OPENCE_ENGINE_NATIVE(opence_settings_engine(&s->settings)) || !opence_settings_map(&s->settings)[0] ||
        opence_session_local_player(s) < 0) return 0;
    s->content_revision = revision;
    if (late) s->precached = 1;   /* a late begin sends no PRECACHE: the host's game is past it */
    return 1;
}
int opence_session_load_complete(opence_session_t *s, uint32_t revision) {
    if (!s || s->phase != OPENCE_LOADING || revision != s->revision || !revision ||
        s->content_revision != revision || !s->precached) return 0;
    s->loaded_revision = revision; return 1;
}
static void wide(uint8_t *out, const char *name) {
    for (unsigned i = 0; name[i]; i++) out[2 * i + 1] = (uint8_t)name[i];
}
size_t opence_session_prepare(opence_session_t *s, unsigned request, void *out, size_t capacity) {
    if (!s || !out || s->prepared || s->phase >= OPENCE_REJECTED) return 0;
    unsigned kind, n;
    switch (request) {
    case OPENCE_REQUEST_JOIN:
        if (s->phase != OPENCE_IDLE) return 0;
        kind = 12; n = opence_session_network(s) == 32 ? 116 : opence_session_delta(s) ? OPENCE_SESSION_JOIN_BYTES_DELTA : 350; break;
    case OPENCE_REQUEST_SETTINGS:
        if ((s->phase != OPENCE_ADMITTED && s->phase != OPENCE_LOBBY) || s->settings_requested) return 0;
        kind = 15; n = 69; break;
    case OPENCE_REQUEST_PLAYER:
        if (s->phase != OPENCE_LOBBY || s->player_requested || !s->settings_valid ||
            s->settings_bytes != opence_session_settings_size(s) ||
            s->settings.player_count >= opence_session_player_cap(s) || opence_session_local_player(s) >= 0 ||
            !OPENCE_ENGINE_NATIVE(opence_settings_engine(&s->settings))) return 0;
        kind = 13; n = 36; break;
    case OPENCE_REQUEST_PRECACHE:
        if (s->phase != OPENCE_LOBBY || s->precached || !s->content_revision || s->content_revision != s->revision ||
            s->settings_bytes != opence_session_settings_size(s)) return 0;
        kind = 19; n = 260; break;
    case OPENCE_REQUEST_START:
        if (opence_session_dedicated(s)) {   /* E2: told once, then refused quietly (a START SOONER press asks again; a dedicated lobby shows none) */
            if (!(s->host_dedicated & 4u)) {
                s->host_dedicated |= 4u;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
                printf("XPSTART refused: dedicated host, no START sent (flag=%u)\n", (unsigned)(s->host_dedicated & 3u));
#endif
            }
            return 0;
        }
        if (s->phase != OPENCE_LOBBY || !s->precached || s->content_revision != s->revision ||   /* C10: each START SOONER press goes out (start_requested only records it) */
            s->settings_bytes != opence_session_settings_size(s)) return 0;
        kind = 17; n = 6; break;
    case OPENCE_REQUEST_LOADED:
        if (s->phase != OPENCE_LOADING || !s->loaded_revision || s->loaded_revision != s->revision) return 0;
        kind = 24; n = 8; break;
    case OPENCE_REQUEST_EXIT:
        if (s->phase != OPENCE_ADMITTED && s->phase != OPENCE_LOBBY) return 0;
        kind = 18; n = 8; break;
    default: return 0;
    }
    if (capacity < n) return 0;
    uint8_t *p = out;
    dce_memset(p, 0, n); put16(p, (n << 4) | 12); p[2] = 1; p[n - 1] = (uint8_t)kind;
    switch (request) {
    case OPENCE_REQUEST_JOIN:
        wide(p + 3, s->machine_name); dce_memcpy(p + 67, s->token, 16); dce_memset(p + 83, '0', 32);
        if (opence_session_delta(s)) { p[n - 3] = (uint8_t)(s->delta_version >> 8); p[n - 2] = (uint8_t)s->delta_version; }   /* the host's network version, big endian, 234 bytes past the first 0x70 (network_rules.h NETWORK_RULES_EPOCH_JOIN_VERSION_AT; the frame's own 3 and last byte around them) */
        break;
    case OPENCE_REQUEST_SETTINGS:
        wide(p + 3, s->machine_name); p[67] = s->machine; break;
    case OPENCE_REQUEST_PLAYER:
        wide(p + 3, s->player_name); p[29] = p[30] = 255; p[31] = s->machine; p[33] = p[34] = 255; break;
    case OPENCE_REQUEST_PRECACHE:
        dce_memcpy(p + 3, opence_settings_map(&s->settings), 128); break;
    case OPENCE_REQUEST_START: put16(p + 3, 1); break;
    default: break;
    }
    s->prepared = (uint8_t)(request + 1); s->prepared_revision = s->revision;
    return n;
}
int opence_session_sent(opence_session_t *s) {
    if (!s || !s->prepared || s->phase >= OPENCE_REJECTED) return 0;
    unsigned request = s->prepared - 1;
    s->prepared = 0;
    /* A settings update while a request was queued cannot bless old content. */
    if (request != OPENCE_REQUEST_JOIN && request != OPENCE_REQUEST_EXIT &&
        s->prepared_revision != s->revision) return 0;
    switch (request) {
    case OPENCE_REQUEST_JOIN: s->phase = OPENCE_JOINING; break;
    case OPENCE_REQUEST_SETTINGS: s->settings_requested = 1; break;
    case OPENCE_REQUEST_PLAYER: s->player_requested = 1; break;
    case OPENCE_REQUEST_PRECACHE:
        if (!s->content_revision || s->content_revision != s->revision ||
            s->settings_bytes != opence_session_settings_size(s)) return 0;
        s->precached = 1; break;
    case OPENCE_REQUEST_START:
        if (s->phase != OPENCE_LOBBY || !s->precached || !s->content_revision ||
            s->content_revision != s->revision || s->settings_bytes != opence_session_settings_size(s)) return 0;
        s->start_requested = 1; break;
    case OPENCE_REQUEST_LOADED: s->phase = OPENCE_LOADED; break;
    case OPENCE_REQUEST_EXIT: opence_session_close(s); break;
    default: return 0;
    }
    return 1;
}

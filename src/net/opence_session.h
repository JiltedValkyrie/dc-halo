/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Native OpenCE v42 session core, linked only by explicit MP_OPENCE=1.
 * Contract: Chupathingy (pin 93e5a61c), source/networking/network_messages.c and
 * network_client_manager.c. DCE's DN protocol remains a separate mode.
 * No sockets, allocation, polling, clocks or automatic readiness live here.
 * The transport must bound its per-frame work and impose connection deadlines.
 */
#ifndef DCE_OPENCE_SESSION_H
#define DCE_OPENCE_SESSION_H

#include <stddef.h>
#include <stdint.h>
#include "opence_players.h"

/* OUR 42 (OPENCE_SESSION_NETWORK_DCE) is the DCE fork's label: the 41 admission layout (350 B join, 13,136 B settings) plus the compact object / state kinds 96..101 of
 * dce_compact.h, what the official servers run. It is NOT Chupathingy's 42 (13,200 B settings, 352 B join with the version word, the 12-byte distributed header with the
 * epoch, boundary kind 96, unit parts bit 6/7): a 42 advertisement WITH Chupathingy's Delta tag is that one (delta_version 42, the transport reads the tag), one without is ours.
 * Write OPENCE_SESSION_NETWORK_DCE wherever the DCE fork is meant; OPENCE_SESSION_NETWORK_VERSION stays only for the directory tool. */
#define OPENCE_SESSION_NETWORK_VERSION 42u   /* the old name: tools/net/configure_directory.py reads this line */
#define OPENCE_SESSION_NETWORK_DCE OPENCE_SESSION_NETWORK_VERSION
/* Chupathingy's Delta layouts 43 and 44 (the newest OpenCE release is 44, build-355: 43's layout and rules, the number alone changed), played by the host's number,
 * broadband only: delta.h:484-534 / network_rules.h:425-500 of the Chupathingy clone (HEAD c9b37282c). Their admission differs from 41's in the join request (352 B, the
 * version word at frame byte 349), the settings record (13,200 B: the last 64 bytes follow the options and the 4 of local data, a build has no use for them), the distributed
 * header (12 B: a checkpoint epoch, boundary kind 96), a unit state's scripted pose (bit 6, 30 B, last) and deck (bit 7, 28 B after the up) parts, and kinds dropped (107, MCC 97..100,
 * 103..106, 78 / 79 / 91 / 94 / 95 as 41). */
#define OPENCE_SESSION_NETWORK_DELTA_FIRST 43u   /* 42 too when the advertisement carries the Delta tag */
#define OPENCE_SESSION_NETWORK_DELTA_NEWEST 44u
#define OPENCE_SESSION_SETTINGS_BYTES_DELTA 13200u
#define OPENCE_SESSION_JOIN_BYTES_DELTA 352u
/* Stock OpenCE's network version: the same admission layout and settings as 42; its host sends the legacy
 * object, state and unit forms (kinds 2/5/6/7) that 42's compact kinds 96..101 are rebuilt into. Broadband only. */
#define OPENCE_SESSION_NETWORK_LEGACY 41u
#define OPENCE_SESSION_FRAME_MAX 4095u
#define OPENCE_SESSION_SETTINGS_BYTES 13136u
#define OPENCE_SESSION_FRAGMENT_BYTES 3584u
#define OPENCE_SESSION_PLAYERS OPENCE_XP_PLAYERS
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
#define OPENCE_SESSION_STORAGE_MAX 7168u /* 32 roster rows: 7,044 B on the SH-4 */
#else
#define OPENCE_SESSION_STORAGE_MAX 6144u /* 16 roster rows (OPENCE_XP_PLAYERS): 5,948 B on a 64-bit host, 5,944 B on the SH-4 (8 rows: 5,420 / 5,416) */
#endif

enum opence_session_phase {
    OPENCE_IDLE, OPENCE_JOINING, OPENCE_ADMITTED, OPENCE_LOBBY,
    OPENCE_LOADING, OPENCE_LOADED, OPENCE_REJECTED, OPENCE_CLOSED, OPENCE_FAILED
};
enum opence_session_error {
    OPENCE_ERROR_NONE, OPENCE_ERROR_FRAME, OPENCE_ERROR_CODEC,
    OPENCE_ERROR_STATE, OPENCE_ERROR_SETTINGS, OPENCE_ERROR_CAPACITY
};
enum opence_session_event_kind {
    OPENCE_EVENT_NONE, OPENCE_EVENT_ACCEPTED, OPENCE_EVENT_REJECTED,
    OPENCE_EVENT_SETTINGS, OPENCE_EVENT_COUNTDOWN, OPENCE_EVENT_BEGIN,
    OPENCE_EVENT_DISTRIBUTED, OPENCE_EVENT_PACKET, OPENCE_EVENT_CLOSED
};
enum opence_session_request {
    OPENCE_REQUEST_JOIN, OPENCE_REQUEST_SETTINGS, OPENCE_REQUEST_PLAYER,
    OPENCE_REQUEST_PRECACHE, OPENCE_REQUEST_START, OPENCE_REQUEST_LOADED,
    OPENCE_REQUEST_EXIT
};
/* The caller must establish all three using real local content, then report
 * completion for the exact settings revision. These are attestations, not
 * checks performed by the wire parser. In particular, native map_version=0
 * is NOT proof that the DCE asset set matches the peer's source map. */
enum opence_content_check {
    OPENCE_CONTENT_MAP_IDENTITY = 1, OPENCE_CONTENT_RULES = 2,
    OPENCE_CONTENT_ASSETS = 4, OPENCE_CONTENT_ALL = 7
};

/* Compact, lossless relevant settings bytes, all still in native little-endian
 * layout: map/version + complete variant/policy; seed, game number and complete
 * variant_options; up to two full player records. Never cast these to structs.
 * The game name is kept as ASCII (C4); machine names and native local-data flags are omitted.
 * The adapter must validate EVERY retained rule before acknowledging readiness.
 */
typedef struct {
    uint8_t map_rules[244]; /* raw settings [0x20, 0x114) */
    uint8_t ending[52];    /* raw settings [13080, 13132) */
    uint8_t players[OPENCE_SESSION_PLAYERS][32];
    uint8_t player_slots[OPENCE_SESSION_PLAYERS];
    uint8_t player_count, reserved;
    char name[16];        /* C4: the host's game name (network_game.name, wchar_t[16] at raw [0, 0x20)) as printable ASCII, '?' past it; 15 characters + NUL */
} opence_settings_t;

typedef struct {
    uint8_t frame[OPENCE_SESSION_FRAME_MAX];
    opence_settings_t settings, pending_settings;
    uint8_t entry[68], machines[16], token[16];
    char machine_name[32], player_name[12];
    uint32_t revision, content_revision, loaded_revision, prepared_revision;
    uint32_t admission_seed;
    uint32_t epoch; /* a Delta host's checkpoint epoch this client took from its last boundary (0: none yet; opence_dist_epoch_strip), stamped on what it sends */
    uint16_t used, frame_size, settings_bytes, machine_count, player_count;
    uint16_t late_join_tick;
    int16_t countdown, rejection_reason;
    uint8_t phase, error, machine, settings_valid, prepared;
    uint8_t settings_requested, player_requested, precached, start_requested;
    uint8_t legacy; /* the host answered at OPENCE_SESSION_NETWORK_LEGACY or a Delta version: it sends the legacy object, state and unit forms (set by the transport from its advertisement) */
    uint8_t delta_version; /* the host is Chupathingy's 42 (tagged) / 43 / 44: that number, else 0 (set by the transport) */
    uint8_t host_tagged; /* the advertisement carried Chupathingy's Delta tag (XPJOIN / XPFAIL rows) */
    uint8_t host_dedicated; /* L4: the host is a dedicated server (no player of its own): bit 0 its advertisement (flag 0x04, version 39 on: Delta peer.md), bit 1 the list's hosting (menu_net); E2: bit 2 = the refused START was told (one XPSTART row), never read as dedicated */
    uint16_t host_version; /* the version word of the advertisement, as it came */
    uint8_t late_settings; /* settings the host sent after the load began (its in-game roster changes), read and left */
    uint8_t last_kind;     /* the last session packet's kind (a failure's, for the XPFAIL row) */
    uint8_t match_over;    /* the host's game over / pregame / postgame exit came: later settings are the next game's */
    uint8_t late_begin;    /* the host began (a game in progress) before this console precached or had its player */
    uint8_t player_cap; /* players this console takes a roster of: OPENCE_XP_MODEM_PLAYERS on a slow line (set by the transport),
                         * 0 = OPENCE_SESSION_PLAYERS */
#if defined(DCE_CHUPATHINGY) && DCE_CHUPATHINGY
    uint16_t network_version; /* per-connection; never inferred from a release label */
#endif
} opence_session_t;

/* Layout selection is admission support, NOT simulation compatibility. Native
 * gameplay/content profiles are v42 (the compact object and state forms, dce_compact.h) and v41 (the legacy forms they are rebuilt into). */
static inline unsigned opence_session_network(const opence_session_t *s) {
    if (s && s->delta_version) return s->delta_version;
#if defined(DCE_CHUPATHINGY) && DCE_CHUPATHINGY
    if (s && (s->network_version == 32 || s->network_version == OPENCE_SESSION_NETWORK_LEGACY)) return s->network_version;
#endif
    return s && s->legacy ? OPENCE_SESSION_NETWORK_LEGACY : OPENCE_SESSION_NETWORK_DCE;
}
/* the host is one of Chupathingy's Delta layouts (43, 44) */
static inline int opence_session_delta(const opence_session_t *s) { return s && s->delta_version != 0; }
/* the host sends the legacy object / state / unit forms (kinds 2 / 5 / 6 / 7): 41 and the Delta layouts; our 42 sends the compact kinds */
static inline int opence_session_legacy_forms(const opence_session_t *s) {
    return s && (s->legacy || s->delta_version);
}
/* E2: the host is a dedicated server: its advertisement (flag 0x04, version 39 on) or the list's hosting says so (host_dedicated bits 0, 1). Chupathingy only (Lead 12-03,
 * networking rule): the settings byte [236] is Chupathingy's cooperative_flags (bits 0, 1), never "dedicated", so it is not read here.
 * A dedicated server starts its own countdown; this console never sends START (packet 17, the player host's START SOONER) to it: OPENCE_REQUEST_START is refused. */
static inline int opence_session_dedicated(const opence_session_t *s) { return s && (s->host_dedicated & 3u); }
extern uint16_t opence_session_failed_kind; /* the last failed packet: kind | phase << 8 | error << 12 (diagnostics) */
static inline unsigned opence_session_player_cap(const opence_session_t *s) {
    return s && s->player_cap && s->player_cap < OPENCE_SESSION_PLAYERS ? s->player_cap : OPENCE_SESSION_PLAYERS;
}
static inline unsigned opence_session_settings_size(const opence_session_t *s) {
    return opence_session_delta(s) ? OPENCE_SESSION_SETTINGS_BYTES_DELTA : opence_session_network(s) == 32 ? 13120u : OPENCE_SESSION_SETTINGS_BYTES;
}
#if defined(DCE_CHUPATHINGY) && DCE_CHUPATHINGY
/* v32: 116-byte framed JOIN, 13120-byte settings; v41: 350/13136.
 * Only these two explicitly audited admission layouts are accepted. */
int opence_session_init_version(opence_session_t *, const char *, const char *,
                               const uint8_t token[16], unsigned version);
#endif

typedef struct {
    unsigned kind, packet_kind;
    const uint8_t *frame; /* valid only until the next feed/reset call */
    size_t size;
} opence_session_event_t;

/* Names are bounded printable ASCII. token must come from a separately
 * correlated, version-checked advertisement. This core does not discover peers.
 * Reset wipes previous tokens/state; supplied token is never printed. */
int opence_session_init(opence_session_t *s, const char *machine_name,
                        const char *player_name, const uint8_t token[16]);
void opence_session_close(opence_session_t *s);

/* Consume at most ONE complete TCP frame. 1=event, 0=partial, -1=sticky failure.
 * Always inspect consumed and impose an outer message/time budget. Distributed
 * and unsupported server gameplay packets are returned explicitly, not decoded
 * or accepted as playable state. Event frame includes its network-order header.
 */
int opence_session_feed(opence_session_t *s, const void *bytes, size_t size,
                        size_t *consumed, opence_session_event_t *event);

/* Produce one bounded reliable request, then retain it in transport storage
 * until every byte is written. Call sent ONLY after the final byte succeeds;
 * call close on transport failure. Partial writes must not be regenerated.
 * No next request may be prepared while one remains pending. sent returning 0
 * means state changed while bytes were queued: close the transport/session and
 * re-evaluate from a fresh admission; already-written bytes cannot be recalled. */
size_t opence_session_prepare(opence_session_t *s, unsigned request,
                              void *out, size_t capacity);
int opence_session_sent(opence_session_t *s);

/* Explicit real-loader events. Neither settings reception nor BEGIN_GAME calls
 * these. A changed settings revision revokes precache/check completion. */
int opence_session_precache_complete(opence_session_t *s, uint32_t revision,
                                     unsigned checks);
int opence_session_load_complete(opence_session_t *s, uint32_t revision);
const char *opence_settings_map(const opence_settings_t *settings);
uint32_t opence_settings_engine(const opence_settings_t *settings);
/* The game engines a native match plays (OpenCE game_engine.h: 1 CTF, 2 Slayer, 3 Oddball, 4 King, 5 Race); every other engine is refused at admission. */
#define OPENCE_ENGINE_NATIVE(e) ((e) >= 1u && (e) <= 5u)
int opence_session_local_player(const opence_session_t *s);

_Static_assert(sizeof(opence_session_t) <= OPENCE_SESSION_STORAGE_MAX,
               "OpenCE session exceeds reserved integration budget");
#endif

/* Source-traced synthetic protocol fixtures, not native peer/gameplay evidence. */
#include "net/opence_session.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned failures, checks;
#define CHECK(x) do { checks++; if (!(x)) { failures++; fprintf(stderr, "line %d: %s\n", __LINE__, #x); } } while (0)
static uint8_t raw[OPENCE_SESSION_SETTINGS_BYTES], wire[OPENCE_SESSION_FRAME_MAX];
static const uint8_t token[16] = {0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
#define MACHINE_AT 276u
#define PLAYER_COUNT_AT (MACHINE_AT + 128u * 68u)
#define PLAYER_AT (PLAYER_COUNT_AT + 2u)
static void be16(uint8_t *p, unsigned n) { p[0] = (uint8_t)(n >> 8); p[1] = (uint8_t)n; }
static void le16(uint8_t *p, unsigned n) { p[0] = (uint8_t)n; p[1] = (uint8_t)(n >> 8); }
static size_t packet(unsigned kind, const void *payload, unsigned size) {
    memset(wire, 0, sizeof wire);
    be16(wire, ((size + 4) << 4) | 12); wire[2] = 1;
    if (size) memcpy(wire + 3, payload, size);
    wire[size + 3] = (uint8_t)kind; return size + 4;
}
static int feed(opence_session_t *s, unsigned kind, const void *p, unsigned n, unsigned event) {
    opence_session_event_t e; size_t consumed, length = packet(kind, p, n);
    int result = opence_session_feed(s, wire, length, &consumed, &e);
    CHECK(consumed == length);
    if (result == 1) CHECK(e.kind == event && e.frame == s->frame && e.size == length);
    return result;
}
static void init(opence_session_t *s) {
    CHECK(opence_session_init(s, "DCE", "Spike", token));
    CHECK(s->phase == OPENCE_IDLE);
}
static void request(opence_session_t *s, unsigned kind, unsigned bytes) {
    CHECK(opence_session_prepare(s, kind, wire, sizeof wire) == bytes);
    CHECK(opence_session_sent(s));
}
static void admit(opence_session_t *s) {
    const uint8_t yes[] = {0x12,0x34,0x56,0x78,0,1};
    init(s); request(s, OPENCE_REQUEST_JOIN, 350);
    CHECK(feed(s, 4, yes, sizeof yes, OPENCE_EVENT_ACCEPTED) == 1);
    CHECK(s->phase == OPENCE_ADMITTED && s->machine == 1 && s->admission_seed == 0x12345678u);
    CHECK(!memcmp(s->token, (uint8_t[16]){0}, 16));
}
static void record(unsigned players) {
    memset(raw, 0, sizeof raw);
    memcpy(raw + 0x24, "levels\\test\\bloodgulch\\bloodgulch", 33);
    const char *slayer = "Slayer";
    for (unsigned i = 0; slayer[i]; i++) raw[0xa4 + i * 2] = (uint8_t)slayer[i];
    raw[0xbc] = 2; raw[0x10d] = 1; raw[0x10e] = 2;
    le16(raw + 0x112, 2);
    for (unsigned i = 0; i < 128; i++) {
        raw[MACHINE_AT + i * 68 + 64] = 255;
        memset(raw + PLAYER_AT + i * 32 + 28, 255, 4);
    }
    raw[MACHINE_AT + 64] = 0; raw[MACHINE_AT + 68 + 64] = 1;
    le16(raw + PLAYER_COUNT_AT, players);
    for (unsigned i = 0; i < players; i++) {
        uint8_t *p = raw + PLAYER_AT + i * 32;
        p[0] = (uint8_t)('A' + i); p[28] = (uint8_t)(i ? 0 : 1); p[29] = 0;
        p[30] = 255; p[31] = (uint8_t)i;
    }
    for (unsigned i = 0; i < 52; i++) raw[13080 + i] = (uint8_t)(i + 1);
}
static size_t fragment(unsigned offset, unsigned n) {
    be16(wire, ((6u + OPENCE_SESSION_FRAGMENT_BYTES + 4u) << 4) | 12);
    wire[2] = 1; be16(wire + 3, OPENCE_SESSION_SETTINGS_BYTES);
    be16(wire + 5, offset); be16(wire + 7, n);
    memset(wire + 9, 0, OPENCE_SESSION_FRAGMENT_BYTES);
    memcpy(wire + 9, raw + offset, n);
    wire[9 + OPENCE_SESSION_FRAGMENT_BYTES] = 6;
    return 10u + OPENCE_SESSION_FRAGMENT_BYTES;
}
static int settings(opence_session_t *s, unsigned slice) {
    for (unsigned at = 0; at < sizeof raw;) {
        unsigned n = sizeof raw - at;
        if (n > slice) n = slice;
        size_t len = fragment(at, n), consumed;
        opence_session_event_t e;
        int result = opence_session_feed(s, wire, len, &consumed, &e);
        CHECK(consumed == len);
        if (result < 0) return result;
        CHECK(result == 1);
        CHECK(e.kind == (at + n == sizeof raw ? OPENCE_EVENT_SETTINGS : OPENCE_EVENT_PACKET));
        at += n;
    }
    return 1;
}
static void lobby(opence_session_t *s, unsigned players) {
    admit(s); request(s, OPENCE_REQUEST_SETTINGS, 69);
    record(players); CHECK(settings(s, OPENCE_SESSION_FRAGMENT_BYTES) == 1);
    CHECK(s->phase == OPENCE_LOBBY && s->revision == 1 && s->settings_valid);
}
static void names_and_requests(void) {
    opence_session_t s; uint8_t out[350], before[350];
    CHECK(sizeof s <= OPENCE_SESSION_STORAGE_MAX); /* 8 roster rows since the N-player roster */
    CHECK(!opence_session_init(&s, "", "Spike", token));
    CHECK(!opence_session_init(&s, "DCE\n", "Spike", token));
    CHECK(!opence_session_init(&s, "DCE", "123456789012", token));
    CHECK(!opence_session_init(&s, "12345678901234567890123456789012", "S", token));
    CHECK(!opence_session_init(&s, "DCE", "S", NULL));
    /* Chupathingy 42 / 43 / 44: the join request is 352 bytes, the host's network version a big endian word at 349..350, the kind byte last (network_rules.h EPOCH_JOIN_REQUEST_EXTRA 236, VERSION_AT 234) */
    for (unsigned v = 42; v <= 44; v++) {
        uint8_t big[352];
        init(&s); s.delta_version = (uint8_t)v; s.legacy = 1;
        CHECK(opence_session_settings_size(&s) == 13200u && opence_session_network(&s) == v);
        CHECK(!opence_session_prepare(&s, OPENCE_REQUEST_JOIN, big, sizeof big - 1));
        CHECK(opence_session_prepare(&s, OPENCE_REQUEST_JOIN, big, sizeof big) == 352);
        CHECK(!memcmp(big, (uint8_t[]){0x16,0x0c,1,0,'D',0,'C',0,'E'}, 9) && !memcmp(big + 67, token, 16));
        for (unsigned i = 83; i < 115; i++) CHECK(big[i] == '0');
        for (unsigned i = 115; i < 349; i++) CHECK(!big[i]);
        CHECK(big[349] == 0 && big[350] == v && big[351] == 12);
    }
    init(&s); CHECK(opence_session_settings_size(&s) == 13136u && opence_session_network(&s) == OPENCE_SESSION_NETWORK_DCE);   /* the DCE fork keeps its own */
    init(&s); memset(out, 0x5a, sizeof out); memcpy(before, out, sizeof out);
    CHECK(!opence_session_prepare(&s, OPENCE_REQUEST_JOIN, out, sizeof out - 1));
    CHECK(!memcmp(out, before, sizeof out) && !s.prepared);
    CHECK(opence_session_prepare(&s, OPENCE_REQUEST_JOIN, out, sizeof out) == 350);
    CHECK(!memcmp(out, (uint8_t[]){0x15,0xec,1,0,'D',0,'C',0,'E'}, 9));
    CHECK(!memcmp(out + 67, token, 16));
    for (unsigned i = 83; i < 115; i++) CHECK(out[i] == '0');
    for (unsigned i = 115; i < 349; i++) CHECK(!out[i]);
    CHECK(out[349] == 12 && s.phase == OPENCE_IDLE);
    CHECK(!opence_session_prepare(&s, OPENCE_REQUEST_JOIN, wire, sizeof wire));
    CHECK(opence_session_sent(&s) && s.phase == OPENCE_JOINING);
    CHECK(!opence_session_sent(&s));
    const uint8_t rejection[] = {0,2};
    CHECK(feed(&s, 5, rejection, 2, OPENCE_EVENT_REJECTED) == 1);
    CHECK(s.phase == OPENCE_REJECTED && s.rejection_reason == 2);
    CHECK(!opence_session_prepare(&s, OPENCE_REQUEST_JOIN, out, sizeof out));
    opence_session_close(&s);
    CHECK(s.phase == OPENCE_CLOSED && !memcmp(s.token, (uint8_t[16]){0}, 16));
}
static void stream_boundaries(void) {
    opence_session_t s; opence_session_event_t e; size_t used;
    const uint8_t accepted[] = {0,0,0,7,0,1};
    for (unsigned split = 1; split < 10; split++) {
        init(&s); request(&s, OPENCE_REQUEST_JOIN, 350); size_t n = packet(4, accepted, 6);
        CHECK(opence_session_feed(&s, wire, split, &used, &e) == 0 && used == split);
        CHECK(opence_session_feed(&s, wire + split, n - split, &used, &e) == 1 && used == n - split);
        CHECK(e.kind == OPENCE_EVENT_ACCEPTED && s.admission_seed == 7);
    }
    init(&s); request(&s, OPENCE_REQUEST_JOIN, 350); packet(4, accepted, 6);
    for (unsigned i = 0; i < 10; i++) CHECK(opence_session_feed(&s, wire + i, 1, &used, &e) == (i == 9) && used == 1);
    lobby(&s, 1);
    uint8_t both[] = {0,0x6c,1,0,3,7, 0,0x6c,1,0,2,7};
    CHECK(opence_session_feed(&s, both, sizeof both, &used, &e) == 1 && used == 6 && s.countdown == 3);
    CHECK(opence_session_feed(&s, both + 6, 6, &used, &e) == 1 && used == 6 && s.countdown == 2);
    uint8_t data[] = {0,0x88,99,1,0,0,0,0};
    CHECK(opence_session_feed(&s, data, sizeof data, &used, &e) == 1 && e.kind == OPENCE_EVENT_DISTRIBUTED);
    CHECK(!memcmp(e.frame, data, sizeof data));
    CHECK(opence_session_feed(&s, NULL, 0, &used, &e) == 0 && !used);
    memset(wire, 0xa5, sizeof wire); be16(wire, (OPENCE_SESSION_FRAME_MAX << 4) | 8);
    CHECK(opence_session_feed(&s, wire, sizeof wire - 1, &used, &e) == 0 && used == sizeof wire - 1);
    CHECK(opence_session_feed(&s, wire + sizeof wire - 1, 1, &used, &e) == 1 && used == 1);
    CHECK(e.kind == OPENCE_EVENT_DISTRIBUTED && e.size == OPENCE_SESSION_FRAME_MAX);
}
static void invalid_frames(void) {
    const uint8_t bad[][4] = {{0,0x3c,1,4},{0,0x4d,1,4},{0,0x44,1,4},{0,0x4c,2,4},
                              {0,0x4c,1,35},{0,0x4c,1,12},{0,0x48,0,0}};
    for (unsigned i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        opence_session_t s; opence_session_event_t e; size_t used;
        init(&s); request(&s, OPENCE_REQUEST_JOIN, 350);
        CHECK(opence_session_feed(&s, bad[i], 4, &used, &e) == -1 && s.phase == OPENCE_FAILED);
        CHECK(opence_session_feed(&s, bad[i], 4, &used, &e) == -1 && !used);
    }
    opence_session_t s;
    const uint8_t accepted[] = {0,0,0,1,0,1};
    init(&s); CHECK(feed(&s, 4, accepted, 6, 0) == -1);
    admit(&s); CHECK(feed(&s, 4, accepted, 6, 0) == -1);
    /* #73 S3-19/20: a refuse after accept keeps its reason; a countdown may come before the settings */
    const uint8_t late[] = {0,3}, count[] = {0,5};
    admit(&s); CHECK(feed(&s, 7, count, 2, OPENCE_EVENT_COUNTDOWN) == 1 && s.countdown == 5 && s.phase == OPENCE_ADMITTED);
    CHECK(feed(&s, 5, late, 2, OPENCE_EVENT_REJECTED) == 1 && s.phase == OPENCE_REJECTED && s.rejection_reason == 3);
    lobby(&s, 1); CHECK(feed(&s, 5, late, 2, OPENCE_EVENT_REJECTED) == 1 && s.phase == OPENCE_REJECTED && s.rejection_reason == 3);
    /* C14 (Lead 2026-12-03, Chupathingy only): a 7 outside pregame is ignored in every phase it can reach (JOINING here, LOADING / LOADED in delta_lobby_flow; REJECTED / CLOSED read no frame), any size; a wrong size in pregame still fails */
    init(&s); request(&s, OPENCE_REQUEST_JOIN, 350); CHECK(feed(&s, 7, count, 2, OPENCE_EVENT_PACKET) == 1 && s.phase == OPENCE_JOINING && s.countdown != 5);
    CHECK(feed(&s, 7, count, 1, OPENCE_EVENT_PACKET) == 1 && s.phase == OPENCE_JOINING);
    admit(&s); CHECK(feed(&s, 7, count, 1, 0) == -1);
}
static void compact_settings(void) {
    opence_session_t s;
    lobby(&s, 2);
    CHECK(s.settings.player_count == 2 && opence_session_local_player(&s) == 0);
    CHECK(!strcmp(opence_settings_map(&s.settings), "levels\\test\\bloodgulch\\bloodgulch"));
    CHECK(opence_settings_engine(&s.settings) == 2);
    CHECK(!memcmp(s.settings.map_rules, raw + 32, 244));
    CHECK(!s.settings.name[0]);   /* C4: a record with no name: none */
    CHECK(!memcmp(s.settings.ending, raw + 13080, 52));
    CHECK(!memcmp(s.settings.players[1], raw + PLAYER_AT + 32, 32));
    /* Deliberately split every roster/header boundary differently from native
     * 3584-byte chunks; compact output must be identical. */
    opence_settings_t expected = s.settings;
    CHECK(settings(&s, 127) == 1 && !memcmp(&expected, &s.settings, sizeof expected));
    CHECK(settings(&s, 3583) == 1 && !memcmp(&expected, &s.settings, sizeof expected));
    CHECK(s.revision == 1);
    /* Offset-zero restart is native behaviour; old committed settings remain
     * visible until the complete replacement passes every roster check. */
    size_t n = fragment(0, 3584), used; opence_session_event_t e;
    CHECK(opence_session_feed(&s, wire, n, &used, &e) == 1 && !s.content_revision);
    CHECK(settings(&s, 3584) == 1 && s.revision == 1);
    {   /* C4: the game name, wide to ASCII: 'Chupa', a wide character past ASCII '?', 15 characters at most */
        opence_session_t n; admit(&n); request(&n, OPENCE_REQUEST_SETTINGS, 69); record(2);
        const char *w = "Chupa X CE 12345678";
        for (unsigned i = 0; i < 16; i++) raw[i * 2] = (uint8_t)w[i];
        raw[1 * 2 + 1] = 0x26; raw[15 * 2] = 0;   /* 'h' becomes U+2668; the 16th is the NUL */
        CHECK(settings(&n, OPENCE_SESSION_FRAGMENT_BYTES) == 1 && n.settings_valid);
        CHECK(!strcmp(n.settings.name, "C?upa X CE 1234"));
    }
}
/* A game in progress: BEGIN comes in the lobby before this console precached; the load runs (late begin), the settings that
 * add its player still apply, the content check completes in LOADING and the load completes. Before: STATE, the session failed
 * (Flycast 11-10, "SPC joined / SPC left" in one second). */
static void late_begin(void) {
    opence_session_t s; lobby(&s, 1);
    const uint8_t begin[] = {0x01,0x02};
    CHECK(!s.precached && feed(&s, 8, begin, 2, OPENCE_EVENT_BEGIN) == 1);
    CHECK(s.phase == OPENCE_LOADING && s.late_begin && s.late_join_tick == 0x0102);
    uint32_t before = s.revision; record(2); raw[PLAYER_AT + 64 + 29] = 1; raw[0x10e] = 3;
    CHECK(settings(&s, 3584) == 1 && s.phase == OPENCE_LOADING && s.revision != before);   /* applies: the load is not done */
    CHECK(opence_session_precache_complete(&s, s.revision, OPENCE_CONTENT_ALL) && s.precached);
    CHECK(opence_session_load_complete(&s, s.revision));
    uint8_t out[16];
    CHECK(opence_session_prepare(&s, OPENCE_REQUEST_LOADED, out, sizeof out) == 8 && opence_session_sent(&s) && s.phase == OPENCE_LOADED);
    /* once loaded, settings are the running match's again: read and left */
    uint32_t loaded = s.revision; record(1);
    for (unsigned at = 0; at < sizeof raw; at += 3584) {
        const unsigned n = sizeof raw - at > 3584 ? 3584 : (unsigned)(sizeof raw - at);
        size_t len = fragment(at, n), consumed; opence_session_event_t e;
        CHECK(opence_session_feed(&s, wire, len, &consumed, &e) == 1 && e.kind != OPENCE_EVENT_SETTINGS);
    }
    CHECK(s.phase == OPENCE_LOADED && s.revision == loaded);
    /* a BEGIN outside the lobby still fails */
    opence_session_t t; lobby(&t, 1); t.phase = OPENCE_ADMITTED; CHECK(feed(&t, 8, begin, 2, OPENCE_EVENT_BEGIN) == -1);
}
/* Broadband (no cap set: OPENCE_SESSION_PLAYERS): the same three-player record is taken. */
static void broadband_roster(void) {
    opence_session_t s; lobby(&s, 1);
    record(3); raw[PLAYER_AT + 64 + 29] = 1; raw[0x10e] = 3;
    CHECK(settings(&s, 3584) == 1 && s.settings.player_count == 3 && opence_session_player_cap(&s) == OPENCE_SESSION_PLAYERS);
}
static void invalid_settings(void) {
    for (unsigned bad = 0; bad < 12; bad++) {
        opence_session_t s; lobby(&s, 1);
        opence_settings_t before = s.settings;
        record(1);
        switch (bad) {
        case 0: le16(raw + 0x112, 1); break;
        case 1: raw[MACHINE_AT + 68 + 64] = 0; break;
        case 2: raw[MACHINE_AT + 68 + 64] = 2; break;
        case 3: le16(raw + PLAYER_COUNT_AT, 2); break;
        case 4: raw[PLAYER_AT + 31] = 2; break;
        case 5: raw[PLAYER_AT + 28] = 2; break;
        case 6: raw[PLAYER_AT + 29] = 4; break;
        case 7: memset(raw + 0x24, 'x', 128); break;
        case 8: memset(raw + PLAYER_AT, 'x', 24); break;
        case 9: raw[0x10d] = 3; break;
        case 10: raw[PLAYER_AT + 29] = 1; break;
        case 11: record(3); raw[PLAYER_AT + 64 + 29] = 1; raw[0x10e] = 3;
            s.player_cap = OPENCE_XP_MODEM_PLAYERS; break;   /* a third player on a modem's session (2 players) */
        }
        CHECK(settings(&s, 3584) == -1 && s.phase == OPENCE_FAILED);
        CHECK(s.revision == 1 && !memcmp(&before, &s.settings, sizeof before));
    }
    opence_session_t s; admit(&s); record(1);
    size_t n = fragment(3584, 3584), used; opence_session_event_t e;
    CHECK(opence_session_feed(&s, wire, n, &used, &e) == -1);
    admit(&s); n = fragment(0, 3584); be16(wire + 3, 13135);
    CHECK(opence_session_feed(&s, wire, n, &used, &e) == -1);
    admit(&s); n = fragment(0, 3584); be16(wire + 7, 3585);
    CHECK(opence_session_feed(&s, wire, n, &used, &e) == -1);
}
static void real_loader_barrier(void) {
    opence_session_t s; uint8_t out[350];
    lobby(&s, 0); request(&s, OPENCE_REQUEST_PLAYER, 36);
    CHECK(!opence_session_precache_complete(&s, s.revision, OPENCE_CONTENT_ALL));
    record(1); CHECK(settings(&s, 3584) == 1);
    CHECK(!opence_session_prepare(&s, OPENCE_REQUEST_PRECACHE, out, sizeof out));
    CHECK(!opence_session_prepare(&s, OPENCE_REQUEST_START, out, sizeof out));
    CHECK(!opence_session_load_complete(&s, s.revision));
    CHECK(!opence_session_precache_complete(&s, s.revision - 1, OPENCE_CONTENT_ALL));
    CHECK(!opence_session_precache_complete(&s, s.revision, OPENCE_CONTENT_ASSETS));
    CHECK(opence_session_precache_complete(&s, s.revision, OPENCE_CONTENT_ALL));
    CHECK(opence_session_prepare(&s, OPENCE_REQUEST_PRECACHE, out, sizeof out) == 260);
    CHECK(!s.precached && !memcmp(out + 3, opence_settings_map(&s.settings), 128));
    CHECK(opence_session_sent(&s) && s.precached);
    request(&s, OPENCE_REQUEST_START, 6);
    /* The real native run repeats the same roster after accepting readiness.
     * It must not demand another load/check cycle or lose its start request. */
    uint32_t revision = s.revision;
    size_t fragment_n = fragment(0, 3584), used; opence_session_event_t event;
    CHECK(opence_session_feed(&s, wire, fragment_n, &used, &event) == 1);
    CHECK(!opence_session_precache_complete(&s, revision, OPENCE_CONTENT_ALL));
    CHECK(settings(&s, 3584) == 1 && s.revision == revision && s.precached && s.start_requested);
    const uint8_t begin[] = {0x12,0x34};
    CHECK(feed(&s, 8, begin, 2, OPENCE_EVENT_BEGIN) == 1);
    CHECK(s.phase == OPENCE_LOADING && s.late_join_tick == 0x1234);
    CHECK(!opence_session_prepare(&s, OPENCE_REQUEST_LOADED, out, sizeof out));
    CHECK(!opence_session_load_complete(&s, s.revision + 1));
    CHECK(opence_session_load_complete(&s, s.revision));
    CHECK(opence_session_prepare(&s, OPENCE_REQUEST_LOADED, out, sizeof out) == 8);
    CHECK(!memcmp(out, (uint8_t[]){0,0x8c,1,0,0,0,0,24}, 8));
    CHECK(s.phase == OPENCE_LOADING && opence_session_sent(&s) && s.phase == OPENCE_LOADED);
    /* A player joins or leaves the running match: the host sends the whole roster again. Read and checked, left (the match keeps
     * the settings it loaded with, the in-game messages carry the change); the session stays LOADED (was: failed, STATE). */
    {   opence_session_t during = s; opence_settings_t kept = s.settings; record(2); raw[PLAYER_AT + 64 + 29] = 1; raw[0x10e] = 3;
        for (unsigned at = 0; at < sizeof raw; at += 3584) {
            const unsigned n = sizeof raw - at > 3584 ? 3584 : (unsigned)(sizeof raw - at);
            size_t len = fragment(at, n), consumed; opence_session_event_t e;
            CHECK(opence_session_feed(&during, wire, len, &consumed, &e) == 1 && consumed == len && e.kind != OPENCE_EVENT_SETTINGS);
        }
        CHECK(during.phase == OPENCE_LOADED && during.error == OPENCE_ERROR_NONE);
        CHECK(during.late_settings == 1 && !memcmp(&during.settings, &kept, sizeof kept) && during.revision == s.revision); record(1); }
    /* F-XP-POSTGAME-EXIT (hardware 11-09): the host's next game while the console shows the report. GAME_OVER (23) and SWITCH_TO_PREGAME (30)
     * pass as opaque packets; the next game's settings are refused (STATE): this client does not take the next round, so the transport ends
     * SESSION. opence_lobby.c treats that end as orderly once the match is decided. */
    CHECK(feed(&s, 23, NULL, 0, OPENCE_EVENT_PACKET) == 1 && s.phase == OPENCE_LOADED);
    CHECK(feed(&s, 30, NULL, 0, OPENCE_EVENT_PACKET) == 1 && s.phase == OPENCE_LOADED);
    {
        opence_session_t next = s; record(1); size_t next_n = fragment(0, 3584);
        CHECK(opence_session_feed(&next, wire, next_n, &used, &event) == -1 && next.phase == OPENCE_FAILED && next.error == OPENCE_ERROR_STATE);
    }
    /* No first snapshot, movement, combat or playable flag is fabricated. */
    opence_session_close(&s);
    /* nothing precached: a host whose game runs (a late begin, late_begin() below), not a failure; nothing is marked loaded */
    lobby(&s, 1); CHECK(feed(&s, 8, begin, 2, OPENCE_EVENT_BEGIN) == 1 && s.late_begin && s.phase == OPENCE_LOADING && !s.loaded_revision);
    lobby(&s, 1); CHECK(opence_session_precache_complete(&s, 1, OPENCE_CONTENT_ALL));
    CHECK(opence_session_prepare(&s, OPENCE_REQUEST_PRECACHE, out, sizeof out) == 260);
    record(1); raw[0xa4] = 'X'; CHECK(settings(&s, 3584) == 1);
    CHECK(!opence_session_sent(&s) && !s.precached && !s.content_revision);
    CHECK(!opence_session_precache_complete(&s, 1, OPENCE_CONTENT_ALL));
    /* A queued START cannot complete against an unfinished replacement record,
     * even though the committed revision has not changed yet. Transport must
     * close after sent=0: bytes already written cannot be recalled. */
    lobby(&s, 1); CHECK(opence_session_precache_complete(&s, 1, OPENCE_CONTENT_ALL));
    request(&s, OPENCE_REQUEST_PRECACHE, 260);
    CHECK(opence_session_prepare(&s, OPENCE_REQUEST_START, out, sizeof out) == 6);
    record(1); raw[0xa4] = 'X'; fragment_n = fragment(0, 3584);
    CHECK(opence_session_feed(&s, wire, fragment_n, &used, &event) == 1 && s.revision == 1);
    CHECK(!opence_session_sent(&s) && !s.start_requested);
    opence_session_close(&s); CHECK(s.phase == OPENCE_CLOSED);
    for (unsigned acked = 0; acked < 2; acked++) {
        lobby(&s, 1); CHECK(opence_session_precache_complete(&s, 1, OPENCE_CONTENT_ALL));
        if (acked) request(&s, OPENCE_REQUEST_PRECACHE, 260);
        record(1); fragment_n = fragment(0, 3584);
        CHECK(opence_session_feed(&s, wire, fragment_n, &used, &event) == 1);
        CHECK(!opence_session_prepare(&s, OPENCE_REQUEST_PRECACHE, out, sizeof out));
        CHECK(!opence_session_prepare(&s, OPENCE_REQUEST_START, out, sizeof out));
        CHECK(feed(&s, 8, begin, 2, 0) == -1 && s.phase == OPENCE_FAILED);
    }
}
static void print_hex(const char *name, const uint8_t *p, size_t n) {
    printf("%s ", name); for (size_t i = 0; i < n; i++) printf("%02x", p[i]); putchar('\n');
}
static void vectors(void) {
    opence_session_t s; uint8_t out[350]; size_t n;
    init(&s); n = opence_session_prepare(&s, OPENCE_REQUEST_JOIN, out, sizeof out); print_hex("join", out, n);
    admit(&s); n = opence_session_prepare(&s, OPENCE_REQUEST_SETTINGS, out, sizeof out); print_hex("settings", out, n);
    lobby(&s, 0); n = opence_session_prepare(&s, OPENCE_REQUEST_PLAYER, out, sizeof out); print_hex("player", out, n);
    lobby(&s, 1); CHECK(opence_session_precache_complete(&s, 1, OPENCE_CONTENT_ALL));
    n = opence_session_prepare(&s, OPENCE_REQUEST_PRECACHE, out, sizeof out); print_hex("precache", out, n); CHECK(opence_session_sent(&s));
    n = opence_session_prepare(&s, OPENCE_REQUEST_START, out, sizeof out); print_hex("start", out, n); CHECK(opence_session_sent(&s));
    uint8_t begin[2] = {0,0}; CHECK(feed(&s, 8, begin, 2, OPENCE_EVENT_BEGIN) == 1);
    CHECK(opence_session_load_complete(&s, 1)); n = opence_session_prepare(&s, OPENCE_REQUEST_LOADED, out, sizeof out); print_hex("loaded", out, n);
}
/* #503 oracle (OpenCE networking/network_server_manager.c at 899219cc): the server starts at countdown 0 only when every joined machine with a player
 * has its precached bit (:5202-5244, have_all_machines_have_precached; the bit is set by message 19 with the exact map name, :2153-2162, and CLEARED
 * for every machine whenever the server sets its map, :3805-3820). A stock client repeats 19 every second (network_client_manager.c:2748-2757).
 * Pinned here for OUR client: a changed settings payload (a roster change) revokes precached and the content check, so a fresh 19 must be
 * preparable at the NEW revision (a 19 stamped with the old revision proves nothing to the server); an identical repeat keeps it. */
static void precache_after_roster_change(void) {
    opence_session_t s; uint8_t out[350];
    lobby(&s, 1);
    const uint32_t r1 = s.revision;
    CHECK(opence_session_precache_complete(&s, r1, OPENCE_CONTENT_ALL));
    CHECK(opence_session_prepare(&s, OPENCE_REQUEST_PRECACHE, out, sizeof out) == 260 && opence_session_sent(&s) && s.precached);
    /* the same settings again: no new revision, still precached, no second 19 (ours sends one; OpenCE's client repeats it each second) */
    CHECK(settings(&s, 3584) == 1 && s.revision == r1 && s.precached);
    CHECK(!opence_session_prepare(&s, OPENCE_REQUEST_PRECACHE, out, sizeof out));
    /* a second player joins: the host sends new settings, the revision bumps, precached and the content check are revoked */
    record(2); CHECK(settings(&s, 3584) == 1);
    CHECK(s.revision == r1 + 1 && !s.precached && !s.content_revision);
    CHECK(!opence_session_prepare(&s, OPENCE_REQUEST_PRECACHE, out, sizeof out));   /* no check at the new revision yet: nothing to send */
    CHECK(!opence_session_precache_complete(&s, r1, OPENCE_CONTENT_ALL));            /* the old revision cannot bless the new settings */
    CHECK(opence_session_precache_complete(&s, s.revision, OPENCE_CONTENT_ALL));
    CHECK(opence_session_prepare(&s, OPENCE_REQUEST_PRECACHE, out, sizeof out) == 260 && !memcmp(out + 3, opence_settings_map(&s.settings), 128));
    CHECK(opence_session_sent(&s) && s.precached);
    /* the player leaves again: the same cycle, a third 19 at revision r1 + 2 */
    record(1); CHECK(settings(&s, 3584) == 1);
    CHECK(s.revision == r1 + 2 && !s.precached);
    CHECK(opence_session_precache_complete(&s, s.revision, OPENCE_CONTENT_ALL));
    CHECK(opence_session_prepare(&s, OPENCE_REQUEST_PRECACHE, out, sizeof out) == 260 && opence_session_sent(&s) && s.precached);
}
int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "--vectors")) vectors();
    else {
        names_and_requests(); stream_boundaries(); invalid_frames(); compact_settings(); invalid_settings(); broadband_roster(); late_begin(); real_loader_barrier(); precache_after_roster_change();
        printf("opence_session: %u failures; %u assertions; session %zu B, settings %zu B\n",
               failures, checks, sizeof(opence_session_t), sizeof(opence_settings_t));
    }
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}

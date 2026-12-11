#include "net/opence_content.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); ++failures; } } while (0)
typedef struct { uint8_t *bytes; size_t size, maximum_read; int fail; } source_t;
static int read_at(void *ctx, uint32_t off, void *out, size_t n) {
    source_t *s = ctx;
    if (n > s->maximum_read) s->maximum_read = n;
    if (s->fail || off > s->size || n > s->size - off) return 0;
    memcpy(out, s->bytes + off, n); return 1;
}
static uint8_t *file(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    if (fseek(f, 0, SEEK_END)) { fclose(f); return NULL; }
    long n = ftell(f); if (n < 0 || fseek(f, 0, SEEK_SET)) { fclose(f); return NULL; }
    uint8_t *p = malloc((size_t)n);
    if (!p || fread(p, 1, (size_t)n, f) != (size_t)n) { free(p); fclose(f); return NULL; }
    fclose(f); *size = (size_t)n; return p;
}
static opence_session_t session(const uint8_t *native) {
    opence_session_t s; memset(&s, 0, sizeof(s));
    s.phase = OPENCE_LOBBY; s.revision = 1; s.admission_seed = 47; s.machine = 1;
    s.settings_valid = 1; s.settings_bytes = OPENCE_SESSION_SETTINGS_BYTES; s.player_count = 2;
    memcpy(s.settings.map_rules + 4, "levels\\test\\bloodgulch\\bloodgulch", 33);
    memcpy(s.settings.map_rules + 132, native, 104);
    memcpy(s.settings.ending + 8, native + 104, 44);
    s.settings.map_rules[238] = 2; s.settings.map_rules[242] = 2;
    s.settings.player_count = 2;
    s.settings.player_slots[0] = 3; s.settings.player_slots[1] = 7;
    s.settings.players[0][31] = 3; s.settings.players[1][31] = 7;
    s.settings.players[0][28] = 0; s.settings.players[1][28] = 1;
    s.player_cap = OPENCE_XP_MODEM_PLAYERS; /* a modem's session: the exact contract, two players */
    return s;
}
/* F-XP-SHORT-SLAYER. Compact rule bytes: map_rules[156 + 24] respawn_time s32, [156 + 40]
 * score_to_win s32, ending[8] time_limit s16. The quick bytes come from the real OpenCE builder. */
#define RESPAWN_AT 180u
#define SCORE_AT 196u
static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static void set3(opence_session_t *s, uint32_t respawn, uint32_t score, uint16_t minutes) {
    put32(s->settings.map_rules + RESPAWN_AT, respawn); put32(s->settings.map_rules + SCORE_AT, score);
    s->settings.ending[8] = (uint8_t)minutes; s->settings.ending[9] = (uint8_t)(minutes >> 8);
}
static int rules(const opence_session_t *s, unsigned profile) {
    opence_profile_t p; return opence_content_profile(s, profile, OPENCE_CAP_ALL, &p);
}
static int short_slayer_checks(const uint8_t *stock_native, const uint8_t *quick_native, uint8_t *raw, size_t sn) {
    source_t source = {raw, sn, 0, 0};
    opence_content_t v; uint8_t scratch[128], hashes[96]; memcpy(hashes, raw + 32, 96);
    CHECK(opence_content_open(&v, read_at, &source, (uint32_t)sn, hashes, scratch));
    unsigned differing = 0;
    for (unsigned i = 0; i < 148; ++i) differing += stock_native[i] != quick_native[i];
    CHECK(differing == 3);   /* respawn_time, score_to_win, time_limit and nothing else */
    opence_session_t stock = session(stock_native), s = session(quick_native), original = s;
    opence_profile_t p;
    CHECK(rules(&stock, OPENCE_PROFILE_SLAYER) == 0);
    CHECK(rules(&s, OPENCE_PROFILE_SLAYER) == 0);
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == 0 && p.required == OPENCE_CAP_ALL && !p.missing);
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CONTENT_GAME_CAPABILITIES, &p) == OPENCE_CONTENT_MISSING_CAPABILITY);
    CHECK(memcmp(&s, &original, sizeof(s)) == 0);   /* a check never edits the session */
    /* Whole presets only. The three values are each exact, jointly. */
    static const struct { uint32_t respawn, score; uint16_t minutes; int ok; } cases[] = {
        {90, 10, 5, 1}, {0, 15, 0, 1},                                  /* quick; stock */
        {90, 15, 0, 0}, {0, 10, 0, 0}, {0, 15, 5, 0},                   /* one of three */
        {90, 10, 0, 0}, {90, 15, 5, 0}, {0, 10, 5, 0},                  /* two of three */
        {90, 10, 6, 0}, {90, 10, 4, 0}, {91, 10, 5, 0}, {89, 10, 5, 0}, /* off by one */
        {90, 11, 5, 0}, {90, 9, 5, 0}, {60, 10, 5, 0}, {150, 10, 5, 0}, {90, 0, 5, 0}, {90, 10, 60, 0},
        {90 | 0x100u, 10, 5, 0}, {90 | 0x10000u, 10, 5, 0}, {90 | 0x01000000u, 10, 5, 0}, {90u | 0x80000000u, 10, 5, 0},
        {90, 10 | 0x100u, 5, 0}, {90, 10 | 0x10000u, 5, 0}, {90, 10 | 0x01000000u, 5, 0}, {90, 10u | 0x80000000u, 5, 0},
        {90, 10, 5 | 0x100u, 0}, {90, 10, 5 | 0x8000u, 0}, {90, 10, 0xffffu, 0},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        opence_session_t t = s; set3(&t, cases[i].respawn, cases[i].score, cases[i].minutes);
        if (rules(&t, OPENCE_PROFILE_SLAYER) != (cases[i].ok ? 0 : OPENCE_CONTENT_BAD_RULES)) {
            fprintf(stderr, "short case %u (%u,%u,%u)\n", i, cases[i].respawn, cases[i].score, cases[i].minutes); ++failures;
        }
    }
    /* Every other rule byte, including the reserved ones, still matters on a quick record. */
    for (unsigned i = 156; i < 236; ++i) {
        s.settings.map_rules[i] ^= 1;
        CHECK(rules(&s, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);
        s.settings.map_rules[i] ^= 1;
    }
    for (unsigned i = 8; i < 52; ++i) {
        s.settings.ending[i] ^= 1;
        CHECK(rules(&s, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);
        s.settings.ending[i] ^= 1;
    }
    CHECK(rules(&s, OPENCE_PROFILE_SLAYER) == 0 && !memcmp(&s, &original, sizeof(s)));
    /* Roster, host flags, map and state checks are untouched. */
    {
        opence_session_t t = s; t.settings.players[1][29] = 1;
        CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_ROSTER);
        t = s; t.settings.player_slots[1] = t.settings.player_slots[0];
        CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_ROSTER);
        t = s; t.settings.player_count = 1;
        CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_ROSTER);
        /* L4 (#495; Chupathingy LOBBY rules): alone on a DEDICATED host is a game (min 1); a PLAYER host listing only itself (not this console) stays refused (min 2) */
        {   unsigned me = 0; while (me < 2 && t.settings.players[me][28] != t.machine) me++;
            CHECK(me < 2);
            opence_session_t a = s; a.settings.player_count = 1; a.player_count = 1;
            memcpy(a.settings.players[0], s.settings.players[me], 32); a.settings.player_slots[0] = s.settings.player_slots[me];
            CHECK(opence_content_min_players(&a) == 2);
            CHECK(rules(&a, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_ROSTER);          /* player host: you alone */
            a.host_dedicated = 1; CHECK(opence_content_min_players(&a) == 1);
            CHECK(rules(&a, OPENCE_PROFILE_SLAYER) == 0);                                   /* dedicated (advertisement 0x04): you alone starts */
            a.host_dedicated = 2; CHECK(rules(&a, OPENCE_PROFILE_SLAYER) == 0);             /* dedicated (the list's hosting) */
            opence_session_t h = s; h.settings.player_count = 1; h.player_count = 1; h.host_dedicated = 0;
            memcpy(h.settings.players[0], s.settings.players[1 - me], 32); h.settings.player_slots[0] = s.settings.player_slots[1 - me];
            CHECK(rules(&h, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_ROSTER);           /* player host, only the host listed */
            h.host_dedicated = 1; CHECK(rules(&h, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_ROSTER);   /* never without this console */
        }
        t = s; t.settings.map_rules[236] = 5;
        CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);
        t = s; t.settings.map_rules[238] = 129;
        CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);
        /* #503 (b33 logs: "details=0 profile=3" on Lamb's pinned v41 server, b32 loaded the same match): settings [236] by host kind.
         * OpenCE's own dedicated server sets cooperative_flags value 4 (network_game_manager.h:56 _network_game_cooperative_dedicated_bit = 2;
         * OpenCE port/linux/game/server_director.c:518-519), so a stock v41 / untagged v42 host sends [236] = 4 and must be taken.
         * Chupathingy's Delta layouts (42 tagged, 43, 44) use [236] as cooperative_flags bits 0, 1 only: 4 stays refused there. 8 is refused on both. */
        for (unsigned kind = 0; kind < 2; ++kind) {
            static const uint8_t flags_taken[] = {0, 1, 2, 3};
            t = s; if (kind) { t.delta_version = 44; t.legacy = 1; t.settings_bytes = OPENCE_SESSION_SETTINGS_BYTES_DELTA; }
            for (unsigned i = 0; i < sizeof flags_taken; ++i) {
                opence_session_t u = t; u.settings.map_rules[236] = flags_taken[i];
                CHECK(rules(&u, OPENCE_PROFILE_SLAYER) == 0);   /* cooperative_flags 0..3 (no player collisions, no ally damage): taken on every kind */
            }
            opence_session_t four = t; four.settings.map_rules[236] = 4;
            CHECK(rules(&four, OPENCE_PROFILE_SLAYER) == (kind ? OPENCE_CONTENT_BAD_RULES : 0));   /* 4: OpenCE's dedicated marker, taken on stock / DCE hosts, refused on Delta */
            opence_session_t eight = t; eight.settings.map_rules[236] = 8;
            CHECK(rules(&eight, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);   /* 8: refused on both */
            opence_session_t twelve = t; twelve.settings.map_rules[236] = 12;
            CHECK(rules(&twelve, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);  /* 4 | 8 */
            if (!kind) {   /* the stock dedicated host's machine is the extra one: 3 machines for 2 players is fine with [236] = 4 as with the advertisement */
                opence_session_t d = t; d.settings.map_rules[236] = 4; d.host_dedicated = 1;
                CHECK(rules(&d, OPENCE_PROFILE_SLAYER) == 0);
            }
        }
        t = s; t.settings.map_rules[238] = 128; t.settings.map_rules[242] = 3; t.host_dedicated = 1;
        CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);   /* the dedicated host the VPS runs: the flag from the advertisement or the list, never the settings byte */
        t = s; strcpy((char *)t.settings.map_rules + 4, "custom_maps\\bloodgulch");
        CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_MAP);
        t = s; t.settings_valid = 0;
        CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_STATE);
        CHECK(rules(&s, 0) == OPENCE_CONTENT_BAD_RULES && rules(&s, 4) == OPENCE_CONTENT_BAD_RULES);
    }
    /* Existing profiles keep their own contract with the quick values on top. */
    {
        opence_session_t t = s; opence_profile_t q;
        t.settings.map_rules[204] = 1;   /* vehicles NONE */
        t.settings.ending[18] = t.settings.ending[19] = 1; t.settings.ending[32] = t.settings.ending[35] = 1;
        CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);
        CHECK(opence_content_profile(&t, OPENCE_PROFILE_ON_FOOT, OPENCE_CAP_ALL, &q) == 0);
        CHECK(!(q.required & OPENCE_CAP_VEHICLES) && !(q.required & OPENCE_CAP_MAP_WEAPONS));
        CHECK(rules(&s, OPENCE_PROFILE_ON_FOOT) == OPENCE_CONTENT_BAD_RULES);   /* default vehicle set is not on foot */
        set3(&t, 90, 10, 6); CHECK(rules(&t, OPENCE_PROFILE_ON_FOOT) == OPENCE_CONTENT_BAD_RULES);
        set3(&t, 90, 15, 5); CHECK(rules(&t, OPENCE_PROFILE_ON_FOOT) == OPENCE_CONTENT_BAD_RULES);
        set3(&t, 90, 10, 5);
        t.settings.map_rules[204] = 2; CHECK(rules(&t, OPENCE_PROFILE_ON_FOOT) == OPENCE_CONTENT_BAD_RULES);
        t.settings.map_rules[204] = 1;
        t.settings.ending[8 + 27] = 0;   /* map weapons on: the weapons profile, quick values on top */
        CHECK(rules(&t, OPENCE_PROFILE_ON_FOOT) == OPENCE_CONTENT_BAD_RULES);
        CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);
        CHECK(opence_content_profile(&t, OPENCE_PROFILE_ON_FOOT_WEAPONS, OPENCE_CAP_ALL, &q) == 0);
        CHECK((q.required & OPENCE_CAP_MAP_WEAPONS) && !(q.required & OPENCE_CAP_VEHICLES));
        t.settings.map_rules[204] = 2; CHECK(rules(&t, OPENCE_PROFILE_ON_FOOT_WEAPONS) == OPENCE_CONTENT_BAD_RULES);
    }
    /* The load ticket binds the exact rules: quick and stock tickets are not interchangeable. */
    {
        opence_load_ticket_t quick_ticket, stock_ticket;
        opence_profile_t q;
        CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &q) == 0);
        CHECK(opence_content_ticket(&quick_ticket, &s, 91, &q, &v, read_at, &source));
        CHECK(opence_content_ticket_current(&quick_ticket, &s, 91));
        CHECK(opence_content_profile(&stock, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &q) == 0);
        CHECK(opence_content_ticket(&stock_ticket, &stock, 91, &q, &v, read_at, &source));
        CHECK(!opence_content_ticket_current(&stock_ticket, &s, 91) && !opence_content_ticket_current(&quick_ticket, &stock, 91));
        set3(&s, 90, 15, 5); CHECK(!opence_content_ticket_current(&quick_ticket, &s, 91));
        set3(&s, 91, 10, 5); CHECK(!opence_content_ticket_current(&quick_ticket, &s, 91));
        set3(&s, 90, 10, 5); CHECK(opence_content_ticket_current(&quick_ticket, &s, 91));
        /* A team-only settings update (the host's lobby balance) while loading: the ticket takes the new revision; anything else does not. */
        opence_session_t u = s; u.revision++; u.settings.players[0][30] = 1;
        CHECK(!opence_content_ticket_current(&quick_ticket, &u, 91));
        opence_load_ticket_t r = quick_ticket; CHECK(!opence_content_ticket_rebind(&r, &u, 92));
        CHECK(opence_content_ticket_rebind(&r, &u, 91) && r.revision == u.revision && opence_content_ticket_current(&r, &u, 91));
        CHECK(!opence_content_ticket_rebind(&r, &u, 91));                     /* same revision: nothing to rebind */
        u.revision++; set3(&u, 90, 15, 5); r = quick_ticket; CHECK(!opence_content_ticket_rebind(&r, &u, 91) && r.revision == quick_ticket.revision);
        u = s; u.revision++; u.settings.players[1][28] = 5; r = quick_ticket; CHECK(!opence_content_ticket_rebind(&r, &u, 91));
    }
    printf("opence_content short slayer: %u failures; cases=%zu\n", failures, sizeof(cases) / sizeof(cases[0]));
    return failures ? 1 : 0;
}
/* Broadband (session cap OPENCE_XP_PLAYERS): host-owned rule values may differ within their ranges, everything else stays exact,
 * and a roster of 2..8 players with one local is taken. The modem cases above are unchanged. */
static void put16le(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void broadband_checks(const uint8_t *stock_native) {
    opence_session_t s = session(stock_native), t;
    s.player_cap = 0;
    CHECK(rules(&s, OPENCE_PROFILE_SLAYER) == 0);
    static const struct { uint32_t respawn, score; uint16_t minutes; int ok; } cases[] = {
        {90, 15, 0, 1}, {0, 10, 0, 1}, {0, 15, 5, 1}, {60, 25, 10, 1}, {1800, 999, 120, 1}, {150, 1, 0, 1},
        {1801, 15, 0, 0}, {0, 1000, 0, 0}, {0, 0, 0, 0}, {0, 15, 121, 0}, {90u | 0x80000000u, 10, 5, 0}, {90, 10, 0xffffu, 0},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        t = s; set3(&t, cases[i].respawn, cases[i].score, cases[i].minutes);
        if (rules(&t, OPENCE_PROFILE_SLAYER) != (cases[i].ok ? 0 : OPENCE_CONTENT_BAD_RULES)) {
            fprintf(stderr, "broadband case %u (%u,%u,%u)\n", i, cases[i].respawn, cases[i].score, cases[i].minutes); ++failures;
        }
        t.player_cap = OPENCE_XP_MODEM_PLAYERS;   /* the same game on a modem: stock or the exact Quick Slay only */
        const int exact = (cases[i].respawn == 0 && cases[i].score == 15 && cases[i].minutes == 0);
        CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == (exact ? 0 : OPENCE_CONTENT_BAD_RULES));
    }
    /* each accepted field, one at a time (universal_variant from map_rules+160, options from ending+8) */
    t = s; put32(t.settings.map_rules + 156 + 20, 300); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);  /* respawn growth */
    t = s; put32(t.settings.map_rules + 156 + 28, 0); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);    /* suicide penalty */
    t = s; t.settings.map_rules[156 + 52] = 1; t.settings.map_rules[156 + 53] = 1; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);
    t = s; put16le(t.settings.ending + 8 + 4, 30); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);       /* team-kill respawn */
    t = s; put16le(t.settings.ending + 8 + 6, 120); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);      /* vehicle respawn */
    /* still refused: what the client cannot play or does not know */
    /* Team Slayer (OpenCE build_game_variant_team_slayer: teams, respawn 300, score 50), players on red 0 / blue 1 */
    t = s; t.settings.map_rules[156 + 4] = 1; set3(&t, 300, 50, 0); t.settings.players[0][30] = 0; t.settings.players[1][30] = 1;
    CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);
    { uint8_t team[OPENCE_XP_PLAYERS]; CHECK(opence_content_teams(&t, team) == 1 && team[0] == 0 && team[1] == 1); }
    { opence_session_t m = t; m.player_cap = OPENCE_XP_MODEM_PLAYERS; CHECK(rules(&m, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES); }
    { opence_session_t u = t; u.settings.players[1][30] = 2; CHECK(rules(&u, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_ROSTER); }
    { opence_session_t u = t; put16le(u.settings.ending + 8 + 2, 1); u.settings.ending[8 + 8] = 1; u.settings.ending[8 + 38] = 1;
      CHECK(rules(&u, OPENCE_PROFILE_SLAYER) == 0);                                                         /* friendly fire, balance, team spawns */
      put16le(u.settings.ending + 8 + 2, 4); CHECK(rules(&u, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES); }
    { opence_session_t u = t; u.settings.map_rules[156 + 4] = 2; CHECK(rules(&u, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES); }
    /* free for all: every player its own slot as its team, whatever byte 30 says */
    { uint8_t team[OPENCE_XP_PLAYERS]; t = s; t.settings.players[1][30] = 9;
      CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0 && opence_content_teams(&t, team) == 0 && team[0] == 3 && team[1] == 7); }
    t = s; put32(t.settings.map_rules + 156 + 32, 3); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES); /* lives */
    t = s; t.settings.map_rules[156 + 39] = 0x40; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES); /* health */
    t = s; put32(t.settings.map_rules + 156 + 44, 2); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES); /* weapon set */
    t = s; t.settings.map_rules[156 + 54] = 1; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);  /* kill in order */
    t = s; t.settings.map_rules[156 + 52] = 2; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);  /* not a boolean */
    t = s; t.settings.ending[8 + 9] = 1; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);         /* radar players */
    t = s; t.settings.ending[8 + 24] = 3; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);        /* loadout */
    t = s; t.settings.ending[8 + 28] = 1; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);        /* mode */
    /* every byte that is not host-owned still matters on broadband */
    static const uint8_t free_variant[] = {4, 20,21,22,23, 24,25,26,27, 28,29,30,31, 40,41,42,43, 52,53};
    static const uint8_t free_option[] = {0,1, 2,3, 4,5, 6,7, 8, 38};
    for (unsigned i = 0; i < 80; ++i) {
        if (memchr(free_variant, (int)i, sizeof free_variant)) continue;
        t = s; t.settings.map_rules[156 + i] ^= 1;
        if (rules(&t, OPENCE_PROFILE_SLAYER) != OPENCE_CONTENT_BAD_RULES) { fprintf(stderr, "broadband variant byte %u\n", i); ++failures; }
    }
    for (unsigned i = 0; i < 44; ++i) {
        if (memchr(free_option, (int)i, sizeof free_option)) continue;
        t = s; t.settings.ending[8 + i] ^= 1;
        if (rules(&t, OPENCE_PROFILE_SLAYER) != OPENCE_CONTENT_BAD_RULES) { fprintf(stderr, "broadband option byte %u\n", i); ++failures; }
    }
    /* #542 CTF (Chupathingy build_game_variant_ctf: engine 1, teams, nav point radar, respawn 300, suicide 150, score 3), players on red 0 / blue 1 */
    CHECK(OPENCE_ENGINE_NATIVE(1u) && OPENCE_ENGINE_NATIVE(2u) && OPENCE_ENGINE_NATIVE(3u) && OPENCE_ENGINE_NATIVE(4u) && OPENCE_ENGINE_NATIVE(5u) && !OPENCE_ENGINE_NATIVE(6u));
    {   opence_session_t c = s;
        put32(c.settings.map_rules + 156, 1); c.settings.map_rules[156 + 4] = 1; put32(c.settings.map_rules + 156 + 12, 1);
        put32(c.settings.map_rules + 156 + 24, 300); put32(c.settings.map_rules + 156 + 28, 150); put32(c.settings.map_rules + 156 + 40, 3);
        c.settings.players[0][30] = 0; c.settings.players[1][30] = 1;
        CHECK(rules(&c, OPENCE_PROFILE_SLAYER) == 0);
        { opence_session_t m = c; m.player_cap = OPENCE_XP_MODEM_PLAYERS; CHECK(rules(&m, OPENCE_PROFILE_SLAYER) == 0); }   /* the stock bytes on a modem too */
        t = c; put32(t.settings.map_rules + 156 + 40, 5); t.settings.map_rules[156 + 55] = 1; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);   /* score, flag at home: the host's */
        for (unsigned i = 60; i < 76; ++i) {   /* unused union space on a Chupathingy CTF host: never compared, broadband or modem */
            t = c; t.settings.map_rules[156 + i] = 0xa5; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);
            t.player_cap = OPENCE_XP_MODEM_PLAYERS; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);
        }
        t = c; t.settings.map_rules[156 + 52] = 1; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);   /* assault (one flag) */
        t = c; put32(t.settings.map_rules + 156 + 56, 60); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);   /* single flag time: admitted, decision 2026-12-10 */
        t = c; put32(t.settings.map_rules + 156 + 56, 0x10000); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);   /* timer beyond 16 bits */
        t = c; t.settings.map_rules[156 + 4] = 0; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);    /* CTF without teams */
        t = c; put32(t.settings.map_rules + 156 + 12, 0); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);   /* radar */
        t = c; put32(t.settings.map_rules + 156, 3); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);  /* Oddball: not yet */
        t = s; t.settings.map_rules[156 + 55] = 1; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);   /* a Slayer byte stays exact */
        t = c; t.settings.map_rules[156 + 8] |= 0x20; put32(t.settings.map_rules + 156 + 28, 450); t.settings.map_rules[156 + 55] = 1;
        CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);                                                                     /* #544: CTF Pro (generic equipment) */
        t = c; t.settings.map_rules[156 + 8] |= 0x04; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);   /* infinite grenades */
        t = s; t.settings.map_rules[156 + 8] |= 0x20; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);   /* not on a Slayer host */
    }
    /* #544 King (Chupathingy build_game_variant_king: engine 4, nav point radar, respawn 150, suicide 150, score 2 minutes) */
    {   opence_session_t k = s;
        put32(k.settings.map_rules + 156, 4); put32(k.settings.map_rules + 156 + 12, 1);
        put32(k.settings.map_rules + 156 + 24, 150); put32(k.settings.map_rules + 156 + 28, 150); put32(k.settings.map_rules + 156 + 40, 2);
        CHECK(rules(&k, OPENCE_PROFILE_SLAYER) == 0);
        { opence_session_t m = k; m.player_cap = OPENCE_XP_MODEM_PLAYERS; CHECK(rules(&m, OPENCE_PROFILE_SLAYER) == 0); }
        t = k; put32(t.settings.map_rules + 156 + 24, 0); t.settings.map_rules[156 + 52] = 1; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);   /* Crazy King */
        t = k; t.settings.map_rules[156 + 4] = 1; put32(t.settings.map_rules + 156 + 24, 300); t.settings.map_rules[156 + 52] = 1;
        t.settings.players[0][30] = 0; t.settings.players[1][30] = 1; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);                         /* Team King */
        t = k; t.settings.map_rules[156 + 8] |= 0x20; put32(t.settings.map_rules + 156 + 24, 300); put32(t.settings.map_rules + 156 + 28, 450);
        CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);                                                                                       /* King Pro */
        t = k; t.settings.map_rules[156 + 54] = 1; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);                     /* union space past the hill byte */
    }
    /* #543 Oddball (Chupathingy build_game_variant_oddball: engine 3, nav point radar, respawn 150, suicide 150, score 2 minutes, no vehicles, spawn delay, one ball) */
    {   opence_session_t o = s;
        put32(o.settings.map_rules + 156, 3); put32(o.settings.map_rules + 156 + 12, 1); put32(o.settings.map_rules + 156 + 48, 1);
        put32(o.settings.map_rules + 156 + 24, 150); put32(o.settings.map_rules + 156 + 28, 150); put32(o.settings.map_rules + 156 + 40, 2);
        o.settings.map_rules[156 + 53] = 1; put32(o.settings.map_rules + 156 + 72, 1);
        CHECK(rules(&o, OPENCE_PROFILE_SLAYER) == 0);
        { opence_session_t m = o; m.player_cap = OPENCE_XP_MODEM_PLAYERS; CHECK(rules(&m, OPENCE_PROFILE_SLAYER) == 0); }
        t = o; t.settings.map_rules[156 + 4] = 1; t.settings.map_rules[156 + 8] |= 0x20; put32(t.settings.map_rules + 156 + 24, 300); t.settings.map_rules[156 + 53] = 0;
        t.settings.players[0][30] = 0; t.settings.players[1][30] = 1; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);                         /* Team Oddball */
        t = o; put32(t.settings.map_rules + 156 + 68, 2); put32(t.settings.map_rules + 156 + 60, 2); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);   /* Juggernaut */
        t = o; put32(t.settings.map_rules + 156 + 72, 16); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);             /* more balls */
        t = o; put32(t.settings.map_rules + 156 + 56, 2); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);              /* a faster carrier */
    }
    /* #545 Race (Chupathingy build_game_variant_race: engine 5, nav point radar, respawn 0, suicide 300, score 3 laps, the warthog set) */
    {   opence_session_t o = s;
        put32(o.settings.map_rules + 156, 5); put32(o.settings.map_rules + 156 + 12, 1); put32(o.settings.map_rules + 156 + 40, 3);
        CHECK(rules(&o, OPENCE_PROFILE_SLAYER) == 0);
        t = o; put32(t.settings.map_rules + 156 + 52, 2); put32(t.settings.map_rules + 156 + 40, 15); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);   /* Rally */
        t = o; t.settings.map_rules[156 + 4] = 1; t.settings.players[0][30] = 0; t.settings.players[1][30] = 1; CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);   /* Team Race */
        t = o; put32(t.settings.map_rules + 156 + 52, 3); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);              /* no such race type */
        t = o; put32(t.settings.map_rules + 156 + 52, 0x100); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);          /* race_type is a long */
        t = o; put32(t.settings.map_rules + 156 + 56, 1); CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_RULES);              /* team scoring other than stock */
    }
    /* rosters: 2..8 players, distinct slots and machines, one local; a modem's session holds 2 */
    for (unsigned n = 2; n <= OPENCE_XP_PLAYERS; ++n) {
        t = s; t.settings.player_count = (uint16_t)n; t.player_count = (uint16_t)n; t.settings.map_rules[242] = (uint8_t)n;
        for (unsigned k = 0; k < n; ++k) {
            memset(t.settings.players[k], 0, 32);
            t.settings.player_slots[k] = (uint8_t)(3 + k); t.settings.players[k][31] = (uint8_t)(3 + k);
            t.settings.players[k][28] = (uint8_t)k;
        }
        CHECK(rules(&t, OPENCE_PROFILE_SLAYER) == 0);
        { opence_session_t ts = t; ts.settings.map_rules[156 + 4] = 1; uint8_t team[OPENCE_XP_PLAYERS];
          for (unsigned k = 0; k < n; ++k) ts.settings.players[k][30] = (uint8_t)(k & 1);
          CHECK(rules(&ts, OPENCE_PROFILE_SLAYER) == 0 && opence_content_teams(&ts, team) == 1 && team[n - 1] == ((n - 1) & 1)); }
        opence_session_t m = t; m.player_cap = OPENCE_XP_MODEM_PLAYERS;
        CHECK(rules(&m, OPENCE_PROFILE_SLAYER) == (n == 2 ? 0 : OPENCE_CONTENT_BAD_ROSTER));
        if (n > 2) {
            opence_session_t d = t; d.settings.player_slots[n - 1] = d.settings.player_slots[0]; d.settings.players[n - 1][31] = d.settings.players[0][31];
            CHECK(rules(&d, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_ROSTER);   /* two players, one slot */
            d = t; d.settings.players[n - 1][28] = 0;
            CHECK(rules(&d, OPENCE_PROFILE_SLAYER) == OPENCE_CONTENT_BAD_ROSTER);   /* two players, one machine (and two local) */
            d = t; d.settings.players[n - 1][28] = 120;
            CHECK(rules(&d, OPENCE_PROFILE_SLAYER) == 0);                           /* any machine numbers */
        }
    }
    /* host roster names: UTF-16LE, printable ASCII kept, others '?', 12 at most, empty reads "Player" */
    {   char n[OPENCE_CONTENT_NAME + 1u]; uint8_t w[24] = {0};
        const char *src = "Masterchief12"; for (unsigned k = 0; k < 12; ++k) w[k * 2] = (uint8_t)src[k];
        opence_content_name(w, n); CHECK(!strcmp(n, "Masterchief1"));
        memset(w, 0, sizeof w); w[0] = 'A'; w[2] = 0xe9; w[4] = 'b'; w[6] = 0x3a; w[7] = 0x26; w[8] = 'c';
        opence_content_name(w, n); CHECK(!strcmp(n, "A?b?c"));
        memset(w, 0, sizeof w); opence_content_name(w, n); CHECK(!strcmp(n, "Player"));
        opence_content_name(NULL, n); CHECK(!strcmp(n, "Player"));
        /* the session's own names: settings players[i][0..23] */
        opence_session_t t = s; memset(t.settings.players[1], 0, 24); t.settings.players[1][0] = 'J'; t.settings.players[1][2] = 'O';
        opence_content_name(t.settings.players[1], n); CHECK(!strcmp(n, "JO")); }
    printf("opence_content broadband: %u failures\n", failures);
}
int main(int argc, char **argv) {
    if (argc != 3 && argc != 4 && argc != 5) return 2;
    size_t nn = 0, sn = 0; uint8_t *native = file(argv[1], &nn), *raw = file(argv[2], &sn);
    if (!native || nn != 148 || !raw || sn < 128) return 2;
    if (argc == 5) {   /* --short <native Quick Slay bytes from the real OpenCE builder> */
        size_t qn = 0; uint8_t *quick = strcmp(argv[3], "--short") ? NULL : file(argv[4], &qn);
        if (!quick || qn != 148) return 2;
        const int rc = short_slayer_checks(native, quick, raw, sn);
        broadband_checks(native);
        free(native); free(raw); free(quick); return rc || failures ? 1 : 0;
    }
    source_t source = {raw, sn, 0, 0};
    opence_content_t v; uint8_t scratch[128], hashes[96]; memcpy(hashes, raw + 32, 96);
    int opened = opence_content_open(&v, read_at, &source, (uint32_t)sn, hashes, scratch);
    if (argc == 4 && !strcmp(argv[3], "--reject")) {
        CHECK(!opened); CHECK(!v.tags);
        free(native); free(raw); return failures ? 1 : 0;
    }
    CHECK(opened);
    if (argc == 4) {
        for (uint32_t i = 0; i < v.tags; ++i) {
            uint8_t row[12]; uint32_t index, id;
            CHECK(read_at(&source, 128u + i * 12u, row, sizeof(row)));
            id = row[0] | (uint32_t)row[1] << 8 | (uint32_t)row[2] << 16 | (uint32_t)row[3] << 24;
            CHECK(opence_content_tag(&v, read_at, &source, id, (const char *)row + 8, &index) && index == i);
            CHECK(!opence_content_tag(&v, read_at, &source, id ^ 0x10000u, (const char *)row + 8, &index));
        }
        for (uint32_t i = 0; i < v.damages; ++i) {
            uint32_t id; CHECK(opence_content_damage(&v, read_at, &source, i, &id));
        }
        for (uint32_t i = 0; i < v.projectiles; ++i) {
            uint32_t id, ids[4]; CHECK(opence_content_projectile(&v, read_at, &source, i, &id, ids));
        }
        CHECK(source.maximum_read <= 128);
        printf("private C reader: %u failures; tags=%u damage=%u projectiles=%u max_read=%zu\n",
               failures, v.tags, v.damages, v.projectiles, source.maximum_read);
        free(native); free(raw); return failures ? 1 : 0;
    }
    CHECK(v.tags == 3 && v.damages == 1 && v.projectiles == 1);
    uint32_t index, id, ids[4];
    CHECK(opence_content_tag(&v, read_at, &source, 0x55550000u, "bipd", &index) && index == 0);
    CHECK(!opence_content_tag(&v, read_at, &source, 0x44440000u, "bipd", &index));
    CHECK(!opence_content_tag(&v, read_at, &source, 0x55550000u, "weap", &index));
    CHECK(!opence_content_tag(&v, read_at, &source, UINT32_MAX, "bipd", &index));
    CHECK(opence_content_damage(&v, read_at, &source, 0, &id) && id == 0x55550001u);
    CHECK(!opence_content_damage(&v, read_at, &source, 1, &id));
    CHECK(opence_content_projectile(&v, read_at, &source, 0, &id, ids));
    CHECK(id == 0x55550002u && ids[0] == 0x55550001u && ids[1] == UINT32_MAX);
    CHECK(source.maximum_read <= 128);
    opence_session_t s = session(native), original = s;
    opence_profile_t p;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CONTENT_GAME_CAPABILITIES, &p) == OPENCE_CONTENT_MISSING_CAPABILITY);
    CHECK(p.required == OPENCE_CAP_ALL && p.missing == OPENCE_CAP_ALL);
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == 0);
    CHECK(memcmp(&s, &original, sizeof(s)) == 0);
    /* Every retained rule byte must be checked, including currently inert mode
     * defaults and reserved bytes. The independent pinned native oracle supplies
     * the reference bytes; this harness does not reconstruct those defaults. */
    for (unsigned i = 156; i < 236; ++i) {
        s.settings.map_rules[i] ^= 1;
        CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES);
        s.settings.map_rules[i] ^= 1;
    }
    for (unsigned i = 8; i < 52; ++i) {
        s.settings.ending[i] ^= 1;
        CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES);
        s.settings.ending[i] ^= 1;
    }
    /* Dedicated and player hosts as they really advertise; other flags and machines refused. */
    s.settings.map_rules[238] = 128;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == 0);
    s.settings.map_rules[238] = 129;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES);
    s.settings.map_rules[238] = 1;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES);
    s.settings.map_rules[238] = 2;
    s.settings.map_rules[242] = OPENCE_SESSION_PLAYERS + 1;   /* the cap is OPENCE_SESSION_PLAYERS (8), one more with a dedicated host */
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES);
    s.host_dedicated = 1;   /* the +1 machine is the dedicated host's (flag from the advertisement), not the settings byte's */
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == 0);
    s.settings.map_rules[242] = OPENCE_SESSION_PLAYERS + 2;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES);
    s.settings.map_rules[242] = 2;
    s.host_dedicated = 0;
    s.settings.map_rules[236] = 4;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == 0);   /* #503: 4 is OpenCE's dedicated marker, taken on a stock / DCE host (this session is not Delta) */
    { opence_session_t dl = s; dl.delta_version = 44; dl.legacy = 1; dl.settings_bytes = OPENCE_SESSION_SETTINGS_BYTES_DELTA;
      CHECK(opence_content_profile(&dl, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES); }   /* ... and no value of Chupathingy's on a Delta host */
    s.settings.map_rules[236] = 5;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_RULES);
    for (unsigned flags = 1; flags < 4; ++flags) {
        s.settings.map_rules[236] = (uint8_t)flags;
        CHECK(opence_content_profile(&s, OPENCE_PROFILE_SLAYER, OPENCE_CAP_ALL, &p) == 0);   /* Chupathingy co-op flags 1, 2, 3 */
    }
    s.settings.map_rules[236] = 0;
    s.settings.map_rules[204] = 1;
    s.settings.ending[18] = s.settings.ending[19] = 1;
    s.settings.ending[32] = s.settings.ending[35] = 1;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_ON_FOOT, OPENCE_CAP_ALL, &p) == 0);
    CHECK(!(p.required & OPENCE_CAP_VEHICLES) && !(p.required & OPENCE_CAP_MAP_WEAPONS));
    CHECK(p.required & OPENCE_CAP_EQUIPMENT_POWERUPS);
    CHECK(p.required & OPENCE_CAP_GRENADES);
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_ON_FOOT, p.required & ~OPENCE_CAP_EQUIPMENT_POWERUPS, &p) == OPENCE_CONTENT_MISSING_CAPABILITY);
    CHECK(p.missing == OPENCE_CAP_EQUIPMENT_POWERUPS);
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_ON_FOOT, OPENCE_CAP_ALL, &p) == 0);
    /* Stock map rows: exact path, vehicles per map, Carousel's flamethrower, custom maps refused. */
    {
        opence_session_t m = s; opence_profile_t q; uint8_t keep[128]; memcpy(keep, s.settings.map_rules + 4, 128);
        const uint32_t game = OPENCE_CAP_ALL & ~OPENCE_CAP_VEHICLES;
#define SET_MAP(path) do { memset(m.settings.map_rules + 4, 0, 128); strcpy((char *)m.settings.map_rules + 4, path); } while (0)
        CHECK(opence_content_session_map(&s) && !strcmp(opence_content_session_map(&s)->folder, "bloodgulch"));
        CHECK(opence_content_stock_map(9) == opence_content_session_map(&s));
        CHECK(!opence_content_stock_map(OPENCE_STOCK_MAPS));
        for (unsigned i = 0; i < OPENCE_STOCK_MAPS; ++i) {
            const opence_stock_map_t *row = opence_content_stock_map(i);
            SET_MAP(row->scenario); CHECK(opence_content_session_map(&m) == row && row->mp_index == i);
            CHECK(opence_content_folder_map(row->folder) == row && opence_content_source_map(row->source_sha256) == row);
        }
        CHECK(!opence_content_folder_map("midship") && !opence_content_folder_map("a10") && !opence_content_folder_map(NULL));
        for (unsigned i = 0; i < 4; ++i) {
            static const char *const bad[4] = {"levels\\test\\deathisland\\deathisland", "custom_maps\\bloodgulch",
                "levels\\test\\bloodgulch", "levels\\test\\bloodgulch\\bloodgulch2"};
            SET_MAP(bad[i]); CHECK(!opence_content_session_map(&m));
            CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT, game, &q) == OPENCE_CONTENT_BAD_MAP);
        }
        SET_MAP("levels\\test\\bloodgulch\\bloodgulch"); m.settings.map_rules[120] = 1; /* junk after the name */
        CHECK(!opence_content_session_map(&m)); m.settings.map_rules[120] = 0;
        /* On foot, weapons on: rules bytes tested against the on-foot record just built. */
        m.settings.ending[8 + 27] = 0; /* no_map_weapons off */
        CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT, game, &q) == OPENCE_CONTENT_BAD_RULES);
        CHECK(opence_content_profile(&m, OPENCE_PROFILE_SLAYER, game, &q) == OPENCE_CONTENT_BAD_RULES);
        CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT_WEAPONS, game, &q) == 0);
        CHECK((q.required & OPENCE_CAP_MAP_WEAPONS) && !(q.required & OPENCE_CAP_VEHICLES) && !q.missing);
        m.settings.ending[8 + 24] = 0; /* loadout category is also the host's own */
        CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT_WEAPONS, game, &q) == 0);
        m.settings.ending[8 + 24] = 2; CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT_WEAPONS, game, &q) == OPENCE_CONTENT_BAD_RULES);
        m.settings.ending[8 + 24] = 1; m.settings.map_rules[204] = 2; /* a vehicle set is not on foot */
        CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT_WEAPONS, game, &q) == OPENCE_CONTENT_BAD_RULES); m.settings.map_rules[204] = 1;
        SET_MAP("levels\\test\\carousel\\carousel");
        CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT_WEAPONS, game, &q) == OPENCE_CONTENT_MISSING_CAPABILITY);
        CHECK(q.missing == OPENCE_CAP_MAP_WEAPONS);
        m.settings.ending[8 + 27] = 1; /* the same map with no map weapons has nothing missing */
        CHECK(opence_content_profile(&m, OPENCE_PROFILE_ON_FOOT, game, &q) == 0);
#undef SET_MAP
        CHECK(!memcmp(keep, s.settings.map_rules + 4, 128));
    }
    opence_load_ticket_t t, before;
    CHECK(opence_content_profile(&s,OPENCE_PROFILE_ON_FOOT,0,&p)==OPENCE_CONTENT_MISSING_CAPABILITY);
    opence_profile_t missing=p;
    CHECK(!opence_content_ticket(&t,&s,91,&p,&v,read_at,&source));
    CHECK(opence_content_world_ticket(&t,&s,91,&p,&v,read_at,&source));
    CHECK(opence_content_ticket_current(&t,&s,91) && !memcmp(&p,&missing,sizeof p));
    CHECK(!s.precached && !s.loaded_revision && p.missing!=0);
    p.revision++; CHECK(!opence_content_world_ticket(&t,&s,91,&p,&v,read_at,&source));p=missing;
    CHECK(opence_content_profile(&s,OPENCE_PROFILE_ON_FOOT,OPENCE_CAP_ALL,&p)==0);
    CHECK(opence_content_ticket(&t, &s, 91, &p, &v, read_at, &source)); before = t;
    CHECK(sizeof(t) == 108 && !memcmp(t.source_sha256, hashes, 32));   /* the header's static assert: 16 roster rows (was 84 at 8) */
    CHECK(t.slots[0] == 3 && t.slots[1] == 7 && t.local_slot == 7);
    CHECK(opence_content_ticket_current(&t, &s, 91));
    /* PR #222-#226 perf re-review N1: the settings CRC is cached by what is hashed; alternating two settings blocks, flipping a byte and flipping it back always gives the CRC of
     * the block in hand, never the last one's. */
    {
        opence_session_t a_s = s, b_s = s;
        b_s.settings.players[0][0]++;
        opence_load_ticket_t ta, tb, ta2;
        CHECK(opence_content_ticket(&ta, &a_s, 91, &p, &v, read_at, &source));
        CHECK(opence_content_ticket(&tb, &b_s, 91, &p, &v, read_at, &source));
        CHECK(ta.settings_crc != tb.settings_crc);
        for (unsigned i = 0; i < 6; ++i) {
            opence_session_t *w = (i & 1) ? &b_s : &a_s;
            opence_load_ticket_t *want = (i & 1) ? &tb : &ta;
            opence_load_ticket_t got;
            CHECK(opence_content_ticket(&got, w, 91, &p, &v, read_at, &source));
            CHECK(got.settings_crc == want->settings_crc);
            CHECK(opence_content_ticket_current(want, w, 91));
            CHECK(!opence_content_ticket_current(want, (i & 1) ? &a_s : &b_s, 91));   /* the other block's ticket is not current */
        }
        a_s.settings.players[1][0]++;   /* an in-place edit with the same revision: the next ask sees it */
        CHECK(!opence_content_ticket_current(&ta, &a_s, 91));
        a_s.settings.players[1][0]--;
        CHECK(opence_content_ticket_current(&ta, &a_s, 91));
        CHECK(opence_content_ticket(&ta2, &a_s, 91, &p, &v, read_at, &source) && ta2.settings_crc == ta.settings_crc);
        /* the value itself is the plain CRC-32 of the settings spans but each player's team_index (players[i][30], tranche C: the host balances teams after the ticket) */
        uint32_t c = UINT32_MAX;
        const size_t prow = sizeof(a_s.settings.players[0]);
        const uint8_t *spans[2] = { a_s.settings.map_rules, a_s.settings.ending };
        const size_t sizes[2] = { sizeof(a_s.settings.map_rules), sizeof(a_s.settings.ending) };
#define CRC_BYTE(b) do { c ^= (b); for (unsigned bit = 0; bit < 8; ++bit) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u))); } while (0)
        for (unsigned k = 0; k < 2; ++k) for (size_t i = 0; i < sizes[k]; ++i) CRC_BYTE(spans[k][i]);
        for (size_t row = 0; row < sizeof(a_s.settings.players) / prow; ++row)
            for (size_t i = 0; i < prow; ++i) if (i != 30) CRC_BYTE(a_s.settings.players[row][i]);
        for (size_t i = 0; i < sizeof(a_s.settings.player_slots); ++i) CRC_BYTE(a_s.settings.player_slots[i]);
#undef CRC_BYTE
        CHECK(~c == ta.settings_crc);
    }
    CHECK(!opence_content_ticket_current(&t, &s, 92));
    s.revision++; CHECK(!opence_content_ticket_current(&t, &s, 91)); s.revision--;
    s.admission_seed++; CHECK(!opence_content_ticket_current(&t, &s, 91)); s.admission_seed--;
    s.settings.players[0][0]++; CHECK(!opence_content_ticket_current(&t, &s, 91)); s.settings.players[0][0]--;
    s.settings.players[1][29] = 1;
    CHECK(opence_content_profile(&s, OPENCE_PROFILE_ON_FOOT, OPENCE_CAP_ALL, &p) == OPENCE_CONTENT_BAD_ROSTER);
    CHECK(!opence_content_ticket_current(&t, &s, 91)); s.settings.players[1][29] = 0;
    s.phase = OPENCE_LOADING; CHECK(opence_content_ticket_current(&t, &s, 91));
    s.phase = OPENCE_LOADED; CHECK(opence_content_ticket_current(&t, &s, 91));
    s.phase = OPENCE_CLOSED; CHECK(!opence_content_ticket_current(&t, &s, 91));
    CHECK(!memcmp(&before, &t, sizeof(t)));
    CHECK(!s.precached && !s.content_revision && !s.loaded_revision && !s.start_requested);
    hashes[0] ^= 1; CHECK(!opence_content_open(&v, read_at, &source, (uint32_t)sn, hashes, scratch)); hashes[0] ^= 1;
    CHECK(!v.tags);
    raw[sn - 1] ^= 1; CHECK(!opence_content_open(&v, read_at, &source, (uint32_t)sn, hashes, scratch)); raw[sn - 1] ^= 1;
    CHECK(!opence_content_open(&v, read_at, &source, (uint32_t)sn - 1, hashes, scratch));
    source.fail = 1; CHECK(!opence_content_open(&v, read_at, &source, (uint32_t)sn, hashes, scratch));
    printf("opence_content: %u failures; ticket=%zu profile=%zu view=%zu scratch=128\n", failures, sizeof(t), sizeof(p), sizeof(v));
    free(native); free(raw); return failures ? 1 : 0;
}

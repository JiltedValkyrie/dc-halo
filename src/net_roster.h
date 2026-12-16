/* ROSTER: who is in the match, host to each guest (NET_PROTO 5). Repeated current state: change at once, 1 Hz in the lobby, 4 Hz from LOAD until the guest has loaded; in a running match each change repeats NET_ROSTER_RUN_REPEATS times, then silence.
 * PREGAME names the roster version a LOAD belongs to, so a guest never loads on an old list. Slots: host 0, guests by place (a newcomer takes a freed one; START fixes them), bots after humans.
 * OpenCE keeps this in the game's machine / player lists (network_game_manager.h:33-78); a compact DCE adaptation over the one UDP session. Pure, no heap.
 * Host tested by tests/net_players_test.c. */
#ifndef DCE_NET_ROSTER_H
#define DCE_NET_ROSTER_H
#include "net_proto.h"
#include "dce_mem.h"

#define NET_ROSTER_HEAD_BYTES 14u
#define NET_ROSTER_ENTRY_BYTES 14u
#define NET_ROSTER_BYTES (NET_ROSTER_HEAD_BYTES + NET_MAX_HUMANS * NET_ROSTER_ENTRY_BYTES)
#define NET_ROSTER_REPEAT_MS 1000u
#define NET_ROSTER_LOAD_MS 250u
#define NET_ROSTER_RUN_REPEATS 8u
#define NET_ROSTER_RUN_MS 500u
_Static_assert(NET_ROSTER_BYTES <= NET_MAX_PAYLOAD, "roster fits one packet");

typedef struct { uint8_t link, colour; char name[NET_NAME_LEN + 1]; uint8_t ready; } net_roster_player_t;   /* ready (v8, F-LOBBY16): the host's word on this player's toggle; the host itself counts as ready */
#define NET_ROSTER_READY 0x80u   /* the entry's link byte: bit 7 the toggle, bits 0-1 the link (NET_LINK_*, parsed masked: every reader of .link compares the plain value), bits 5-6 free (the host's measured link quality, b27) */
#define NET_ROSTER_LINK_MASK 0x03u
typedef struct {
    uint8_t valid, version, you, humans, bots, capacity, flags;
    net_roster_player_t p[NET_MAX_HUMANS];
} net_roster_t;

/* The colour byte (HELLO, WELCOME, ROSTER; same byte, new meaning 2026-11-05). Bits 0-4: the player's CUSTOMISE armour row (mp_colours.h); bit 5: their SEX is female; bit 7: the TEAM they asked for is blue.
 * Bit 6: the host resolved this for a team game, so plates draw red / blue. Free for all: the host's roster holds the row each console shows. */
#define NET_COLOUR_ROWS 18u
#define NET_COLOUR_ROW_MASK 0x1Fu
#define NET_COLOUR_FEMALE 0x20u
#define NET_COLOUR_TEAM_GAME 0x40u
#define NET_COLOUR_BLUE 0x80u
static inline unsigned net_colour_row(uint8_t c) { const unsigned r = c & NET_COLOUR_ROW_MASK; return r < NET_COLOUR_ROWS ? r : NET_COLOUR_ROWS - 1u; }

/* Host only, one place so every console agrees. order: slots, oldest in the room first. Free for all: the first to hold a colour keeps it, a later one with the same colour
 * takes the next row no human picked. Team game: only the team stays. Rebuilt from each player's own choice, so a leave gives a colour back; nothing here reaches a save. */
static inline void net_roster_resolve_colours(net_roster_t *t, const uint8_t *order, int teams) {
    if (teams) { for (unsigned i = 0; i < t->humans; i++) t->p[i].colour = (uint8_t)(NET_COLOUR_TEAM_GAME | (t->p[i].colour & (NET_COLOUR_BLUE | NET_COLOUR_FEMALE))); return; }
    uint32_t taken = 0; uint8_t later = 0;
    for (unsigned k = 0; k < t->humans; k++) {
        const unsigned s = order[k], r = net_colour_row(t->p[s].colour);
        t->p[s].colour = (uint8_t)(r | (t->p[s].colour & NET_COLOUR_FEMALE));
        if (taken >> r & 1u) later |= (uint8_t)(1u << s); else taken |= 1u << r;
    }
    for (unsigned k = 0; k < t->humans; k++) {
        const unsigned s = order[k];
        if (!(later >> s & 1u)) continue;
        unsigned r = net_colour_row(t->p[s].colour);
        do r = (r + 1u) % NET_COLOUR_ROWS; while (taken >> r & 1u);
        taken |= 1u << r; t->p[s].colour = (uint8_t)(r | (t->p[s].colour & NET_COLOUR_FEMALE));
    }
}

/* A network match: each human's bit from the roster (wire_female, bit w: wire slot w is female), on this console's player order (slot 0 is me; I swap with the host, mp_snapshot_slot). Bots keep theirs from `mask`. */
#define NET_ROSTER_MASK_BITS 32
static inline uint32_t net_roster_female_mask(uint32_t mask, unsigned wire_female, unsigned me,
                                              unsigned humans, int count) {
    for (int p = 0; p < count && p < NET_ROSTER_MASK_BITS; p++) {
        const unsigned w = p == 0 ? me : (unsigned)p == me ? 0u : (unsigned)p;
        if (w >= humans) continue;
        mask = (mask & ~(1u << p)) | ((wire_female >> w & 1u) << p);
    }
    return mask;
}

/* Host only: a second human with a name in use reads NAME-2, NAME-3 (a number nobody holds), cut to fit NET_NAME_MAX. The first in the room keeps the name; rebuilt each time from each player's own, so a leave gives it back; nothing here reaches a save. */
static inline int net_roster_name_held(const net_roster_t *t, const char *name, unsigned except) {
    for (unsigned i = 0; i < t->humans; i++) if (i != except && !strcmp(t->p[i].name, name)) return 1;
    return 0;
}
static inline void net_roster_resolve_names(net_roster_t *t, const uint8_t *order) {
    for (unsigned k = 1; k < t->humans; k++) {
        const unsigned s = order[k];
        int dup = 0;
        for (unsigned e = 0; e < k; e++) dup |= t->p[s].name[0] && !strcmp(t->p[order[e]].name, t->p[s].name);
        if (!dup) continue;
        char base[NET_NAME_MAX - 1u], try_name[NET_NAME_LEN + 1];
        unsigned n = 0;
        for (; n + 1u < sizeof base && t->p[s].name[n]; n++) base[n] = t->p[s].name[n];
        base[n] = 0;
        dce_memcpy(try_name, base, n); try_name[n] = '-'; try_name[n + 2u] = 0;
        for (char d = '2'; d <= '9'; d++) { try_name[n + 1u] = d; if (!net_roster_name_held(t, try_name, s)) break; }
        dce_memcpy(t->p[s].name, try_name, n + 3u);
    }
}

static inline unsigned net_roster_put(uint8_t *out, const net_roster_t *r, uint8_t you, uint32_t nonce, uint32_t seed) {
    net_put32(out, nonce); net_put32(out + 4, seed);
    out[8] = r->version; out[9] = you; out[10] = r->humans; out[11] = r->bots; out[12] = r->capacity; out[13] = r->flags;
    for (unsigned i = 0; i < r->humans; i++) {
        uint8_t *e = out + NET_ROSTER_HEAD_BYTES + i * NET_ROSTER_ENTRY_BYTES;
        e[0] = (uint8_t)((r->p[i].link & NET_ROSTER_LINK_MASK) | (r->p[i].ready ? NET_ROSTER_READY : 0u)); e[1] = r->p[i].colour; net_put_name(e + 2, r->p[i].name);
    }
    return NET_ROSTER_HEAD_BYTES + r->humans * (unsigned)NET_ROSTER_ENTRY_BYTES;
}
/* One console takes a seat in a running match: resolved against those sitting (live, or masked in `sitting`), no one else's name or colour moves. name, colour: its own, as HELLO said. */
static inline void net_roster_seat(net_roster_t *r, unsigned slot, unsigned sitting, const char *name, uint8_t colour, uint8_t link, int teams) {
    net_roster_t t; dce_memset(&t, 0, sizeof t);
    uint8_t order[NET_MAX_HUMANS];
    unsigned n = 0;
    for (unsigned s = 0; s < r->humans && s < NET_MAX_HUMANS; s++) if (s != slot && (sitting >> s & 1u)) { t.p[n] = r->p[s]; order[n] = (uint8_t)n; n++; }
    order[n] = (uint8_t)n; t.p[n].colour = colour; t.p[n].link = link;
    for (unsigned c = 0; c < NET_NAME_LEN && name[c]; c++) t.p[n].name[c] = name[c];
    t.humans = (uint8_t)(n + 1u);
    net_roster_resolve_colours(&t, order, teams);
    net_roster_resolve_names(&t, order);
    r->p[slot] = t.p[n];
}

/* Whole message validates before the first write; a stale session or a bad count leaves the old list. */
static inline int net_roster_take(net_roster_t *r, uint32_t nonce, uint32_t seed, const uint8_t *b, unsigned n) {
    if (n < NET_ROSTER_HEAD_BYTES || net_get32(b) != nonce || net_get32(b + 4) != seed) return 0;
    const unsigned humans = b[10], you = b[9], bots = b[11];
    if (!humans || humans > NET_MAX_HUMANS || humans + bots > NET_MAX_PLAYERS || !you || you >= humans ||
        n != NET_ROSTER_HEAD_BYTES + humans * NET_ROSTER_ENTRY_BYTES) return 0;
    if (r->valid && (int8_t)(uint8_t)(b[8] - r->version) < 0) return 0;   /* a late copy of an older list */
    net_roster_t t; dce_memset(&t, 0, sizeof t);
    t.valid = 1; t.version = b[8]; t.you = (uint8_t)you; t.humans = (uint8_t)humans; t.bots = (uint8_t)bots; t.capacity = b[12]; t.flags = b[13];
    for (unsigned i = 0; i < humans; i++) {
        const uint8_t *e = b + NET_ROSTER_HEAD_BYTES + i * NET_ROSTER_ENTRY_BYTES;
        t.p[i].link = (uint8_t)(e[0] & NET_ROSTER_LINK_MASK); t.p[i].ready = (e[0] & NET_ROSTER_READY) != 0; t.p[i].colour = e[1]; net_get_name(t.p[i].name, e + 2);
    }
    *r = t;
    return 1;
}
#endif

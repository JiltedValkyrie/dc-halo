/* The console game list of the Chupathingy service (its author's format, 2026-11-19; her call: we do what it says). One plain HTTP GET, no TLS, no certificate, no clock:
 *   GET http://WARTHOG_LIST_HOST/v1/console/games
 *   warthog-list 1 N          the format's version (1) and the number of game lines
 *   <game line> x N           tab separated, lines end with \n only, ASCII, at most 255 bytes a line, at most 64 games
 *   end                       a body without it was cut short: nothing of it is shown
 * A game line's fields, in order (fields after the thirteenth are ignored, the 11th to 13th are read for the report only: the service adds new ones only at the end):
 *   invite (64 hex), name, map, engine (1 CTF, 2 Slayer, 3 Oddball, 4 King, 5 Race, 0 unknown), gametype (shown, never judged), players, maximum, network version, region,
 *   state (open / playing: may be joined; full: shown as full; closed and any other word: not shown).
 * The service adds platform, hosting (official / dedicated / player) and protocol (delta / opence) after the tenth (delta.md "The host's fields"): read for the report only (XPKINDS), never judged.
 * A join is halo://join/<invite>, the same invite the tunnel route takes (crossplay_route_join). A listing is discovery data and plain HTTP proves nothing about who sent it:
 * CP_REASON_CANDIDATE still has to pass the tunnel's admission, as before. The host is named in ONE place, here, and is always a name, never an address.
 * The rows a console may join are judged here from crossplay_limits.h (broadband: network version 41 or 42, Slayer, bloodgulch or hangemhigh, at most 8 slots) and
 * crossplay_modem_limits.h (modem: 42 only, Slayer, hangemhigh, at most 2 slots) until the service filters for the console itself.
 * Streaming, as crossplay_catalog.c: no body buffer and no line buffer, every byte is kept in a bounded field or dropped. Worker owned. Plain C, host testable.
 * Alignment: bytes in, crossplay_row_t rows (char / uint16 / uint8 members on their natural alignment) out; no cast of the reply to a wider type. */
#ifndef DCE_CROSSPLAY_WARTHOG_H
#define DCE_CROSSPLAY_WARTHOG_H
#include <stddef.h>
#include <stdint.h>
#include "crossplay_catalog.h"
#include "crossplay_fetch.h"

#define WARTHOG_LIST_HOST "warthog.milenko.org"   /* moves to warthog.chupathingy.org: change it here only */
#define WARTHOG_LIST_PATH "/v1/console/games"
#define WARTHOG_LIST_PORT 80u
#define WARTHOG_LIST_VERSION 1u
#define WARTHOG_GAMES_MAX 64u
#define WARTHOG_LINE_MAX 255u    /* bytes before the \n */
#define WARTHOG_BODY_MAX ((WARTHOG_GAMES_MAX + 1u) * (WARTHOG_LINE_MAX + 1u))   /* 16,640 B: the header, 64 full lines and "end"; a longer body is refused */
#define WARTHOG_FETCH_TIMEOUT_MS 30000u

enum { WARTHOG_HEAD, WARTHOG_GAMES, WARTHOG_ENDED, WARTHOG_BAD };   /* phase */
enum { WARTHOG_STATE_HIDDEN, WARTHOG_STATE_OPEN, WARTHOG_STATE_PLAYING, WARTHOG_STATE_FULL };

typedef struct {
    crossplay_catalog_t c;    /* the rows, the counters and the limits, as the provider and the report read them (its own parser state is not used) */
    char head[32];            /* the first line */
    char word[8];             /* the state field */
    char kind[12];            /* the hosting / protocol field being read (fields 12 and 13): classes in crossplay_catalog.h */
    uint16_t declared;        /* N of the header */
    uint8_t phase, head_len, word_len, hex_bad, tabs, kind_len;
} crossplay_warthog_t;

void crossplay_warthog_init(crossplay_warthog_t *, crossplay_row_t *rows, unsigned capacity, int route_available, const crossplay_limits_t *);
int crossplay_warthog_feed(crossplay_warthog_t *, const void *, size_t);   /* CP_OK or CP_ERR_TOO_LARGE */
/* CP_OK: the header, every declared game line and "end" arrived (no game at all is an answer). CP_ERR_NO_VALID_ROWS: not this format or not version 1.
 * CP_ERR_TRUNCATED: no "end", or fewer / more game lines than the header said. */
int crossplay_warthog_finish(crossplay_warthog_t *);

/* Worker only. One anonymous plain HTTP GET (crossplay_fetch_t: seed and ca are not read; port 0 = 80). Returns DB_ERR_*. */
int crossplay_http_get(const crossplay_fetch_t *, crossplay_fetch_stats_t *);
#endif

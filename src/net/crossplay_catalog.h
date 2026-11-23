/* Bounded streaming reader for the public crossplay game list (tab separated,
 * one game a line, 8 to 24 fields). Worker owned; no heap, no line buffer: each
 * byte is either kept in a bounded field or skipped, so a long roster costs
 * nothing. A listing is discovery data, never a gameplay ticket: the reason says
 * why a row cannot join, and CP_REASON_CANDIDATE still has to pass admission. */
#ifndef DCE_CROSSPLAY_CATALOG_H
#define DCE_CROSSPLAY_CATALOG_H
#include <stddef.h>
#include <stdint.h>
#include "crossplay_limits.h"

#define CROSSPLAY_INVITE_LEN 64
#define CROSSPLAY_BODY_MAX (64u * 1024u)
#define CROSSPLAY_LINE_MAX 4096u
#define CROSSPLAY_SCAN_MAX 256u
#define CROSSPLAY_STALE_AGE 600u /* seconds the list says it last heard the host */

enum crossplay_reason { /* worst first; rows rank by this, higher kept first */
    CP_REASON_CLOSED,
    CP_REASON_STALE,
    CP_REASON_VERSION,
    CP_REASON_DEDICATED,
    CP_REASON_CAPACITY,
    CP_REASON_MODE,
    CP_REASON_MAP,
    CP_REASON_MODEM_VEHICLES, /* over crossplay_modem_limits.h; only on a modem link */
    CP_REASON_MODEM_MODE,
    CP_REASON_MODEM_PLAYERS,
    CP_REASON_FULL,
    CP_REASON_MODEM,     /* a modem console may not join this row */
    CP_REASON_ROUTE,     /* fits the profile; invite transport is not available */
    CP_REASON_CANDIDATE, /* may try admission; NOT verified compatible */
    CP_REASON_COUNT
};
/* The console list's hosting and protocol words (fields 12 and 13 of a line, after the tenth: delta.md "The host's fields"); 0 = the line had none. */
enum { CP_HOST_NONE, CP_HOST_OFFICIAL, CP_HOST_DEDICATED, CP_HOST_PLAYER, CP_HOST_OTHER, CP_HOST_COUNT };
enum { CP_PROTO_NONE, CP_PROTO_DELTA, CP_PROTO_OPENCE, CP_PROTO_OTHER, CP_PROTO_COUNT };
static inline const char *crossplay_host_name(unsigned h) {   /* the serial rows' words */
    static const char *const n[CP_HOST_COUNT] = { "none", "official", "dedicated", "player", "other" };
    return n[h < CP_HOST_COUNT ? h : CP_HOST_OTHER];
}
static inline const char *crossplay_proto_name(unsigned p) {
    static const char *const n[CP_PROTO_COUNT] = { "none", "delta", "opence", "other" };
    return n[p < CP_PROTO_COUNT ? p : CP_PROTO_OTHER];
}
#define CP_VERSION_HIST 8u /* distinct network versions the report counts; more go to version_other */
enum crossplay_error {
    CP_OK, CP_ERR_EMPTY_BODY, CP_ERR_TOO_LARGE, CP_ERR_TRUNCATED, CP_ERR_NO_VALID_ROWS
};
typedef struct {
    char invite[CROSSPLAY_INVITE_LEN + 1]; /* whole lowercase hex; the row's identity */
    char name[33], map[33], gametype[25]; /* printable ASCII after sanitising */
    uint16_t version, age;
    uint8_t engine, players, capacity, reason, official, hosting, protocol; /* hosting / protocol: CP_HOST_* / CP_PROTO_* (the warthog list only) */
} crossplay_row_t;
typedef struct {
    crossplay_row_t *rows;   /* caller owned; capacity rows */
    const crossplay_limits_t *limits;
    unsigned capacity;
    uint32_t body_bytes;
    uint16_t lines, malformed, duplicates, oversized, unscanned;
    uint16_t reasons[CP_REASON_COUNT]; /* every valid row, not only the kept ones */
    /* The report's histograms (the warthog list; every well formed line, kept or not): the network versions by value, and the hosting / protocol words. */
    uint16_t version_value[CP_VERSION_HIST], version_count[CP_VERSION_HIST], version_other;
    uint16_t hosting[CP_HOST_COUNT], protocol[CP_PROTO_COUNT];
    uint16_t count;
    uint16_t pinned;         /* set by the provider for the report: kept rows that carry a disc pin's key hash */
    uint8_t background;      /* set by the provider for the report: the page's own refetch, not a REFRESH press */
    uint8_t route_available, overflow, unterminated, modem;
    /* Parser state. */
    crossplay_row_t work;
    uint32_t line_bytes;
    uint16_t field, field_len;
    uint32_t number;
    uint8_t number_ok, line_bad, utf8_left, teams_seen, dedicated, open;
    uint8_t have_open;
} crossplay_catalog_t;

/* route_available: nonzero only when a real invite route is linked. Without it
 * a row that fits is CP_REASON_ROUTE; a row is never promoted by its label. */
void crossplay_catalog_init(crossplay_catalog_t *, crossplay_row_t *rows, unsigned capacity, int route_available, const crossplay_limits_t *);
/* Any chunking gives the same result. Returns CP_ERR_TOO_LARGE once over budget. */
int crossplay_catalog_feed(crossplay_catalog_t *, const void *, size_t);
/* CP_OK or a distinct failure; an empty list (0 bytes) is CP_ERR_EMPTY_BODY so the
 * menu can tell it from a broken reply. Partial views: overflow/unscanned nonzero. */
int crossplay_catalog_finish(crossplay_catalog_t *);
/* Joinable first, then each refusal, best first; list order within each. Stable. */
/* Call after init on a modem link; applies the table's modem limits. */
void crossplay_catalog_set_modem(crossplay_catalog_t *, int modem);
void crossplay_catalog_sort(crossplay_catalog_t *);
const char *crossplay_engine_name(unsigned engine);
/* Finds the row by whole invite; NULL when a refresh removed it. */
const crossplay_row_t *crossplay_catalog_find(const crossplay_catalog_t *, const char *invite);
#endif

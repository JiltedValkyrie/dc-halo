/* See crossplay_catalog.h. Field order is the public list's: invite, name, map,
 * engine, players, maximum, open, version, age, score, teams, roster, region,
 * platform, hosting, protocol, machines, gametype, capabilities, map title, pack,
 * tag, playlist, dedicated label. Stricter than a C atoi reader: a bad required
 * number or invite drops the row. */
#include "crossplay_catalog.h"
#include "crossplay_modem_limits.h"
#include <string.h>

enum { F_INVITE, F_NAME, F_MAP, F_ENGINE, F_PLAYERS, F_MAXIMUM, F_OPEN, F_VERSION, F_AGE,
       F_HOSTING = 14, F_GAMETYPE = 17, F_LABEL = 23, F_REQUIRED = 8 };
#define CP_NUMBER_MAX 65535u

static void line_reset(crossplay_catalog_t *c) {
    memset(&c->work, 0, sizeof c->work);
    c->line_bytes = 0; c->field = 0; c->field_len = 0; c->number = 0; c->number_ok = 0;
    c->line_bad = 0; c->utf8_left = 0; c->dedicated = 0; c->open = 0; c->have_open = 0;
}

void crossplay_catalog_init(crossplay_catalog_t *c, crossplay_row_t *rows, unsigned capacity, int route_available, const crossplay_limits_t *limits) {
    memset(c, 0, sizeof *c);
    c->rows = rows; c->capacity = capacity; c->limits = limits;
    c->route_available = route_available ? 1 : 0;
}

static uint8_t row_reason(const crossplay_catalog_t *c) {
    const crossplay_row_t *r = &c->work;
    if (!c->open) return CP_REASON_CLOSED;
    if (r->age > CROSSPLAY_STALE_AGE) return CP_REASON_STALE;
    const crossplay_limits_t *l = c->limits;
    if (r->version != l->network_version &&
        (c->modem || !l->broadband_version || r->version != l->broadband_version)) return CP_REASON_VERSION;
    if (c->modem) {
        const unsigned verdict = crossplay_modem_judge(r->capacity, r->engine, r->map, 0);
        if (verdict == CROSSPLAY_MODEM_PLAYERS) return CP_REASON_MODEM_PLAYERS;
        if (verdict == CROSSPLAY_MODEM_MODE) return CP_REASON_MODEM_MODE;
        if (verdict == CROSSPLAY_MODEM_VEHICLES) return CP_REASON_MODEM_VEHICLES;
    }
    if (c->dedicated && !l->allow_dedicated) return CP_REASON_DEDICATED;
    if (r->capacity > l->max_capacity) return CP_REASON_CAPACITY;
    if (r->engine >= 32 || !(l->modes & CROSSPLAY_MODE_BIT(r->engine))) return CP_REASON_MODE;
    unsigned m = 0;
    while (m < l->map_count && strcmp(r->map, l->maps[m])) m++;
    if (m == l->map_count) return CP_REASON_MAP;
    if (r->players >= r->capacity) return CP_REASON_FULL;
    return c->route_available ? CP_REASON_CANDIDATE : CP_REASON_ROUTE;
}

static void row_store(crossplay_catalog_t *c) {
    crossplay_row_t *w = &c->work;
    for (unsigned i = 0; i < c->count; i++)
        if (!strcmp(c->rows[i].invite, w->invite)) { c->duplicates++; return; }
    w->reason = row_reason(c);
    c->reasons[w->reason]++;
    if (c->count < c->capacity) { c->rows[c->count++] = *w; return; }
    /* Bounded view: replace the lowest ranked row only with a better one. */
    unsigned worst = 0;
    for (unsigned i = 1; i < c->capacity; i++)
        if (c->rows[i].reason < c->rows[worst].reason) worst = i;
    c->overflow = 1;
    if (w->reason > c->rows[worst].reason) c->rows[worst] = *w;
}

static void field_end(crossplay_catalog_t *c) {
    crossplay_row_t *w = &c->work;
    const uint32_t n = c->number;
    const int ok = c->number_ok;
    switch (c->field) {
    case F_INVITE: if (c->field_len != CROSSPLAY_INVITE_LEN) c->line_bad = 1; break;
    case F_ENGINE: if (!ok || n > 255) c->line_bad = 1; else w->engine = (uint8_t)n; break;
    case F_PLAYERS: if (!ok || n > 255) c->line_bad = 1; else w->players = (uint8_t)n; break;
    case F_MAXIMUM: if (!ok || n > 255 || !n) c->line_bad = 1; else w->capacity = (uint8_t)n; break;
    case F_OPEN: if (!ok || n > 1) c->line_bad = 1; else { c->open = (uint8_t)n; c->have_open = 1; } break;
    case F_VERSION: if (!ok) c->line_bad = 1; else w->version = (uint16_t)n; break;
    case F_AGE: if (c->field_len && ok) w->age = (uint16_t)n; break; /* optional */
    default: break;
    }
    c->field++; c->field_len = 0; c->number = 0; c->number_ok = 0; c->utf8_left = 0;
}

/* Non-ASCII collapses to one '?' a character; bad UTF-8 cannot widen the field. */
static void text_byte(char *out, size_t size, uint16_t *len, uint8_t *left, uint8_t b) {
    char ch;
    if (*left) {
        if ((b & 0xC0) == 0x80) { --*left; return; }
        *left = 0; /* cut sequence: this byte is judged by itself */
    }
    if (b < 0x20 || b == 0x7F) ch = '?';
    else if (b < 0x80) ch = (char)b;
    else { ch = '?'; *left = (b & 0xE0) == 0xC0 ? 1 : (b & 0xF0) == 0xE0 ? 2 : (b & 0xF8) == 0xF0 ? 3 : 0; }
    if ((size_t)*len + 1 < size) { out[*len] = ch; out[*len + 1] = 0; ++*len; }
}

static void field_byte(crossplay_catalog_t *c, uint8_t b) {
    crossplay_row_t *w = &c->work;
    switch (c->field) {
    case F_INVITE:
        if (c->field_len >= CROSSPLAY_INVITE_LEN) { c->line_bad = 1; break; }
        if (b >= 'A' && b <= 'F') b = (uint8_t)(b + 32);
        if (!((b >= '0' && b <= '9') || (b >= 'a' && b <= 'f'))) { c->line_bad = 1; break; }
        w->invite[c->field_len++] = (char)b;
        return;
    case F_NAME: text_byte(w->name, sizeof w->name, &c->field_len, &c->utf8_left, b); return;
    case F_MAP:
        /* Keep the leaf only, so a long path costs nothing. An over-long or
         * non-ASCII leaf can only be "unsupported": 0xFFFF holds it empty. */
        if (c->field_len == 0xFFFF) return;
        if (b == 0x5C || b == '/') { c->field_len = 0; w->map[0] = 0; return; }
        if (b < 0x20 || b > 0x7E || c->field_len + 1u >= sizeof w->map) { w->map[0] = 0; c->field_len = 0xFFFF; return; }
        w->map[c->field_len++] = (char)b; w->map[c->field_len] = 0;
        return;
    case F_GAMETYPE: text_byte(w->gametype, sizeof w->gametype, &c->field_len, &c->utf8_left, b); return;
    case F_ENGINE: case F_PLAYERS: case F_MAXIMUM: case F_OPEN: case F_VERSION: case F_AGE:
        if (!c->field_len) c->number_ok = 1;
        c->field_len = 1;
        if (b < '0' || b > '9') { c->number_ok = 0; return; }
        if (c->number_ok) {
            c->number = c->number * 10u + (uint32_t)(b - '0');
            if (c->number > CP_NUMBER_MAX) c->number_ok = 0;
        }
        return;
    case F_HOSTING:
        { static const char word[] = "dedicated"; /* exact match; short state in field_len */
          if (c->field_len < sizeof word - 1 && b == (uint8_t)word[c->field_len]) c->field_len++;
          else c->field_len = 0xFFFF;
          if (c->field_len == sizeof word - 1) c->dedicated = 2; else if (c->dedicated == 2) c->dedicated = 0; }
        return;
    case F_LABEL:
        { static const char word[] = "opence_server";
          if (c->field_len < sizeof word - 1 && b == (uint8_t)word[c->field_len]) c->field_len++;
          else c->field_len = 0xFFFF;
          if (c->field_len == sizeof word - 1) c->dedicated = 2; else if (c->dedicated == 2) c->dedicated = 0; }
        return;
    default: return; /* roster and the rest: skipped, never stored */
    }
}

static void line_end(crossplay_catalog_t *c) {
    const uint8_t latch = c->dedicated == 2; /* last word field that matched in full */
    if (c->line_bytes) {
        c->lines++;
        if (c->lines > CROSSPLAY_SCAN_MAX) c->unscanned++;
        else if (c->line_bytes > CROSSPLAY_LINE_MAX) c->oversized++;
        else {
            field_end(c);
            if (c->dedicated == 2 || latch) c->dedicated = 1;
            if (c->line_bad || c->field < F_REQUIRED || !c->have_open) c->malformed++;
            else row_store(c);
        }
    }
    line_reset(c);
}

int crossplay_catalog_feed(crossplay_catalog_t *c, const void *data, size_t size) {
    const uint8_t *p = data;
    if (size > CROSSPLAY_BODY_MAX || c->body_bytes + size > CROSSPLAY_BODY_MAX) {
        c->body_bytes = CROSSPLAY_BODY_MAX + 1u;
        return CP_ERR_TOO_LARGE;
    }
    c->body_bytes += (uint32_t)size;
    for (size_t i = 0; i < size; i++) {
        const uint8_t b = p[i];
        if (b == '\n') { line_end(c); continue; }
        if (c->line_bytes <= CROSSPLAY_LINE_MAX) c->line_bytes++;
        if (c->line_bytes > CROSSPLAY_LINE_MAX || b == '\r') continue;
        if (b == '\t') {
            if (c->field < 24) {
                const uint8_t kept = c->dedicated == 2;
                field_end(c);
                if (kept) c->dedicated = 1;
            }
            continue;
        }
        if (c->field < 24) field_byte(c, b);
    }
    return CP_OK;
}

int crossplay_catalog_finish(crossplay_catalog_t *c) {
    unsigned valid = 0;
    if (c->body_bytes > CROSSPLAY_BODY_MAX) return CP_ERR_TOO_LARGE;
    if (!c->body_bytes) return CP_ERR_EMPTY_BODY;
    if (c->line_bytes) { /* no final newline: never present a cut row as complete */
        c->unterminated = 1;
        line_reset(c);
        return CP_ERR_TRUNCATED;
    }
    for (unsigned i = 0; i < CP_REASON_COUNT; i++) valid += c->reasons[i];
    return valid ? CP_OK : CP_ERR_NO_VALID_ROWS;
}

void crossplay_catalog_set_modem(crossplay_catalog_t *c, int modem) { c->modem = modem ? 1 : 0; }
void crossplay_catalog_sort(crossplay_catalog_t *c) {
    for (unsigned i = 1; i < c->count; i++) {
        crossplay_row_t row;
        unsigned j = i;
        if (c->rows[i - 1].reason >= c->rows[i].reason) continue;
        row = c->rows[i];
        while (j && c->rows[j - 1].reason < row.reason) { c->rows[j] = c->rows[j - 1]; j--; }
        c->rows[j] = row;
    }
}
const char *crossplay_engine_name(unsigned engine) {
    static const char *const names[] = { "CTF", "SLAYER", "ODDBALL", "KING OF THE HILL", "RACE" };
    return engine >= 1 && engine <= 5 ? names[engine - 1] : "UNKNOWN";
}

const crossplay_row_t *crossplay_catalog_find(const crossplay_catalog_t *c, const char *invite) {
    for (unsigned i = 0; i < c->count; i++)
        if (!strcmp(c->rows[i].invite, invite)) return &c->rows[i];
    return NULL;
}

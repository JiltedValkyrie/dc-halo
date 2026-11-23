/* See crossplay_warthog.h: the reader of the console game list. The shape is crossplay_catalog.c's (one byte at a time, bounded fields, a bad required field drops the
 * line); the format and the judging of the state word are this list's. */
#include "crossplay_warthog.h"
#include "crossplay_modem_limits.h"
#include <string.h>

enum { W_INVITE, W_NAME, W_MAP, W_ENGINE, W_GAMETYPE, W_PLAYERS, W_MAXIMUM, W_NETVER, W_REGION, W_STATE, W_FIELDS,   /* W_FIELDS: the fields every line must have */
       W_PLATFORM = W_FIELDS, W_HOSTING, W_PROTOCOL, W_END };   /* after the tenth: read when the service sends them, a line without them is as good */

static void line_reset(crossplay_warthog_t *w) {
    crossplay_catalog_t *c = &w->c;
    memset(&c->work, 0, sizeof c->work);
    c->line_bytes = 0; c->field = 0; c->field_len = 0; c->number = 0; c->number_ok = 0; c->line_bad = 0;
    w->word_len = 0; w->hex_bad = 0; w->tabs = 0; w->kind_len = 0;
}

void crossplay_warthog_init(crossplay_warthog_t *w, crossplay_row_t *rows, unsigned capacity, int route_available, const crossplay_limits_t *limits) {
    memset(w, 0, sizeof *w);
    crossplay_catalog_init(&w->c, rows, capacity, route_available, limits);
}

static unsigned state_of(const crossplay_warthog_t *w) {
    static const char *const words[] = { "open", "playing", "full" };
    for (unsigned i = 0; i < sizeof words / sizeof words[0]; i++)
        if (w->word_len == strlen(words[i]) && !memcmp(w->word, words[i], w->word_len)) return WARTHOG_STATE_OPEN + i;
    return WARTHOG_STATE_HIDDEN;   /* closed, and a word this reader does not know */
}

/* The same order of refusals as crossplay_catalog.c row_reason; the list has no age and no hosting field. */
static uint8_t row_reason(const crossplay_warthog_t *w, unsigned state) {
    const crossplay_catalog_t *c = &w->c;
    const crossplay_row_t *r = &c->work;
    const crossplay_limits_t *l = c->limits;
    if (r->version != l->network_version &&
        (c->modem || !l->broadband_version || r->version != l->broadband_version)) return CP_REASON_VERSION;
    if (c->modem) {
        const unsigned verdict = crossplay_modem_judge(r->capacity, r->engine, r->map, 0);
        if (verdict == CROSSPLAY_MODEM_PLAYERS) return CP_REASON_MODEM_PLAYERS;
        if (verdict == CROSSPLAY_MODEM_MODE) return CP_REASON_MODEM_MODE;
        if (verdict == CROSSPLAY_MODEM_VEHICLES) return CP_REASON_MODEM_VEHICLES;
    }
    if (r->capacity > l->max_capacity) return CP_REASON_CAPACITY;
    if (r->engine >= 32 || !(l->modes & CROSSPLAY_MODE_BIT(r->engine))) return CP_REASON_MODE;
    unsigned m = 0;
    while (m < l->map_count && strcmp(r->map, l->maps[m])) m++;
    if (m == l->map_count) return CP_REASON_MAP;
    if (state == WARTHOG_STATE_FULL || r->players >= r->capacity) return CP_REASON_FULL;
    return c->route_available ? CP_REASON_CANDIDATE : CP_REASON_ROUTE;
}

static void row_store(crossplay_warthog_t *w) {
    crossplay_catalog_t *c = &w->c;
    crossplay_row_t *r = &c->work;
    const unsigned state = state_of(w);
    if (state == WARTHOG_STATE_HIDDEN) { c->reasons[CP_REASON_CLOSED]++; return; }   /* counted, never shown */
    for (unsigned i = 0; i < c->count; i++)
        if (!strcmp(c->rows[i].invite, r->invite)) { c->duplicates++; return; }
    r->reason = row_reason(w, state);
    c->reasons[r->reason]++;
    if (c->count < c->capacity) c->rows[c->count++] = *r;
    else c->overflow = 1;
}

/* A hosting / protocol word to its class: `first` + the word's index in `words`, `other` for any other word, 0 for none. */
static uint8_t word_class(const crossplay_warthog_t *w, const char *const *words, unsigned count, uint8_t first, uint8_t other) {
    if (!w->kind_len) return 0;
    for (unsigned i = 0; i < count; i++)
        if (w->kind_len == strlen(words[i]) && !memcmp(w->kind, words[i], w->kind_len)) return (uint8_t)(first + i);
    return other;
}

/* The report's histograms: one count for the line's network version (CP_VERSION_HIST distinct values, the rest in version_other), its hosting and its protocol word. */
static void tally(crossplay_catalog_t *c) {
    const crossplay_row_t *r = &c->work;
    unsigned i = 0;
    while (i < CP_VERSION_HIST && c->version_count[i] && c->version_value[i] != r->version) i++;
    if (i == CP_VERSION_HIST) c->version_other++;
    else { c->version_value[i] = r->version; c->version_count[i]++; }
    c->hosting[r->hosting]++; c->protocol[r->protocol]++;
}

static void field_end(crossplay_warthog_t *w) {
    crossplay_catalog_t *c = &w->c;
    crossplay_row_t *r = &c->work;
    const uint32_t n = c->number;
    const int ok = c->number_ok;
    switch (c->field) {
    case W_INVITE: if (c->field_len != CROSSPLAY_INVITE_LEN || w->hex_bad) c->line_bad = 1; break;
    case W_ENGINE: if (!ok || n > 255) c->line_bad = 1; else r->engine = (uint8_t)n; break;
    case W_PLAYERS: if (!ok || n > 255) c->line_bad = 1; else r->players = (uint8_t)n; break;
    case W_MAXIMUM: if (!ok || n > 255 || !n) c->line_bad = 1; else r->capacity = (uint8_t)n; break;
    case W_NETVER: if (!ok) c->line_bad = 1; else r->version = (uint16_t)n; break;
    case W_HOSTING: { static const char *const words[] = { "official", "dedicated", "player" };
        r->hosting = word_class(w, words, 3, CP_HOST_OFFICIAL, CP_HOST_OTHER); break; }
    case W_PROTOCOL: { static const char *const words[] = { "delta", "opence" };
        r->protocol = word_class(w, words, 2, CP_PROTO_DELTA, CP_PROTO_OTHER); break; }
    default: break;
    }
    if (c->field < W_END) c->field++;
    c->field_len = 0; c->number = 0; c->number_ok = 0; w->kind_len = 0;
}

static void text_byte(char *out, size_t size, uint16_t *len, uint8_t b) {   /* printable ASCII already; a longer field is cut */
    if ((size_t)*len + 1 < size) { out[*len] = (char)b; out[*len + 1] = 0; ++*len; }
}

static void field_byte(crossplay_warthog_t *w, uint8_t b) {
    crossplay_catalog_t *c = &w->c;
    crossplay_row_t *r = &c->work;
    switch (c->field) {
    case W_INVITE:   /* kept as it came for the first bytes: the last line, "end", arrives here too */
        if (c->field_len >= CROSSPLAY_INVITE_LEN) { w->hex_bad = 1; return; }
        if (b >= 'A' && b <= 'F') b = (uint8_t)(b + 32);
        if (!((b >= '0' && b <= '9') || (b >= 'a' && b <= 'f'))) w->hex_bad = 1;
        r->invite[c->field_len++] = (char)b;
        return;
    case W_NAME: text_byte(r->name, sizeof r->name, &c->field_len, b); return;
    case W_MAP:   /* the leaf only; an over-long leaf can only be "unsupported": 0xFFFF holds it empty (crossplay_catalog.c) */
        if (c->field_len == 0xFFFF) return;
        if (b == 0x5C || b == '/') { c->field_len = 0; r->map[0] = 0; return; }
        if (c->field_len + 1u >= sizeof r->map) { r->map[0] = 0; c->field_len = 0xFFFF; return; }
        r->map[c->field_len++] = (char)b; r->map[c->field_len] = 0;
        return;
    case W_GAMETYPE: text_byte(r->gametype, sizeof r->gametype, &c->field_len, b); return;
    case W_ENGINE: case W_PLAYERS: case W_MAXIMUM: case W_NETVER:
        if (!c->field_len) c->number_ok = 1;
        c->field_len = 1;
        if (b < '0' || b > '9') { c->number_ok = 0; return; }
        if (c->number_ok) {
            c->number = c->number * 10u + (uint32_t)(b - '0');
            if (c->number > 65535u) c->number_ok = 0;
        }
        return;
    case W_HOSTING: case W_PROTOCOL:   /* a word longer than any known one is "other" (kind_len 0xFF) */
        if (w->kind_len < sizeof w->kind) w->kind[w->kind_len++] = (char)b;
        else w->kind_len = 0xFF;
        return;
    case W_STATE:
        if (w->word_len < sizeof w->word) w->word[w->word_len++] = (char)b;
        else w->word_len = 0xFF;   /* longer than any word known here: hidden */
        return;
    default: return;   /* region, the platform and every later field: read past, never stored */
    }
}

/* "warthog-list 1 N": the version must be ours; N is 0..65535 (more than WARTHOG_GAMES_MAX lines are counted, not kept). Anything after N on the line is ignored. */
static void head_end(crossplay_warthog_t *w) {
    static const char magic[] = "warthog-list 1 ";
    const unsigned n = sizeof magic - 1u;
    uint32_t count = 0;
    unsigned i = n;
    w->phase = WARTHOG_BAD;
    if (w->head_len <= n || memcmp(w->head, magic, n)) return;
    for (; i < w->head_len && w->head[i] >= '0' && w->head[i] <= '9'; i++) {
        count = count * 10u + (uint32_t)(w->head[i] - '0');
        if (count > 65535u) return;
    }
    if (i == n || (i < w->head_len && w->head[i] != ' ')) return;
    w->declared = (uint16_t)count;
    w->phase = WARTHOG_GAMES;
}

static void line_end(crossplay_warthog_t *w) {
    crossplay_catalog_t *c = &w->c;
    if (w->phase == WARTHOG_HEAD) { head_end(w); line_reset(w); return; }
    if (w->phase == WARTHOG_GAMES && c->line_bytes) {
        if (!w->tabs && c->line_bytes == 3 && !memcmp(c->work.invite, "end", 3)) w->phase = WARTHOG_ENDED;
        else {
            c->lines++;
            if (c->lines > WARTHOG_GAMES_MAX) c->unscanned++;
            else if (c->line_bytes > WARTHOG_LINE_MAX) c->oversized++;
            else {
                field_end(w);
                if (c->line_bad || c->field < W_FIELDS) c->malformed++;
                else { tally(c); row_store(w); }
            }
        }
    }
    line_reset(w);
}

int crossplay_warthog_feed(crossplay_warthog_t *w, const void *data, size_t size) {
    crossplay_catalog_t *c = &w->c;
    const uint8_t *p = data;
    if (size > WARTHOG_BODY_MAX || c->body_bytes + size > WARTHOG_BODY_MAX) {
        c->body_bytes = WARTHOG_BODY_MAX + 1u;
        return CP_ERR_TOO_LARGE;
    }
    c->body_bytes += (uint32_t)size;
    for (size_t i = 0; i < size; i++) {
        const uint8_t b = p[i];
        if (b == '\n') { line_end(w); continue; }
        if (w->phase == WARTHOG_HEAD) {
            if (w->head_len < sizeof w->head) w->head[w->head_len++] = (char)b;
            continue;
        }
        if (w->phase != WARTHOG_GAMES) continue;   /* after "end", or not this format: nothing more is read */
        if (c->line_bytes <= WARTHOG_LINE_MAX) c->line_bytes++;
        if (c->line_bytes > WARTHOG_LINE_MAX) continue;
        if (b == '\t') { w->tabs = 1; field_end(w); continue; }
        if (b < 0x20 || b > 0x7E) { c->line_bad = 1; continue; }   /* ASCII only; a \r is not a line end here */
        field_byte(w, b);
    }
    return CP_OK;
}

int crossplay_warthog_finish(crossplay_warthog_t *w) {
    crossplay_catalog_t *c = &w->c;
    if (c->body_bytes > WARTHOG_BODY_MAX) return CP_ERR_TOO_LARGE;
    if (w->phase == WARTHOG_HEAD || w->phase == WARTHOG_BAD) return CP_ERR_NO_VALID_ROWS;
    if (w->phase != WARTHOG_ENDED) { c->unterminated = 1; return CP_ERR_TRUNCATED; }   /* no "end": cut short, nothing of it is shown */
    return c->lines == w->declared ? CP_OK : CP_ERR_TRUNCATED;
}

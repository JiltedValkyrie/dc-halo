/* See crossplay_provider.h. Follows directory_runtime's owner/worker rules: the worker
 * owns the job until done is set; only the menu thread reads the published list. */
#include "crossplay_provider.h"
#include "crossplay_limits.h"
#include "crossplay_route.h"
#include "crossplay_official.h"
#include "crossplay_modem_limits.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    crossplay_catalog_t catalog;
    crossplay_fetch_stats_t stats;
    uint8_t ca[2048];
    void *thread;
    crossplay_row_t *rows;
    volatile int cancel, done;
    int modem;
    int error;
} job_t;

static job_t *job;
static crossplay_row_t *list;      /* sorted, joinable first; menu thread */
static unsigned list_count;
static directory_browser_view_t view;
static int wanted;
static uint8_t have_started, partial;
static uint32_t started_ms, published_ms, requests, generation, tracked_generation;
static uint32_t poll_max_us, frame_max_us, frames, last_frame_us;
static char tracked[CROSSPLAY_INVITE_LEN + 1];
static uint8_t tracked_any;

static int job_cancelled(void *context) { return ((job_t *)context)->cancel; }
static uint32_t job_ms(void *context) { (void)context; return crossplay_platform_ms(); }
static int job_sink(void *user, const void *data, size_t size) {
    job_t *j = user;
    return crossplay_catalog_feed(&j->catalog, data, size) != CP_OK;
}
static void *worker(void *context) {
    job_t *j = context;
    const crossplay_fetch_t fetch = {
        j, job_cancelled, job_ms, crossplay_platform_seed,
        CROSSPLAY_LIST_HOST, CROSSPLAY_LIST_PATH, 0,
        j->ca, crossplay_platform_ca(j->ca, sizeof j->ca), job_sink, j
    };
    crossplay_official_load(); /* once: the disc's pins, read here, off the menu thread */
    crossplay_catalog_init(&j->catalog, j->rows, CROSSPLAY_SCAN_MAX, crossplay_route_available(), crossplay_limits());
    crossplay_catalog_set_modem(&j->catalog, j->modem);
    j->error = crossplay_platform_get(&fetch, &j->stats);
    if (!j->error) {
        const int finish = crossplay_catalog_finish(&j->catalog);
        /* An empty list is an answer. A cut or unreadable one is not. */
        j->error = finish == CP_OK || finish == CP_ERR_EMPTY_BODY ? DB_ERR_NONE : DB_ERR_PROTOCOL;
    } else if (j->catalog.body_bytes > CROSSPLAY_BODY_MAX) j->error = DB_ERR_PROTOCOL;
    if (!j->error) crossplay_catalog_sort(&j->catalog);
    __sync_synchronize();
    j->done = 1;
    return NULL;
}
static void list_free(void) {
    free(list);
    list = NULL; list_count = 0;
}
static void job_free(void) {
    if (!job) return;
    if (job->thread) crossplay_platform_join(job->thread);
    free(job->rows);
    free(job);
    job = NULL;
}
static unsigned page_count(void) { return list_count ? (list_count + CROSSPLAY_PAGE_ROWS - 1u) / CROSSPLAY_PAGE_ROWS : 1u; }
static void fill_page(void) {
    const unsigned first = (unsigned)view.page * CROSSPLAY_PAGE_ROWS;
    view.count = 0;
    for (unsigned i = first; i < list_count && view.count < CROSSPLAY_PAGE_ROWS; i++) {
        const crossplay_row_t *r = &list[i];
        directory_browser_row_t *o = &view.rows[view.count++];
        memset(o, 0, sizeof *o);
        memcpy(o->id, r->invite, sizeof o->id - 1u); /* display only; identity stays the whole invite */
        strcpy(o->name, r->name);
        o->official = r->official;
        strcpy(o->map, r->map);
        snprintf(o->mode, sizeof o->mode, "%s", r->gametype[0] ? r->gametype : crossplay_engine_name(r->engine));
        o->players = r->players; o->capacity = r->capacity;
        o->protocol = DB_PROTOCOL_NATIVE;
        o->version = r->version; o->reason = r->reason;
        o->joinable = r->reason == CP_REASON_CANDIDATE && view.state == DB_READY;
    }
    view.pages = (uint8_t)page_count();
    view.total = (uint16_t)list_count;
    view.partial = partial;
}
/* Which listed row speaks for a pin (security review S3-5, 2026-11-09; networking review C1, 2026-11-09). Anyone can list a row carrying a pinned
 * key hash; only a tunnel join proves it. Only a row whose WHOLE invite is the pin's may speak (rank 2). A row carrying just the hash has no say
 * whatever its reason (a CANDIDATE fake with a bloodgulch map would otherwise put its map and profile on the real server): the pin's own profile
 * stands. Every row with a pinned hash leaves the list: the pin's one row is the only place it shows (a duplicate shown as an ordinary row would
 * hide the real one). Rank 0: the pin's own profile, as if unlisted. */
static int pin_rank(const crossplay_row_t *r, const char *pin_invite) {
    return !memcmp(r->invite, pin_invite, CROSSPLAY_OFFICIAL_INVITE_HEX) ? 2 : 0;
}
#if defined(DCE_XP_MODEM_PROFILE) && DCE_XP_MODEM_PROFILE
/* Modem profile: every pinned server goes first, in pin order, from the list when it is there and
 * from the pin when not. On a modem only a pinned row may stay joinable, and only when its rules
 * are on foot and small (pinned servers slow their stream for a modem). No pins on the disc: a modem
 * joins nothing. Takes rows, may be NULL. */
static crossplay_row_t *official_arrange(crossplay_row_t *rows, unsigned *count) {
    const int modem = crossplay_platform_modem();
    const unsigned pins = crossplay_official_count();
    /* static: 4 rows x 166 B = 664 B off the game thread's stack (official_arrange runs from publish(), once per fetch that ends, on the menu thread).
     * Modem build only; read and written on the menu thread alone. */
    static crossplay_row_t pinned[CROSSPLAY_OFFICIAL_PIN_MAX];
    uint8_t have[CROSSPLAY_OFFICIAL_PIN_MAX] = {0};   /* the rank of the row kept for each pin (pin_rank), 0 = none */
    unsigned kept = 0;
    for (unsigned i = 0; i < *count; i++) {
        const int p = crossplay_official_pin(rows[i].invite);
        if (p >= 0) {   /* pinned hash: never an ordinary row; the best ranked one speaks for its pin */
            const int rank = pin_rank(&rows[i], crossplay_official_get((unsigned)p)->invite);
            if (rank > have[p]) { pinned[p] = rows[i]; have[p] = (uint8_t)rank; }
            continue;
        }
        rows[i].official = 0;
        if (modem && rows[i].reason == CP_REASON_CANDIDATE) rows[i].reason = CP_REASON_MODEM;
        rows[kept++] = rows[i];
    }
    *count = kept;
    if (!pins) return rows;
    crossplay_row_t *out = malloc((kept + pins) * sizeof *out);
    if (!out) { free(rows); *count = 0; return NULL; }
    for (unsigned p = 0; p < pins; p++) {
        const crossplay_official_pin_t *pin = crossplay_official_get(p);
        crossplay_row_t first;
        if (have[p]) {
            first = pinned[p];
            /* The public-list profile refuses a dedicated host; the pin knows this one. Every other refusal stands. */
            if (first.reason == CP_REASON_DEDICATED) first.reason = CP_REASON_CANDIDATE;
        } else {
            memset(&first, 0, sizeof first);
            snprintf(first.map, sizeof first.map, "hangemhigh");
            snprintf(first.gametype, sizeof first.gametype, "Slayer");
            first.version = 42; first.engine = 2; first.capacity = 2;
            first.reason = crossplay_route_available() ? CP_REASON_CANDIDATE : CP_REASON_ROUTE;
        }
        snprintf(first.name, sizeof first.name, "%s", pin->name);
        /* The pinned invite always; a listed copy of the hash has no say in the token. */
        memcpy(first.invite, pin->invite, sizeof first.invite);
        first.official = 1;
        if (modem && first.reason == CP_REASON_CANDIDATE &&
            crossplay_modem_judge(first.capacity, first.engine, first.map, 1) != CROSSPLAY_MODEM_OK) first.reason = CP_REASON_MODEM;
        out[p] = first;
    }
    if (kept) memcpy(out + pins, rows, kept * sizeof *rows);
    *count = kept + pins;
    free(rows);
    return out;
}
#else
/* The official row goes first, from the list when it is there, from the pin when not.
 * On a modem every row is refused, this one too: crossplay is broadband only. Takes rows, may be NULL.
 * Broadband speaks for line 1 of the disc file only (crossplay_official_is). Lines 2 to 4 are not
 * official here: a listed row with their key hash is an ordinary row. Networking review D-2 (2026-11-09):
 * the owner decides whether the broadband build should mark every pin; until then this is the behaviour. */
static crossplay_row_t *official_arrange(crossplay_row_t *rows, unsigned *count) {
    const int modem = crossplay_platform_modem();
    crossplay_row_t first;
    int have = 0;   /* the rank of the row kept for the pin (pin_rank), 0 = none */
    unsigned kept = 0;
    for (unsigned i = 0; i < *count; i++) {
        if (crossplay_official_is(rows[i].invite)) {   /* pinned hash: never an ordinary row; the best ranked one speaks for the pin */
            const int rank = pin_rank(&rows[i], crossplay_official_get(0)->invite);
            if (rank > have) { first = rows[i]; have = rank; }
            continue;
        }
        rows[i].official = 0;
        if (modem && rows[i].reason == CP_REASON_CANDIDATE) rows[i].reason = CP_REASON_MODEM;
        rows[kept++] = rows[i];
    }
    *count = kept;
    if (!crossplay_official_exists()) return rows;
    if (have) {
        /* The public-list profile refuses a dedicated host; the pin knows this one. Every other refusal stands. */
        if (first.reason == CP_REASON_DEDICATED) first.reason = CP_REASON_CANDIDATE;
    } else {
        memset(&first, 0, sizeof first);
        snprintf(first.map, sizeof first.map, "hangemhigh");
        snprintf(first.gametype, sizeof first.gametype, "Slayer");
        first.version = 42; first.engine = 2; first.capacity = 2;
        first.reason = crossplay_route_available() ? CP_REASON_CANDIDATE : CP_REASON_ROUTE;
    }
    const crossplay_official_pin_t *pin = crossplay_official_get(0);
    snprintf(first.name, sizeof first.name, "%s", pin->name);
    /* The pinned invite always; a listed copy of the hash has no say in the token. */
    memcpy(first.invite, pin->invite, sizeof first.invite);
    first.official = 1;
    if (modem && first.reason == CP_REASON_CANDIDATE) first.reason = CP_REASON_MODEM;
    crossplay_row_t *out = malloc((*count + 1u) * sizeof *out);
    if (!out) { free(rows); *count = 0; return NULL; }
    out[0] = first;
    if (*count) memcpy(out + 1, rows, *count * sizeof *rows);
    (*count)++;
    free(rows);
    return out;
}
#endif
static void publish(void) {
    view.error = (uint8_t)job->error;
    view.feed_down = job->error && crossplay_official_exists();
#if defined(DCE_XP_MODEM_PROFILE) && DCE_XP_MODEM_PROFILE
    view.pins = (uint8_t)crossplay_official_count();
#else
    view.pins = (uint8_t)crossplay_official_exists();
#endif
    if (view.feed_down) {
        /* The list failed; the official row still shows and says so. */
        unsigned count = 0;
        list_free();
        list = official_arrange(NULL, &count);
        list_count = count;
        published_ms = crossplay_platform_ms();
        generation++;
        view.state = count ? DB_READY : DB_ERROR;
        view.page = 0;
        fill_page();
    } else if (job->error) {
        view.state = DB_ERROR; list_free();
        fill_page();
    } else {
        unsigned count = job->catalog.count;
        crossplay_row_t *fresh = official_arrange(job->rows, &count);
        job->rows = NULL;
        list_free();
        partial = job->catalog.overflow || job->catalog.unscanned;
        /* Hand back the unused tail before anything else allocates. */
        if (count) {
            crossplay_row_t *small = realloc(fresh, count * sizeof *fresh);
            list = small ? small : fresh;
        } else free(fresh);
        list_count = count;
        published_ms = crossplay_platform_ms();
        generation++;
        view.state = count ? DB_READY : DB_EMPTY;
        if ((unsigned)view.page >= page_count()) view.page = (uint8_t)(page_count() - 1u);
        fill_page();
    }
    view.revision++;
}
void crossplay_provider_refresh(void) {
    const uint32_t now = crossplay_platform_ms();
    view.protocol = DB_PROTOCOL_NATIVE;
    if (job && !job->cancel && !job->done) return; /* one fetch at a time */
    /* A list on screen waits for the next press; back out and in waits for the throttle in poll. */
    if (have_started && (uint32_t)(now - started_ms) < CROSSPLAY_REFRESH_MS && view.state != DB_CANCELLED && view.state != DB_IDLE &&
        view.error != DB_ERR_ENTROPY) return;
    wanted = 1;
    view.state = DB_LOADING; view.error = 0; view.revision++;
    for (unsigned i = 0; i < view.count; i++) view.rows[i].joinable = 0;
}
static void provider_stop(int close_link) {
    wanted = 0;
    if (job) job->cancel = 1;
    else if (close_link) crossplay_platform_link_close();
    list_free();
    partial = 0; tracked_any = 0;
    view.state = DB_CANCELLED; view.count = 0; view.page = 0; view.pages = 1; view.total = 0; view.partial = 0; view.revision++;
}
void crossplay_provider_cancel(void) { provider_stop(1); }
void crossplay_provider_release(void) { provider_stop(0); }
void crossplay_provider_poll(void) {
    if (!wanted && !job && !list) return;
    const uint32_t t0 = crossplay_platform_us();
    if (job) { /* frame time as the worker sees it, for the report */
        if (last_frame_us) { const uint32_t d = t0 - last_frame_us; if (d > frame_max_us) frame_max_us = d; frames++; }
        last_frame_us = t0;
    }
    if (job && job->done) {
        __sync_synchronize();
        const int closed = job->cancel || !wanted;
        const crossplay_fetch_stats_t stats = job->stats;
        const int error = job->error;
        if (!closed) { crossplay_platform_join(job->thread); job->thread = NULL; publish(); wanted = 0; }
        crossplay_platform_report(&stats, &job->catalog, error, poll_max_us, frame_max_us, frames);
        job_free();
        if (closed && !wanted) crossplay_platform_link_close();
        last_frame_us = 0;
    }
    if (wanted && !job && (!have_started || (uint32_t)(crossplay_platform_ms() - started_ms) >= CROSSPLAY_REFRESH_MS)) {
        const int link = crossplay_platform_link();
        if (link == CROSSPLAY_LINK_FAILED) {
            view.state = DB_ERROR; view.error = DB_ERR_NETWORK; view.revision++; wanted = 0;
            crossplay_platform_link_close();
        } else if (link == CROSSPLAY_LINK_UP) {
            job = calloc(1, sizeof *job);
            if (job) job->rows = malloc(CROSSPLAY_SCAN_MAX * sizeof *job->rows);
            if (!job || !job->rows) {
                free(job); job = NULL;
                view.state = DB_ERROR; view.error = DB_ERR_MEMORY; view.revision++; wanted = 0;
            } else {
                job->modem = crossplay_platform_modem();
                have_started = 1; started_ms = crossplay_platform_ms(); requests++;
                poll_max_us = frame_max_us = frames = 0;
                if (crossplay_platform_start(worker, job, &job->thread)) {
                    job_free();
                    view.state = DB_ERROR; view.error = DB_ERR_MEMORY; view.revision++; wanted = 0;
                }
            }
        }
    }
    if (view.state == DB_READY && (uint32_t)(crossplay_platform_ms() - published_ms) >= CROSSPLAY_FRESH_MS) {
        view.state = DB_STALE;
        fill_page();
        view.revision++;
    }
    const uint32_t d = crossplay_platform_us() - t0;
    if (d > poll_max_us) poll_max_us = d;
}
int crossplay_provider_drained(void) { return !job; }
const directory_browser_view_t *crossplay_provider_view(void) { return &view; }
int crossplay_provider_page(int delta) {
    const unsigned pages = page_count();
    if (pages < 2 || (view.state != DB_READY && view.state != DB_STALE && view.state != DB_LOADING)) return 0;
    view.page = (uint8_t)(((unsigned)view.page + (delta < 0 ? pages - 1u : 1u)) % pages);
    fill_page();
    view.revision++;
    tracked_any = 0;
    return 1;
}
int crossplay_provider_track(int menu_row) {
    if (generation != tracked_generation) {
        tracked_generation = generation;
        if (tracked_any) {
            for (unsigned i = 0; i < list_count; i++) {
                if (strcmp(list[i].invite, tracked)) continue;
                const uint8_t page = (uint8_t)(i / CROSSPLAY_PAGE_ROWS);
                if (page != view.page) { view.page = page; fill_page(); view.revision++; }
                return (int)(i % CROSSPLAY_PAGE_ROWS) + 2;
            }
            tracked_any = 0; /* the row went away: the cursor stays where it is, on what is there now */
        }
        if (menu_row >= 2 && menu_row - 2 >= (int)view.count) menu_row = (int)view.count + 1;
    }
    if (menu_row >= 2 && menu_row - 2 < (int)view.count) {
        const unsigned i = (unsigned)view.page * CROSSPLAY_PAGE_ROWS + (unsigned)(menu_row - 2);
        if (i < list_count) { strcpy(tracked, list[i].invite); tracked_any = 1; }
    } else tracked_any = 0;
    return menu_row;
}
int crossplay_provider_select(unsigned row, crossplay_row_t *out) {
    if (!out || view.state != DB_READY || row >= view.count || !view.rows[row].joinable) return 0;
    *out = list[(unsigned)view.page * CROSSPLAY_PAGE_ROWS + row];
    return 1;
}
uint32_t crossplay_provider_requests(void) { return requests; }

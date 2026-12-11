/* See crossplay_provider.h. Follows directory_runtime's owner/worker rules: the worker
 * owns the job until done is set; only the menu thread reads the published list. */
#include "crossplay_provider.h"
#include "crossplay_warthog.h"
#include "crossplay_limits.h"
#include "crossplay_route.h"
#include "crossplay_official.h"
#include "crossplay_modem_limits.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../dce_mem.h"

typedef struct {
    crossplay_warthog_t catalog;   /* the console game list's reader (crossplay_warthog.h); .c is what the report and publish read */
    crossplay_fetch_stats_t stats;
    void *thread;
    crossplay_row_t *rows;
    volatile int cancel, done;
    int modem;
    int error;
    int background;   /* started by the page's own refetch: the rows on screen stay while it runs */
} job_t;

static job_t *job;
static crossplay_row_t *list;      /* sorted, joinable first; menu thread */
static unsigned list_count;
static directory_browser_view_t view;
static int wanted;
static uint8_t have_started, partial, wanted_background;
static uint32_t started_ms, published_ms, requests, generation, tracked_generation;
static uint32_t poll_max_us, frame_max_us, frames, last_frame_us;
static char tracked[CROSSPLAY_INVITE_LEN + 1];
static uint8_t tracked_any;

static int job_cancelled(void *context) { return ((job_t *)context)->cancel; }
static uint32_t job_ms(void *context) { (void)context; return crossplay_platform_ms(); }
static int job_sink(void *user, const void *data, size_t size) {
    job_t *j = user;
    return crossplay_warthog_feed(&j->catalog, data, size) != CP_OK;
}
static void *worker(void *context) {
    job_t *j = context;
    /* Plain HTTP to the list's host by name (crossplay_warthog.h): no seed, no certificate, no clock. */
    const crossplay_fetch_t fetch = {
        j, job_cancelled, job_ms, NULL,
        WARTHOG_LIST_HOST, WARTHOG_LIST_PATH, WARTHOG_LIST_PORT,
        NULL, 0, job_sink, j
    };
    crossplay_official_load(); /* once: the disc's pins, read here, off the menu thread */
    crossplay_warthog_init(&j->catalog, j->rows, WARTHOG_GAMES_MAX, crossplay_route_available(), crossplay_limits());
    crossplay_catalog_set_modem(&j->catalog.c, j->modem);
    j->error = crossplay_platform_get(&fetch, &j->stats);
    if (!j->error) {
        /* A list of no games ("warthog-list 1 0", "end") is an answer. One without its "end", cut or unreadable, is not: nothing of it is shown. */
        j->error = crossplay_warthog_finish(&j->catalog) == CP_OK ? DB_ERR_NONE : DB_ERR_PROTOCOL;
    } else if (j->catalog.c.body_bytes > WARTHOG_BODY_MAX) j->error = DB_ERR_PROTOCOL;
    if (!j->error) crossplay_catalog_sort(&j->catalog.c);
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
        dce_memset(o, 0, sizeof *o);
        dce_memcpy(o->id, r->invite, sizeof o->id - 1u); /* display only; identity stays the whole invite */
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
/* Which listed row speaks for a pin (security review S3-5, 2026-11-09; networking review C1, 2026-11-09).
 * Anyone can list a row carrying a pinned key hash; only a tunnel join proves it. Only a row whose WHOLE
 * invite is the pin's may speak (rank 2). A row carrying just the hash has no say whatever its reason (a
 * CANDIDATE fake with a bloodgulch map would otherwise put its map and profile on the real server): the
 * pin's own profile stands. Every row with a pinned hash leaves the list: the pin's one row is the only
 * place it shows (a duplicate shown as an ordinary row would hide the real one). Rank 0: the pin's own
 * profile, as if unlisted. */
static int pin_rank(const crossplay_row_t *r, const char *pin_invite) {
    return !memcmp(r->invite, pin_invite, CROSSPLAY_OFFICIAL_INVITE_HEX) ? 2 : 0;
}
/* Every pinned server (every line of XPPINS.CFG, broadband and modem alike; owner 2026-11-10, networking review D-2) goes
 * first, in pin order, when the list has it. A pin the list does not have makes NO row (2026-11-19: a row made from the disc alone showed a server as 0 of 2 players that
 * nobody had confirmed was there; the list is the state). A listed row with ANY pin's key hash
 * is never an ordinary row (pin_rank decides which one may speak for the pin). On a modem only a pinned row may stay
 * joinable, and only when its rules are on foot and small (pinned servers slow their stream for a modem; the broadband
 * build refuses every row on a modem). No pins on the disc: no official row, a modem profile joins nothing.
 * Takes rows. No row copies on the stack or in BSS: the row that speaks for a pin is found by index. */
static crossplay_row_t *official_arrange(crossplay_row_t *rows, unsigned *count) {
    const int modem = crossplay_platform_modem();
    const unsigned pins = crossplay_official_count();
    int best[CROSSPLAY_OFFICIAL_PIN_MAX];   /* the index in rows of the best ranked row of each pin (pin_rank), -1 = none */
    unsigned kept = 0, n = 0;
    for (unsigned p = 0; p < CROSSPLAY_OFFICIAL_PIN_MAX; p++) best[p] = -1;
    for (unsigned i = 0; i < *count; i++) {
        const int p = crossplay_official_pin(rows[i].invite);
        if (p < 0) { kept++; continue; }   /* pinned hash: never an ordinary row; the best ranked one speaks for its pin */
        if (best[p] < 0 && pin_rank(&rows[i], crossplay_official_get((unsigned)p)->invite)) best[p] = (int)i;
    }
    if (!pins) {   /* no pin, so no row above was pinned: every row stays */
        for (unsigned i = 0; i < *count; i++) {
            rows[i].official = 0;
            if (modem && rows[i].reason == CP_REASON_CANDIDATE) rows[i].reason = CP_REASON_MODEM;
        }
        return rows;
    }
    crossplay_row_t *out = malloc((kept + pins) * sizeof *out);
    if (!out) { free(rows); *count = 0; return NULL; }
    for (unsigned p = 0; p < pins; p++) {
        const crossplay_official_pin_t *pin = crossplay_official_get(p);
        if (best[p] < 0) continue;   /* not listed: no row */
        crossplay_row_t *first = &out[n++];
        {
            *first = rows[best[p]];
            /* The public-list profile refuses a dedicated host; the pin knows this one. Every other refusal stands. */
            if (first->reason == CP_REASON_DEDICATED) first->reason = CP_REASON_CANDIDATE;
        }
        snprintf(first->name, sizeof first->name, "%s", pin->name);
        /* The pinned invite always; a listed copy of the hash has no say in the token. */
        dce_memcpy(first->invite, pin->invite, sizeof first->invite);
        first->official = 1;
#if defined(DCE_XP_MODEM_PROFILE) && DCE_XP_MODEM_PROFILE
        if (modem && first->reason == CP_REASON_CANDIDATE &&
            crossplay_modem_judge(first->capacity, first->engine, first->map, 1) != CROSSPLAY_MODEM_OK) first->reason = CP_REASON_MODEM;
#else
        if (modem && first->reason == CP_REASON_CANDIDATE) first->reason = CP_REASON_MODEM;
#endif
    }
    for (unsigned i = 0; i < *count; i++) {
        if (crossplay_official_pin(rows[i].invite) >= 0) continue;
        rows[i].official = 0;
        if (modem && rows[i].reason == CP_REASON_CANDIDATE) rows[i].reason = CP_REASON_MODEM;
        out[n++] = rows[i];
    }
    *count = n;
    free(rows);
    return out;
}
static void publish(void) {
    /* A background fetch that failed: the last list that loaded stays on screen for CROSSPLAY_KEEP_MS from when it loaded, then the error takes its place. */
    if (job->error && job->background && list && (uint32_t)(crossplay_platform_ms() - published_ms) < CROSSPLAY_KEEP_MS) {
        if (!view.update_failed) { view.update_failed = 1; view.revision++; }   /* the page says so (REFRESH's note) */
        return;
    }
    view.update_failed = 0;
    view.error = (uint8_t)job->error;
    view.feed_down = 0;   /* no row is made from the disc's pins alone any more: a failed list is an error, nothing else */
    view.pins = (uint8_t)crossplay_official_count();
    if (job->error) {
        view.state = DB_ERROR; list_free();
        fill_page();
    } else {
        unsigned count = job->catalog.c.count;
        for (unsigned i = 0; i < count; i++) job->catalog.c.pinned += crossplay_official_pin(job->rows[i].invite) >= 0;   /* for the report */
        crossplay_row_t *fresh = official_arrange(job->rows, &count);
        job->rows = NULL;
        list_free();
        partial = job->catalog.c.overflow || job->catalog.c.unscanned;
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
    wanted = 1; wanted_background = 0;
    view.state = DB_LOADING; view.error = 0; view.revision++;
    for (unsigned i = 0; i < view.count; i++) view.rows[i].joinable = 0;
}
static void provider_stop(int close_link) {
    wanted = 0; wanted_background = 0;
    if (job) job->cancel = 1;
    else if (close_link) crossplay_platform_link_close();
    list_free();
    partial = 0; tracked_any = 0;
    view.state = DB_CANCELLED; view.count = 0; view.page = 0; view.pages = 1; view.total = 0; view.partial = 0; view.update_failed = 0; view.revision++;
}
void crossplay_provider_cancel(void) { provider_stop(1); }
void crossplay_provider_release(void) { provider_stop(0); }
void crossplay_provider_fail(int error) {
    provider_stop(0);   /* a fetch still draining is cancelled: it never publishes over this */
    view.state = DB_ERROR; view.error = (uint8_t)error; view.feed_down = 0;
}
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
        job->catalog.c.background = (uint8_t)job->background;   /* for the report */
        if (!closed) { crossplay_platform_join(job->thread); job->thread = NULL; publish(); wanted = 0; }
        crossplay_platform_report(&stats, &job->catalog.c, error, poll_max_us, frame_max_us, frames);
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
            if (job) job->rows = malloc(WARTHOG_GAMES_MAX * sizeof *job->rows);   /* 64 rows: all the list may hold */
            if (!job || !job->rows) {
                free(job); job = NULL;
                view.state = DB_ERROR; view.error = DB_ERR_MEMORY; view.revision++; wanted = 0;
            } else {
                job->modem = crossplay_platform_modem();
                job->background = wanted_background;
                have_started = 1; started_ms = crossplay_platform_ms(); requests++;
                poll_max_us = frame_max_us = frames = 0;
                if (crossplay_platform_start(worker, job, &job->thread)) {
                    job_free();
                    view.state = DB_ERROR; view.error = DB_ERR_MEMORY; view.revision++; wanted = 0;
                }
            }
        }
    }
    const uint32_t d = crossplay_platform_us() - t0;
    if (d > poll_max_us) poll_max_us = d;
}
int crossplay_provider_drained(void) { return !job; }
const directory_browser_view_t *crossplay_provider_view(void) { return &view; }
const crossplay_row_t *crossplay_provider_list(unsigned *count) { if (count) *count = list_count; return list; }   /* the report's candidate row (provider_kos.c); NULL / 0 when no list is held */
int crossplay_provider_page(int delta) {
    const unsigned pages = page_count();
    if (pages < 2 || (view.state != DB_READY && view.state != DB_LOADING)) return 0;
    view.page = (uint8_t)(((unsigned)view.page + (delta < 0 ? pages - 1u : 1u)) % pages);
    fill_page();
    view.revision++;
    tracked_any = 0;
    return 1;
}
int crossplay_provider_track(int menu_row) {
    /* The page is on screen (this is called each frame there): fetch again by itself, the rows staying as they are until the new list replaces them. */
    if (!wanted && !job && have_started && (view.state == DB_READY || view.state == DB_EMPTY) &&
        (uint32_t)(crossplay_platform_ms() - started_ms) >= (crossplay_platform_modem() ? CROSSPLAY_AUTO_MODEM_MS : view.update_failed ? CROSSPLAY_RETRY_MS : CROSSPLAY_AUTO_MS)) {
        wanted = 1; wanted_background = 1;
    }
    if (generation != tracked_generation) {
        tracked_generation = generation;
        if (tracked_any) {
            for (unsigned i = 0; i < list_count; i++) {
                if (strcmp(list[i].invite, tracked)) continue;
                const uint8_t page = (uint8_t)(i / CROSSPLAY_PAGE_ROWS);
                if (page != view.page) { view.page = page; fill_page(); view.revision++; }
                return (int)(i % CROSSPLAY_PAGE_ROWS) + 1;
            }
            tracked_any = 0; /* the row went away: the cursor stays where it is, on what is there now */
        }
        if (menu_row >= 1 && menu_row - 1 >= (int)view.count) menu_row = (int)view.count;
    }
    if (menu_row >= 1 && menu_row - 1 < (int)view.count) {
        const unsigned i = (unsigned)view.page * CROSSPLAY_PAGE_ROWS + (unsigned)(menu_row - 1);
        if (i < list_count) { strcpy(tracked, list[i].invite); tracked_any = 1; }
    } else tracked_any = 0;
    return menu_row;
}
int crossplay_provider_select(unsigned row, crossplay_row_t *out) {
    if (!out || view.state != DB_READY || row >= view.count || !view.rows[row].joinable) return 0;
    *out = list[(unsigned)view.page * CROSSPLAY_PAGE_ROWS + row];
    return 1;
}
/* #493 (F-MP-HOST-TAG): the selected row's hosting (CP_HOST_*) for the details pane's tag line; CP_HOST_NONE while the list refreshes or past the page's rows */
uint8_t crossplay_provider_hosting(unsigned row) {
    if (!list || view.state == DB_LOADING || row >= view.count) return CP_HOST_NONE;
    const unsigned i = (unsigned)view.page * CROSSPLAY_PAGE_ROWS + row;
    return i < list_count ? list[i].hosting : CP_HOST_NONE;
}
uint32_t crossplay_provider_requests(void) { return requests; }

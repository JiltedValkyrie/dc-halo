/* Host checks of the console game list's provider (the format of crossplay_warthog.h) and its HTTP framing. Real threads, mocked
 * link, clock and fetch. Built under the address sanitizer too, so leaks fail. With
 * a file argument it replays a captured list through the whole provider. */
#include "net/crossplay_provider.h"
#include "net/crossplay_warthog.h"
#include "net/crossplay_route.h"
#include "net/crossplay_official.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int failures;
#define INV4 "4444444444444444444444444444444444444444444444444444444444444444"
#define INV6 "6666666666666666666666666666666666666666666666666666666666666666"
#define INV5 "5555555555555555555555555555555555555555555555555555555555555555"
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); failures++; } } while (0)

/* Mock platform. */
static uint32_t now_ms = 1000;
static int link_state = CROSSPLAY_LINK_UP, link_opens, link_closes, mock_error, route_on;
static volatile int blocking, in_fetch;
static const char *reply;
static size_t reply_size;
static unsigned threads_live;
static int modem_on;
int crossplay_platform_modem(void) { return modem_on; }
int crossplay_route_available(void) { return route_on; }
int crossplay_route_join(void *m, const crossplay_row_t *r) { (void)m; (void)r; return 0; }
int crossplay_platform_link(void) { link_opens++; return link_state; }
void crossplay_platform_link_close(void) { link_closes++; }
uint32_t crossplay_platform_ms(void) { return now_ms; }
uint32_t crossplay_platform_us(void) { return now_ms * 1000u; }
int crossplay_platform_start(void *(*fn)(void *), void *arg, void **thread) {
    pthread_t *t = malloc(sizeof *t);
    if (!t || pthread_create(t, NULL, fn, arg)) { free(t); return -1; }
    threads_live++;
    *thread = t;
    return 0;
}
void crossplay_platform_join(void *thread) {
    pthread_join(*(pthread_t *)thread, NULL);
    free(thread);
    threads_live--;
}
/* The disc's XPPINS.CFG: none unless a section sets it before its first fetch (read once). Fake invites only. */
static const char *pins_file;
static unsigned pins_reads;
size_t crossplay_platform_pins(char *out, size_t cap) {
    pins_reads++;
    if (!pins_file) return 0;
    size_t n = strlen(pins_file);
    if (n > cap) n = cap;
    memcpy(out, pins_file, n);
    return n;
}
int crossplay_platform_seed(void *c, uint8_t out[64], uint32_t *utc) { (void)c; (void)out; *utc = 1; return 0; }
int crossplay_platform_get(const crossplay_fetch_t *f, crossplay_fetch_stats_t *s) {
    (void)s;
    /* plain HTTP to the list's host by name: no seed, no certificate */
    if (f->seed || f->ca || f->ca_size || f->port != WARTHOG_LIST_PORT || strcmp(f->host, WARTHOG_LIST_HOST) || strcmp(f->path, WARTHOG_LIST_PATH)) return DB_ERR_CONFIG;
    in_fetch = 1;
    while (blocking && !f->cancelled(f->context)) usleep(200);
    in_fetch = 0;
    if (f->cancelled(f->context)) return DB_ERR_NETWORK;
    if (mock_error) return mock_error;
    /* A chunked delivery: any split gives the same list. */
    for (size_t i = 0; i < reply_size; i += 7) {
        const size_t n = reply_size - i < 7 ? reply_size - i : 7;
        if (f->sink(f->sink_user, reply + i, n)) return DB_ERR_NETWORK;
    }
    return DB_ERR_NONE;
}
void crossplay_platform_report(const crossplay_fetch_stats_t *s, const crossplay_catalog_t *c, int e, uint32_t a, uint32_t b, uint32_t d) {
    (void)s; (void)c; (void)e; (void)a; (void)b; (void)d;
}

static void drain(void) {
    /* Worker may still be finishing. */
    for (int i = 0; i < 20000; i++) {
        crossplay_provider_poll();
        const directory_browser_view_t *v = crossplay_provider_view();
        if (crossplay_provider_drained() && v->state != DB_LOADING) return;
        usleep(100);
    }
    CHECK(!"drain timed out");
}
static void reset(void) {
    crossplay_provider_cancel();
    for (int i = 0; i < 20000 && !crossplay_provider_drained(); i++) { crossplay_provider_poll(); usleep(100); }
    now_ms += CROSSPLAY_REFRESH_MS;
    mock_error = 0; blocking = 0; link_state = CROSSPLAY_LINK_UP; route_on = 0;
}
static void set_reply(const char *s) { reply = s; reply_size = strlen(s); }
static void fetch(const char *s) { set_reply(s); now_ms += CROSSPLAY_REFRESH_MS; crossplay_provider_refresh(); drain(); }

/* Game lines given bare: the list's header (their count) in front, "end" behind. One buffer: a fetch drains before the next one is built. */
static const char *wrap(const char *lines) {
    static char body[WARTHOG_BODY_MAX + 64];
    unsigned n = 0;
    for (const char *c = lines; *c; c++) n += *c == '\n';
    snprintf(body, sizeof body, "warthog-list 1 %u\n%send\n", n, lines);
    return body;
}

/* A whole list of n games; each i-th invite repeats a hex digit pair; every third fits the profile. */
static char *rows_text(unsigned n, unsigned rotate) {
    char *t = malloc((size_t)n * 128u + 64u), *p = t;
    p += sprintf(p, "warthog-list 1 %u\n", n);
    for (unsigned k = 0; k < n; k++) {
        const unsigned i = (k + rotate) % n;
        char inv[65];
        for (int j = 0; j < 64; j += 4) snprintf(inv + j, 5, "%04hx", (unsigned short)i);
        p += sprintf(p, "%s\tGame %u\t%s\t2\tSlayer\t1\t2\t42\teu\topen\n", inv, i, i % 3 == 0 ? "bloodgulch" : "dangercanyon");   /* a PC-only map: refused */
    }
    strcpy(p, "end\n");
    return t;
}

static int http_run(const char *s, size_t step, unsigned *sink_bytes);
static int http_sink(void *u, const void *d, size_t n) { (void)d; *(unsigned *)u += (unsigned)n; return 0; }
static int http_run(const char *s, size_t step, unsigned *sink_bytes) {
    crossplay_http_t h;
    crossplay_http_init(&h, http_sink, sink_bytes);
    const size_t n = strlen(s);
    *sink_bytes = 0;
    for (size_t i = 0; i < n; i += step) {
        const int r = crossplay_http_feed(&h, (const uint8_t *)s + i, n - i < step ? n - i : step);
        if (r) return r;
    }
    return crossplay_http_complete(&h) ? CH_OK : -1;
}

static void http_tests(void) {
    unsigned got;
    for (size_t step = 1; step < 5; step++) {
        CHECK(http_run("HTTP/1.1 200 OK\r\nContent-Length: 5\r\nX: y\r\n\r\nhello", step, &got) == CH_OK && got == 5);
        CHECK(http_run("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n2;x=1\r\nde\r\n0\r\n\r\n", step, &got) == CH_OK && got == 5);
    }
    /* A cut reply is never complete. */
    CHECK(http_run("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhel", 2, &got) == -1);
    CHECK(http_run("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n", 2, &got) == -1);
    CHECK(http_run("HTTP/1.1 200 OK\r\n\r\nbody", 2, &got) == CH_ERR_FORMAT); /* no framing */
    CHECK(http_run("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n", 3, &got) == CH_ERR_STATUS);
    CHECK(http_run("HTTP/1.1 302 Found\r\nLocation: http://x/\r\n\r\n", 3, &got) == CH_ERR_STATUS); /* no redirects */
    CHECK(http_run("HTTP/1.1 200 OK\r\nContent-Encoding: gzip\r\nContent-Length: 1\r\n\r\nx", 3, &got) == CH_ERR_ENCODING);
    CHECK(http_run("HTTP/1.1 200 OK\r\nContent-Length: 1\r\nContent-Length: 1\r\n\r\nx", 3, &got) == CH_ERR_FORMAT);
    CHECK(http_run("HTTP/1.1 200 OK\r\nContent-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\n", 3, &got) == CH_ERR_FORMAT);
    CHECK(http_run("HTTP/1.1 200 OK\r\nContent-Length: 99999999999\r\n\r\n", 3, &got) == CH_ERR_FORMAT);
    CHECK(http_run("HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\nxy", 3, &got) == CH_ERR_FORMAT); /* bytes past the end */
    CHECK(http_run("nonsense\r\n\r\n", 3, &got) == CH_ERR_FORMAT);
    {   /* A long unknown header is dropped; too many header bytes refuse. */
        static char big[20000];
        memset(big, 0, sizeof big);
        strcpy(big, "HTTP/1.1 200 OK\r\nX-Long: ");
        memset(big + strlen(big), 'a', 600);
        strcat(big, "\r\nContent-Length: 1\r\n\r\nx");
        CHECK(http_run(big, 64, &got) == CH_OK && got == 1);
        memset(big, 0, sizeof big);
        strcpy(big, "HTTP/1.1 200 OK\r\nX-Long: ");
        memset(big + strlen(big), 'a', 9000);
        CHECK(http_run(big, 64, &got) == CH_ERR_FORMAT);
    }
}

static void provider_tests(void) {
    const directory_browser_view_t *v = crossplay_provider_view();
    /* Nothing asked: nothing happens. This is the CROSSPLAY OFF path's whole contact with the provider. */
    for (int i = 0; i < 100; i++) crossplay_provider_poll();
    CHECK(crossplay_provider_requests() == 0 && link_opens == 0 && threads_live == 0);
    CHECK(crossplay_provider_drained() && v->count == 0);

    char *text = rows_text(61, 0);   /* the list holds 64 games at most */
    fetch(text);
    CHECK(crossplay_provider_requests() == 1);
    CHECK(v->state == DB_READY && v->total == 61 && v->pages == 8 && v->count == CROSSPLAY_PAGE_ROWS && v->page == 0);
    /* Joinable first: 21 fit, all sorted ahead of the rest, list order kept. */
    CHECK(v->rows[0].reason == CP_REASON_ROUTE && !strcmp(v->rows[0].name, "Game 0") && !strcmp(v->rows[1].name, "Game 3"));
    /* No route: a fitting row says so and cannot be chosen. */
    CHECK(!v->rows[0].joinable);
    crossplay_row_t picked;
    CHECK(!crossplay_provider_select(0, &picked));
    CHECK(v->rows[0].version == 42 && !strcmp(v->rows[0].mode, "Slayer"));   /* the list's own gametype word */
    /* Every row on some page, once. Paging makes no request. */
    unsigned seen = 0;
    for (unsigned p = 0; p < v->pages; p++) {
        seen += v->count;
        CHECK(crossplay_provider_page(1));
    }
    CHECK(seen == 61 && v->page == 0 && crossplay_provider_requests() == 1);
    CHECK(crossplay_provider_page(-1) && v->page == 7 && v->count == 5);
    CHECK(crossplay_provider_page(1) && v->page == 0);
    /* The refused rows come after the fits. */
    while (v->page < 2) crossplay_provider_page(1);
    CHECK(v->rows[4].reason == CP_REASON_ROUTE && v->rows[5].reason == CP_REASON_MAP);

    /* Throttle: REFRESH inside 5 s does nothing. */
    now_ms += 100;
    const uint32_t before = crossplay_provider_requests();
    crossplay_provider_refresh();
    crossplay_provider_poll();
    CHECK(crossplay_provider_requests() == before && v->state == DB_READY);

    /* Stable selection: same invite on page 2 row 0, rows rotate so it moves. */
    int row = crossplay_provider_track(1);
    CHECK(row == 1);
    char want[33]; strcpy(want, v->rows[0].name);
    char *moved = rows_text(61, 40);
    fetch(moved);
    row = crossplay_provider_track(row);
    CHECK(row >= 1 && !strcmp(v->rows[row - 1].name, want));
    /* The row goes away: cursor stays valid, no crash, on another row. */
    char *fewer = rows_text(5, 0);
    fetch(fewer);
    row = crossplay_provider_track(row);
    CHECK(v->total == 5 && v->page == 0 && row <= (int)v->count);
    free(fewer); free(moved);

    /* Nothing greys out by age: ten minutes after the fetch the rows still join. */
    route_on = 1; fetch(text);
    CHECK(v->state == DB_READY && v->rows[0].joinable && crossplay_provider_select(0, &picked));
    CHECK(strlen(picked.invite) == 64);
    now_ms += 600000u;
    crossplay_provider_poll();
    CHECK(v->state == DB_READY && v->rows[0].joinable && crossplay_provider_select(0, &picked));
    {   /* The page fetches again by itself (crossplay_provider_track is its per-frame call): the rows stay, joinable, while that fetch runs; then the new list replaces them. */
        const uint32_t r1 = crossplay_provider_requests();
        char *nine = rows_text(9, 0);
        set_reply(nine); blocking = 1;
        (void)crossplay_provider_track(1); crossplay_provider_poll();
        for (int i = 0; i < 20000 && !in_fetch; i++) usleep(50);
        CHECK(in_fetch && crossplay_provider_requests() == r1 + 1 && v->state == DB_READY && v->total == 61 && v->rows[0].joinable);
        blocking = 0; drain();
        CHECK(v->state == DB_READY && v->total == 9 && !v->update_failed);   /* (the page follows the cursor's game, so no row index is assumed here) */
        /* Inside the interval: no fetch. Broadband every 5 s, a modem every 30 s. */
        now_ms += 100; (void)crossplay_provider_track(1); crossplay_provider_poll();
        CHECK(crossplay_provider_requests() == r1 + 1);
        modem_on = 1; now_ms += CROSSPLAY_AUTO_MS; (void)crossplay_provider_track(1); crossplay_provider_poll();
        CHECK(crossplay_provider_requests() == r1 + 1);
        now_ms += CROSSPLAY_AUTO_MODEM_MS; (void)crossplay_provider_track(1); drain();
        CHECK(crossplay_provider_requests() == r1 + 2 && v->total == 9);
        modem_on = 0;
        /* A background fetch that fails leaves the last list on screen, says so with its age, and tries again 15 s later; 90 s after that list loaded the error takes its
         * place (Chupathingy's browser: RETRY_INTERVAL 15 s, LIST_STALE 90 s). */
        mock_error = DB_ERR_NETWORK;
        now_ms += CROSSPLAY_AUTO_MS; (void)crossplay_provider_track(1); drain();
        CHECK(crossplay_provider_requests() == r1 + 3 && v->state == DB_READY && v->total == 9);
        CHECK(v->update_failed);   /* the page says the list did not update */
        { const uint32_t rev = v->revision; now_ms += 2000; crossplay_provider_poll(); CHECK(v->revision == rev); now_ms -= 2000; }   /* no counter: nothing redraws while it waits */
        now_ms += CROSSPLAY_AUTO_MS; (void)crossplay_provider_track(1); crossplay_provider_poll();   /* 5 s after a failure: not yet */
        CHECK(crossplay_provider_requests() == r1 + 3);
        now_ms += CROSSPLAY_RETRY_MS - CROSSPLAY_AUTO_MS; (void)crossplay_provider_track(1); drain();   /* 15 s after it: again, and again no answer */
        CHECK(crossplay_provider_requests() == r1 + 4 && v->state == DB_READY && v->total == 9 && v->update_failed);
        now_ms += CROSSPLAY_KEEP_MS; (void)crossplay_provider_track(1); drain();   /* the list is older than 90 s now: the error */
        CHECK(crossplay_provider_requests() == r1 + 5 && v->state == DB_ERROR && v->error == DB_ERR_NETWORK && v->count == 0 && !v->update_failed);
        /* An error does not fetch by itself: REFRESH does. */
        now_ms += CROSSPLAY_KEEP_MS; (void)crossplay_provider_track(1); crossplay_provider_poll();
        CHECK(crossplay_provider_requests() == r1 + 5 && v->state == DB_ERROR);
        /* A fetch that works again clears the line. */
        mock_error = 0; set_reply(nine); crossplay_provider_refresh(); drain();
        CHECK(v->state == DB_READY && v->total == 9 && !v->update_failed);
        mock_error = DB_ERR_NETWORK; now_ms += CROSSPLAY_AUTO_MS; (void)crossplay_provider_track(1); drain();
        CHECK(v->update_failed && v->state == DB_READY);
        mock_error = 0; now_ms += CROSSPLAY_RETRY_MS; (void)crossplay_provider_track(1); drain();
        CHECK(!v->update_failed && v->state == DB_READY && v->total == 9);
        mock_error = 0;
        free(nine);
    }
    route_on = 0;

    /* Cancel while fetching: list memory goes now, job when drained, no publish. */
    reset();
    fetch(text);
    now_ms += CROSSPLAY_REFRESH_MS;
    blocking = 1;
    crossplay_provider_refresh();
    crossplay_provider_poll();
    for (int i = 0; i < 20000 && !in_fetch; i++) usleep(50);
    CHECK(in_fetch && !crossplay_provider_drained());
    crossplay_provider_cancel();
    CHECK(v->state == DB_CANCELLED && v->count == 0);
    for (int i = 0; i < 20000 && !crossplay_provider_drained(); i++) { crossplay_provider_poll(); usleep(50); }
    CHECK(crossplay_provider_drained() && v->state == DB_CANCELLED && threads_live == 0);
    blocking = 0;

    /* Stale generation: cancel, ask again; only the new fetch publishes. */
    reset();
    blocking = 1;
    set_reply(text);
    crossplay_provider_refresh();
    crossplay_provider_poll();
    for (int i = 0; i < 20000 && !in_fetch; i++) usleep(50);
    crossplay_provider_cancel();
    now_ms += CROSSPLAY_REFRESH_MS;
    char *second = rows_text(9, 0);
    set_reply(second);
    crossplay_provider_refresh();
    blocking = 0;
    drain();
    CHECK(v->state == DB_READY && v->total == 9);
    set_reply(text);
    free(second);

    /* Coming back straight away waits out the throttle instead of skipping it. */
    crossplay_provider_cancel();
    for (int i = 0; i < 20000 && !crossplay_provider_drained(); i++) { crossplay_provider_poll(); usleep(50); }
    now_ms += 100;
    const uint32_t r0 = crossplay_provider_requests();
    crossplay_provider_refresh();
    crossplay_provider_poll();
    CHECK(v->state == DB_LOADING && crossplay_provider_requests() == r0);
    now_ms += CROSSPLAY_REFRESH_MS;
    drain();
    CHECK(crossplay_provider_requests() == r0 + 1 && v->state == DB_READY);

    /* Failures stay distinct and leave no rows. */
    reset(); set_reply(text); mock_error = DB_ERR_ENTROPY; crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_ENTROPY);
    reset(); mock_error = DB_ERR_CLOCK; crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_CLOCK);
    reset(); mock_error = DB_ERR_VERIFY; crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_VERIFY);
    reset(); link_state = CROSSPLAY_LINK_FAILED; crossplay_provider_refresh(); crossplay_provider_poll();
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_NETWORK);
    /* A list of no games is an answer; no body, a body that is not the list, a list without its "end" and a list a line short are not: nothing of them is shown. */
    reset(); set_reply("warthog-list 1 0\nend\n"); crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_EMPTY);
    reset(); set_reply(""); crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_PROTOCOL && v->count == 0);
    reset(); set_reply("warthog-list 2 0\nend\n"); crossplay_provider_refresh(); drain();   /* another version of the format */
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_PROTOCOL);
    reset(); set_reply("garbage\tline\n"); crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_PROTOCOL);
    reset(); set_reply("warthog-list 1 1\n" INV4 "\tCut\thangemhigh\t2\tSlayer\t1\t2\t42\teu\topen\n"); crossplay_provider_refresh(); drain();   /* no "end" */
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_PROTOCOL && v->count == 0);
    reset(); set_reply("warthog-list 1 2\n" INV4 "\tShort\thangemhigh\t2\tSlayer\t1\t2\t42\teu\topen\n" "end\n"); crossplay_provider_refresh(); drain();   /* a line short of the header's count */
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_PROTOCOL && v->count == 0);
    {   /* Over the body budget: refused, not a clipped list. */
        char *big = malloc(WARTHOG_BODY_MAX + 2u);
        memset(big, '\n', WARTHOG_BODY_MAX + 1u); big[WARTHOG_BODY_MAX + 1u] = 0;
        reset(); set_reply(big); crossplay_provider_refresh(); drain();
        CHECK(v->state == DB_ERROR && v->error == DB_ERR_PROTOCOL);
        free(big);
    }
    {   /* More games than the list may hold: kept to the limit, marked partial. */
        char *many = rows_text(70, 0);
        reset(); set_reply(many); crossplay_provider_refresh(); drain();
        CHECK(v->state == DB_READY && v->total == WARTHOG_GAMES_MAX && v->partial);
        free(many);
    }
    {   /* Modem: rows over the shared table stay listed, not joinable, each with its reason. Broadband ignores it. */
        static const char *const list = "warthog-list 1 3\n" INV4 "\tVeh\tbloodgulch\t2\tSlayer\t1\t2\t42\teu\topen\n" INV5 "\tBig\tbloodgulch\t2\tSlayer\t1\t16\t42\teu\topen\n" INV6 "\tCtf\twizard\t1\tCTF\t1\t2\t42\teu\topen\n" "end\n";
        reset(); route_on = 1; modem_on = 1; set_reply(list); crossplay_provider_refresh(); drain();
        CHECK(v->total == 3 && v->rows[0].reason == CP_REASON_MODEM_PLAYERS && !strcmp(v->rows[0].name, "Big"));
        CHECK(v->rows[1].reason == CP_REASON_MODEM_MODE && v->rows[2].reason == CP_REASON_MODEM_VEHICLES);
        CHECK(!v->rows[0].joinable && !v->rows[1].joinable && !v->rows[2].joinable);
        reset(); route_on = 1; modem_on = 0; set_reply(list); crossplay_provider_refresh(); drain();
        CHECK(v->rows[0].joinable && !strcmp(v->rows[0].name, "Veh"));
        route_on = 0;
    }
    {   /* An unpinned v42 server (the list does not say dedicated or not): joinable on broadband, never on a modem (pins only). */
        static const char *const ded = INV4 "\tDed\thangemhigh\t2\tSlayer\t0\t2\t42\tNA\topen\n";
        reset(); route_on = 1; modem_on = 0; set_reply(wrap(ded)); crossplay_provider_refresh(); drain();
        int seen = 0;
        for (unsigned i = 0; i < v->count; i++)
            if (!strcmp(v->rows[i].name, "Ded")) { seen = 1; CHECK(!v->rows[i].official && v->rows[i].joinable && v->rows[i].reason == CP_REASON_CANDIDATE); }
        CHECK(seen);
        reset(); route_on = 1; modem_on = 1; set_reply(wrap(ded)); crossplay_provider_refresh(); drain();
        seen = 0;
        for (unsigned i = 0; i < v->count; i++)
            if (!strcmp(v->rows[i].name, "Ded")) { seen = 1; CHECK(!v->rows[i].official && !v->rows[i].joinable && v->rows[i].reason == CP_REASON_MODEM); }
        CHECK(seen);
        modem_on = 0; route_on = 0;
    }
    /* Everything released at the end. */
    crossplay_provider_cancel();
    for (int i = 0; i < 20000 && !crossplay_provider_drained(); i++) { crossplay_provider_poll(); usleep(50); }
    CHECK(crossplay_provider_drained() && threads_live == 0 && v->count == 0);
    free(text);
}

#ifdef OFFICIAL_TEST
/* Broadband profile, a disc whose XPPINS.CFG names two servers (fake invites). Every line is an official
 * server on broadband too (owner 2026-11-10, networking review D-2). A pin only MARKS a listed row (2026-11-19):
 * a pin the list does not have makes no row, and a failed list shows no row at all. */
#define OFFICIAL_INV "abababababababababababababababababababababababababababababababab"
#define OFFICIAL_NAME "Official Test"
#define OFFICIAL_TAIL "\t2\tSlayer\t0\t2\t42\tNA\topen\n"
static void official_tests(void) {
    pins_file = OFFICIAL_INV "\t" OFFICIAL_NAME "\n" INV4 "\tSecond Server\n";
    const directory_browser_view_t *v = crossplay_provider_view();
    route_on = 1;
    /* The feed fails: an error and no row. The disc's pins make none by themselves. */
    mock_error = DB_ERR_PROTOCOL;
    crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_PROTOCOL && v->count == 0 && !v->feed_down && v->pins == 2);
    { crossplay_row_t none; CHECK(!crossplay_provider_select(0, &none)); }
    crossplay_provider_cancel();
    while (!crossplay_provider_drained()) crossplay_provider_poll();
    mock_error = 0;
    /* The same list fields: only the key hash in the invite earns the official row. The copy that takes the official name stays an
     * ordinary listed server: joinable (a v42 server), never official. The second pin is not listed: it has no row. */
    { static char two[800];
      snprintf(two, sizeof two, "%s\tHalo Dreamcast\thangemhigh%s%s\t" OFFICIAL_NAME "\thangemhigh%s",
               OFFICIAL_INV, OFFICIAL_TAIL, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", OFFICIAL_TAIL);
      now_ms += CROSSPLAY_REFRESH_MS * 2; fetch(wrap(two));
      CHECK(v->count == 2 && !v->feed_down && v->pins == 2);   /* the listed pin, then the ordinary row */
      CHECK(v->rows[0].official && v->rows[0].joinable && !strcmp(v->rows[0].map, "hangemhigh") && !strcmp(v->rows[0].name, OFFICIAL_NAME));
      CHECK(!v->rows[1].official && v->rows[1].joinable && v->rows[1].reason == CP_REASON_CANDIDATE);
      for (unsigned i = 0; i < v->count; i++) CHECK(strcmp(v->rows[i].name, "Second Server"));
      /* Line 2 of the file is official on broadband too (owner 2026-11-10). */
      CHECK(crossplay_official_count() == 2 && crossplay_official_is(INV4) && pins_reads == 1); }
    /* Both pins listed: both official rows, in pin order, under the pins' names and invites. */
    { static char both[800];
      snprintf(both, sizeof both, "%s\tListed Second\thangemhigh%s%s\tListed First\thangemhigh%s", INV4, OFFICIAL_TAIL, OFFICIAL_INV, OFFICIAL_TAIL);
      now_ms += CROSSPLAY_REFRESH_MS * 2; fetch(wrap(both));
      CHECK(v->count == 2 && v->rows[0].official && v->rows[1].official && !strcmp(v->rows[0].name, OFFICIAL_NAME) && !strcmp(v->rows[1].name, "Second Server"));
      { crossplay_row_t picked; CHECK(crossplay_provider_select(1, &picked) && !strcmp(picked.invite, INV4)); } }
    /* Security review S3-5: a row carrying the official key hash under another token, listed first and refused (its map), neither greys out
     * nor hides the real server listed after it; it is not shown at all. Alone, it has no say and makes no row. */
    { static char fake[1200];
      const char *old = "\t2\tSlayer\t0\t2\t41\tNA\topen\n";
      snprintf(fake, sizeof fake, "%s\tHalo Dreamcast\twizard%s%s\tHalo Dreamcast\thangemhigh%s" INV6 "\tOther\tbloodgulch%s",
               "abababababababababababababababab00000000000000000000000000000000", old, OFFICIAL_INV, OFFICIAL_TAIL, OFFICIAL_TAIL);
      now_ms += CROSSPLAY_REFRESH_MS * 2; fetch(wrap(fake));
      CHECK(v->count == 2 && v->rows[0].official && v->rows[0].joinable && !strcmp(v->rows[0].map, "hangemhigh"));
      CHECK(!v->rows[1].official && !strcmp(v->rows[1].name, "Other"));
      for (unsigned i = 0; i < v->count; i++) CHECK(strcmp(v->rows[i].map, "wizard"));   /* the fake's map shows nowhere */
      { crossplay_row_t picked; CHECK(crossplay_provider_select(0, &picked) && !strcmp(picked.invite, OFFICIAL_INV)); }
      snprintf(fake, sizeof fake, "%s\tHalo Dreamcast\twizard%s", "abababababababababababababababab00000000000000000000000000000000", old);
      now_ms += CROSSPLAY_REFRESH_MS * 2; fetch(wrap(fake));
      CHECK(v->state == DB_EMPTY && v->count == 0); }
    /* Networking C1 (2026-11-09): a CANDIDATE row carrying only line 1's key hash, alone, has no say: it is not shown, and the pin makes no row from it. */
    { static char fake[300];
      snprintf(fake, sizeof fake, "%s\tFake Host\tbloodgulch%s", "abababababababababababababababab" "11111111111111111111111111111111", OFFICIAL_TAIL);
      now_ms += CROSSPLAY_REFRESH_MS * 2; fetch(wrap(fake));
      CHECK(v->state == DB_EMPTY && v->count == 0);
      { crossplay_row_t none; CHECK(!crossplay_provider_select(0, &none)); } }
    /* Networking D-2, owner's answer 2026-11-10: a listed row carrying line 2's key hash (INV4's, a different token) is never an ordinary row on
     * broadband either: the listed "Stranger" is not shown. */
    { static char other[300];
      snprintf(other, sizeof other, "%s\tStranger\thangemhigh%s", "44444444444444444444444444444444" "99999999999999999999999999999999", OFFICIAL_TAIL);
      now_ms += CROSSPLAY_REFRESH_MS * 2; fetch(wrap(other));
      CHECK(v->count == 0);
      for (unsigned i = 0; i < v->count; i++) CHECK(strcmp(v->rows[i].name, "Stranger")); }
    { static char listed[400];
      snprintf(listed, sizeof listed, "%s\tHalo Dreamcast\thangemhigh%s", OFFICIAL_INV, OFFICIAL_TAIL);
      now_ms += CROSSPLAY_REFRESH_MS * 2; fetch(wrap(listed));
      CHECK(v->state == DB_READY && v->count == 1 && v->rows[0].official && v->rows[0].joinable);
      /* Nothing greys out by age (Flycast BBA 2026-11-10: a row that still read OFFICIAL did nothing on A): ten minutes on it still joins. */
      now_ms += 600000u; crossplay_provider_poll();
      CHECK(v->state == DB_READY && v->rows[0].joinable);
      { crossplay_row_t picked; CHECK(crossplay_provider_select(0, &picked) && !strcmp(picked.invite, OFFICIAL_INV)); }
      /* A join that cannot start after release: the page says so, and REFRESH brings the list back. */
      { const uint32_t rev = v->revision;
        crossplay_provider_release(); crossplay_provider_fail(DB_ERR_JOIN);
        CHECK(v->state == DB_ERROR && v->error == DB_ERR_JOIN && v->count == 0 && !v->feed_down && v->revision != rev); }
      now_ms += CROSSPLAY_REFRESH_MS * 2; set_reply(wrap(listed)); crossplay_provider_refresh(); drain();
      CHECK(v->state == DB_READY && v->count == 1 && v->rows[0].joinable);
      /* A failure while a fetch is still draining: that fetch never publishes over it. */
      now_ms += CROSSPLAY_REFRESH_MS * 2; blocking = 1; crossplay_provider_refresh(); crossplay_provider_poll();
      for (int i = 0; i < 20000 && !in_fetch; i++) usleep(50);
      crossplay_provider_fail(DB_ERR_JOIN);
      blocking = 0;
      for (int i = 0; i < 20000 && !crossplay_provider_drained(); i++) { crossplay_provider_poll(); usleep(50); }
      CHECK(crossplay_provider_drained() && v->state == DB_ERROR && v->error == DB_ERR_JOIN && v->count == 0);
      /* A modem sees the listed pin and cannot join it (the broadband profile build). */
      now_ms += CROSSPLAY_REFRESH_MS * 2; modem_on = 1; fetch(wrap(listed));
      CHECK(v->count == 1 && v->rows[0].official && !v->rows[0].joinable && v->rows[0].reason == CP_REASON_MODEM);
      { crossplay_row_t none; CHECK(!crossplay_provider_select(0, &none)); }
      modem_on = 0;
      /* No route: the pin does not make the row joinable. */
      now_ms += CROSSPLAY_REFRESH_MS * 2; route_on = 0; fetch(wrap(listed));
      CHECK(v->count == 1 && v->rows[0].official && !v->rows[0].joinable && v->rows[0].reason == CP_REASON_ROUTE);
      route_on = 1; }
    crossplay_provider_cancel();
    while (!crossplay_provider_drained()) crossplay_provider_poll();
    CHECK(pins_reads == 1); /* read once, however many fetches */
    crossplay_provider_cancel();
}
#endif
#ifdef MODEM_PINS_TEST
/* Modem profile, a disc naming three servers (owner 2026-11-09: with crossplay on a modem joins the official
 * servers only), in pin order and under the pins' names; any other listed server stays listed, not joinable.
 * Fake invites; the live ones stay outside the repository. CRLF lines, as a Windows editor writes them. */
#define PIN1 "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
#define PIN2 "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210"
#define PIN3 "13579bdf02468ace13579bdf02468ace13579bdf02468ace13579bdf02468ace"
static void modem_pin_tests(void) {
    const directory_browser_view_t *v = crossplay_provider_view();
    static const char *const names[3] = { "Halo DCE TEST 1", "Halo DCE TEST 2", "Halo DCE TEST 3" };
    static const char *const invites[3] = { PIN1, PIN2, PIN3 };
    pins_file = PIN1 "\tHalo DCE TEST 1\r\n" PIN2 "\tHalo DCE TEST 2\r\n" PIN3 "\tHalo DCE TEST 3\r\n";
    crossplay_official_load();
    CHECK(crossplay_official_count() == 3);
    for (unsigned p = 0; p < 3; p++) {
        CHECK(strlen(invites[p]) == 64 && strlen(names[p]) <= 15 && crossplay_official_pin(invites[p]) == (int)p);
        for (unsigned q = 0; q < p; q++) CHECK(memcmp(invites[p], invites[q], CROSSPLAY_OFFICIAL_HASH_HEX));
    }
    route_on = 1; modem_on = 1;
    /* Feed down: an error and no row; the disc's pins make none by themselves (2026-11-19). */
    mock_error = DB_ERR_PROTOCOL; crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_ERROR && v->count == 0 && !v->feed_down && v->pins == 3);
    crossplay_provider_cancel(); while (!crossplay_provider_drained()) crossplay_provider_poll();
    /* Feed up, listed in another order with the servers' own names, plus a stranger dedicated server and a
     * player host: the pins first in pin order, joinable; the others listed, refused with the modem reason. */
    { static char list[2000]; const char *ded = "\t2\tSlayer\t0\t2\t42\tNA\topen\n";
      const char *player = "\t2\tSlayer\t0\t2\t42\tNA\topen\n";
      snprintf(list, sizeof list, "%s\tHalo DCE TEST 3\thangemhigh%s%s\tStranger\thangemhigh%s%s\tHalo DCE TEST 1\thangemhigh%s"
               "%s\tPlayer host\tbloodgulch%s%s\tHalo DCE TEST 2\thangemhigh%s",
               PIN3, ded, "cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc", ded,
               PIN1, ded, "dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd", player,
               PIN2, ded);
      mock_error = 0; now_ms += CROSSPLAY_REFRESH_MS * 2; fetch(wrap(list));
      CHECK(v->count == 5 && !v->feed_down);
      for (unsigned p = 0; p < 3 && p < v->count; p++)
          CHECK(v->rows[p].official && v->rows[p].joinable && !strcmp(v->rows[p].name, names[p]));
      for (unsigned i = 3; i < v->count; i++)
          CHECK(!v->rows[i].official && !v->rows[i].joinable && v->rows[i].reason != CP_REASON_CANDIDATE);
      /* The same disc on broadband: pins first, the others joinable too. */
      modem_on = 0; now_ms += CROSSPLAY_REFRESH_MS * 2; fetch(wrap(list));
      CHECK(v->count == 5);
      for (unsigned i = 0; i < v->count; i++) CHECK(v->rows[i].joinable && v->rows[i].official == (i < 3));
      CHECK(v->pins == 3 && pins_reads == 1); }
    /* Security review S3-5 on a modem: a refused row with PIN1's key hash under another token, listed before the real TEST 1, does not take
     * its place, and the real row is not demoted to an ordinary refused row: the two listed pins as official rows, joinable, and nothing else (the third pin is not listed: no row). */
    { static char list[1200]; const char *ded = "\t2\tSlayer\t0\t2\t42\tNA\topen\n";
      const char *old = "\t2\tSlayer\t0\t2\t41\tNA\topen\n";
      snprintf(list, sizeof list, "%s\tHalo DCE TEST 1\twizard%s%s\tHalo DCE TEST 1\thangemhigh%s%s\tHalo DCE TEST 2\thangemhigh%s",
               "0123456789abcdef0123456789abcdef99999999999999999999999999999999", old, PIN1, ded, PIN2, ded);
      modem_on = 1; now_ms += CROSSPLAY_REFRESH_MS * 2; fetch(wrap(list));
      CHECK(v->count == 2);
      for (unsigned p = 0; p < 3 && p < v->count; p++)
          CHECK(v->rows[p].official && v->rows[p].joinable && !strcmp(v->rows[p].name, names[p]) && !strcmp(v->rows[p].map, "hangemhigh")); }
    /* Networking C1 (2026-11-09): a row carrying only PIN2's key hash, CANDIDATE, alone in the list, has no say: it is not shown, and no pin makes a row from it,
     * on a modem or on broadband. */
    { static char list[300];
      snprintf(list, sizeof list, "%s\tFake Host\tbloodgulch\t2\tSlayer\t0\t2\t42\tNA\topen\n", "fedcba9876543210fedcba9876543210" "99999999999999999999999999999999");
      modem_on = 1; now_ms += CROSSPLAY_REFRESH_MS * 2; fetch(wrap(list));
      CHECK(v->state == DB_EMPTY && v->count == 0 && v->pins == 3);
      modem_on = 0; now_ms += CROSSPLAY_REFRESH_MS * 2; fetch(wrap(list));
      CHECK(v->state == DB_EMPTY && v->count == 0); }
    mock_error = 0; modem_on = 0; crossplay_provider_cancel(); while (!crossplay_provider_drained()) crossplay_provider_poll();
}
#endif
#ifdef MODEM_NOPINS_TEST
/* Modem profile, a disc with no XPPINS.CFG: no official server. With crossplay on a modem joins nothing
 * (every row refused; the page says no official servers); broadband still lists and joins every v42 server. */
static void modem_nopin_tests(void) {
    const directory_browser_view_t *v = crossplay_provider_view();
    static const char *const list = INV4 "\tDed\thangemhigh\t2\tSlayer\t0\t2\t42\tNA\topen\n"
                                    INV5 "\tHost\thangemhigh\t2\tSlayer\t0\t2\t42\tNA\topen\n";
    route_on = 1; modem_on = 1;
    fetch(wrap(list));
    CHECK(v->state == DB_READY && v->count == 2 && v->pins == 0 && !v->feed_down);
    for (unsigned i = 0; i < v->count; i++)
        CHECK(!v->rows[i].official && !v->rows[i].joinable && v->rows[i].reason == CP_REASON_MODEM);
    /* Feed down: nothing to show, an error, not an official row. */
    now_ms += CROSSPLAY_REFRESH_MS * 2; mock_error = DB_ERR_PROTOCOL;
    crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_ERROR && v->count == 0 && !v->feed_down);
    mock_error = 0;
    crossplay_provider_cancel(); while (!crossplay_provider_drained()) crossplay_provider_poll();
    modem_on = 0; now_ms += CROSSPLAY_REFRESH_MS * 2; fetch(wrap(list));
    CHECK(v->count == 2);
    for (unsigned i = 0; i < v->count; i++) CHECK(v->rows[i].joinable && !v->rows[i].official);
    CHECK(pins_reads == 1 && !crossplay_official_exists());
    crossplay_provider_cancel(); while (!crossplay_provider_drained()) crossplay_provider_poll();
}
#endif
int main(int argc, char **argv) {
#ifdef MODEM_NOPINS_TEST
    (void)argc; (void)argv;
    modem_nopin_tests();
    printf("crossplay_provider: %d failures\n", failures);
    return failures != 0;
#endif
#ifdef MODEM_PINS_TEST
    (void)argc; (void)argv;
    modem_pin_tests();
    printf("crossplay_provider: %d failures\n", failures);
    return failures != 0;
#endif
#ifdef OFFICIAL_TEST
    (void)argc; (void)argv;
    official_tests();
    printf("crossplay_provider: %d failures\n", failures);
    return failures != 0;
#endif
    if (argc > 1) { /* replay */
        FILE *f = fopen(argv[1], "rb");
        if (!f) return 2;
        static char buf[WARTHOG_BODY_MAX + 1];
        size_t n = fread(buf, 1, WARTHOG_BODY_MAX, f);
        fclose(f);
        buf[n] = 0;
        reply = buf; reply_size = n;
        crossplay_provider_refresh(); drain();
        const directory_browser_view_t *v = crossplay_provider_view();
        printf("state=%u error=%u total=%u pages=%u partial=%u\n", v->state, v->error, v->total, v->pages, v->partial);
        unsigned reasons[CP_REASON_COUNT] = {0};
        for (unsigned p = 0; p < v->pages; p++) {
            for (unsigned i = 0; i < v->count; i++) {
                reasons[v->rows[i].reason]++;
                if (!p && i < 3) printf("row %u: %s | %s | %s | %u/%u | v%u | reason %u\n", i, v->rows[i].name, v->rows[i].map, v->rows[i].mode, v->rows[i].players, v->rows[i].capacity, v->rows[i].version, v->rows[i].reason);
            }
            crossplay_provider_page(1);
        }
        for (unsigned i = 0; i < CP_REASON_COUNT; i++) printf("reason[%u]=%u\n", i, reasons[i]);
        crossplay_provider_cancel();
        while (!crossplay_provider_drained()) { crossplay_provider_poll(); usleep(100); }
        return 0;
    }
    http_tests();
    provider_tests();
    printf("crossplay_provider: %d failures\n", failures);
    return failures != 0;
}

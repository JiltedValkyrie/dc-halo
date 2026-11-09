/* Host checks of the public list provider and its HTTP framing. Real threads, mocked
 * link, clock and fetch. Built under the address sanitizer too, so leaks fail. With
 * a file argument it replays a captured list through the whole provider. */
#include "net/crossplay_provider.h"
#include "net/crossplay_route.h"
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
static int link_state = CROSSPLAY_LINK_UP, link_opens, link_closes, mock_error, ca_present = 1, route_on;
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
size_t crossplay_platform_ca(uint8_t *out, size_t cap) { (void)cap; if (!ca_present) return 0; out[0] = 0x30; return 1; }
int crossplay_platform_seed(void *c, uint8_t out[64], uint32_t *utc) { (void)c; (void)out; *utc = 1; return 0; }
int crossplay_platform_get(const crossplay_fetch_t *f, crossplay_fetch_stats_t *s) {
    (void)s;
    if (!f->ca_size) return DB_ERR_CA;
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
    mock_error = 0; ca_present = 1; blocking = 0; link_state = CROSSPLAY_LINK_UP; route_on = 0;
}
static void set_reply(const char *s) { reply = s; reply_size = strlen(s); }
static void fetch(const char *s) { set_reply(s); now_ms += CROSSPLAY_REFRESH_MS; crossplay_provider_refresh(); drain(); }

/* n rows; each i-th invite repeats a hex digit pair; every third fits the profile. */
static char *rows_text(unsigned n, unsigned rotate) {
    char *t = malloc((size_t)n * 128u + 1u), *p = t;
    *p = 0;
    for (unsigned k = 0; k < n; k++) {
        const unsigned i = (k + rotate) % n;
        char inv[65];
        for (int j = 0; j < 64; j += 4) snprintf(inv + j, 5, "%04hx", (unsigned short)i);
        p += sprintf(p, "%s\tGame %u\t%s\t2\t1\t2\t1\t42\n", inv, i, i % 3 == 0 ? "bloodgulch" : "wizard");
    }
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

    char *text = rows_text(73, 0);
    fetch(text);
    CHECK(crossplay_provider_requests() == 1);
    CHECK(v->state == DB_READY && v->total == 73 && v->pages == 10 && v->count == CROSSPLAY_PAGE_ROWS && v->page == 0);
    /* Joinable first: 25 fit, all sorted ahead of the rest, list order kept. */
    CHECK(v->rows[0].reason == CP_REASON_ROUTE && !strcmp(v->rows[0].name, "Game 0") && !strcmp(v->rows[1].name, "Game 3"));
    /* No route: a fitting row says so and cannot be chosen. */
    CHECK(!v->rows[0].joinable);
    crossplay_row_t picked;
    CHECK(!crossplay_provider_select(0, &picked));
    CHECK(v->rows[0].version == 42 && !strcmp(v->rows[0].mode, "SLAYER"));
    /* Every row on some page, once. Paging makes no request. */
    unsigned seen = 0;
    for (unsigned p = 0; p < v->pages; p++) {
        seen += v->count;
        CHECK(crossplay_provider_page(1));
    }
    CHECK(seen == 73 && v->page == 0 && crossplay_provider_requests() == 1);
    CHECK(crossplay_provider_page(-1) && v->page == 9 && v->count == 1);
    CHECK(crossplay_provider_page(1) && v->page == 0);
    /* The refused rows come after the fits. */
    while (v->page < 3) crossplay_provider_page(1);
    CHECK(v->rows[0].reason == CP_REASON_ROUTE && v->rows[1].reason == CP_REASON_MAP);

    /* Throttle: REFRESH inside 5 s does nothing. */
    now_ms += 100;
    const uint32_t before = crossplay_provider_requests();
    crossplay_provider_refresh();
    crossplay_provider_poll();
    CHECK(crossplay_provider_requests() == before && v->state == DB_READY);

    /* Stable selection: same invite on page 3 row 0, rows rotate so it moves. */
    int row = crossplay_provider_track(2);
    CHECK(row == 2);
    char want[33]; strcpy(want, v->rows[0].name);
    char *moved = rows_text(73, 40);
    fetch(moved);
    row = crossplay_provider_track(row);
    CHECK(row >= 2 && !strcmp(v->rows[row - 2].name, want));
    /* The row goes away: cursor stays valid, no crash, on another row. */
    char *fewer = rows_text(5, 0);
    fetch(fewer);
    row = crossplay_provider_track(row);
    CHECK(v->total == 5 && v->page == 0 && row <= (int)v->count + 1);
    free(fewer); free(moved);

    /* Freshness: after 90 s rows stop reading joinable and the state says so. */
    route_on = 1; fetch(text);
    CHECK(v->state == DB_READY && v->rows[0].joinable && crossplay_provider_select(0, &picked));
    CHECK(strlen(picked.invite) == 64);
    now_ms += CROSSPLAY_FRESH_MS;
    crossplay_provider_poll();
    CHECK(v->state == DB_STALE && !v->rows[0].joinable && !crossplay_provider_select(0, &picked));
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
    reset(); ca_present = 0; set_reply(text); crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_CA && v->count == 0);
    reset(); mock_error = DB_ERR_ENTROPY; crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_ENTROPY);
    reset(); mock_error = DB_ERR_CLOCK; crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_CLOCK);
    reset(); mock_error = DB_ERR_VERIFY; crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_VERIFY);
    reset(); link_state = CROSSPLAY_LINK_FAILED; crossplay_provider_refresh(); crossplay_provider_poll();
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_NETWORK);
    /* An empty list, a broken list and a cut list are three different answers. */
    reset(); set_reply(""); crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_EMPTY);
    reset(); set_reply("garbage\tline\n"); crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_PROTOCOL);
    reset(); set_reply("aaaa\tcut row without newline"); crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_ERROR && v->error == DB_ERR_PROTOCOL);
    {   /* Over the body budget: refused, not a clipped list. */
        char *big = malloc(CROSSPLAY_BODY_MAX + 2u);
        memset(big, '\n', CROSSPLAY_BODY_MAX + 1u); big[CROSSPLAY_BODY_MAX + 1u] = 0;
        reset(); set_reply(big); crossplay_provider_refresh(); drain();
        CHECK(v->state == DB_ERROR && v->error == DB_ERR_PROTOCOL);
        free(big);
    }
    {   /* More rows than scanned: all kept to the limit, marked partial. */
        char *many = rows_text(300, 0);
        reset(); set_reply(many); crossplay_provider_refresh(); drain();
        CHECK(v->state == DB_READY && v->total == CROSSPLAY_SCAN_MAX && v->partial);
        free(many);
    }
    {   /* Modem: rows over the shared table stay listed, not joinable, each with its reason. Broadband ignores it. */
        static const char *const list = INV4 "\tVeh\tbloodgulch\t2\t1\t2\t1\t42\n" INV5 "\tBig\tbloodgulch\t2\t1\t16\t1\t42\n" INV6 "\tCtf\twizard\t1\t1\t2\t1\t42\n";
        reset(); route_on = 1; modem_on = 1; set_reply(list); crossplay_provider_refresh(); drain();
        CHECK(v->total == 3 && v->rows[0].reason == CP_REASON_MODEM_PLAYERS && !strcmp(v->rows[0].name, "Big"));
        CHECK(v->rows[1].reason == CP_REASON_MODEM_MODE && v->rows[2].reason == CP_REASON_MODEM_VEHICLES);
        CHECK(!v->rows[0].joinable && !v->rows[1].joinable && !v->rows[2].joinable);
        reset(); route_on = 1; modem_on = 0; set_reply(list); crossplay_provider_refresh(); drain();
        CHECK(v->rows[0].joinable && !strcmp(v->rows[0].name, "Veh"));
        route_on = 0;
    }
    /* Everything released at the end. */
    crossplay_provider_cancel();
    for (int i = 0; i < 20000 && !crossplay_provider_drained(); i++) { crossplay_provider_poll(); usleep(50); }
    CHECK(crossplay_provider_drained() && threads_live == 0 && v->count == 0);
    free(text);
}

#ifdef OFFICIAL_TEST
#include "net/crossplay_official.h"
static void official_tests(void) {
    static const char stranger[] = CROSSPLAY_OFFICIAL_INVITE;
    const directory_browser_view_t *v = crossplay_provider_view();
    route_on = 1;
    /* The feed fails: the row stays, joinable, and says the feed is down. */
    mock_error = DB_ERR_PROTOCOL;
    crossplay_provider_refresh(); drain();
    CHECK(v->state == DB_READY); CHECK(v->count == 1); CHECK(v->feed_down);
    CHECK(v->rows[0].official); CHECK(v->rows[0].joinable);
    CHECK(!strcmp(v->rows[0].name, CROSSPLAY_OFFICIAL_NAME));
    crossplay_row_t picked;
    CHECK(crossplay_provider_select(0, &picked) && !strcmp(picked.invite, CROSSPLAY_OFFICIAL_INVITE));
    crossplay_provider_cancel();
    while (!crossplay_provider_drained()) crossplay_provider_poll();
    /* No trust anchor on the disc is the same. */
    now_ms += CROSSPLAY_REFRESH_MS * 2; mock_error = 0; ca_present = 0;
    crossplay_provider_refresh(); drain();
    CHECK(v->count == 1 && v->rows[0].official && v->feed_down);
    ca_present = 1;
    crossplay_provider_cancel();
    while (!crossplay_provider_drained()) crossplay_provider_poll();
    /* Both dedicated, same list fields: only the key hash in the invite earns the row. */
    { static char two[800]; const char *tail = "\t2\t0\t2\t1\t42\t3\t0\t0\t\tNA\tpc_linux\tdedicated\tdelta\tx\n";
      snprintf(two, sizeof two, "%s\tHalo Dreamcast\thangemhigh%s%s\t" CROSSPLAY_OFFICIAL_NAME "\thangemhigh%s",
               CROSSPLAY_OFFICIAL_INVITE, tail, "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", tail);
      fetch(two);
      CHECK(v->count == 2 && !v->feed_down);
      CHECK(v->rows[0].official && v->rows[0].joinable && !strcmp(v->rows[0].map, "hangemhigh"));
      CHECK(!v->rows[1].official && !v->rows[1].joinable && v->rows[1].reason == CP_REASON_DEDICATED); }
    /* No list: the pin itself names what the server plays. */
    now_ms += CROSSPLAY_REFRESH_MS * 2; mock_error = DB_ERR_PROTOCOL;
    crossplay_provider_refresh(); drain();
    CHECK(v->count == 1 && !strcmp(v->rows[0].map, "hangemhigh"));
    mock_error = 0;
    /* A modem sees the row and cannot join it, with the feed down or up. */
    now_ms += CROSSPLAY_REFRESH_MS * 2; mock_error = DB_ERR_PROTOCOL; modem_on = 1;
    crossplay_provider_refresh(); drain();
    CHECK(v->count == 1 && v->rows[0].official && !v->rows[0].joinable && v->rows[0].reason == CP_REASON_MODEM);
    { crossplay_row_t none; CHECK(!crossplay_provider_select(0, &none)); }
    modem_on = 0; mock_error = 0;
    crossplay_provider_cancel();
    while (!crossplay_provider_drained()) crossplay_provider_poll();
    /* No route: the pin does not make the row joinable. */
    now_ms += CROSSPLAY_REFRESH_MS * 2; mock_error = DB_ERR_PROTOCOL; route_on = 0;
    crossplay_provider_refresh(); drain();
    CHECK(v->count == 1 && v->rows[0].official && !v->rows[0].joinable && v->rows[0].reason == CP_REASON_ROUTE);
    route_on = 1; mock_error = 0;
    crossplay_provider_cancel();
    while (!crossplay_provider_drained()) crossplay_provider_poll();
    (void)stranger;
    crossplay_provider_cancel();
}
#endif
int main(int argc, char **argv) {
#ifdef OFFICIAL_TEST
    (void)argc; (void)argv;
    official_tests();
    printf("crossplay_provider: %d failures\n", failures);
    return failures != 0;
#endif
    if (argc > 1) { /* replay */
        FILE *f = fopen(argv[1], "rb");
        if (!f) return 2;
        static char buf[CROSSPLAY_BODY_MAX + 1];
        size_t n = fread(buf, 1, CROSSPLAY_BODY_MAX, f);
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

/* FIND MATCH > JOIN with PC CROSSPLAY on, through the real menu.c, src/net/menu_net.c, the public list provider and the
 * official pins (Flycast BBA 2026-11-10: the list fetch failed, the pinned official row showed alone, "OFFICIAL", and
 * after A on it the pad read as dead). Mocked: the link, the list fetch (fails, as on that console), the native lobby
 * and the content worker. Synthetic menu flow only: no network, no Flycast or console evidence. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "mp_net.h"
#include "mp_data.h"
#include "net.h"
#include "net/crossplay_provider.h"
#include "net/crossplay_official.h"
#include "net/opence_lobby.h"
#include "net/menu_native_details.h"

static int failures, checks;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
#define PIN_INV "abababababababababababababababababababababababababababababababab"

static uint32_t now = 1000;
static int link_state = NET_L_DOWN, link_closes, fetch_error, invite_fail, route_fail, begins, ends, loans;
static union { opence_lobby_t native; uint32_t align; uint8_t bytes[MENU_NATIVE_ARENA_BYTES]; } arena;
static uint32_t generation;

/* The shared link (src/net.h). The list's link comes up at once. */
int net_link_open(uint16_t p, const net_static_t *s) { (void)p; (void)s; link_state = NET_L_UP; return 0; }
int net_link_state(void) { return link_state; }
int net_link_error(void) { return NET_E_DHCP; }
int net_link_trying(void) { return 0; }
uint32_t net_link_tx_dropped(void) { return 0; }
int net_link_type(void) { return NET_LINK_BBA; }
uint32_t net_link_ip(void) { return 0x0a000002; }
uint16_t net_link_port(void) { return 5151; }
int net_link_set_port(uint16_t p) { (void)p; return 0; }
int net_link_send(uint32_t ip, uint16_t p, const void *b, unsigned n) { (void)ip; (void)p; (void)b; return (int)n; }
int net_link_recv(void *b, unsigned n, uint32_t *ip, uint16_t *p) { (void)b; (void)n; (void)ip; (void)p; return 0; }
void net_link_close(void) { ++link_closes; link_state = NET_L_DOWN; }
uint32_t net_link_ms(void) { return now; }
int mp_data_begin(int map) { (void)map; return -1; }
int mp_data_poll(mp_data_result_t *d) { (void)d; return -1; }
void mp_data_cancel(void) {}
uint32_t mp_data_build(void) { return 1u; }   /* menu_net.c's LOCAL (LAN) list reads them (F-DC-HOST-BBA-LIST) */
uint32_t mp_data_map_crc(int map) { (void)map; return 1u; }
void *menu_native_arena_acquire(size_t n, uint32_t *g) {
    if (loans || n > sizeof arena) return NULL;
    loans = 1; *g = ++generation; return &arena.native;
}
void menu_native_arena_release(void *p) { CHECK(p == &arena.native && loans); loans = 0; memset(&arena, 0xab, sizeof arena); }

/* The native lobby: the invite route starts (or is refused at once); a route that fails closes on its next poll. */
int opence_lobby_begin(opence_lobby_t *l, const char *player, uint32_t ip, uint16_t port, uint32_t g) {
    (void)l; (void)player; (void)ip; (void)port; (void)g; CHECK(!"no typed address here"); return -1;
}
int opence_lobby_begin_invite(opence_lobby_t *l, const char *player, const char *invite, uint32_t g) {
    (void)player;
    ++begins;
    CHECK(invite && !strcmp(invite, PIN_INV));
    if (invite_fail) return -1;
    memset(l, 0, sizeof *l);
    l->generation = g; l->route_invite = invite; l->phase = OPENCE_LOBBY_ROUTE; l->map = -1;
    return 0;
}
int opence_lobby_poll(opence_lobby_t *l) {
    if (route_fail && l->phase == OPENCE_LOBBY_ROUTE) {
        l->phase = OPENCE_LOBBY_CLOSED; l->failure = OPENCE_LOBBY_TRANSPORT; l->transport_error = OPENCE_LOBBY_ROUTE_ERROR(1);
        net_link_close();   /* as the lobby does: its link goes with it */
    }
    return l->phase;
}
void opence_lobby_end(opence_lobby_t *l) { ++ends; l->phase = OPENCE_LOBBY_CLOSED; net_link_close(); }
int opence_lobby_probe_current(const opence_lobby_t *l) { (void)l; return 0; }
void opence_lobby_probe_detach(opence_lobby_t *l) { (void)l; }
/* the lobby page's session reads (menu_net.c native_tick: the XPLOBBY details row, C10/L7 START SOONER): no session runs in this harness */
unsigned opence_content_min_players(const opence_session_t *s) { (void)s; return 2u; }
int opence_transport_request(opence_transport_t *t, unsigned request) { (void)t; (void)request; return 0; }

/* The public list's platform: one pinned official server on the disc; the fetch fails as on the console. The worker runs
 * inline (the host provider test runs the real threads). */
int crossplay_platform_modem(void) { return 0; }
int crossplay_platform_link(void) {
    if (link_state == NET_L_DOWN) net_link_open(0, NULL);
    return link_state == NET_L_UP ? CROSSPLAY_LINK_UP : CROSSPLAY_LINK_OPENING;
}
void crossplay_platform_link_close(void) { if (link_state != NET_L_DOWN) net_link_close(); }
uint32_t crossplay_platform_ms(void) { return now; }
uint32_t crossplay_platform_us(void) { return now * 1000u; }
static int thread_token;
/* #484: defer holds the list's worker until run_deferred (a fetch still running when the player picks a row). */
static int defer;
static void *(*deferred_fn)(void *);
static void *deferred_arg;
int crossplay_platform_start(void *(*fn)(void *), void *arg, void **thread) {
    if (defer) { deferred_fn = fn; deferred_arg = arg; } else fn(arg);
    *thread = &thread_token; return 0;
}
static void run_deferred(void) { void *(*f)(void *) = deferred_fn; deferred_fn = NULL; defer = 0; if (f) f(deferred_arg); }
void crossplay_platform_join(void *thread) { CHECK(thread == &thread_token); }
size_t crossplay_platform_pins(char *out, size_t cap) {
    static const char pins[] = PIN_INV "\tHalo Dreamcast\n";
    const size_t n = sizeof pins - 1u < cap ? sizeof pins - 1u : cap;
    memcpy(out, pins, n);
    return n;
}
int crossplay_platform_seed(void *c, uint8_t out[64], uint32_t *utc) { (void)c; memset(out, 1, 64); *utc = 1; return 0; }
/* The list: the pinned server, listed (a pin only marks a listed row since 2026-11-19; the list down is an error page, tested by the provider's own test). */
int crossplay_platform_get(const crossplay_fetch_t *f, crossplay_fetch_stats_t *s) {
    static const char list[] = "warthog-list 1 1\n" PIN_INV "\tHalo Dreamcast\thangemhigh\t2\tSlayer\t0\t2\t42\tNA\topen\tlinux\tdedicated\tdelta\n" "end\n";   /* #493: fields 11-13 platform, hosting, protocol */
    (void)s;
    if (fetch_error) return fetch_error;
    return f->sink(f->sink_user, list, sizeof list - 1u) ? DB_ERR_PROTOCOL : DB_ERR_NONE;
}
void crossplay_platform_report(const crossplay_fetch_stats_t *s, const crossplay_catalog_t *c, int e, uint32_t a, uint32_t b, uint32_t d) {
    (void)s; (void)c; (void)e; (void)a; (void)b; (void)d;
}

static void tick(menu_t *m) { now += 33; menu_update(m, 0, now); }
static void tap(menu_t *m, unsigned input) { tick(m); now += 33; menu_update(m, input, now); tick(m); }
static const directory_browser_view_t *xv(void) { return crossplay_provider_view(); }

/* FIND MATCH (the hub row: native admission on, no CROSSPLAY row), JOIN: the list, fetched and failed, the pin alone on it. */
static void open_list(menu_t *m) {
    CHECK(!loans && link_state == NET_L_DOWN);
    menu_init(m); m->page = PAGE_MP_HUB; m->mp_hub_row = MP_HUB_ONLINE;
    tap(m, INPUT_ACCEPT); m->mp_crossplay |= MENU_XPLAY_FIND; m->mp_online_row = MP_ONLINE_GO;   /* PLAY ONLINE, CROSSPLAY ON */
    tap(m, INPUT_ACCEPT); CHECK(m->mp_native && m->page == PAGE_MP_KIND && m->mp_kind == MP_KIND_FIND && m->mp_kind_row == MP_KIND_JOIN);
    now += CROSSPLAY_REFRESH_MS; tap(m, INPUT_ACCEPT);
    CHECK(m->page == PAGE_MP_BROWSER);
    for (int i = 0; i < 8 && xv()->state == DB_LOADING; i++) tick(m);
    CHECK(xv()->state == DB_READY && !xv()->feed_down && xv()->count == 1);
    CHECK(xv()->rows[0].official && xv()->rows[0].joinable);   /* the listed server, marked by the pin */
    CHECK(menu_xp_row_host_tag(0) == MENU_HOST_TAG_DEDICATED && menu_xp_row_host_tag(1) == MENU_HOST_TAG_NONE);   /* #493: the details pane's tag; past the rows none */
    m->mp_row = 1;   /* the cursor on the pinned row, as the player had it */
}
static void back_out(menu_t *m) {
    tap(m, INPUT_BACK);
    if (m->page == PAGE_MP_JOIN) tap(m, INPUT_BACK);
    CHECK(m->page == PAGE_MP_KIND && m->mp_kind_row == MP_KIND_JOIN);
    for (int i = 0; i < 8; i++) tick(m);
    CHECK(link_state == NET_L_DOWN && !loans && crossplay_provider_drained());
}

int main(void) {
    menu_t m;
    /* 1. The console's case: A on the pin some time after the failed fetch. The pin is the disc's, not a listing: it does not
     * go stale, and A starts its join (it used to go silently unjoinable after 90 s while the card still said OFFICIAL). */
    open_list(&m);
    now += 91000u; tick(&m);   /* past the old 90 s grey-out: the page has fetched again by itself, the row still joins */
    CHECK(xv()->state == DB_READY && xv()->rows[0].joinable);
    tap(&m, INPUT_ACCEPT);
    CHECK(begins == 1 && m.page == PAGE_MP_JOIN && m.mp_join_listed && loans);
    /* The route fails: the page says so, and B goes back. */
    route_fail = 1; tick(&m); tick(&m);
    CHECK(!loans && m.mp_net.lost);
    back_out(&m);
    route_fail = 0;

    /* 2. A join that cannot start (refused at once): the list was already given up for the join, so the page says the join
     * failed, the pad still moves, REFRESH brings the pin back, and B leaves. Before: an empty list and no word. */
    open_list(&m);
    invite_fail = 1;
    tap(&m, INPUT_ACCEPT);
    CHECK(begins == 2 && m.page == PAGE_MP_BROWSER && !loans);
    CHECK(xv()->state == DB_ERROR && xv()->error == DB_ERR_JOIN && xv()->count == 0);
    tap(&m, INPUT_DOWN); CHECK(m.mp_row == 0);   /* REFRESH alone wraps onto itself */
    tap(&m, INPUT_UP); CHECK(m.mp_row == 0);
    invite_fail = 0;
    now += CROSSPLAY_REFRESH_MS; tap(&m, INPUT_ACCEPT);   /* REFRESH */
    for (int i = 0; i < 8 && xv()->state == DB_LOADING; i++) tick(&m);
    CHECK(xv()->state == DB_READY && !xv()->feed_down && xv()->count == 1 && xv()->rows[0].joinable);
    back_out(&m);

    /* 3. The failed-fetch list itself stays navigable: UP / DOWN wrap over REFRESH and the pin; B leaves. */
    open_list(&m);
    const int start_row = m.mp_row, list_rows = (int)xv()->count + 1;   /* the cursor starts where open_list left it (REFRESH, then the matches; DIRECT CONNECT left 2026-11-30) */
    tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN); tap(&m, INPUT_DOWN);   /* wraps over REFRESH and the matches */
    CHECK(m.mp_row == (start_row + 3) % list_rows);
    back_out(&m);

    /* 4. #484 (b25 log: XPJOIN, then no route, then XPLIST error=1): A on a row while the page's own refetch still runs. The join waits for the
     * fetch (it used to fail on the spot), then starts; REFRESH and DISCONNECT wait for it; past 30 s the card says how long; B cancels it. */
    open_list(&m);
    const int b0 = begins, e0 = ends;
    defer = 1;
    now += 91000u; tick(&m); tick(&m);   /* the page asks for its own refetch, the next poll starts it: still running */
    CHECK(!crossplay_provider_drained() && xv()->rows[0].joinable);
    tap(&m, INPUT_ACCEPT);
    CHECK(begins == b0 && m.page == PAGE_MP_JOIN && menu_net_joining() && menu_net_join_busy() && m.mp_net.status == NET_PLAY_JOINING);   /* a join under way, not a failure */
    menu_directory_refresh(&m);
    CHECK(xv()->state != DB_LOADING);   /* a list request beside the join waits for it (b25: 630 ms a fetch) */
    run_deferred(); tick(&m); tick(&m);
    CHECK(begins == b0 + 1 && loans && menu_net_joining());   /* the fetch drained: the join started */
    now += 31000u; tick(&m);
    CHECK(m.mp_join_wait_s >= 30);   /* the JOIN card's "No answer for N seconds." */
    tap(&m, INPUT_BACK);
    CHECK(ends == e0 + 1 && m.page == PAGE_MP_KIND && !menu_net_joining() && m.mp_join_wait_s == 0);   /* B CANCEL */
    for (int i = 0; i < 8; i++) tick(&m);
    CHECK(link_state == NET_L_DOWN && !loans && crossplay_provider_drained());
    tap(&m, INPUT_BACK);

    /* 5. The fetch never drains: the pick gives up after the bound (8 s) and says the join failed, as a pick refused at once. */
    open_list(&m);
    const int b1 = begins;
    defer = 1;
    now += 91000u; tick(&m); tick(&m);
    tap(&m, INPUT_ACCEPT);
    CHECK(m.page == PAGE_MP_JOIN && menu_net_joining());
    now += 8100u; tick(&m);
    CHECK(begins == b1 && m.page == PAGE_MP_BROWSER && !menu_net_joining() && xv()->state == DB_ERROR && xv()->error == DB_ERR_JOIN);
    run_deferred(); tick(&m); tick(&m);
    back_out(&m);

    crossplay_provider_cancel();
    printf("xp_pin_join_menu: %d checks, %d failures (synthetic menu flow only)\n", checks, failures);
    return failures != 0;
}

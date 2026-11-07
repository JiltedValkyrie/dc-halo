/* src/net/menu_net.c (F-NET-JOIN-UI, MP ELF only: mk/mp.mk, outside the Makefile wildcard of src/ files): the MULTIPLAYER HOST / JOIN / LEAVE pages' link.
 * One net_play_t (src/net_play.h, 636 B static, no heap); menu.c calls these through weak hooks (menu.h), so a host test of menu.c alone links without it.
 *
 * Each frame menu_net_tick polls the link and the session and copies what the pages draw into m->mp_net (menu_t: the page cache sees a change). A failed link
 * is closed here at once (Senior 2026-11-03: host / join refuse a FAILED link, so the player's next HOST / JOIN opens a fresh one, never a redial loop);
 * its error and CONNECTION LOST stay on the page until the next HOST / JOIN.
 *
 * Who the player is on the wire (HELLO / WELCOME): the callsign is the OUTPOST profile's (m->op.tag, 1-4 characters; "SPARTAN" when there is none, Lead 2026-11-03: CE has no default player name, SPARTAN is the human default of MP_BOT_NAMES.md), the colour
 * the team's in TEAM SLAYER (RED / BLUE, OpenCE game_engine.c:7320 team colour) else the profile's (m->op.colour, a hue, outpost_profile.h opp_colour_argb).
 * The build hash is FNV-1a of halo_version_long(): two images of different builds refuse each other (NET_R_BUILD).
 * F-MP-XBOX-PROBE: one xbp_t (68 B static) for LOCAL (LAN) JOIN with CROSSPLAY XBOX; it runs only while that page and value stay, and only with no session
 * (xbp_start moves a kept 5150 link to 5151); its outcome is one pop-up: the first answer "This build cannot join Xbox matches.", none, or the link's failure. */
#include "../menu.h"
#include "../net_play.h"
#include "../version.h"
#include "xbox_probe.h"
#include "pubaddr.h"
_Static_assert(sizeof(((menu_net_view_t *)0)->xb_ip) / sizeof(uint32_t) == XBP_MAX, "the page keeps every address the search keeps");
#include <string.h>

#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif

#define MENU_NET_HUE_RED 0u      /* opp_colour_argb hues: 0 red, 170 blue (240 degrees) */
#define MENU_NET_HUE_BLUE 170u

static net_play_t np;
static xbp_t xbp;
static pubaddr_t pa;       /* F-MP-PUBADDR: 32 B static, the HOST page's public address */
static uint8_t pa_tried;   /* a lookup ran for this visit of the HOST page */

static uint32_t menu_net_build(void) {
    uint32_t h = 2166136261u;
    for (const char *c = halo_version_long(); c && *c; c++) h = (h ^ (uint8_t)*c) * 16777619u;
    return h;
}

static void menu_net_me(const menu_t *m, net_player_t *me) {
    memset(me, 0, sizeof *me);
    me->colour = mp_type_teams(m->mp_type) ? (m->mp_team ? MENU_NET_HUE_BLUE : MENU_NET_HUE_RED) : m->op.colour;
    const size_t n = strnlen(m->op.tag, OPS_TAG_LEN);
    memcpy(me->name, n ? m->op.tag : "SPARTAN", n ? n : sizeof "SPARTAN" - 1);   /* no terminator copied: the memset keeps one */
}

/* a new HOST / JOIN: what the last link left on the page goes */
static void menu_net_fresh(menu_t *m) { m->mp_net.error = 0; m->mp_net.lost = 0; m->mp_net.reason = 0; }

/* her rule 11-05: the failure the session status just turned into, as a pop-up (menu_mp_fail); once, on the change (the link / session serial row prints too) */
static int menu_net_why(int st) {
    switch (st) {
    case NET_PLAY_LINK_FAILED:
        switch (net_link_error()) {
        case NET_E_NO_ADAPTER: return MP_FAIL_NO_LINK;
        case NET_E_DHCP: return MP_FAIL_DHCP;
        case NET_E_NO_DIALTONE: return MP_FAIL_DIALTONE;
        case NET_E_NO_CARRIER: return MP_FAIL_CARRIER;
        case NET_E_PPP: return MP_FAIL_LOGIN;
        case NET_E_BIND: return np.role == NET_ROLE_HOST ? MP_FAIL_PORT_BUSY_HOST : MP_FAIL_PORT_BUSY_JOIN;
        case NET_E_NOMEM: return MP_FAIL_NOMEM;
        case NET_E_LINK_LOST: return MP_FAIL_LINK_LOST;
        default: return MP_FAIL_NET_START;   /* NET_E_SOCKET */
        }
    case NET_PLAY_NO_ANSWER: return MP_FAIL_NO_ANSWER;
    case NET_PLAY_REFUSED: { const int r = net_play_reason(&np); return r == NET_R_OLD || r == NET_R_NEW || r == NET_R_BUILD ? MP_FAIL_VERSION : MP_FAIL_REFUSED; }
    case NET_PLAY_LOST: return MP_FAIL_HOST_LOST;
    default: return -1;
    }
}

static uint8_t menu_net_xb_view(int st) { return st == XBP_LINK || st == XBP_SEARCHING ? MENU_XB_SEARCHING : st == XBP_DONE ? MENU_XB_DONE : MENU_XB_IDLE; }

/* The search's frame: stopped once the page leaves LOCAL (LAN) with XBOX; the view for the JOIN note; 1 when it showed a pop-up this frame */
static int menu_net_xbox_step(menu_t *m) {
    menu_net_view_t *v = &m->mp_net;
    if (xbp.state != XBP_LINK && xbp.state != XBP_SEARCHING) return 0;
    if (m->page != PAGE_MP_KIND || m->mp_kind != MP_KIND_LAN || menu_mp_lan_xplay(m) != MENU_LAN_XBOX) { xbp_stop(&xbp); v->xb_state = menu_net_xb_view(xbp.state); return 0; }
    const unsigned had = xbp.count;
    const int st = xbp_tick(&xbp, net_link_ms());
    v->xb_state = menu_net_xb_view(st); v->xb_count = xbp.count;
    for (unsigned i = 0; i < XBP_MAX; i++) v->xb_ip[i] = i < xbp.count ? xbp.r[i].ip : 0u;
    const int why = st == XBP_FAILED ? xbp.fail : !had && xbp.count ? MP_FAIL_XBOX_JOIN : st == XBP_DONE && !xbp.count ? MP_FAIL_XBOX_NONE : -1;
    if (why < 0) return 0;
    menu_mp_fail(m, why);
    return 1;
}

int menu_net_xbox(menu_t *m) {
    if (np.opened) return MP_FAIL_CLOSING_JOIN;   /* a session still holds the link (Lead: the search only with none) */
    const int r = xbp_start(&xbp, net_link_ms());
    if (r) return r;
    m->mp_net.xb_state = MENU_XB_SEARCHING; m->mp_net.xb_count = 0; memset(m->mp_net.xb_ip, 0, sizeof m->mp_net.xb_ip);
    return -1;
}

void menu_net_tick(menu_t *m) {
    static uint8_t last;   /* the status last frame */
    menu_net_view_t *v = &m->mp_net;
    const int shown = menu_net_xbox_step(m);   /* first: a link failure under the search is its pop-up, not a second one below */
    const int st = net_play_poll(&np, 0, 0);
    if (st != last) { last = (uint8_t)st; if (!shown) menu_mp_fail(m, menu_net_why(st)); }   /* -1: not a failure, nothing shown */
    if (st == NET_PLAY_LINK_FAILED) {
        v->error = (uint8_t)net_link_error();
        net_play_leave(&np, NET_R_QUIT);   /* closes the FAILED link: the next HOST / JOIN is a new open */
    }
    if (net_play_take_lost(&np)) v->lost = 1;
    v->ind = net_play_indicator(&np);
    v->status = (uint8_t)st;
    v->trying = (uint8_t)net_link_trying();
    v->busy = (uint8_t)net_play_link_busy(&np);
    const int up = net_link_state() == NET_L_UP;
    if (m->page == PAGE_MP_HOST) {   /* once per visit, when the link is up: NAT-PMP, then STUN (src/net/pubaddr.h) */
        if (!up && pa.state != PA_IDLE) pubaddr_reset(&pa);   /* the link went: what it found is gone */
        if (up && !pa_tried) { pa_tried = 1; pubaddr_start(&pa, net_link_ms()); }
        else if (up) pubaddr_tick(&pa, net_link_ms());
        v->pub_state = !up && v->error ? (uint8_t)PA_NOLINK : pa.state;
        v->pub_ip = pubaddr_shown(&pa);
    } else {
        pa_tried = 0;   /* the next visit asks again; a found mapping stays until B / the link closes */
    }
    v->link = up ? (uint8_t)net_link_type() : (uint8_t)NET_LINK_NONE;
    v->ip = up ? net_link_ip() : 0;
    v->port = up ? net_link_port() : 0;
    if (np.started) v->reason = (uint8_t)net_play_reason(&np);
    v->match = np.role == NET_ROLE_GUEST && net_play_joined(&np) ? *net_play_match(&np) : (net_match_t){ 0 };
    v->players = (uint8_t)net_play_slots(&np, v->slots);
}

int menu_net_host(menu_t *m) {
    net_player_t me;
    menu_net_me(m, &me);
    const net_match_t match = { 0, (uint8_t)m->mp_map, (uint8_t)m->mp_type, (uint8_t)(mp_type_score_value(m->mp_type, m->mp_score) > 255 ? 255 : mp_type_score_value(m->mp_type, m->mp_score)), net_link_ms() | 1u, 0u };   /* score: the SCORE row's number in its own unit (kills, captures, minutes, laps; the byte holds 255 at most: the 500 kills row sends 255, to widen with the wire); seed: the clock, never 0; map crc: step 5 */
    menu_net_fresh(m);
    return net_play_host(&np, menu_net_build(), &match, &me, SERIAL_VERBOSE);
}

int menu_net_join(menu_t *m) {
    const uint32_t ip = menu_mp_join_ip(m);
    const uint16_t port = menu_mp_join_port(m);
    if (!ip || !port) return -1;
    net_player_t me;
    menu_net_me(m, &me);
    menu_net_fresh(m);
    return net_play_join(&np, menu_net_build(), &me, ip, port, SERIAL_VERBOSE);
}

void menu_net_end(void) { pubaddr_stop(&pa); pa_tried = 0; net_play_end(&np, NET_R_QUIT); }
void menu_net_leave(void) { pubaddr_stop(&pa); pa_tried = 0; net_play_leave(&np, NET_R_QUIT); }

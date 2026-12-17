/* src/net/menu_net.c (F-NET-JOIN-UI, MP ELF only: mk/mp.mk, outside the Makefile wildcard of src/ files): the MULTIPLAYER HOST / JOIN / LEAVE pages' link.
 * One mp_lobby_t (src/mp_lobby.h, bounded static state, no heap); menu.c calls these through weak hooks (menu.h), so a host test of menu.c alone links without it.
 *
 * Each frame menu_net_tick polls the link and the session and copies what the pages draw into m->mp_net (menu_t: the page cache sees a change). A failed link
 * is closed here at once (Senior 2026-11-03: host / join refuse a FAILED link, so the player's next HOST / JOIN opens a fresh one, never a redial loop);
 * its error and CONNECTION LOST stay on the page until the next HOST / JOIN.
 *
 * Who the player is on the wire (HELLO / WELCOME): the callsign is the OUTPOST profile's (m->op.tag, 1-4 characters; "SPARTAN" when there is none, Lead 2026-11-03: CE has no default player name, SPARTAN is the human default of MP_BOT_NAMES.md), the colour
 * byte the CUSTOMISE row and the team asked for (net_roster.h; the host resolves both in its roster, OpenCE game_engine.c:7320 team colour).
 * The build value comes from the version string, no disc read (src/net/mp_data_kos.c, 11-05); a listed or joined match is admitted on it alone.
 * The menu owns the only controller; main.c must not tick a second lobby. Online LOAD dispatch never substitutes an offline launch. */
#define MENU_NET_IMPLEMENTATION
#include "xp_tunnel.h"
#include "../menu.h"
#include "../net_play.h"
#include "../mp_lobby.h"
#include "../mp_data.h"
#include "../net_lan_beacon.h"
#include "../mp_net.h"
#include "../map_mp.h"
#include "../menu_mp_opt.h"
#include "../mp_vehicles.h"
#include "directory_runtime.h"
#include "directory_publish.h"
#include "directory_relay.h"
#include "directory_setup.h"
#include "../dce_mem.h"
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
#include "crossplay_provider.h"
#include "crossplay_route.h"
#include "crossplay_official.h"
static const menu_t *xplist_menu; /* menu_net_tick is first to use it */
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
#include "pubaddr.h"
#include "net_wait.h"
_Static_assert(MENU_MP_NET_MAPS == MP_DATA_NET_MAPS && MP_DATA_NET_MAPS == MAP_MP_COUNT,
               "the setup page's network map test (menu.h menu_mp_net_rules)");
#include <stdlib.h>   /* free / calloc: the LOCAL (LAN) list (F-DC-HOST-BBA-LIST) */
#include <string.h>
#include "menu_room.h"   /* the lobby's room name */
#if DCE_OPENCE
#include "opence_lobby.h"
#include "menu_native_details.h"
#include "join_reasons.h"
#include "../xp_name.h"
#include "../map_mp.h"
static opence_lobby_t *native; /* 4 B, paid by discarded 12 B icon header */
#endif

#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif

#define NET_POLL_GAP_ROW_MS 3000u

static mp_lobby_t lobby;
static uint8_t directory_leave_pending;
static uint8_t online_action; /* 1 refresh,2 host; never manual direct connect */
/* DISCONNECT is bounded: the workers (list, setup, relay, publish) get NET_CLOSE_WAIT_MS to drain, then the link closes for the player whatever they
 * are doing. The KOS stack itself is freed only once every worker has ended (net_kos.c net_park: hung up, stack kept), never under a live call. */
static uint32_t leave_ms;
static int leave_forced(void) { return net_wait_expired(leave_ms, net_link_ms(), NET_CLOSE_WAIT_MS); }
static int online_workers_drained(void) { return directory_runtime_drained()&&directory_publish_drained()&&directory_setup_drained()&&directory_relay_drained(); }
static uint32_t online_generation,online_stamp;
/* F-NET-CONNECT-FIRST (2026-11-23: connect once, stay connected, no redial per action). The first networking page of a visit (FIND MATCH, LOCAL (LAN), HEAD-TO-HEAD (IP), ONLINE
 * SETUP, a host's SET UP MATCH; never OFFLINE (BOTS), which needs no link and would dial the modem for nothing) opens ONE link and holds it (net.h net_link_hold): the list, the setup, a host,
 * a join and the lobby ends then leave an UP link up. It closes in one place, menu_net_leave (B from the hub, DISCONNECT, an offline match, LINK FAILED). A failed dial shows its error and is
 * not redialled by itself: the next action opens a link as before. Heap while held: 167 KB on the BBA, about 67 KB on the modem (net_kos.c); the match start asks nothing new (a net match
 * already loads with the link up) and a campaign or offline match never loads with it up (leave first). OpenCE: none (the network path is Chupathingy / our own, networking rule 11-23). */
static uint8_t connect_on, connect_tried, enter_pending, was_net_page;
static int net_page(const menu_t *m) {   /* an if chain: the PAGE_MP_* values are casts past menu_page_t's enumerators (-Wswitch) */
    const unsigned page = (unsigned)m->page;
    if (page == (unsigned)PAGE_MP_KIND || page == (unsigned)PAGE_MP_BIG || page == (unsigned)PAGE_MP_BROWSER || page == (unsigned)PAGE_MP_JOIN || page == (unsigned)PAGE_MP_HOST) return 1;
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    if (page == (unsigned)PAGE_MP_SETUP) return 1;
#endif
    return page == (unsigned)PAGE_MP && m->mp_kind != MP_KIND_OFFLINE;
}
static uint8_t host_listed;   /* FIND MATCH host: the only host the directory (and its relay) carries */
static pubaddr_t pa;          /* F-MP-PUBADDR: 32 B static, the typed-direct HOST page's public address */
static uint8_t pa_tried;      /* a lookup ran for this visit of the HOST page */
#define np lobby.play
static int host_open(menu_t *m);
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
#include "directory_console_kos.h"
#include "directory_platform.h"
#endif
static uint32_t online_identity(const menu_t *m,unsigned action) {
    uint32_t h=2166136261u;
    const unsigned values[]={action,(unsigned)m->page,(unsigned)m->mp_row,(unsigned)menu_mp_crossplay_on(m),
        action==2?(unsigned)m->mp_map:0,action==2?(unsigned)m->mp_type:0,
        action==2?(unsigned)m->mp_score:0,action==2?(unsigned)m->mp_team:0,
        action==2?(unsigned)m->op.colour:0};
    for(unsigned i=0;i<sizeof values/sizeof *values;i++)h=(h^values[i])*16777619u;
    if(action==2)for(unsigned i=0;i<OPS_TAG_LEN;i++)h=(h^(unsigned char)m->op.tag[i])*16777619u;
    return h;
}
const struct directory_setup_view *menu_online_view(void) {return directory_setup_view();}
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
int menu_online_capture(void) {return directory_console_active();}
#endif
/* #339: a held failure note goes with the button that dismissed it; the row says which (b6: the note "flashed away", nothing said why). */
static void online_why_dismiss(const char *by) {
    if(!directory_setup_view()->why)return;
    printf("ONLINE SETUP: note %u cleared by %s\n",(unsigned)directory_setup_view()->why,by);
    directory_setup_why_clear();
}
void menu_online_cancel(void) {
    online_why_dismiss("cancel");
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    directory_console_cancel();
#endif
    if(online_action||!directory_setup_drained()) {
        online_action=0;directory_setup_cancel();
    }
}
static int online_begin(menu_t *m,unsigned action) {
    if(online_action) {
        const directory_setup_view_t *v=directory_setup_view();
        if(v->state==DSET_CHECKING)return 1;
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
        if(directory_console_active())return 1;
        if(v->state==DSET_NEEDS_TRANSFER)return directory_console_begin(1,action==2)?1:-1;
        /* RENEW (owner 11-09, was a dead end: CHECK VMU only re-read it): the record is intact (a damaged one is NEEDS_TRANSFER above) but its window
         * lapsed, or it was never clock-trusted (a browser record whose enrollment failed writes flag 0). The signed-time sync renews it in place:
         * same HALONETK, seed ratcheted, flag 2 for 30 days. A gather would only run the same sync (directory_console_setup keeps an intact seed).
         * Disarmed first: the worker skips the sync while any session is armed. HOST/JOIN enroll an unapproved key on their first refusal. */
        if(v->state==DSET_RENEW){directory_platform_disarm();return directory_console_begin(0,action==2)?1:-1;}
#endif
        /* CHECK VMU retries validation only. KOS may reuse the same device
         * pointer after removal/reinsertion; no private setup is implied. */
    }
    directory_runtime_cancel();
    online_generation=directory_setup_begin(action==2);if(!online_generation)return -1;
    online_action=(uint8_t)action;online_stamp=online_identity(m,action);
    /* A platform test can complete immediately; real VMU checks are async. */
    if(directory_setup_view()->state==DSET_READY){online_action=0;return 0;}
    return 1;
}
static void online_poll(menu_t *m) {
    if(online_action&&online_stamp!=online_identity(m,online_action))menu_online_cancel();
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    if(directory_console_active()) {
        if(directory_console_poll()&&online_action)online_generation=directory_setup_begin(online_action==2);
        m->mp_setup_revision=directory_setup_view()->revision;
        if(directory_console_active())return;
    }
#endif
    if(directory_runtime_drained()&&directory_publish_drained())directory_setup_poll();
    const directory_setup_view_t *v=directory_setup_view();
    m->mp_setup_revision=v->revision;
    if(!online_action||!directory_setup_drained()||v->generation!=online_generation)return;
    if(directory_setup_device_changed()) {
        online_generation=directory_setup_begin(online_action==2);return;
    }
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    if(v->state==DSET_SYNC){directory_console_begin(0,online_action==2);return;}
#endif
    if(v->state!=DSET_READY)return;
    const unsigned action=online_action;online_action=0;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    if(action==1&&menu_mp_crossplay_on(m)){crossplay_provider_refresh();return;}
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
    if(action==3)return;   /* the ONLINE SETUP page: the card is READY, that is all it asked for */
    if(action==1)directory_runtime_refresh(menu_mp_crossplay_on(m)?DB_PROTOCOL_NATIVE:DB_PROTOCOL_DCE);
    else if(!host_open(m)){m->page=PAGE_MP_HOST;m->mp_start_wait=0;}
}
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
/* MULTIPLAYER > ONLINE SETUP (action 3). Opening checks the VMU: a card that needs only its signed-time sync runs it by itself (online_poll), a blank one
 * shows the offer. A then does what the card needs: the offer starts the gather, a card that is set up or due renewal (DSET_RENEW) is renewed (a fresh
 * sync, which moves its valid-until date 30 days on), anything else checks the VMU again (CORRUPT, CLOCK, FULL, a failed setup: the check finds what the
 * card needs now; CLOCK and FULL need the player first). */
void menu_online_open(menu_t *m) { (void)online_begin(m, 3); }
void menu_online_act(menu_t *m) {
    online_why_dismiss("A");   /* #339: TRY AGAIN on a held note: the try below starts from what the card needs now */
    const directory_setup_view_t *v = directory_setup_view();
    if ((v->state == DSET_READY || v->state == DSET_SYNC) && !directory_console_active()) directory_platform_disarm();
    /* RENEW NOW on a set-up card (networking review E-1, 2026-11-09): the page's row on a READY card. It was a silent re-check: online_begin renews
     * DSET_RENEW only. Now the card gets the same signed-time sync (no gather; session disarmed above); the check after it finds the new date. */
    if (v->state == DSET_READY && !directory_console_active() && directory_console_begin(0, 0)) {
        online_action = 3; online_stamp = online_identity(m, 3);
        return;
    }
    (void)online_begin(m, 3);
}
#endif

static void directory_host_poll(void) {
    if(host_listed&&!directory_leave_pending&&lobby.checked&&!lobby.preparing&&!lobby.data_error&&
       np.opened&&np.started&&np.role==NET_ROLE_HOST&&net_link_state()==NET_L_UP&&mp_lobby_publish_open(&lobby)) {
        const net_match_t *match=net_play_match(&np);
        directory_publish_info_t info={0};
        info.build=np.build;info.map_crc=match->map_crc;info.port=net_link_port();
        info.map=match->map;info.mode=match->gametype;info.score=match->score;
        /* A held slot is not counted, so its owner can still pick the row; a stranger who tries it is refused FULL by the host. */
        info.players=(uint8_t)(1u+net_play_guests(&np));info.capacity=(uint8_t)net_play_capacity(&np);info.flags=(uint8_t)(net_play_limit_flags(&np)&NET_LIMIT_LISTING_MASK);
        info.held=mp_lobby_publish_mode(&lobby)==2;info.match=mp_lobby_phase(&lobby)>=NET_PRE_LOAD;
        dce_memcpy(info.name,np.s.me.name,NET_NAME_LEN);
        directory_publish_poll(&info);
    } else directory_publish_poll(NULL);
}

/* ---- F-DC-HOST-BBA-LIST: the LOCAL (LAN) list (2026-11-23). A BBA host in LOCAL (LAN) sends src/net_lan_beacon.h's datagram once a second to the subnet while its lobby is open; the JOIN page of
 * LOCAL (LAN) listens on LAN_BEACON_PORT and shows what it hears in the same browser page as FIND MATCH. Dreamcast only, no server, one held link (F-NET-CONNECT-FIRST). The list and its
 * view live on the heap only while the page is open: resident 0, 2,156 B (table + view) while it is. ---- */
typedef struct { lan_list_t list; directory_browser_view_t view; uint32_t scan_until, seen_revision; uint16_t heard, decoded; uint8_t pick[DIRECTORY_BROWSER_ROWS], opened, scanned; } lan_ui_t;
static lan_ui_t *lan_ui;
static uint8_t lan_host, lan_host_logged;   /* host_open: this lobby is a LOCAL (LAN) one and sends the beacon */
static uint32_t lan_beacon_next;

static void lan_host_poll(void) {
    if (!lan_host || !np.opened || !np.started || np.role != NET_ROLE_HOST || net_link_state() != NET_L_UP || net_link_type() != NET_LINK_BBA ||
        !lobby.checked || lobby.preparing || lobby.data_error || mp_lobby_phase(&lobby) >= NET_PRE_LOAD) return;   /* a started match is not advertised */
    const uint32_t now = net_link_ms();
    if ((int32_t)(now - lan_beacon_next) < 0) return;
    lan_beacon_next = now + LAN_BEACON_MS;
    const net_match_t *match = net_play_match(&np);
    lan_beacon_t b;
    dce_memset(&b, 0, sizeof b);
    b.build = np.build; b.map_crc = match->map_crc; b.port = net_link_port(); b.map = match->map; b.mode = match->gametype; b.score = match->score;
    b.players = (uint8_t)(1u + net_play_guests(&np)); b.capacity = (uint8_t)net_play_capacity(&np);
    b.flags = (uint8_t)(net_play_limit_flags(&np) & NET_LIMIT_LISTING_MASK) | (b.players >= b.capacity || np.locked ? LAN_BEACON_FULL : 0u);
    dce_memcpy(b.name, np.s.me.name, NET_NAME_LEN);
    uint8_t w[LAN_BEACON_BYTES];
    const int sent = net_lan_send(LAN_BEACON_PORT, w, lan_beacon_encode(w, &b));
#if SERIAL_VERBOSE
    if (!lan_host_logged) { lan_host_logged = 1; printf("LANLIST host beacon: %s, port %u, %u/%u, first send %d\n", b.name, (unsigned)b.port, (unsigned)b.players, (unsigned)b.capacity, sent); }
#else
    (void)sent;
#endif
}
static void lan_ui_close(void) { net_lan_close(); free(lan_ui); lan_ui = NULL; }
static void lan_view_fail(lan_ui_t *u, unsigned error) { u->view.state = DB_ERROR; u->view.error = (uint8_t)error; u->view.count = 0; u->view.revision++; }
/* the heard rows as the browser's rows: a row is joinable when it is the same build with the same map data and still has room (the internet list's test) */
static void lan_view_rebuild(lan_ui_t *u, uint32_t now) {
    directory_browser_view_t *v = &u->view;
    const uint32_t build = mp_data_build();
    v->count = 0;
    for (unsigned i = 0; i < LAN_BEACON_ROWS && v->count < DIRECTORY_BROWSER_ROWS; i++) {
        const lan_row_t *r = &u->list.row[i];
        if (!r->used) continue;
        directory_browser_row_t *row = &v->rows[v->count];
        dce_memset(row, 0, sizeof *row);
        const map_mp_t *map = r->b.map < MAP_MP_COUNT ? map_mp(MAP_MP_FIRST + r->b.map) : NULL;
        dce_memcpy(row->name, r->b.name, sizeof r->b.name);
        strncpy(row->map, map ? map->info.title : "UNAVAILABLE", sizeof row->map - 1);
        strncpy(row->mode, net_game_name(r->b.mode), sizeof row->mode - 1);
        row->players = r->b.players; row->capacity = r->b.capacity; row->protocol = DB_PROTOCOL_DCE;
        row->joinable = map && r->b.build == build && mp_data_map_crc(r->b.map) == r->b.map_crc && !(r->b.flags & LAN_BEACON_FULL) && r->b.players < r->b.capacity;
        u->pick[v->count++] = (uint8_t)i;
    }
    v->state = v->count ? DB_READY : (int32_t)(now - u->scan_until) < 0 ? DB_LOADING : DB_EMPTY;
    v->revision++;
}
/* once a frame while the list is open: opens the socket when the link is up, drains the beacons (at most 8 a frame), expires, redraws on a change */
static void lan_list_tick(menu_t *m) {
    lan_ui_t *u = lan_ui;
    if (!u) return;
    const uint32_t now = net_link_ms();
    const int link = net_link_state();
    if (u->view.state == DB_ERROR) return;
    if (link == NET_L_FAILED || (link == NET_L_UP && net_link_type() != NET_LINK_BBA)) { lan_view_fail(u, DB_ERR_NETWORK); m->mp_lan_revision = u->view.revision; return; }   /* a modem line has no LAN */
    if (link != NET_L_UP) return;   /* still dialling: the list shows "finding" (the scan clock starts when the socket does) */
    if (!u->opened) {
        if (net_lan_open(LAN_BEACON_PORT) < 0) { lan_view_fail(u, DB_ERR_NETWORK); m->mp_lan_revision = u->view.revision; return; }
        u->opened = 1; u->scan_until = now + 2u * LAN_BEACON_MS + 300u;   /* two beacons and a margin: a host heard once a second shows within it */
#if SERIAL_VERBOSE
        printf("LANLIST listening on %u\n", (unsigned)LAN_BEACON_PORT);
#endif
    }
    uint8_t buf[LAN_BEACON_BYTES + 1u];   /* one byte over: a longer datagram reads as too long and is refused */
    for (unsigned k = 0; k < 8u; k++) {
        uint32_t ip; uint16_t port; lan_beacon_t b;
        const int n = net_lan_recv(buf, sizeof buf, &ip, &port);
        if (n <= 0) break;
        if (u->heard < 0xffffu) u->heard++;
        if (lan_beacon_decode(&b, buf, (unsigned)n)) { if (u->decoded < 0xffffu) u->decoded++; (void)lan_list_note(&u->list, ip, &b, now); }
    }
    (void)lan_list_expire(&u->list, now);
    const int scanning = (int32_t)(now - u->scan_until) < 0;
    if (u->list.revision != u->seen_revision || (!scanning && !u->scanned)) {
        const int scan_ended = !scanning && !u->scanned;
        u->seen_revision = u->list.revision; u->scanned = !scanning;
        lan_view_rebuild(u, now);
        if (scan_ended)   /* once a scan: an empty list says whether nothing came (another network, an isolated emulator) or nothing matched */
            printf("LANLIST scan heard=%u beacons=%u rows=%u\n", (unsigned)u->heard, (unsigned)u->decoded, (unsigned)u->view.count);
        m->mp_lan_revision = u->view.revision;   /* the title menu redraws only when menu_t changes: a new list shows there */
    }
}
/* REFRESH on the LOCAL (LAN) list: a clean table, a new scan */
static void lan_list_refresh(menu_t *m) {
    if (!lan_ui) { lan_ui = calloc(1, sizeof *lan_ui); if (!lan_ui) return; }
    lan_ui_t *u = lan_ui;
    dce_memset(&u->list, 0, sizeof u->list);
    u->seen_revision = 0; u->scanned = 0; u->heard = u->decoded = 0; u->scan_until = net_link_ms() + 2u * LAN_BEACON_MS + 300u;
    u->view.state = DB_LOADING; u->view.error = 0; u->view.count = 0; u->view.protocol = DB_PROTOCOL_DCE; u->view.revision++;
    m->mp_lan_revision = u->view.revision;
}

static void menu_net_me(const menu_t *m, net_player_t *me) {
    dce_memset(me, 0, sizeof *me);
    me->colour = (uint8_t)((unsigned)menu_mp_armour(m) | (menu_mp_female(m) ? NET_COLOUR_FEMALE : 0u) | (mp_type_teams(m->mp_type) && m->mp_team ? NET_COLOUR_BLUE : 0u));   /* net_roster.h: the CUSTOMISE row and SEX, and the team asked for */
    /* UI-09 CUSTOMISE NAME first, then the OUTPOST tag, then the default. The wire's name field is unchanged (NET_NAME_LEN, no protocol step). */
    size_t custom = 0, tag = 0;
    while (custom < MENU_MP_NAME_LEN && m->mp_name[custom]) custom++;
    while (tag < OPS_TAG_LEN && m->op.tag[tag]) tag++;
    const char *const name = custom ? m->mp_name : tag ? m->op.tag : "SPARTAN";
    dce_memcpy(me->name, name, custom ? custom : tag ? tag : sizeof "SPARTAN" - 1);   /* no terminator copied: the memset keeps one */
}

/* a new HOST / JOIN: what the last link left on the page goes */
static void menu_net_fresh(menu_t *m) { m->mp_net.error = 0; m->mp_net.lost = 0; m->mp_net.reason = 0; }

/* Guest through the relay. Token first, then the lobby, so game HELLO's 10 s clock never waits on
 * HTTPS. Hello repeats each 2 s until WELCOME: a lost one costs a retry, and repeats hold the relay's
 * 20 s guest timer through the file check. No relay (404): direct, the same lobby. Any other refusal: the join failed. */
static struct { uint32_t ip,hello_due;uint16_t port;uint8_t pending,armed,hello[24];char name[MENU_ROOM_LEN+1u]; } relay_guest;   /* name: the entry's, the room once the lobby opens */
static void room_set(const char *name);   /* below, with the room */
static void relay_guest_stop(void) {
    if(relay_guest.pending)directory_relay_cancel();
    relay_guest.armed=0;
}
static void relay_guest_poll(menu_t *m) {
    if(relay_guest.pending) {
        directory_dce_join_t join;
        const int r=directory_relay_poll(&join);
        if(r) {
            const int cancelled=directory_relay_was_cancelled();
            relay_guest.pending=0;directory_relay_release();
            if(!cancelled&&r==-2)m->mp_net.lost=1;
            else if(!cancelled) {
                if(r>0) {
                    dce_memcpy(relay_guest.hello,"DCERLY2",8);
                    dce_memcpy(relay_guest.hello+8,join.token,16);
                    relay_guest.ip=join.ip;relay_guest.port=join.port;relay_guest.armed=1;relay_guest.hello_due=net_link_ms();
                }
                net_player_t me;menu_net_me(m,&me);
                if(mp_lobby_open(&lobby,NET_ROLE_GUEST,NULL,&me,relay_guest.ip,relay_guest.port,SERIAL_VERBOSE)<0){m->mp_net.lost=1;relay_guest.armed=0;}
                else room_set(relay_guest.name);
            }
        }
    }
    if(!relay_guest.armed)return;
    if((!lobby.preparing&&!np.opened)||net_play_joined(&np)){relay_guest.armed=0;return;}
    if(net_link_state()==NET_L_UP&&(int32_t)(net_link_ms()-relay_guest.hello_due)>=0) {
        (void)net_link_send(relay_guest.ip,relay_guest.port,relay_guest.hello,24);relay_guest.hello_due=net_link_ms()+2000;
    }
}

int mp_net_poll(mp_net_data_fn on_data, void *user) {
#if DCE_OPENCE
    if (native) { opence_lobby_poll(native); return NET_PLAY_OFF; }
#endif
#if SERIAL_VERBOSE
    /* Test images: a poll gap near the peer's 15 s drop timer (uninterruptible load step). */
    static uint32_t last_poll;
    const uint32_t poll_now=net_link_ms();
    if(np.opened&&last_poll&&poll_now-last_poll>=NET_POLL_GAP_ROW_MS)printf("NET %c poll gap %lu ms (peer drops at %u)\n",np.tag,(unsigned long)(poll_now-last_poll),NET_DROP_MS);
    last_poll=poll_now;
#endif
    const int status=mp_lobby_poll(&lobby, on_data, user);
    directory_host_poll();lan_host_poll();return status;
}

int mp_net_directory_drained(void) { return directory_publish_idle(); }
int mp_net_clock_offset(int32_t *offset) {
    if (!np.started || !np.s.srtt) return 0;
    *offset = np.s.peer_clock_offset; return 1;
}
int mp_net_can_start(void) {
#if DCE_OPENCE
    if (native) return 0;
#endif
    return mp_lobby_can_start(&lobby);
}
int mp_net_start(void) {
#if DCE_OPENCE
    if (native) return 0;
#endif
    return mp_lobby_start(&lobby);
}
int menu_net_start(void) { return mp_net_start(); }
int menu_net_load_ready(void) {
#if DCE_OPENCE
#if DCE_OPENCE_WORLD_PROBE
    if (native) return opence_lobby_probe_current(native) && !native->probe_taken && native->session.phase==OPENCE_LOADING;
#else
    if (native) return 0; /* real native loader/object integration still pending */
#endif
#endif
    return lobby.checked && !lobby.preparing && !lobby.data_error &&
        np.opened && np.link == NET_L_UP && net_link_state() == NET_L_UP && net_play_joined(&np) &&
        mp_lobby_phase(&lobby) >= NET_PRE_LOAD && !mp_lobby_load_taken(&lobby);
}
#if DCE_OPENCE_WORLD_PROBE
opence_lobby_t *mp_net_native_probe_take(void) {
    if (!native || !menu_net_load_ready()) return NULL;
    native->probe_taken=1; return native;
}
void mp_net_native_probe_finish(opence_lobby_t *l) {
    if (l && l==native) { opence_lobby_probe_detach(l); l->probe_taken=0; opence_lobby_end(l); }
}
#endif

/* Compare the whole agreed match, not just map/CRC or the current phase. The
 * nonce distinguishes a guest that rejoined while this loader was busy. */
static int mp_net_ticket_current(const mp_net_ticket_t *t) {
#if DCE_OPENCE
    if (native) return 0;
#endif
    if (!t || t->role != np.role || t->proto != np.s.proto || !np.started || !np.opened) return 0;
    const net_match_t *m = net_play_match(&np);
    if (np.role == NET_ROLE_GUEST && t->nonce[t->me] != np.s.nonce) return 0;
    return t->match.slot == m->slot && t->match.map == m->map &&
           t->match.gametype == m->gametype && t->match.score == m->score &&
           t->match.seed == m->seed && t->match.map_crc == m->map_crc;
}

int mp_net_take_load(mp_net_ticket_t *t) {
#if DCE_OPENCE
    if (native) return 0;
#endif
    if (!t || !lobby.checked || lobby.preparing || lobby.data_error ||
        !np.opened || np.link != NET_L_UP || net_link_state() != NET_L_UP || !net_play_joined(&np) ||
        !lobby.roster.valid || !mp_lobby_take_load(&lobby)) return 0;
    const net_roster_t *r = &lobby.roster;
    dce_memset(t, 0, sizeof *t);
    t->match = *net_play_match(&np); t->role = (uint8_t)np.role;
    t->local_link = np.s.link; t->peer_link = np.role == NET_ROLE_GUEST ? r->p[0].link : np.s.peer_link; t->proto = np.s.proto;
    t->me = np.role == NET_ROLE_HOST ? 0u : r->you; t->humans = r->humans; t->bots = r->bots; t->flags = r->flags; t->version = r->version;
    for (unsigned i = 0; i < r->humans; i++) {
        t->player[i].colour = r->p[i].colour; dce_memcpy(t->player[i].name, r->p[i].name, sizeof t->player[i].name);
        t->link[i] = r->p[i].link;
        if (np.role == NET_ROLE_HOST && i) {
            const unsigned peer = lobby.slot_peer[i];
            t->peer[i] = (uint8_t)peer; t->nonce[i] = np.peer[peer].peer_nonce;
        }
    }
    if (np.role == NET_ROLE_GUEST) { t->nonce[t->me] = np.s.nonce; lobby.last_nonce = np.s.nonce; }
    return 1;
}

int mp_net_roster_sync(mp_net_ticket_t *t, unsigned *seated, unsigned *fresh) {
    *seated = *fresh = 0;
    const net_roster_t *r = &lobby.roster;
    if (!mp_net_ticket_current(t) || !r->valid || r->version == t->version) return 0;
    const uint32_t own = t->nonce[t->me];
    for (unsigned i = 0; i < r->humans; i++) {
        t->player[i].colour = r->p[i].colour; dce_memcpy(t->player[i].name, r->p[i].name, sizeof t->player[i].name);
        t->link[i] = r->p[i].link;
        if (np.role != NET_ROLE_HOST || !i) continue;
        net_slot_t *q = &np.slot[i - 1u];
        if (q->state != NET_SLOT_LIVE || (t->nonce[i] == q->nonce && i < t->humans)) continue;
        *seated |= 1u << i;
        if (q->fresh) *fresh |= 1u << i;
        q->fresh = 0; t->peer[i] = q->peer; t->nonce[i] = q->nonce;
    }
    t->humans = r->humans; t->bots = r->bots; t->flags = r->flags; t->version = r->version;
    if (np.role == NET_ROLE_GUEST) { t->me = r->you; t->nonce[t->me] = own; }
    return 1;
}
void mp_net_close_joins(const mp_net_ticket_t *t) {
    if (mp_net_ticket_current(t) && np.role == NET_ROLE_HOST) np.running = np.late = 0;
}

int mp_net_match_state(const mp_net_ticket_t *t) {
    if (!mp_net_ticket_current(t) || !lobby.checked || lobby.preparing || lobby.data_error ||
        np.link != NET_L_UP || net_link_state() != NET_L_UP || !mp_lobby_load_taken(&lobby) || mp_lobby_phase(&lobby) < NET_PRE_LOAD) return -1;
    if (!net_play_joined(&np) && (np.role != NET_ROLE_HOST || (!t->bots && !net_play_held(&np)))) return -1;   /* a host with bots, or with a slot held, plays on alone */
    if (np.role == NET_ROLE_GUEST && !net_pregame_bind(&lobby.game[0], &np.s)) return -1;
    return mp_lobby_phase(&lobby) == NET_PRE_RUN;
}

int mp_net_loaded(const mp_net_ticket_t *t) {
    if (mp_net_match_state(t) < 0) return 0;
    if (mp_lobby_phase(&lobby) >= NET_PRE_LOADED) return 1;
    return mp_lobby_loaded(&lobby);
}

int mp_net_slot_live(const mp_net_ticket_t *t, unsigned slot) {
    if (!mp_net_ticket_current(t) || slot >= t->humans) return 0;
    if (np.role != NET_ROLE_HOST || !slot) return 1;
    const net_session_t *o = &np.peer[t->peer[slot]];
    return o->state == NET_S_JOINED && o->peer_nonce == t->nonce[slot];
}

#if defined(NET_CEILING_TEST) && NET_CEILING_TEST
/* Test image: a guest's session, or a host's sum over its guests (worst ping). age: ms since a packet came in. */
void mp_net_ceiling_stats(uint32_t *srtt, uint32_t *rx, uint32_t *lost, uint32_t *age) {
    const net_session_t *s = &np.s;
    *srtt = s->srtt; *rx = s->rx_pkts; *lost = s->lost;
    *age = s->state == NET_S_JOINED || np.role == NET_ROLE_HOST ? net_link_ms() - s->t_rx : 0;
}
#endif

int mp_net_from(const mp_net_ticket_t *t) {
    if (np.role != NET_ROLE_HOST) return 0;
    for (unsigned s = 1; s < t->humans; s++) if (t->peer[s] == np.rx_from && mp_net_slot_live(t, s)) return (int)s;
    return -1;
}

unsigned mp_net_send(const mp_net_ticket_t *t, unsigned slot, int kind, const void *data, unsigned len) {
    if (!data || !len || len > NET_MAX_PAYLOAD || mp_net_match_state(t) != 1) return 0;
    const int host = t->role == NET_ROLE_HOST;
    const int state_kind = host ? NET_K_SNAP : NET_K_INPUT;
    const int damage_kind = host ? NET_K_DAMAGE : NET_K_DAMAGE_ACK;
    if (kind != state_kind && (t->proto != NET_PROTO || (kind != damage_kind && !(host && (kind == NET_K_ITEMS || kind == NET_K_RULES || kind == NET_K_BLAST))))) return 0;
    if (!host) return net_play_send(&np, kind, data, len);
    return mp_net_slot_live(t, slot) && slot ? net_play_send_to(&np, t->peer[slot], kind, data, len) : 0;
}

int mp_net_playing(const mp_net_ticket_t *t, unsigned slot) {
    if (mp_net_match_state(t) != 1) return 0;
    if (t->role == NET_ROLE_HOST && (!slot || !mp_net_slot_live(t, slot))) return 0;
    net_pregame_playing(&lobby.game[t->role == NET_ROLE_HOST ? t->peer[slot] : 0u]);
    return 1;
}

void mp_net_finish(const mp_net_ticket_t *t, int reason) {
    if (mp_net_ticket_current(t)) mp_lobby_end(&lobby, reason, 0);
}

int mp_net_next_round(const mp_net_ticket_t *t) {
    if (!mp_net_ticket_current(t) || !lobby.checked || lobby.preparing || lobby.data_error || np.link != NET_L_UP || net_link_state() != NET_L_UP) return 0;
    if (np.role == NET_ROLE_GUEST && !net_play_joined(&np)) return 0;
    mp_lobby_round_end(&lobby);
    return 1;
}
int mp_net_round_heard(void) { return lobby.round_next != 0; }
/* F-MP-ROOM-RULES: SET UP MATCH's DONE, in a room back from a match. */
static int menu_net_match_vehicles(const menu_t *m);
int menu_net_round_rules(menu_t *m) {
    const int score = mp_type_score_value(m->mp_type, m->mp_score);
    const int r = mp_lobby_round_rules(&lobby, (unsigned)m->mp_map, (unsigned)m->mp_type, (unsigned)(score > 255 ? 255 : score), (unsigned)menu_net_match_vehicles(m));
    if (r < 0) return r;   /* the old rules stay, all of them */
    lobby.bots_wanted = (uint8_t)menu_mp_net_bots(m);
    lobby.late_wanted = (uint8_t)menu_mp_late(m);
    return 0;
}
int menu_net_room(void) {
    if (!np.started || !np.opened || np.link != NET_L_UP || net_link_state() != NET_L_UP) return 0;
    return np.role == NET_ROLE_HOST ? 1 : net_play_joined(&np) ? 2 : 0;
}

/* #484: a join's state for the menu. A pick made while the list's worker drains waits for it (NET_CLOSE_WAIT_MS at most), then starts; the JOIN page counts the seconds a join
 * has waited (mp_join_wait_s); a list request made while a join is under way or closing runs once it has closed. */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
static uint8_t xp_join_pending;
static uint32_t xp_join_pending_ms;
static char xp_pending_invite[CROSSPLAY_INVITE_LEN + 1];
#endif
static uint8_t refresh_after_join;
static uint32_t join_seen_ms;   /* when menu_net_joining last went true */
int menu_net_joining(void) {
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    if (xp_join_pending) return 1;
#endif
#if DCE_OPENCE
    if (native) return native->phase < OPENCE_LOBBY_SESSION || (native->phase == OPENCE_LOBBY_SESSION && !native->session.settings_valid);
#endif
    return relay_guest.pending || (np.opened && np.role == NET_ROLE_GUEST && !net_play_joined(&np));
}
int menu_net_join_busy(void) {
#if DCE_OPENCE
    if (native) return 1;   /* joining, in the lobby, or still closing */
#endif
    return menu_net_joining();
}
static void join_wait_tick(menu_t *m) {
    const int joining = menu_net_joining();
    if (!joining) join_seen_ms = 0;
    else if (!join_seen_ms) join_seen_ms = net_wait_start(net_link_ms());
    const uint32_t s = join_seen_ms ? (net_link_ms() - join_seen_ms) / 1000u : 0u;
    m->mp_join_wait_s = (uint8_t)(s > 255u ? 255u : s);
    if (refresh_after_join && !menu_net_join_busy()) { refresh_after_join = 0; if (m->page == PAGE_MP_BROWSER) menu_directory_refresh(m); }
}

static menu_room_t room;   /* 12-03: the joined room's name for the lobby page (src/net/menu_room.h); 66 B BSS */
static void room_set(const char *name) {   /* the join really started: named, one row */
    menu_room_started(&room, name);
    printf("XPLOBBY room=\"%s\"\n", room.name);   /* once a lobby entry */
}
const char *menu_net_room_name(void) {   /* contract: a room only while its lobby is live; closed, failed (even before the close) or left: none */
#if DCE_OPENCE
    if (native) {
        const int live = native->failure == OPENCE_LOBBY_OK && native->phase < OPENCE_LOBBY_CLOSING;
        if (live && native->phase == OPENCE_LOBBY_SESSION && native->session.settings_valid && native->session.settings.name[0]) return native->session.settings.name;   /* C4: the host's own game name once its settings came */
        return menu_room_shown(&room, live);
    }
#endif
    return menu_room_shown(&room, np.opened || lobby.preparing);
}
#if DCE_OPENCE
int menu_net_crossplay(menu_t *m, int enabled) {
    if (!m || native || lobby.preparing || np.opened || (net_link_state() != NET_L_DOWN && !(connect_on && net_link_state() == NET_L_UP))) {
#if SERIAL_VERBOSE
        if (m) printf("XPGATE crossplay toggle refused: lobby=%d preparing=%d opened=%d link=%d\n", native != NULL, (int)lobby.preparing, (int)np.opened, net_link_state());   /* a press, not a frame */
#endif
        return -1;
    }
    m->mp_native = enabled != 0;
    dce_memset(&m->mp_net, 0, sizeof m->mp_net);
    return 0;
}
/* F-NET-STARTING-REFUSAL (connect-first): the link is still dialling. menu.c says "Still connecting" for a CROSSPLAY toggle or a JOIN refused now; the closing words stay for a link really closing. */
int menu_net_connecting(void) { return net_link_state() == NET_L_STARTING; }
/* F-MP-CONSOLE-LIST: the hub's CONSOLE LIST row is gated (faint, "Console matches are unavailable.") on a console setup disc that carries no DIRDCE.CFG: there is no DCE directory
 * to list on and no ONLINE SETUP to pass (#423 / #425: a match then opens as HEAD-TO-HEAD (IP)). The disc does not change: the file is looked for once (one fopen, the hub asks every frame it draws).
 * A directory server that does not answer is not a gate: JOIN's own list page says it. */
int menu_console_list_gated(void) {
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    static int8_t gated = -1;
    if (gated < 0) gated = (int8_t)!directory_console_disc_configured();
    return gated;
#else
    return 0;
#endif
}

#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
static menu_xp_roster_t xp_roster;
/* The slots of the game being joined, as the list gave them: picked on the list (menu_directory_join), taken by the join that follows (menu_net_join_invite); a join that
 * did not come from the list (a game link) leaves 0. Past OPENCE_XP_TESTED_PLAYERS the JOIN page says the match is experimental. */
static uint8_t xp_pick_capacity, xp_join_capacity, xp_pick_hosting, xp_join_hosting;   /* hosting: CP_HOST_* of the picked row, the lobby's tag */
/* opence_session.c's diagnostic; this weak copy lets harnesses that leave the session module out link (the real one wins). */
__attribute__((weak)) uint16_t opence_session_failed_kind;
const menu_xp_roster_t *menu_xp_roster(void) { return &xp_roster; }
int menu_xp_host_tag(void) { return native ? menu_native_host_tag(xp_join_hosting) : MENU_HOST_TAG_NONE; }
int menu_xp_row_host_tag(unsigned row) { return lan_ui ? MENU_HOST_TAG_NONE : menu_native_host_tag(crossplay_provider_hosting(row)); }   /* #493: LOCAL (LAN) rows carry no hosting */
_Static_assert(MENU_XP_ROSTER_MAX == OPENCE_XP_PLAYERS, "the lobby lists the whole native roster");
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
static void xp_join_pending_tick(menu_t *m) {
    if (!xp_join_pending) return;
    if (crossplay_provider_drained()) {
        crossplay_row_t row; dce_memset(&row, 0, sizeof row);
        dce_memcpy(row.invite, xp_pending_invite, sizeof row.invite);
        xp_join_pending = 0;
        if (!crossplay_route_join(m, &row)) return;
        printf("XPJOIN refused: the route did not start\n");
    } else if (net_wait_expired(xp_join_pending_ms, net_link_ms(), NET_CLOSE_WAIT_MS)) {
        xp_join_pending = 0;
        printf("XPJOIN refused: the list worker did not drain in %u ms\n", (unsigned)NET_CLOSE_WAIT_MS);
    } else return;
    xp_pick_hosting = CP_HOST_NONE; xp_pick_capacity = 0; room.pick[0] = 0;   /* #493: a join that never started hands the next one no old tag or slots */
    crossplay_provider_fail(DB_ERR_JOIN);   /* the list page says the join failed (Try REFRESH), as a pick that failed at once */
    if (m->page == PAGE_MP_JOIN) m->page = PAGE_MP_BROWSER;
}
#endif
/* #489: who ended the native lobby (0 nobody the menu knows of, 1 a LEAVE / B on the join page, 2 menu_net_leave) and its last logged state: one XPLOBBY row a change, one at the close (no per frame print) */
static uint8_t native_close_by;
static uint32_t native_row_sig = 0xFFFFFFFFu;
static uint8_t native_details;   /* #489: the host's game on screen, last logged */
static uint8_t native_starts;    /* C7: a countdown on screen, last logged (start / stop rows, never a row a second) */
static void native_tick(menu_t *m) {
    menu_net_view_t *v = &m->mp_net;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    if (!native && xp_join_pending) {   /* #484: picked, the list's worker still draining: a join under way already */
        v->status = NET_PLAY_JOINING; v->ind.state = NET_IND_CONNECTING; v->busy = 1; return;
    }
#endif
    if (!native) { v->busy = 0; return; } /* keep the last refusal on screen */
    opence_lobby_poll(native);
    {   /* #489: phase / settings / players / failure changes, so a join that ends by itself says where and when (b26: 5 s of silence, then the list) */
        const uint32_t sig = (uint32_t)native->phase | (uint32_t)(native->session.settings_valid != 0) << 4 | (uint32_t)(native->session.player_count & 0x3Fu) << 5 | (uint32_t)native->failure << 11 | (uint32_t)native->verified << 19;
        if (sig != native_row_sig) {
            native_row_sig = sig;
            printf("XPLOBBY phase=%u settings=%u players=%u verified=%u failure=%u transport=%u session=%u ms=%lu\n", (unsigned)native->phase, (unsigned)(native->session.settings_valid != 0),
                   (unsigned)native->session.player_count, (unsigned)native->verified, (unsigned)native->failure, (unsigned)native->transport_error, (unsigned)native->session.phase, (unsigned long)net_link_ms());
        }
    }
    dce_memset(v, 0, sizeof *v);
    v->ind.ping_ms = NET_PING_NONE;
    v->busy = native->phase != OPENCE_LOBBY_CLOSED;
    v->checking = native->data_pending ? (native->phase == OPENCE_LOBBY_CLOSING ? 3 : 1) : 0;
    v->verified = native->verified;
    v->data_error = native->failure == OPENCE_LOBBY_DATA ? NET_R_MAP : 0;
    v->error = native->link_error;
    v->trying = (uint8_t)net_link_trying();
    const int up = net_link_state() == NET_L_UP;
    v->link = up ? (uint8_t)net_link_type() : 0;
    v->ether = up ? (uint8_t)net_link_ether() : 0u;
    v->w5500 = up && net_link_w5500() ? 1u : 0u;
    /* Listed host: the relay is the address. Only a host the directory cannot list shows one. */
    v->ip = up && (directory_setup_view()->state!=DSET_READY || directory_publish_failed()) ? net_link_ip() : 0; v->port = up ? net_link_port() : 0;
    if (native->phase == OPENCE_LOBBY_CLOSING) {
        v->status = NET_PLAY_CLOSING; v->ind.state = NET_IND_LEAVING;
    } else if (native->phase == OPENCE_LOBBY_LINK) {
        v->status = NET_PLAY_CONNECTING; v->ind.state = NET_IND_CONNECTING;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    } else if (native->phase == OPENCE_LOBBY_ROUTE) {   /* #484: the invite tunnel reaching the host is a join under way (its note and its seconds) */
        v->status = NET_PLAY_JOINING; v->ind.state = NET_IND_CONNECTING;
#endif
    } else if (native->phase == OPENCE_LOBBY_SESSION) {
        opence_session_t *s = &native->session;
        v->status = s->settings_valid ? NET_PLAY_JOINED : NET_PLAY_JOINING;
        v->ind.state = s->settings_valid ? NET_IND_ONLINE : NET_IND_JOINING;
        v->starts_in = menu_native_starts_in(s->phase == OPENCE_LOBBY ? s->countdown : -1, native->countdown_ms, net_link_ms());   /* C7 */
        v->can_start = (uint8_t)((opence_session_dedicated(s) ? 0u : 1u) | (opence_lobby_start_sooner_offered(native) ? 2u : 0u));   /* C10/L7: bit 0 START SOONER shown, bit 1 pressable */
        /* No native latency/quality estimate is measured by admission. */
        if (s->settings_valid) v->ind.quality = 255;
        if (s->settings_valid) {
            const int profile = -(int)native->profile_result;
            v->reason = menu_native_waits_player((int)native->profile_result) ? MENU_NATIVE_WAIT_PLAYER : profile == OPENCE_CONTENT_BAD_STATE ? 0 :   /* #489: a bad state no reason, no host game drawn (menu_draw.c lobby_info gate) */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
                profile == OPENCE_CONTENT_MISSING_CAPABILITY || profile == OPENCE_CONTENT_OK ? MENU_NATIVE_GAME_PENDING :
                profile == OPENCE_CONTENT_BAD_RULES ? (!OPENCE_ENGINE_NATIVE(opence_settings_engine(&s->settings)) || opence_content_variant_refused(&s->settings) ? MENU_NATIVE_MODE : MENU_NATIVE_RULES) :   /* #538: a game type not played; a refused variant reads as one */
                profile == OPENCE_CONTENT_BAD_MAP ? MENU_NATIVE_MAP : MENU_NATIVE_UNSUPPORTED;   /* #501 */
#else /* POC-ONLY BASELINE */
                profile == OPENCE_CONTENT_MISSING_CAPABILITY ? MENU_NATIVE_GAME_PENDING : MENU_NATIVE_UNSUPPORTED;
#endif /* POC-ONLY END */
            v->players = s->settings.player_count > NET_MAX_HUMANS ? NET_MAX_HUMANS : s->settings.player_count;
            v->capacity = s->settings.map_rules[238];   /* C6: PLAYERS n / m on the plates too (h[238]) */
            {   static char said[16];   /* C4: the host's game name, one row a change */
                if (memcmp(said, s->settings.name, sizeof said)) { dce_memcpy(said, s->settings.name, sizeof said); printf("XPLOBBY server=\"%s\" max=%u time=%u\n", said, (unsigned)s->settings.map_rules[238], (unsigned)(s->settings.ending[8] | s->settings.ending[9] << 8)); }
            }
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
            /* The whole roster for the compact list past two players (menu_xp_lobby.h): names, Team Slayer teams, yours. */
            {
                /* opence_content_teams' rule, read here: Team Slayer (universal_variant teams, map_rules[156 + 4]) each player's team_index */
                menu_xp_roster_t next; dce_memset(&next, 0, sizeof next);
                next.teams = s->settings.map_rules[156 + 4] ? 1u : 0u;
                next.players = s->settings.player_count > 2u ? (uint8_t)(s->settings.player_count > MENU_XP_ROSTER_MAX ? MENU_XP_ROSTER_MAX : s->settings.player_count) : 0u;
                next.time_limit = (uint8_t)(s->settings.ending[8] | s->settings.ending[9] << 8);   /* C5: variant_options.time_limit, a little endian short at ending[8] (Chupathingy network_game_manager.h struct network_game: random_seed, number_of_games_played, variant_options), 0..120 checked by opence_content */
                next.capacity = s->settings.map_rules[238];   /* C6: the host's maximum players (settings h[238], 1..128 checked by settings_fragment): every route, not only a list pick */
                /* which roster players are Dreamcast consoles (their name's ending, src/xp_name.h): every row, the two plates' too */
                for (unsigned i = 0; i < s->settings.player_count && i < MENU_XP_ROSTER_MAX; i++) {
                    char whole[13] = { 0 };   /* the host's 12 wide characters, as the plates read them below */
                    for (unsigned c = 0; c < 12; c++) {
                        const unsigned cp = s->settings.players[i][c * 2] | (unsigned)s->settings.players[i][c * 2 + 1] << 8;
                        if (!cp) break;
                        whole[c] = cp >= 32 && cp < 127 ? (char)cp : '?';
                    }
                    if (xp_name_tag(whole) != XP_NAME_NONE)
                        next.dreamcast |= (menu_xp_mask_t)(1u << i);
                }
                next.you = 255;
                for (unsigned i = 0; i < next.players; i++) {
                    const uint8_t *p = s->settings.players[i];
                    next.team[i] = (uint8_t)(p[30] & 1u); if (p[28] == s->machine) next.you = (uint8_t)i;
                    next.colour[i] = p[25] == 0 && p[24] < 18u ? p[24] : (uint8_t)XP_COLOUR_NONE;   /* primary_color_index, a little endian int16 at record byte 24 (players.h:71-80); -1 (no colour) or past the 18 rows: the card edge stays neutral */
                    for (unsigned c = 0; c < 12 && c < NET_NAME_LEN; c++) {
                        const unsigned cp = p[c * 2] | (unsigned)p[c * 2 + 1] << 8;
                        if (!cp) break;
                        next.name[i][c] = cp >= 32 && cp < 127 ? (char)cp : '?';
                    }
                    (void)xp_name_strip(next.name[i]);   /* the ending is not shown on a Dreamcast */
                }
                next.revision = xp_roster.revision;
                if (memcmp(&next, &xp_roster, sizeof next)) { next.revision++; xp_roster = next; }
                /* the page cache compares menu_t: a roster change past the plates bumps a plate byte nothing draws natively: v->slots[0].quality is the roster's revision byte for the page cache here, not a link quality */
                if (xp_roster.players > 2u || xp_roster.capacity > OPENCE_XP_TESTED_PLAYERS) v->slots[0].quality = xp_roster.revision;   /* two players: the plates as ever (a redraw for the experimental line) */
            }
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
            for (unsigned i = 0; i < v->players; i++) {
                net_play_slot_t *sl = &v->slots[i];
                const uint8_t *p = s->settings.players[i];
                sl->present = 1; sl->is_you = p[28] == s->machine; sl->ping_ms = NET_PING_NONE;
                for (unsigned c = 0; c < 12 && c < NET_NAME_LEN; c++) {
                    const unsigned cp = p[c * 2] | (unsigned)p[c * 2 + 1] << 8;
                    if (!cp) break;
                    sl->name[c] = cp >= 32 && cp < 127 ? (char)cp : '?';
                }
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
                (void)xp_name_strip(sl->name);   /* as the roster list */
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
            }
            /* Show setup only after the exact native profile was recognized. */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
            /* #489: a roster still settling keeps the host's game on screen (was: gone once the probe's profile said BAD_ROSTER) */
            const int details = menu_native_details_shown(native->map, (int)native->profile_result);
            const uint32_t engine = opence_settings_engine(&s->settings);   /* OpenCE game_engine.h: 1 CTF, 2 Slayer, 3 Oddball, 4 King, 5 Race (Chupathingy adds 6 Bomb) */
            const int refused_info = native->map >= 0 && profile == OPENCE_CONTENT_BAD_RULES && (engine == 1u || engine == 2u || engine == 5u);   /* #501: a refused game's setup still shown, true to its engine (CTF caps, kills, laps: plain counts; Oddball/King time scores unverified, not shown) */
            if (details != native_details) {   /* once a change, no per frame print */
                native_details = (uint8_t)details;
                printf("XPLOBBY details=%u profile=%u map=%d engine=%lu players=%u min=%u ded=%u ms=%lu\n", (unsigned)details, (unsigned)native->profile_result, (int)native->map,
                       (unsigned long)engine, (unsigned)s->player_count, opence_content_min_players(s), (unsigned)s->host_dedicated, (unsigned long)net_link_ms());
            }
            if (details || refused_info) {
#else /* POC-ONLY BASELINE */
            if (profile == OPENCE_CONTENT_MISSING_CAPABILITY) {
#endif /* POC-ONLY END */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
                /* the host's game: Team Slayer or Slayer, its score to win (universal_variant +4 teams, +40 score_to_win) */
                {   const uint8_t *u = s->settings.map_rules + 156;
                    const uint32_t win = (uint32_t)u[40] | (uint32_t)u[41] << 8 | (uint32_t)u[42] << 16 | (uint32_t)u[43] << 24;
                    v->match.map = native->map; v->match.gametype = u[4] ? NET_GAME_TEAM_SLAYER : NET_GAME_SLAYER;
                    if ((refused_info || engine == 1u) && engine != 2u) v->match.gametype = engine == 1u ? NET_GAME_CTF : NET_GAME_RACE;   /* #501: the refused game's own type; #542: an admitted CTF game */
                    if (engine == 4u) v->match.gametype = u[52] ? NET_GAME_CRAZY_KING : NET_GAME_KING;   /* #544: an admitted King game (variant +52 moving_hill) */
                    if (engine == 3u) v->match.gametype = NET_GAME_ODDBALL;   /* #543: an admitted Oddball game (Team Oddball: the host's teams) */
                    if (engine == 5u) v->match.gametype = NET_GAME_RACE;   /* #545: an admitted Race game (Rally, Team Race, Team Rally: the host's type and teams) */
                    v->match.score = (uint8_t)(win > 255u ? 255u : win); }
#else /* POC-ONLY BASELINE */
                v->match.map = MAP_MP_DEFAULT; v->match.gametype = 0; v->match.score = 15;
#endif /* POC-ONLY END */
            }
        }
    }
    if ((v->starts_in != 0) != native_starts) {   /* C7: once a start, once a stop */
        native_starts = v->starts_in != 0;
        const opence_session_t *s = &native->session;
        if (native_starts)
            printf("XPLOBBY countdown start s=%u players=%u ded=%u ms=%lu\n", (unsigned)v->starts_in, (unsigned)s->player_count, (unsigned)opence_session_dedicated(s), (unsigned long)net_link_ms());
        else
            printf("XPLOBBY countdown stop by=%s ms=%lu\n", s->phase == OPENCE_LOADING || s->phase == OPENCE_LOADED ? "begin" : native->phase != OPENCE_LOBBY_SESSION || s->phase != OPENCE_LOBBY ? "close" : s->countdown <= 0 ? "host" : "stale", (unsigned long)net_link_ms());
    }
    if (native->phase == OPENCE_LOBBY_CLOSED) {
#if DCE_OPENCE_WORLD_PROBE
        if (native->probe_taken) return; /* loader/world borrower still owns this loan */
#endif
        if (native->failure) {
            {   static uint16_t told; const uint16_t key = (uint16_t)(native->failure << 8 | native->rejection); if (told!=key) { told=key;   /* L8: a new refusal code (another host) prints again */
                printf("XPFAIL lobby=%u phase=%u transport=%u session=%u/%u rejection=%d profile=%u failed=%04x late=%u ver=%u tag=%u delta=%u epoch=%lu msg=%u\n",(unsigned)native->failure,
                    (unsigned)native->phase,(unsigned)native->transport_error,(unsigned)native->session.phase,(unsigned)native->session.error,
                    (int)native->rejection,(unsigned)native->profile_result,(unsigned)opence_session_failed_kind,(unsigned)native->session.late_join_tick,
                    (unsigned)native->session.host_version,(unsigned)native->session.host_tagged,(unsigned)native->session.delta_version,(unsigned long)native->session.epoch,(unsigned)native->session.last_kind); } }
            /* (rejection codes 0 and 1 of network_game_protocol.h: the host says our version is too old or too new; 8 and 9, an OpenCE dedicated server of network version 40 / 41:
             * our address is a VPN, Tor or data centre one: Chupathingy port/linux/include/halo_join_reasons.h JOIN_REASON_NO_VPN, returned for both codes by network_client_manager.c:2680 network_game_client_opence_refusal (pin 93e5a61c). Her hotspot's carrier address read as one, 2026-11-22.) */
            v->reason = native->failure == OPENCE_LOBBY_REFUSED ? join_reason_native(native->rejection) :   /* Junior, F-MP-JOIN-REASONS-L8: src/net/join_reasons.h */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
                native->route_invite && native->transport_error == OPENCE_LOBBY_ROUTE_ERROR(XP_FAIL_ENTROPY) ? MENU_NATIVE_SETUP :
#endif
                native->transport_error == OPENCE_TRANSPORT_IN_GAME ? MENU_NATIVE_GAME_RUNNING :
                native->transport_error == OPENCE_TRANSPORT_VERSION ? MENU_NATIVE_VERSION : MENU_NATIVE_CONNECTION;
            v->status = native->failure == OPENCE_LOBBY_REFUSED ? NET_PLAY_REFUSED : NET_PLAY_LOST;
            v->lost = native->failure != OPENCE_LOBBY_DATA && v->reason != MENU_NATIVE_SETUP; v->ind.state = v->lost ? NET_IND_LOST : NET_IND_NONE;
        }
        else if (!native_close_by) {   /* #489: the room closed and nobody (no LEAVE, no failure) asked for it: say so on screen, plainly (THE HOST LEFT) */
            v->status = NET_PLAY_ENDED; v->ind.state = NET_IND_NONE;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
            if (native->finished) v->reason = MENU_NATIVE_GAME_OVER;   /* C13 interim: the game's own end (packet 23 / 30 seen), not the host leaving; the next round is not joined yet (`finished` exists in the POC lobby only) */
#endif
        }
        printf("XPLOBBY close by=%s failure=%u phase=%u settings=%u players=%u ms=%lu\n", native->failure ? "failure" : native_close_by == 1 ? "leave" : native_close_by == 2 ? "link-close" : "none",
               (unsigned)native->failure, (unsigned)native->phase, (unsigned)(native->session.settings_valid != 0), (unsigned)native->session.player_count, (unsigned long)net_link_ms());
        native_close_by = 0; native_row_sig = 0xFFFFFFFFu; native_details = 0; native_starts = 0;
        menu_native_arena_release(native); native = NULL;
    }
}
#endif

/* 11-05: the failure the session status just turned into, as a pop-up (menu_mp_fail); once, on the change (the link / session serial row prints too) */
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
    case NET_PLAY_REFUSED: { const int r = net_play_reason(&np); return r == NET_R_OLD || r == NET_R_NEW || r == NET_R_BUILD ? MP_FAIL_VERSION : r == NET_R_MAP ? MP_FAIL_DATA : MP_FAIL_REFUSED; }
    case NET_PLAY_LOST: return MP_FAIL_HOST_LOST;
    default: return -1;
    }
}

#if defined(DCE_XP_AUTOJOIN) && DCE_XP_AUTOJOIN
#include <arch/timer.h>
/* XP_AUTOJOIN (test images only, mk/mp.mk): the player's own path without the pad, as menu.c's accept on PAGE_MP_BROWSER: CROSSPLAY on, FIND MATCH's
 * list, the official row (XPPINS.CFG line 1). Again when the list fails, the row is not joinable, or the lobby ends without a match (or after one). */
static void xp_autojoin_tick(menu_t *m) {
    static uint8_t stage;
    static uint32_t at, tries;
    const uint32_t now = (uint32_t)timer_ms_gettime64();
    if (!at) { at = now + 6000u; printf("XPQA autojoin: armed, first try in 6 s\n"); return; }
    if (stage == 2) {
        if (native) { at = now + 8000u; return; }
        if ((int32_t)(now - at) < 0) return;
        printf("XPQA autojoin: no lobby (page %d, error %u): again\n", (int)m->page, (unsigned)m->mp_net.error);
        stage = 0; at = now + 2000u; return;
    }
    if ((int32_t)(now - at) < 0) return;
    if (stage == 0) {
        m->mp_native = 1; m->mp_kind = MP_KIND_FIND; m->mp_kind_row = MP_KIND_JOIN;
        m->page = PAGE_MP_BROWSER; m->mp_row = 0; m->mp_start_wait = 0;
        menu_directory_refresh(m);
        printf("XPQA autojoin: try %lu: crossplay on, list requested\n", (unsigned long)++tries);
        stage = 1; at = now + 45000u; return;
    }
    const directory_browser_view_t *v = crossplay_provider_view();
    if (v->state == DB_READY && v->count) {
        int row = -1;
        for (unsigned i = 0; i < v->count && row < 0; i++) if (v->rows[i].official) row = (int)i;
        if (row >= 0 && v->rows[row].joinable && !menu_directory_join(m, (unsigned)row)) {
            m->page = PAGE_MP_JOIN; m->mp_join_row = MP_JOIN_GO; m->mp_join_edit = 0; m->mp_join_listed = 1;
            printf("XPQA autojoin: joining row %d \"%s\" %s\n", row, v->rows[row].name, v->rows[row].map);
            stage = 2; at = now + 20000u; return;
        }
        printf("XPQA autojoin: official row %d not joinable (reason %u): again in 5 s\n", row, row >= 0 ? (unsigned)v->rows[row].reason : 0u);
        stage = 0; at = now + 5000u; return;
    }
    if (v->state == DB_ERROR || v->state == DB_EMPTY || v->state == DB_CANCELLED || (v->state == DB_READY && !v->count) || (int32_t)(now - at) >= 0) {
        printf("XPQA autojoin: list state %u error %u: again in 5 s\n", (unsigned)v->state, (unsigned)v->error);
        stage = 0; at = now + 5000u;
    }
}
#endif
/* The held link with nothing on it: the view says so (menu.c: B on the hub disconnects at once, no STAY CONNECTED question; the CROSSPLAY row stays free), and the dot reads it. */
static int held_idle(void) {
    const int link = net_link_state();
    return connect_on && (link == NET_L_UP || link == NET_L_STARTING) && !np.opened && !lobby.preparing
#if DCE_OPENCE
        && !native
#endif
        ;
}
static int held_idle_failed(void) {   /* a failed link with no session on it: the session paths report their own */
    return !np.opened && !lobby.preparing
#if DCE_OPENCE
        && !native
#endif
        ;
}
static void held_view(menu_net_view_t *v) {
    static uint8_t was_held;
    v->held = (uint8_t)held_idle();
    if (v->held && v->lost) { v->ind.state = NET_IND_LOST; v->ind.ping_ms = NET_PING_NONE; was_held = 0; return; }   /* a lost session on a link that stays up: the dot stays CONNECTION LOST until the next connect (F-XP-POSTGAME-EXIT), in the native view and the plain one (its indicator is net_play's, NONE here) */
    if (!v->held) { if (was_held && v->ind.state == NET_IND_ONLINE) v->ind.state = NET_IND_NONE; was_held = 0; return; }   /* the native page keeps its view between frames: no stale dot */
    was_held = 1;
    v->ind.state = net_link_state() == NET_L_UP ? NET_IND_ONLINE : NET_IND_CONNECTING;
#if DCE_OPENCE
    v->ind.quality = 255;   /* no round trip to a list: no bars, as a native admission */
#else
    v->ind.quality = NET_Q_OKAY;
#endif
    v->ind.ping_ms = NET_PING_NONE;
}
void menu_net_tick(menu_t *m) {
    static uint8_t last;   /* the status last frame: a new failure is one pop-up */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    xplist_menu = m;
    crossplay_provider_poll();
    xp_join_pending_tick(m);
#if defined(DCE_XP_AUTOJOIN) && DCE_XP_AUTOJOIN
    xp_autojoin_tick(m);
#endif
    if (m->page == PAGE_MP_BROWSER && menu_mp_crossplay_on(m)) m->mp_row = crossplay_provider_track(m->mp_row);
    /* The title menu redraws only when menu_t changes: a new list has to show there. */
    { static uint32_t xplist_revision; const uint32_t r = crossplay_provider_view()->revision; if (r != xplist_revision) { xplist_revision = r; m->mp_crossplay_revision = r; } }
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
    directory_runtime_poll();
    lan_list_tick(m);
    online_poll(m);
    relay_guest_poll(m);
    join_wait_tick(m);   /* #484 */
    if(directory_leave_pending&&(online_workers_drained()||leave_forced())) {
        directory_leave_pending=0;menu_net_leave();
    }
    if(leave_ms&&!directory_leave_pending&&net_link_state()==NET_L_DOWN
#if DCE_OPENCE
       &&!native
#endif
      )leave_ms=0;   /* the close is done: the next DISCONNECT starts its own clock */
    {   /* F-XP-POSTGAME-EXIT (hardware 11-09): CONNECTION LOST stays until the next successful connect. A link that comes up (a list's dial, a
         * HOST / JOIN) is that connect: the old loss, its link error and its reason go, so the header is back to normal. A dial that fails never
         * reaches UP and keeps them; a session lost on a link that stays up is set again by its own path. */
        static int8_t seen_link = NET_L_DOWN;
        const int link_now = net_link_state();
        if (link_now == NET_L_UP && seen_link != NET_L_UP) {
            menu_net_view_t *v = &m->mp_net;
            menu_net_fresh(m);
            if (v->ind.state == NET_IND_LOST) v->ind.state = NET_IND_NONE;
            if (v->status == NET_PLAY_LOST) v->status = NET_PLAY_OFF;
        }
        seen_link = (int8_t)link_now;
    }
    {   /* F-NET-CONNECT-FIRST: the first networking page of a visit opens the one link and holds it; a close in progress is waited out */
        const int now_net = net_page(m);
        if (now_net && !was_net_page) enter_pending = 1;
        if (!now_net) enter_pending = 0;
        was_net_page = (uint8_t)now_net;
        if (enter_pending && !connect_on && !leave_ms && !directory_leave_pending) { enter_pending = 0; connect_on = 1; connect_tried = 0; }
        if (connect_on) {
            const int link = net_link_state();
            net_link_set_hold(1);
            if (link == NET_L_DOWN && !connect_tried) { connect_tried = 1; (void)net_link_open(0, NULL); }   /* refused (closing, no heap): the page's own action opens it as before */
            else if (link == NET_L_FAILED && held_idle_failed()) {
                m->mp_net.error = (uint8_t)net_link_error(); m->mp_net.lost = 1;   /* the dot says CONNECTION LOST, the error is the card's */
                net_link_close();
            }
        }
    }
    const directory_browser_view_t *directory=directory_runtime_view();
    if(m->mp_directory_revision!=directory->revision) {
        m->mp_directory_revision=directory->revision;
        if(m->page==PAGE_MP_BROWSER&&directory->state!=DB_LOADING) {
            m->mp_row=0;
            for(unsigned i=0;i<directory->count;i++)if(directory->rows[i].joinable){m->mp_row=(int)i+1;break;}
        }
    }
#if DCE_OPENCE
    if (m->mp_native || native) {
        native_tick(m);
        m->mp_net.busy |= !directory_runtime_drained() || net_link_state()!=NET_L_DOWN;
        held_view(&m->mp_net);
        return;
    }
#endif
    menu_net_view_t *v = &m->mp_net;
    const int st = mp_net_poll(NULL, NULL);
    if (st != last) { last = (uint8_t)st; menu_mp_fail(m, menu_net_why(st)); }   /* -1: not a failure, nothing shown */
    {   /* F-MP-DATA-POPUP: the same box for a data check that failed here, and once a room for a player this host turned away */
        static uint8_t last_data;
        if (lobby.data_error != last_data) { last_data = lobby.data_error; if (last_data == NET_R_MAP) menu_mp_fail(m, MP_FAIL_DATA); }
        if (np.mismatch == 1 && np.role == NET_ROLE_HOST && m->page == PAGE_MP_HOST) { np.mismatch = 2; menu_mp_fail(m, MP_FAIL_PLAYER_DATA); }
    }
    if (st == NET_PLAY_LINK_FAILED) {
        v->error = (uint8_t)net_link_error();
        menu_net_leave(); /* drains directory HTTPS before closing failed link */
    }
    if (net_play_take_lost(&np)) v->lost = 1;
    v->ind = net_play_indicator(&np);
    v->status = (uint8_t)(relay_guest.pending ? NET_PLAY_JOINING : st);
    v->trying = (uint8_t)net_link_trying();
    v->busy = (uint8_t)(mp_lobby_busy(&lobby) || !directory_runtime_drained() || !directory_publish_drained() || !directory_setup_drained() || !directory_relay_drained() || net_link_state()!=NET_L_DOWN);
    v->checking = 0; v->data_error = lobby.data_error; v->verified = lobby.checked;
    v->can_start = (uint8_t)mp_net_can_start();
    const int up = net_link_state() == NET_L_UP;
    /* F-MP-PUBADDR, typed direct connect only: a listed host never looks up or shows an address (the relay is its address), and neither does a LOCAL (LAN) host (its guest types the LAN address). */
    if (m->page == PAGE_MP_HOST && m->mp_kind == MP_KIND_H2H && !host_listed) {
        if (!up && pa.state != PA_IDLE) pubaddr_reset(&pa);   /* the link went: what it found is gone */
        if (up && !pa_tried) { pa_tried = 1; pubaddr_start(&pa, net_link_ms()); }
        else if (up) pubaddr_tick(&pa, net_link_ms());
        v->pub_state = !up && v->error ? (uint8_t)PA_NOLINK : pa.state;
        v->pub_ip = pubaddr_shown(&pa);
    } else {
        pa_tried = 0;   /* the next visit asks again; a found mapping stays until B / the link closes */
        v->pub_state = PA_IDLE; v->pub_ip = 0;
    }
    v->link = up ? (uint8_t)net_link_type() : (uint8_t)NET_LINK_NONE;
    v->ether = up ? (uint8_t)net_link_ether() : 0u;
    v->w5500 = up && net_link_w5500() ? 1u : 0u;
    v->ip = up && m->mp_kind == MP_KIND_LAN ? net_link_ip() : 0;   /* only a LOCAL (LAN) host's page draws it: a listed host hides it, a typed-direct host shows the public one */
    v->port = up ? net_link_port() : 0;
    held_view(v);
    if (np.started) v->reason = (uint8_t)net_play_reason(&np);
    v->match = np.started && (np.role == NET_ROLE_HOST || net_play_joined(&np)) ? *net_play_match(&np) : (net_match_t){ 0 };
    v->round_room = (uint8_t)(np.role == NET_ROLE_HOST && lobby.round_again && net_play_guests(&np));
    v->players = (uint8_t)net_play_slots(&np, v->slots);
    v->capacity = (uint8_t)net_play_capacity(&np);
    v->vehicles = (uint8_t)(np.role == NET_ROLE_HOST ? np.vehicles : lobby.roster.valid && (lobby.roster.flags & NET_LIMIT_VEHICLES));
    if (np.role == NET_ROLE_HOST && lobby.roster.valid && !np.locked && lobby.roster.humans == v->players)   /* the host's plates read what it sends: same order until START */
        for (unsigned i = 0; i < v->players; i++) { v->slots[i].colour = lobby.roster.p[i].colour; dce_memcpy(v->slots[i].name, lobby.roster.p[i].name, sizeof v->slots[i].name); }
    if (np.role == NET_ROLE_HOST) {   /* F-LOBBY16: the names light as each guest says it is set (its toggle, after its own file check); the host is always lit */
        const int rostered = lobby.roster.valid && !np.locked && lobby.roster.humans == v->players;
        for (unsigned s = 0, k = 0; s < v->players && s < NET_MAX_HUMANS; s++) {
            if (!v->slots[s].present) continue;
            if (v->slots[s].is_you) { v->slots[s].ready = 1; continue; }
            unsigned peer = NET_MAX_GUESTS;
            if (rostered) peer = lobby.slot_peer[s];
            else for (unsigned i = 0, n = 0; i < NET_MAX_GUESTS; i++) if (np.peer[i].state == NET_S_JOINED && n++ == k) { peer = i; break; }   /* net_play_slots' order */
            k++;
            v->slots[s].ready = (uint8_t)(peer < NET_MAX_GUESTS && lobby.game[peer].peer_ready && lobby.game[peer].peer_phase >= NET_PRE_READY);
        }
    }
    if (np.role == NET_ROLE_GUEST && lobby.roster.valid && net_play_joined(&np) && v->players) {   /* the host's list, its own ping kept on the host's plate */
        const net_roster_t *r = &lobby.roster;
        const net_play_slot_t host_plate = v->slots[0];
        dce_memset(v->slots, 0, sizeof v->slots);
        for (unsigned i = 0; i < r->humans; i++) {
            net_play_slot_t *sl = &v->slots[i];
            sl->present = 1; sl->is_host = i == 0; sl->is_you = i == r->you; sl->link = r->p[i].link; sl->colour = r->p[i].colour; sl->ping_ms = NET_PING_NONE; sl->ready = r->p[i].ready;   /* the host's word (v8) */
            dce_memcpy(sl->name, r->p[i].name, sizeof sl->name);
        }
        v->slots[0].quality = host_plate.quality; v->slots[0].ping_ms = host_plate.ping_ms;
        v->players = r->humans;
    }
}

/* F-LOBBY16 (DC-hosted rooms, wire v8): a guest's READY <-> NOT READY. Only after its own file check, before the host's LOAD; false when nothing changed (checking, or no room). */
int menu_net_ready_toggle(menu_t *m) {
    (void)m;
    return mp_lobby_set_ready(&lobby, !mp_lobby_my_ready(&lobby));
}
#if DCE_OPENCE
/* C10/L7: START SOONER on a PC player host's lobby: one packet 17 a press (opence_lobby_start_sooner). One row a press in every image, never a frame. */
int menu_net_start_sooner(void) {
    if (!native) return 0;
    const opence_session_t *s = &native->session;
    const unsigned busy = native->transport.tx_size != 0;
    const int sent = opence_lobby_start_sooner(native);
    printf("XPSOONER sent=%u busy=%u ded=%u countdown=%d rev=%lu ms=%lu\n", (unsigned)sent, busy, (unsigned)opence_session_dedicated(s), (int)s->countdown,
           (unsigned long)s->revision, (unsigned long)net_link_ms());
    return sent;
}
#endif
/* #483 (b25: HOST did nothing and the log had no row): one row per HOST press in every image, the start or why it was refused. A press, never a frame. */
static const char *host_kind(const menu_t *m) { return m->mp_kind == MP_KIND_FIND ? "find" : m->mp_kind == MP_KIND_LAN ? "lan" : m->mp_kind == MP_KIND_H2H ? "h2h" : "other"; }
static int host_refused(const menu_t *m, const char *why) { printf("MPHOST refused kind=%s why=%s\n", host_kind(m), why); return -1; }
void menu_net_host_refused(const menu_t *m, const char *why) { if (m) (void)host_refused(m, why); }   /* menu.c's own refusals (a HOST row this build does not carry) */
/* A START held for the last link's workers (menu.c mp_start_wait 3) presses again once this is true. The link itself may stay UP (F-NET-CONNECT-FIRST holds it). */
int menu_net_host_ready(void) { return !lobby.preparing && online_workers_drained() && net_link_state() != NET_L_CLOSING; }
int menu_net_host(menu_t *m) {
    if(!m)return -1;
    if(menu_mp_crossplay_on(m))return host_refused(m,"pc_hosting");
    if(lobby.preparing)return host_refused(m,"preparing");
    if(!directory_publish_drained())return host_refused(m,"workers");
    if(net_link_state()==NET_L_CLOSING)return host_refused(m,"closing");
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    /* #425: a disc without DIRDCE.CFG has no DCE directory to list on, and no ONLINE SETUP to pass: FIND MATCH > HOST opens the match as HEAD-TO-HEAD (IP), its page shows the
     * address friends join by. With a DIRDCE.CFG the listed host is exactly as before. */
    if(m->mp_kind==MP_KIND_FIND&&!directory_console_disc_configured())m->mp_kind=MP_KIND_H2H;
#endif
    host_listed=m->mp_kind==MP_KIND_FIND;
    if(!host_listed)return host_open(m);   /* LOCAL (LAN), HEAD-TO-HEAD (IP): no directory, no VMU step, no listing */
    const int setup=online_begin(m,2);
    if(setup>0)printf("MPHOST setup kind=%s: the VMU is checked first\n",host_kind(m));
    if(setup<0)return host_refused(m,"setup");
    return setup?setup:host_open(m);
}
/* This match places vehicles: a map with drawn vehicles (tools/assets/convert_vehicle_collision.py MP_VEHICLE_HULLS) and GAME OPTIONS VEHICLE SET not NONE.
 * Goes in ROSTER flags; the dial-up limits follow (user 11-05: 4 players no vehicles, or 2 with). */
static int menu_net_match_vehicles(const menu_t *m) {
    if (menu_mp_dialup_room(m)) return 0;   /* ALLOW MODEM on, or a phone line hosts: 4 players at most (2 for the phone line), no vehicles (F-DC-HOST-BBA-LIST) */
    const map_mp_t *map = map_mp((unsigned)(MAP_MP_FIRST + m->mp_map));
    if (!map_mp_has_vehicles(map)) return 0;
    mp_variant_t v;
    mpo_variant(&v, m->mp_type);   /* Oddball's retail set is none: no vehicle limit on a modem */
    return v.vehicle_set == MP_VEH_SET_NONE ? 0 : 1 + (int)v.vehicle_set;   /* ROSTER flags carry the set, so guests load and place the same */
}

static int host_open(menu_t *m) {
    directory_runtime_cancel();directory_runtime_poll();   /* #483: a list already fetched is freed on this poll (menu_directory_join's order), not one frame late */
    if(!directory_runtime_drained()||!directory_publish_drained())return host_refused(m,"workers");
#if DCE_OPENCE
    if (native || m->mp_native) return host_refused(m,"native"); /* this client joins a native host */
#endif
    net_player_t me;
    menu_net_me(m, &me);
    const int modem_host = menu_mp_modem_host(m);   /* a phone line hosts 1 vs 1 Slayer to 10 whatever the page says (the menu locks the rows; this is the guard) */
    const int score = modem_host ? MP_MODEM_HOST_SCORE : mp_type_score_value(m->mp_type, m->mp_score);
    const net_match_t match = { 1, (uint8_t)m->mp_map, (uint8_t)(modem_host ? MP_TYPE_SLAYER : m->mp_type), (uint8_t)(score > 255 ? 255 : score), net_link_ms() | 1u, 0u };   /* score: the SCORE row's number; mp_lobby_rules_valid refuses what the network match cannot carry; map crc filled from verified map bytes before listening */
    menu_net_fresh(m);
    lobby.bots_wanted = (uint8_t)menu_mp_net_bots(m);   /* 0 while locked (a phone line host, crossplay), else 0..6 (#532) */
    lobby.vehicles_wanted = (uint8_t)menu_net_match_vehicles(m);
    lobby.allow_modem_wanted = (uint8_t)(m->mp_allow_modem != 0 && !modem_host);   /* a BBA room that takes dial-up players (a phone line host takes whoever fits already) */
    lobby.cap_wanted = (uint8_t)net_limit_w5500_host((unsigned)menu_mp_cap(m), net_link_w5500());
    lobby.late_wanted = (uint8_t)menu_mp_late(m);   /* JOIN IN PROGRESS, default ON, always on with bots (#532); a rejoin into a held slot is always on */
    lan_host = (uint8_t)(m->mp_kind == MP_KIND_LAN && !menu_mp_crossplay_on(m) && !modem_host); lan_host_logged = 0; lan_beacon_next = 0;   /* LOCAL (LAN) on the BBA sends the beacon */
    const int opened = mp_lobby_open(&lobby, NET_ROLE_HOST, &match, &me, 0, 0, SERIAL_VERBOSE);
    if (opened < 0) return host_refused(m, "lobby");
    printf("MPHOST start kind=%s map=%u type=%u modem=%d\n", host_kind(m), (unsigned)m->mp_map, (unsigned)match.gametype, modem_host);
    return opened;
}

int menu_net_join(menu_t *m) {
    menu_online_cancel(); /* direct LAN/manual connect has no VMU prerequisite */
    directory_setup_poll();
    if(!directory_setup_drained())return -1;
    directory_runtime_cancel();
    relay_guest_stop();
    if(!directory_runtime_drained()||!directory_publish_drained()||!directory_relay_drained())return -1;
    const uint32_t ip = menu_mp_join_ip(m);
    const uint16_t port = menu_mp_join_port(m);
    if (!ip || !port) return -1;
    char at[24]; snprintf(at, sizeof at, "%u.%u.%u.%u:%u", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255u), (unsigned)(ip >> 8 & 255u), (unsigned)(ip & 255u), (unsigned)port);   /* a direct connect has no name: its address, set once the join starts */
    net_player_t me;
    menu_net_me(m, &me);
#if DCE_OPENCE
    if (m->mp_native) {
        if (native) return native->host_ip == ip && native->host_port == port && native->phase < OPENCE_LOBBY_CLOSING ? 0 : -1;
        if (lobby.preparing || np.opened || (net_link_state() != NET_L_DOWN && !(connect_on && net_link_state() == NET_L_UP))) return -1;   /* F-NET-CONNECT-FIRST: the held link is free */
        uint32_t generation = 0;
        native = menu_native_arena_acquire(sizeof *native, &generation);
        if (!native) { m->mp_net.error = NET_E_NOMEM; return -1; }
        dce_memset(&m->mp_net, 0, sizeof m->mp_net);
        char xp_me[XP_NAME_MAX + 1u]; xp_name_make(xp_me, me.name, menu_mp_female(m));   /* a PC host's game: the Dreamcast ending says the console and the SEX (src/xp_name.h) */
        if (opence_lobby_begin(native, xp_me, ip, port, generation) < 0) {
            menu_native_arena_release(native); native = NULL;
            m->mp_net.data_error = NET_R_MAP; return -1;
        }
        room_set(at); native_tick(m); return 0;
    }
#endif
    menu_net_fresh(m);
    const int error = mp_lobby_open(&lobby, NET_ROLE_GUEST, NULL, &me, ip, port, SERIAL_VERBOSE);
    if (!error) room_set(at);
    return error;
}

#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
static char route_invite[CROSSPLAY_INVITE_LEN + 1]; /* whole row identity for the route's life */
int menu_net_join_invite(void *menu, const char *invite) {
    menu_t *m = menu;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    const uint8_t pick_capacity = xp_pick_capacity, pick_hosting = xp_pick_hosting; xp_pick_capacity = 0; xp_pick_hosting = CP_HOST_NONE;
    char pick[MENU_ROOM_LEN + 1u]; menu_room_take(&room, pick);   /* refused or not, the next join never inherits the pick */
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
    if (!m || !invite || native || lobby.preparing || np.opened || (net_link_state() != NET_L_DOWN && net_link_state() != NET_L_UP)) return -1;
    directory_runtime_cancel(); relay_guest_stop();
    if (!directory_runtime_drained() || !directory_publish_drained() || !directory_relay_drained()) return -1;
    net_player_t me; menu_net_me(m, &me);
    uint32_t generation = 0;
    native = menu_native_arena_acquire(sizeof *native, &generation);
    if (!native) { m->mp_net.error = NET_E_NOMEM; return -1; }
    dce_memset(&m->mp_net, 0, sizeof m->mp_net);
    dce_memcpy(route_invite, invite, sizeof route_invite);
    char xp_me[XP_NAME_MAX + 1u]; xp_name_make(xp_me, me.name, menu_mp_female(m));   /* as the direct join above */
    if (opence_lobby_begin_invite(native, xp_me, route_invite, generation) < 0) {
        menu_native_arena_release(native); native = NULL;
        m->mp_net.data_error = NET_R_MAP; return -1;
    }
    xp_join_capacity = pick_capacity; xp_join_hosting = pick_hosting;   /* Parity: a refused join leaves the lobby under way its own tag and slots */
    printf("XPLOBBY host=%s tag=%d\n", crossplay_host_name(xp_join_hosting), menu_native_host_tag(xp_join_hosting));   /* once a lobby entry */
    if (menu_native_host_tag(xp_join_hosting) == MENU_HOST_TAG_DEDICATED) native->session.host_dedicated |= 2u;   /* L4: the list says a dedicated server: 1 player starts */
    room_set(pick); native_tick(m); return 0;
}
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */

void menu_net_end(void) {
    if (menu_net_joining()) printf("MPJOIN end fail=user after=%lu ms\n", (unsigned long)(join_seen_ms ? net_link_ms() - join_seen_ms : 0u));   /* #484: B on a join under way */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    xp_join_pending = 0;
#endif
    pubaddr_stop(&pa); pa_tried = 0; host_listed = 0;
    lan_host = 0; menu_room_leave(&room);   /* Parity: the next lobby never shows this room */
    directory_publish_stop();
#if DCE_OPENCE
    if (native) { native_close_by = 1; opence_lobby_end(native); return; }
#endif
    mp_lobby_end(&lobby, NET_R_QUIT, 0);
}
void menu_net_leave(void) {
    connect_on = 0; enter_pending = 0; net_link_set_hold(0);   /* F-NET-CONNECT-FIRST: the one closer: from here the close paths close */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    xp_join_pending = 0;   /* #484: a pick waiting for the list's worker goes with the link */
#endif
    if (!leave_ms) leave_ms = net_wait_start(net_link_ms());
    pubaddr_stop(&pa); pa_tried = 0; host_listed = 0; lan_host = 0; lan_ui_close();
    menu_online_cancel();directory_setup_poll();
    directory_runtime_cancel();
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    crossplay_provider_cancel();
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
    relay_guest_stop();
    directory_publish_stop();directory_publish_poll(NULL);
    if(!online_workers_drained()&&!leave_forced()){directory_leave_pending=1;return;}
    directory_leave_pending=0;
#if DCE_OPENCE
    if (native) { if (native->phase < OPENCE_LOBBY_CLOSING) native_close_by = 2; opence_lobby_end(native); return; }   /* D1: a LEAVE already closing keeps by=leave in the close row */
#endif
    mp_lobby_end(&lobby, NET_R_QUIT, 1);
}

void menu_directory_refresh(menu_t *m) {
    if (menu_net_join_busy()) { refresh_after_join = 1; return; }   /* #484: no list fetch beside a join (b25: 630 ms, frames to 60 ms); it runs once the join has closed */
#if SERIAL_VERBOSE
    /* XPGATE: why a list request does nothing or takes the DCE list (b22 0157: after a leave the list never came back, no row said why). One row a press / page entry. */
    if(m)printf("XPGATE list request: crossplay=%d lobby=%d preparing=%d opened=%d link=%d provider=%u\n",menu_mp_crossplay_on(m),
#if DCE_OPENCE
        native!=NULL,
#else
        0,
#endif
        (int)lobby.preparing,(int)np.opened,net_link_state(),
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
        (unsigned)crossplay_provider_view()->state);
#else
        0u);
#endif
#endif
    if(!m||lobby.preparing||np.opened)return;
#if DCE_OPENCE
    if(native)return;
#endif
    if(m->mp_kind==MP_KIND_LAN&&!menu_mp_crossplay_on(m)){lan_list_refresh(m);return;}   /* LOCAL (LAN): the beacon list, no directory */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    /* The public list. Its TLS needs the VMU's seed: a card without one takes the same setup as the DCE list, then fetches. */
    if (menu_mp_crossplay_on(m)) {
        const directory_browser_view_t *xv = crossplay_provider_view();
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
        /* The VMU is checked before the first dial, so a blank card shows the setup offer at once and a console-made record
         * (flag 2) gets its signed-time sync before the list's TLS asks for the seed: without it the seed is refused (clock) and the
         * player sees ONLINE SETUP NEEDED with no way in. online_poll fetches when the card is READY. */
        (void)xv;
        /* #423: a disc without DIRDCE.CFG has no DCE enrollment to run; the list takes its own seed and the RTC (crossplay_provider_kos.c), no setup gate. */
        if (directory_console_disc_configured() && online_begin(m, 1)) return;
#else
        if ((online_action || xv->error == DB_ERR_ENTROPY) && online_begin(m, 1)) return;
#endif
        crossplay_provider_refresh();
        return;
    }
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
    if(!online_begin(m,1))directory_runtime_refresh(menu_mp_crossplay_on(m)?DB_PROTOCOL_NATIVE:DB_PROTOCOL_DCE);
}
void menu_directory_cancel(void) {
    lan_ui_close();
    menu_online_cancel();
    directory_runtime_cancel();
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    crossplay_provider_cancel();
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
}
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
const struct directory_browser_view *menu_directory_view(void) { return lan_ui ? &lan_ui->view : xplist_menu && menu_mp_crossplay_on(xplist_menu) ? crossplay_provider_view() : directory_runtime_view(); }
int menu_directory_modem(const menu_t *m) { return m&&menu_mp_crossplay_on(m)&&crossplay_platform_modem(); }
int menu_directory_page(menu_t *m,int delta) { return m&&menu_mp_crossplay_on(m)?crossplay_provider_page(delta):0; }
#else /* POC-ONLY BASELINE */
const struct directory_browser_view *menu_directory_view(void) { return lan_ui ? &lan_ui->view : directory_runtime_view(); }
#endif /* POC-ONLY END */
/* A LOCAL (LAN) row: the beacon's address and port, the host's setup in the menu like a listed DCE match, one HELLO as a typed address would (F-DC-HOST-BBA-LIST) */
static int lan_join(menu_t *m, unsigned row) {
    const lan_ui_t *u = lan_ui;
    if (!m || !u || row >= u->view.count || !u->view.rows[row].joinable || lobby.preparing || np.opened) return -1;
    const lan_row_t *r = &u->list.row[u->pick[row]];
    const lan_beacon_t b = r->b;
    const uint32_t ip = r->ip;
    lan_ui_close();   /* the list ends with the walk: its socket and heap are back before the lobby opens */
    m->mp_map = b.map; m->mp_type = b.mode; m->mp_score = menu_mp_score_default(m->mp_type);
    for (int i = 0; i < menu_mp_score_count(m->mp_type); i++) if (mp_type_score_value(m->mp_type, i) == (int)b.score) m->mp_score = i;
    net_player_t me;
    menu_net_me(m, &me); menu_net_fresh(m);
    const int error = mp_lobby_open(&lobby, NET_ROLE_GUEST, NULL, &me, ip, b.port, SERIAL_VERBOSE);
    if (!error) room_set(b.name);
    return error;
}
int menu_directory_join(menu_t *m,unsigned row) {
    if(lan_ui)return lan_join(m,row);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    /* An invite is not a DCE entry and not an address: the route gets the row, or nothing happens. */
    if (m && menu_mp_crossplay_on(m)) {
        crossplay_row_t picked;
        if (!crossplay_provider_select(row,&picked)) return -1;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
        /* XPJOIN: which listing was picked, so a refusal (XPFAIL rejection=) can be read against it. No address, no invite. */
        printf("XPJOIN name=\"%s\" map=%s v%u host=%s proto=%s players=%u/%u pinned=%u official=%u\n",picked.name,picked.map,(unsigned)picked.version,
               crossplay_host_name(picked.hosting),crossplay_proto_name(picked.protocol),(unsigned)picked.players,(unsigned)picked.capacity,
               (unsigned)(crossplay_official_pin(picked.invite)>=0),(unsigned)picked.official);
#endif
        xp_pick_hosting = picked.hosting; menu_room_pick(&room, picked.name);
        xp_pick_capacity = picked.capacity;   /* the JOIN page's experimental line (past the tested 8 slots) */
        /* The join takes over the list's link: a route on a link closed and reopened here found no brokers (Flycast, 2026-11-07). */
        crossplay_provider_release();crossplay_provider_poll();
        /* #484 (b25 log: XPJOIN, no route, XPLIST error=1): a fetch still draining made the pick fail on the spot. The join now waits for it, bounded (xp_join_pending_tick). */
        if (!crossplay_provider_drained()) {
            dce_memcpy(xp_pending_invite, picked.invite, sizeof xp_pending_invite);
            xp_join_pending = 1; xp_join_pending_ms = net_wait_start(net_link_ms());
            printf("XPJOIN pending: the list worker drains first\n");
            return 0;
        }
        /* The list is gone from here on: a join that cannot start says so on the page (Flycast BBA 2026-11-10, a silent A read as a dead pad). */
        const int error = crossplay_route_join(m,&picked);
        if (error) crossplay_provider_fail(DB_ERR_JOIN);
        return error;
    }
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
    directory_dce_entry_t entry;
    if(!m||!directory_runtime_select_dce(row,&entry))return -1;
    directory_runtime_cancel();directory_runtime_poll();
    if(!directory_runtime_drained()||!directory_relay_drained())return -1;
    m->mp_map=entry.map;m->mp_type=entry.mode;
    m->mp_score=menu_mp_score_default(m->mp_type);
    for(int i=0;i<menu_mp_score_count(m->mp_type);i++)if(mp_type_score_value(m->mp_type,i)==(int)entry.score)m->mp_score=i;
    net_player_t me;menu_net_me(m,&me);menu_net_fresh(m);
    relay_guest.ip=entry.ip;relay_guest.port=entry.port;relay_guest.armed=0;
    if(directory_relay_begin(entry.id)<0) {
        const int error=mp_lobby_open(&lobby,NET_ROLE_GUEST,NULL,&me,entry.ip,entry.port,SERIAL_VERBOSE);
        if(error)directory_runtime_fail(DB_ERR_JOIN);
        else room_set(entry.name);
        return error;
    }
    relay_guest.pending=1; menu_room_copy(relay_guest.name, entry.name);
    return 0;
}

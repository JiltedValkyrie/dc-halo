/* Real menu/controller/session/profile code with delayed link/content and a
 * synthetic native host. No game objects, real network or runtime acceptance. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "mp_net.h"
#include "mp_data.h"
#include "map_mp.h"
#include "net/opence_lobby.h"
static int failures, checks;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)
static int link_state, opens, closes, reaps, releases, loans, active;
static int data_job, data_ticks, data_fail, cancelled, transport_stage, player_requests, forbidden;
static int reject_host, fail_transport;
#ifdef OPENCE_PROBE_TEST
static int ready_requests, ready_count, block_ready, block_loaded, game_packet;
static int start_requests, hold_begin, countdown_send;   /* C10/L7: START packets asked; hold the host's BEGIN while set (a press never begins the game); C7: send one packet 7 of countdown_value seconds */
static int16_t countdown_value;
static int dedicated_host, lone_roster, early_begin, begin_sent;   /* C8: the advertisement says dedicated; the roster is this console alone; the host's BEGIN comes before the precache; BEGIN packets sent */
static int precache_requests, precache_players, loaded_requests;   /* C8: PRECACHE packets asked and the roster they were asked with; CLIENT_LOADED packets */
static uint8_t *lone_wire;
static size_t lone_size;
static int32_t ready_tick;
#endif
static uint32_t now, generation;
static opence_verified_content_t *data_output;
static union { opence_lobby_t native; uint32_t align; uint8_t bytes[MENU_NATIVE_ARENA_BYTES]; } arena;
static uint8_t *initial_wire, *players_wire;
static size_t initial_size, players_size;

int net_link_open(uint16_t p,const net_static_t *s) { (void)p;(void)s; ++opens;link_state=NET_L_STARTING; return 0; }
int net_link_state(void) { return link_state; }
int net_link_error(void) { return NET_E_DHCP; }
int net_link_trying(void) { return link_state==NET_L_STARTING?NET_LINK_BBA:0; }
uint32_t net_link_tx_dropped(void) { return 0; }
int net_link_type(void) { return NET_LINK_BBA; }
int net_link_w5500(void) { return 0; }
int net_link_ether(void) { return 0; }
uint32_t net_link_ip(void) { return 0x0a000002; }
uint16_t net_link_port(void) { return 5151; }
int net_link_set_port(uint16_t p) { (void)p;return 0; }
int net_link_send(uint32_t ip,uint16_t p,const void *b,unsigned n) { (void)ip;(void)p;(void)b;return (int)n; }
int net_link_recv(void *b,unsigned n,uint32_t *ip,uint16_t *p) { (void)b;(void)n;(void)ip;(void)p;return 0; }
void net_link_close(void) { ++closes;link_state=NET_L_CLOSING; }
int net_link_ppp_load(void) { return -1; }
uint32_t net_link_ms(void) { return now; }
int mp_data_begin(int map) { (void)map; ++forbidden;return -1; }
uint32_t mp_data_build(void) { return 1u; }   /* menu_net.c's LOCAL (LAN) list reads them (F-DC-HOST-BBA-LIST) */
uint32_t mp_data_map_crc(int map) { (void)map; return 1u; }
int mp_data_poll(mp_data_result_t *d) { (void)d;++forbidden;return -1; }
int mp_data_begin_native(int map,opence_verified_content_t *out) {
    CHECK(map==MAP_MP_DEFAULT); if (data_job) return -1;
    data_job=1;data_output=out;memset(out,0,sizeof *out);return 0;
}
int mp_data_poll_native(int *error) {
    CHECK(data_job); if (data_ticks-- > 0) return 0;
    data_job=0;++reaps;*error=data_fail||cancelled;
    if (*error) return -1;
    data_output->view.tags=1806;data_output->view.bytes=128+1806*12;
    data_output->view.crc=123;data_output->manifest_crc=123;
    memset(data_output->source_sha256,0x5a,32);return 1;
}
void mp_data_cancel(void) { cancelled=1; }
void *menu_native_arena_acquire(size_t n,uint32_t *g) {
    if (active || n>sizeof arena) return NULL;
    active=1;++loans;*g=++generation;return &arena.native;
}
/* net_kos.c's connect-first hold (net.h, F-NET-CONNECT-FIRST): this harness has no net_kos.c, so it keeps the flag itself. */
static int link_held;
void net_link_hold(int on) { link_held = on != 0; }
int net_link_held(void) { return link_held; }
void menu_native_arena_release(void *p) {
    /* The release point is native_tick (src/net/menu_net.c, the CLOSED branch): it releases the lobby only once opence_lobby_poll has made it
     * CLOSED (src/net/opence_lobby.c, the CLOSING branch). That poll reaches CLOSED with the link DOWN, or UP while the menus hold it
     * (net_link_is_held, F-NET-CONNECT-FIRST): nothing wider, and an UP link that is not held never reaches CLOSED. */
    CHECK(p==&arena.native && active && !data_job && arena.native.phase==OPENCE_LOBBY_CLOSED &&
          (link_state==NET_L_DOWN || (link_state==NET_L_UP && net_link_held())));
    active=0;++releases;memset(&arena,0xab,sizeof arena);
}
const opence_transport_io_t *opence_transport_socket_io(void) { return NULL; }
int opence_transport_init(opence_transport_t *t,opence_session_t *s,
                         const opence_transport_io_t *io,void *ctx,
                         const char *machine,const char *player,void *udp,size_t cap) {
    (void)io;(void)ctx;CHECK(udp && cap==1201);memset(t,0,sizeof *t);t->session=s;
    const uint8_t token[16]={0};return opence_session_init(s,machine,player,token);
}
int opence_transport_start(opence_transport_t *t,uint32_t ip,uint16_t port,
                          uint16_t local,const uint8_t nonce[8],uint32_t gen) {
    CHECK(link_state==NET_L_UP && ip==0x0a000001 && port==5150 && !local);
    CHECK(gen==generation && nonce[0]==(uint8_t)gen);
    uint8_t request[350];CHECK(opence_session_prepare(t->session,OPENCE_REQUEST_JOIN,request,sizeof request)>0);
    CHECK(opence_session_sent(t->session));
    t->connection_generation=gen;t->phase=OPENCE_TRANSPORT_STREAM;transport_stage=0;
#ifdef OPENCE_PROBE_TEST
    if(dedicated_host)t->session->host_dedicated|=1u;   /* C8: what the advertisement's flag 0x04 sets (opence_transport.c) */
#endif
    return 1;
}
static void feed(opence_transport_t *t, const uint8_t *p,size_t n,
                 opence_transport_callback_t fn,void *ctx) {
    while(n) { size_t used=0;opence_session_event_t e;
        int r=opence_session_feed(t->session,p,n,&used,&e);CHECK(r>=0 && used);
        if(r<0||!used)break;
        p+=used;n-=used;if(r && fn)fn(ctx,OPENCE_TRANSPORT_TCP,&e);
        if(r && e.kind==OPENCE_EVENT_ACCEPTED) {
            uint8_t request[350];CHECK(opence_session_prepare(t->session,OPENCE_REQUEST_SETTINGS,request,sizeof request)>0);
            CHECK(opence_session_sent(t->session));
        }
    }
}
int opence_transport_poll(opence_transport_t *t,opence_transport_callback_t fn,void *ctx) {
    if(fail_transport){t->error=OPENCE_TRANSPORT_PEER_CLOSED;return -1;}
    if(transport_stage==0) {
        if(reject_host){ const uint8_t wire[]={0,0x6c,1,0,2,5};feed(t,wire,sizeof wire,fn,ctx);return 1; }
        feed(t,initial_wire,initial_size,fn,ctx);transport_stage=1;
    } else if(transport_stage==1 && t->session->player_requested) {
#ifdef OPENCE_PROBE_TEST
        if(lone_roster)feed(t,lone_wire,lone_size,fn,ctx);   /* C8: a dedicated server's roster is this console alone */
        else feed(t,players_wire,players_size,fn,ctx);
        if(early_begin){const uint8_t begin[]={0,0x6c,1,0,0,8};feed(t,begin,sizeof begin,fn,ctx);transport_stage=3;++begin_sent;}   /* C8: the game already runs: BEGIN right behind the roster, before any PRECACHE */
#else
        feed(t,players_wire,players_size,fn,ctx);
#endif
        transport_stage=2;
    }
#ifdef OPENCE_PROBE_TEST
    else if(transport_stage==2 && countdown_send) {   /* C7: the host's packet 7 (seconds, -1 none) */
        const uint16_t s=(uint16_t)countdown_value;const uint8_t cd[]={0,0x6c,1,(uint8_t)(s>>8),(uint8_t)s,7};
        feed(t,cd,sizeof cd,fn,ctx);countdown_send=0;
    }
    else if(transport_stage==2 && t->session->precached && !hold_begin) {   /* C10/L7: the host begins on its own count, never on a START of ours */
        const uint8_t begin[]={0,0x6c,1,0,0,8};feed(t,begin,sizeof begin,fn,ctx);transport_stage=3;++begin_sent;
    }
    if(game_packet) {
        const uint8_t message[]={0,0x4c,1,(uint8_t)game_packet};
        feed(t,message,sizeof message,fn,ctx);game_packet=0;
    }
#endif
    return 0;
}
/* D1/O4 (opence_transport_leave): packet 18 takes leave_pending polls to write; the lobby must not close the stream or the link before the leave says done. */
static int leave_pending, leave_calls, leave_stuck;   /* leave_stuck: the write never finishes (the lobby's OPENCE_LEAVE_WAIT_MS cut ends it) */
int opence_transport_leave(opence_transport_t *t) { (void)t;++leave_calls;if(leave_stuck)return 0;if(leave_pending>0){--leave_pending;return 0;}return 1; }
int opence_transport_request(opence_transport_t *t,unsigned req) {
#ifdef OPENCE_PROBE_TEST
    if(req==OPENCE_REQUEST_LOADED && block_loaded)return 0;
    CHECK(req==OPENCE_REQUEST_PLAYER || req==OPENCE_REQUEST_PRECACHE ||
          req==OPENCE_REQUEST_START || req==OPENCE_REQUEST_LOADED);
#else
    CHECK(req==OPENCE_REQUEST_PLAYER);if(req!=OPENCE_REQUEST_PLAYER){++forbidden;return 0;}
#endif
    uint8_t request[350];CHECK(opence_session_prepare(t->session,req,request,sizeof request)>0);
#ifdef OPENCE_PROBE_TEST
    if(req==OPENCE_REQUEST_PRECACHE){++precache_requests;precache_players=t->session->player_count;}   /* C8 */
    if(req==OPENCE_REQUEST_LOADED)++loaded_requests;
    if(req==OPENCE_REQUEST_START){CHECK(request[5]==17 && request[3]==0 && request[4]==1);++start_requests;}   /* packet 17, event 1 (faster) */
#endif
    CHECK(opence_session_sent(t->session));++player_requests;return 1;
}
void opence_transport_close(opence_transport_t *t) { CHECK(leave_pending==0 || leave_stuck);if(t->session)opence_session_close(t->session);t->phase=OPENCE_TRANSPORT_CLOSED; }
int opence_transport_reliable(opence_transport_t *t,const void *f,size_t n){
#ifdef OPENCE_PROBE_TEST
    CHECK(t->session->phase==OPENCE_LOADED);
    if(block_ready)return 0;
    opence_dist_iter_t it;opence_dist_view_t v;
    CHECK(opence_dist_init(&it,f,n,OPENCE_DIST_TCP,OPENCE_DIST_FROM_CLIENT)==1);
    CHECK(opence_dist_next(&it,&v)==1 && v.kind==OPENCE_DIST_READY);
    ready_count=v.count;ready_tick=v.tick;++ready_requests;return 1;
#else
    (void)t;(void)f;(void)n;++forbidden;return 0;
#endif
}
int opence_transport_datagram(opence_transport_t *t,const void *f,size_t n){(void)t;(void)f;(void)n;++forbidden;return 0;}
static void tick(menu_t *m) { now+=33;menu_update(m,0,now); }
static void tap(menu_t *m,unsigned input) { tick(m);now+=33;menu_update(m,input,now);tick(m); }
/* The pop-up of a refused toggle or join (menu.c, MP_FAIL_*): STILL_CONNECTING is MENU_POP_CONNECTING (title CONNECTING, Gouache FINAL 2026-11-23);
 * LINK_CLOSING stays MENU_POP_JOIN (title CANNOT JOIN, a real closing link). */
#define STILL_CONNECTING "Still connecting. Try again in a moment."
#define LINK_CLOSING "The last connection is still closing. Try again."
static int says(const menu_t *m,int kind,const char *text) { return m->load_error_back==kind && !strcmp(m->load_error,text); }
static void dismiss(menu_t *m) { tap(m,INPUT_ACCEPT); CHECK(!m->load_error[0]); }
static void setup(menu_t *m) {
    CHECK(!active && !data_job);
    menu_net_leave();   /* the visit before ends (DISCONNECT or B on the hub); the next first network page dials again (connect-first) */
    link_state=NET_L_DOWN;data_fail=cancelled=reject_host=fail_transport=0;data_ticks=4;
    menu_init(m);m->page=PAGE_MAIN;tick(m);   /* a frame off the network pages: the next entry is a first entry */
    m->page=PAGE_MP_KIND;m->mp_kind=MP_KIND_LAN;m->mp_kind_row=MP_KIND_JOIN;   /* v1f: FIND MATCH has no CROSSPLAY row (F-MP-CONSOLE-LIST); the held link is dialled by LOCAL (LAN)'s page, the visit then goes back to the hub */
    const uint8_t digits[]={0,1,0,0,0,0,0,0,0,0,0,1,0,5,1,5,0};memcpy(m->mp_join_digits,digits,sizeof digits);
    /* F-NET-CONNECT-FIRST: the first network page opens the one held link on its first frame: DOWN -> STARTING, and it stays STARTING
     * over these frames while it dials. */
    tick(m);CHECK(link_state==NET_L_STARTING);
    for(unsigned i=0;i<3;i++) { tick(m); }
    CHECK(link_state==NET_L_STARTING);
    /* F-NET-STARTING-REFUSAL: the PLAY ONLINE's GO ONLINE with CROSSPLAY ON (native admission on) is refused while the held link dials; the pop-up says so and the value does not flip. */
    m->page=PAGE_MP_ONLINE;m->mp_online_row=MP_ONLINE_GO;m->mp_crossplay|=MENU_XPLAY_FIND;   /* PLAY ONLINE > GO ONLINE, CROSSPLAY ON */
    CHECK(!m->mp_native);tap(m,INPUT_ACCEPT);CHECK(m->page==PAGE_MP_ONLINE);CHECK(!m->mp_native && !m->dirty && says(m,MENU_POP_CONNECTING,STILL_CONNECTING));dismiss(m);
    link_state=NET_L_UP;   /* the bring-up has finished: STARTING -> UP */
    CHECK(!m->mp_native);tap(m,INPUT_ACCEPT);CHECK(m->mp_native && !m->dirty && m->page==PAGE_MP_KIND && m->mp_kind==MP_KIND_FIND);
    m->mp_kind_row=MP_KIND_HOST;tap(m,INPUT_DOWN);CHECK(m->page==PAGE_MP_KIND && m->mp_kind_row==MP_KIND_JOIN && !active);   /* #483: FIND MATCH has no HOST row: a stale one is JOIN */
    m->page=PAGE_MP;m->mp_row=MP_ROW_START;tap(m,INPUT_ACCEPT);
    CHECK(m->page==PAGE_MP && !active); /* stale setup cannot bypass native-host guard */
    m->page=PAGE_MP_KIND;m->mp_kind_row=MP_KIND_JOIN;tap(m,INPUT_ACCEPT);CHECK(m->page==PAGE_MP_BROWSER);
    m->page=PAGE_MP_JOIN;m->mp_join_row=MP_JOIN_ADDRESS;m->mp_join_edit=0;m->mp_join_listed=0;   /* the typed address: the list no longer has a DIRECT CONNECT row (her 2026-11-30), the test enters the page itself */
}
static void finish(menu_t *m) {
    menu_net_leave();tick(m);while(data_job)tick(m);
    CHECK(link_state==NET_L_CLOSING || link_state==NET_L_DOWN);
    link_state=NET_L_DOWN;tick(m);CHECK(!active && !m->mp_net.busy);
}
static uint8_t *readfile(const char *path,size_t *n) {
    FILE *f=fopen(path,"rb");if(!f)return NULL;fseek(f,0,SEEK_END);*n=(size_t)ftell(f);rewind(f);
    uint8_t *p=malloc(*n);if(!p||fread(p,1,*n,f)!=*n){fclose(f);free(p);return NULL;}fclose(f);return p;
}
int main(int argc,char **argv) {
    if(argc!=3)return 2;
    initial_wire=readfile(argv[1],&initial_size);players_wire=readfile(argv[2],&players_size);
    if(!initial_wire||!players_wire)return 2;
    /* A refused address never exposes poisoned loan bytes to transport close. */
    memset(&arena,0xab,sizeof arena);
    CHECK(opence_lobby_begin(&arena.native,"DCE",0xe0010001u,5150,1)<0);
    CHECK(arena.native.phase==OPENCE_LOBBY_CLOSED && !data_job && !opens);
    opence_lobby_end(&arena.native);
    menu_t m;setup(&m);CHECK(menu_net_join(&m)==0);CHECK(active && data_job && opens==1);   /* the page's one dial; the join adds none */
    CHECK(!player_requests && !menu_net_load_ready());   /* nothing is asked before the join's data is in */
    CHECK(menu_net_crossplay(&m,0)<0 && m.mp_native);CHECK(menu_net_host(&m)<0);
    while(data_job)tick(&m);
    CHECK(opens==1 && link_state==NET_L_UP);   /* connect-first: the join rode the link the page had up; no second dial */
    CHECK(!menu_net_load_ready());
    tick(&m);tick(&m);tick(&m);
    CHECK(player_requests==1 && m.mp_net.players==2 && m.mp_net.status==NET_PLAY_JOINED);
    CHECK(!strcmp(m.mp_net.slots[0].name,"DCE") && !strcmp(m.mp_net.slots[1].name,"PC"));
    CHECK(m.mp_net.reason==MENU_NATIVE_GAME_PENDING && m.mp_net.verified);
    CHECK(!menu_net_load_ready() && !mp_net_can_start() && !mp_net_start());
    mp_net_ticket_t ticket;CHECK(!mp_net_take_load(&ticket));
    CHECK(!arena.native.session.precached && !arena.native.session.loaded_revision && !m.launch_level);
    const uint32_t first=generation;finish(&m);CHECK(releases==1);
    CHECK(menu_net_crossplay(&m,0)==0 && !m.mp_native);

    /* F-NET-STARTING-REFUSAL at JOIN: the held link is dialling again (a bring-up after a drop, with CROSSPLAY on): the JOIN is refused and
     * says so, the same JOIN with the link really closing says the closing words, and once UP the join goes on (the one held link, no dial). */
    setup(&m);const int dials=opens;
    link_state=NET_L_STARTING;
    m.mp_join_row=MP_JOIN_GO;tap(&m,INPUT_ACCEPT);
    CHECK(!active && m.page==PAGE_MP_JOIN && m.mp_native && !data_job && says(&m,MENU_POP_CONNECTING,STILL_CONNECTING));dismiss(&m);
    link_state=NET_L_CLOSING;tap(&m,INPUT_ACCEPT);
    CHECK(!active && says(&m,MENU_POP_JOIN,LINK_CLOSING));dismiss(&m);
    link_state=NET_L_UP;tap(&m,INPUT_ACCEPT);
    CHECK(active && data_job && opens==dials);   /* the join rides the held link: no dial of its own */
    finish(&m);

    setup(&m);data_ticks=50;CHECK(menu_net_join(&m)==0);CHECK(generation>first);
    tap(&m,INPUT_BACK);CHECK(m.page==PAGE_MP_KIND && cancelled && data_job);
    tap(&m,INPUT_BACK);CHECK(m.page==PAGE_MP_ONLINE);
    tap(&m,INPUT_BACK);CHECK(m.page==PAGE_MP_HUB);
    tap(&m,INPUT_BACK);CHECK(m.page==PAGE_MP_LEAVE);
    m.mp_leave_row=MP_LEAVE_DISCONNECT;tap(&m,INPUT_ACCEPT);
    CHECK(m.mp_start_wait==2 && m.page==PAGE_MP_LEAVE && active);
    tap(&m,INPUT_BACK);tap(&m,INPUT_BACK);CHECK(m.page!=PAGE_MAIN && active);
    /* DISCONNECT closes the held link (menu_net_leave drops the hold): the lobby waits in CLOSING while it closes, then DOWN, then CLOSED and the arena is back. */
    data_ticks=0;tick(&m);CHECK(link_state==NET_L_CLOSING && active);
    link_state=NET_L_DOWN;tick(&m);CHECK(!active && m.page==PAGE_MAIN && !m.launch_level);

    /* D1/O4: DISCONNECT while packet 18 is still being written: the lobby waits in CLOSING (no stream close, no link close) until the leave says done. */
    setup(&m);data_ticks=0;CHECK(menu_net_join(&m)==0);link_state=NET_L_UP;for(unsigned i=0;i<8;i++)tick(&m);
    { const int calls=leave_calls,shut=closes;leave_pending=20;menu_net_leave();
      CHECK(active && leave_calls>calls && closes==shut);
      for(unsigned i=0;i<2;i++){tick(&m);CHECK(active && leave_pending>0 && closes==shut);}
      for(unsigned i=0;i<30;i++)tick(&m);
      CHECK(leave_pending==0 && closes>shut);   /* done: the stream closed, then the link */
      link_state=NET_L_DOWN;tick(&m);CHECK(!active); }
    /* ... and a leave that never finishes (the mock never says done) is cut after OPENCE_LEAVE_WAIT_MS (1000 ms; tick() adds 33 ms): the stream and the link close anyway, the leave is not asked again */
    setup(&m);data_ticks=0;CHECK(menu_net_join(&m)==0);link_state=NET_L_UP;for(unsigned i=0;i<8;i++)tick(&m);
    { const int shut=closes;leave_stuck=1;menu_net_leave();
      for(unsigned i=0;i<20;i++){tick(&m);CHECK(closes==shut && active);}   /* 20 frames: 660 ms, still waiting */
      for(unsigned i=0;i<20;i++)tick(&m);   /* past 1000 ms: cut */
      CHECK(closes>shut);
      { const int calls=leave_calls;for(unsigned i=0;i<5;i++)tick(&m);CHECK(leave_calls==calls); }   /* not asked once more after the cut */
      leave_stuck=0;link_state=NET_L_DOWN;tick(&m);CHECK(!active); }
    /* LOCAL cannot escape an active native arena; Back cancels its deferred launch. */
    setup(&m);data_ticks=50;CHECK(menu_net_join(&m)==0);
    tap(&m,INPUT_BACK);tap(&m,INPUT_BACK);tap(&m,INPUT_BACK);CHECK(m.page==PAGE_MP_HUB && active);   /* KIND, PLAY ONLINE, the hub */
    m.mp_hub_row=MP_HUB_LAN;tap(&m,INPUT_ACCEPT);CHECK(m.page==PAGE_MP_KIND && m.mp_kind==MP_KIND_LAN);
    m.page=PAGE_MP;m.mp_map=m.mp_type=0;m.mp_score=0;m.mp_row=MP_ROW_START;tap(&m,INPUT_ACCEPT);
    CHECK(m.mp_start_wait==1 && !m.launch_level && active);
    tap(&m,INPUT_BACK);CHECK(m.page==PAGE_MP_KIND && !m.mp_start_wait && active);
    data_ticks=0;tick(&m);CHECK(link_state==NET_L_CLOSING && active);   /* the LOCAL start's leave dropped the hold: the link closes */
    link_state=NET_L_DOWN;tick(&m);CHECK(!active && !m.launch_level);
    finish(&m);

    setup(&m);data_fail=1;data_ticks=0;CHECK(menu_net_join(&m)==0);tick(&m);
    CHECK(!active && m.mp_net.data_error==NET_R_MAP);CHECK(menu_net_crossplay(&m,0)==0);
    setup(&m);data_ticks=0;CHECK(menu_net_join(&m)==0);link_state=NET_L_FAILED;tick(&m);tick(&m);
    CHECK(link_state==NET_L_CLOSING && active);link_state=NET_L_DOWN;tick(&m);CHECK(!active && m.mp_net.error==NET_E_DHCP);

    setup(&m);data_ticks=0;reject_host=1;CHECK(menu_net_join(&m)==0);link_state=NET_L_UP;tick(&m);tick(&m);
    link_state=NET_L_DOWN;tick(&m);CHECK(!active && m.mp_net.reason==MENU_NATIVE_REJECTED);

    /* F-XP-POSTGAME-EXIT (hardware 11-09): a real loss shows CONNECTION LOST until the next successful connect; a dial that fails keeps it; the
     * next link that comes up (the list's dial, with no lobby yet) brings the header back to normal, not LOST. */
    setup(&m);data_ticks=0;CHECK(menu_net_join(&m)==0);link_state=NET_L_UP;tick(&m);tick(&m);tick(&m);
    CHECK(m.mp_net.status==NET_PLAY_JOINED && m.mp_net.ind.state==NET_IND_ONLINE && !m.mp_net.lost);
    /* connect-first: the session is over, the held link stays UP (opence_lobby_poll); the lost session shows at once, then the link drops under it */
    fail_transport=1;tick(&m);fail_transport=0;tick(&m);CHECK(link_state==NET_L_UP && net_link_held() && !active && m.mp_net.lost && m.mp_net.ind.state==NET_IND_LOST);
    link_state=NET_L_DOWN;tick(&m);
    CHECK(!active && m.mp_net.lost && m.mp_net.ind.state==NET_IND_LOST && m.mp_net.status==NET_PLAY_LOST);
    tick(&m);tick(&m);CHECK(m.mp_net.lost && m.mp_net.ind.state==NET_IND_LOST);   /* kept while nothing connects */
    link_state=NET_L_STARTING;tick(&m);link_state=NET_L_FAILED;tick(&m);link_state=NET_L_DOWN;tick(&m);
    CHECK(m.mp_net.lost && m.mp_net.ind.state==NET_IND_LOST);                      /* a failed dial is not a connect */
    link_state=NET_L_STARTING;tick(&m);CHECK(m.mp_net.lost);
    link_state=NET_L_UP;tick(&m);
    CHECK(!m.mp_net.lost && m.mp_net.ind.state!=NET_IND_LOST && m.mp_net.status!=NET_PLAY_LOST && !m.mp_net.reason && !m.mp_net.error);
    tick(&m);CHECK(!m.mp_net.lost && m.mp_net.ind.state!=NET_IND_LOST);
    link_state=NET_L_DOWN;tick(&m);CHECK(!m.mp_net.lost && m.mp_net.ind.state!=NET_IND_LOST);   /* an orderly close after it: not LOST */
    CHECK(menu_net_crossplay(&m,0)==0);
    /* F-XP-POSTGAME-EXIT in the plain menu_net view (CROSSPLAY off, the page is not the native one): a lost session on the held link keeps the dot
     * CONNECTION LOST there too (menu_net.c held_view sets it; the plain view's own indicator is net_play's, NONE with no session). */
    setup(&m);data_ticks=0;CHECK(menu_net_join(&m)==0);tick(&m);tick(&m);tick(&m);
    fail_transport=1;tick(&m);fail_transport=0;tick(&m);
    CHECK(!active && m.mp_net.lost && m.mp_net.ind.state==NET_IND_LOST);
    m.mp_native=0;tick(&m);tick(&m);
    CHECK(!m.mp_native && link_state==NET_L_UP && m.mp_net.lost && m.mp_net.ind.state==NET_IND_LOST);
    finish(&m);
    CHECK(!forbidden && loans==releases && reaps==loans);
    printf("opence_lobby: %d failures, %d checks; context=%zu menu=%zu loan=%zu\n",failures,checks,sizeof(opence_lobby_t),sizeof(menu_t),sizeof arena);
    free(initial_wire);free(players_wire);return failures!=0;
}

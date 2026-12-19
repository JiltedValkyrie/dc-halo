/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Real POC lobby over synthetic link, worker and transport: the host's settings name the map,
 * the content check runs for THAT map after the link, a custom map starts no disc read. */
#include <stdio.h>
#include <string.h>
#include "net/opence_lobby.h"
#include "net/xp_route.h"
#include "mp_data.h"
#include "net.h"
#define CHECK(c) do {checks++;if(!(c)){failures++;printf("FAIL %d: %s\n",__LINE__,#c);}}while(0)
static int checks,failures,opens,link_state=NET_L_DOWN,job=-1,job_ticks,job_fail,cancelled,polls,begun;
static opence_verified_content_t *job_out;
static const char *host_map;
static int precache_ok;static unsigned precache_calls,precache_reqs,precache_rev;   /* T2: the content check's answer, calls and the revision asked; PRECACHE packets sent */
int net_link_state(void){return link_state;}
static int closes;
void net_link_close(void){closes++;link_state=NET_L_DOWN;}
int net_link_open(uint16_t p,const net_static_t *s){(void)p;(void)s;opens++;link_state=NET_L_UP;return 0;}

int net_link_error(void){return 0;}
int net_link_type(void){return NET_LINK_BBA;}
int net_link_w5500(void){return 0;}
int net_link_ether(void) { return 0; }
static uint32_t now_ms=1000;
uint32_t net_link_ms(void){return now_ms;}
int mp_data_begin_native(int map,opence_verified_content_t *out){CHECK(job<0);job=map;job_out=out;begun++;job_ticks=2;memset(out,0,sizeof *out);return 0;}
int mp_data_poll_native(int *error){
    CHECK(job>=0);if(job_ticks-->0)return 0;
    job=-1;*error=job_fail||cancelled;if(*error)return -1;
    job_out->view.tags=1;job_out->view.bytes=140;job_out->view.crc=5;return 1;
}
void mp_data_cancel(void){cancelled=1;}
const opence_transport_io_t *opence_transport_socket_io(void){return NULL;}
int xp_route_start(const char *i){(void)i;return -1;}
static int route_state_now;
int xp_route_state(void){return route_state_now;}
unsigned xp_route_failure(void){return 0;}
void xp_route_stop(void){}
static int route_busy;
int xp_route_drained(void){return !route_busy;}
const opence_transport_io_t *xp_route_io(void){return NULL;}
int opence_transport_init(opence_transport_t *t,opence_session_t *s,const opence_transport_io_t *io,void *c,const char *a,const char *b,void *u,size_t n){
    (void)io;(void)c;(void)a;(void)b;(void)u;(void)n;memset(t,0,sizeof *t);t->session=s;return 1;}
static int tclose,leave_pending,leave_stuck,leave_calls;   /* D1: the leave (packet 18) takes leave_pending polls to write, or never finishes (leave_stuck) */
void opence_transport_close(opence_transport_t *t){(void)t;++tclose;}
int opence_transport_leave(opence_transport_t *t){(void)t;++leave_calls;if(leave_stuck)return 0;if(leave_pending>0){--leave_pending;return 0;}return 1;}
int opence_transport_start(opence_transport_t *t,uint32_t ip,uint16_t port,uint16_t local,const uint8_t nonce[8],uint32_t generation){
    (void)ip;(void)port;(void)local;(void)nonce;t->connection_generation=generation;return 1;}
int opence_transport_request(opence_transport_t *t,unsigned req){if(req==OPENCE_REQUEST_PLAYER)t->session->player_requested=1;if(req==OPENCE_REQUEST_PRECACHE)++precache_reqs;return 1;}
static opence_transport_callback_t event_callback;
static void *event_context;
static unsigned postgame_calls;
static int poll_fail,poll_fail_session,poll_closed;   /* transport ends as the real one does (failed(): error, session_error, session closed) */
int opence_transport_poll(opence_transport_t *t,opence_transport_callback_t fn,void *ctx){
    event_callback=fn;event_context=ctx;
    (void)fn;(void)ctx;opence_session_t *s=t->session;polls++;
    if(poll_fail){t->error=(uint8_t)poll_fail;t->session_error=(uint8_t)poll_fail_session;t->phase=OPENCE_TRANSPORT_FAILED;s->phase=OPENCE_CLOSED;return -1;}
    if(poll_closed){t->phase=OPENCE_TRANSPORT_CLOSED;s->phase=OPENCE_CLOSED;return 1;}   /* the host's graceful exit (packet 9): EVENT_CLOSED */
    if(polls>=2 && !s->settings_valid){
        s->phase=OPENCE_LOBBY;s->revision=1;s->machine=1;s->settings_valid=1;s->settings_bytes=OPENCE_SESSION_SETTINGS_BYTES;s->player_count=2;
        strcpy((char *)s->settings.map_rules+4,host_map);
    }
    return 0;
}
int opence_session_precache_complete(opence_session_t *s,uint32_t r,unsigned c){
    (void)c;++precache_calls;precache_rev=r;
    if(!precache_ok)return 0;
    if(s->phase==OPENCE_LOADING && s->late_begin)s->precached=1;   /* as opence_session.c: a late begin sends no PRECACHE, the check itself marks it */
    return 1;
}
int opence_session_load_complete(opence_session_t *s,uint32_t r){(void)s;(void)r;return 0;}
int opence_transport_reliable(opence_transport_t *t,const void *b,size_t n){(void)t;(void)b;return (int)n;}
int opence_world_take(opence_world_t *w,const void *f,size_t n,enum opence_dist_transport d){(void)w;(void)f;(void)n;(void)d;return 0;}
int opence_world_take_postgame(opence_world_t *w,const void *f,size_t n,enum opence_dist_transport d){
    (void)w;(void)f;(void)n;(void)d;postgame_calls++;return 1;}
void opence_clock_start(opence_clock_t *c){(void)c;}
int opence_clock_decode(opence_clock_update_t *u,const uint8_t *f,size_t n){(void)u;(void)f;(void)n;return 0;}
opence_clock_decision_t opence_clock_observe(opence_clock_t *c,uint32_t t,const opence_clock_update_t *u,uint32_t *x){(void)c;(void)t;(void)u;(void)x;return (opence_clock_decision_t)0;}
opence_clock_decision_t opence_tick_observe(opence_tick_t *s,const opence_clock_update_t *u){(void)s;(void)u;return (opence_clock_decision_t)0;}
void opence_tick_init(opence_tick_t *s){(void)s;}
int opence_tick_start(opence_tick_t *s,uint32_t a,uint32_t b,uint32_t c){(void)s;(void)a;(void)b;(void)c;return 0;}
int opence_tick_bind(opence_tick_t *s,const opence_player_state_t *p){(void)s;(void)p;return 0;}
size_t opence_dist_frame(void *b,size_t c,uint8_t k,uint8_t n,int32_t t,const void *p,size_t m,enum opence_dist_transport x,enum opence_dist_direction y){
    (void)b;(void)c;(void)k;(void)n;(void)t;(void)p;(void)m;(void)x;(void)y;return 0;}
static opence_lobby_t l;
static void run(const char *map){
    memset(&l,0,sizeof l);host_map=map;polls=begun=0;job=-1;link_state=NET_L_DOWN;cancelled=job_fail=0;
    CHECK(opence_lobby_begin(&l,"DCE",0x0a000001u,5150,7)==0);
    CHECK(l.phase==OPENCE_LOBBY_LINK && l.map==-1 && !l.data_pending && job<0);
}
/* Host packet 21 (ADD_PLAYER_INGAME): the 32-byte network_player is queued for the level (slot, machine, team, name). */
static void joined_queue(void){
    static opence_lobby_t q; memset(&q,0,sizeof q);
    uint8_t f[36]={0}; f[0]=0x02;f[1]=0x4c;f[2]=1;f[35]=21;
    f[3+1]='B';f[3+3]='O';f[3+5]='T';f[3+7]='9';f[3+28]=3;f[3+30]=1;f[3+31]=5;   /* the name big-endian, as the host sends it (Flycast 11-10) */
    CHECK(opence_lobby_queue_joined(&q,f,sizeof f)==1 && q.joined_count==1);
    CHECK(q.joined[0].slot==5 && q.joined[0].machine==3 && q.joined[0].team==1 && q.joined[0].name[0]=='B' && q.joined[0].name[1]==0 && q.joined[0].name[6]=='9');
    CHECK(opence_lobby_queue_joined(&q,f,35)==0 && q.joined_count==1 && q.joined_dropped==1);   /* not a network_player */
    f[3+31]=200; CHECK(opence_lobby_queue_joined(&q,f,sizeof f)==0 && q.joined_count==1);        /* no such slot */
    f[3+31]=6; for(int k=0;k<3;k++) CHECK(opence_lobby_queue_joined(&q,f,sizeof f)==1);
    CHECK(opence_lobby_queue_joined(&q,f,sizeof f)==0 && q.joined_count==4);                       /* queue full until the level drains it */
}
int main(void){
    joined_queue();
    run("levels\\test\\hangemhigh\\hangemhigh");
    CHECK(opens==1); /* link first: no map is known before the host's settings */
    for(int i=0;i<3 && !l.data_pending;i++)opence_lobby_poll(&l);
    CHECK(l.data_pending && job==5 && l.map==5 && !l.verified && begun==1);
    while(l.data_pending)opence_lobby_poll(&l);
    opence_lobby_poll(&l);
    CHECK(l.verified && l.map==5 && begun==1 && l.session.player_requested);
    CHECK(-(int)l.profile_result==OPENCE_CONTENT_BAD_RULES); /* zero rules: refused, not guessed */

    run("levels\\test\\carousel\\carousel");
    for(int i=0;i<3 && !l.data_pending;i++)opence_lobby_poll(&l);
    CHECK(job==7 && l.map==7);while(l.data_pending)opence_lobby_poll(&l);

    run("custom_maps\\deathisland\\deathisland");
    for(int i=0;i<6;i++)opence_lobby_poll(&l);
    CHECK(!begun && job<0 && !l.verified && l.map==-1 && !l.probe_valid);
    CHECK(-(int)l.profile_result==OPENCE_CONTENT_BAD_MAP);

    run("levels\\test\\wizard\\wizard");job_fail=1;
    for(int i=0;i<8;i++)opence_lobby_poll(&l);
    CHECK(l.failure==OPENCE_LOBBY_DATA && !l.verified && !l.probe_valid);

    run("levels\\test\\longest\\longest");
    for(int i=0;i<3 && !l.data_pending;i++)opence_lobby_poll(&l);
    CHECK(l.data_pending);opence_lobby_end(&l);CHECK(cancelled && l.phase==OPENCE_LOBBY_CLOSING);
    for(int i=0;i<8;i++)opence_lobby_poll(&l);
    CHECK(l.phase==OPENCE_LOBBY_CLOSED && !l.verified);
    /* A loaded match survives a roster change: the live settings no longer match the load ticket, the match goes on. Before the world, they must match. */
    run("levels\\test\\hangemhigh\\hangemhigh");
    for(int i=0;i<3 && !l.data_pending;i++)opence_lobby_poll(&l);
    while(l.data_pending)opence_lobby_poll(&l);
    opence_lobby_poll(&l);
    l.probe_taken=1;l.probe_valid=1;l.verified=1;l.failure=0;l.phase=OPENCE_LOBBY_SESSION;l.transport.connection_generation=l.generation;
    CHECK(!opence_lobby_probe_current(&l));
    static opence_world_t world;memset(&world,0,sizeof world);l.world=&world;
    CHECK(!opence_lobby_probe_current(&l));
    world.active=1;CHECK(opence_lobby_probe_current(&l));
    l.session.player_count=1;++l.session.revision;CHECK(opence_lobby_probe_current(&l));
    l.transport.connection_generation++;CHECK(!opence_lobby_probe_current(&l));l.transport.connection_generation--;
    l.failure=OPENCE_LOBBY_DATA;CHECK(!opence_lobby_probe_current(&l));l.failure=0;
    world.ticket=l.probe_ticket;l.session.phase=OPENCE_LOADED;
    /* In-game roster packets leave the match running (v42 server 11-09: the DC's DISCONNECT made this client leave in the same second):
     * REMOVE_PLAYER_INGAME (22) and ADD_PLAYER_INGAME (21), as a stock client keeps its game. */
    for(unsigned k=22;k>=21;k--){
        opence_session_event_t roster={.kind=OPENCE_EVENT_PACKET,.packet_kind=k};
        event_callback(event_context,OPENCE_TRANSPORT_TCP,&roster);
        CHECK(!l.failure && !l.finished && opence_lobby_probe_current(&l) && l.phase==OPENCE_LOBBY_SESSION);
    }
    /* Late scores after GAME_OVER drain, but no next-round scores leak in. */
    opence_session_event_t ev={.kind=OPENCE_EVENT_PACKET,.packet_kind=23};
    event_callback(event_context,OPENCE_TRANSPORT_TCP,&ev);CHECK(l.finished==1);
    ev.kind=OPENCE_EVENT_DISTRIBUTED;
    event_callback(event_context,OPENCE_TRANSPORT_TCP,&ev);CHECK(postgame_calls==1);
    ++l.transport.connection_generation;
    event_callback(event_context,OPENCE_TRANSPORT_TCP,&ev);CHECK(postgame_calls==1);
    --l.transport.connection_generation;++world.ticket.generation;
    event_callback(event_context,OPENCE_TRANSPORT_TCP,&ev);CHECK(postgame_calls==1);
    --world.ticket.generation;
    ev.kind=OPENCE_EVENT_PACKET;ev.packet_kind=30;
    event_callback(event_context,OPENCE_TRANSPORT_TCP,&ev);CHECK(l.finished==2);
    ev.kind=OPENCE_EVENT_DISTRIBUTED;
    event_callback(event_context,OPENCE_TRANSPORT_TCP,&ev);CHECK(postgame_calls==1);
    ev.kind=OPENCE_EVENT_PACKET;ev.packet_kind=23;
    event_callback(event_context,OPENCE_TRANSPORT_TCP,&ev);CHECK(l.finished==2);
    l.finished=1;ev.kind=OPENCE_EVENT_SETTINGS;
    event_callback(event_context,OPENCE_TRANSPORT_TCP,&ev);CHECK(l.finished==2);
    ev.kind=OPENCE_EVENT_DISTRIBUTED;
    event_callback(event_context,OPENCE_TRANSPORT_TCP,&ev);CHECK(postgame_calls==1);
    l.finished=0;world.active=0;CHECK(!opence_lobby_probe_current(&l));
    l.world=NULL;l.probe_taken=0;

    /* DISCONNECT: a route worker that never ends does not keep the link up past NET_CLOSE_WAIT_MS. */
    run("levels\\test\\hangemhigh\\hangemhigh");
    l.route_invite="x";l.phase=OPENCE_LOBBY_SESSION;link_state=NET_L_UP;route_busy=1;closes=0;now_ms=5000;
    opence_lobby_end(&l);CHECK(l.phase==OPENCE_LOBBY_CLOSING);
    opence_lobby_poll(&l);CHECK(!closes && l.phase==OPENCE_LOBBY_CLOSING);
    now_ms+=7999;opence_lobby_poll(&l);CHECK(!closes);
    now_ms+=1;opence_lobby_poll(&l);CHECK(closes==1);
    opence_lobby_poll(&l);CHECK(l.phase==OPENCE_LOBBY_CLOSED);
    route_busy=0;run("levels\\test\\hangemhigh\\hangemhigh");l.route_invite="x";l.phase=OPENCE_LOBBY_SESSION;link_state=NET_L_UP;closes=0;
    opence_lobby_end(&l);opence_lobby_poll(&l);CHECK(closes==1);   /* a route that has ended: no wait */

    /* D1/O4 on the POC body (the one a crossplay image runs): the stream and the link close only after the leave says done ... */
    run("levels\\test\\hangemhigh\\hangemhigh");
    l.phase=OPENCE_LOBBY_SESSION;link_state=NET_L_UP;closes=tclose=leave_calls=0;leave_pending=3;now_ms=9000;
    opence_lobby_end(&l);CHECK(l.phase==OPENCE_LOBBY_CLOSING && !tclose && !closes && leave_calls==1);
    for(unsigned i=0;i<2;i++){now_ms+=33;opence_lobby_poll(&l);CHECK(!tclose && !closes);}
    now_ms+=33;opence_lobby_poll(&l);CHECK(tclose==1 && closes==1);
    /* ... and a leave that never finishes is cut at OPENCE_LEAVE_WAIT_MS (1000 ms): the stream and the link close, the leave is not asked again */
    run("levels\\test\\hangemhigh\\hangemhigh");
    l.phase=OPENCE_LOBBY_SESSION;link_state=NET_L_UP;closes=tclose=leave_calls=0;leave_stuck=1;now_ms=20000;
    opence_lobby_end(&l);CHECK(!tclose && !closes);
    now_ms+=999;opence_lobby_poll(&l);CHECK(!tclose && !closes);
    now_ms+=1;opence_lobby_poll(&l);CHECK(tclose==1 && closes==1);
    { const int calls=leave_calls;opence_lobby_poll(&l);now_ms+=500;opence_lobby_poll(&l);CHECK(leave_calls==calls && tclose==1); }
    leave_stuck=0;leave_pending=0;

    /* T2 (F-MP-LOBBY-C8-TEST): the late begin on the POC body's probe_poll (the body a crossplay image runs; the probe lobby test builds the legacy one). The host's
     * game already runs (BEGIN before this console precached): the content check completes in LOADING (opence_session_precache_complete marks precached), and no
     * PRECACHE goes out. In the lobby the same check ends in one PRECACHE; outside a late begin nothing is asked. */
    {   static opence_world_t w2;
        run("levels\\test\\hangemhigh\\hangemhigh");
        for(int k=0;k<3 && !l.data_pending;k++)opence_lobby_poll(&l);
        while(l.data_pending)opence_lobby_poll(&l);
        opence_lobby_poll(&l);
        CHECK(l.phase==OPENCE_LOBBY_SESSION && !l.failure && l.verified);
        memset(&w2,0,sizeof w2);w2.active=1;l.world=&w2;l.probe_taken=1;l.probe_valid=1;   /* the ticket stage is done: the world borrowed, as the probe test above */
        l.session.revision=1;l.probe_ticket.revision=1;w2.ticket=l.probe_ticket;l.session.loaded_revision=0;precache_ok=1;
        l.session.phase=OPENCE_LOADING;l.session.late_begin=1;l.session.precached=0;precache_calls=precache_reqs=0;
        opence_lobby_poll(&l);
        CHECK(precache_calls==1 && precache_rev==1 && l.session.precached && !precache_reqs && !l.failure);   /* late: completed in LOADING, no PRECACHE */
        precache_calls=0;opence_lobby_poll(&l);
        CHECK(!precache_calls && !precache_reqs);   /* already precached: not asked again */
        l.session.precached=0;precache_ok=0;
        opence_lobby_poll(&l);
        CHECK(precache_calls==1 && !l.session.precached && !precache_reqs);   /* the check not ready yet: waits, sends nothing */
        l.session.late_begin=0;precache_calls=0;
        opence_lobby_poll(&l);
        CHECK(!precache_calls && !precache_reqs);   /* LOADING without a late begin: the lobby's PRECACHE time is past */
        l.session.phase=OPENCE_LOBBY;l.session.late_begin=0;l.session.precached=0;precache_ok=1;
        opence_lobby_poll(&l);
        CHECK(precache_calls==1 && precache_reqs==1 && !l.failure);   /* the lobby: one PRECACHE */
        l.world=NULL;l.probe_taken=0;precache_ok=0;
    }

    /* F-XP-POSTGAME-EXIT (hardware 11-09, official TEST 2, modem): the report is up and the server starts its next game; this client refuses the
     * next round's settings (opence_session.c settings_fragment: STATE) and the transport ends SESSION. The match was decided, so the lobby closes
     * in order with no failure and the menus show no CONNECTION LOST. In play, and for the link, the tunnel, a silent host or a bad frame, the
     * same ends stay failures (CONNECTION LOST). */
    static const struct { int finished, fail, session_error, closed, link, route_lost; unsigned failure; } ends[] = {
        {1, OPENCE_TRANSPORT_SESSION, OPENCE_ERROR_STATE, 0, NET_L_UP, 0, 0},                        /* the next game's settings: the hardware case */
        {2, OPENCE_TRANSPORT_SESSION, OPENCE_ERROR_STATE, 0, NET_L_UP, 0, 0},                        /* after SWITCH_TO_PREGAME sealed the report */
        {2, OPENCE_TRANSPORT_PEER_CLOSED, 0, 0, NET_L_UP, 0, 0},                                      /* the host closed its game connection */
        {1, 0, 0, 1, NET_L_UP, 0, 0},                                                                 /* the host's graceful exit (packet 9) */
        {0, OPENCE_TRANSPORT_SESSION, OPENCE_ERROR_STATE, 0, NET_L_UP, 0, OPENCE_LOBBY_TRANSPORT},    /* in play: still a failure */
        {1, OPENCE_TRANSPORT_SESSION, OPENCE_ERROR_CODEC, 0, NET_L_UP, 0, OPENCE_LOBBY_TRANSPORT},    /* a bad frame is not the next game */
        {1, OPENCE_TRANSPORT_TIMEOUT, 0, 0, NET_L_UP, 0, OPENCE_LOBBY_TRANSPORT},                     /* a host gone silent */
        {1, 0, 0, 0, NET_L_FAILED, 0, OPENCE_LOBBY_NETWORK},                                          /* the line dropped on the report */
        {1, 0, 0, 0, NET_L_UP, 1, OPENCE_LOBBY_TRANSPORT},                                            /* the tunnel lost on the report */
    };
    for (unsigned i = 0; i < sizeof ends / sizeof ends[0]; i++) {
        run("levels\\test\\hangemhigh\\hangemhigh");
        for(int k=0;k<3 && !l.data_pending;k++)opence_lobby_poll(&l);
        while(l.data_pending)opence_lobby_poll(&l);
        opence_lobby_poll(&l);
        CHECK(l.phase==OPENCE_LOBBY_SESSION && !l.failure);
        l.route_invite="x";route_state_now=ends[i].route_lost?XP_FAILED:XP_CONNECTED;
        l.finished=(uint8_t)ends[i].finished;poll_fail=ends[i].fail;poll_fail_session=ends[i].session_error;poll_closed=ends[i].closed;link_state=ends[i].link;
        closes=0;opence_lobby_poll(&l);poll_fail=poll_closed=0;
        CHECK(l.phase==OPENCE_LOBBY_CLOSING && l.failure==ends[i].failure);
        for(int k=0;k<4 && l.phase!=OPENCE_LOBBY_CLOSED;k++)opence_lobby_poll(&l);
        CHECK(l.phase==OPENCE_LOBBY_CLOSED && closes==1 && l.failure==ends[i].failure);   /* the tunnel stops and the link closes either way */
        if (l.failure!=ends[i].failure) printf("  end %u: failure %u, want %u\n",i,l.failure,ends[i].failure);
    }
    route_state_now=0;link_state=NET_L_DOWN;
    printf("opence_lobby_map: %d failures, %d checks\n",failures,checks);
    return failures!=0;
}

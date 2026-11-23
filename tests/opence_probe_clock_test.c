/* Synthetic host bytes traverse production session_feed -> lobby callback.
 * Transport/loader boundaries are manufactured; this is NOT live networking. */
#define opence_transport_poll fixture_transport_poll
#define OPENCE_PROBE_TEST 1
#define main admission_fixture_main
#include "opence_lobby_test.c"
#undef main
#undef opence_transport_poll
extern opence_lobby_t *mp_net_native_probe_take(void);
extern void mp_net_native_probe_finish(opence_lobby_t *);
static void joined(menu_t *m) {
    setup(m);CHECK(menu_net_join(m)==0);
    while(data_job)tick(m);
    link_state=NET_L_UP;
    for(unsigned i=0;i<8;i++)tick(m);
    CHECK(arena.native.probe_valid && menu_net_load_ready());
    CHECK(arena.native.session.phase==OPENCE_LOADING);
}

static uint8_t clock_wire[17];
static unsigned queued_clock, clock_medium=OPENCE_TRANSPORT_TCP;
static void put32(uint8_t *p,uint32_t v) {
    p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;
}
static void packet(uint32_t update,uint32_t time) {
    memset(clock_wire,0,sizeof clock_wire);clock_wire[0]=1;clock_wire[1]=0x1c;clock_wire[2]=1;
    put32(clock_wire+3,update);put32(clock_wire+11,time);clock_wire[16]=20;queued_clock=1;
}
int opence_transport_poll(opence_transport_t *t,opence_transport_callback_t fn,void *ctx) {
    int result=fixture_transport_poll(t,fn,ctx);
    if (queued_clock) {
        queued_clock=0;size_t used=0;opence_session_event_t e;
        CHECK(opence_session_feed(t->session,clock_wire,sizeof clock_wire,&used,&e)==1);
        CHECK(used==sizeof clock_wire && e.kind==OPENCE_EVENT_PACKET && e.packet_kind==20);
        CHECK(e.frame==t->session->frame && e.size==17);
        fn(ctx,clock_medium,&e);
        /* Next feed invalidates borrowed frame. No saved scalar may alias it. */
        memset(t->session->frame,0xa5,sizeof t->session->frame);
        memset(clock_wire,0x5a,sizeof clock_wire);
    }
    return result;
}
static opence_lobby_t *loaded(menu_t *m,opence_world_t *w) {
    joined(m);opence_lobby_t *l=mp_net_native_probe_take();CHECK(l);
    memset(w,0,sizeof *w);w->active=1;w->ticket=l->probe_ticket;
    CHECK(!opence_lobby_probe_loaded(l,w,-1));
    CHECK(!opence_lobby_probe_loaded(l,w,OPENCE_CLOCK_MAX_TIME+1));
    CHECK(opence_lobby_probe_loaded(l,w,37));
    CHECK(!opence_lobby_probe_loaded(l,w,37));
    return l;
}
static void leave(menu_t *m,opence_lobby_t *l) {
    mp_net_native_probe_finish(l);CHECK(!l->world && !l->probe_clock.gate.active);
    tick(m);   /* the frame after the probe lets go: the lobby ends with its link held, its arena back */
    finish(m);
}
int main(int argc,char **argv) {
    if(argc!=3)return 2;
    initial_wire=readfile(argv[1],&initial_size);players_wire=readfile(argv[2],&players_size);
    if(!initial_wire||!players_wire)return 2;
    menu_t m;opence_world_t w;
    block_loaded=1;opence_lobby_t *l=loaded(&m,&w);
    CHECK(!opence_lobby_probe_clock(l));
    packet(9,100);opence_lobby_poll(l); /* before completed CLIENT_LOADED */
    CHECK(!l->probe_clock.gate.active && !l->probe_clock.seen);
    block_loaded=0;opence_lobby_poll(l);
    const opence_probe_clock_t *c=opence_lobby_probe_clock(l);
    CHECK(c && !c->seen && opence_clock_held(&c->gate));
    packet(10,UINT32_MAX);opence_lobby_poll(l);
    CHECK(c->seen && !c->time_valid && c->host.game_time==-1 && c->gate.next_update_number==11);
    CHECK(opence_clock_held(&c->gate) && !c->correction_required);
    packet(11,0x40000000);opence_lobby_poll(l);
    CHECK(!c->time_valid && opence_clock_held(&c->gate));
    packet(12,37);opence_lobby_poll(l);
    CHECK(c->time_valid && !opence_clock_held(&c->gate));
    CHECK(c->host.update_number==12 && c->host.game_time==37 && !c->correction_required);
    CHECK(c->decision==OPENCE_CLOCK_UNCHANGED && l->probe_tick==37);
    packet(12,67);opence_lobby_poll(l); /* exact30 unchanged, duplicate update accepted */
    CHECK(c->decision==OPENCE_CLOCK_UNCHANGED && c->host.game_time==67);
    packet(3,68);opence_lobby_poll(l); /* old update, >30 forward request */
    CHECK(c->gate.next_update_number==4 && c->decision==OPENCE_CLOCK_CORRECT);
    CHECK(c->correction_required && c->correction_target==68 && l->probe_tick==37);
    packet(UINT32_MAX,36);opence_lobby_poll(l);
    CHECK(c->gate.next_update_number==0 && c->host.game_time==36);
    CHECK(c->decision==OPENCE_CLOCK_UNCHANGED && c->correction_required && c->correction_target==68);
    packet(0,UINT32_MAX);opence_lobby_poll(l);
    CHECK(!c->time_valid && !opence_clock_held(&c->gate) && c->gate.next_update_number==1);
    CHECK(l->probe_tick==37 && !w.players.player[0].valid); /* no tick/pose manufactured */
    opence_lobby_probe_detach(l);CHECK(!opence_lobby_probe_clock(l) && !c->seen && !c->gate.active);
    packet(99,999);opence_lobby_poll(l);CHECK(!c->seen);leave(&m,l);

    /* First valid host observation requests forward bootstrap without applying. */
    l=loaded(&m,&w);opence_lobby_poll(l);packet(1,100);opence_lobby_poll(l);
    c=opence_lobby_probe_clock(l);CHECK(c && c->correction_target==100 && c->correction_required);
    CHECK(!opence_clock_held(&c->gate) && l->probe_tick==37);
    packet(2,101);clock_wire[15]=1;opence_lobby_poll(l); /* malformed exact packet20 */
    CHECK(l->failure==OPENCE_LOBBY_DATA && !opence_lobby_probe_clock(l) && !l->probe_clock.seen);
    leave(&m,l);

    l=loaded(&m,&w);opence_lobby_poll(l);++l->transport.connection_generation;
    packet(4,400);opence_lobby_poll(l);
    CHECK(l->failure==OPENCE_LOBBY_DATA && !l->probe_clock.seen);leave(&m,l);

    l=loaded(&m,&w);opence_lobby_poll(l);++w.ticket.generation;
    packet(5,500);opence_lobby_poll(l);
    CHECK(!opence_lobby_probe_clock(l) && !l->probe_clock.seen);leave(&m,l);

    l=loaded(&m,&w);opence_lobby_poll(l);++l->session.revision;
    packet(6,600);opence_lobby_poll(l);
    CHECK(!l->failure && l->probe_clock.seen && l->probe_clock.host.update_number==6);leave(&m,l); /* loaded roster change stays in the match */

    l=loaded(&m,&w);opence_lobby_poll(l);clock_medium=OPENCE_TRANSPORT_UDP;
    packet(7,700);opence_lobby_poll(l);
    CHECK(l->failure==OPENCE_LOBBY_DATA && !l->probe_clock.seen);leave(&m,l);
    CHECK(loans==releases && !active && !forbidden);
    printf("opence_probe_clock: %d failures, %d checks; frozen tick37\n",failures,checks);
    free(initial_wire);free(players_wire);return failures!=0;
}

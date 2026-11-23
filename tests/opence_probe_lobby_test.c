/* Actual probe controller over the admission fixture's synthetic worker/link.
 * The loaded world below is a loader attestation seam, NOT gameplay evidence. */
#define OPENCE_PROBE_TEST 1
#define main admission_fixture_main
#include "opence_lobby_test.c"
#undef main
extern opence_lobby_t *mp_net_native_probe_take(void);
extern void mp_net_native_probe_finish(opence_lobby_t *);

static void joined(menu_t *m) {
    setup(m);CHECK(menu_net_join(m)==0);
    CHECK(data_job && !menu_net_load_ready());
    while(data_job)tick(m);
    link_state=NET_L_UP;
    for(unsigned i=0;i<8;i++)tick(m);
    CHECK(arena.native.probe_valid && menu_net_load_ready());
    CHECK(arena.native.profile.profile==OPENCE_PROFILE_ON_FOOT);
    CHECK(arena.native.profile.missing==arena.native.profile.required);
    CHECK(arena.native.session.phase==OPENCE_LOADING);
    CHECK(!arena.native.session.loaded_revision && !arena.native.world);
}
int main(int argc,char **argv) {
    if(argc!=3)return 2;
    initial_wire=readfile(argv[1],&initial_size);players_wire=readfile(argv[2],&players_size);
    if(!initial_wire||!players_wire)return 2;
    menu_t m;joined(&m);
    opence_lobby_t *l=mp_net_native_probe_take();CHECK(l==&arena.native);
    CHECK(!mp_net_native_probe_take() && !menu_net_load_ready());
    opence_world_t world;memset(&world,0,sizeof world);
    CHECK(!opence_lobby_probe_loaded(l,&world,37));
    world.active=1;world.ticket=l->probe_ticket;
    ++world.ticket.generation;CHECK(!opence_lobby_probe_loaded(l,&world,37));
    --world.ticket.generation;block_loaded=1;block_ready=1;
    CHECK(opence_lobby_probe_loaded(l,&world,37));
    tick(&m);CHECK(l->session.phase==OPENCE_LOADING && !ready_requests);
    block_loaded=0;tick(&m);CHECK(l->session.phase==OPENCE_LOADED && !ready_requests);
    block_ready=0;tick(&m);CHECK(ready_requests==1 && ready_count==0 && ready_tick==37);
    uint32_t sent=l->probe_request_ms;now=sent+999;
    opence_lobby_poll(l);CHECK(ready_requests==1);
    now=sent+1000;opence_lobby_poll(l);CHECK(ready_requests==2 && ready_count==0 && ready_tick==37);
    CHECK(l->probe_retry_ms==2000);
    now+=1999;opence_lobby_poll(l);CHECK(ready_requests==2);
    ++now;opence_lobby_poll(l);CHECK(ready_requests==3 && l->probe_retry_ms==4000);
    world.synchronized=1;now+=5000;opence_lobby_poll(l);CHECK(ready_requests==3);
    world.synchronized=0;world.retry_objects=1;opence_lobby_poll(l);
    CHECK(ready_requests==4 && ready_count==1 && l->probe_retry_ms==4000 && !world.retry_objects);
    CHECK(!world.players.player[0].valid && !world.players.player[1].valid); /* never fake poses */
    game_packet=23;tick(&m);CHECK(l->phase==OPENCE_LOBBY_CLOSING && l->failure==OPENCE_LOBBY_DATA);
    tick(&m);link_state=NET_L_DOWN;tick(&m);
    CHECK(l->phase==OPENCE_LOBBY_CLOSED && active && l->world==&world); /* borrower outlives sockets */
    mp_net_native_probe_finish(l);CHECK(!l->world && !l->probe_taken);tick(&m);finish(&m);   /* the frame after the probe lets go: the lobby ends, its arena is back (no read of l after it) */

    /* A changed revision invalidates the consumed ticket and borrowed world. */
    joined(&m);l=mp_net_native_probe_take();CHECK(l);
    ++l->session.revision;tick(&m);tick(&m);
    CHECK(!opence_lobby_probe_current(l) && l->phase==OPENCE_LOBBY_CLOSED && link_state==NET_L_UP && net_link_held());   /* connect-first: the session ends, the held link stays up */
    mp_net_native_probe_finish(l);tick(&m);finish(&m);

    /* A loaded match survives a roster change (v42 server 11-09: the other player left and this console left with him): the host's own packets end it. */
    joined(&m);l=mp_net_native_probe_take();CHECK(l);
    memset(&world,0,sizeof world);world.active=1;world.ticket=l->probe_ticket;block_loaded=1;block_ready=1;
    CHECK(opence_lobby_probe_loaded(l,&world,37));
    l->session.player_count=1;l->session.settings.player_count=1;++l->session.revision;
    tick(&m);tick(&m);
    CHECK(opence_lobby_probe_current(l) && l->phase==OPENCE_LOBBY_SESSION && !l->failure);
    game_packet=23;tick(&m);CHECK(l->phase==OPENCE_LOBBY_CLOSING); /* legacy probe has no POC finished field */
    tick(&m);link_state=NET_L_DOWN;tick(&m);
    block_loaded=block_ready=0;mp_net_native_probe_finish(l);tick(&m);finish(&m);

    /* Cancellation before the actual loader attestation sends no CLIENT_LOADED. */
    joined(&m);l=mp_net_native_probe_take();CHECK(l && !l->session.loaded_revision);
    mp_net_native_probe_finish(l);CHECK(!l->world && !l->session.loaded_revision);tick(&m);finish(&m);
    CHECK(loans==releases && !active && !forbidden);
    printf("opence_probe_lobby: %d failures, %d checks; context=%zu world=%zu\n",failures,checks,sizeof(opence_lobby_t),sizeof(opence_world_t));
    free(initial_wire);free(players_wire);return failures!=0;
}

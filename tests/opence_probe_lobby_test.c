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
    if(argc!=4)return 2;
    initial_wire=readfile(argv[1],&initial_size);players_wire=readfile(argv[2],&players_size);lone_wire=readfile(argv[3],&lone_size);
    if(!initial_wire||!players_wire||!lone_wire)return 2;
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

    /* C10/L7 + C7: no START of our own (not after the join, not after the host re-sends its settings); START SOONER asks once a press;
     * the countdown line follows packet 7 and clears 2 s after the last one; a dedicated host shows no START SOONER; BEGIN ends the count. */
    {   hold_begin=1;const int starts=start_requests;
        setup(&m);CHECK(menu_net_join(&m)==0);while(data_job)tick(&m);link_state=NET_L_UP;
        for(unsigned i=0;i<8;i++)tick(&m);
        l=&arena.native;
        CHECK(l->session.phase==OPENCE_LOBBY && l->session.precached && start_requests==starts);
        CHECK(m.mp_net.status==NET_PLAY_JOINED && m.mp_net.can_start==3 && menu_mp_lobby_guest_rows(&m)==2);
        ++l->session.revision;l->session.precached=0;for(unsigned i=0;i<4;i++)tick(&m);   /* a changed roster: precache again, still no START */
        CHECK(l->session.precached && start_requests==starts);
        countdown_value=30;countdown_send=1;tick(&m);tick(&m);CHECK(l->session.countdown==30 && m.mp_net.starts_in==30);
        m.mp_host_row=0;tap(&m,INPUT_ACCEPT);CHECK(start_requests==starts+1 && l->session.phase==OPENCE_LOBBY);
        tap(&m,INPUT_ACCEPT);CHECK(start_requests==starts+2);   /* each press, one packet 17 */
        countdown_value=20;countdown_send=1;tick(&m);tick(&m);CHECK(m.mp_net.starts_in==20);
        now+=2100;tick(&m);CHECK(l->session.countdown==20 && !m.mp_net.starts_in);   /* the host stopped the countdown: no packet for 2 s clears it */
        countdown_value=-1;countdown_send=1;tick(&m);tick(&m);CHECK(l->session.countdown==-1 && !m.mp_net.starts_in);   /* NONE: a pause */
        countdown_value=10;countdown_send=1;tick(&m);tick(&m);CHECK(m.mp_net.starts_in==10);
        l->session.host_dedicated|=1u;tick(&m);   /* a dedicated host: its own count decides, no row */
        CHECK(!(m.mp_net.can_start&1) && menu_mp_lobby_guest_rows(&m)==1);
        CHECK(!opence_lobby_start_sooner(l) && start_requests==starts+2);
        l->session.host_dedicated&=(uint8_t)~1u;tick(&m);CHECK(m.mp_net.can_start==3);
        hold_begin=0;tick(&m);tick(&m);   /* the host begins on its own count */
        CHECK(l->session.phase==OPENCE_LOADING && l->session.countdown==-1 && !m.mp_net.starts_in);
        for(unsigned i=0;i<4;i++)tick(&m);
        CHECK(mp_net_native_probe_take()==l);
        mp_net_native_probe_finish(l);tick(&m);finish(&m);
    }

    /* C8: a scripted dedicated server (Chupathingy: its own player-less machine is the second, the roster of one is a game, F-MP-LOBBY-L4): the lone console
     * PRECACHEs with a roster of 1, never asks START, follows the host's count 5..0, begins on the host's BEGIN, answers LOADED. */
    {   dedicated_host=1;lone_roster=1;hold_begin=1;precache_requests=0;loaded_requests=0;begin_sent=0;start_requests=0;const int starts=0;   /* the hold reads the running count: restart it */
        setup(&m);CHECK(menu_net_join(&m)==0);while(data_job)tick(&m);link_state=NET_L_UP;
        for(unsigned i=0;i<8;i++)tick(&m);
        l=&arena.native;
        CHECK(l->session.phase==OPENCE_LOBBY && l->session.player_count==1 && m.mp_net.players==1 && (l->session.host_dedicated&1u));
        CHECK(l->session.precached && precache_requests==1 && precache_players==1 && start_requests==starts);   /* the 1-player PRECACHE */
        CHECK(!(m.mp_net.can_start&1) && menu_mp_lobby_guest_rows(&m)==1 && !opence_lobby_start_sooner(l) && start_requests==starts);   /* no START SOONER row, none sent */
        for(int v=5;v>=0;v--) {
            countdown_value=(int16_t)v;countdown_send=1;tick(&m);tick(&m);
            CHECK(l->session.countdown==v && m.mp_net.starts_in==(v>0?v:0) && l->session.phase==OPENCE_LOBBY);   /* 5..1 shown, 0 not */
            now+=900;
        }
        CHECK(start_requests==starts && precache_requests==1 && !begin_sent);   /* the host's count alone: nothing of ours */
        hold_begin=0;tick(&m);tick(&m);   /* the host's BEGIN */
        CHECK(begin_sent==1 && l->session.phase==OPENCE_LOADING && !l->session.late_begin && l->session.countdown==-1 && !m.mp_net.starts_in);
        for(unsigned i=0;i<4;i++)tick(&m);
        CHECK(mp_net_native_probe_take()==l);
        memset(&world,0,sizeof world);world.active=1;world.ticket=l->probe_ticket;
        CHECK(opence_lobby_probe_loaded(l,&world,37));tick(&m);
        CHECK(l->session.phase==OPENCE_LOADED && loaded_requests==1 && start_requests==starts && precache_requests==1);
        game_packet=23;tick(&m);tick(&m);link_state=NET_L_DOWN;tick(&m);   /* the host ends the game */
        mp_net_native_probe_finish(l);tick(&m);finish(&m);
        /* a late begin: the host's game is already running, BEGIN comes before this console precached: the content check completes in LOADING,
         * no PRECACHE and no START go out (opence_lobby.c probe_poll) */
        early_begin=1;hold_begin=0;begin_sent=0;precache_requests=0;
        setup(&m);CHECK(menu_net_join(&m)==0);while(data_job)tick(&m);link_state=NET_L_UP;
        for(unsigned i=0;i<8;i++)tick(&m);
        l=&arena.native;
        CHECK(begin_sent==1 && l->session.phase==OPENCE_LOADING && l->session.late_begin && l->session.player_count==1);
        /* this body is the legacy probe's (no DCE_CHUPATHINGY_POC): only the POC body's probe_poll completes the check in LOADING (opence_lobby.c, "a late begin"),
         * so `precached` is not asserted here; no PRECACHE and no START in either */
        CHECK(precache_requests==0);CHECK(start_requests==starts);
        CHECK(mp_net_native_probe_take()==l);mp_net_native_probe_finish(l);tick(&m);finish(&m);
        /* the same roster of one on a PLAYER host is not a game (nsm.c:5530: min 2): no PRECACHE, nothing to load, no START */
        early_begin=0;dedicated_host=0;hold_begin=0;begin_sent=0;precache_requests=0;
        setup(&m);CHECK(menu_net_join(&m)==0);while(data_job)tick(&m);link_state=NET_L_UP;
        for(unsigned i=0;i<12;i++)tick(&m);
        CHECK(precache_requests==0 && !menu_net_load_ready() && start_requests==starts && !begin_sent);
        finish(&m);
        dedicated_host=lone_roster=early_begin=hold_begin=0;
    }

    /* Cancellation before the actual loader attestation sends no CLIENT_LOADED. */
    joined(&m);l=mp_net_native_probe_take();CHECK(l && !l->session.loaded_revision);
    mp_net_native_probe_finish(l);CHECK(!l->world && !l->session.loaded_revision);tick(&m);finish(&m);
    CHECK(loans==releases && !active && !forbidden);
    printf("opence_probe_lobby: %d failures, %d checks; context=%zu world=%zu\n",failures,checks,sizeof(opence_lobby_t),sizeof(opence_world_t));
    free(initial_wire);free(players_wire);return failures!=0;
}

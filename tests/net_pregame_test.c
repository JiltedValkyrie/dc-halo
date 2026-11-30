/* The pregame barrier, not a game simulation or an emulator session. */
#include <stdio.h>
#include "net_pregame.h"
static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
static net_session_t host, guest;
static net_pregame_t h, g;
static uint8_t b[NET_PREGAME_BYTES];
static void reset(void) {
    net_session_init(&host, NET_ROLE_HOST, 1, 9, 0, 0, 0);
    net_session_init(&guest, NET_ROLE_GUEST, 1, 9, 1, 5150, 0);
    host.state = guest.state = NET_S_JOINED;
    host.match = guest.match = (net_match_t){1,0,0,15,77,0x1234};
    host.peer_nonce = guest.nonce;
    net_pregame_reset(&h); net_pregame_reset(&g);
    CHECK(net_pregame_bind(&h, &host)); CHECK(net_pregame_bind(&g, &guest));
}
static void transfer(net_pregame_t *from, net_session_t *fs, net_pregame_t *to, net_session_t *ts, uint32_t now) {
    CHECK(net_pregame_tick(from, fs, now, b) == NET_PREGAME_BYTES);
    CHECK(net_pregame_recv(to, ts, b, sizeof b));
}
int main(void) {
    reset();
    CHECK(!net_pregame_take_load(&h));
    net_pregame_advance(&h, NET_ROLE_HOST, 1);
    transfer(&h,&host,&g,&guest,0);
    transfer(&g,&guest,&h,&host,0);
    CHECK(h.peer_phase == NET_PRE_CHECK);
    net_pregame_advance(&g,NET_ROLE_GUEST,1);
    transfer(&g,&guest,&h,&host,1); /* state change sends immediately */
    CHECK(h.peer_phase == NET_PRE_READY); /* START is the lobby's call over every guest (mp_lobby.h) */
    h.roster = 3; h.roster_valid = 1; net_pregame_phase(&h,NET_PRE_LOAD);
    CHECK(net_pregame_tick(&h,&host,2,b)==NET_PREGAME_BYTES); /* first LOAD lost */
    CHECK(!net_pregame_tick(&h,&host,251,b));
    transfer(&h,&host,&g,&guest,252);
    net_pregame_advance(&g,NET_ROLE_GUEST,1);
    CHECK(g.phase == NET_PRE_READY && g.peer_roster == 3); /* no list yet: a guest never loads without the host's */
    g.roster = 2; g.roster_valid = 1; net_pregame_advance(&g,NET_ROLE_GUEST,1);
    CHECK(g.phase == NET_PRE_READY); /* an old list is no list */
    g.roster = 3; net_pregame_advance(&g,NET_ROLE_GUEST,1);
    CHECK(g.phase == NET_PRE_LOAD);
    CHECK(!net_pregame_loaded(&g,NET_ROLE_GUEST)); /* loader must consume LOAD */
    CHECK(net_pregame_take_load(&g) && !net_pregame_take_load(&g));
    CHECK(net_pregame_take_load(&h) && !net_pregame_take_load(&h));
    CHECK(net_pregame_loaded(&h,NET_ROLE_HOST));
    transfer(&h,&host,&g,&guest,253);
    CHECK(h.phase==NET_PRE_LOADED && g.phase==NET_PRE_LOAD); /* slow guest */
    CHECK(net_pregame_loaded(&g,NET_ROLE_GUEST));
    transfer(&g,&guest,&h,&host,254);
    CHECK(h.peer_phase==NET_PRE_LOADED && g.phase==NET_PRE_LOADED);
    net_pregame_phase(&h,NET_PRE_RUN); /* the lobby's call: every guest loaded */
    CHECK(net_pregame_tick(&h,&host,255,b)==NET_PREGAME_BYTES); /* first RUN lost */
    CHECK(!net_pregame_tick(&h,&host,504,b));
    transfer(&h,&host,&g,&guest,505);
    CHECK(g.phase==NET_PRE_RUN);
    transfer(&g,&guest,&h,&host,506);
    CHECK(!net_pregame_tick(&h,&host,1000,b)); /* host sees guest's RUN */
    CHECK(net_pregame_tick(&g,&guest,1000,b)==NET_PREGAME_BYTES);
    net_pregame_playing(&g); CHECK(!net_pregame_tick(&g,&guest,1500,b));

    /* Full-message duplicates are idempotent, including after RUN. */
    CHECK(net_pregame_recv(&h,&host,b,sizeof b)); CHECK(h.phase==NET_PRE_RUN);
    b[0]=NET_PRE_CHECK; CHECK(!net_pregame_recv(&h,&host,b,sizeof b));
    CHECK(h.phase==NET_PRE_RUN && h.peer_phase==NET_PRE_RUN);
    /* A fresh nonce resets the barrier even when transport never observed LOST. */
    host.peer_nonce++; CHECK(net_pregame_bind(&h,&host));
    CHECK(h.phase==NET_PRE_CHECK && h.peer_phase==0 && !h.load_taken);
    CHECK(!net_pregame_recv(&h,&host,b,sizeof b));

    reset(); net_pregame_advance(&g,NET_ROLE_GUEST,1);
    CHECK(net_pregame_tick(&g,&guest,0,b)==NET_PREGAME_BYTES);
    uint8_t valid[NET_PREGAME_BYTES]; memcpy(valid,b,sizeof b);
    CHECK(!net_pregame_recv(&h,&host,b,sizeof b-1));
    b[1]=2; CHECK(!net_pregame_recv(&h,&host,b,sizeof b)); memcpy(b,valid,sizeof b);
    b[3]=2; CHECK(!net_pregame_recv(&h,&host,b,sizeof b)); memcpy(b,valid,sizeof b);   /* v8: bit 0 is the toggle, every other bit refused */
    b[3]=0x81; CHECK(!net_pregame_recv(&h,&host,b,sizeof b)); memcpy(b,valid,sizeof b);
    b[3]=1; CHECK(net_pregame_recv(&h,&host,b,sizeof b) && h.peer_ready); memcpy(b,valid,sizeof b); h.peer_ready=0; h.peer_phase=0;
    b[4]^=1; CHECK(!net_pregame_recv(&h,&host,b,sizeof b)); memcpy(b,valid,sizeof b);
    b[8]^=1; CHECK(!net_pregame_recv(&h,&host,b,sizeof b)); memcpy(b,valid,sizeof b);
    b[12]^=1; CHECK(!net_pregame_recv(&h,&host,b,sizeof b)); memcpy(b,valid,sizeof b);
    b[0]=NET_PRE_LOAD; CHECK(!net_pregame_recv(&h,&host,b,sizeof b));
    b[0]=NET_PRE_RUN; CHECK(!net_pregame_recv(&g,&guest,b,sizeof b));
    b[0]=99; CHECK(!net_pregame_recv(&h,&host,b,sizeof b));
    CHECK(!h.peer_phase && !g.peer_phase);

    /* Retry time wraps without a catch-up burst. */
    reset(); CHECK(net_pregame_tick(&h,&host,UINT32_MAX-100,b)==NET_PREGAME_BYTES);
    CHECK(!net_pregame_tick(&h,&host,148,b));
    CHECK(net_pregame_tick(&h,&host,149,b)==NET_PREGAME_BYTES);
    CHECK(!net_pregame_tick(&h,&host,149,b));
    host.state=NET_S_LOST; CHECK(!net_pregame_tick(&h,&host,1000,b)); CHECK(h.phase==NET_PRE_OFF);
    host.state=NET_S_JOINED; host.proto=NET_PROTO_V2;
    CHECK(!net_pregame_bind(&h,&host)); CHECK(!net_pregame_recv(&h,&host,b,sizeof b));
    host.proto=NET_PROTO_LEGACY; CHECK(!net_pregame_bind(&h,&host));
    /* Explicit legacy modes retain their handshake sizes and reject the new
     * application kind without moving their receive window. No auto fallback. */
    for (unsigned version=NET_PROTO_LEGACY; version<=NET_PROTO_V2; version++) {
        reset();
        net_session_init(&host,NET_ROLE_HOST,1,9,0,0,0);
        net_session_init(&guest,NET_ROLE_GUEST,1,9,1,5150,0);
        CHECK(!net_session_protocol(&host,(uint8_t)version));
        CHECK(!net_session_protocol(&guest,(uint8_t)version));
        host.match=(net_match_t){1,0,0,15,77,0x1234};
        uint8_t packet[NET_MAX_PACKET],reply[NET_MAX_PACKET];
        unsigned n=net_session_hello(&guest,packet),rl,dl; int kind; const uint8_t *data;
        CHECK(n==NET_HDR_BYTES+(version==1 ? 6u : 23u));
        CHECK(packet[NET_HDR_BYTES]==version && packet[NET_HDR_BYTES+1]==1 && net_get32(packet+NET_HDR_BYTES+2)==9);
        CHECK(net_session_recv(&host,packet,n,2,5151,1,&kind,&data,&dl,reply,&rl)==NET_RX_CONTROL);
        CHECK(rl==NET_HDR_BYTES+(version==1 ? 12u : 27u));
        CHECK(net_session_recv(&guest,reply,rl,1,5150,2,&kind,&data,&dl,packet,&dl)==NET_RX_CONTROL);
        CHECK(host.state==NET_S_JOINED && guest.state==NET_S_JOINED && guest.match.map_crc==0x1234);
        CHECK(!net_session_wrap(&guest,NET_K_PREGAME,b,sizeof b,packet));
        net_session_t fake=guest; fake.proto=NET_PROTO;
        n=net_session_wrap(&fake,NET_K_PREGAME,b,sizeof b,packet);
        const uint16_t seq=host.seq_in;
        CHECK(net_session_recv(&host,packet,n,2,5151,3,&kind,&data,&dl,reply,&rl)==NET_RX_DROP);
        CHECK(host.seq_in==seq && !net_pregame_bind(&h,&host));
    }
    /* F-LOBBY16: the toggle goes after the check only, rides byte 3 and is final once LOAD is ordered. */
    reset();
    CHECK(!net_pregame_set_ready(&g,1) && !g.ready);   /* still CHECK */
    net_pregame_advance(&h,NET_ROLE_HOST,1); net_pregame_advance(&g,NET_ROLE_GUEST,1);
    CHECK(net_pregame_tick(&g,&guest,0,b)==NET_PREGAME_BYTES && b[3]==0);
    CHECK(net_pregame_set_ready(&g,1) && !net_pregame_set_ready(&g,1));
    transfer(&g,&guest,&h,&host,1);   /* sent at once */
    CHECK(b[3]==1 && h.peer_ready);
    CHECK(net_pregame_set_ready(&g,0)); transfer(&g,&guest,&h,&host,2); CHECK(!h.peer_ready);
    net_pregame_phase(&g,NET_PRE_LOAD); CHECK(!net_pregame_set_ready(&g,0));   /* after the LOAD */
    reset(); net_pregame_advance(&g,NET_ROLE_GUEST,1); net_pregame_set_ready(&g,1);
    host.peer_nonce++; guest.nonce++; net_pregame_bind(&h,&host); net_pregame_bind(&g,&guest);
    CHECK(!g.ready && !h.peer_ready);   /* a new session / new rules (a new seed or nonce) clears it */
    reset(); net_pregame_advance(&g,NET_ROLE_GUEST,1); net_pregame_set_ready(&g,1);
    CHECK(net_pregame_tick(&g,&guest,0,b)==NET_PREGAME_BYTES); b[0]=NET_PRE_CHECK; b[3]=1; net_pregame_recv(&h,&host,b,sizeof b); CHECK(!h.peer_ready);   /* a toggle with no check behind it counts for nothing */
    CHECK(sizeof(net_pregame_t)==24);
    printf("net_pregame: %d failures\n",failures);
    return failures != 0;
}

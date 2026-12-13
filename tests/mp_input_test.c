/* Production input sender/receiver with a copied-datagram transport boundary.
 * Synthetic controls/tags; not an emulator, game loop or prediction proof. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mp_input.h"
#include "mp_prediction.h"
#include "mp_prediction_host.h"
#include "mp_damage.h"
#include "elevator.h"
#include "mp_net.h"
#include "mp_motion.h"
#include "mp_weapon.h"
#include "mp_nav.h"
#include "mp_level.h"
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c); exit(1); } } while(0)
static struct { uint32_t tick; gameplay_player_t player; float player_pos[3], player_vel[3]; } gameplay;
static float yaw,pitch;
static uint8_t crouch_latched;
static int player_grounded,player_vehicle=-1,vehicle_horn_want;
static elevator_rider_t player_lift={-1,0};
static int mp_mode,mp_leave,run_state=1,accepts,send_fail;
static uint32_t mp_carry_latch;   /* level.c: nothing carried in this test */
#define MP_CARRYING() 0
static struct { int offer; } mp_gate;   /* level.c: no keypad on offer in this test */
static unsigned sends,packet_len;
static uint8_t packet[NET_MAX_PAYLOAD];
static wpn_def_t defs[WPN_TYPES];
const wpn_def_t *weapon_def(unsigned kind) { CHECK(kind<WPN_TYPES); return &defs[kind]; }
int mp_net_match_state(const mp_net_ticket_t *t) { return t->nonce[1]==7 ? run_state : -1; }
int mp_net_playing(const mp_net_ticket_t *t,unsigned slot) { (void)slot; CHECK(mp_net_match_state(t)==1); accepts++; return 1; }
int mp_net_from(const mp_net_ticket_t *t) { (void)t; return 1; }
unsigned mp_net_send(const mp_net_ticket_t *t,unsigned slot,int kind,const void *data,unsigned len) {
    (void)slot; CHECK(t->role==NET_ROLE_GUEST && kind==NET_K_INPUT && len==MP_INPUT_BYTES);
    CHECK(mp_net_match_state(t)==1); sends++; packet_len=len; memcpy(packet,data,len);
    return send_fail ? 0 : len;
}
#include "mp_fx_stub.inc"
#include "mp_modes_stubs.h"
#include "mp_input_generated.h"

static void setup(mp_run_t *r) {
    memset(r,0,sizeof *r);memset(&gameplay,0,sizeof gameplay);
    mp_run=r;mp_mode=2;mp_leave=0;run_state=1;send_fail=0;sends=accepts=0;packet_len=0;
    yaw=.8f;pitch=-.2f;crouch_latched=0;
    r->ready=1;r->match.game.count=2;r->online.guest_valid=1;r->online.guest_life[0]=1;
    memset(&r->online.ticket,0,sizeof r->online.ticket);
    r->online.ticket.nonce[1]=7;r->online.ticket.role=NET_ROLE_GUEST;r->online.ticket.proto=NET_PROTO;r->online.ticket.me=1;r->online.ticket.humans=2;
    r->online.ticket.local_link=NET_LINK_MODEM;r->online.ticket.peer_link=NET_LINK_BBA;
    r->online.ticket.match.seed=99;
    r->online.snapshot.clock.valid=1;r->online.snapshot.clock.tick=100;
    r->online.snapshot.wire[1]=(net_snap_player_t){.player=1,.flags=NET_SNAP_ALIVE,.weapon=0};
    mp_authority_player_t *a=&r->online.authority.player[1];
    a->life=1;a->zoom=-1;a->grenades=2;a->plasma=1;
    a->weapon[0].kind=WPN_RIFLE;a->weapon[1].kind=WPN_PISTOL;
    r->online.authority.rules_tick=100;
    defs[WPN_PISTOL].zoom_levels=2;
    mp_input_reset(&r->online.outgoing);
}
static net_input_t decode(void) {
    net_input_t in;CHECK(net_input_get(&in,packet,packet_len));return in;
}
static void sender_and_host(void) {
    mp_run_t guest,host;setup(&guest);
    controls_out_t c={0};c.value[ACT_FORWARD]=.75f;c.value[ACT_STRAFE_LEFT]=.5f;
    c.pressed=1u<<ACT_JUMP;
    mp_level_input_send(&c,0);CHECK(!sends); /* zero-tick press persists */
    c.pressed=0;gameplay.tick=1;gameplay.player_pos[0]=5;mp_level_input_send(&c,0);CHECK(sends==1);
    CHECK(guest.online.prediction.own[1].pos[0]==5 && guest.online.prediction.own[1].life==1);
    gameplay.player_pos[0]=6;mp_level_input_send(&c,0);CHECK(guest.online.prediction.own[1].pos[0]==5);
    net_input_t in=decode();CHECK(in.player==1 && in.tick==1 && in.host_time==100);
    CHECK(in.flags[0]&NET_INPUT_JUMP);CHECK(in.throttle_i>0 && in.throttle_j>0);
    CHECK(net_get32(packet+28)==7 && net_get32(packet+32)==99 && net_get32(packet+36)==1);
    host=guest;host.online.ticket.role=NET_ROLE_HOST;host.match.game.tick=101;
    memset(host.online.remote,0,sizeof host.online.remote);net_input_host_reset(&host.online.remote[0].input);
    mp_level_receive(&host,NET_K_INPUT,packet,packet_len);CHECK(accepts==1);
    CHECK(host.online.remote[0].prediction.pending.valid && host.online.remote[0].prediction.pending.tick==1 &&
        host.online.remote[0].prediction.pending.pos[0]==5);
    net_action_t a;net_input_host_action(&host.online.remote[0].input,101,&a);
    CHECK(a.flags&NET_INPUT_JUMP);CHECK(a.throttle_j>.49f && a.weapon==0);
    mp_level_receive(&host,NET_K_INPUT,packet,packet_len);CHECK(accepts==1);
    const net_input_host_t before=host.online.remote[0].input;
    for(unsigned offset=28;offset<=36;offset+=4) {
        packet[offset]^=1;mp_level_receive(&host,NET_K_INPUT,packet,packet_len);
        CHECK(!memcmp(&before,&host.online.remote[0].input,sizeof before) && accepts==1);packet[offset]^=1;
    }
    mp_level_receive(&host,NET_K_INPUT,packet,NET_INPUT_BYTES);CHECK(accepts==1);
    mp_level_receive(&host,NET_K_INPUT,packet,packet_len-1);CHECK(accepts==1);
    host.online.authority.player[1].life=2;mp_level_receive(&host,NET_K_INPUT,packet,packet_len);CHECK(accepts==1);
    /* A match is NET_PROTO 5 only: older sessions never reach this receiver. */
    host.online.ticket.proto=NET_PROTO_LEGACY;net_input_host_reset(&host.online.remote[0].input);
    mp_level_receive(&host,NET_K_INPUT,packet,NET_INPUT_BYTES);CHECK(accepts==1);
    /* Modem: no packet at tick 2; a dropped tick-3 packet's melee survives. */
    gameplay.tick=2;mp_level_input_send(&c,0);CHECK(sends==1);
    c.pressed=1u<<ACT_MELEE;gameplay.tick=3;send_fail=1;mp_level_input_send(&c,0);CHECK(sends==2);
    c.pressed=0;send_fail=0;mp_level_input_send(&c,0);CHECK(sends==2); /* no retry burst */
    gameplay.tick=4;mp_level_input_send(&c,0);CHECK(sends==2);
    gameplay.tick=5;mp_level_input_send(&c,0);CHECK(sends==3);
    in=decode();CHECK(in.flags[2]&NET_INPUT_MELEE);CHECK(!(in.flags[0]&NET_INPUT_MELEE));
    c.pressed=1u<<ACT_JUMP;gameplay.tick=11;mp_level_input_send(&c,0);CHECK(sends==4);
    in=decode();CHECK(in.tick==11 && (in.flags[0]&NET_INPUT_JUMP));
    CHECK(!(in.flags[1]&NET_INPUT_JUMP) && !(in.flags[2]&NET_INPUT_MELEE));
}
static void selections_and_neutral(void) {
    mp_run_t r;setup(&r);r.online.ticket.local_link=r.online.ticket.peer_link=NET_LINK_BBA;
    controls_out_t c={0};c.pressed=(1u<<ACT_SWITCH_WEAPON)|(1u<<ACT_SWITCH_GRENADE)|(1u<<ACT_ZOOM);
    c.held=1u<<ACT_FIRE;c.value[ACT_FIRE]=.5f;crouch_latched=1;
    gameplay.tick=1;mp_level_input_send(&c,0);net_input_t in=decode();
    CHECK(in.weapon==1 && in.grenade==1 && in.zoom==0 && in.trigger==128);
    CHECK((in.flags[0]&(NET_INPUT_FIRE|NET_INPUT_CROUCH))==(NET_INPUT_FIRE|NET_INPUT_CROUCH));
    CHECK(!(in.flags[0]&NET_INPUT_SWAP)); /* rotate carried weapon is not pickup hold */
    c.pressed=0;gameplay.tick++;mp_level_input_send(&c,0);in=decode();
    CHECK(in.weapon==1 && in.zoom==0); /* stale host current slot 0 cannot undo choice */
    r.online.authority.player[1].weapon[1].kind=WPN_TYPES;
    gameplay.tick++;mp_level_input_send(&c,0);in=decode();CHECK(in.weapon==0 && in.zoom==-1);
    c.pressed=1u<<ACT_MELEE;mp_level_input_send(&c,0); /* pending zero-tick */
    gameplay.tick++;mp_level_input_send(&c,1);in=decode();
    CHECK(!in.flags[0] && !in.flags[1] && !in.trigger && !in.throttle_i && in.weapon==-1);
    CHECK(packet[58]==0); /* blocked controls do not submit a position claim */
    c.pressed=0;r.online.authority.player[1].life=2;
    gameplay.tick++;mp_level_input_send(&c,0);in=decode();
    CHECK(in.weapon==0 && !(in.flags[1]&NET_INPUT_MELEE) && net_get32(packet+36)==2);
    gameplay.player.dead=1;gameplay.tick++;mp_level_input_send(&c,0);in=decode();CHECK(!in.flags[0] && !packet[58]);
    gameplay.player.dead=0;r.match.game.over=1;gameplay.tick++;mp_level_input_send(&c,0);in=decode();CHECK(!in.flags[0] && !packet[58]);
    const unsigned old=sends;run_state=0;gameplay.tick++;mp_level_input_send(&c,0);CHECK(sends==old);
    run_state=1;r.online.ticket.nonce[1]=8;mp_level_input_send(&c,0);CHECK(sends==old);
    r.online.ticket.nonce[1]=7;r.online.ticket.role=NET_ROLE_HOST;mp_level_input_send(&c,0);CHECK(sends==old);
}
static void cadence_wrap_and_hold(void) {
    mp_run_t r;setup(&r);controls_out_t c={0};c.held=1u<<ACT_RELOAD;
    gameplay.tick=1;mp_level_input_send(&c,0);CHECK(!(decode().flags[0]&NET_INPUT_SWAP));
    gameplay.tick=7;mp_level_input_send(&c,0);CHECK(decode().flags[0]&NET_INPUT_SWAP);
    c.held=0;gameplay.tick=9;mp_level_input_send(&c,0);CHECK(!(decode().flags[0]&NET_INPUT_SWAP));
    r.online.outgoing.tick=UINT32_MAX;r.online.outgoing.rate=(net_rate_t){.last=UINT32_MAX-1,.valid=1};
    gameplay.tick=0;mp_level_input_send(&c,0);CHECK(decode().tick==0);
    const unsigned old=sends;gameplay.tick=UINT32_MAX;mp_level_input_send(&c,0);CHECK(sends==old);
    /* 30 simulation ticks: modem/unknown 15, both BBA 30; no render-rate sends. */
    for(unsigned bba=0;bba<2;bba++) {
        setup(&r);r.online.ticket.local_link=r.online.ticket.peer_link=bba?NET_LINK_BBA:0;
        for(unsigned t=1;t<=30;t++) {gameplay.tick=t;mp_level_input_send(&c,0);mp_level_input_send(&c,0);}
        CHECK(sends==(bba?30:15));
    }
}
static void grenade_unzoom(void) {
    mp_run_t r;setup(&r);r.online.ticket.local_link=r.online.ticket.peer_link=NET_LINK_BBA;
    mp_authority_player_t *a=&r.online.authority.player[1];
    net_snap_player_t *pose=&r.online.snapshot.wire[1];pose->weapon=1;a->zoom=0;
    controls_out_t c={0};gameplay.tick=1;mp_level_input_send(&c,0);CHECK(decode().zoom==0);
    a->grenades=a->plasma=0;c.pressed=1u<<ACT_GRENADE;
    gameplay.tick++;mp_level_input_send(&c,0);CHECK(decode().zoom==0); /* empty: no throw */
    a->grenades=1;defs[WPN_PISTOL].flags|=WPN_FLAG_PREVENTS_GRENADES;
    gameplay.tick++;mp_level_input_send(&c,0);CHECK(decode().zoom==0); /* prevented: no throw */
    defs[WPN_PISTOL].flags&=~WPN_FLAG_PREVENTS_GRENADES;
    mp_level_input_send(&c,0); /* zero-tick press still clears the cached desired zoom */
    c.pressed=0;gameplay.tick++;mp_level_input_send(&c,0);CHECK(decode().zoom==-1);
    gameplay.tick++;mp_level_input_send(&c,0);CHECK(decode().zoom==-1 && a->zoom==0); /* stale snapshot cannot undo */
    pose->unit_flags=MP_AUTH_THROWING;c.pressed=1u<<ACT_ZOOM;
    gameplay.tick++;mp_level_input_send(&c,0);CHECK(decode().zoom==-1);
    pose->unit_flags=0;c.pressed=0;gameplay.tick++;mp_level_input_send(&c,0);CHECK(decode().zoom==-1);
    c.pressed=1u<<ACT_ZOOM;gameplay.tick++;mp_level_input_send(&c,0);CHECK(decode().zoom==0);
}
int main(void) {
    sender_and_host();selections_and_neutral();cadence_wrap_and_hold();grenade_unzoom();
    puts("PASS guest input: production sender/receiver, cadence/history, selectors, neutral controls, life/match rejection and legacy");
    return 0;
}

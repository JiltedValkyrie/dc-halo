/* Real snapshot match functions; platform transport is an in-memory boundary.
 * No synthesized guest damage/spawn/prediction: this tests the per-guest stream and the staged inbox.
 * Match here: host 0, guests 1 and 2, bot 3. Each guest gets its own SNAP. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "controls.h"
#include "mp_net.h"
#include "mp_level.h"
#include "mp_nav.h"
#include "mp_motion.h"
#include "mp_weapon.h"
#include "mp_snapshot.h"
#include "mp_authority.h"
#include "mp_input.h"
#include "mp_prediction.h"
#include "mp_prediction_host.h"
#include "mp_damage.h"
#include "grenade_throw.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c); exit(1); } } while (0)
#define NEAR(a,b) (shz_fabsf((a)-(b)) < 0.001f)
#define COARSE(a,b) (shz_fabsf((a)-(b)) < 0.02f)
static gameplay_t gameplay;
static weapon_t weapon;
static gthrow_t player_throw;
#define mp_level_gun_heat(i, d) ((void)0)
static int mp_mode, mp_leave, link_run, actor_slot[NET_MAX_PLAYERS], player_vehicle, zoom_level, from_slot, gone_slot;
static float yaw, pitch;
static char campaign_error[128];
static unsigned sent, accepted, sent_len, incoming_len, sent_rules;
static int incoming_kind;
static uint8_t packet[NET_MAX_HUMANS][NET_MAX_PAYLOAD], incoming[NET_MAX_PAYLOAD];
static uint8_t rules[NET_MAX_PAYLOAD];
static unsigned rules_len;
#define NONCE(slot) (0x700u + (slot))
int mp_net_match_state(const mp_net_ticket_t *t) { return t && t->proto ? link_run : -1; }
int mp_net_playing(const mp_net_ticket_t *t, unsigned slot) { (void)slot; CHECK(mp_net_match_state(t)==1); accepted++; return 1; }
int mp_net_from(const mp_net_ticket_t *t) { (void)t; return from_slot; }
int mp_net_slot_live(const mp_net_ticket_t *t, unsigned slot) { return t && slot < t->humans && (int)slot != gone_slot; }
unsigned mp_net_send(const mp_net_ticket_t *t, unsigned slot, int kind, const void *data, unsigned len) {
    CHECK(mp_net_match_state(t)==1 && t->role==NET_ROLE_HOST && slot>=1 && slot<t->humans);
    if (kind==NET_K_RULES) { memcpy(rules,data,len); rules_len=len; sent_rules++; return len+NET_HDR_BYTES; }
    CHECK(kind==NET_K_SNAP && len==MP_AUTH_SNAP_BYTES((unsigned)t->humans+t->bots) && len<=NET_MAX_PAYLOAD);
    memcpy(packet[slot],data,len); sent_len=len; sent++; return len+NET_HDR_BYTES;
}
int mp_net_poll(mp_net_data_fn fn, void *user) {
    if (fn && incoming_len) fn(user,incoming_kind,incoming,incoming_len);
    return 0;
}
static int mp_level_bot_slot(int p) { return p>=1 && p<(int)NET_MAX_PLAYERS ? actor_slot[p] : -1; }
#define MP_CRUMB(step) ((void)0)
static uint32_t test_ms;
#define timer_ms_gettime64() ((uint64_t)test_ms)
#include "mp_fx_stub.inc"
#include "mp_modes_stubs.h"
#define mp_level_roster_follow(r) ((void)(r))   /* a seat changing hands: tests/test_net_players.py */
int mp_net_round_heard(void) { return 0; }
/* the death cry pick: not this test */
#define mp_dv_wire(v) 0
#define mp_dv_voc(a,b,c,d) 0
#include "mp_snapshot_generated.h"

static void setup(mp_run_t *r) {
    memset(&player_throw,0,sizeof player_throw);
    memset(r,0,sizeof *r); memset(&gameplay,0,sizeof gameplay); memset(&weapon,0,sizeof weapon);
    memset(campaign_error,0,sizeof campaign_error);
    mp_run=r; mp_mode=2; mp_leave=0; link_run=1; player_vehicle=-1; zoom_level=-1; gone_slot=-1; from_slot=1;
    actor_slot[1]=4; actor_slot[2]=5; actor_slot[3]=6;
    sent=accepted=sent_len=incoming_len=sent_rules=rules_len=0; incoming_kind=0; test_ms=1000;
    r->ready=1; r->match.game.count=4; r->match.game.tick=10;
    memset(&r->online.ticket,0,sizeof r->online.ticket);
    r->online.ticket.role=NET_ROLE_HOST; r->online.ticket.local_link=NET_LINK_BBA; r->online.ticket.peer_link=NET_LINK_BBA;
    r->online.ticket.proto=NET_PROTO; r->online.ticket.humans=3; r->online.ticket.bots=1;
    r->online.ticket.match.seed=0x12345678u;
    for (unsigned i=0;i<4;i++) {
        r->match.game.p[i].alive=r->match.game.p[i].in_game=1;
        r->match.game.p[i].speed=1.0f; r->match.game.p[i].team=(int8_t)i; mp_authority_spawn(&r->online.authority,i);
        if (i<3) { r->online.ticket.nonce[i]=NONCE(i); r->online.ticket.link[i]=NET_LINK_BBA; }
    }
    memset(r->online.dead_killer,NET_SNAP_NO_PLAYER,sizeof r->online.dead_killer);
    memset(r->online.local_slots,WPN_TYPES,sizeof r->online.local_slots);
    r->online.local_slots[0]=WPN_RIFLE; r->online.local_slots[1]=WPN_PISTOL;
    weapon.kind=WPN_RIFLE; weapon.slots[WPN_RIFLE].owned=weapon.slots[WPN_PISTOL].owned=1;
    for (unsigned g=0;g<2;g++) {
        mp_remote_t *o=&r->online.remote[g];
        memset(o->arms.slot_kind,WPN_TYPES,sizeof o->arms.slot_kind);
        o->arms.slot_kind[0]=WPN_PISTOL; o->arms.slot_kind[1]=WPN_RIFLE;
        o->arms.weapon.kind=WPN_PISTOL; o->arms.weapon.slots[WPN_PISTOL].owned=1;
        o->buttons=NET_INPUT_FIRE|NET_INPUT_RELOAD;
    }
    gameplay.player=(gameplay_player_t){.health=25,.shield=250,.camo=.75f,.camo_ticks=4,.over_charging=1,.crouched=1};
    gameplay.player_pos[0]=-3; gameplay.player_pos[1]=2; gameplay.player_pos[2]=1;
    gameplay.player_vel[0]=.125f; gameplay.player_vel[2]=-.0625f;
    yaw=.7f; pitch=-.2f;
    gameplay.actors[4]=(gameplay_actor_t){.occupied=1,.pos={5,-2,1},.vel={-.125f,.0625f,0},
        .yaw=1.1f,.max_body=75,.health=37.5f,.max_shield=90,.shield=22.5f,.weapon=WPN_PISTOL};
    gameplay.actors[5]=(gameplay_actor_t){.occupied=1,.pos={7,-4,2},.yaw=2.0f,.max_body=75,.health=75,.max_shield=75,.shield=75,.weapon=WPN_PISTOL};
    gameplay.actors[6]=(gameplay_actor_t){.occupied=1,.pos={9,-6,3},.vel={.25f,0,0},.yaw=3.0f,.max_body=75,.health=30,.max_shield=75,.shield=0,.weapon=WPN_RIFLE};
    r->pitch[0]=.3f; r->pitch[1]=.1f; r->pitch[2]=-.1f;
    r->bot_camo[2]=.5f; r->bot_camo_ticks[2]=9; r->trig[2].held=1;
}
static void guest_of(mp_run_t *guest,const mp_run_t *host,unsigned me) {
    memset(guest,0,sizeof *guest); guest->online.ticket=host->online.ticket; guest->online.ticket.role=NET_ROLE_GUEST; guest->online.ticket.me=(uint8_t)me;
    guest->match.game.count=host->match.game.count;
}
static void take(mp_run_t *guest,int kind,const void *data,unsigned len) {
    mp_run=guest; incoming_kind=kind; incoming_len=len; if (data!=incoming) memcpy(incoming,data,len);
    mp_level_poll();
}

static void per_guest_stream(void) {
    static mp_run_t host, g1, g2;
    setup(&host);
    controls_out_t co={.held=(1u<<ACT_FIRE),.pressed=(1u<<ACT_JUMP)|(1u<<ACT_MELEE)};
    mp_level_snapshot_send(&co);
    CHECK(sent==2 && sent_len==170 && sent_rules==2);   /* one SNAP per guest; 4 players 170 B */
    CHECK(MP_AUTH_SNAP_BYTES(2)==120 && MP_AUTH_SNAP_BYTES(4)==170 && MP_AUTH_SNAP_BYTES(8)==270);   /* NET_PROTO 9: +9 B, the left hand's gun */
    guest_of(&g1,&host,1); guest_of(&g2,&host,2);
    CHECK(mp_snapshot_local(&g1.online.snapshot,1,0)==NULL);
    take(&g1,NET_K_SNAP,packet[1],sent_len);
    take(&g2,NET_K_SNAP,packet[2],sent_len);
    CHECK(accepted==2 && g1.online.snapshot.clock.tick==10 && g1.match.game.tick==0);
    CHECK(g1.online.authority.rules_tick==10);
    /* Guest 1: own full pose, everyone else's body. Local 0 = itself; local 1 = the host. */
    const net_snap_player_t *own=mp_snapshot_local(&g1.online.snapshot,1,0), *hostp=mp_snapshot_local(&g1.online.snapshot,1,1);
    const net_snap_player_t *other=mp_snapshot_local(&g1.online.snapshot,1,2), *bot=mp_snapshot_local(&g1.online.snapshot,1,3);
    CHECK(own->player==1 && hostp->player==0 && other->player==2 && bot->player==3);
    CHECK(own->pos[0]==5);                                  /* full float */
    CHECK(NEAR(hostp->pos[0],-3) && NEAR(other->pos[0],7) && NEAR(bot->pos[0],9) && NEAR(bot->pos[2],3));
    CHECK(NEAR(own->body,.5f) && NEAR(own->shield,.25f) && NEAR(own->pitch,.3f) && own->weapon==0);
    CHECK(COARSE(hostp->body,.25f) && COARSE(hostp->shield,2.5f) && COARSE(hostp->pitch,-.2f) && COARSE(hostp->yaw,.7f));
    CHECK(COARSE(bot->body,.4f) && (bot->flags&NET_SNAP_SHIELD_DEPLETED));
    CHECK(NEAR(hostp->vel[0],.125f) && NEAR(hostp->vel[2],-.0625f) && NEAR(bot->vel[0],.25f));
    CHECK(hostp->kind==WPN_RIFLE && other->kind==WPN_PISTOL && bot->kind==WPN_RIFLE && own->kind==WPN_PISTOL);
    CHECK(own->buttons==(NET_INPUT_FIRE|NET_INPUT_RELOAD));
    CHECK(hostp->buttons==(NET_INPUT_FIRE|NET_INPUT_JUMP|NET_INPUT_MELEE|NET_INPUT_CROUCH));
    CHECK((bot->buttons&NET_INPUT_FIRE) && (bot->unit_flags&NET_SNAP_CAMOUFLAGED) && COARSE(bot->camo,.5f));
    CHECK((hostp->flags&NET_SNAP_SHIELD_OVER_CHARGING) && hostp->unit_flags==NET_SNAP_CAMOUFLAGED && COARSE(hostp->camo,.75f));
    CHECK(!(own->flags&NET_SNAP_PREDICTED) && !own->predicted_time);
    /* Guest 2 holds a different own pose in the same tick. */
    CHECK(g2.online.snapshot.wire[2].pos[0]==7 && mp_snapshot_local(&g2.online.snapshot,2,0)->player==2);
    CHECK(mp_snapshot_local(&g2.online.snapshot,2,2)->player==0 && mp_snapshot_local(&g2.online.snapshot,2,1)->player==1);
    /* slots: own inverse, bots never move, foreign stays invalid */
    for (unsigned me=0;me<NET_MAX_HUMANS;me++) for (unsigned p=0;p<NET_MAX_PLAYERS;p++)
        CHECK(mp_snapshot_slot(me,(unsigned)mp_snapshot_slot(me,p))==(int)p);
    CHECK(mp_snapshot_slot(0,3)==3 && mp_snapshot_slot(2,0)==2 && mp_snapshot_slot(2,2)==0 && mp_snapshot_slot(2,3)==3 && mp_snapshot_slot(2,7)==7);
    CHECK(mp_snapshot_slot(1,NET_SNAP_NO_PLAYER)==-1 && mp_snapshot_slot(99,0)==-1);
    /* The other guest's packet is another session: its tag fails. */
    const mp_snapshot_t before=g1.online.snapshot; net_put32(packet[2],11);
    take(&g1,NET_K_SNAP,packet[2],sent_len); CHECK(accepted==2 && !memcmp(&before,&g1.online.snapshot,sizeof before));
    /* duplicates, wrong kind, old match */
    take(&g1,NET_K_SNAP,packet[1],sent_len); CHECK(accepted==2);
    net_put32(packet[1],11); take(&g1,NET_K_INPUT,packet[1],sent_len); CHECK(accepted==2);
    g1.online.ticket.match.seed^=1; take(&g1,NET_K_SNAP,packet[1],sent_len); CHECK(accepted==2);
    g1.online.ticket.match.seed^=1;
    link_run=0; mp_level_poll(); CHECK(accepted==2 && !mp_leave); link_run=1;
    g1.online.ticket.proto=0; mp_level_poll(); CHECK(accepted==2 && mp_leave && campaign_error[0]);
    g1.online.ticket.proto=NET_PROTO; mp_leave=0; campaign_error[0]=0;
    mp_mode=1; mp_level_poll(); CHECK(accepted==2); mp_mode=2;
    take(&g1,NET_K_SNAP,packet[1],sent_len); CHECK(accepted==3);
    memset(incoming,0,sizeof incoming); CHECK(g1.online.snapshot.wire[1].pos[0]==5);  /* owns decoded copy */
    /* Inbox receipt did not mutate either live body's health or match rules. */
    CHECK(gameplay.player.health==25 && gameplay.actors[4].health==37.5f && g1.match.game.tick==0);
    incoming_len=0;
}

static void rules_stream(void) {
    static mp_run_t host, guest; setup(&host); controls_out_t co={0};
    host.match.game.p[0].score=-3; host.match.game.p[0].suicides=3;
    host.match.game.p[1].score=8; host.match.game.p[1].kills=9; host.match.game.p[1].deaths=2; host.match.game.p[1].betrayals=1;
    host.match.game.p[3].score=40; host.match.game.p[3].kills=41;
    host.match.game.team_score[0]=-3; host.match.game.team_score[1]=8;
    mp_level_snapshot_send(&co);
    CHECK(sent_rules==2 && rules_len==MP_RULES_BYTES(4) && MP_RULES_BYTES(8)==122);
    guest_of(&guest,&host,2);
    uint8_t keep[NET_MAX_PAYLOAD]; memcpy(keep,rules,rules_len);
    take(&guest,NET_K_RULES,keep,rules_len);
    const mp_authority_t *a=&guest.online.authority;
    CHECK(accepted==1 && a->rules_valid && a->in_game==15 && a->team_score[0]==-3 && a->team_score[1]==8);
    CHECK(a->player[1].kills==9 && a->player[1].deaths==2 && a->player[1].betrayals==1 && a->player[0].suicides==3 && a->player[3].score==40);
    /* Bounded on a change; the same board repeats once a second; a late copy cannot wind the board back. */
    mp_run=&host; host.match.game.tick=11; sent_rules=0; test_ms+=100; mp_level_snapshot_send(&co); CHECK(!sent_rules);
    host.match.game.p[1].kills=10; test_ms+=50; mp_level_snapshot_send(&co); CHECK(!sent_rules);   /* 150 ms */
    test_ms+=50; mp_level_snapshot_send(&co); CHECK(sent_rules==2);                               /* 200 ms */
    sent_rules=0; test_ms+=999; mp_level_snapshot_send(&co); CHECK(!sent_rules); test_ms+=1; mp_level_snapshot_send(&co); CHECK(sent_rules==2);
    take(&guest,NET_K_RULES,rules,rules_len); CHECK(guest.online.authority.player[1].kills==10);
    take(&guest,NET_K_RULES,keep,MP_RULES_BYTES(4)); CHECK(guest.online.authority.player[1].kills==10);
    /* Wrong session, wrong count, bad team: nothing moves. */
    const mp_authority_t good=*a; uint8_t bad[NET_MAX_PAYLOAD];
    memcpy(bad,rules,rules_len); bad[0]^=1; net_put32(bad+4,100); take(&guest,NET_K_RULES,bad,rules_len);
    memcpy(bad,rules,rules_len); bad[9]=3; net_put32(bad+4,100); take(&guest,NET_K_RULES,bad,rules_len);
    memcpy(bad,rules,rules_len); bad[MP_RULES_HEAD_BYTES+12]=NET_MAX_PLAYERS; net_put32(bad+4,100); take(&guest,NET_K_RULES,bad,rules_len);
    take(&guest,NET_K_RULES,rules,rules_len-1);
    CHECK(!memcmp(&good,a,sizeof good));
    /* Modem: a change waits 500 ms. */
    mp_run=&host; host.online.ticket.link[1]=NET_LINK_MODEM; host.online.ticket.link[2]=NET_LINK_MODEM;
    host.match.game.p[1].kills=11; sent_rules=0; test_ms+=300; mp_level_snapshot_send(&co); CHECK(!sent_rules);
    test_ms+=200; mp_level_snapshot_send(&co); CHECK(sent_rules==2);
    incoming_len=0;
}

static void guest_gone(void) {
    static mp_run_t host, guest; setup(&host); controls_out_t co={0};
    guest_of(&guest,&host,2);
    host.match.game.p[1].in_game=0; host.match.game.p[1].alive=0; actor_slot[1]=-1; gone_slot=1;
    mp_level_snapshot_send(&co);
    CHECK(sent==1 && sent_rules==1);   /* nothing to the gone guest */
    take(&guest,NET_K_SNAP,packet[2],sent_len);
    CHECK(guest.online.snapshot.wire[1].unit_flags&NET_SNAP_UNIT_GONE);
    take(&guest,NET_K_RULES,rules,rules_len);
    CHECK(guest.online.authority.in_game==(15u&~2u));
    incoming_len=0;
}

static void corrupt(void) {
    static mp_snapshot_t s; static mp_authority_t a; static mp_run_t host; setup(&host); controls_out_t co={0};
    net_snap_player_t state[NET_MAX_PLAYERS]; uint8_t data[NET_MAX_PAYLOAD], t[NET_MAX_PAYLOAD];
    mp_level_snapshot_players(&host,&co,state); mp_level_snapshot_authority(&host);
    const uint32_t tag=mp_authority_tag(NONCE(1),0x12345678u);
    mp_snapshot_reset(&s); memset(&a,0,sizeof a);
    const unsigned n=mp_authority_put(data,10,state,4,&host.online.authority,1,tag);
    CHECK(n==170 && mp_authority_take(&s,&a,1,4,tag,data,n) && s.clock.tick==10);
    const mp_snapshot_t good_s=s; const mp_authority_t good_a=a;
    CHECK(!mp_authority_take(&s,&a,1,4,tag,NULL,n) && !mp_authority_take(&s,&a,1,4,tag,data,0) && !mp_authority_take(&s,&a,1,4,tag,data,n-1));
    CHECK(!mp_authority_take(&s,&a,1,4,tag,data,n));   /* same tick */
    CHECK(!mp_authority_take(&s,&a,1,3,tag,data,n));   /* not this roster */
    CHECK(!mp_authority_take(&s,&a,0,4,tag,data,n));   /* a host never takes one */
    CHECK(!mp_authority_take(&s,&a,4,4,tag,data,n));
    memcpy(t,data,n); net_put32(t,9); CHECK(!mp_authority_take(&s,&a,1,4,tag,t,n));
    memcpy(t,data,n); net_put32(t,10+0x80000000u); CHECK(!mp_authority_take(&s,&a,1,4,tag,t,n));
    enum { OWN=MP_AUTH_HEAD_BYTES, POSE=MP_AUTH_HEAD_BYTES+MP_AUTH_OWN_BYTES, REST=POSE+NET_SNAP_PLAYER_BYTES };
    /* A future tick with one bad part must not poison time or commit the good parts. */
    for (unsigned bad=0;bad<24;bad++) {
        memcpy(t,data,n); net_put32(t,1000);
        uint8_t *p=t+OWN;
        if (bad==0) t[10]=2;                      /* over */
        if (bad==1) net_put32(t+4,tag^1);         /* previous/foreign session */
        if (bad==2) t[11]=3;                      /* count */
        if (bad==3) net_put32(p+8,0x7fc00000u);   /* speed NaN */
        if (bad==4) net_put32(p+8,0x7f800000u);
        if (bad==5) net_put_f32(p+8,0.0f);
        if (bad==6) p[12]=WPN_TYPES;              /* empty is canonically FF */
        if (bad==7) net_put32(p,0);               /* never spawned, yet alive */
        if (bad==8) p[19]=p[12];                  /* duplicate weapon kind */
        if (bad==9) net_put32(p+4,UINT32_MAX);    /* negative respawn timer */
        if (bad==10) p[34]=2;                     /* grenade type */
        if (bad==11) p[35]=0xfe;                  /* zoom below NONE */
        if (bad==12) net_put16(t+8,1);            /* postgame time while the game runs */
        if (bad==13) t[POSE+30]=2;                /* uncarried selected slot */
        if (bad==14) {p[12]=0xff; net_put16(p+13,1);} /* empty inventory with ammo */
        if (bad==15) t[POSE]=2;                   /* own pose names another player */
        if (bad==16) net_put32(t+POSE+4,0x7fc00000u); /* own position */
        if (bad==17) t[REST]=1;                   /* other entry repeats me */
        if (bad==18) t[REST+NET_SNAP_COMPACT_BYTES]=t[REST]; /* duplicate other */
        if (bad==19) t[REST]=NET_MAX_PLAYERS;     /* foreign */
        if (bad==20) { t[REST+1]=0; t[REST+23]=NET_MAX_PLAYERS; } /* dead, foreign killer */
        if (bad==21) t[REST+21]=WPN_TYPES;        /* no such weapon */
        if (bad==22) p[37]=WPN_TYPES;             /* #530: the left hand's gun is no such weapon */
        if (bad==23) p[37]=0x21;                  /* its reserved bit */
        CHECK(!mp_authority_take(&s,&a,1,4,tag,t,n) && !memcmp(&s,&good_s,sizeof s) && !memcmp(&a,&good_a,sizeof a));
    }
    /* Life only forward. */
    memcpy(t,data,n); net_put32(t,11); CHECK(mp_authority_take(&s,&a,1,4,tag,t,n));
    memcpy(t,data,n); net_put32(t,12); net_put32(t+OWN,0x80000002u); CHECK(!mp_authority_take(&s,&a,1,4,tag,t,n));
    /* #530: the left hand's gun comes through, with its overheated bit */
    memcpy(t,data,n); net_put32(t,13); t[OWN+37]=(uint8_t)(WPN_PISTOL|0x80u); net_put16(t+OWN+38,7); net_put16(t+OWN+40,70); t[OWN+42]=128; net_put16(t+OWN+44,9);
    CHECK(mp_authority_take(&s,&a,1,4,tag,t,n) && a.player[1].off_active && a.player[1].off.kind==WPN_PISTOL && a.player[1].off.overheated==1 &&
          a.player[1].off.mag==7 && a.player[1].off.reserve==70 && a.player[1].off.heat==128 && a.player[1].off_reload_ticks==9);
    /* Tick wrap */
    s.clock.tick=0xfffffffeu; memcpy(t,data,n); net_put32(t,2); CHECK(mp_authority_take(&s,&a,1,4,tag,t,n) && s.clock.tick==2);
    /* A compact entry never leaves the world and keeps its accuracy at the edge. */
    net_snap_player_t far={.player=3,.flags=NET_SNAP_ALIVE,.kind=NET_SNAP_NO_KIND,.pos={40000.0f,-40000.0f,1234.5f},.vel={9,-9,.5f},.pitch=-1.2f,.yaw=6.2f,.body=2.0f,.shield=9.0f,.camo=1.0f}, back;
    uint8_t e[NET_SNAP_COMPACT_BYTES], life=0;
    net_snap_compact_put(e,&far,77); CHECK(net_snap_compact_get(&back,&life,e) && life==77);
    CHECK(shz_fabsf(back.pos[0])<=NET_SNAP_WORLD_BOUND && back.pos[0]>32000 && back.pos[1]<-32000 && NEAR(back.pos[2],1234.5f));
    CHECK(back.body==1.0f && back.shield==3.0f && back.camo==1.0f && back.vel[0]>.9f && back.vel[1]<-.9f && NEAR(back.vel[2],.5f));
    CHECK(COARSE(back.pitch,-1.2f) && NEAR(back.yaw,6.2f) && back.kind==NET_SNAP_NO_KIND && back.weapon==NET_INPUT_NONE);
    far.flags=0; far.killer=5; far.camo=0; net_snap_compact_put(e,&far,0); CHECK(net_snap_compact_get(&back,&life,e) && back.killer==5 && back.camo==0.0f);
    far.killer=NET_SNAP_NO_PLAYER; net_snap_compact_put(e,&far,0); CHECK(net_snap_compact_get(&back,&life,e) && back.killer==NET_SNAP_NO_PLAYER);
    const uint32_t nan_bits=0x7fc00000u; memcpy(&far.pos[0],&nan_bits,4); net_snap_compact_put(e,&far,0); CHECK(net_snap_compact_get(&back,&life,e) && shz_fabsf(back.pos[0])<=NET_SNAP_WORLD_BOUND);
}

static void sender_policy(void) {
    static mp_run_t r; setup(&r); controls_out_t co={0};
    r.online.ticket.link[1]=NET_LINK_MODEM;   /* per guest: the modem guest at 7.5 Hz, the BBA guest at 30 */
    unsigned to[3]={0,0,0};
    for (int t=0;t<30;t++) {
        r.match.game.tick=t; const unsigned a=sent;
        memset(packet[1],0,4); memset(packet[2],0,4); mp_level_snapshot_send(&co); mp_level_snapshot_send(&co);
        CHECK(sent-a<=2);
        if (net_get32(packet[1])==(uint32_t)t && t) to[1]++;
        if (net_get32(packet[2])==(uint32_t)t && t) to[2]++;
    }
    CHECK(sent==38 && to[1]==7 && to[2]==29);   /* no duplicate rendered-frame sends */
    net_rate_reset(&r.online.remote[0].snapshot_rate); net_rate_reset(&r.online.remote[1].snapshot_rate); r.online.ticket.link[1]=0; sent=0;
    for (int t=0;t<30;t++) { r.match.game.tick=t; mp_level_snapshot_send(&co); }
    CHECK(sent==38);  /* unknown peer never inferred BBA */
    r.match.game.tick=100; const unsigned prev=sent;
    link_run=0; mp_level_snapshot_send(&co); link_run=1;
    mp_mode=1; mp_level_snapshot_send(&co); mp_mode=2;
    mp_leave=1; mp_level_snapshot_send(&co); mp_leave=0;
    r.ready=0; mp_level_snapshot_send(&co); r.ready=1;
    r.match.game.count=3; mp_level_snapshot_send(&co); r.match.game.count=4;
    r.online.ticket.role=NET_ROLE_GUEST; mp_level_snapshot_send(&co); r.online.ticket.role=NET_ROLE_HOST;
    mp_level_snapshot_send(NULL); mp_run=NULL; mp_level_snapshot_send(&co); mp_run=&r;
    CHECK(sent==prev); mp_level_snapshot_send(&co); CHECK(sent==prev+2);
}

static void loadout_and_death_fields(void) {
    static mp_run_t r; setup(&r); controls_out_t co={0}; net_snap_player_t s[NET_MAX_PLAYERS];
    weapon.slots[WPN_RIFLE].owned=0; weapon.slots[WPN_SHOTGUN].owned=1; weapon.kind=WPN_SHOTGUN;
    mp_level_snapshot_players(&r,&co,s);
    CHECK(s[0].weapon==0 && s[0].kind==WPN_SHOTGUN && r.online.local_slots[0]==WPN_SHOTGUN && r.online.local_slots[1]==WPN_PISTOL);
    weapon.kind=WPN_PISTOL; mp_level_snapshot_players(&r,&co,s); CHECK(s[0].weapon==1);
    weapon.slots[WPN_PISTOL].owned=0; mp_level_snapshot_players(&r,&co,s); CHECK(s[0].weapon==NET_INPUT_NONE && s[0].kind==NET_SNAP_NO_KIND);
    r.online.local_slots[0]=r.online.local_slots[1]=WPN_SHOTGUN;
    mp_weapon_slots_sync(r.online.local_slots,&weapon);
    CHECK(r.online.local_slots[0]==WPN_SHOTGUN && r.online.local_slots[1]==WPN_TYPES);
    gameplay.player.shield=0; gameplay.player.over_charging=0;
    gameplay.actors[4].max_body=gameplay.actors[4].max_shield=0;
    mp_level_snapshot_players(&r,&co,s);
    CHECK((s[0].flags & NET_SNAP_SHIELD_DEPLETED) && !(s[0].flags & NET_SNAP_SHIELD_CHARGING));
    CHECK(s[1].body==0 && s[1].shield==0 && (s[1].flags & NET_SNAP_SHIELD_DEPLETED));
    CHECK(s[3].weapon==NET_INPUT_NONE && s[3].kind==WPN_RIFLE);   /* a bot has no slots, only what it holds */
    r.match.game.p[1].alive=0; r.online.dead_killer[1]=3; r.online.dead_flags[1]=NET_SNAP_FRIENDLY_FIRE;
    mp_level_snapshot_players(&r,&co,s);
    CHECK(s[1].killer==3 && s[1].flags==NET_SNAP_FRIENDLY_FIRE && !s[1].buttons && s[1].weapon==NET_INPUT_NONE);
    r.match.game.p[1].alive=1; mp_level_snapshot_players(&r,&co,s);
    CHECK(s[1].killer==NET_SNAP_NO_PLAYER && (s[1].flags & NET_SNAP_ALIVE) && !(s[1].flags & NET_SNAP_FRIENDLY_FIRE));
    actor_slot[1]=-1; r.online.dead_killer[1]=NET_SNAP_NO_PLAYER; r.online.dead_flags[1]=0;
    gameplay.player.dead=1; mp_level_snapshot_players(&r,&co,s); CHECK(!s[0].flags && !s[1].flags);
    actor_slot[1]=4; r.match.game.p[2].in_game=0; mp_level_snapshot_players(&r,&co,s);
    CHECK(s[2].unit_flags==NET_SNAP_UNIT_GONE && !s[2].flags && s[2].killer==NET_SNAP_NO_PLAYER);
}

static void deliver(mp_run_t *host,mp_run_t *guest,int tick) {
    const unsigned before=sent;
    controls_out_t co={0}; mp_run=host; host->match.game.tick=tick; test_ms+=1000; mp_level_snapshot_send(&co);
    CHECK(sent==before+2 && sent_len==170 && !mp_leave);
    take(guest,NET_K_SNAP,packet[1],sent_len);
    /* RULES carries its own tag: this is the copy to the last guest, retagged for this one */
    net_put32(rules,mp_authority_tag(NONCE(1),guest->online.ticket.match.seed));
    take(guest,NET_K_RULES,rules,rules_len);
    incoming_len=0;
}

static void authority_stream(void) {
    static mp_run_t host,guest; setup(&host);
    guest_of(&guest,&host,1);
    host.match.game.p[0].score=-3; host.match.game.p[0].suicides=3;
    host.match.game.p[1].score=8; host.match.game.p[1].kills=9; host.match.game.p[1].deaths=2;
    host.match.game.p[1].betrayals=1; host.match.game.p[1].speed=.9f;
    host.match.game.team_score[0]=-3; host.match.game.team_score[1]=8;
    zoom_level=1;
    gameplay.player.grenades=2; gameplay.player.plasma_grenades=3; gameplay.player.grenade_type=1;
    host.gren[0]=2; host.online.remote[0].arms.zoom=-1;
    weapon_t *w=&host.online.remote[0].arms.weapon;
    w->reload_t=1.5f; w->cooldown=.1f; w->charge_t=.5f;
    w->slots[WPN_PISTOL].mag=999; w->slots[WPN_PISTOL].reserve=999; /* stale active cache */
    w->mag=17; w->reserve=321; w->heat=.5f; w->age=.75f; w->overheated=1;
    host.online.authority.player[1].plasma=1;host.online.authority.player[1].grenade_type=1;
    player_throw.state=GTHROW_ENDING;host.gthrow[0].state=GTHROW_IN_HAND;
    deliver(&host,&guest,10); CHECK(accepted==2 && guest.online.snapshot.clock.tick==10);
    CHECK(guest.online.snapshot.wire[0].unit_flags&MP_AUTH_THROWING);
    CHECK(guest.online.snapshot.wire[1].unit_flags&MP_AUTH_THROWING);
    net_snap_player_t poses[NET_MAX_PLAYERS];controls_out_t controls={0};
    player_throw.state=host.gthrow[0].state=GTHROW_WAIT_RELEASE;
    mp_level_snapshot_players(&host,&controls,poses);
    CHECK(!(poses[0].unit_flags&MP_AUTH_THROWING) && !(poses[1].unit_flags&MP_AUTH_THROWING));
    const mp_authority_t *a=&guest.online.authority;
    CHECK(a->rules_tick==10 && !a->over && a->team_score[0]==-3 && a->team_score[1]==8);
    const mp_authority_player_t *local=mp_authority_local(a,&guest.online.snapshot,1,0);
    const mp_authority_player_t *remote=mp_authority_local(a,&guest.online.snapshot,1,1);
    CHECK(local->life==1 && local->score==8 && local->kills==9 && local->deaths==2 && local->betrayals==1 && local->speed==.9f);
    CHECK(remote->score==-3 && remote->suicides==3);
    CHECK(remote->weapon[0].kind==0 && remote->weapon[0].mag==0);   /* the others' inventories stay with them */
    CHECK(local->weapon[0].kind==WPN_PISTOL && local->weapon[0].mag==17 && local->weapon[0].reserve==321 && local->weapon[0].overheated);
    CHECK(local->weapon[0].heat==128 && local->weapon[0].age==191 && local->weapon[1].kind==WPN_TYPES);
    CHECK(local->reload_ticks==45 && local->cooldown_ticks==3 && local->charge_ticks==15 && local->zoom==-1);
    CHECK(local->grenades==2 && local->plasma==1 && local->grenade_type==1);   /* host-owned remote selection/counts survive the producer */
    /* Every dead packet lost: a new live unit still has a new identity, plus
     * authoritative score/deaths. No event receipt is needed to repair state. */
    mp_authority_spawn(&host.online.authority,1); host.match.game.p[1].deaths++;
    host.match.game.p[0].kills++; host.match.game.p[0].score++;
    deliver(&host,&guest,13); CHECK(accepted==4 && a->player[1].life==2 && a->player[1].deaths==3 && a->player[0].score==-2);
    host.match.game.p[1].alive=0; host.match.game.p[1].respawn_timer=90; actor_slot[1]=-1;
    deliver(&host,&guest,14); CHECK(accepted==6 && a->player[1].respawn==90 && !(guest.online.snapshot.wire[1].flags&NET_SNAP_ALIVE));
    host.match.game.p[1].alive=1; host.match.game.p[1].respawn_timer=0; actor_slot[1]=4;
    deliver(&host,&guest,15); CHECK(accepted==7);  /* death->alive without a new life is invalid; RULES still passes */
    mp_authority_spawn(&host.online.authority,1);
    deliver(&host,&guest,16); CHECK(accepted==9 && a->player[1].life==3);
    /* Another player's new unit: its life byte moves. */
    const uint32_t bot=a->player[3].life; mp_authority_spawn(&host.online.authority,3);
    deliver(&host,&guest,17); CHECK(accepted==11 && a->player[3].life==(uint8_t)(bot+1u));
    /* Rules clock freezes after game over; stream clock must keep advancing so
     * repeated final scores/postgame phase can repair a lost final packet. */
    host.match.game.over=1; host.end_ticks=5; deliver(&host,&guest,17);
    CHECK(accepted==13 && a->over && a->rules_tick==17 && a->end_ticks==5 && guest.online.snapshot.clock.tick==22);
    host.end_ticks=6; deliver(&host,&guest,17); CHECK(accepted==15 && guest.online.snapshot.clock.tick==23);
    /* Counter wrap never emits the unspawned sentinel. */
    host.online.authority.player[1].life=UINT32_MAX; guest.online.authority.player[1].life=UINT32_MAX;
    mp_authority_spawn(&host.online.authority,1); CHECK(host.online.authority.player[1].life==1);
    host.end_ticks=7; deliver(&host,&guest,17); CHECK(accepted==17 && a->player[1].life==1);
    /* A host programming error fails explicitly instead of emitting a partial
     * state. No packet/scheduler backlog is generated after the failure. */
    host.match.game.p[1].speed=0; host.end_ticks=8;
    mp_run=&host; controls_out_t co={0}; const unsigned before=sent;
    mp_level_snapshot_send(&co);
    CHECK(mp_leave && campaign_error[0] && sent==before);
}

int main(void) {
    per_guest_stream(); rules_stream(); guest_gone(); corrupt(); sender_policy(); loadout_and_death_fields(); authority_stream();
    puts("PASS match snapshots: per-guest stream, atomic authority, RULES, guest gone, missed-life repair, inventory and cadence");
    return 0;
}

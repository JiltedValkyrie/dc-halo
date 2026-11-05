/* Real snapshot match functions; platform transport is an in-memory boundary.
 * No synthesized guest damage/spawn/prediction: this tests the staged inbox. */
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
static gameplay_t gameplay;
static weapon_t weapon;
static gthrow_t player_throw;
static int mp_mode, mp_leave, link_run, actor_slot, player_vehicle, zoom_level;
static float yaw, pitch;
static char campaign_error[128];
static unsigned sent, accepted, sent_len, incoming_len;
static int incoming_kind;
static uint8_t packet[NET_MAX_PAYLOAD], incoming[NET_MAX_PAYLOAD];
int mp_net_match_state(const mp_net_ticket_t *t) { return t && t->nonce == 7 ? link_run : -1; }
int mp_net_playing(const mp_net_ticket_t *t) { CHECK(mp_net_match_state(t)==1); accepted++; return 1; }
unsigned mp_net_send(const mp_net_ticket_t *t, int kind, const void *data, unsigned len) {
    CHECK(mp_net_match_state(t)==1 && t->role==NET_ROLE_HOST && kind==NET_K_SNAP);
    CHECK((len==78 || len==MP_AUTH_BYTES) && len<=sizeof packet); memcpy(packet,data,len); sent_len=len; sent++; return len+NET_HDR_BYTES;
}
int mp_net_poll(mp_net_data_fn fn, void *user) {
    if (fn && incoming_len) fn(user,incoming_kind,incoming,incoming_len);
    return 0;
}
static int mp_level_bot_slot(int p) { return p==1 ? actor_slot : -1; }
#define MP_CRUMB(step) ((void)0)
#include "mp_snapshot_generated.h"

static void setup(mp_run_t *r) {
    memset(&player_throw,0,sizeof player_throw);
    memset(r,0,sizeof *r); memset(&gameplay,0,sizeof gameplay); memset(&weapon,0,sizeof weapon);
    memset(campaign_error,0,sizeof campaign_error);
    mp_run=r; mp_mode=2; mp_leave=0; link_run=1; player_vehicle=-1; actor_slot=4; zoom_level=-1;
    sent=accepted=sent_len=incoming_len=0; incoming_kind=0;
    r->ready=1; r->match.game.count=2; r->match.game.tick=10;
    r->match.game.p[0].alive=r->match.game.p[1].alive=1;
    r->online.ticket=(mp_net_ticket_t){.nonce=7,.role=NET_ROLE_HOST,.local_link=NET_LINK_BBA,.peer_link=NET_LINK_BBA,.proto=NET_PROTO_LEGACY};
    for (unsigned i=0;i<NET_MAX_PLAYERS;i++) { r->match.game.p[i].speed=1.0f; r->match.game.p[i].team=(int8_t)i; mp_authority_spawn(&r->online.authority,i); }
    memset(r->online.dead_killer,NET_SNAP_NO_PLAYER,sizeof r->online.dead_killer);
    memset(r->online.local_slots,WPN_TYPES,sizeof r->online.local_slots);
    r->online.local_slots[0]=WPN_RIFLE; r->online.local_slots[1]=WPN_PISTOL;
    weapon.kind=WPN_RIFLE; weapon.slots[WPN_RIFLE].owned=weapon.slots[WPN_PISTOL].owned=1;
    memset(r->online.arms.slot_kind,WPN_TYPES,sizeof r->online.arms.slot_kind);
    r->online.arms.slot_kind[0]=WPN_PISTOL; r->online.arms.slot_kind[1]=WPN_RIFLE;
    r->online.arms.weapon.kind=WPN_PISTOL;
    r->online.arms.weapon.slots[WPN_PISTOL].owned=1;
    r->online.remote_buttons=NET_INPUT_FIRE|NET_INPUT_RELOAD;
    gameplay.player=(gameplay_player_t){.health=25,.shield=250,.camo=.75f,.camo_ticks=4,.over_charging=1,.crouched=1};
    gameplay.player_pos[0]=-3; gameplay.player_pos[1]=2; gameplay.player_pos[2]=1;
    gameplay.player_vel[0]=.125f; gameplay.player_vel[2]=-.0625f;
    yaw=.7f; pitch=-.2f;
    gameplay.actors[4]=(gameplay_actor_t){.occupied=1,.pos={5,-2,1},.vel={-.125f,.0625f,0},
        .yaw=1.1f,.max_body=75,.health=37.5f,.max_shield=90,.shield=22.5f};
    r->pitch[0]=.3f;
}

static void producer_and_receive(void) {
    mp_run_t host, guest;
    setup(&host);
    controls_out_t co={.held=(1u<<ACT_FIRE),.pressed=(1u<<ACT_JUMP)|(1u<<ACT_MELEE)};
    mp_level_snapshot_send(&co);
    CHECK(sent==1 && sent_len==78);
    memset(&guest,0,sizeof guest); guest.online.ticket=host.online.ticket; guest.online.ticket.role=NET_ROLE_GUEST;
    CHECK(mp_snapshot_local(&guest.online.snapshot,NET_ROLE_GUEST,0)==NULL);
    mp_run=&guest; incoming_kind=NET_K_SNAP; incoming_len=sent_len; memcpy(incoming,packet,sent_len);
    mp_level_poll();
    CHECK(accepted==1 && guest.online.snapshot.clock.tick==10 && guest.match.game.tick==0);
    const net_snap_player_t *local=mp_snapshot_local(&guest.online.snapshot,NET_ROLE_GUEST,0);
    const net_snap_player_t *remote=mp_snapshot_local(&guest.online.snapshot,NET_ROLE_GUEST,1);
    CHECK(local && remote && local->player==1 && remote->player==0);
    CHECK(local->pos[0]==5 && remote->pos[0]==-3);
    CHECK(NEAR(local->body,.5f) && NEAR(local->shield,.25f));
    CHECK(NEAR(remote->body,.25f) && NEAR(remote->shield,2.5f));
    CHECK(NEAR(local->vel[0],-.125f) && NEAR(remote->vel[2],-.0625f));
    CHECK(NEAR(local->yaw,1.1f) && NEAR(local->pitch,.3f));
    CHECK(NEAR(remote->yaw,.7f) && NEAR(remote->pitch,-.2f));
    CHECK(local->weapon==0 && remote->weapon==0);  /* slot zero for different weapon kinds */
    CHECK(local->buttons==(NET_INPUT_FIRE|NET_INPUT_RELOAD));
    CHECK(remote->buttons==(NET_INPUT_FIRE|NET_INPUT_JUMP|NET_INPUT_MELEE|NET_INPUT_CROUCH));
    CHECK(local->flags & NET_SNAP_SHIELD_CHARGING);
    CHECK((remote->flags & NET_SNAP_SHIELD_OVER_CHARGING) && !(remote->flags & NET_SNAP_SHIELD_CHARGING));
    CHECK(remote->unit_flags==NET_SNAP_CAMOUFLAGED && shz_fabsf(remote->camo-.75f)<.003f);
    CHECK(!(local->flags & NET_SNAP_PREDICTED) && !local->predicted_time);
    CHECK(mp_snapshot_local(&guest.online.snapshot,NET_ROLE_HOST,0)->player==0);
    CHECK(mp_snapshot_slot(NET_ROLE_GUEST,0)==1 && mp_snapshot_slot(NET_ROLE_GUEST,1)==0);
    CHECK(mp_snapshot_slot(NET_ROLE_HOST,0)==0 && mp_snapshot_slot(NET_ROLE_HOST,1)==1);
    CHECK(mp_snapshot_slot(NET_ROLE_GUEST,NET_SNAP_NO_PLAYER)==-1 && mp_snapshot_slot(99,0)==-1);
    CHECK(!mp_snapshot_local(&guest.online.snapshot,NET_ROLE_GUEST,2));
    mp_level_poll(); CHECK(accepted==1);  /* duplicate */
    net_put32(incoming,11); incoming_kind=NET_K_INPUT; mp_level_poll(); CHECK(accepted==1);
    incoming_kind=NET_K_SNAP; link_run=0; mp_level_poll(); CHECK(accepted==1 && !mp_leave);
    link_run=1; guest.online.ticket.nonce=8; mp_level_poll(); CHECK(accepted==1 && mp_leave && campaign_error[0]);
    mp_leave=0; guest.online.ticket.nonce=7; mp_mode=1; mp_level_poll(); CHECK(accepted==1);
    mp_mode=2; guest.online.ticket.role=NET_ROLE_HOST; mp_level_poll(); CHECK(accepted==1);
    guest.online.ticket.role=NET_ROLE_GUEST; mp_level_poll(); CHECK(accepted==2);
    memset(incoming,0,sizeof incoming); CHECK(guest.online.snapshot.wire[1].pos[0]==5);  /* owns decoded copy */
    /* Inbox receipt did not mutate either live body's health or match rules. */
    CHECK(gameplay.player.health==25 && gameplay.actors[4].health==37.5f && guest.match.game.tick==0);
}

static void atomic_pairs(void) {
    mp_snapshot_t s; mp_snapshot_reset(&s);
    net_snap_player_t players[2]={{.player=1,.killer=0,.weapon=-1,.pos={1,2,3}},
                                  {.player=0,.killer=NET_SNAP_NO_PLAYER,.weapon=1,.pos={4,5,6}}};
    uint8_t data[NET_MAX_PAYLOAD];
    unsigned n=net_snap_put(data,100,players,2);
    CHECK(mp_snapshot_take(&s,data,n) && s.clock.tick==100 && s.wire[0].pos[0]==4 && s.wire[1].pos[0]==1);
    CHECK(mp_snapshot_slot(NET_ROLE_GUEST,s.wire[1].killer)==1);  /* killer wire zero is guest's remote actor */
    const mp_snapshot_t before=s;
    CHECK(!mp_snapshot_take(&s,NULL,n) && !mp_snapshot_take(&s,data,0) && !mp_snapshot_take(&s,data,n-1));
    CHECK(!mp_snapshot_take(&s,data,NET_SNAP_HEAD_BYTES+NET_SNAP_PLAYER_BYTES));
    CHECK(!mp_snapshot_take(&s,data,n) && !memcmp(&s,&before,sizeof s));
    net_put32(data,99); CHECK(!mp_snapshot_take(&s,data,n));
    net_put32(data,100+0x80000000u); CHECK(!mp_snapshot_take(&s,data,n));
    /* A malicious future tick with a bad SECOND player must not poison time. */
    net_put32(data,1000); net_put32(data+NET_SNAP_HEAD_BYTES+NET_SNAP_PLAYER_BYTES+4,0x7fc00000u);
    CHECK(!mp_snapshot_take(&s,data,n) && !memcmp(&s,&before,sizeof s));
    n=net_snap_put(data,101,players,2); CHECK(mp_snapshot_take(&s,data,n) && s.clock.tick==101);
    mp_snapshot_t stable=s;
    for (unsigned bad=0;bad<5;bad++) {
        n=net_snap_put(data,102,players,2);
        uint8_t *second=data+NET_SNAP_HEAD_BYTES+NET_SNAP_PLAYER_BYTES;
        if (bad==0) second[0]=1;        /* duplicate: wire zero missing */
        if (bad==1) second[0]=2;        /* foreign player */
        if (bad==2) second[2]=2;        /* foreign killer */
        if (bad==3) second[30]=4;       /* invalid weapon slot */
        if (bad==4) net_put32(second+8,0x7f800000u);
        CHECK(!mp_snapshot_take(&s,data,n) && !memcmp(&s,&stable,sizeof s));
    }
    n=net_snap_put(data,102,players,2); CHECK(mp_snapshot_take(&s,data,n));
    s.clock.tick=0xfffffffeu; n=net_snap_put(data,2,players,2);
    CHECK(mp_snapshot_take(&s,data,n) && s.clock.tick==2);
    mp_snapshot_reset(&s); n=net_snap_put(data,0,players,2); CHECK(mp_snapshot_take(&s,data,n) && s.clock.tick==0);
}

static void sender_policy(void) {
    mp_run_t r; setup(&r); controls_out_t co={0};
    r.online.ticket.peer_link=NET_LINK_MODEM;
    for (int t=0;t<30;t++) { r.match.game.tick=t; mp_level_snapshot_send(&co); mp_level_snapshot_send(&co); }
    CHECK(sent==10);  /* modem 10 Hz and no duplicate rendered-frame sends */
    r.match.game.tick=1001; mp_level_snapshot_send(&co); mp_level_snapshot_send(&co); CHECK(sent==11);
    r.match.game.tick=1000; mp_level_snapshot_send(&co); CHECK(sent==11);
    net_rate_reset(&r.online.snapshot_rate); r.online.ticket.peer_link=NET_LINK_BBA; sent=0;
    for (int t=0;t<30;t++) { r.match.game.tick=t; mp_level_snapshot_send(&co); }
    CHECK(sent==30);
    net_rate_reset(&r.online.snapshot_rate); r.online.ticket.peer_link=0; sent=0;
    for (int t=0;t<30;t++) { r.match.game.tick=t; mp_level_snapshot_send(&co); }
    CHECK(sent==10);  /* unknown peer never inferred BBA */
    r.match.game.tick=100; const unsigned prev=sent;
    link_run=0; mp_level_snapshot_send(&co); link_run=1;
    r.online.ticket.nonce=8; mp_level_snapshot_send(&co); r.online.ticket.nonce=7;
    mp_mode=1; mp_level_snapshot_send(&co); mp_mode=2;
    mp_leave=1; mp_level_snapshot_send(&co); mp_leave=0;
    r.ready=0; mp_level_snapshot_send(&co); r.ready=1;
    r.match.game.count=3; mp_level_snapshot_send(&co); r.match.game.count=2;
    r.online.ticket.role=NET_ROLE_GUEST; mp_level_snapshot_send(&co); r.online.ticket.role=NET_ROLE_HOST;
    mp_level_snapshot_send(NULL); mp_run=NULL; mp_level_snapshot_send(&co); mp_run=&r;
    CHECK(sent==prev); mp_level_snapshot_send(&co); CHECK(sent==prev+1);
}

static void loadout_and_death_fields(void) {
    mp_run_t r; setup(&r); controls_out_t co={0}; net_snap_player_t s[2];
    weapon.slots[WPN_RIFLE].owned=0; weapon.slots[WPN_SHOTGUN].owned=1; weapon.kind=WPN_SHOTGUN;
    mp_level_snapshot_players(&r,&co,s);
    CHECK(s[0].weapon==0 && r.online.local_slots[0]==WPN_SHOTGUN && r.online.local_slots[1]==WPN_PISTOL);
    weapon.kind=WPN_PISTOL; mp_level_snapshot_players(&r,&co,s); CHECK(s[0].weapon==1);
    weapon.slots[WPN_PISTOL].owned=0; mp_level_snapshot_players(&r,&co,s); CHECK(s[0].weapon==NET_INPUT_NONE);
    r.online.local_slots[0]=r.online.local_slots[1]=WPN_SHOTGUN;
    mp_weapon_slots_sync(r.online.local_slots,&weapon);
    CHECK(r.online.local_slots[0]==WPN_SHOTGUN && r.online.local_slots[1]==WPN_TYPES);
    gameplay.player.shield=0; gameplay.player.over_charging=0;
    gameplay.actors[4].max_body=gameplay.actors[4].max_shield=0;
    mp_level_snapshot_players(&r,&co,s);
    CHECK((s[0].flags & NET_SNAP_SHIELD_DEPLETED) && !(s[0].flags & NET_SNAP_SHIELD_CHARGING));
    CHECK(s[1].body==0 && s[1].shield==0 && (s[1].flags & NET_SNAP_SHIELD_DEPLETED));
    r.match.game.p[1].alive=0; r.online.dead_killer[1]=0; r.online.dead_flags[1]=NET_SNAP_FRIENDLY_FIRE;
    mp_level_snapshot_players(&r,&co,s);
    CHECK(s[1].killer==0 && s[1].flags==NET_SNAP_FRIENDLY_FIRE && !s[1].buttons && s[1].weapon==NET_INPUT_NONE);
    r.match.game.p[1].alive=1; mp_level_snapshot_players(&r,&co,s);
    CHECK(s[1].killer==NET_SNAP_NO_PLAYER && (s[1].flags & NET_SNAP_ALIVE) && !(s[1].flags & NET_SNAP_FRIENDLY_FIRE));
    actor_slot=-1; r.online.dead_killer[1]=NET_SNAP_NO_PLAYER; r.online.dead_flags[1]=0;
    gameplay.player.dead=1; mp_level_snapshot_players(&r,&co,s); CHECK(!s[0].flags && !s[1].flags);
}

static void deliver(mp_run_t *host,mp_run_t *guest,int tick) {
    const unsigned before=sent;
    controls_out_t co={0}; mp_run=host; host->match.game.tick=tick; mp_level_snapshot_send(&co);
    CHECK(sent==before+1 && sent_len==MP_AUTH_BYTES && !mp_leave);
    memcpy(incoming,packet,sent_len); incoming_len=sent_len; incoming_kind=NET_K_SNAP;
    mp_run=guest; mp_level_poll();
}

static void authority_stream(void) {
    mp_run_t host,guest; setup(&host);
    host.online.ticket.proto=NET_PROTO; host.online.ticket.match.seed=0x12345678;
    memset(&guest,0,sizeof guest); guest.online.ticket=host.online.ticket; guest.online.ticket.role=NET_ROLE_GUEST;
    host.match.game.p[0].score=-3; host.match.game.p[0].suicides=3;
    host.match.game.p[1].score=8; host.match.game.p[1].kills=9; host.match.game.p[1].deaths=2;
    host.match.game.p[1].betrayals=1; host.match.game.p[1].speed=.9f;
    host.match.game.team_score[0]=-3; host.match.game.team_score[1]=8;
    weapon.mag=17; weapon.reserve=321; weapon.heat=.5f; weapon.age=.75f; weapon.overheated=1;
    weapon.slots[WPN_RIFLE].mag=999; weapon.slots[WPN_RIFLE].reserve=999;  /* stale active cache */
    weapon.slots[WPN_PISTOL].mag=7; weapon.slots[WPN_PISTOL].reserve=42;
    weapon.reload_t=1.5f; weapon.cooldown=.1f; weapon.charge_t=.5f; zoom_level=1;
    gameplay.player.grenades=2; gameplay.player.plasma_grenades=3; gameplay.player.grenade_type=1;
    host.gren[0]=2; host.online.arms.zoom=-1;
    host.online.authority.player[1].plasma=1;host.online.authority.player[1].grenade_type=1;
    player_throw.state=GTHROW_ENDING;host.gthrow[0].state=GTHROW_IN_HAND;
    deliver(&host,&guest,10); CHECK(accepted==1 && guest.online.snapshot.clock.tick==10);
    CHECK(guest.online.snapshot.wire[0].unit_flags&MP_AUTH_THROWING);
    CHECK(guest.online.snapshot.wire[1].unit_flags&MP_AUTH_THROWING);
    net_snap_player_t poses[NET_MAX_PLAYERS];controls_out_t controls={0};
    host.online.ticket.proto=NET_PROTO_LEGACY;mp_level_snapshot_players(&host,&controls,poses);
    CHECK(!(poses[0].unit_flags&MP_AUTH_THROWING) && !(poses[1].unit_flags&MP_AUTH_THROWING));
    host.online.ticket.proto=NET_PROTO;
    player_throw.state=host.gthrow[0].state=GTHROW_WAIT_RELEASE;
    mp_level_snapshot_players(&host,&controls,poses);
    CHECK(!(poses[0].unit_flags&MP_AUTH_THROWING) && !(poses[1].unit_flags&MP_AUTH_THROWING));
    const mp_authority_t *a=&guest.online.authority;
    CHECK(a->rules_tick==10 && !a->over && a->team_score[0]==-3 && a->team_score[1]==8);
    const mp_authority_player_t *local=mp_authority_local(a,&guest.online.snapshot,NET_ROLE_GUEST,0);
    const mp_authority_player_t *remote=mp_authority_local(a,&guest.online.snapshot,NET_ROLE_GUEST,1);
    CHECK(local->life==1 && local->score==8 && local->kills==9 && local->deaths==2 && local->betrayals==1 && local->speed==.9f);
    CHECK(remote->score==-3 && remote->suicides==3 && remote->weapon[0].kind==WPN_RIFLE);
    CHECK(remote->weapon[0].mag==17 && remote->weapon[0].reserve==321 && remote->weapon[0].overheated);
    CHECK(remote->weapon[0].heat==128 && remote->weapon[0].age==191);
    CHECK(remote->weapon[1].kind==WPN_PISTOL && remote->weapon[1].mag==7 && remote->weapon[1].reserve==42);
    CHECK(remote->reload_ticks==45 && remote->cooldown_ticks==3 && remote->charge_ticks==15 && remote->zoom==1);
    CHECK(remote->grenades==2 && remote->plasma==3 && remote->grenade_type==1 && local->grenades==2);
    CHECK(local->plasma==1 && local->grenade_type==1);   /* host-owned remote selection/counts survive the producer */
    /* Every dead packet lost: a new live unit still has a new identity, plus
     * authoritative score/deaths. No event receipt is needed to repair state. */
    mp_authority_spawn(&host.online.authority,1); host.match.game.p[1].deaths++;
    host.match.game.p[0].kills++; host.match.game.p[0].score++;
    deliver(&host,&guest,13); CHECK(accepted==2 && a->player[1].life==2 && a->player[1].deaths==3 && a->player[0].score==-2);
    const mp_snapshot_t good_pose=guest.online.snapshot; const mp_authority_t good_state=*a;
    /* Invalid metadata at a future tick cannot commit the valid pose prefix. */
    for (unsigned bad=0;bad<18;bad++) {
        memcpy(incoming,packet,sent_len); net_put32(incoming,1000);
        uint8_t *e=incoming+MP_AUTH_POSE_BYTES; net_put32(e+12,1000);
        uint8_t *p=e+MP_AUTH_HEAD_BYTES+MP_AUTH_PLAYER_BYTES;
        if (bad==0) e[2]=99;
        if (bad==1) e[3]=2;
        if (bad==2) net_put32(e+4,8);   /* previous/foreign session */
        if (bad==3) net_put32(e+8,42);  /* previous match seed */
        if (bad==4) net_put32(p+12,0x7fc00000u);
        if (bad==5) p[44]=2;
        if (bad==6) p[24]=WPN_TYPES;    /* empty is canonically FF */
        if (bad==7) net_put32(p,1);    /* regressing life even with fresh tick */
        if (bad==8) p[31]=p[24];       /* duplicate weapon kind */
        if (bad==9) net_put32(p+8,UINT32_MAX); /* negative respawn timer */
        if (bad==10) net_put32(p+12,0x7f800000u);
        if (bad==11) net_put_f32(p+12,0.0f);
        if (bad==12) p[46]=2;          /* invalid grenade type */
        if (bad==13) p[47]=0xfe;       /* zoom below NONE */
        if (bad==14) net_put16(e+16,1); /* postgame time while game is active */
        if (bad==15) net_put32(e+12,999); /* inconsistent pose/rules clocks */
        if (bad==16) incoming[NET_SNAP_HEAD_BYTES+NET_SNAP_PLAYER_BYTES+30]=2; /* uncarried selected slot */
        if (bad==17) {p[24]=0xff; net_put16(p+25,1);} /* empty inventory with ammo */
        mp_level_poll(); CHECK(accepted==2 && !memcmp(&guest.online.snapshot,&good_pose,sizeof good_pose) && !memcmp(a,&good_state,sizeof good_state));
    }
    memcpy(incoming,packet,sent_len); net_put32(incoming,1000);
    incoming_len=MP_AUTH_POSE_BYTES; mp_level_poll(); CHECK(accepted==2); /* fresh legacy pose cannot downgrade v3 */
    incoming_len=sent_len; guest.online.ticket.proto=NET_PROTO_LEGACY; mp_level_poll(); CHECK(accepted==2); /* legacy cannot consume v3 */
    guest.online.ticket.proto=NET_PROTO;
    host.match.game.p[1].alive=0; host.match.game.p[1].respawn_timer=90;
    deliver(&host,&guest,14); CHECK(accepted==3 && a->player[1].respawn==90 && !(guest.online.snapshot.wire[1].flags&NET_SNAP_ALIVE));
    host.match.game.p[1].alive=1; host.match.game.p[1].respawn_timer=0;
    deliver(&host,&guest,15); CHECK(accepted==3);  /* death->alive without a new life is invalid */
    mp_authority_spawn(&host.online.authority,1);
    deliver(&host,&guest,16); CHECK(accepted==4 && a->player[1].life==3);
    /* Rules clock freezes after game over; stream clock must keep advancing so
     * repeated final scores/postgame phase can repair a lost final packet. */
    host.match.game.over=1; host.end_ticks=5; deliver(&host,&guest,16);
    CHECK(accepted==5 && a->over && a->rules_tick==16 && a->end_ticks==5 && guest.online.snapshot.clock.tick==21);
    host.end_ticks=6; deliver(&host,&guest,16); CHECK(accepted==6 && guest.online.snapshot.clock.tick==22);
    /* Counter wrap never emits the unspawned sentinel. */
    host.online.authority.player[1].life=UINT32_MAX; guest.online.authority.player[1].life=UINT32_MAX;
    mp_authority_spawn(&host.online.authority,1); CHECK(host.online.authority.player[1].life==1);
    host.end_ticks=7; deliver(&host,&guest,16); CHECK(accepted==7 && a->player[1].life==1);
    /* A host programming error fails explicitly instead of emitting a partial
     * state. No packet/scheduler backlog is generated after the failure. */
    host.match.game.p[0].speed=0; host.end_ticks=8;
    mp_run=&host; controls_out_t co={0}; const unsigned before=sent;
    mp_level_snapshot_send(&co);
    CHECK(mp_leave && campaign_error[0] && sent==before);
}

int main(void) {
    producer_and_receive(); atomic_pairs(); sender_policy(); loadout_and_death_fields(); authority_stream();
    puts("PASS match snapshots: production stream, atomic v3 authority, missed-life repair, inventory, scores, legacy and cadence");
    return 0;
}

#include "net/opence_authority.h"
#include <stdio.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; fprintf(stderr,"line%d: %s\n",__LINE__,#x); } } while (0)
enum { U0=0x10001,U1=0x10002,W0=0x20003,W1=0x20004,D0=0x30001,D1=0x30002 };
typedef struct {
    opence_authority_object_t object[4];
    opence_authority_inventory_state_t inventory[2];
    opence_authority_inventory_plan_t last_plan;
    unsigned present, applied, damage, kills, fallback, stats, rules, pickups, notices;
    int fail_resolve, fail_read, fail_limits, fail_apply, stale_apply, stale_fallback;
} fixture_t;
static opence_authority_t auth;
static fixture_t f;
static opence_player_state_t players;
static void p16(uint8_t *p,unsigned x){p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);}
static void p32(uint8_t *p,uint32_t x){p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8);p[2]=(uint8_t)(x>>16);p[3]=(uint8_t)(x>>24);}
static int resolve(void *user,int32_t id,opence_authority_object_t *out) {
    fixture_t *s=user;
    if(s->fail_resolve) return -1;
    for(unsigned i=0;i<4;i++) if((s->present&(1u<<i)) && s->object[i].id==id){*out=s->object[i];return 1;}
    return 0;
}
static int read_inv(void *user,const opence_authority_object_t *o,opence_authority_inventory_state_t *v) {
    fixture_t *s=user;if(s->fail_read)return -1;
    if(o->local_unit>=2)return 0;
    *v=s->inventory[o->local_unit];return 1;
}
static int limits(void *user,const opence_authority_object_t *o,opence_authority_weapon_limits_t *v) {
    fixture_t *s=user;(void)o;if(s->fail_limits)return -1;
    *v=(opence_authority_weapon_limits_t){{300,100},{60,5},2};return 1;
}
static int apply(void *user,const opence_authority_object_t *o,const opence_authority_inventory_plan_t *p) {
    fixture_t *s=user;if(s->fail_apply)return -1;if(s->stale_apply)return 0;
    opence_inventory_t *v=&s->inventory[o->local_unit].inventory;s->last_plan=*p;s->applied++;
    for(unsigned i=0;i<4;i++) {
        if(p->slot_mask&(1u<<i))v->weapon_ids[i]=p->inventory.weapon_ids[i];
        if(p->ammo_mask&(1u<<i)) {
            memcpy(v->rounds_total[i],p->inventory.rounds_total[i],sizeof v->rounds_total[i]);
            memcpy(v->rounds_loaded[i],p->inventory.rounds_loaded[i],sizeof v->rounds_loaded[i]);
            v->age[i]=p->inventory.age[i];
        }
    }
    for(unsigned i=0;i<2;i++)if(p->grenade_mask&(1u<<i))v->grenades[i]=p->inventory.grenades[i];
    if(p->select_weapon)v->current_weapon=p->inventory.current_weapon;
    return 1;
}
static int stats(void *u,unsigned slot,const opence_player_statistics_t *v){(void)slot;(void)v;((fixture_t*)u)->stats++;return 1;}
static int rules(void *u,unsigned slot,const opence_slayer_player_t *v){(void)slot;(void)v;((fixture_t*)u)->rules++;return 1;}
static int pickup(void *u,unsigned slot,const opence_pickup_t *v){(void)slot;(void)v;((fixture_t*)u)->pickups++;return 1;}
static int damage(void *u,const opence_damage_event_t *v,const opence_authority_object_t *o){
    fixture_t *s=u;s->damage++;
    if(v->kind==OPENCE_DAMAGE_KILL){CHECK(o!=NULL);s->object[o->local_unit].alive=0;s->kills++;}
    return 1;
}
static int fallback(void *u,unsigned slot,const opence_authority_object_t *o){
    fixture_t *s=u;CHECK(slot<2);if(s->stale_fallback)return 0;s->object[o->local_unit].alive=0;s->fallback++;return 1;
}
static int notice(void *u,const opence_host_notice_t *v){CHECK(v->text[0]=='A');((fixture_t*)u)->notices++;return 1;}
static const opence_authority_ops_t ops={resolve,read_inv,limits,apply,stats,rules,pickup,damage,fallback,notice,NULL,NULL,NULL,NULL,NULL};
static void reset(void) {
    memset(&f,0,sizeof f);memset(&players,0,sizeof players);f.present=15;
    f.object[0]=(opence_authority_object_t){U0,0x40001,1,0,OPENCE_AUTH_BIPED,17,1,0};
    f.object[1]=(opence_authority_object_t){U1,0x40001,2,1,OPENCE_AUTH_BIPED,99,1,0};
    f.object[2]=(opence_authority_object_t){W0,D0,3,2,OPENCE_AUTH_WEAPON,17,1,0};
    f.object[3]=(opence_authority_object_t){W1,D1,4,3,OPENCE_AUTH_WEAPON,17,1,0};
    players.active=1;players.content_revision=7;players.roster[0]=17;players.roster[1]=99;players.count=2;
    for(unsigned i=0;i<2;i++){
        f.inventory[i].inventory.unit_id=i?U1:U0;f.inventory[i].inventory.current_weapon=-1;
        for(unsigned j=0;j<4;j++){f.inventory[i].inventory.weapon_ids[j]=-1;f.inventory[i].fired_tick[j]=-1;}
        opence_player_inbox_t *b=&players.player[i];b->native_id=i?U1:U0;b->local_generation=i+1;
        b->valid=OPENCE_PLAYER_BOUND|OPENCE_PLAYER_CLOCK|OPENCE_PLAYER_WIRE;
        b->unit.player=players.roster[i];b->unit.flags=OPENCE_UNIT_ALIVE;b->host_tick=1;
    }
    CHECK(opence_authority_begin(&auth,1,7,players.roster,(const uint8_t[2]){0,0},2,0,&ops,&f));
    for(unsigned i=0;i<2;i++)CHECK(opence_authority_units(&auth,&players,i,0)==1);
}
static opence_dist_view_t inventory(uint8_t b[64],int32_t tick,int32_t second) {
    memset(b,0,64);p32(b,U0);b[4]=2;b[5]=1;b[6]=0;
    p32(b+8,W0);p32(b+12,(uint32_t)second);p32(b+16,UINT32_MAX);p32(b+20,UINT32_MAX);
    p16(b+24,400);p16(b+26,200);p16(b+40,70);p16(b+42,9);p16(b+56,123);
    return(opence_dist_view_t){b,64,tick,OPENCE_DIST_INVENTORIES,1};
}
static opence_dist_view_t damage_view(uint8_t b[108],int kind,int32_t tick) {
    opence_hit_report_t hit;memset(&hit,0,sizeof hit);
    hit.target_id=U1;hit.damage.definition_id=0x70001;hit.damage.owner_player=17;
    hit.damage.owner_team=-1;hit.damage.owner_object_id=U0;hit.damage.scale=hit.damage.multiplier=1;
    hit.damage.material_type=-1;hit.node=hit.region=hit.material=-1;
    uint8_t packed[108];CHECK(opence_dist_encode_hit(packed,sizeof packed,&hit)==108);
    memset(b,0,108);b[0]=(uint8_t)kind;b[1]=17;p32(b+4,U1);memcpy(b+8,packed+4,68);
    p16(b+98,65535);p16(b+100,65535);p16(b+102,65535);
    if(kind==OPENCE_DAMAGE_PLAYER_EFFECT)p32(b+4,UINT32_MAX);
    return(opence_dist_view_t){b,108,tick,OPENCE_DIST_DAMAGE,1};
}
static opence_dist_view_t action_view(uint8_t b[24],int32_t tick,int32_t update,uint16_t newest,uint16_t older) {
    memset(b,0,24);p32(b,(uint32_t)update);b[4]=99;b[5]=7;b[6]=b[7]=b[8]=255;
    p16(b+16,newest);p16(b+18,older);p16(b+20,0);p16(b+22,0);
    return(opence_dist_view_t){b,24,tick,OPENCE_DIST_ACTIONS,1};
}
static void inventory_history(void) {
    reset();uint8_t b[64];opence_dist_view_t v=inventory(b,1,-1);
    CHECK(opence_authority_take(&auth,&v,0,6,0)==1);
    CHECK(f.last_plan.slot_mask==1 && f.inventory[0].inventory.current_weapon==0);
    CHECK(f.inventory[0].inventory.rounds_total[0][0]==300 && f.inventory[0].inventory.rounds_loaded[0][0]==60);
    CHECK(f.inventory[0].inventory.rounds_total[0][1]==100 && f.inventory[0].inventory.rounds_loaded[0][1]==5);
    CHECK(opence_authority_tick(&auth,&players,1,6)==1);
    f.inventory[0].inventory.rounds_loaded[0][0]=59;f.inventory[0].fired_tick[0]=1;
    f.inventory[0].inventory.grenades[0]=1;
    CHECK(opence_authority_tick(&auth,&players,2,6)==1);
    v.tick=2;CHECK(opence_authority_take(&auth,&v,2,6,0)==1);
    CHECK(!(f.last_plan.ammo_mask&1) && !(f.last_plan.grenade_mask&1));
    CHECK(f.inventory[0].inventory.rounds_loaded[0][0]==59 && f.inventory[0].inventory.grenades[0]==1);
    b[4]=0;v.tick=3;CHECK(opence_authority_take(&auth,&v,3,6,0)==1);
    CHECK(f.inventory[0].inventory.grenades[0]==0);
    /* Strict >ceil(6)+3+2: at elapsed11 still protected, elapsed12 settles. */
    v.tick=4;CHECK(opence_authority_take(&auth,&v,13,6,0)==1);CHECK(!(f.last_plan.ammo_mask&1));
    v.tick=5;CHECK(opence_authority_take(&auth,&v,14,6,0)==1);CHECK(f.last_plan.ammo_mask&1);
    CHECK(f.inventory[0].fired_tick[0]==1); /* callback never reset weapon timers */
    f.inventory[0].reloading[0][0]=1;CHECK(opence_authority_rebase(&auth,14));
    CHECK(opence_authority_tick(&auth,&players,15,6)==1);CHECK(auth.own.weapon_tick[0]==15);
    CHECK(opence_authority_tick(&auth,&players,15,6)==OPENCE_AUTH_INVALID);
}
static void inventory_selection_after_drop(void) {
    uint8_t b[64]; reset();
    f.inventory[0].inventory.weapon_ids[0]=W0;
    f.inventory[0].inventory.weapon_ids[1]=W1;
    f.inventory[0].inventory.current_weapon=0;
    opence_dist_view_t v=inventory(b,1,W1); b[6]=1;
    CHECK(opence_authority_take(&auth,&v,0,6,0)==1);
    CHECK(!f.last_plan.select_weapon); /* unchanged local choice wins */
    p32(b+8,W1); p32(b+12,W0); v.tick=2;
    CHECK(opence_authority_take(&auth,&v,0,6,0)==1);
    CHECK(f.last_plan.select_weapon && f.last_plan.inventory.current_weapon==1);
    /* Replacement at the SAME current/host index still empties current
     * before native desired-selection logic runs. */
    reset(); f.inventory[0].inventory.weapon_ids[0]=W0;
    f.inventory[0].inventory.current_weapon=0;
    v=inventory(b,1,-1); p32(b+8,W1);
    CHECK(opence_authority_take(&auth,&v,0,6,0)==1);
    CHECK(f.last_plan.select_weapon && f.last_plan.inventory.current_weapon==0);
    /* Available earlier slot releases current from a later slot whose wanted
     * replacement is not constructed yet. Native current still becomesNONE. */
    reset(); f.inventory[0].inventory.weapon_ids[1]=W1;
    f.inventory[0].inventory.current_weapon=1; f.present&=~4u;
    v=inventory(b,1,W0); p32(b+8,W1); b[6]=1;
    CHECK(opence_authority_take(&auth,&v,0,6,0)==2);
    CHECK(f.last_plan.slot_mask==1 && f.last_plan.select_weapon);
    CHECK(f.last_plan.inventory.current_weapon==1);
}
static void deferred_and_pickup(void) {
    reset();uint8_t b[64];opence_dist_view_t v=inventory(b,1,W1);b[6]=1;f.present&=~8u;
    CHECK(opence_authority_take(&auth,&v,0,6,0)==2);CHECK(auth.retry_count==1);
    CHECK(f.inventory[0].inventory.weapon_ids[0]==W0 && f.inventory[0].inventory.weapon_ids[1]==-1);
    p32(b+8,UINT32_MAX); /* borrowed frame dies: retry must retain original */
    f.present|=8;CHECK(opence_authority_tick(&auth,&players,1,6)==1);CHECK(auth.retry_count==0);
    CHECK(f.inventory[0].inventory.weapon_ids[0]==W0 && f.inventory[0].inventory.weapon_ids[1]==W1);
    /* Own choice retained when host asks another slot. */
    f.inventory[0].inventory.current_weapon=0;
    v=inventory(b,2,W1);b[6]=1;CHECK(opence_authority_take(&auth,&v,1,6,0)==1);
    CHECK(f.inventory[0].inventory.current_weapon==0);
    uint8_t pb[8]={17,OPENCE_PICKUP_WEAPON,1,0};p32(pb+4,D1);
    opence_dist_view_t pv={pb,8,2,OPENCE_DIST_PICKUPS,1};CHECK(opence_authority_take(&auth,&pv,1,6,0)==1);
    CHECK(opence_authority_tick(&auth,&players,2,6)==1);CHECK(f.inventory[0].inventory.current_weapon==1);
    /* #494: the same pick, but the unit's life is stale when the weapon select applies (the game says 0): dropped, the match goes on */
    reset();v=inventory(b,1,W1);b[6]=1;CHECK(opence_authority_take(&auth,&v,0,6,0)==1);
    f.inventory[0].inventory.current_weapon=0;
    v=inventory(b,2,W1);b[6]=1;CHECK(opence_authority_take(&auth,&v,1,6,0)==1);
    CHECK(opence_authority_take(&auth,&pv,1,6,0)==1);CHECK(auth.picked.definition!=-1);
    f.stale_apply=1;CHECK(opence_authority_tick(&auth,&players,2,6)>=0);
    CHECK(auth.active && auth.picked.definition==-1 && f.inventory[0].inventory.current_weapon==0);
    f.stale_apply=0;
    reset();v=inventory(b,1,W1);f.present&=~8u;
    CHECK(opence_authority_take(&auth,&v,0,6,0)==2);CHECK(opence_authority_rebase(&auth,89));
    CHECK(opence_authority_tick(&auth,&players,90,6)==1);CHECK(auth.retry_count==0);
    reset();v=inventory(b,1,W1);f.present&=~8u;
    CHECK(opence_authority_take(&auth,&v,0,6,0)==2);f.object[0].generation=99;
    CHECK(opence_authority_tick(&auth,&players,1,6)==1);CHECK(auth.retry_count==0);
}
static void death_and_replay(void) {
    reset();players.player[1].unit.flags=0;
    CHECK(opence_authority_units(&auth,&players,1,10)==2);CHECK(auth.player[1].dead_since==10);
    for(int t=11;t<=26;t++)CHECK(opence_authority_tick(&auth,&players,t,6)==1);
    CHECK(f.fallback==0); /* elapsed local ticks alone do not invent host observation */
    players.player[1].host_tick=20;
    CHECK(opence_authority_units(&auth,&players,1,26)==1);CHECK(f.fallback==1);
    CHECK(opence_authority_units(&auth,&players,1,27)==0 && f.fallback==1);
    /* #494: the dead player left before the fallback kill (the game has no such player: 0): dropped, the match goes on */
    reset();players.player[1].unit.flags=0;f.stale_fallback=1;
    CHECK(opence_authority_units(&auth,&players,1,10)==2);players.player[1].host_tick=20;
    CHECK(opence_authority_units(&auth,&players,1,26)==OPENCE_AUTH_IGNORED && auth.active && !auth.player[1].death_pending && f.fallback==0);
    reset();players.player[1].unit.flags=0;CHECK(opence_authority_units(&auth,&players,1,10)==2);
    players.player[1].unit.flags=OPENCE_UNIT_ALIVE;CHECK(opence_authority_units(&auth,&players,1,24)==1);
    CHECK(!auth.player[1].death_pending);
    uint8_t d[108];opence_dist_view_t v=damage_view(d,OPENCE_DAMAGE_KILL,40);
    CHECK(opence_authority_take(&auth,&v,40,6,0)==1 && f.kills==1);
    CHECK(opence_authority_take(&auth,&v,40,6,0)==0 && f.kills==1);
    reset();v=damage_view(d,OPENCE_DAMAGE_AFTERMATH,100);
    CHECK(opence_authority_take(&auth,&v,100,6,1)==1);
    v.tick=90;CHECK(opence_authority_take(&auth,&v,101,6,1)==0 && f.damage==1);
    CHECK(opence_authority_take(&auth,&v,101,6,0)==1 && f.damage==2); /* standalone reliable late */
    opence_authority_stream_rebase(&auth);
    CHECK(opence_authority_take(&auth,&v,101,6,1)==1 && f.damage==3);
}
static void actions_and_metadata(void) {
    reset();uint8_t b[24];opence_relayed_action_t a;uint16_t buttons;
    opence_dist_view_t v=action_view(b,1,1,128,0);
    CHECK(opence_authority_take(&auth,&v,0,6,1)==1);
    CHECK(opence_authority_action(&auth,1,&a,&buttons)==1 && buttons==128);
    CHECK(opence_authority_action(&auth,1,&a,&buttons)==1 && buttons==0);
    v=action_view(b,2,3,0,64);CHECK(opence_authority_take(&auth,&v,1,6,1)==1);
    CHECK(opence_authority_action(&auth,1,&a,&buttons)==1 && buttons==64);
    CHECK(opence_authority_action(&auth,1,&a,&buttons)==1 && buttons==0);
    v=action_view(b,3,4,128,0);CHECK(opence_authority_take(&auth,&v,2,6,1)==1);
    /* Changing unit life does not erase relayed player action history. */
    players.player[1].native_id=0x50002;players.player[1].local_generation=9;
    CHECK(opence_authority_units(&auth,&players,1,2)==1);
    CHECK(opence_authority_action(&auth,1,&a,&buttons)==1 && buttons==128);
    CHECK(opence_authority_action(&auth,0,&a,&buttons)==0);
    uint8_t sb[64]={0};p16(sb,17);p16(sb+34,3);
    v=(opence_dist_view_t){sb,64,4,OPENCE_DIST_STATISTICS,1};CHECK(opence_authority_take(&auth,&v,3,6,1)==1);
    CHECK(auth.player[0].statistics.deaths==3 && f.stats==1);
    uint8_t rb[1412]={0};p32(rb+516+17*4,7);p16(rb+1156+17*2,16384);memset(rb+1028,255,128);
    v=(opence_dist_view_t){rb,1412,5,OPENCE_DIST_RULES,0};CHECK(opence_authority_take(&auth,&v,4,6,0)==1);
    CHECK(auth.player[0].rules.individual_score==7 && f.rules==2);
    uint8_t nb[2]={'A',0};v=(opence_dist_view_t){nb,2,6,OPENCE_DIST_NOTICE,0};CHECK(opence_authority_take(&auth,&v,5,6,0)==1 && f.notices==1);
}
/* Team Slayer: four players on red 0 / blue 1; each player's team score is its team's (game_engine.c team scores by team index). */
static void team_scores(void) {
    reset();
    static const uint8_t roster[4]={17,99,23,41}, team[4]={0,1,1,0};
    CHECK(opence_authority_begin(&auth,1,7,roster,team,4,0,&ops,&f));
    CHECK(auth.count==4 && auth.team[1]==1 && auth.team[3]==0);
    uint8_t rb[1412]={0};memset(rb+1028,255,128);
    p32(rb+4+0*4,30);p32(rb+4+1*4,12);p32(rb+516+23*4,5);
    opence_dist_view_t v=(opence_dist_view_t){rb,1412,5,OPENCE_DIST_RULES,0};
    CHECK(opence_authority_take(&auth,&v,4,6,0)==1 && f.rules==4);
    CHECK(auth.player[0].rules.team_score==30 && auth.player[1].rules.team_score==12);
    CHECK(auth.player[2].rules.team_score==12 && auth.player[2].rules.individual_score==5 && auth.player[3].rules.team_score==30);
    /* a mid-match joiner: appended with its team, once; full refuses */
    CHECK(opence_authority_add(&auth,77,1) && auth.count==5 && auth.roster[4]==77 && auth.team[4]==1 && auth.player[4].unit==-1);
    CHECK(opence_authority_add(&auth,77,0) && auth.count==5 && auth.team[4]==1);
    CHECK(!opence_authority_add(&auth,200,0) && !opence_authority_add(&auth,78,128));
    while (auth.count<OPENCE_AUTH_PLAYERS) CHECK(opence_authority_add(&auth,80u+auth.count,0));
    CHECK(!opence_authority_add(&auth,99u+60u,0));
    /* a team past 127 is no team */
    static const uint8_t bad[4]={0,1,128,0};
    CHECK(!opence_authority_begin(&auth,1,7,roster,bad,4,0,&ops,&f));
}
/* F-MP-LOBBY-L4: roster sizes at begin: 0 refused, 1 (a lone player on a dedicated server) and 16 taken, 17, a local slot past the roster and one body twice refused; the 17th add refused */
static void roster_sizes(void) {
    uint8_t roster[OPENCE_AUTH_PLAYERS+1],team[OPENCE_AUTH_PLAYERS+1]={0};
    for(unsigned i=0;i<sizeof roster;i++)roster[i]=(uint8_t)(20+i);
    reset();
    CHECK(!opence_authority_begin(&auth,1,7,roster,team,0,0,&ops,&f));
    CHECK(opence_authority_begin(&auth,1,7,roster,team,1,0,&ops,&f) && auth.count==1 && auth.local_slot==0 && auth.active);
    CHECK(!opence_authority_begin(&auth,1,7,roster,team,1,1,&ops,&f));
    roster[1]=roster[0];CHECK(!opence_authority_begin(&auth,1,7,roster,team,2,0,&ops,&f));roster[1]=21;
    CHECK(opence_authority_begin(&auth,1,7,roster,team,OPENCE_AUTH_PLAYERS,OPENCE_AUTH_PLAYERS-1,&ops,&f) && auth.count==OPENCE_AUTH_PLAYERS && auth.local_slot==OPENCE_AUTH_PLAYERS-1);
    CHECK(!opence_authority_add(&auth,90,0));   /* a 17th */
    CHECK(!opence_authority_begin(&auth,1,7,roster,team,OPENCE_AUTH_PLAYERS+1,0,&ops,&f));
}
static void failures_and_bounds(void) {
    uint8_t b[128];reset();opence_dist_view_t v=inventory(b,1,-1);
    memcpy(b+64,b,64);b[64+6]=4;v.count=2;v.size=128;
    CHECK(opence_authority_take(&auth,&v,0,6,0)==OPENCE_AUTH_INVALID && f.applied==0 && !auth.active);
    reset();v=inventory(b,1,-1);f.fail_resolve=1;
    CHECK(opence_authority_take(&auth,&v,0,6,0)==OPENCE_AUTH_CALLBACK && !auth.active);
    reset();v=inventory(b,1,-1);f.fail_read=1;
    CHECK(opence_authority_take(&auth,&v,0,6,0)==OPENCE_AUTH_CALLBACK && !auth.active);
    reset();v=inventory(b,1,-1);f.fail_limits=1;
    CHECK(opence_authority_take(&auth,&v,0,6,0)==OPENCE_AUTH_CALLBACK && !auth.active);
    reset();v=inventory(b,1,-1);f.fail_apply=1;
    CHECK(opence_authority_take(&auth,&v,0,6,0)==OPENCE_AUTH_CALLBACK && !auth.active);
    /* #494: a fact for a departed player's unit (the game says 0: no such life) is dropped, the match goes on */
    reset();v=inventory(b,1,-1);f.stale_apply=1;
    CHECK(opence_authority_take(&auth,&v,0,6,0)==OPENCE_AUTH_IGNORED && auth.active);
    f.stale_apply=0;v.tick=2;CHECK(opence_authority_take(&auth,&v,2,6,0)==1 && auth.active);   /* and the next fact still applies */
    reset();v=inventory(b,1,-1);
    for(unsigned i=0;i<129;i++) {
        p32(b,0x90000u+i);v.tick=(int32_t)i;
        CHECK(opence_authority_take(&auth,&v,(int32_t)i,6,0)==2);
    }
    CHECK(auth.retry_count==128);
    for(unsigned i=0;i<auth.retry_count;i++)CHECK(auth.retry[i].inventory.unit_id!=0x90000);
    CHECK(!opence_authority_rebase(&auth,-1));
}
int main(void) {
    inventory_history();inventory_selection_after_drop();deferred_and_pickup();death_and_replay();actions_and_metadata();team_scores();roster_sizes();failures_and_bounds();
    printf("opence_authority: %u failures / %u checks; state=%zu own=%zu retry=%zu\n",failures,checks,sizeof auth,sizeof auth.own,sizeof auth.retry[0]);
    return failures?1:0;
}

/* Compile and execute the ACTUAL level callback include. Game/asset/HUD
 * boundaries are fixtures; real authority/weapon/tick engines tested elsewhere. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "gameplay.h"
#include "body_mesh.h"
#include "mp_engine.h"
#include "mp_modes.h"
#include "mp_netgame.h"
#include "net/opence_distributed.h"
#include "mp_motion.h"
#include "net/opence_world.h"
#include "net/opence_authority.h"
#include "net/opence_reports.h"
typedef struct { const uint8_t *data; uint32_t tag; uint16_t nodes; } model_t;
typedef struct {opence_world_t world;opence_reports_t reports;uint32_t life[2];int32_t life_id[2];
    mp_motion_t motion[2];int8_t desired_zoom;uint8_t ready;
    /* the game type fields of level.c's mp_native_t the .inc reads */
    uint32_t flag_tag;int32_t flag_id[2];uint8_t flag_carried[2],flag_holder[2],ctf_seen,flag_said,king_seen,start_said;
    uint32_t ball_tag;int32_t ball_id;int8_t ball_host;uint8_t ball_local,oddball_seen,ball_resets,ball_start;
    uint8_t race_seen,race_best,race_touches[OPENCE_KING_SLOTS],race_slot[32];opence_ctf_state_t ctf;} fixture_native_t;
typedef struct {struct {mp_game_t game;} match;fixture_native_t *native;uint32_t last_tick;mp_mode_state_t mode_st;mp_netgame_t ng;} mp_run_t;
static fixture_native_t native_storage;
static gameplay_t gameplay;
static gameplay_world_t combat_world;
static body_mesh_set_t body_meshes;
static model_t model_storage[1],*models=model_storage;
static uint32_t model_count=1;
static int player_body,zoom_level;
static uint32_t pickup_snd[3]={701,702,703};
static wpn_def_t definitions[2];
static wpn_item_t items[2];
static wpn_grenade_def_t grenade;
static wpn_damage_def_t damage_definition;
static wpn_body_t resistance;
static wpn_ai_fire_t ai;
static int checks,failures,hud_calls,hud_index,hud_quantity,sound_calls,sound_tag,replays,kills,feed_calls,postgame_begins;
static int replay_result=1,mesh_present=1,physics_present=1;
static int32_t feed_score;
static mp_kill_msgs_t feed_messages;
static gameplay_native_replay_t last_replay;
static opence_authority_object_t resolved;
#define CHECK(c) do {checks++;if(!(c)){failures++;printf("FAIL%d %s\n",__LINE__,#c);}}while(0)
const wpn_def_t *weapon_def(unsigned k){return k<2?&definitions[k]:NULL;}
static const opence_stock_map_t stock_row;
const opence_stock_map_t *opence_content_source_map(const uint8_t d[32]){return d[0]==0x50?&stock_row:NULL;}
int weapon_kind_for_tag(uint32_t tag){for(unsigned i=0;i<2;i++)if(definitions[i].tag==tag)return (int)i;return -1;}
const wpn_item_t *weapon_item_at(unsigned i){return i<2?&items[i]:NULL;}
unsigned weapon_item_count(void){return 2;}
const wpn_grenade_def_t *weapon_grenade(unsigned i){return i==0?&grenade:NULL;}
const wpn_damage_def_t *wpn_damage_at(unsigned i){return i==0?&damage_definition:NULL;}
const wpn_body_t *wpn_player_body(void){return &resistance;}
const wpn_body_t *wpn_body_at(unsigned i){return i==0?&resistance:NULL;}
unsigned wpn_body_count(void){return 1;}
const wpn_ai_fire_t *wpn_ai_fire_at(unsigned i){return i==0?&ai:NULL;}
int body_mesh_body(const body_mesh_set_t *s,unsigned i,body_mesh_t *m){
    (void)s;if(!mesh_present || i!=1)return 0;memset(m,0,sizeof *m);m->coll_tag=100;m->model_tag=200;m->region_count=1;return 1;
}
int amove_player_tags(bipmove_player_info_t *p,bipmove_kind_t *k){
    (void)k;memset(p,0,sizeof *p);p->minimum_stun_time=.1f;p->maximum_stun_time=1;return physics_present;
}
int gameplay_native_replay(gameplay_t *g,const gameplay_native_replay_t *r,const gameplay_world_t *w){
    (void)g;(void)w;replays++;last_replay=*r;return replay_result;
}
int gameplay_native_kill_fallback(gameplay_t *g,int body,const gameplay_world_t *w){
    (void)g;(void)w;CHECK(body>=-1 && body<GP_MAX_ACTORS);kills++;return 1;
}
static void hud_game_item(int index,int quantity,int tick){CHECK(tick==18);hud_calls++;hud_index=index;hud_quantity=quantity;}
static void hud_game_print(const char *text){CHECK(text && *text);hud_calls++;}
static void sfx_play(uint32_t tag,int volume,int pan){CHECK(volume==255 && pan==128);sound_calls++;sound_tag=(int)tag;}
static uint64_t timer_ms_gettime64(void){return 600;}
static int mp_native_slot(const mp_run_t *r,unsigned player){
    for(unsigned i=0;i<2;i++)if(r->native->world.players.roster[i]==player)return (int)i;
    return -1;
}
static int mp_native_game_slot(const mp_run_t *r,unsigned slot){return slot==r->native->world.players.local_slot?0:1;}
static int mp_native_resolve(void *ctx,int32_t id,opence_authority_object_t *o){(void)ctx;if(id!=resolved.id)return 0;*o=resolved;return 1;}
static int mp_native_inventory_read(void *c,const opence_authority_object_t *o,opence_authority_inventory_state_t *v){(void)c;(void)o;(void)v;return 1;}
static int mp_native_weapon_limits(void *c,const opence_authority_object_t *o,opence_authority_weapon_limits_t *v){(void)c;(void)o;(void)v;return 1;}
static int mp_native_inventory_apply(void *c,const opence_authority_object_t *o,const opence_authority_inventory_plan_t *v){(void)c;(void)o;(void)v;return 1;}
/* Postgame seam: level.c's real latch (timer, lobby finished) is tested in
 * test_opence_postgame; here only that the rules callback calls it, and when. */
static void mp_native_postgame_begin(mp_run_t *r){CHECK(r->match.game.over && r->native->ready);postgame_begins++;r->last_tick=1;}
static void mp_level_kill_feed(mp_run_t *r,const mp_kill_msgs_t *m,int dead,int killer){
    CHECK(dead==1 && killer==0);feed_calls++;feed_messages=*m;feed_score=r->match.game.p[killer].score;
}
/* level.c's game type helpers: not reached by these checks */
static int serial_verbose;
static void mp_level_sound(mp_run_t *r,int sound){(void)r;(void)sound;}
static void mp_level_mode_sounds(mp_run_t *r,const uint8_t *id,unsigned n){(void)r;(void)id;(void)n;}
static void mp_level_mode_msg(mp_run_t *r,int str,unsigned to,int a,int b){(void)r;(void)str;(void)to;(void)a;(void)b;}
static int mp_native_ctf_player(const mp_run_t *r,unsigned player){(void)r;(void)player;return -1;}
static void mp_native_ctf_carriers(mp_run_t *r){(void)r;}
static void mp_native_flag_move(mp_run_t *r,unsigned from,unsigned to){(void)r;(void)from;(void)to;}
static void mp_native_ball_owner(mp_run_t *r){(void)r;}
#include "net/opence_level_authority.inc"
static mp_run_t run={.native=&native_storage};
int main(void){
    mp_run_t *r=&run;r->native->world.players.local_slot=1;
    r->native->world.players.roster[0]=17;r->native->world.players.roster[1]=99;r->native->world.players.count=2;
    r->match.game.count=2;r->match.game.p[0].team=0;r->match.game.p[1].team=1;
    r->native->life_id[0]=91;r->native->life[0]=3;
    definitions[0].tag=123;definitions[0].pickup_message=10;definitions[0].pickup_sound=501;
    items[0]=(wpn_item_t){.object_tag=124,.kind=WPN_ITEM_HEALTH,.message=36};
    items[1]=(wpn_item_t){.object_tag=125,.kind=WPN_ITEM_GRENADE,.message=2,.grenade_type=0};
    grenade.equipment=125;grenade.pickup_sound=502;
    r->native->world.definitions=3;
    r->native->world.definition[0]=(opence_world_definition_t){0x10001,123,OPENCE_WORLD_WEAPON,{0}};
    r->native->world.definition[1]=(opence_world_definition_t){0x10002,124,OPENCE_WORLD_EQUIPMENT,{0}};
    r->native->world.definition[2]=(opence_world_definition_t){0x10003,125,OPENCE_WORLD_EQUIPMENT,{0}};
    opence_player_statistics_t stats={.kills={4,999,999,999},.deaths=2,.friendly_fire_kills=1,.multiple_kills=3};
    CHECK(mp_native_authority_ops.statistics(r,1,&stats)==1);
    /* #494: a slot past this game's players (a departed one) is dropped (0), never a match-ending -1 */
    {   const unsigned past=r->native->world.players.count;
        CHECK(mp_native_authority_ops.statistics(r,past,&stats)==0);
        opence_slayer_player_t gone; memset(&gone,0,sizeof gone); CHECK(mp_native_authority_ops.rules(r,past,&gone)==0);
        opence_pickup_t none; memset(&none,0,sizeof none); CHECK(mp_native_authority_ops.pickup(r,past,&none)==0);
        CHECK(mp_native_authority_ops.fallback_kill(r,past,&resolved)==0); }
    CHECK(r->match.game.p[0].kills==4 && r->match.game.p[0].deaths==2 && r->match.game.p[0].multiple_kills==3);
    /* Rules: playing state never begins the postgame; a host end before this
     * console is ready (no state to report) only marks it over; once ready it
     * begins, inside the callback (the same poll may queue the next settings). */
    opence_slayer_player_t rules={.postgame_state=0,.individual_score=-4,.team_score=8,.speed=8192};
    r->native->ready=1;
    CHECK(mp_native_authority_ops.rules(r,1,&rules)==1);CHECK(!r->match.game.over && !postgame_begins);
    rules.postgame_state=4;CHECK(mp_native_authority_ops.rules(r,1,&rules)==-1 && !postgame_begins);
    rules.postgame_state=2;r->native->ready=0;
    CHECK(mp_native_authority_ops.rules(r,1,&rules)==1);CHECK(r->match.game.over && !postgame_begins);
    r->native->ready=1;
    CHECK(mp_native_authority_ops.rules(r,1,&rules)==1);CHECK(postgame_begins==1);
    CHECK(r->match.game.over && r->match.game.p[0].score==-4 && r->match.game.p[0].speed==.5f);
    CHECK(r->match.game.team_score[0]==8);
    /* #244 G-3: the report is up; a playing-state frame in the drain leaves the final scores, a postgame one still writes them. */
    rules.postgame_state=0;rules.individual_score=77;rules.team_score=99;
    CHECK(mp_native_authority_ops.rules(r,1,&rules)==0);
    CHECK(r->match.game.over && r->match.game.p[0].score==-4 && r->match.game.team_score[0]==8 && postgame_begins==1);
    rules.postgame_state=2;CHECK(mp_native_authority_ops.rules(r,1,&rules)==1);
    CHECK(r->match.game.p[0].score==77 && r->match.game.team_score[0]==99);
    rules.individual_score=-4;rules.team_score=8;CHECK(mp_native_authority_ops.rules(r,1,&rules)==1);
    opence_pickup_t pickup={.definition_id=0x10001,.kind=OPENCE_PICKUP_WEAPON,.count=7};
    zoom_level=2;r->native->desired_zoom=2;
    CHECK(mp_native_authority_ops.pickup(r,1,&pickup)==1);
    CHECK(hud_index==10 && hud_quantity==0 && !sound_calls && zoom_level==-1 && r->native->desired_zoom==-1);
    pickup.kind=OPENCE_PICKUP_AMMUNITION;
    CHECK(mp_native_authority_ops.pickup(r,1,&pickup)==1);
    CHECK(hud_index==11 && hud_quantity==7 && sound_tag==501);
    pickup.definition_id=0x20001;CHECK(mp_native_authority_ops.pickup(r,1,&pickup)==-1);
    pickup.definition_id=0x10002;pickup.kind=OPENCE_PICKUP_POWERUP;
    CHECK(mp_native_authority_ops.pickup(r,1,&pickup)==1);CHECK(hud_index==36 && sound_tag==701);
    pickup.definition_id=0x10003;pickup.kind=OPENCE_PICKUP_GRENADE;
    CHECK(mp_native_authority_ops.pickup(r,1,&pickup)==1);CHECK(hud_index==2 && hud_quantity==1 && sound_tag==502);
    int calls=hud_calls;CHECK(mp_native_authority_ops.pickup(r,0,&pickup)==1 && hud_calls==calls);
    r->native->reports.active=1;r->native->reports.damages=1;r->native->reports.damage[0]=0x30001;
    opence_damage_event_t e={.kind=OPENCE_DAMAGE_AFTERMATH,.player=99,.object_id=91,
        .damage={.definition_id=0x30001,.owner_object_id=92,.scale=.5f},.body_part=GP_PART_CHEST,
        .node=-1,.region=-1,.material=-1,.total_damage=12};
    opence_authority_object_t target={.id=91,.generation=3,.local_unit=0,.kind=OPENCE_AUTH_BIPED,.player=17,.alive=1};
    resolved=(opence_authority_object_t){.id=92,.generation=4,.local_unit=GP_MAX_ACTORS,.kind=OPENCE_AUTH_BIPED,.player=99,.alive=1};
    gameplay.actors[0].occupied=1;gameplay.actors[0].vlink=GP_VLINK_LINKED;gameplay.tick=30;
    damage_definition.stun=.5f;damage_definition.maximum_stun=1;damage_definition.stun_time=.2f;
    model_storage[0]=(model_t){(const uint8_t *)"x",200,16};resistance.coll_tag=100;resistance.material_count=2;ai.body=0;
    body_meshes.body_count=2; /* player row0 omitted, exact shared collision in row1 */
    CHECK(mp_native_authority_ops.damage(r,&e,&target)==1);
    CHECK(last_replay.owner==-1 && last_replay.target==0 && last_replay.kind==GP_NATIVE_REPLAY_AFTERMATH);
    CHECK(last_replay.total==12 && last_replay.hit.part==GP_PART_CHEST);
    CHECK(r->native->motion[0].stun==.25f && r->native->motion[0].stun_ticks==9);
    calls=replays;e.kind=OPENCE_DAMAGE_KILL;e.node=16;
    CHECK(mp_native_authority_ops.damage(r,&e,&target)==0 && replays==calls);
    e.node=-1;e.region=1;CHECK(mp_native_authority_ops.damage(r,&e,&target)==0);
    e.region=-1;e.material=2;CHECK(mp_native_authority_ops.damage(r,&e,&target)==0);
    e.material=-1;mesh_present=0;CHECK(mp_native_authority_ops.damage(r,&e,&target)==-1);mesh_present=1;
    e.killer_score=77;e.kill_flags=1;r->match.game.p[1].alive=1;
    CHECK(mp_native_authority_ops.damage(r,&e,&target)==1);
    CHECK(last_replay.kind==GP_NATIVE_REPLAY_KILL && !r->match.game.p[1].alive);
    CHECK(feed_calls==1 && feed_score==77 && feed_messages.to_killer==MP_MSG_KILLED_FRIENDLY);
    CHECK(r->match.game.p[0].score==-4);
    e.kind=OPENCE_DAMAGE_STATIC;r->native->world.ticket.profile=OPENCE_PROFILE_ON_FOOT;
    const uint8_t source[32]={0x50,0xfe,0x52,0x40,0x6f,0x07,0x5d,0x97,0x5e,0x24,0x10,0x0a,0x65,0xb2,0x6f,0xf6,
        0x96,0x45,0x80,0x23,0xdd,0x35,0x09,0x87,0x89,0x53,0x05,0x2a,0xb0,0xef,0x85,0x8f};
    memcpy(r->native->world.ticket.source_sha256,source,32);calls=replays;
    CHECK(mp_native_authority_ops.damage(r,&e,NULL)==0 && replays==calls);
    r->native->world.ticket.source_sha256[0]^=1;CHECK(mp_native_authority_ops.damage(r,&e,NULL)==-1);
    e.damage.definition_id=1;CHECK(mp_native_authority_ops.damage(r,&e,NULL)==-1);
    CHECK(mp_native_authority_ops.fallback_kill(r,0,&target)==1 && kills==1);
    opence_host_notice_t notice={"Host text"};CHECK(mp_native_authority_ops.notice(r,&notice)==1);
    printf("opence_level_authority: %d failures, %d checks\n",failures,checks);return failures!=0;
}

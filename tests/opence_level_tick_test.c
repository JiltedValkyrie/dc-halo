/* Execute the actual level tick include against real clock/control/prediction
 * engines. Asset, movement, weapon and rendering boundaries are fixtures.
 * This proves caller ordering/wiring, not collision, game balance or sockets. */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "gameplay.h"
#include "collision.h"
#include "menu.h"
#include "mp_engine.h"
#include "mp_motion.h"
#include "mp_body.h"
#include "grenade_throw.h"
#include "aim_tags.h"
#include "net/opence_world.h"
#include "net/opence_tick.h"
#include "net/opence_control.h"
#include "net/opence_prediction.h"
#include "net/opence_weapons.h"
#include "net/opence_transport.h"

typedef struct {opence_transport_t transport;} fixture_lobby_t;
typedef struct {
    opence_world_t world;fixture_lobby_t *lobby;opence_tick_t tick;
    opence_control_t control;opence_prediction_t prediction;opence_authority_t authority;
    opence_weapons_t inventory[OPENCE_XP_PLAYERS];weapon_t remote_weapon[OPENCE_XP_PLAYERS];mp_motion_t motion[OPENCE_XP_PLAYERS];
    controls_state_t controls;uint16_t action_hold;uint32_t action_down_ms;
    int16_t minimum_swap_ticks,pose_actor;uint8_t action_down;
    uint8_t grenades[OPENCE_XP_PLAYERS][2],grenade_type[OPENCE_XP_PLAYERS],start,crouch;
    int8_t desired_weapon,desired_grenade,desired_zoom;
} mp_native_t;
typedef struct {struct {mp_game_t game;} match;mp_native_t *native;float pitch[OPENCE_XP_PLAYERS];gthrow_t gthrow[OPENCE_XP_PLAYERS];
    uint32_t last_tick;uint16_t end_ticks;} mp_run_t;
static mp_native_t native_storage;
static mp_run_t run,*mp_run=&run;
static fixture_lobby_t lobby;
static gameplay_t gameplay;
static gameplay_world_t combat_world;
static weapon_t weapon;
static gthrow_t player_throw;
static float yaw,pitch,player_head,player_fall,walk_vel[2],cam[3],aim_yaw_accel;
static int player_grounded,zoom_level,fp_ready,fp,fx_pool,controller_missing;
static int mp_pause_open,player_input_off,loading_error,mp_leave;
static const controls_map_t *hud_controls;
static char campaign_error[128];
#define MOUSE_RADIANS_PER_PIXEL .001f
#define FP_MSG_MELEE 1
#define FP_MSG_THROW_GRENADE 2
static controls_input_t device;
static controls_out_t sampled;
static controls_t ctl;
static wpn_def_t definition;
static wpn_melee_t melee_definition;
static uint64_t now_ms;
static int checks,failures,moves[2],arms[2],game_ticks,sends,predictions,renders;
static int fail_move,fail_arms,fail_game,fail_authority,fail_send,fail_datagram,have_tags=1;
static int local_throws,remote_throws;
static uint32_t last_simulated;
static char order[512];static unsigned order_len;
static uint8_t last_prediction[128];static size_t last_prediction_bytes;
#define CHECK(c) do {checks++;if(!(c)){failures++;printf("FAIL%d %s\n",__LINE__,#c);}}while(0)
static void phase(char c){CHECK(order_len+1<sizeof order);order[order_len++]=c;order[order_len]=0;}

/* Movement seam: deliberately changes position, making the post-move pose
 * distinguishable from host pose and from a pre-tick prediction send. */
static int fixture_move(int remote,float pos[3],float *impact){
    moves[remote]++;phase(remote?'m':'M');*impact=0;
    if(fail_move==remote+1)return -1;
    pos[0]+=.25f;return 0;
}
#define mp_motion_local_step(m,a,pi,k,s,st,p,c,u,i) ((void)(s),(void)(st),fixture_move(0,p,i))
#define mp_motion_step(m,b,id,a,pi,k,s,st,p,c,u,i) ((void)(s),(void)(st),fixture_move(1,p,i))
static void set_camera(void){}
static void viewmodel_init(void){}
static void viewmodel_update(float dt,int events,int mag,int unused){}
static void fp_message(int *f,int message){}
static void world_sound(const float p[3],uint32_t sound,int volume){}
static void player_hand_muzzle(float p[3]){memset(p,0,12);}
static void fx_muzzle(int *pool,const float p[3],int projectile){}
static void fire_player_shot(const float direction[3],const float eye[3],const float muzzle[3]){}
static void rumble_fire_weapon(unsigned kind,int secondary){}
static int mp_fire_human_weapon(weapon_t *w,int zoom,const float p[3],const float d[3],int body){return 1;}
static void att_update(float dt){phase('E');CHECK(gameplay.tick==mp_run->native->tick.tick);}
static void fx_update(int *pool,float dt){}
static void update_tracers(float dt){}
static void rumble_tick(float dt){}
static void sync_actor_models(void){}
static void dead_camera_frame(float dt){}
static void dialogue_poll(void){}
static void render(void){renders++;phase('R');}
static uint64_t timer_ms_gettime64(void){return now_ms;}
static void mp_pause_toggle(void){mp_pause_open=!mp_pause_open;}
static int pause_frames;
static int mp_pause_frame(void){pause_frames++;return 0;}
void controls_dc_poll(controls_input_t *out,float dt){*out=device;}
const controls_map_t *controls_effective_map(const controls_map_t *maps,int scheme,const controls_input_t *in){return maps;}
const controls_map_t *controls_key_mouse_pad_map(void){return ctl.maps;}
const controls_map_t *controls_keyboard_mouse_extra_map(void){return ctl.maps;}
void controls_eval(const controls_map_t *map,const controls_map_t *extra,const controls_input_t *in,
        controls_state_t *state,float dt,controls_out_t *out){*out=sampled;}
const aim_control_t *aim_tags_control(void){return NULL;}
const aim_weapon_t *aim_tags_weapon(unsigned k){return NULL;}
float aim_zoom_magnification(const aim_weapon_t *w,int z){return 1;}
float aim_look_rate(const aim_control_t *c,int axis,float input,float *accel,float dt){return 0;}
int amove_player_tags(bipmove_player_info_t *p,bipmove_kind_t *k){
    memset(p,0,sizeof *p);memset(k,0,sizeof *k);k->standing_camera_height=1.5f;return have_tags;
}
void gameplay_set_stun_limits(float minimum,float maximum){}
static weapon_t *mp_native_weapon(mp_run_t *r,unsigned slot){return slot==r->native->world.players.local_slot?&weapon:&r->native->remote_weapon[slot];}
static void mp_native_take_joined(mp_run_t *r){(void)r;}
static int mp_native_game_slot(const mp_run_t *r,unsigned slot){const unsigned local=r->native->world.players.local_slot;return slot==local?0:slot<local?(int)slot+1:(int)slot;}
int opence_weapons_request(opence_weapons_t *w,int slot){return fail_arms?0:1;}
int opence_weapons_ready(opence_weapons_t *i,weapon_t *w,int busy,int32_t tick){return 0;}
void opence_weapons_note(opence_weapons_t *i,const weapon_t *w,int32_t tick,int events){
    int remote=w!=&weapon;arms[remote]++;phase(remote?'a':'A');CHECK(tick==(int32_t)mp_run->native->tick.tick);
}
const wpn_def_t *weapon_def(unsigned kind){return &definition;}
const wpn_grenade_def_t *weapon_grenade(unsigned kind){return NULL;}
const wpn_melee_t *weapon_melee(unsigned kind){return &melee_definition;}
int weapon_melee_busy(const weapon_t *w){return 0;}
int weapon_melee_begin(weapon_t *w,int zoom){return 0;}
int weapon_melee_update(weapon_t *w,float dt){return 0;}
int weapon_update(weapon_t *w,float dt,int fire,int reload,const float eye[3],const float d[3]){return 0;}
uint32_t weapon_melee_hit_sound(unsigned material){return 0;}
uint32_t weapon_fire_sound(const weapon_t *w){return 0;}
uint32_t weapon_reload_sound(const weapon_t *w){return 0;}
uint32_t weapon_empty_sound(const weapon_t *w){return 0;}
int weapon_hitscan(const weapon_t *w){return 0;}
static int mp_level_throw_begin(gthrow_t *t,unsigned kind){return gthrow_begin_online(t,gameplay.tick,3,6);}
gameplay_melee_t gameplay_melee(gameplay_t *g,const float e[3],const float d[3],const wpn_melee_t *m,float s,const gameplay_world_t *world){return (gameplay_melee_t){0};}
gameplay_melee_t gameplay_mp_human_melee(gameplay_t *g,int owner,const float e[3],const float d[3],const wpn_melee_t *m,float s,float y,const gameplay_world_t *world){return (gameplay_melee_t){0};}
int gameplay_throw_grenade_power(gameplay_t *g,const float e[3],const float d[3],float power){
    local_throws++;CHECK(g==&gameplay);CHECK(power==1);CHECK(g->player.grenades>0);g->player.grenades--;return 1;
}
int gameplay_mp_human_throw(gameplay_t *g,int body,const float e[3],const float d[3],float power,uint8_t *frags,uint8_t *plasmas,uint8_t *selected){
    remote_throws++;CHECK(body==1);CHECK(*frags>0);(*frags)--;return 1;
}
int gameplay_update_native_tick(gameplay_t *g,uint32_t tick,const gameplay_world_t *world){
    game_ticks++;phase('G');CHECK(tick==g->tick && tick==mp_run->native->tick.tick);
    CHECK(!mp_run->native->control.clock || mp_run->native->control.completed.client_tick<(int32_t)tick);
    last_simulated=tick;return !fail_game;
}
int opence_authority_rebase(opence_authority_t *a,int32_t tick){return 1;}
int opence_authority_action(opence_authority_t *a,unsigned slot,opence_relayed_action_t *r,uint16_t *buttons){return 0;}
int opence_authority_tick(opence_authority_t *a,const opence_player_state_t *p,int32_t tick,float round_trip){
    phase('H');CHECK(tick==(int32_t)last_simulated+1);CHECK(gameplay.tick==(uint32_t)tick);
    CHECK(mp_run->native->control.completed.client_tick==tick-1);return fail_authority?-1:1;
}
int opence_transport_datagram(opence_transport_t *t,const void *data,size_t bytes){
    phase('P');predictions++;CHECK(t==&lobby.transport);CHECK(bytes<=sizeof last_prediction);
    memcpy(last_prediction,data,bytes);last_prediction_bytes=bytes;return fail_datagram?-1:0;
}
static int mp_native_send(mp_run_t *r){
    phase('S');sends++;CHECK(r->native->tick.tick==last_simulated+1);
    CHECK(r->native->control.completed.client_tick==(int32_t)last_simulated);
    uint8_t bytes[80];CHECK(opence_control_take(&r->native->control,bytes,sizeof bytes)==60);return !fail_send;
}
/* Postgame seams. level.c's real latch and wall-time count are tested in
 * test_opence_postgame; here: the frame calls them in order, with the run's timer. */
static int postgame_begins,end_frames,end_result;
static uint32_t ticks_start,ticks_now;
static void mp_native_postgame_begin(mp_run_t *r){
    phase('B');postgame_begins++;if(!r->last_tick)r->last_tick=(uint32_t)now_ms?(uint32_t)now_ms:1u;
}
static uint16_t mp_native_postgame_ticks(uint32_t start_ms,uint32_t now){ticks_start=start_ms;ticks_now=now;return 42;}
static int mp_end_frame(void){phase('X');end_frames++;return end_result;}

#include "net/opence_level_tick.inc"

static void reset(int live,int held){
    memset(&run,0,sizeof run);memset(&native_storage,0,sizeof native_storage);run.native=&native_storage;memset(&gameplay,0,sizeof gameplay);memset(&sampled,0,sizeof sampled);
    memset(&device,0,sizeof device);memset(&player_throw,0,sizeof player_throw);memset(&weapon,0,sizeof weapon);
    memset(&definition,0,sizeof definition);memset(&ctl,0,sizeof ctl);ctl.look_sens=5;
    yaw=.3f;pitch=.9f;zoom_level=-1;mp_pause_open=player_input_off=mp_leave=loading_error=0;
    game_ticks=sends=predictions=renders=local_throws=remote_throws=0;
    moves[0]=moves[1]=arms[0]=arms[1]=0;order_len=0;order[0]=0;
    fail_move=fail_arms=fail_game=fail_authority=fail_send=fail_datagram=0;have_tags=1;
    last_prediction_bytes=0;campaign_error[0]=0;now_ms=100;device.have_pad=1;
    mp_native_t *n=run.native;n->lobby=&lobby;n->pose_actor=0;n->minimum_swap_ticks=15;
    n->desired_weapon=0;n->desired_grenade=0;n->desired_zoom=-1;
    n->world.ticket.generation=1;n->world.players.active=1;n->world.players.content_revision=1;
    n->world.players.roster[0]=11;n->world.players.roster[1]=22;n->world.players.count=2;
    for(unsigned s=0;s<2;s++){
        opence_player_inbox_t *u=&n->world.players.player[s];u->native_id=0x10001+(int32_t)s;
        u->local_generation=1;u->local_unit=(uint16_t)s;u->unit.unit_id=u->native_id;u->unit.player=n->world.players.roster[s];
        u->unit.vehicle_id=-1;u->unit.forward[0]=32767;u->unit.up[2]=32767;
        u->unit.flags=OPENCE_UNIT_ALIVE|OPENCE_UNIT_PLACED|OPENCE_UNIT_PREDICTED;
        u->valid=live?OPENCE_PLAYER_BOUND:0;gameplay.actors[s].occupied=1;gameplay.actors[s].id=s;
        n->inventory[s].current=n->inventory[s].desired=0;n->grenades[s][0]=2;
    }
    opence_prediction_reset(&n->prediction);opence_control_reset(&n->control);opence_tick_init(&n->tick);
    CHECK(opence_tick_start(&n->tick,1,1,100));CHECK(opence_tick_bind(&n->tick,&n->world.players)==1);
    if(!held){opence_clock_update_t clock={.game_time=100};CHECK(opence_tick_observe(&n->tick,&clock)==OPENCE_CLOCK_UNCHANGED);}
    gameplay.tick=100;
}
static void frame_order(void){
    reset(1,0);CHECK(mp_native_frame(&ctl,1.0f/30));
    CHECK(!strcmp(order,"MAmaGEHPSR"));CHECK(game_ticks==1 && gameplay.tick==101 && sends==1);
    CHECK(moves[0]==1 && moves[1]==1 && arms[0]==1 && arms[1]==1);
    CHECK(run.native->prediction.history[101&63].position[0]==.25f);
    opence_dist_iter_t it;opence_dist_view_t view;opence_unit_state_t unit;size_t offset=0;
    CHECK(opence_dist_init(&it,last_prediction,last_prediction_bytes,OPENCE_DIST_UDP,OPENCE_DIST_FROM_CLIENT)==1);
    CHECK(opence_dist_next(&it,&view)==1 && view.kind==OPENCE_DIST_PREDICTION && view.tick==101);
    CHECK(opence_dist_unit(&view,&offset,&unit)==1);
    CHECK(!(unit.flags&OPENCE_UNIT_PREDICTED));CHECK(unit.position[0]==.25f && unit.velocity[0]==256);
    CHECK(unit.forward[2]==0 && unit.up[0]==0 && unit.up[1]==0 && unit.up[2]==32767);
    CHECK(unit.forward[0]>30000 && unit.forward[1]>9000);
    reset(1,0);CHECK(mp_native_frame(&ctl,.101f));CHECK(game_ticks==3 && sends==3 && gameplay.tick==103);
    CHECK(!strcmp(order,"MAmaGEHPSMAmaGEHPSMAmaGEHPSR"));
}
static void held_and_dead(void){
    reset(1,1);CHECK(mp_native_frame(&ctl,.5f));CHECK(game_ticks==0 && sends==0 && predictions==0 && gameplay.tick==100);
    reset(1,0);mp_pause_open=1;sampled.held=1u<<ACT_FIRE;sampled.value[ACT_FIRE]=1;
    CHECK(mp_native_frame(&ctl,1.0f/30));CHECK(game_ticks==1 && sends==1 && !run.native->control.completed.controls);
    reset(1,0);device.have_pad=0;CHECK(mp_native_frame(&ctl,1.0f/30));CHECK(game_ticks==1 && controller_missing);
    reset(1,0);gameplay.player.dead=1;gameplay.actors[1].state=GP_DEAD;
    CHECK(mp_native_frame(&ctl,1.0f/30));CHECK(game_ticks==1 && sends==1 && !predictions && !moves[0] && !moves[1]);
    CHECK(run.native->prediction.history[101&63].unit==-1);
    reset(0,0);CHECK(mp_native_frame(&ctl,1.0f/30));CHECK(game_ticks==1 && sends==1 && !predictions);
}
static void failure_order(void){
    for(int fault=0;fault<5;fault++){
        reset(1,0);
        if(fault==0)fail_move=1;
        if(fault==1)fail_move=2;
        if(fault==2)fail_arms=1;
        if(fault==3)fail_game=1;
        if(fault==4)have_tags=0;
        CHECK(!mp_native_frame(&ctl,1.0f/30));CHECK(!run.native->tick.active);
        CHECK(gameplay.tick==100 && run.native->tick.tick==100 && !run.native->control.clock);
        CHECK(!sends && !predictions && !renders && campaign_error[0]);
    }
    for(int fault=0;fault<3;fault++){
        reset(1,0);if(fault==0)fail_authority=1;if(fault==1)fail_datagram=1;if(fault==2)fail_send=1;
        CHECK(!mp_native_frame(&ctl,1.0f/30));CHECK(!run.native->tick.active);
        CHECK(game_ticks==1 && gameplay.tick==101 && run.native->control.completed.client_tick==100);
        CHECK(!renders); /* Simulation already completed; failure must close, never retry. */
    }
    reset(1,0);gameplay.player_pos[0]=40000;
    CHECK(!mp_native_note_position(&run));CHECK(!predictions && !run.native->prediction.clock);
}
static void controller_hold(void){
    reset(1,0);sampled.held=1u<<ACT_RELOAD;
    CHECK(mp_native_frame(&ctl,0));CHECK(run.native->action_hold==1 && run.native->action_down_ms==100);
    CHECK(!game_ticks && !sends);
    CHECK(mp_native_frame(&ctl,0));CHECK(run.native->action_hold==2);
    now_ms=600;CHECK(mp_native_frame(&ctl,0));CHECK(run.native->action_hold==16);
    opence_player_input_t action;CHECK(opence_control_action(&run.native->control,&action)==1);
    CHECK((action.controls&16384u)!=0);
    now_ms=100000;CHECK(mp_native_frame(&ctl,0));CHECK(run.native->action_hold==255);
    mp_pause_open=1;CHECK(mp_native_frame(&ctl,0));CHECK(opence_control_action(&run.native->control,&action)==1 && !action.controls);
    sampled.held=0;CHECK(mp_native_frame(&ctl,0));CHECK(!run.native->action_hold && !run.native->action_down);
    CHECK(!game_ticks && !sends);
    reset(1,0);now_ms=UINT32_MAX-10u;sampled.held=1u<<ACT_RELOAD;CHECK(mp_native_frame(&ctl,0));
    now_ms=(uint64_t)UINT32_MAX+90u;CHECK(mp_native_frame(&ctl,0));CHECK(run.native->action_hold==4);
}
static void grenade_routing(void){
    reset(1,0);const float eye[3]={0},direction[3]={1,0,0};
    mp_native_throw(&run,0,-1,eye,direction,1);CHECK(local_throws==1 && !remote_throws);
    CHECK(run.native->grenades[0][0]==1 && gameplay.player.grenades==1);
    mp_native_throw(&run,1,1,eye,direction,1);CHECK(remote_throws==1 && local_throws==1 && run.native->grenades[1][0]==1);
    reset(1,0);CHECK(gthrow_begin_online(&player_throw,98,3,6));
    CHECK(mp_native_frame(&ctl,1.0f/30));CHECK(local_throws==1 && remote_throws==0);
}
static void postgame(void){
    /* Host ended the match: no tick, input, prediction or send; the report renders until A / B. */
    reset(1,0);run.match.game.over=1;now_ms=5000;mp_pause_open=1;
    postgame_begins=end_frames=end_result=pause_frames=0;
    CHECK(mp_native_frame(&ctl,1.0f/30));CHECK(!strcmp(order,"BXR"));
    CHECK(!game_ticks && !sends && !predictions && !moves[0] && !moves[1] && renders==1);
    CHECK(gameplay.tick==100 && run.last_tick==5000 && run.end_ticks==42);
    CHECK(ticks_start==5000 && ticks_now==5000 && pause_frames==1 && !mp_leave);
    mp_pause_open=0;
    /* Latched by the timer: a later rules frame clearing over never reopens play. */
    run.match.game.over=0;now_ms=6000;
    CHECK(mp_native_frame(&ctl,1.0f/30));CHECK(run.match.game.over && !game_ticks && !sends);
    CHECK(postgame_begins==2 && run.last_tick==5000 && ticks_start==5000 && ticks_now==6000);
    /* A / B leaves: no render after the choice. */
    end_result=1;device.have_pad=0;
    CHECK(!mp_native_frame(&ctl,1.0f/30));CHECK(mp_leave && controller_missing && renders==2 && end_frames==3);
}
int main(void){
    frame_order();held_and_dead();failure_order();controller_hold();grenade_routing();postgame();
    printf("opence_level_tick: %d failures, %d checks\n",failures,checks);return failures!=0;
}

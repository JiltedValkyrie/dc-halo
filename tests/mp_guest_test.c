/* Real gameplay clock, weapon structures and extracted guest consumer. Model,
 * camera/corpse and actor-pool allocation are counted platform boundaries. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/weapon.c"
#include "mp_guest.h"
#include "mp_input.h"
#include "mp_prediction.h"
#include "mp_prediction_host.h"
#include "mp_damage.h"
#include "elevator.h"
#include "mp_motion.h"
#include "mp_net.h"
#include "mp_nav.h"
#include "grenade_throw.h"
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c); exit(1); } } while (0)
#define NEAR(a,b) (shz_fabsf((a)-(b)) < .000001f)
#define MP_LEVEL_END_TICKS 600
static gameplay_t gameplay, expected;
static weapon_t weapon;
static gthrow_t player_throw;
static float cam[3], yaw, pitch, player_head, player_fall, land_freeze, grounded_ticks, walk_speed_ticks;
static int mp_mode, mp_leave, campaign_armed, zoom_level, player_grounded;
static uint8_t crouch_latched;
static float walk_vel[2];
static elevator_rider_t player_lift={-1,0};
static int campaign, born_local, born_remote, died_local, died_remote, views, audio_stops, resets, fail_spawn;
static int run_state=1, rumbles, own_shots;
static char campaign_error[128];
static uint64_t wire_ms;
static unsigned wire_len, wire_sends;
static int wire_kind;
static uint8_t wire_data[NET_MAX_PAYLOAD];
static uint64_t timer_ms_gettime64(void) { return wire_ms; }
unsigned mp_net_send(const mp_net_ticket_t *ticket,unsigned slot,int kind,const void *data,unsigned len) {
    (void)slot; CHECK(ticket->nonce[1]==7 && len<=sizeof wire_data);
    memcpy(wire_data,data,len); wire_len=len; wire_kind=kind; wire_sends++; return len;
}
int mp_net_playing(const mp_net_ticket_t *ticket,unsigned slot) { (void)slot; return ticket->nonce[1]==7; }
int mp_net_from(const mp_net_ticket_t *ticket) { (void)ticket; return 1; }
int mp_net_slot_live(const mp_net_ticket_t *ticket,unsigned slot) { return slot<ticket->humans; }
static int damage_player_tags(bipmove_player_info_t *p,bipmove_kind_t *k) {
    memset(p,0,sizeof *p);memset(k,0,sizeof *k);p->minimum_stun_time=.1f;p->maximum_stun_time=1;return 1;
}
static uint32_t rumble_id;
static float rumble_scale;
static void rumble_player_damage(uint32_t id,float scale) { rumbles++; rumble_id=id; rumble_scale=scale; }
int mp_net_match_state(const mp_net_ticket_t *ticket) { return ticket->nonce[1]==7 ? run_state : -1; }
void amove_reset(unsigned slot) { CHECK(slot==AMOVE_PLAYER_BODY); resets++; }
static void viewmodel_init(void) { views++; }
static void weapon_audio_silence(void) { audio_stops++; }
static void player_died(const float *pos) { CHECK(pos==gameplay.player_pos); died_local++; }
static void campaign_set_dead(int *c, uint32_t row) { CHECK(c==&campaign && row<7); }
static int forgot[8];
static uint8_t actor_vehicle[GP_MAX_ACTORS]; static void vehicle_actor_leave(int s) { (void)s; }
static void forget_actor(uint32_t row) { forgot[row+1]++; for (unsigned s=0;s<GP_MAX_ACTORS;s++) if (gameplay.actors[s].occupied && gameplay.actors[s].id==row) gameplay.actors[s].occupied=0; }
static int actor_death_start(int slot, gameplay_actor_t *a, unsigned *delay) {
    CHECK(slot>=5 && a==&gameplay.actors[slot] && a->state==GP_DEAD);
    *delay=0; died_remote++; return 1;
}
#define amove_player_tags damage_player_tags
#include "mp_fx_stub.inc"
static int player_vehicle = -1;
#include "mp_modes_stubs.h"
#include "mp_guest_generated.h"
#undef amove_player_tags

static void setup(mp_run_t *r) {
    memset(r,0,sizeof *r); memset(&gameplay,0,sizeof gameplay); memset(&weapon,0,sizeof weapon);
    mp_run=r; mp_mode=2; mp_leave=0; run_state=1; fail_spawn=0;
    born_local=born_remote=died_local=died_remote=views=audio_stops=resets=0;
    memset(&r->online.ticket,0,sizeof r->online.ticket); memset(forgot,0,sizeof forgot);
    r->online.ticket.nonce[1]=7; r->online.ticket.role=NET_ROLE_GUEST; r->online.ticket.proto=NET_PROTO;
    r->online.ticket.me=1; r->online.ticket.humans=2;
    r->ready=1;rumbles=0;wire_sends=0;wire_len=0;wire_ms=100;
    mp_match_begin(&r->match,0,1,0,15);
    player_head=COLL_HEAD; player_fall=9; player_grounded=1;
    r->online.snapshot.clock.valid=1; r->online.snapshot.clock.tick=10;
    for (unsigned wire=0;wire<2;wire++) {
        r->online.snapshot.wire[wire]=(net_snap_player_t){.player=(uint8_t)wire,.flags=NET_SNAP_ALIVE|NET_SNAP_PLACED,
            .killer=NET_SNAP_NO_PLAYER,.weapon=0,.kind=wire ? WPN_RIFLE : WPN_PISTOL,.body=.5f,.shield=.25f,.pos={10.0f+wire,3,2},.vel={.1f,0,0},.yaw=.7f,.pitch=.2f};
        mp_authority_player_t *a=&r->online.authority.player[wire];
        a->life=1; a->speed=1; a->team=(uint8_t)wire; a->score=3+(int)wire;
        a->kills=4+(uint16_t)wire; a->deaths=1; a->grenades=2;
        a->weapon[0]=(mp_authority_weapon_t){.kind=wire ? WPN_RIFLE : WPN_PISTOL,.mag=7,.reserve=42};
        a->weapon[1]=(mp_authority_weapon_t){.kind=WPN_TYPES};
        a->zoom=-1;
    }
    r->online.authority.rules_tick=10;
    r->online.authority.team_score[0]=3; r->online.authority.team_score[1]=4;
}

static void guest_lifecycle(void) {
    static mp_run_t r; setup(&r); float fall=123; int ground=1;
    mp_level_guest_apply(&fall,&ground);
    CHECK(born_local==1 && born_remote==1 && resets==1 && r.online.guest_valid);
    CHECK(gameplay.player.health==50 && gameplay.player.shield==25 && !gameplay.player.dead);
    CHECK(gameplay.actors[5].health==37.5f && gameplay.actors[5].shield==22.5f);
    CHECK(gameplay.player_pos[0]==11 && gameplay.actors[5].pos[0]==10 && cam[0]==11);
    CHECK(fall==0 && ground==0 && yaw==.7f && pitch==.2f);
    CHECK(r.match.game.p[0].score==4 && r.match.game.p[1].score==3 && r.match.game.p[0].kills==5);
    CHECK(r.match.game.team_score[0]==4 && r.match.game.team_score[1]==3);
    CHECK(r.match.game.p[0].team==0 && r.match.game.p[1].team==1);
    CHECK(weapon.kind==WPN_RIFLE && weapon.mag==7 && weapon.reserve==42 && !weapon.slots[WPN_PISTOL].owned);
    CHECK(gameplay.actors[5].weapon==WPN_PISTOL && r.match.actor_of[1]==5 && r.match.player_of_actor[5]==1);
    mp_level_guest_apply(&fall,&ground); CHECK(born_local==1 && born_remote==1 && !died_local && !died_remote);
    /* Entire dead interval lost: both new lives reset exactly once. */
    r.online.snapshot.clock.tick=20; r.online.authority.rules_tick=20;
    r.online.authority.player[0].life=2; r.online.authority.player[1].life=2;
    r.online.authority.player[1].deaths=2; r.online.authority.player[1].score=-1;
    r.online.snapshot.wire[1].pos[0]=30; r.online.snapshot.wire[1].yaw=1.2f;
    fall=9;ground=1; mp_level_guest_apply(&fall,&ground);
    CHECK(born_local==2 && born_remote==2 && resets==2 && cam[0]==30 && yaw==1.2f && fall==0 && !ground);
    CHECK(r.match.game.p[0].deaths==2 && r.match.game.p[0].score==-1);
    /* Ordinary corrections keep the player's view and spawn counters. */
    yaw=2.0f; pitch=.5f; r.online.snapshot.clock.tick++;
    mp_level_guest_apply(&fall,&ground); CHECK(yaw==2.0f && pitch==.5f && born_local==2 && born_remote==2);
    /* Host death applies without local kill credit or an inventory action. */
    for (unsigned i=0;i<2;i++) r.online.snapshot.wire[i].flags=0;
    r.online.snapshot.wire[1].killer=0; r.online.snapshot.clock.tick++;
    r.online.authority.player[1].respawn=90;
    mp_level_guest_apply(&fall,&ground);
    CHECK(died_local==1 && died_remote==1 && audio_stops==1 && gameplay.player.dead);
    CHECK(r.match.actor_of[1]==-1 && r.match.player_of_actor[5]==-1 && r.match.game.p[0].score==-1);
    CHECK(r.match.game.p[0].respawn_timer==90 && r.online.dead_killer[0]==1);
    r.online.snapshot.clock.tick++; mp_level_guest_apply(&fall,&ground);
    CHECK(died_local==1 && died_remote==1);
    /* FFA slot mapping must not invert red/blue team identities. */
    r.match.game.v.teams=1; r.online.snapshot.clock.tick++;
    mp_level_guest_apply(&fall,&ground);
    CHECK(r.match.game.p[0].team==1 && r.match.game.p[1].team==0 && r.match.game.team_score[0]==3);
    CHECK(r.match.hook.team[GP_PLAYER]==1 && r.match.hook.team[GP_MP_FACTION0]==0);
    /* Terminal postgame state is applied without advancing rules locally. */
    r.online.authority.over=1; r.online.authority.end_ticks=MP_LEVEL_END_TICKS;
    r.online.snapshot.clock.tick++; mp_level_guest_apply(&fall,&ground);
    CHECK(mp_leave && r.match.game.over && r.match.game.tick==20);
}

static void guards_and_retry(void) {
    static mp_run_t r; setup(&r); float fall=3; int ground=1;
    r.online.ticket.role=NET_ROLE_HOST; mp_level_guest_apply(&fall,&ground); CHECK(!born_local && !born_remote);
    r.online.ticket.role=NET_ROLE_GUEST; r.online.ticket.proto=NET_PROTO_LEGACY;
    mp_level_guest_apply(&fall,&ground); CHECK(!born_remote);
    r.online.ticket.proto=NET_PROTO; r.online.snapshot.clock.valid=0;
    mp_level_guest_apply(&fall,&ground); CHECK(!born_remote);
    r.online.snapshot.clock.valid=1; run_state=0;
    mp_level_guest_apply(&fall,&ground); CHECK(!born_remote);
    run_state=1; fail_spawn=1; mp_level_guest_apply(&fall,&ground);
    CHECK(!r.online.guest_valid && !born_local && !born_remote);
    fail_spawn=0; mp_level_guest_apply(&fall,&ground); CHECK(born_local==1 && born_remote==1);
    CHECK(mp_authority_local(&r.online.authority,&r.online.snapshot,1,NET_MAX_PLAYERS)==NULL);
    /* A removed/changed active weapon cannot credit the old unfinished reload. */
    weapon.reload_t=1; weapon.reload_total=10; weapon.mag=0; weapon.reserve=99;
    const mp_authority_player_t *a=&r.online.authority.player[0];
    {   /* the guest's own shot: only a falling magazine or rising heat of the same weapon in the same hand */
        weapon_t w; memset(&w,0,sizeof w); w.kind=1; w.mag=10; w.heat=0.5f;
        CHECK(!mp_guest_own_shot(&w,1,10,0.5f,0,0,0));     /* nothing changed: also a repeated SNAP */
        w.mag=9;  CHECK(mp_guest_own_shot(&w,1,10,0.5f,0,0,0));    /* a round gone; after dropped SNAPs still one */
        CHECK(!mp_guest_own_shot(&w,1,10,0.5f,0,0,1));     /* respawn */
        CHECK(!mp_guest_own_shot(&w,2,10,0.5f,0,0,0));     /* weapon switch, other kind */
        CHECK(!mp_guest_own_shot(&w,1,10,0.5f,1,0,0));     /* the other hand holds the same kind */
        w.mag=12; CHECK(!mp_guest_own_shot(&w,1,10,0.5f,0,0,0));   /* reload */
        w.mag=10; CHECK(!mp_guest_own_shot(&w,1,10,0.5f,0,0,0));   /* pickup to reserve: magazine as it was */
        w.heat=0.6f; CHECK(mp_guest_own_shot(&w,1,10,0.5f,0,0,0)); /* energy weapon */
        w.heat=0.4f; CHECK(!mp_guest_own_shot(&w,1,10,0.5f,0,0,0));   /* cooling */
        w.kind=WPN_TYPES; w.heat=1.0f; CHECK(!mp_guest_own_shot(&w,WPN_TYPES,10,0.5f,0,0,0));   /* empty hands */
    }
    CHECK(mp_guest_inventory(&weapon,r.online.local_slots,a,0));
    CHECK(weapon.kind==WPN_PISTOL && weapon.mag==7 && weapon.reserve==42 && !weapon.slots[WPN_RIFLE].owned);
    CHECK(mp_guest_inventory(&weapon,r.online.local_slots,a,NET_INPUT_NONE));
    CHECK(weapon.kind==WPN_TYPES && !weapon.mag && !weapon.reserve);
}

static void guest_position_correction(void) {
    static mp_run_t r;setup(&r);float fall=0;int ground=0;
    mp_level_guest_apply(&fall,&ground);
    float noted[3]={10,3,2};CHECK(mp_prediction_note(&r.online.prediction,10,1,noted,-1));
    gameplay.tick=12;gameplay.player_pos[0]=12;
    net_snap_player_t *s=&r.online.snapshot.wire[1];
    s->flags|=NET_SNAP_PREDICTED;s->predicted_time=10;s->pos[0]=15;
    s->vel[0]=.2f;s->vel[2]=-.3f;r.online.snapshot.clock.tick++;
    mp_level_guest_apply(&fall,&ground);
    CHECK(gameplay.player_pos[0]==17 && cam[0]==17 && resets==2);
    CHECK(NEAR(walk_vel[0],6) && NEAR(player_fall,9) && NEAR(fall,9));
    CHECK(r.online.prediction.own[10].pos[0]==15 && r.online.prediction.round_trip==2);
    s->vel[0]=.4f;r.online.snapshot.clock.tick++;
    mp_level_guest_apply(&fall,&ground);
    CHECK(gameplay.player_pos[0]==17 && resets==2 && NEAR(walk_vel[0],6));
    /* Without a prediction echo, use the source's direct tolerance fallback. */
    s->flags&=(uint8_t)~NET_SNAP_PREDICTED;s->pos[0]=20;r.online.snapshot.clock.tick++;
    mp_level_guest_apply(&fall,&ground);CHECK(gameplay.player_pos[0]==17 && resets==2);
    s->pos[0]=21;r.online.snapshot.clock.tick++;mp_level_guest_apply(&fall,&ground);
    CHECK(gameplay.player_pos[0]==21 && cam[0]==21 && resets==3 && NEAR(walk_vel[0],12));
    s->flags=0;r.online.snapshot.clock.tick++;mp_level_guest_apply(&fall,&ground);
    CHECK(!r.online.prediction.life && !r.online.prediction.valid);
}

/* One life of the running guest, both machines' position code, real claim and
 * reconcile. Straight run at .1 wu/tick stands in for both movers (no geometry).
 * own_body=0 is the old guest: walking moved only the camera. */
static void walk_life(mp_run_t *r, mp_prediction_host_t *h, uint32_t *host_tick, uint32_t life, int own_body,
        const float start[3], float *fall, int *ground, float *guest_x, float *host_x) {
    static const bipmove_player_info_t pi={.run_forward_speed=3,.run_backward_speed=2,.run_sideways_speed=2};
    static const bipmove_kind_t kind={.jump_velocity=.08f,.height_standing=.7f,.height_crouching=.5f};
    net_snap_player_t *s=&r->online.snapshot.wire[1];
    float body[3]={start[0],start[1],start[2]},vel[3]={0},walked=start[0];
    for (unsigned t=0;t<90;t++) {
        /* guest: its mover, then the same order as the frame (own body, clock, note, send) */
        walked+=.1f;
        const float feet[3]={walked,start[1],start[2]};
        if (own_body) gameplay_guest_own_body(&gameplay,GP_STEP,feet);
        gameplay_update_guest(&gameplay,GP_STEP);
        CHECK(mp_prediction_note(&r->online.prediction,gameplay.tick,life,gameplay.player_pos,-1));
        const mp_prediction_position_t *own=&r->online.prediction.own[gameplay.tick&(MP_PREDICTION_TICKS-1u)];
        h->pending=(mp_input_prediction_t){.tick=own->tick,.life=life,.valid=1};
        memcpy(h->pending.pos,own->pos,sizeof own->pos); memcpy(h->pending.vel,gameplay.player_vel,sizeof gameplay.player_vel);
        /* host: the throttle's step, then the claim */
        body[0]+=.1f; vel[0]=.1f; ++*host_tick;
        CHECK(mp_prediction_host_step(h,*host_tick,life,&pi,&kind,1,.0035651792f,6,1,0,body,vel)>0);
        /* the host's next SNAP echoes it to the guest */
        uint16_t echo=0;
        s->flags=NET_SNAP_ALIVE|NET_SNAP_PLACED;
        if (mp_prediction_host_echo(h,*host_tick,life,&echo)) { s->flags|=NET_SNAP_PREDICTED; s->predicted_time=echo; }
        memcpy(s->pos,body,sizeof body); memcpy(s->vel,vel,sizeof vel);
        r->online.snapshot.clock.tick++; r->online.authority.rules_tick++;
        mp_level_guest_apply(fall,ground);
        if (own_body) { cam[0]=gameplay.player_pos[0]; walked=cam[0]; }
    }
    *guest_x=gameplay.player_pos[0]; *host_x=body[0];
}

static void guest_walks_both_sides(void) {
    static mp_run_t r; setup(&r); float fall=0,guest_x,host_x; int ground=0;
    mp_prediction_host_t host={0}; uint32_t host_tick=100;
    mp_level_guest_apply(&fall,&ground);
    const float spawn[3]={gameplay.player_pos[0],gameplay.player_pos[1],gameplay.player_pos[2]};
    CHECK(spawn[0]==11);
    /* The first life, before any death. */
    walk_life(&r,&host,&host_tick,1,1,spawn,&fall,&ground,&guest_x,&host_x);
    CHECK(guest_x>spawn[0]+8.0f && host_x>spawn[0]+8.0f && shz_fabsf(guest_x-host_x)<.5f);
    CHECK(gameplay.player_vel[0]>.05f);
    /* Dies, the host holds the body back at its start, new life: same walk, same result. */
    net_snap_player_t *s=&r.online.snapshot.wire[1];
    s->flags=0; r.online.snapshot.clock.tick++; r.online.authority.rules_tick++;
    mp_level_guest_apply(&fall,&ground);
    CHECK(gameplay.player.dead && died_local==1);
    const float dead_x=gameplay.player_pos[0];
    gameplay_guest_own_body(&gameplay,GP_STEP,spawn);
    CHECK(gameplay.player_pos[0]==dead_x); /* the camera of a dead guest moves no body */
    s->flags=NET_SNAP_ALIVE|NET_SNAP_PLACED; memcpy(s->pos,spawn,sizeof spawn);
    r.online.authority.player[1].life=2; r.online.snapshot.clock.tick++; r.online.authority.rules_tick++;
    mp_level_guest_apply(&fall,&ground);
    CHECK(!gameplay.player.dead && gameplay.player_pos[0]==spawn[0] && r.online.prediction.life==2);
    mp_prediction_host_reset(&host);
    walk_life(&r,&host,&host_tick,2,1,spawn,&fall,&ground,&guest_x,&host_x);
    CHECK(guest_x>spawn[0]+8.0f && host_x>spawn[0]+8.0f && shz_fabsf(guest_x-host_x)<.5f);
    /* The old guest: its camera ran away while the claim stayed at the spawn,
     * and the claim held the host's body there, throttle or not. */
    setup(&r); mp_prediction_host_reset(&host);
    mp_level_guest_apply(&fall,&ground);
    walk_life(&r,&host,&host_tick,1,0,spawn,&fall,&ground,&guest_x,&host_x);
    CHECK(guest_x==spawn[0] && host_x<spawn[0]+.25f);
}

static void presentation_clock(void) {
    memset(&gameplay,0,sizeof gameplay);
    gameplay.player.health=40; gameplay.player.shield=20; gameplay.player.camo_ticks=80;
    gameplay.player.damage_flash=.5f; gameplay.player.camo=.7f; gameplay.tick=100;
    gameplay.actors[0]=(gameplay_actor_t){.occupied=1,.state=GP_DEAD,.death_age=.5f,.flash=.5f,.hurt=.5f};
    gameplay.actors[1]=(gameplay_actor_t){.occupied=1,.state=GP_IDLE,.health=30,.shield=20,.cooldown=5,.pos={1,2,3},.vel={.1f,.2f,0}};
    gameplay.projectiles[0].active=1; gameplay.projectiles[0].pos[0]=3;
    gameplay.pickups[0].occupied=1; gameplay.pickups[0].pos[0]=4;
    expected=gameplay;
    gameplay_update_guest(&gameplay,GP_STEP*2);
    expected.tick+=2; expected.accumulator=0;
    for(unsigned n=0;n<2;n++) {expected.player.damage_flash-=GP_STEP;expected.actors[0].death_age+=GP_STEP;expected.actors[0].flash-=GP_STEP;expected.actors[0].hurt-=GP_STEP;}
    /* Fast-math constant folding differs by one ULP from the runtime corpse
     * clock. Check the five permitted float changes numerically, then require
     * every other byte (including all combat/projectile/pickup state) exact. */
    CHECK(NEAR(gameplay.accumulator,expected.accumulator));
    CHECK(NEAR(gameplay.player.damage_flash,expected.player.damage_flash));
    CHECK(NEAR(gameplay.actors[0].death_age,expected.actors[0].death_age));
    CHECK(NEAR(gameplay.actors[0].flash,expected.actors[0].flash));
    CHECK(NEAR(gameplay.actors[0].hurt,expected.actors[0].hurt));
    expected.accumulator=gameplay.accumulator;
    expected.player.damage_flash=gameplay.player.damage_flash;
    expected.actors[0].death_age=gameplay.actors[0].death_age;
    expected.actors[0].flash=gameplay.actors[0].flash;
    expected.actors[0].hurt=gameplay.actors[0].hurt;
    CHECK(!memcmp(&gameplay,&expected,sizeof gameplay)); /* includes every combat/projectile/pickup byte */
    const float invalids[]={0,-1};
    for(unsigned i=0;i<2;i++) gameplay_update_guest(&gameplay,invalids[i]);
    uint32_t bits=0x7fc00000u; float bad; memcpy(&bad,&bits,4); gameplay_update_guest(&gameplay,bad);
    CHECK(!memcmp(&gameplay,&expected,sizeof gameplay));
    gameplay_update_guest(&gameplay,1.0f);
    CHECK(gameplay.tick==102+GP_MAX_STEPS && gameplay.dropped_ticks==1 && gameplay.player.shield==20 && gameplay.player.camo_ticks==80);
    gameplay.player.body_stun=.5f;gameplay.player.stun_ticks=3;
    gameplay_update_guest(&gameplay,GP_STEP*2);CHECK(gameplay.player.stun_ticks==1 && gameplay.player.body_stun==.5f);
    gameplay_update_guest(&gameplay,GP_STEP);CHECK(!gameplay.player.stun_ticks && !gameplay.player.body_stun);
    gameplay.player.stun_ticks=3;gameplay.player.body_stun=.5f;gameplay.player.dead=1;
    gameplay_update_guest(&gameplay,GP_STEP);CHECK(!gameplay.player.stun_ticks && !gameplay.player.body_stun);
}

static float damage_trace(void *u,const float a[3],const float b[3],float radius) {
    (void)u;(void)a;(void)b;(void)radius;return 1;
}
static void damage_event(void *u,unsigned kind,uint32_t id,const float pos[3],const float target[3]) {
    (void)u;
    if(kind==GP_EVENT_HUMAN_STUN) mp_level_remote_stun(id,target);
    if(kind==GP_EVENT_HUMAN_IMPULSE || kind==GP_EVENT_HUMAN_HURT) mp_level_remote_damage(kind,id,pos,target);
}
static const gameplay_world_t damage_world={.trace=damage_trace,.event=damage_event};
static int offer_position(mp_run_t *host,uint32_t tick) {
    net_input_guest_t history={0};net_input_t in;uint8_t packet[MP_INPUT_BYTES];
    net_action_t action={.weapon=-1,.grenade=-1,.zoom=-1,.throttle_i=1};
    net_input_guest_tick(&history,1,tick,10,&action,&in);
    mp_input_prediction_t pose={.tick=tick,.life=1,.valid=1};
    unsigned len=mp_input_put(packet,NET_PROTO,&in,7,host->online.ticket.match.seed,1,&pose);
    CHECK(len==MP_INPUT_BYTES);mp_level_receive(host,NET_K_INPUT,packet,len);
    CHECK(host->online.remote[0].input.valid); /* only position claims are fenced */
    return host->online.remote[0].prediction.pending.valid;
}

/* A real host hit, production callbacks/send/receive/application/ACK, with a
 * copied datagram at the platform boundary. No health/score replay on guest. */
static void host_guest_damage(void) {
    static mp_run_t host,guest; setup(&host);host.online.ticket.role=NET_ROLE_HOST;host.online.ticket.me=0;
    host.match.game.tick=10;
    memset(&table,0,sizeof table);
    table.projectiles[0]=(wpn_projectile_def_t){.tag=200,.v0=1,.vf=1,.max_range=20,
        .impact_min=10,.impact_lo=10,.impact_hi=10,.model_tag=WPN_NONE,.contrail_tag=WPN_NONE};
    memset(table.projectile_damage,WPN_NO_DAMAGE,sizeof table.projectile_damage);
    table.projectile_damage[0].damage[WPN_DAMAGE_IMPACT]=0;
    table.damages[0].instantaneous_acceleration=6;
    table.damages[0].stun=.3f;table.damages[0].maximum_stun=.8f;table.damages[0].stun_time=.2f;
    for(unsigned k=0;k<WPN_MATERIALS;k++) table.damages[0].material_modifier[k]=1;
    for(int i=0;i<WPN_DIFF_ROWS;i++) for(int j=0;j<4;j++) table.difficulty.rows[i][j]=1;
    table.damage_count=table.projectile_count=table.loaded=1;
    gameplay_init(&gameplay,1,7); gameplay_set_projectile_defs(table.projectiles,1,NULL,0);
    gameplay_mp_t rules={.damage_scale=1};
    for(unsigned i=0;i<GP_MP_FACTION_SLOTS;i++) rules.team[i]=(int8_t)i;
    gameplay_mp_set(&rules);
    const float at[3]={3,0,0},origin[3]={0,0,.25f},dir[3]={1,0,0};
    int slot=gameplay_spawn(&gameplay,0,0,0,GP_MARINE,GP_HUMAN,at,0);CHECK(slot>=0);
    mp_match_bind(&host.match,1,slot);
    gameplay_actor_t *a=&gameplay.actors[slot];
    a->faction=GP_MP_FACTION0;a->ai_flags=GP_AI_BRAINDEAD|GP_AI_REMOTE_HUMAN;
    a->health=a->max_body=100;a->shield=a->max_shield=0;
    gameplay_shot_t shot;
    for(int n=0;n<2;n++) {
        host.online.remote[0].prediction.pending.valid=host.online.remote[0].prediction.echo_valid=1;
        (void)gameplay_hitscan_def(&gameplay,0,origin,dir,-1,&damage_world,&shot);
        CHECK(shot.bodies==1 && host.online.remote[0].damage.written==(unsigned)n+1 && !mp_leave);
        CHECK(!host.online.remote[0].prediction.pending.valid && !host.online.remote[0].prediction.echo_valid);
    }
    const mp_damage_event_t first=host.online.remote[0].damage.event[1],second=host.online.remote[0].damage.event[2];
    CHECK(first.life==1 && first.tick==11 && NEAR(first.stun,.3f) && NEAR(second.stun,.6f));
    CHECK(first.stun_ticks==9 && second.stun_ticks==15 && first.scale==1);
    for(unsigned k=0;k<3;k++) CHECK(NEAR(first.impulse[k],second.impulse[k]) && NEAR(a->pos[k],at[k]));
    CHECK(NEAR(shz_vec3_magnitude(shz_vec3_init(first.impulse[0],first.impulse[1],first.impulse[2])),2.1f));
    CHECK(!mp_damage_prediction_allowed(&host.online.remote[0].damage,100));
    mp_level_damage_send();CHECK(wire_sends==1 && wire_kind==NET_K_DAMAGE && wire_len==112);
    uint8_t sent[MP_DAMAGE_BYTES];unsigned sent_len=wire_len;memcpy(sent,wire_data,wire_len);
    mp_level_damage_send();CHECK(wire_sends==1); /* no catch-up burst */
    gameplay_mp_set(NULL);gameplay_release(&gameplay);
    setup(&guest);float fall=0;int ground=0;mp_level_guest_apply(&fall,&ground);
    gameplay.tick=20;
    const float health=gameplay.player.health,shield=gameplay.player.shield;
    const mp_game_t score=guest.match.game;
    mp_level_receive(&guest,NET_K_DAMAGE,sent,sent_len);
    CHECK(guest.online.damage_rx.ready && !guest.online.damage_rx.applied_any);
    mp_level_damage_send();CHECK(!wire_sends); /* receipt is not application */
    mp_level_guest_apply(&fall,&ground); /* no new SNAP, both reactions still apply */
    CHECK(guest.online.damage_rx.applied==2 && rumbles==2 && rumble_id==second.effect && rumble_scale==1);
    CHECK(gameplay.player.hit_serial==2 && zoom_level==-1 && gameplay.player.stun_ticks==15);
    for(unsigned k=0;k<3;k++) CHECK(NEAR(gameplay.player.knock[k],2*first.impulse[k]));
    CHECK(gameplay.player.health==health && gameplay.player.shield==shield && !memcmp(&score,&guest.match.game,sizeof score));
    /* Snapshot older than the hit corrects position without erasing impulse. */
    guest.online.snapshot.clock.tick=10; /* duplicate is also harmless */
    mp_level_guest_apply(&fall,&ground);CHECK(rumbles==2);
    mp_level_damage_send();CHECK(wire_sends==1 && wire_kind==NET_K_DAMAGE_ACK);
    uint8_t ack[MP_DAMAGE_ACK_BYTES];memcpy(ack,wire_data,sizeof ack);
    mp_run=&host;
    CHECK(!offer_position(&host,19)); /* INPUT reached host before application ACK */
    /* Lost ACK: resend same application records under the next outer sequence. */
    wire_ms=500;mp_level_damage_send();CHECK(wire_kind==NET_K_DAMAGE && wire_len==sent_len);
    mp_level_receive(&host,NET_K_DAMAGE_ACK,ack,sizeof ack);
    CHECK(host.online.remote[0].damage.ack==2 && !mp_damage_prediction_allowed(&host.online.remote[0].damage,20));
    CHECK(!mp_damage_prediction_allowed(&host.online.remote[0].damage,19) && mp_damage_prediction_allowed(&host.online.remote[0].damage,21));
    CHECK(!offer_position(&host,20) && offer_position(&host,21)); /* ACK before old/new INPUT */
    mp_run=&guest;mp_level_receive(&guest,NET_K_DAMAGE,wire_data,wire_len);
    mp_level_guest_apply(&fall,&ground);CHECK(rumbles==2 && gameplay.player.hit_serial==2);
    wire_ms=900;mp_level_damage_send();CHECK(wire_kind==NET_K_DAMAGE_ACK);
    /* Snapshot with this hit's velocity takes over once and clears pending impulse. */
    guest.online.snapshot.clock.tick=12;guest.online.authority.rules_tick=12;
    guest.online.snapshot.wire[1].pos[0]=30;guest.online.snapshot.wire[1].vel[0]=.3f;
    mp_level_guest_apply(&fall,&ground);CHECK(gameplay.player.knock[0]==0 && NEAR(walk_vel[0],9));
    /* A delayed third hit already represented by that velocity gets feedback,
     * not another acceleration. Its stale stun timer is aged on host time. */
    mp_damage_event_t third=second;third.tick=11;third.stun_ticks=1;
    CHECK(mp_damage_push(&host.online.remote[0].damage,&third));
    mp_run=&host;wire_ms=1300;mp_level_damage_send();
    mp_run=&guest;mp_level_receive(&guest,NET_K_DAMAGE,wire_data,wire_len);
    mp_level_guest_apply(&fall,&ground);CHECK(rumbles==3 && gameplay.player.knock[0]==0 && !gameplay.player.stun_ticks);
    /* Future life waits; new-life snapshot retires obsolete events and never
     * borrows their damage, score or impulse. Death is snapshot-owned too. */
    mp_damage_event_t future=first;future.life=2;future.tick=30;future.flags=MP_DAMAGE_KILLED;
    CHECK(mp_damage_push(&host.online.remote[0].damage,&future));
    mp_run=&host;wire_ms=1700;mp_level_damage_send();
    mp_run=&guest;mp_level_receive(&guest,NET_K_DAMAGE,wire_data,wire_len);mp_level_guest_apply(&fall,&ground);
    CHECK(guest.online.damage_rx.applied==3 && !gameplay.player.dead && rumbles==3);
    guest.online.authority.player[1].life=3;guest.online.snapshot.clock.tick=31;
    mp_level_guest_apply(&fall,&ground);CHECK(guest.online.damage_rx.applied==4 && rumbles==3 && !gameplay.player.dead);
    /* Queue pressure is an explicit match failure, not a silently lost hit. */
    mp_run=&host;mp_leave=0;host.match.game.over=0;
    memset(&host.online.remote[0].damage,0,sizeof host.online.remote[0].damage);
    gameplay.actors[5]=(gameplay_actor_t){.occupied=1,.id=0,.state=GP_IDLE,.ai_flags=GP_AI_REMOTE_HUMAN};gameplay.mp_hurt_id=0;
    host.match.actor_of[1]=5;
    const float effect[3]={1,1,0};
    for(unsigned n=0;n<MP_DAMAGE_QUEUE;n++) mp_level_remote_damage(GP_EVENT_HUMAN_HURT,WPN_NONE,at,effect);
    CHECK(!mp_leave && host.online.remote[0].damage.written==32);
    mp_level_remote_damage(GP_EVENT_HUMAN_HURT,WPN_NONE,at,effect);
    CHECK(!mp_leave && host.online.remote[0].damage_dropped==1 && host.online.remote[0].damage.written==32);
}

static void snapshot_damage_order(void) {
    static mp_run_t guest;setup(&guest);float fall=0;int ground=0;mp_level_guest_apply(&fall,&ground);
    mp_damage_tx_t host={0};uint8_t data[MP_DAMAGE_BYTES];
    mp_damage_event_t e={.life=1,.tick=14,.effect=WPN_NONE,.impulse={3,0,1},.stun=.5f,.stun_ticks=12,.scale=1};
    CHECK(mp_damage_push(&host,&e));unsigned n=mp_damage_send(&host,7,0,0,1,data);
    CHECK(mp_damage_receive(&guest.online.damage_rx,7,0,data,n));
    mp_level_guest_apply(&fall,&ground);CHECK(gameplay.player.knock[0]==3 && rumbles==1);
    guest.online.snapshot.clock.tick=12;guest.online.authority.rules_tick=12;
    guest.online.snapshot.wire[1].pos[0]=40;guest.online.snapshot.wire[1].vel[0]=.9f;
    walk_vel[0]=2;mp_level_guest_apply(&fall,&ground);
    CHECK(cam[0]==40 && walk_vel[0]==2 && gameplay.player.knock[0]==3 && zoom_level==-1);
    /* Once the local mover consumed it, an older correction still cannot rewind velocity. */
    walk_vel[0]+=gameplay.player.knock[0];memset(gameplay.player.knock,0,sizeof gameplay.player.knock);
    guest.online.snapshot.clock.tick=13;guest.online.snapshot.wire[1].pos[0]=50;
    mp_level_guest_apply(&fall,&ground);CHECK(walk_vel[0]==5 && gameplay.player.knock[0]==0);
    guest.online.snapshot.clock.tick=15;guest.online.snapshot.wire[1].pos[0]=60;guest.online.snapshot.wire[1].vel[0]=.2f;
    mp_level_guest_apply(&fall,&ground);CHECK(NEAR(walk_vel[0],6) && guest.online.damage_velocity_tick==15);
    /* Future life arrives before its spawn snapshot, then applies feedback
     * without treating the killed flag as local health/death authority. */
    e.life=2;e.tick=20;e.flags=MP_DAMAGE_KILLED;
    CHECK(mp_damage_push(&host,&e));n=mp_damage_send(&host,7,0,1000,1,data);
    CHECK(mp_damage_receive(&guest.online.damage_rx,7,0,data,n));mp_level_guest_apply(&fall,&ground);
    CHECK(guest.online.damage_rx.applied==1 && rumbles==1);
    guest.online.authority.player[1].life=2;guest.online.snapshot.clock.tick=21;guest.online.authority.rules_tick=21;
    mp_level_guest_apply(&fall,&ground);
    CHECK(guest.online.damage_rx.applied==2 && rumbles==2 && !gameplay.player.dead && gameplay.player.health==50);
    CHECK(gameplay.player.knock[0]==0 && gameplay.player.stun_ticks==11);
    /* Prediction fence ordering across the guest clock wrap. */
    host.ack=host.written;host.guest_tick_valid=1;host.guest_tick=UINT32_MAX;
    CHECK(!mp_damage_prediction_allowed(&host,UINT32_MAX) && mp_damage_prediction_allowed(&host,0));
}

/* The third console of host, guest, this guest, bot: same code, its own slot. */
static void guest_of_three(void) {
    static mp_run_t r; setup(&r); float fall=0; int ground=0;
    r.online.ticket.me=2; r.online.ticket.humans=3; r.online.ticket.bots=1; r.online.ticket.nonce[2]=7;
    mp_match_begin(&r.match,0,3,0,15);
    for (unsigned wire=0;wire<4;wire++) {
        r.online.snapshot.wire[wire]=(net_snap_player_t){.player=(uint8_t)wire,.flags=NET_SNAP_ALIVE|NET_SNAP_PLACED,
            .killer=NET_SNAP_NO_PLAYER,.weapon=NET_INPUT_NONE,.kind=WPN_RIFLE,.body=.5f,.shield=.25f,.pos={10.0f+wire,3,2},.camo=wire==3 ? .5f : 0.0f};
        mp_authority_player_t *a=&r.online.authority.player[wire];
        a->life=1; a->speed=1; a->team=(uint8_t)wire; a->score=(int)wire*10; a->kills=(uint16_t)wire;
        a->weapon[0]=(mp_authority_weapon_t){.kind=WPN_RIFLE,.mag=7,.reserve=42}; a->weapon[1]=(mp_authority_weapon_t){.kind=WPN_TYPES}; a->zoom=-1;
    }
    r.online.snapshot.wire[2].weapon=0;
    mp_level_guest_apply(&fall,&ground);
    CHECK(born_local==1 && born_remote==3);
    CHECK(gameplay.player_pos[0]==12);                                 /* my own wire slot */
    CHECK(gameplay.actors[6].pos[0]==10 && gameplay.actors[5].pos[0]==11 && gameplay.actors[7].pos[0]==13);   /* local 2 = host, local 1 = guest 1, local 3 = the bot */
    CHECK(r.match.game.p[0].score==20 && r.match.game.p[2].score==0 && r.match.game.p[1].score==10 && r.match.game.p[3].score==30);
    CHECK(gameplay.actors[7].weapon==WPN_RIFLE && r.bot_camo[2]==.5f);
    /* A killer is named in the same mapping. */
    r.online.snapshot.wire[2].flags=0; r.online.snapshot.wire[2].killer=3; r.online.snapshot.wire[1].flags=0; r.online.snapshot.wire[1].killer=0;
    r.online.snapshot.clock.tick++; mp_level_guest_apply(&fall,&ground);
    CHECK(gameplay.player.dead && r.online.dead_killer[0]==3 && r.online.dead_killer[1]==2 && r.match.actor_of[1]==-1 && died_remote==1);
    /* The other guest's console left: its row and body go, for good. */
    r.online.snapshot.wire[1].unit_flags=NET_SNAP_UNIT_GONE; r.online.authority.in_game=0x0Du; r.online.authority.rules_valid=1;
    r.online.snapshot.clock.tick++; mp_level_guest_apply(&fall,&ground);
    CHECK(!r.match.game.p[1].in_game && !r.match.game.p[1].alive && forgot[1]==1 && r.match.game.p[2].in_game && r.match.game.p[3].in_game);
    r.online.snapshot.clock.tick++; mp_level_guest_apply(&fall,&ground); CHECK(forgot[1]==1);
}

int main(void) {
    guest_lifecycle(); guest_of_three(); guards_and_retry(); guest_position_correction(); guest_walks_both_sides(); presentation_clock(); host_guest_damage(); snapshot_damage_order();
    puts("PASS guest state: life mapping, no-statistics death, direct inventory, rules and presentation-only clock");
    return 0;
}

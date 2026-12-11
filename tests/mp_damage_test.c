/* Real hitscan/damage/update code with synthetic tags; no private game assets. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../src/weapon.c"
#include "gameplay.h"
#if DCE_MULTIPLAYER
#include "mp_motion.h"
#endif
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c); exit(1); } } while (0)
static gameplay_t g;
static uint32_t hash = 2166136261u;
static void hash_bytes(const void *p, size_t n) {
    const unsigned char *b = p;
    while(n--) { hash ^= *b++; hash *= 16777619u; }
}
static float clear(void *u,const float a[3],const float b[3],float radius) {
    (void)u;(void)a;(void)b;(void)radius;return 1;
}
#if DCE_MULTIPLAYER
static mp_motion_t reaction;
#endif
static int stun_events;
static void event(void *u,unsigned kind,uint32_t id,const float pos[3],const float target[3]) {
    (void)u;(void)id;(void)pos;(void)kind;
    (void)target;
#if DCE_MULTIPLAYER
    if(kind==GP_EVENT_HUMAN_STUN) {
        stun_events++;
        mp_motion_stun(&reaction,target,.1f,1.0f,g.tick);
    }
#endif
}
static const gameplay_world_t world={.trace=clear,.event=event};
static gameplay_mp_t match;
static int slot;
static void setup(int online,int remote,unsigned flags,float damage) {
    memset(&table,0,sizeof table);
    table.projectiles[0]=(wpn_projectile_def_t){.tag=200,.v0=1,.vf=1,.max_range=20,
        .impact_min=damage,.impact_lo=damage,.impact_hi=damage,.model_tag=WPN_NONE,.contrail_tag=WPN_NONE};
    memset(table.projectile_damage,WPN_NO_DAMAGE,sizeof table.projectile_damage);
    table.projectile_damage[0].damage[WPN_DAMAGE_IMPACT]=0;
    table.damages[0].instantaneous_acceleration=6;
    for(unsigned k=0;k<WPN_MATERIALS;k++) table.damages[0].material_modifier[k]=1;
    for(int i=0;i<WPN_DIFF_ROWS;i++) for(int j=0;j<4;j++) table.difficulty.rows[i][j]=1;
    table.damage_count=1;table.projectile_count=1;table.loaded=1;
    gameplay_init(&g,1,7);
#if DCE_MULTIPLAYER
    mp_motion_reset(&reaction);
#endif
    stun_events=0;
    gameplay_set_stun_limits(.1f,1.0f);
    gameplay_set_projectile_defs(table.projectiles,1,NULL,0);
    memset(&match,0,sizeof match);match.damage_scale=1;
    for(unsigned i=0;i<GP_MP_FACTION_SLOTS;i++) match.team[i]=(int8_t)i;
    if(online) gameplay_mp_set(&match);
    const float pos[3]={remote?3:-3,0,0};
    slot=gameplay_spawn(&g,0,0,0,GP_MARINE,GP_HUMAN,pos,0);CHECK(slot>=0);
    gameplay_actor_t *a=&g.actors[slot];
    a->faction=online?GP_MP_FACTION0:GP_COVENANT;
    a->ai_flags=(uint16_t)(GP_AI_BRAINDEAD|flags);
    a->health=a->max_body=100;a->shield=a->max_shield=0;
    g.player.shield=0;g.player.health=100;
    g.player_pos[0]=remote?0:3;g.player_pos[1]=g.player_pos[2]=0;
}
static void shot(int remote) {
    const float origin[3]={0,0,.25f},dir[3]={1,0,0};
    gameplay_shot_t result;
    (void)gameplay_hitscan_def(&g,0,origin,dir,remote?-1:slot,&world,&result);
    CHECK(result.bodies==1);
}
static float magnitude(const float v[3]) { return shz_vec3_magnitude(shz_vec3_init(v[0],v[1],v[2])); }
static void release(void) { gameplay_mp_set(NULL);gameplay_release(&g); }
static void campaign_trace(void) {
    for(int remote=0;remote<2;remote++) {
        setup(0,remote,GP_AI_REMOTE_HUMAN,10);shot(remote);
        const float *v=remote?g.knock_actor[slot]:g.player.knock;
        CHECK(magnitude(v)>0);hash_bytes(v,12);
        gameplay_update(&g,1.0f/30.0f,g.player_pos,&world);
        hash_bytes(g.knock_actor[slot],12);hash_bytes(g.actors[slot].pos,12);
        release();
    }
}
#if DCE_MULTIPLAYER
static void stun_and_fall(void) {
    setup(1,0,0,10);
    table.damages[0].stun=.3f;table.damages[0].maximum_stun=.8f;table.damages[0].stun_time=.2f;
    shot(0);shot(0);
    const float body=g.player.body_stun;const unsigned ticks=g.player.stun_ticks;
    CHECK(body>.59f && body<.61f && ticks==15 && !stun_events);release();
    setup(1,1,GP_AI_REMOTE_HUMAN,10);
    table.damages[0].stun=.3f;table.damages[0].maximum_stun=.8f;table.damages[0].stun_time=.2f;
    shot(1);shot(1);
    CHECK(stun_events==2 && reaction.stun==body && reaction.stun_ticks==ticks);
    mp_motion_stun_tick(&reaction,g.tick);CHECK(reaction.stun_ticks==ticks);
    for(unsigned k=1;k<=ticks;k++) mp_motion_stun_tick(&reaction,g.tick+k);
    CHECK(reaction.stun==0 && reaction.stun_ticks==0);
    const float heavy[3]={2,1,9};
    const uint32_t now=g.tick+ticks;
    mp_motion_stun(&reaction,heavy,.1f,1,now);CHECK(reaction.stun==1 && reaction.stun_ticks==30);
    const float weak[3]={.1f,.2f,0};
    mp_motion_stun(&reaction,weak,.1f,1,now);CHECK(reaction.stun==1 && reaction.stun_ticks==30);
    mp_motion_stun_tick(&reaction,now+3);CHECK(reaction.stun_ticks==27);
    mp_motion_stun_tick(&reaction,now+3);CHECK(reaction.stun_ticks==27);
    mp_motion_stun_tick(&reaction,now+2);CHECK(reaction.stun_ticks==27);
    mp_motion_stun(&reaction,weak,.1f,1,now+8);CHECK(reaction.stun_ticks==22);
    mp_motion_stun_tick(&reaction,now+30);CHECK(reaction.stun==0 && reaction.stun_ticks==0);
    /* Clock wrap preserves elapsed time; a new hit cannot revive expired stun. */
    mp_motion_reset(&reaction);
    mp_motion_stun(&reaction,heavy,.1f,1,UINT32_MAX-2);
    mp_motion_stun_tick(&reaction,1);CHECK(reaction.stun_ticks==26);
    mp_motion_stun(&reaction,weak,.1f,1,40);CHECK(reaction.stun==.1f && reaction.stun_ticks==3);
    mp_motion_reset(&reaction);CHECK(reaction.stun==0 && !reaction.stun_ticks && !reaction.air_ticks);
    reaction.air_ticks=7;reaction.grounded=1;
    CHECK(mp_motion_landing_damage(&reaction,MP_MOTION_LAND,FALL_MAX_SPEED)==0);
    reaction.air_ticks=8;
    CHECK(mp_motion_landing_damage(&reaction,MP_MOTION_LAND,FALL_MAX_SPEED)==155 && !reaction.air_ticks);
    CHECK(mp_motion_landing_damage(&reaction,0,FALL_MAX_SPEED)==0);
    reaction.air_ticks=255;reaction.grounded=0;
    CHECK(mp_motion_landing_damage(&reaction,0,0)==0 && reaction.air_ticks==255);
    /* #530 a Halo 2 arena's law: nothing to 6.21 wu/s, 0 .. 125 up to 8.01, 125 above 9.48 */
    CHECK(fall_damage_h2_amount(6.2f)==0 && fall_damage_h2_amount(8.1f)==125 && fall_damage_h2_amount(9.5f)==125);
    CHECK(fabsf(fall_damage_h2_amount((FALL_H2_MIN_SPEED+FALL_H2_MAX_SPEED)*.5f)-62.5f)<.01f);
#if DCE_MULTIPLAYER
    fall_h2_arena=1;reaction.air_ticks=8;reaction.grounded=1;
    CHECK(mp_motion_landing_damage(&reaction,MP_MOTION_LAND,FALL_KILL_SPEED)==125);   /* Halo CE's kill speed: the Halo 2 125, not 155 */
    fall_h2_arena=0;
#endif
    release();
}
static void human_impulses(void) {
    float local[3];
    setup(1,0,0,10);shot(0);memcpy(local,g.player.knock,sizeof local);
    CHECK(shz_fabsf(magnitude(local)-2.1f)<.0001f);
    CHECK(shz_fabsf(local[2]/local[0]-.45f)<.0001f);release();
    setup(1,1,GP_AI_REMOTE_HUMAN,10);shot(1);
    for(int k=0;k<3;k++) CHECK(shz_fabsf(g.knock_actor[slot][k]*30-local[k])<.0001f);
    /* Multiple hits accumulate; ordinary actor updates must not consume them. */
    shot(1);float pending[3],pos[3];
    memcpy(pending,g.knock_actor[slot],12);memcpy(pos,g.actors[slot].pos,12);
    for(int k=0;k<3;k++) CHECK(shz_fabsf(pending[k]*30-local[k]*2)<.0001f);
    gameplay_update(&g,1.0f/30.0f,g.player_pos,&world);
    CHECK(!memcmp(pending,g.knock_actor[slot],12) && !memcmp(pos,g.actors[slot].pos,12));
    g.actors[slot].occupied=0;
    const int respawn=gameplay_spawn(&g,99,0,0,GP_MARINE,GP_HUMAN,pos,0);
    CHECK(respawn==slot && magnitude(g.knock_actor[respawn])==0 && !(g.actors[respawn].ai_flags&GP_AI_REMOTE_HUMAN));
    release();
    setup(1,1,GP_AI_REMOTE_HUMAN|GP_AI_IMPERVIOUS,10);shot(1);
    CHECK(magnitude(g.knock_actor[slot])==0 && g.actors[slot].health<100);release();
    setup(1,1,GP_AI_REMOTE_HUMAN,10);g.actors[slot].flags|=GP_ACTOR_INVULNERABLE;shot(1);
    CHECK(magnitude(g.knock_actor[slot])==0 && g.actors[slot].health==100);release();
    /* Lethal aftermath gets the full impulse; it cannot move a living unit. */
    setup(1,1,GP_AI_REMOTE_HUMAN,1000);shot(1);
    CHECK(g.actors[slot].state==GP_DEAD);
    CHECK(shz_fabsf(magnitude(g.knock_actor[slot])*30-4.2f)<.0001f);release();
    setup(1,0,0,1000);shot(0);CHECK(g.player.dead);
    CHECK(shz_fabsf(magnitude(g.player.knock)-4.2f)<.0001f);release();
    /* Offline bot retains its existing AI push and consumes it normally. */
    setup(1,1,0,10);shot(1);
    CHECK(shz_fabsf(g.knock_actor[slot][0]-.2f)<.0001f && g.knock_actor[slot][2]==0);
    const float before=g.actors[slot].pos[0];
    gameplay_update(&g,1.0f/30.0f,g.player_pos,&world);
    CHECK(g.actors[slot].pos[0]>before && g.knock_actor[slot][0]<.2f);release();
}
#endif
int main(void) {
    campaign_trace();
#if DCE_MULTIPLAYER
    human_impulses();stun_and_fall();
#endif
    printf("PASS damage campaign %08x; gameplay state %u B\n",hash,(unsigned)sizeof(gameplay_t));
    return 0;
}

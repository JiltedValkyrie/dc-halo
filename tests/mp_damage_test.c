/* Real hitscan/damage/update code with synthetic tags; no private game assets. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/weapon.c"
#include "gameplay.h"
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
static const gameplay_world_t world={.trace=clear};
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
    human_impulses();
#endif
    printf("PASS damage campaign %08x; gameplay state %u B\n",hash,(unsigned)sizeof(gameplay_t));
    return 0;
}

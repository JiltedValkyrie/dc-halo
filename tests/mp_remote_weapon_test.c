/* Synthetic tags, real weapon/gameplay code and extracted production level
 * functions. Platform rendering, physics-tag lookup and motion are boundaries;
 * the human capsule has its own real-mover fixture. No private assets. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/weapon.c"
#include "mp_weapon.h"
#include "mp_snapshot.h"
#include "mp_authority.h"
#include "mp_input.h"
#include "mp_prediction.h"
#include "mp_prediction_host.h"
#include "mp_damage.h"
#include "mp_motion.h"
#include "mp_net.h"
#include "mp_level.h"
#include "mp_nav.h"
#include "grenade_throw.h"
#include "anim.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c); exit(1); } } while (0)
static gameplay_t gameplay;
static int mp_leave, tags_available=1, motion_calls;
static int mp_mode=2;
static weapon_t weapon;
static gthrow_t player_throw;
static struct { anim_set_t set; } throw_graph;
typedef struct { uint32_t tag; typeof(throw_graph) *graph; int16_t stance_idle[WPN_TYPES+1]; } model_t;
static model_t models[1];
static unsigned model_count=1;
static uint8_t throw_blob[64+4*48];
static float yaw;
static int devices, opened_device=-1, sound_calls;
static void devices_melee_open(int *d,unsigned device) { (void)d;opened_device=(int)device; }
static void world_sound(const float pos[3],uint32_t sound,int volume) { (void)pos;(void)sound;CHECK(volume==200);sound_calls++; }
static uint16_t motion_flags;
static char campaign_error[128];
static int fx_pool;
static float clear_trace(void *u,const float a[3],const float b[3],float radius) {
    (void)u;(void)a;(void)b;(void)radius;return 1.0f;
}
static gameplay_world_t combat_world = {.trace=clear_trace};
static void fx_impact_ex(void *p,const float a[3],const float b[3],int scorch) { (void)p;(void)a;(void)b;(void)scorch; }
static int fx_scorch_on_structure(const float a[3],const float b[3]) { (void)a;(void)b;return 0; }
int amove_player_tags(bipmove_player_info_t *pi,bipmove_kind_t *kind) {
    memset(pi,0,sizeof *pi); memset(kind,0,sizeof *kind);
    pi->run_forward_speed=2.5f;
    kind->standing_camera_height=.35f;kind->crouching_camera_height=.2f;return tags_available;
}
static int actor_slot;
static int mp_level_bot_slot(int p) { return p==1 ? actor_slot : -1; }
#include "mp_fx_stub.inc"
#include "mp_modes_stubs.h"
#include "mp_remote_weapon_generated.h"

static const float eye[3]={0,0,.35f}, direction[3]={1,0,0};
static void throw_tags(void) {
    memset(throw_blob,0,sizeof throw_blob);memcpy(throw_blob,"DCN2",4);throw_blob[6]=4;
    const char *names[]={"stand rifle idle","stand rifle throw-grenade","stand pistol idle","stand pistol throw-grenade"};
    for(unsigned i=0;i<4;i++) {
        uint8_t *e=throw_blob+64+i*48;strcpy((char *)e,names[i]);
        e[32]=(i==1?38:i==3?24:1);e[46]=(i==1?9:i==3?7:0);
    }
    /* MP bake preserves the source class slot-20 target in each idle. */
    throw_blob[64+46]=2;throw_blob[64+47]=0x80;
    throw_blob[64+2*48+46]=4;throw_blob[64+2*48+47]=0x80;
    CHECK(!anim_set_init(&throw_graph.set,throw_blob,sizeof throw_blob));
    models[0].tag=0;models[0].graph=&throw_graph;
    models[0].stance_idle[WPN_RIFLE]=0;models[0].stance_idle[WPN_PISTOL]=2;
}
static void fixture_tags(void) {
    builtin_init();
    memset(&table,0,sizeof table);
    for(unsigned k=0;k<WPN_TYPES;k++) table.weapons[k].tag=WPN_NONE;
    for(int k=0;k<2;k++) {
        table.weapons[k]=builtin[k]; table.weapons[k].first_trigger=(uint8_t)k;
        table.weapons[k].tag=(uint32_t)(100+k);
        table.weapons[k].rounds_total_initial=48;table.weapons[k].rounds_loaded_maximum=12;
        table.weapons[k].rounds_reloaded=12;
        table.triggers[k]=builtin_triggers[k];table.triggers[k].projectile_def=0;
        table.triggers[k].hitscan=1;table.triggers[k].projectiles_per_shot=1;
        table.triggers[k].rof_initial=table.triggers[k].rof_final=10;
        table.triggers[k].error_lo=table.triggers[k].error_hi=0;
    }
    table.weapons[WPN_PISTOL].zoom_levels=2;
    table.triggers[WPN_PISTOL].flags|=WPN_TRIGGER_LATCHED;
    table.weapons[WPN_PLASMA_PISTOL]=table.weapons[WPN_PISTOL];
    wpn_def_t *d=&table.weapons[WPN_PLASMA_PISTOL];
    d->tag=102;d->first_trigger=2;d->trigger_count=2;d->zoom_levels=0;
    d->rounds_loaded_maximum=0;d->rounds_total_initial=0;
    d->heat_overheated=.8f;d->heat_recovery=.4f;
    table.triggers[2]=table.triggers[1];table.triggers[2].magazine=-1;table.triggers[2].charging_ticks=2;
    table.triggers[2].charged_ticks=10;table.triggers[2].heat_per_round=.1f;table.triggers[2].age_per_round=.05f;
    table.triggers[3]=table.triggers[2];table.triggers[3].charging_ticks=0;
    table.triggers[3].projectile_def=1;table.triggers[3].hitscan=0;
    table.triggers[3].heat_per_round=.3f;table.triggers[3].age_per_round=.2f;
    table.projectiles[0]=(wpn_projectile_def_t){.tag=200,.v0=1,.vf=1,.max_range=20,
        .impact_min=20,.impact_lo=20,.impact_hi=20,.model_tag=WPN_NONE,.contrail_tag=WPN_NONE};
    table.projectiles[1]=table.projectiles[0];table.projectiles[1].tag=201;
    memset(table.projectile_damage,WPN_NO_DAMAGE,sizeof table.projectile_damage);
    for(int i=0;i<WPN_DIFF_ROWS;i++) for(int j=0;j<4;j++) table.difficulty.rows[i][j]=1;
    table.trigger_count=4;table.projectile_count=2;table.loaded=1;
    table.melee[WPN_RIFLE]=(wpn_melee_t){.damage_min=10,.damage_lo=30,.damage_hi=30,
        .damage=0,.response=WPN_NO_DAMAGE,.fp_ticks=8,.key_frame=2,.sound_frame=1,.anim_sound=301,.damage_sound=302};
    table.melee[WPN_PISTOL]=table.melee[WPN_RIFLE];
    table.melee[WPN_PLASMA_PISTOL]=table.melee[WPN_RIFLE];
    table.damage_count=1;
    for(unsigned k=0;k<WPN_MATERIALS;k++) table.damages[0].material_modifier[k]=1;
    gameplay_set_projectile_defs(table.projectiles,2,NULL,0);
}

static void inventory_and_timing(void) {
    mp_weapon_t m,other;
    const uint32_t pistol_tag=table.weapons[WPN_PISTOL].tag;
    table.weapons[WPN_PISTOL].tag=WPN_NONE;
    CHECK(mp_weapon_spawn(&m,WPN_RIFLE,WPN_PISTOL,7)==0);
    table.weapons[WPN_PISTOL].tag=pistol_tag;
    table.weapons[WPN_PISTOL].trigger_count=0;
    CHECK(mp_weapon_spawn(&m,WPN_RIFLE,WPN_PISTOL,7)==0);
    table.weapons[WPN_PISTOL].trigger_count=1;
    table.triggers[WPN_PISTOL].projectile_def=WPN_NO_PROJECTILE;
    CHECK(mp_weapon_spawn(&m,WPN_RIFLE,WPN_PISTOL,7)==0);
    table.triggers[WPN_PISTOL].projectile_def=0;
    CHECK(mp_weapon_spawn(&m,WPN_TYPES,WPN_PISTOL,7)==0);
    CHECK(mp_weapon_spawn(&m,WPN_RIFLE,WPN_PISTOL,7)==2);
    CHECK(m.weapon.kind==WPN_RIFLE && m.slot_kind[0]==WPN_RIFLE && m.slot_kind[1]==WPN_PISTOL);
    CHECK(m.slot_kind[2]==WPN_TYPES && m.slot_kind[3]==WPN_TYPES && m.zoom==-1);
    weapon_t local=m.weapon;
    mp_weapon_spawn(&other,WPN_PISTOL,WPN_RIFLE,13);
    net_action_t a={.weapon=-1,.grenade=-1,.zoom=-1};
    for(int tick=0;tick<180;tick++) {
        a.flags=tick<65 || tick>150 ? NET_INPUT_FIRE : tick==80 ? NET_INPUT_RELOAD : 0;
        const int expected=weapon_update(&local,1.0f/30.0f,a.flags&NET_INPUT_FIRE,a.flags&NET_INPUT_RELOAD,eye,direction);
        const int got=mp_weapon_step(&m,&a,0,eye,direction);
        CHECK(got==expected && !memcmp(&m.weapon,&local,sizeof local));
        (void)mp_weapon_step(&other,&a,tick%3==0,eye,direction);
    }
    a.flags=0;a.weapon=1;
    mp_weapon_step(&m,&a,0,eye,direction);CHECK(m.weapon.kind==WPN_PISTOL);
    a.weapon=2;mp_weapon_step(&m,&a,0,eye,direction);CHECK(m.weapon.kind==WPN_PISTOL);
    a.weapon=-1;a.zoom=5;mp_weapon_step(&m,&a,0,eye,direction);CHECK(m.zoom==-1);
    a.zoom=0;mp_weapon_step(&m,&a,0,eye,direction);CHECK(m.zoom==0);
    m.weapon.mag=3;m.weapon.reserve=20;a.flags=NET_INPUT_RELOAD;
    CHECK(mp_weapon_step(&m,&a,0,eye,direction)&WPN_EV_RELOAD);CHECK(m.zoom==-1);
    for(int tick=0;tick<100;tick++) mp_weapon_step(&m,&a,0,eye,direction);
    CHECK(m.weapon.mag==12 && m.weapon.reserve==11);
    a.flags=NET_INPUT_FIRE;a.zoom=-1;m.weapon.cooldown=0;
    CHECK(mp_weapon_step(&m,&a,0,eye,direction)&WPN_EV_FIRE);
    for(int tick=0;tick<20;tick++) CHECK(!(mp_weapon_step(&m,&a,0,eye,direction)&WPN_EV_FIRE));
    a.flags=0;mp_weapon_step(&m,&a,0,eye,direction);a.flags=NET_INPUT_FIRE;
    CHECK(mp_weapon_step(&m,&a,0,eye,direction)&WPN_EV_FIRE);
    const int mag=m.weapon.mag;
    for(int tick=0;tick<20;tick++) mp_weapon_step(&m,&a,1,eye,direction);
    CHECK(m.weapon.mag==mag);
    CHECK(mp_weapon_spawn(&m,WPN_RIFLE,WPN_PISTOL,29)==2);
    CHECK(m.weapon.mag==12 && m.weapon.reserve==36 && m.weapon.heat==0 && m.zoom==-1);
}

static int seen_calls,seen_owner,seen_victim;
static float seen_damage;
static void damage_seen(void *u,int victim,int owner,float amount) {
    (void)u;CHECK(amount>0);seen_calls++;seen_owner=owner;seen_victim=victim;seen_damage=amount;
}
static void production_tick(void) {
    gameplay_init(&gameplay,1,7);
    mp_run_t run;memset(&run,0,sizeof run);run.online.ticket.humans=2;run.online.ticket.role=NET_ROLE_HOST;
    mp_match_begin(&run.match,0,1,0,10);
    run.match.hook.damage=damage_seen;run.match.hook.user=NULL;
    gameplay_mp_set(&run.match.hook);
    const float pos[3]={0,0,0};
    actor_slot=gameplay_spawn(&gameplay,0,0,0,GP_MARINE,GP_HUMAN,pos,0);
    CHECK(actor_slot>=0);gameplay.actors[actor_slot].faction=(uint8_t)mp_faction_of(1);
    gameplay.actors[actor_slot].ai_flags|=GP_AI_BRAINDEAD;
    mp_match_bind(&run.match,1,actor_slot);mp_match_human_spawned(&run.match);
    gameplay.player_pos[0]=3;gameplay.player_pos[1]=gameplay.player_pos[2]=0;
    mp_weapon_spawn(&run.online.remote[0].arms,WPN_RIFLE,WPN_PISTOL,77);
    run.online.remote[0].fired=-1000;
    net_input_host_reset(&run.online.remote[0].input);
    net_input_guest_t guest={0};net_input_t packet;
    net_action_t a={.weapon=-1,.grenade=-1,.zoom=-1,.flags=NET_INPUT_FIRE};
    net_input_guest_tick(&guest,1,0,0,&a,&packet);
    CHECK(net_input_host_take(&run.online.remote[0].input,&packet,1,0));
    /* Newest flag is clear, recovered history still contains the quick shot.
     * A second read for weapons would clear pending and lose this press. */
    a.flags=0;net_input_guest_tick(&guest,1,1,0,&a,&packet);
    CHECK(net_input_host_take(&run.online.remote[0].input,&packet,1,0));
    const float shield=gameplay.player.shield;
    mp_level_remote_tick(&run,1);
    CHECK(motion_calls==1 && (motion_flags&NET_INPUT_FIRE) && !run.online.remote[0].input.pending);
    CHECK(run.online.remote[0].arms.weapon.mag==11 && seen_calls>0 && seen_owner==actor_slot && seen_victim==-1);
    CHECK(gameplay.player.shield<shield && run.online.remote[0].fired==(int32_t)gameplay.tick);
    /* A dead or unavailable body cannot advance its weapon. */
    run.online.remote[0].motion.crouch=1;
    run.match.game.p[1].alive=0;weapon_t before=run.online.remote[0].arms.weapon;
    mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);CHECK(!memcmp(&before,&run.online.remote[0].arms.weapon,sizeof before));
    run.match.game.p[1].alive=1;tags_available=0;mp_leave=0;
    mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);CHECK(mp_leave && !memcmp(&before,&run.online.remote[0].arms.weapon,sizeof before));
    const int calls=motion_calls;
    mp_level_remote_tick(&run,1);CHECK(motion_calls==calls && !memcmp(&before,&run.online.remote[0].arms.weapon,sizeof before));
    tags_available=1;mp_leave=0;
    /* Charged release must run FIRE2 and preserve the charged projectile owner. */
    mp_weapon_spawn(&run.online.remote[0].arms,WPN_PLASMA_PISTOL,WPN_PISTOL,19);
    a.flags=NET_INPUT_FIRE;
    for(int tick=0;tick<3;tick++) mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    CHECK(run.online.remote[0].arms.weapon.trigger_state==WPN_TRIGGER_CHARGED);
    a.flags=0;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    CHECK(run.online.remote[0].arms.weapon.last_trigger==1 && run.online.remote[0].arms.weapon.age>0 && run.online.remote[0].arms.weapon.heat>0);
    int bolts=0;
    for(int i=0;i<GP_MAX_PROJECTILES;i++) if(gameplay.projectiles[i].active) {
        CHECK(gameplay.projectiles[i].owner==actor_slot);
        CHECK(shz_fabsf(gameplay.projectiles[i].pos[2]-.2f)<.00001f);   /* live crouched shot uses the tag's camera height */
        bolts++;
    }
    CHECK(bolts==1);
    gameplay_mp_set(NULL);gameplay_release(&gameplay);
}

static void melee_controls(void) {
    mp_weapon_t m;
    CHECK(mp_weapon_spawn(&m,WPN_RIFLE,WPN_PISTOL,71)==2);
    net_action_t a={.weapon=-1,.grenade=-1,.zoom=-1,.flags=NET_INPUT_MELEE|NET_INPUT_FIRE|NET_INPUT_RELOAD};
    m.weapon.reload_t=1;const int mag=m.weapon.mag;
    CHECK(mp_weapon_step(&m,&a,0,eye,direction)==MP_WEAPON_MELEE_BEGIN);
    CHECK(m.weapon.melee_ticks==6 && m.weapon.reload_t==0 && m.weapon.mag==mag);
    a.weapon=1;a.zoom=0;   /* swing locks inventory/zoom and the trigger until recovery */
    for(int tick=1;tick<=6;tick++) {
        int want=tick==2 ? MP_WEAPON_MELEE_SOUND : tick==3 ? MP_WEAPON_MELEE_HIT : 0;
        CHECK(mp_weapon_step(&m,&a,0,eye,direction)==want);
        CHECK(m.weapon.kind==WPN_RIFLE && m.zoom==-1 && m.weapon.mag==mag);
    }
    CHECK(!weapon_melee_busy(&m.weapon));
    a.weapon=-1;a.zoom=-1;
    CHECK(mp_weapon_step(&m,&a,0,eye,direction)==MP_WEAPON_MELEE_BEGIN);   /* held control repeats only after recovery */
    CHECK(mp_weapon_spawn(&m,WPN_PISTOL,WPN_RIFLE,71)==2 && !weapon_melee_busy(&m.weapon));
    a.flags=NET_INPUT_MELEE;a.zoom=0;
    CHECK(!(mp_weapon_step(&m,&a,0,eye,direction)&MP_WEAPON_MELEE_BEGIN));
    a.zoom=-1;table.weapons[WPN_PISTOL].flags|=WPN_FLAG_PREVENTS_MELEE;
    CHECK(!(mp_weapon_step(&m,&a,0,eye,direction)&MP_WEAPON_MELEE_BEGIN));
    table.weapons[WPN_PISTOL].flags&=~WPN_FLAG_PREVENTS_MELEE;
    m.weapon.trigger_state=WPN_TRIGGER_CHARGING;
    CHECK(!(mp_weapon_step(&m,&a,0,eye,direction)&MP_WEAPON_MELEE_BEGIN));
}

static float melee_world(void *u,const float from[3],const float to[3],float radius,unsigned *mat,int *device) {
    (void)u;(void)from;(void)to;(void)radius;*mat=WPN_MAT_STONE;*device=4;return .1f;
}

static void melee_owner_and_keyframe(void) {
    gameplay_init(&gameplay,1,7);
    mp_run_t run={0};run.online.ticket.humans=2;run.online.ticket.role=NET_ROLE_HOST;mp_match_begin(&run.match,0,1,0,10);
    run.match.hook.damage=damage_seen;run.match.hook.user=NULL;gameplay_mp_set(&run.match.hook);
    const float pos[3]={0,0,0};
    actor_slot=gameplay_spawn(&gameplay,0,0,0,GP_MARINE,GP_HUMAN,pos,0);
    CHECK(actor_slot>=0);
    gameplay_actor_t *body=&gameplay.actors[actor_slot];
    body->ai_flags|=GP_AI_BRAINDEAD|GP_AI_REMOTE_HUMAN;body->faction=(uint8_t)mp_faction_of(1);
    body->health=body->max_body=100;body->shield=body->max_shield=0;
    mp_match_bind(&run.match,1,actor_slot);mp_match_human_spawned(&run.match);
    gameplay.player_pos[0]=.6f;gameplay.player_pos[1]=gameplay.player_pos[2]=0;
    mp_weapon_spawn(&run.online.remote[0].arms,WPN_RIFLE,WPN_PISTOL,77);
    net_input_host_reset(&run.online.remote[0].input);
    net_input_guest_t guest={0};net_input_t packet;
    net_action_t a={.weapon=-1,.grenade=-1,.zoom=-1,.flags=NET_INPUT_MELEE};
    net_input_guest_tick(&guest,1,0,0,&a,&packet);CHECK(net_input_host_take(&run.online.remote[0].input,&packet,1,0));
    a.flags=0;net_input_guest_tick(&guest,1,1,0,&a,&packet);CHECK(net_input_host_take(&run.online.remote[0].input,&packet,1,0));
    seen_calls=sound_calls=0;
    mp_level_remote_tick(&run,1);CHECK(seen_calls==0 && run.online.remote[0].arms.weapon.melee_ticks==6);
    mp_level_remote_tick(&run,1);mp_level_remote_tick(&run,1);CHECK(seen_calls==0 && sound_calls==1);
    run.online.remote[0].motion.velocity[0]=2.5f;
    mp_level_remote_tick(&run,1);
    CHECK(seen_calls==1 && seen_owner==actor_slot && seen_victim==-1 && seen_damage==30 && sound_calls==3);
    CHECK(body->health==100 && !net_input_host_take(&run.online.remote[0].input,&packet,1,0));
    for(int i=0;i<20;i++) mp_level_remote_tick(&run,1);
    CHECK(seen_calls==1 && !weapon_melee_busy(&run.online.remote[0].arms.weapon));

    /* Aim, position and velocity are taken at the strike, not the press. */
    a.flags=NET_INPUT_MELEE;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);a.flags=0;
    mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    body->yaw=1.57079632679f;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);CHECK(seen_calls==1);
    body->yaw=0;mp_weapon_spawn(&run.online.remote[0].arms,WPN_RIFLE,WPN_PISTOL,77);
    run.online.remote[0].motion.air_ticks=16;a.flags=NET_INPUT_MELEE;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);a.flags=0;
    mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    CHECK(seen_calls==2 && seen_damage==40);

    /* World occlusion, doors, nearest bodies, self exclusion and teams. */
    const wpn_melee_t *melee=weapon_melee(WPN_RIFLE);
    combat_world.trace_m=melee_world;
    gameplay_melee_t hit=gameplay_mp_human_melee(&gameplay,actor_slot,eye,direction,melee,1,0,&combat_world);
    CHECK(hit.device==4 && hit.actor==-1 && seen_calls==2);
    mp_weapon_spawn(&run.online.remote[0].arms,WPN_RIFLE,WPN_PISTOL,77);
    a.flags=NET_INPUT_MELEE;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);a.flags=0;
    for(int i=0;i<3;i++) mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    CHECK(opened_device==4 && seen_calls==2);combat_world.trace_m=NULL;
    run.match.hook.team[mp_faction_of(1)]=run.match.hook.team[GP_PLAYER];
    gameplay.friendly_fire=0;
    hit=gameplay_mp_human_melee(&gameplay,actor_slot,eye,direction,melee,1,0,&combat_world);
    CHECK(hit.hit && seen_calls==2);
    gameplay.friendly_fire=1;
    hit=gameplay_mp_human_melee(&gameplay,actor_slot,eye,direction,melee,1,0,&combat_world);
    CHECK(hit.hit && seen_calls==3 && seen_owner==actor_slot);
    gameplay.friendly_fire=0;run.match.hook.team[mp_faction_of(1)]=1;
    const float nearer[3]={.3f,0,0};
    int other=gameplay_spawn(&gameplay,1,0,0,GP_MARINE,GP_HUMAN,nearer,0);CHECK(other>=0);
    gameplay.actors[other].faction=GP_PLAYER;gameplay.actors[other].health=gameplay.actors[other].max_body=100;
    gameplay.actors[other].shield=0;
    hit=gameplay_mp_human_melee(&gameplay,actor_slot,eye,direction,melee,0,0,&combat_world);
    CHECK(hit.actor==other && seen_victim==other && seen_owner==actor_slot && seen_damage==10);
    gameplay.actor_veiled[other]=1;

    /* The host's actual facing controls lethal-to-unsuspecting, not a guest claim. */
    gameplay.player.health=100;gameplay.player.shield=100;gameplay.player.dead=0;
    table.damages[0].side_effect=WPN_SIDE_EFFECT_LETHAL_TO_THE_UNSUSPECTING;
    hit=gameplay_mp_human_melee(&gameplay,actor_slot,eye,direction,melee,0,3.14159265359f,&combat_world);
    CHECK(hit.hit && !gameplay.player.dead);
    hit=gameplay_mp_human_melee(&gameplay,actor_slot,eye,direction,melee,0,0,&combat_world);
    CHECK(hit.hit && gameplay.player.dead && seen_victim==-1 && seen_owner==actor_slot);
    table.damages[0].side_effect=0;

    /* Response belongs to the swinging remote body. Dead/invalid owners never attack. */
    wpn_melee_t response=*melee;response.response_min=response.response_lo=response.response_hi=2;
    combat_world.trace_m=melee_world;
    const float health=body->health;
    hit=gameplay_mp_human_melee(&gameplay,actor_slot,eye,direction,&response,1,0,&combat_world);
    CHECK(hit.hit && body->health<health && seen_victim==actor_slot && seen_owner==GP_TARGET_NONE);
    const int before=seen_calls;body->state=GP_DEAD;
    CHECK(!gameplay_mp_human_melee(&gameplay,actor_slot,eye,direction,&response,1,0,&combat_world).hit);
    CHECK(!gameplay_mp_human_melee(&gameplay,-1,eye,direction,&response,1,0,&combat_world).hit);
    CHECK(!gameplay_mp_human_melee(&gameplay,GP_MAX_ACTORS,eye,direction,&response,1,0,&combat_world).hit);
    CHECK(seen_calls==before);combat_world.trace_m=NULL;
    gameplay_mp_set(NULL);gameplay_release(&gameplay);
}

static int live_grenades(void) {
    int count=0;
    for(int i=0;i<GP_MAX_PROJECTILES;i++) if(gameplay.projectiles[i].active && gameplay.projectiles[i].def>=2) count++;
    return count;
}

static void human_grenades(void) {
    throw_tags();
    table.projectiles[2]=table.projectiles[0];table.projectiles[2].tag=202;
    table.projectiles[2].render_class=WPN_RENDER_GRENADE;table.projectiles[2].v0=table.projectiles[2].vf=0;
    table.projectiles[3]=table.projectiles[2];table.projectiles[3].tag=203;
    table.projectile_count=4;table.grenade_count=2;
    table.grenades[0]=(wpn_grenade_def_t){.projectile_def=2,.throw_sound=401};
    table.grenades[1]=(wpn_grenade_def_t){.projectile_def=3,.throw_sound=402};
    gameplay_set_projectile_defs(table.projectiles,4,NULL,0);gameplay_set_grenade_defs(2,3);
    gameplay_init(&gameplay,1,17);
    mp_run_t run={0};run.online.ticket.humans=2;run.online.ticket.role=NET_ROLE_HOST;mp_match_begin(&run.match,0,1,0,10);gameplay_mp_set(&run.match.hook);
    mp_run=&run;
    const float pos[3]={0,0,0};
    actor_slot=gameplay_spawn(&gameplay,0,0,0,GP_MARINE,GP_HUMAN,pos,0);CHECK(actor_slot>=0);
    gameplay_actor_t *body=&gameplay.actors[actor_slot];
    body->ai_flags|=GP_AI_BRAINDEAD|GP_AI_REMOTE_HUMAN;body->faction=(uint8_t)mp_faction_of(1);
    mp_match_bind(&run.match,1,actor_slot);mp_match_human_spawned(&run.match);
    mp_weapon_spawn(&run.online.remote[0].arms,WPN_RIFLE,WPN_PISTOL,77);
    run.gren[0]=2;mp_authority_player_t *inventory=&run.online.authority.player[1];inventory->plasma=1;
    gameplay.player.grenades=3;gameplay.player.plasma_grenades=2;
    net_action_t a={.weapon=-1,.grenade=1,.zoom=-1,.flags=NET_INPUT_GRENADE|NET_INPUT_FIRE};
    int mag=run.online.remote[0].arms.weapon.mag;gameplay.tick=100;
    weapon=run.online.remote[0].arms.weapon;memset(&player_throw,0,sizeof player_throw);
    CHECK(player_throw_begin() && player_throw.frames==38 && player_throw.key==8);
    mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    CHECK(gthrow_busy(&run.gthrow[0]) && inventory->grenade_type==1 && inventory->plasma==1 && !live_grenades());
    a.weapon=1;a.grenade=0;   /* neither type nor weapon changes during the wind-up */
    for(gameplay.tick=101;gameplay.tick<107;gameplay.tick++) {
        CHECK(player_throw_step(1)==GTHROW_EV_NONE);
        mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);CHECK(!live_grenades() && inventory->grenade_type==1);
        CHECK(run.online.remote[0].arms.weapon.kind==WPN_RIFLE && run.online.remote[0].arms.weapon.mag==mag);
    }
    body->pos[0]=4;body->pos[1]=5;body->pos[2]=6;body->yaw=1.57079632679f;
    run.online.remote[0].motion.crouch=1;a.flags=NET_INPUT_GRENADE;
    mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    CHECK(player_throw_step(1)==GTHROW_EV_RELEASE && gthrow_busy(&player_throw));
    CHECK(live_grenades()==1 && inventory->plasma==0 && run.gren[0]==2 && inventory->grenade_type==0);
    gameplay_projectile_t *p=&gameplay.projectiles[0];
    CHECK(p->def==3 && p->owner==actor_slot && p->ignore==actor_slot && p->faction==body->faction);
    CHECK(shz_fabsf(p->pos[0]-3.95f)<.00001f && shz_fabsf(p->pos[1]-5)<.00001f && shz_fabsf(p->pos[2]-6.2f)<.00001f);
    CHECK(shz_fabsf(p->vel[0])<.00001f && shz_fabsf(p->vel[1]-1.0f/3.0f)<.00001f && shz_fabsf(p->vel[2])<.00001f);
    CHECK(gameplay.player.grenades==3 && gameplay.player.plasma_grenades==2);
    for(gameplay.tick=108;gameplay.tick<138;gameplay.tick++) {
        mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);CHECK(player_throw_step(1)==GTHROW_EV_NONE);
        CHECK(gthrow_busy(&run.gthrow[0]) && gthrow_busy(&player_throw));
        CHECK(run.online.remote[0].arms.weapon.kind==WPN_RIFLE && run.online.remote[0].arms.weapon.mag==mag);
    }
    a.weapon=-1;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);CHECK(player_throw_step(1)==GTHROW_EV_NONE);
    CHECK(!gthrow_busy(&run.gthrow[0]) && !gthrow_busy(&player_throw));
    CHECK(!player_throw_begin()); /* button still held, gun free but another throw refused */
    CHECK(live_grenades()==1 && run.gren[0]==2);   /* holding and duplicate-tick calls do not repeat */

    /* A fresh press releases one frag; an unavailable requested type stays out. */
    a.flags=0;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);a.flags=NET_INPUT_GRENADE;a.grenade=1;
    mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);CHECK(inventory->grenade_type==0);
    gameplay.tick+=7;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);CHECK(live_grenades()==2 && run.gren[0]==1);
    mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);CHECK(live_grenades()==2 && run.gren[0]==1);

    /* Reload/melee/prevent-grenades reject the press; death cancels without spending. */
    gameplay.tick+=38;
    a.flags=0;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);run.online.remote[0].arms.weapon.reload_t=1;
    a.flags=NET_INPUT_GRENADE;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);CHECK(!gthrow_busy(&run.gthrow[0]));
    run.online.remote[0].arms.weapon.reload_t=0;a.flags=0;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    run.online.remote[0].arms.weapon.melee_ticks=5;a.flags=NET_INPUT_GRENADE;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    CHECK(!gthrow_busy(&run.gthrow[0]));run.online.remote[0].arms.weapon.melee_ticks=0;
    a.flags=0;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    table.weapons[run.online.remote[0].arms.weapon.kind].flags|=WPN_FLAG_PREVENTS_GRENADES;
    a.flags=NET_INPUT_GRENADE;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);CHECK(!gthrow_busy(&run.gthrow[0]));
    table.weapons[run.online.remote[0].arms.weapon.kind].flags&=~WPN_FLAG_PREVENTS_GRENADES;
    a.flags=0;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);a.flags=NET_INPUT_GRENADE;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    CHECK(gthrow_busy(&run.gthrow[0]));run.match.game.p[1].alive=0;gameplay.tick+=7;
    mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);CHECK(!gthrow_busy(&run.gthrow[0]) && run.gren[0]==1 && live_grenades()==2);
    run.match.game.p[1].alive=1;

    /* A melee interruption before hand-off cancels; after hand-off it drops
     * exactly one reduced-power grenade, never a later full-power duplicate. */
    mp_weapon_spawn(&run.online.remote[0].arms,WPN_RIFLE,WPN_PISTOL,77);
    a.flags=0;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);a.flags=NET_INPUT_GRENADE;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    gameplay.tick++;a.flags=NET_INPUT_MELEE;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    CHECK(!gthrow_busy(&run.gthrow[0]) && run.gren[0]==1 && live_grenades()==2);
    mp_weapon_spawn(&run.online.remote[0].arms,WPN_RIFLE,WPN_PISTOL,77);
    a.flags=0;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);a.flags=NET_INPUT_GRENADE;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    gameplay.tick+=4;a.flags=NET_INPUT_MELEE;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    CHECK(!gthrow_busy(&run.gthrow[0]) && run.gren[0]==0 && live_grenades()==3);
    const shz_vec3_t dropped=shz_vec3_init(gameplay.projectiles[2].vel[0],gameplay.projectiles[2].vel[1],gameplay.projectiles[2].vel[2]);
    CHECK(shz_vec3_dot(dropped,dropped)>0 && shz_vec3_dot(dropped,dropped)<1.0f/9.0f);
    gameplay.tick+=10;a.flags=0;mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);CHECK(live_grenades()==3);

    /* Same origin/speed as the local throw. Pool exhaustion and invalid owners
     * cannot spend inventory, and a local player's death does not kill a peer. */
    for(int i=0;i<GP_MAX_PROJECTILES;i++) gameplay.projectiles[i]=(gameplay_projectile_t){.active=1,.def=2,.owner=-1};
    uint8_t frags=1,plasmas=1,selected=0;
    CHECK(!gameplay_mp_human_throw(&gameplay,actor_slot,eye,direction,1,&frags,&plasmas,&selected));
    CHECK(frags==1 && plasmas==1);
    memset(gameplay.projectiles,0,sizeof gameplay.projectiles);gameplay.player.dead=1;
    CHECK(gameplay_mp_human_throw(&gameplay,actor_slot,eye,direction,1,&frags,&plasmas,&selected));
    CHECK(frags==0 && selected==1 && gameplay.projectiles[0].owner==actor_slot);
    gameplay_projectile_t remote=gameplay.projectiles[0];
    gameplay.player.dead=0;gameplay.player.grenades=1;gameplay.player.grenade_type=0;
    CHECK(gameplay_throw_grenade(&gameplay,eye,direction));
    CHECK(!memcmp(remote.pos,gameplay.projectiles[1].pos,sizeof remote.pos));
    CHECK(!memcmp(remote.vel,gameplay.projectiles[1].vel,sizeof remote.vel));
    /* A different weapon class reads its own key and length. Missing/old data
     * refuses online play with an actionable error, never fixed rifle timing. */
    memset(&player_throw,0,sizeof player_throw);weapon.kind=WPN_PISTOL;
    CHECK(player_throw_begin() && player_throw.key==6 && player_throw.frames==24);
    gameplay.tick+=5;CHECK(player_throw_step(0)==GTHROW_EV_RELEASE && gthrow_busy(&player_throw));
    CHECK(gthrow_interrupt(&player_throw,gameplay.tick)<0); /* after release cannot duplicate */
    throw_tags();mp_leave=0;
    player_throw.state=GTHROW_IDLE;
    CHECK(mp_level_online_assets() && player_throw.state==GTHROW_IDLE && !mp_leave);
    /* Retail Blood Gulch's pistol class aliases the rifle-named throw; there
     * is no pistol-named throw. Preflight and both humans follow slot 20. */
    throw_blob[64+2*48+46]=2;
    memset(throw_blob+64+3*48,0,32);
    CHECK(anim_find_related(&throw_graph.set,2,"throw-grenade")==-1);
    CHECK(mp_level_online_assets() && !mp_leave);
    gthrow_t shared={0};
    CHECK(mp_level_throw_begin(&shared,WPN_PISTOL) && shared.key==8 && shared.frames==38);
    CHECK(anim_class_throw(NULL,0)==-1 && anim_class_throw(&throw_graph.set,-1)==-1);
    CHECK(anim_class_throw(&throw_graph.set,4)==-1 && anim_primary_key_frame(&throw_graph.set,2)==-1);
    for(unsigned bad=0;bad<3;bad++) {
        throw_blob[64+2*48+46]=(bad==2?5:bad==1?0:2);
        throw_blob[64+2*48+47]=(bad==0?0:0x80);
        mp_leave=0;
        CHECK(!mp_level_online_assets() && mp_leave);
    }
    throw_tags();mp_leave=0;
    const uint32_t rifle_tag=table.weapons[WPN_RIFLE].tag;
    table.weapons[WPN_RIFLE].tag=WPN_NONE;
    CHECK(!mp_level_online_assets() && strstr(campaign_error,"starting weapon data missing"));
    table.weapons[WPN_RIFLE].tag=rifle_tag;
    throw_blob[64+3*48+46]=0;mp_leave=0;
    CHECK(!mp_level_online_assets() && mp_leave && strstr(campaign_error,"rebake MP anims"));
    CHECK(player_throw.state==GTHROW_IDLE); /* failed preflight cannot start a throw */
    mp_leave=0;
    CHECK(!player_throw_begin() && mp_leave && strstr(campaign_error,"rebake MP anims"));
    throw_tags();mp_leave=0;
    CHECK(!gameplay_mp_human_throw(&gameplay,-1,eye,direction,1,&frags,&plasmas,&selected));
    body->state=GP_DEAD;
    CHECK(!gameplay_mp_human_throw(&gameplay,actor_slot,eye,direction,1,&frags,&plasmas,&selected) && plasmas==1);
    gameplay_mp_set(NULL);gameplay_release(&gameplay);
}

static int pickup_blocked, pickup_traces;
static float pickup_eye[3];
static float pickup_sight(void *u,const float from[3],const float to[3],float radius) {
    (void)u;(void)to;(void)radius;pickup_traces++;
    CHECK(!memcmp(from,pickup_eye,sizeof pickup_eye));return pickup_blocked?0.0f:1.0f;
}
static void human_inventory_pickups(void) {
    fixture_tags();throw_tags();gameplay_init(&gameplay,1,17);
    mp_run_t run={0};mp_run=&run;run.online.ticket.humans=2;run.online.ticket.role=NET_ROLE_HOST;mp_mode=2;mp_leave=0;
    mp_match_begin(&run.match,0,1,0,10);gameplay_mp_set(&run.match.hook);
    run.online.ticket.role=NET_ROLE_HOST;
    const float pos[3]={10,0,0};memcpy(pickup_eye,pos,12);pickup_eye[2]=.35f;
    actor_slot=gameplay_spawn(&gameplay,0,0,0,GP_MARINE,GP_HUMAN,pos,0);CHECK(actor_slot>=0);
    gameplay_actor_t *body=&gameplay.actors[actor_slot];
    body->ai_flags|=GP_AI_BRAINDEAD|GP_AI_REMOTE_HUMAN;body->faction=(uint8_t)mp_faction_of(1);
    mp_match_bind(&run.match,1,actor_slot);mp_match_human_spawned(&run.match);
    CHECK(mp_weapon_spawn(&run.online.remote[0].arms,WPN_RIFLE,WPN_PISTOL,77)==2);
    weapon_t *w=&run.online.remote[0].arms.weapon;
    mp_authority_player_t *inv=&run.online.authority.player[1];
    net_action_t a={.weapon=-1,.grenade=-1,.zoom=-1};
    gameplay.player.dead=1;gameplay.player.grenades=2;gameplay.player.plasma_grenades=1;
    const gameplay_player_t local=gameplay.player;
    const int cap=weapon_def(WPN_RIFLE)->rounds_total_maximum;
    w->reserve=cap-3;
    int item=gameplay_spawn_pickup(&gameplay,400,1,GP_PICKUP_AMMO+WPN_RIFLE,10,pos);CHECK(item>=0);
    combat_world.trace=pickup_sight;pickup_blocked=1;pickup_traces=0;
    mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);CHECK(w->reserve==cap-3 && gameplay.pickups[item].amount==10 && pickup_traces==1);
    pickup_blocked=0;
    /* Real production weapon consumer calls the collection after its tick. */
    mp_level_remote_weapon(&run,&run.online.remote[0],1,&a);
    CHECK(w->reserve==cap && gameplay.pickups[item].amount==7 && !memcmp(&local,&gameplay.player,sizeof local));
    mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);CHECK(gameplay.pickups[item].amount==7);
    gameplay_remove_pickup(&gameplay,item);
    /* A carried dropped weapon supplies reserve first, then loaded rounds. */
    w->slots[WPN_PISTOL].reserve=weapon_def(WPN_PISTOL)->rounds_total_maximum-3;
    item=gameplay_spawn_weapon_pickup(&gameplay,401,0,WPN_PISTOL,2,4,0,pos);CHECK(item>=0);
    mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);
    CHECK(w->slots[WPN_PISTOL].reserve==weapon_def(WPN_PISTOL)->rounds_total_maximum);
    CHECK(gameplay.pickups[item].amount==1 && gameplay.pickups[item].loaded==3 && gameplay.pickups[item].occupied);
    gameplay_remove_pickup(&gameplay,item);
    run.gren[0]=3;inv->plasma=3;inv->grenade_type=1;
    item=gameplay_spawn_pickup(&gameplay,402,1,GP_PICKUP_GRENADE,3,pos);CHECK(item>=0);
    mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);
    CHECK(run.gren[0]==4 && inv->plasma==3 && inv->grenade_type==0 && gameplay.pickups[item].amount==2);
    const int plasma=gameplay_spawn_pickup(&gameplay,403,1,GP_PICKUP_GRENADE+1,3,pos);CHECK(plasma>=0);
    mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);
    CHECK(inv->plasma==4 && inv->grenade_type==1 && gameplay.pickups[plasma].amount==2);
    mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);CHECK(gameplay.pickups[plasma].amount==2 && gameplay.pickups[item].amount==2);
    gameplay_remove_pickup(&gameplay,item);gameplay_remove_pickup(&gameplay,plasma);
    item=gameplay_spawn_weapon_pickup(&gameplay,404,0,WPN_PLASMA_PISTOL,0,0,128,pos);CHECK(item>=0);
    mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);CHECK(gameplay.pickups[item].occupied && !weapon_has(w,WPN_PLASMA_PISTOL));
    unsigned dropped;int loaded,reserve;float age;
    CHECK(weapon_drop_current(w,&dropped,&loaded,&reserve,&age)==1 && dropped==WPN_RIFLE);
    table.weapons[WPN_PLASMA_PISTOL].flags|=WPN_FLAG_MUST_BE_READIED;
    a.flags=NET_INPUT_FIRE;mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);
    CHECK(gameplay.pickups[item].occupied && !weapon_has(w,WPN_PLASMA_PISTOL));
    a.flags=NET_INPUT_SECONDARY|NET_INPUT_GRENADE;mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);
    CHECK(gameplay.pickups[item].occupied && !weapon_has(w,WPN_PLASMA_PISTOL));
    a.flags=0;mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);
    CHECK(!gameplay.pickups[item].occupied && weapon_has(w,WPN_PLASMA_PISTOL));
    CHECK(w->kind==WPN_PLASMA_PISTOL && w->age>0.5f && w->age<0.51f);
    CHECK(run.online.remote[0].arms.slot_kind[0]==WPN_PLASMA_PISTOL && run.online.remote[0].arms.slot_kind[1]==WPN_PISTOL);
    CHECK(body->weapon==WPN_PLASMA_PISTOL && run.online.remote[0].arms.zoom==NET_INPUT_NONE);
    CHECK(gameplay_spawn_weapon_pickup(&gameplay,404,0,WPN_PLASMA_PISTOL,0,0,128,pos)==GP_SPAWN_DEAD);
    /* PR55 S2-5: health, over shield and camouflage go to the guest's body, as players.c for every player; never to the host's player. Non-CE supplies stay. */
    {   const float full_body=body->health=body->max_body;
        body->health=0.5f*full_body;
        int taken=gameplay_spawn_pickup(&gameplay,405,1,GP_PICKUP_HEALTH,50,pos);CHECK(taken>=0);
        mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);
        CHECK(body->health>0.5f*full_body && !gameplay.pickups[taken].occupied);
        body->health=full_body;
        taken=gameplay_spawn_pickup(&gameplay,406,1,GP_PICKUP_HEALTH,50,pos);CHECK(taken>=0);
        mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);CHECK(gameplay.pickups[taken].occupied);   /* full: it stays */
        gameplay.pickups[taken].occupied=0;
        const int slot_now=mp_level_bot_slot(1);
        taken=gameplay_spawn_pickup(&gameplay,407,1,GP_PICKUP_CAMO,1,pos);CHECK(taken>=0);
        mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);
        CHECK((gameplay.over_charging[slot_now]&2u) && !gameplay.pickups[taken].occupied);
        gameplay.over_charging[slot_now]=0;
        const float full_shield=body->shield=body->max_shield>0.0f?body->max_shield:(body->max_shield=75.0f);
        taken=gameplay_spawn_pickup(&gameplay,408,1,GP_PICKUP_SHIELD,1,pos);CHECK(taken>=0);
        mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);
        CHECK((gameplay.over_charging[slot_now]&1u) && !gameplay.pickups[taken].occupied);
        for(int t=0;t<120;t++) { static gameplay_inventory_room_t none;static gameplay_collected_t out;uint8_t f=0,pl=0;gameplay_mp_human_collect_inventory(&gameplay,slot_now,pickup_eye,&f,&pl,&none,&out,&combat_world); }
        CHECK(body->shield==3.0f*full_shield && !gameplay.over_charging[slot_now]);   /* damage.c:2043-2058 +1/30 a tick up to 3.0 */
        body->shield=full_shield;
    }
    CHECK(gameplay_spawn_pickup(&gameplay,410,1,GP_PICKUP_SUPPLY,1,pos)>=0);
    run.gren[0]=0;item=gameplay_spawn_pickup(&gameplay,420,1,GP_PICKUP_GRENADE,1,pos);CHECK(item>=0);
    run.online.ticket.role=NET_ROLE_GUEST;CHECK(!mp_level_remote(&run,1)); /* a guest console has no remote to pick up for */
    run.online.ticket.role=NET_ROLE_HOST;run.match.game.p[1].in_game=0;
    mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);CHECK(run.gren[0]==0);run.match.game.p[1].in_game=1;
    body->state=GP_DEAD;mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);CHECK(run.gren[0]==0);body->state=GP_IDLE;
    body->ai_flags&=~GP_AI_REMOTE_HUMAN;mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);CHECK(run.gren[0]==0);body->ai_flags|=GP_AI_REMOTE_HUMAN;
    uint32_t nan=0x7fc00000;float bad_eye[3];memcpy(bad_eye,pickup_eye,12);memcpy(bad_eye,&nan,4);
    mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,bad_eye);CHECK(run.gren[0]==0);
    memcpy(body->pos,&nan,4);mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);CHECK(run.gren[0]==0);memcpy(body->pos,pos,12);
    body->pos[0]+=2;mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);CHECK(run.gren[0]==0);memcpy(body->pos,pos,12);
    mp_level_remote_pickup(&run,&run.online.remote[0],1,&a,pickup_eye);CHECK(run.gren[0]==1 && !gameplay.pickups[item].occupied);
    {   int found=0;for(unsigned j=0;j<GP_MAX_PICKUPS;j++) found|=gameplay.pickups[j].occupied && gameplay.pickups[j].id==410;
        CHECK(found);
    }
    CHECK(!memcmp(&local,&gameplay.player,sizeof local));
    mp_authority_inventory(inv,w,run.online.remote[0].arms.slot_kind);
    CHECK(inv->weapon[0].kind==WPN_PLASMA_PISTOL && inv->weapon[1].kind==WPN_PISTOL && inv->weapon[0].age==128);
    combat_world.trace=clear_trace;gameplay_mp_set(NULL);gameplay_release(&gameplay);
}

int main(void) {
    fixture_tags();inventory_and_timing();production_tick();melee_controls();melee_owner_and_keyframe();human_grenades();human_inventory_pickups();
    printf("PASS remote weapon: inventory pickups, shared input, FIRE2, human melee, grenade timing/count/type/owner; state %u B\n",(unsigned)sizeof(mp_online_t));
    return 0;
}

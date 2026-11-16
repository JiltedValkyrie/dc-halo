/* Host: cc -std=c99 -O2 -Wall -Wextra -Werror -Isrc tests/campaign_test.c src/campaign.c -o campaign_test */
#include "campaign.h"
#include "perf_counters.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed;
#define CHECK(test) do { if (!(test)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#test); ++failed; } } while(0)

static void fixture(campaign_t *c) {
    static campaign_volume_t volumes[2];
    static campaign_switch_t switches[1]={{1,0,1}};
    static campaign_point_t points[1];
    static campaign_spawn_t spawns[3];
    static campaign_track_t tracks[2]={{0,4,0,"opening"},{4,7,1,"final"}};
    static campaign_predicate_t predicates[]={
        {CAMP_P_CONST,0,1}, {CAMP_P_VOLUME,0,0},
        {CAMP_P_LIVING,0x80010001u,0},{CAMP_P_CONST,0,0},{CAMP_P_EQ,0,0}
    };
    static campaign_instruction_t instructions[]={
        {CAMP_OP_EVENT,CAMP_MOVIE,0,0,0},
        {CAMP_OP_EVENT,CAMP_TELEPORT,0,0,0},
        {CAMP_OP_SET,CAMPAIGN_GLOBAL_STAGE,0,1,0},
        {CAMP_OP_END,0,0,0,0},
        {CAMP_OP_WAIT,1,1,0,-1},
        {CAMP_OP_EVENT,CAMP_SPAWN,0x80010001u,0,0},
        {CAMP_OP_EVENT,CAMP_CHECKPOINT,0,0,0},
        {CAMP_OP_WAIT,2,3,0,1},
        {CAMP_OP_EVENT,CAMP_MOVIE,2,0,0},
        {CAMP_OP_EVENT,CAMP_WIN,0,0,0},
        {CAMP_OP_END,0,0,0,0}
    };
    static float globals[CAMPAIGN_MAX_GLOBALS];
    unsigned i;
    memset(c,0,sizeof(*c));
    memset(volumes,0,sizeof(volumes));
    memset(spawns,0,sizeof(spawns));
    for(i=0;i<2;++i) {
        volumes[i].basis[0]=volumes[i].basis[4]=volumes[i].basis[8]=1;
        volumes[i].extent[0]=volumes[i].extent[1]=volumes[i].extent[2]=2;
    }
    volumes[1].origin[0]=10;
    for(i=0;i<3;++i) { spawns[i].id=i;spawns[i].encounter=1;spawns[i].squad=i;spawns[i].platoon=i; }
    c->storage=malloc(1);c->package_id=123;
    c->volumes=volumes;c->volume_count=2;
    c->switches=switches;c->switch_count=1;
    c->points=points;c->point_count=1;
    c->spawns=spawns;c->spawn_count=3;
    c->tracks=tracks;c->track_count=2;
    c->instructions=instructions;c->instruction_count=11;
    c->predicates=predicates;c->predicate_count=5;
    c->initial_globals=globals;c->global_count=CAMPAIGN_MAX_GLOBALS;
    campaign_start(c,1);
}

static void test_volume(void) {
    campaign_volume_t v={0};
    float inside[3]={9,11,1}, boundary[3]={10,10,0}, outside[3]={11,11,1};
    v.origin[0]=v.origin[1]=10;
    v.basis[1]=1;v.basis[3]=-1;v.basis[8]=1;
    v.extent[0]=v.extent[1]=v.extent[2]=2;
    CHECK(campaign_contains(&v,inside));
    CHECK(!campaign_contains(&v,boundary));
    CHECK(!campaign_contains(&v,outside));
    inside[0]=NAN;
    CHECK(!campaign_contains(&v,inside));
}

static void test_events_checkpoint_and_timeout(void) {
    campaign_t c;
    campaign_snapshot_t saved,bad;
    float outside[3]={-2,-2,-2}, inside[3]={1,1,1};
    const campaign_event_t *event;
    unsigned i;
    fixture(&c);
    campaign_update(&c,.1f,outside);
    event=campaign_event(&c);
    CHECK(event && event->type==CAMP_MOVIE && c.state.status==CAMP_CINEMATIC);
    CHECK(campaign_ack(&c,999)==-1);
    for(i=0;i<10;++i) campaign_update(&c,.1f,inside);
    CHECK(campaign_event(&c)->id==1 && c.state.stage==0);
    CHECK(campaign_ack(&c,1)==0);
    CHECK(campaign_ack(&c,1)==-1);
    campaign_update(&c,0,outside);
    CHECK(campaign_event(&c)->type==CAMP_TELEPORT);
    CHECK(campaign_ack(&c,2)==0);
    campaign_update(&c,0,outside);
    CHECK(!campaign_event(&c) && c.state.stage==1);
    campaign_update(&c,0,inside);
    CHECK(campaign_event(&c)->type==CAMP_SPAWN);
    CHECK(campaign_ack(&c,6)==0);
    CHECK(!campaign_spawn_alive(&c,0) && campaign_spawn_alive(&c,1) && !campaign_spawn_alive(&c,2));
    CHECK(campaign_spawn_matches(c.spawns+1,0x40010001u));
    CHECK(!campaign_spawn_matches(c.spawns+1,0x80020001u));
    campaign_update(&c,0,inside);
    CHECK(campaign_event(&c)->type==CAMP_CHECKPOINT);
    CHECK(campaign_ack(&c,7)==0);
    campaign_save(&c,&saved);
    campaign_update(&c,.25f,inside);
    campaign_update(&c,.25f,inside);
    CHECK(!campaign_event(&c));
    campaign_set_dead(&c,1);
    campaign_update(&c,0,inside);
    CHECK(campaign_event(&c)->type==CAMP_MOVIE && campaign_event(&c)->arg==2);
    CHECK(campaign_restore(&c,&saved)==0);
    CHECK(campaign_spawn_alive(&c,1) && !campaign_event(&c));
    for(i=0;i<3;++i) campaign_update(&c,.25f,inside);
    CHECK(!campaign_event(&c));
    campaign_update(&c,.25f,inside);
    CHECK(campaign_event(&c)->type==CAMP_MOVIE); /* Timeout progresses even with living enemy. */
    CHECK(campaign_ack(&c,9)==0);
    campaign_update(&c,0,inside);
    CHECK(campaign_event(&c)->type==CAMP_WIN);
    CHECK(campaign_ack(&c,10)==0 && c.state.status==CAMP_FINISHED);
    bad=saved;bad.generation++;
    CHECK(campaign_restore(&c,&bad)==-1);
    bad=saved;bad.pc[1]=999;
    CHECK(campaign_restore(&c,&bad)==-1);
    bad=saved;bad.globals[0]=NAN;
    CHECK(campaign_restore(&c,&bad)==-1);
    campaign_free(&c);
}

static void test_switch_latch_and_restart(void) {
    campaign_t c;
    float pos[3]={11,1,1}, outside[3]={20,1,1};
    fixture(&c);
    c.state.stage=1;c.state.pc[0]=3;c.state.pc[1]=10;
    campaign_update(&c,.1f,pos);
    CHECK(campaign_event(&c) && campaign_event(&c)->type==CAMP_BSP);
    CHECK(c.state.bsp==0);
    CHECK(campaign_ack(&c,campaign_event(&c)->id)==0 && c.state.bsp==1);
    campaign_update(&c,.1f,pos);
    CHECK(!campaign_event(&c) && c.state.transition_latch);
    campaign_update(&c,.1f,outside);
    CHECK(!c.state.transition_latch);
    campaign_start(&c,3);
    CHECK(c.state.bsp==0 && c.state.stage==0 && c.state.difficulty==3);
    campaign_free(&c);
}

static void test_body_strength_and_restore(void) {
    static campaign_predicate_t predicates[] = {
        {CAMP_P_STRENGTH,1,0}, {CAMP_P_CONST,0,.75f}, {CAMP_P_LT,0,0}
    };
    static campaign_instruction_t instructions[] = {
        {CAMP_OP_WAIT,0,3,0,-1},
        {CAMP_OP_EVENT,CAMP_OBJECTIVE,1,0,0},
        {CAMP_OP_END,0,0,0,0}
    };
    static campaign_track_t track = {0,3,0,"body_strength"};
    campaign_t c;
    campaign_snapshot_t saved,bad;
    const float pos[3]={-2,-2,-2};
    fixture(&c);
    c.predicates=predicates;c.predicate_count=3;
    c.instructions=instructions;c.instruction_count=3;
    c.tracks=&track;c.track_count=1;
    c.state.pc[0]=0;
    c.state.spawn_active[0]=3; /* two actors in encounter 1 */
    c.state.spawn_original_count[0]=c.state.spawn_original_count[1]=1;
    c.state.spawn_body_vitality[0]=c.state.spawn_body_vitality[1]=1.0f;
    campaign_update(&c,0,pos);
    CHECK(!campaign_event(&c)); /* both bodies healthy: strength 0.999 */
    campaign_save(&c,&saved);
    campaign_set_body_vitality(&c,1,.4f);
    campaign_set_body_vitality(&c,0,NAN); /* invalid report ignored */
    CHECK(c.state.spawn_body_vitality[0]==1.0f);
    campaign_update(&c,0,pos);
    CHECK(campaign_event(&c) && campaign_event(&c)->type==CAMP_OBJECTIVE);
    CHECK(campaign_restore(&c,&saved)==0);
    CHECK(!campaign_event(&c) && c.state.spawn_body_vitality[1]==1.0f);
    campaign_update(&c,0,pos);
    CHECK(!campaign_event(&c));
    bad=saved;bad.spawn_body_vitality[1]=NAN;
    CHECK(campaign_restore(&c,&bad)==-1);
    c.pending=(campaign_event_t){123,CAMP_ERASE,0x80010001u,0,0};
    c.pending_track=CAMPAIGN_NONE;c.pending_valid=1;
    CHECK(campaign_ack(&c,123)==0);
    CHECK(!campaign_spawn_alive(&c,1) && c.state.spawn_original_count[1]==1);
    campaign_update(&c,0,pos);
    CHECK(campaign_event(&c) && campaign_event(&c)->type==CAMP_OBJECTIVE);
    CHECK(campaign_restore(&c,&saved)==0);
    campaign_set_dead(&c,1);
    CHECK(c.state.spawn_body_vitality[1]==0.0f);
    campaign_update(&c,0,pos);
    CHECK(campaign_event(&c) && campaign_event(&c)->type==CAMP_OBJECTIVE);
    CHECK(campaign_restore(&c,&saved)==0);
    campaign_set_dead(&c,1);
    c.pending=(campaign_event_t){124,CAMP_SPAWN,0x80010001u,0,0};
    c.pending_track=CAMPAIGN_NONE;c.pending_valid=1;
    CHECK(campaign_ack(&c,124)==0);
    CHECK(campaign_spawn_alive(&c,1) && c.state.spawn_body_vitality[1]==1.0f &&
          c.state.spawn_original_count[1]==2);
    campaign_free(&c);
}

/* hud_activate_nav_point / hud_deactivate_nav_point (hud_nav_points.c): same reference updates in place, else first free slot,
 * a full table drops the new point, deactivate clears the match, and a checkpoint keeps the table. */
static void nav_event(campaign_t *c,uint32_t id,uint32_t type,uint32_t flag,uint32_t arrow,float z) {
    c->pending=(campaign_event_t){id,type,flag,arrow,z};
    c->pending_track=CAMPAIGN_NONE;c->pending_valid=1;
    CHECK(campaign_ack(c,id)==0);
}

static void test_nav_points(void) {
    campaign_t c;
    campaign_snapshot_t saved;
    unsigned i;
    fixture(&c);
    c.point_count=1;
    for(i=0;i<CAMPAIGN_MAX_NAV;++i) CHECK(!c.state.nav[i].used);
    nav_event(&c,1,CAMP_NAV_ON,0,1,0.0f);
    CHECK(c.state.nav[0].used && c.state.nav[0].flag==0 && c.state.nav[0].arrow==1 && c.state.nav[0].z==0.0f);
    nav_event(&c,2,CAMP_NAV_ON,0,3,.5f);   /* the same flag: updated in place */
    CHECK(c.state.nav[0].arrow==3 && c.state.nav[0].z==.5f && !c.state.nav[1].used);
    for(i=1;i<=CAMPAIGN_MAX_NAV;++i) nav_event(&c,10+i,CAMP_NAV_ON,i,2,0);   /* flags 1..4: three fit, the fourth is dropped */
    for(i=0;i<CAMPAIGN_MAX_NAV;++i) CHECK(c.state.nav[i].used && c.state.nav[i].flag==i);
    campaign_save(&c,&saved);
    nav_event(&c,20,CAMP_NAV_OFF,2,0,0);
    CHECK(!c.state.nav[2].used && c.state.nav[1].used && c.state.nav[3].used);
    nav_event(&c,21,CAMP_NAV_OFF,77,0,0);   /* not active: nothing */
    CHECK(c.state.nav[1].used && c.state.nav[3].used);
    nav_event(&c,22,CAMP_NAV_ON,9,5,0);     /* the freed slot is reused */
    CHECK(c.state.nav[2].used && c.state.nav[2].flag==9);
    CHECK(campaign_restore(&c,&saved)==0 && c.state.nav[2].flag==2);   /* checkpoints restore the table */
    campaign_free(&c);
}

/* The object kind (hud_nav_points.c _hud_nav_point_type_object): identity is (type, reference_index), so object 0 and flag 0 are two points; the same
 * object updates in place; deactivate_team_nav_point_object clears only the object, never the flag of the same number. */
static void test_nav_object_points(void) {
    campaign_t c;
    fixture(&c);
    c.point_count=1;
    nav_event(&c,1,CAMP_NAV_ON,0,1,0.0f);                               /* flag 0 */
    nav_event(&c,2,CAMP_NAV_ON,CAMP_NAV_OBJECT|0u,2,.5f);               /* object 0: a second point, not an update of the flag */
    CHECK(c.state.nav[0].used && c.state.nav[0].flag==0 && c.state.nav[1].used && c.state.nav[1].flag==(CAMP_NAV_OBJECT|0u));
    CHECK(c.state.nav[1].arrow==2 && c.state.nav[1].z==.5f && !c.state.nav[2].used);
    nav_event(&c,3,CAMP_NAV_ON,CAMP_NAV_OBJECT|0u,4,1.0f);              /* the same object: in place */
    CHECK(c.state.nav[1].arrow==4 && c.state.nav[1].z==1.0f && !c.state.nav[2].used);
    nav_event(&c,4,CAMP_NAV_OFF,CAMP_NAV_OBJECT|7u,0,0);                /* another object: nothing */
    CHECK(c.state.nav[0].used && c.state.nav[1].used);
    nav_event(&c,5,CAMP_NAV_OFF,CAMP_NAV_OBJECT|0u,0,0);
    CHECK(c.state.nav[0].used && c.state.nav[0].flag==0 && !c.state.nav[1].used);
    nav_event(&c,6,CAMP_NAV_OFF,0,0,0);                                 /* the flag goes only by its own event */
    CHECK(!c.state.nav[0].used);
    campaign_free(&c);
}

/* object_create / object_destroy: a script's word beats the placement's own 'not automatic' default, and checkpoints keep it. */
static void test_objects(void) {
    campaign_t c;
    campaign_snapshot_t saved;
    fixture(&c);
    CHECK(campaign_object_alive(&c,5,1) && !campaign_object_alive(&c,5,0));   /* untouched: the placement decides */
    nav_event(&c,50,CAMP_OBJECT,5,CAMP_OBJECT_CREATE,0);
    CHECK(campaign_object_alive(&c,5,0) && !campaign_object_alive(&c,6,0));
    campaign_save(&c,&saved);
    nav_event(&c,51,CAMP_OBJECT,5,CAMP_OBJECT_DESTROY,0);
    CHECK(!campaign_object_alive(&c,5,1));
    nav_event(&c,52,CAMP_OBJECT,CAMPAIGN_MAX_OBJECTS+1,CAMP_OBJECT_CREATE,0);   /* out of range names are ignored */
    CHECK(campaign_restore(&c,&saved)==0 && campaign_object_alive(&c,5,0));
    campaign_free(&c);
}

/* object_cannot_take_damage / unit_doesnt_drop_items / units_set_current_vitality flags are per spawn, survive a checkpoint, and a fresh
 * ai_place of a dead unit clears them (a new unit has none of the old object flags). */
static void test_actor_flags(void) {
    campaign_t c;
    campaign_snapshot_t saved;
    fixture(&c);
    nav_event(&c,30,CAMP_SPAWN,0x80010001u,0,0);    /* encounter 1 squad 1 */
    nav_event(&c,31,CAMP_ACTOR,0x80010001u,CAMP_ACTOR_INVULNERABLE,0);
    CHECK(c.state.spawn_flags[1]==CAMPAIGN_SPAWN_F_INVULNERABLE && !c.state.spawn_flags[0] && !c.state.spawn_flags[2]);
    nav_event(&c,32,CAMP_ACTOR,0x80010001u,CAMP_ACTOR_NO_DROP,0);
    nav_event(&c,33,CAMP_ACTOR,0x80010001u,CAMP_ACTOR_HEALTH,1.0f);
    CHECK(c.state.spawn_flags[1]==(CAMPAIGN_SPAWN_F_INVULNERABLE|CAMPAIGN_SPAWN_F_NO_DROP|CAMPAIGN_SPAWN_F_HEALTH) && c.state.spawn_health[1]==1.0f);
    campaign_save(&c,&saved);
    nav_event(&c,34,CAMP_ACTOR,0x80010001u,CAMP_ACTOR_VULNERABLE,0);
    CHECK(!(c.state.spawn_flags[1]&CAMPAIGN_SPAWN_F_INVULNERABLE) && (c.state.spawn_flags[1]&CAMPAIGN_SPAWN_F_NO_DROP));
    CHECK(campaign_restore(&c,&saved)==0 && (c.state.spawn_flags[1]&CAMPAIGN_SPAWN_F_INVULNERABLE));
    campaign_set_dead(&c,1);
    nav_event(&c,35,CAMP_SPAWN,0x80010001u,0,0);    /* placed again: a fresh unit */
    CHECK(c.state.spawn_flags[1]==0);
    nav_event(&c,36,CAMP_ACTOR,1u,CAMP_ACTOR_FLASHLIGHT,1.0f);   /* the encounter: only its living units (units.c:1564 walks the object list) */
    CHECK(c.state.spawn_flags[1]==CAMPAIGN_SPAWN_F_FLASHLIGHT && !c.state.spawn_flags[0] && !c.state.spawn_flags[2]);
    campaign_save(&c,&saved);
    nav_event(&c,37,CAMP_ACTOR,1u,CAMP_ACTOR_FLASHLIGHT,0.0f);
    CHECK(!(c.state.spawn_flags[1]&CAMPAIGN_SPAWN_F_FLASHLIGHT));
    CHECK(campaign_restore(&c,&saved)==0 && (c.state.spawn_flags[1]&CAMPAIGN_SPAWN_F_FLASHLIGHT));   /* the saved game keeps it */
    campaign_free(&c);
}

/* object_destroy of (list_get (ai_actors ref) n): the nth living unit of the reference is deleted (CAMP_ACTOR_DESTROY), the same unit the
 * can_see predicate counts as list element n, and a checkpoint keeps it gone. */
static void test_actor_destroy(void) {
    campaign_t c;
    campaign_snapshot_t saved;
    fixture(&c);
    nav_event(&c,60,CAMP_SPAWN,1,0,0);               /* the whole encounter 1: spawns 0, 1, 2 */
    CHECK(campaign_nth_living_spawn(&c,1,0)==0 && campaign_nth_living_spawn(&c,1,2)==2 && campaign_nth_living_spawn(&c,1,3)==-1);
    CHECK(campaign_nth_living_spawn(&c,2,0)==-1);    /* another encounter: nobody */
    campaign_set_dead(&c,0);                         /* a dead unit is not in the list */
    CHECK(campaign_nth_living_spawn(&c,1,0)==1 && campaign_nth_living_spawn(&c,1,1)==2 && campaign_nth_living_spawn(&c,1,2)==-1);
    campaign_save(&c,&saved);
    nav_event(&c,61,CAMP_ACTOR,1,CAMP_ACTOR_DESTROY,0.0f);   /* element 0: spawn 1 */
    CHECK(!campaign_spawn_alive(&c,1) && campaign_spawn_alive(&c,2) && !(c.state.spawn_dead[0]&2u));   /* deleted, not killed: no death */
    CHECK(c.state.spawn_body_vitality[1]==0.0f);
    CHECK(campaign_nth_living_spawn(&c,1,0)==2);
    nav_event(&c,62,CAMP_ACTOR,1,CAMP_ACTOR_DESTROY,5.0f);   /* no element 5: nothing happens */
    CHECK(campaign_spawn_alive(&c,2));
    nav_event(&c,63,CAMP_ACTOR,1,CAMP_ACTOR_DESTROY,0.0f);
    CHECK(!campaign_spawn_alive(&c,2) && campaign_nth_living_spawn(&c,1,0)==-1);
    nav_event(&c,64,CAMP_ACTOR,1,CAMP_ACTOR_DESTROY,0.0f);   /* an empty reference: harmless */
    CHECK(campaign_restore(&c,&saved)==0 && campaign_spawn_alive(&c,1) && campaign_spawn_alive(&c,2));
    campaign_free(&c);
}

/* volume_test_objects over (ai_actors ref): any / all of the living units, an empty list is false / true, list_get picks the nth. */
static int volume_wait_fires(float code,uint32_t ref,const float (*pos)[3],int alive_mask) {
    static campaign_predicate_t predicates[1];
    static campaign_instruction_t instructions[] = {
        {CAMP_OP_WAIT,0,1,0,-1}, {CAMP_OP_EVENT,CAMP_OBJECTIVE,7,0,0}, {CAMP_OP_END,0,0,0,0}
    };
    static campaign_track_t track = {0,3,0,"actors_volume"};
    const float player[3]={50,50,50};
    campaign_t c;
    int fired;
    fixture(&c);
    predicates[0]=(campaign_predicate_t){CAMP_P_ACTORS_VOLUME,ref,code};
    c.predicates=predicates;c.predicate_count=1;
    c.instructions=instructions;c.instruction_count=3;
    c.tracks=&track;c.track_count=1;c.state.pc[0]=0;
    c.state.spawn_active[0]=(uint32_t)alive_mask;
    c.spawn_pos=pos;
    campaign_update(&c,0,player);
    fired=campaign_event(&c)!=NULL;
    campaign_free(&c);
    return fired;
}

static void test_actors_volume(void) {
    static const float inside[3][3]={{1,1,1},{1,1,1},{1,1,1}}, outside[3][3]={{20,0,0},{20,0,0},{20,0,0}};
    static const float mixed[3][3]={{20,0,0},{1,1,1},{20,0,0}};
    const uint32_t ref=1u;   /* encounter 1: all three fixture spawns */
    CHECK(volume_wait_fires(0*512+0*2,ref,inside,7));         /* any, whole list: all inside */
    CHECK(!volume_wait_fires(0*512+0*2,ref,outside,7));
    CHECK(volume_wait_fires(0*512+0*2,ref,mixed,7));          /* any: one inside is enough */
    CHECK(!volume_wait_fires(0*512+0*2+1,ref,mixed,7));       /* all: not every unit inside */
    CHECK(volume_wait_fires(0*512+0*2+1,ref,inside,7));
    CHECK(!volume_wait_fires(0*512+0*2,ref,inside,0));        /* empty list: any is false */
    CHECK(volume_wait_fires(0*512+0*2+1,ref,inside,0));       /* empty list: all is true */
    CHECK(volume_wait_fires((float)((2*256+0)*2),ref,mixed,7));   /* list_get 1 (the second living unit) */
    CHECK(!volume_wait_fires((float)((1*256+0)*2),ref,mixed,7));  /* list_get 0 is outside */
    CHECK(!volume_wait_fires((float)((3*256+0)*2),ref,inside,3));   /* list_get 2 with two living units: no such unit */
}

/* One wait on a single predicate, with the player's view set: does the track pass it? */
static int view_wait_fires(campaign_predicate_t predicate,const float eye[3],const float dir[3],int busy,const float (*pos)[3]) {
    static campaign_predicate_t predicates[1];
    static campaign_instruction_t instructions[] = {
        {CAMP_OP_WAIT,0,1,0,-1}, {CAMP_OP_EVENT,CAMP_OBJECTIVE,7,0,0}, {CAMP_OP_END,0,0,0,0}
    };
    static campaign_track_t track = {0,3,0,"view"};
    const float player[3]={50,50,50};
    campaign_t c;
    int fired;
    fixture(&c);
    predicates[0]=predicate;
    c.predicates=predicates;c.predicate_count=1;
    c.instructions=instructions;c.instruction_count=3;
    c.tracks=&track;c.track_count=1;c.state.pc[0]=0;
    c.state.spawn_active[0]=7;
    c.spawn_pos=pos;
    memcpy(c.view_eye,eye,12);memcpy(c.view_dir,dir,12);c.busy=busy;
    campaign_update(&c,0,player);
    fired=campaign_event(&c)!=NULL;
    campaign_free(&c);
    return fired;
}

/* objects_can_see_flag / _object (units.c:2936): inside the cone of the looking vector, no range or line of sight; game_all_quiet. */
static void test_can_see_and_quiet(void) {
    static const float units[3][3]={{10,0,0},{0,10,0},{0,0,10}};
    const float eye[3]={-5,0,0}, ahead[3]={1,0,0}, behind[3]={-1,0,0}, tilted[3]={.9063f,.4226f,0};   /* 25 degrees off */
    campaign_predicate_t flag={CAMP_P_CAN_SEE,CAMP_SEE_FLAG|0,30};   /* the fixture's one flag sits at the origin */
    CHECK(view_wait_fires(flag,eye,ahead,0,units));
    CHECK(!view_wait_fires(flag,eye,behind,0,units));
    CHECK(view_wait_fires(flag,eye,tilted,0,units));          /* 25 degrees is inside 30 */
    flag.value=20;
    CHECK(!view_wait_fires(flag,eye,tilted,0,units));         /* and outside 20 */
    campaign_predicate_t actor={CAMP_P_CAN_SEE,1u,(2u<<10)|30};   /* the second living unit of encounter 1, at (0, 10, 0) */
    const float toward[3]={.4472f,.8944f,0};                  /* from (-5,0,0) to (0,10,0) (plus 0.5 up) */
    CHECK(view_wait_fires(actor,eye,toward,0,units));
    CHECK(!view_wait_fires(actor,eye,ahead,0,units));
    campaign_predicate_t quiet={CAMP_P_QUIET,0,0};
    CHECK(view_wait_fires(quiet,eye,ahead,0,units));
    CHECK(!view_wait_fires(quiet,eye,ahead,1,units));
}

/* players.c:821 player_died: unit_index NONE, so hs_players (hs_library_external.c:187-208) lists nobody and every volume test over the player
 * and every can-see predicate is false while the player is dead (campaign_t.player_absent, set by the level's campaign_step). */
static int absent_wait_fires(campaign_predicate_t predicate,const float player[3],int absent) {
    static campaign_predicate_t predicates[1];
    static campaign_instruction_t instructions[] = {
        {CAMP_OP_WAIT,0,1,0,-1}, {CAMP_OP_EVENT,CAMP_OBJECTIVE,7,0,0}, {CAMP_OP_END,0,0,0,0}
    };
    static campaign_track_t track = {0,3,0,"absent"};
    const float eye[3]={-5,0,0}, ahead[3]={1,0,0};
    campaign_t c;
    int fired;
    fixture(&c);
    predicates[0]=predicate;
    c.predicates=predicates;c.predicate_count=1;
    c.instructions=instructions;c.instruction_count=3;
    c.tracks=&track;c.track_count=1;c.state.pc[0]=0;
    memcpy(c.view_eye,eye,12);memcpy(c.view_dir,ahead,12);
    c.player_absent=absent;
    campaign_update(&c,0,player);
    fired=campaign_event(&c)!=NULL;
    campaign_free(&c);
    return fired;
}

static void test_player_absent(void) {
    const float inside[3]={1,1,1}, in_switch[3]={11,1,1};
    campaign_predicate_t volume={CAMP_P_VOLUME,0,0};
    campaign_predicate_t flag={CAMP_P_CAN_SEE,CAMP_SEE_FLAG|0,30};
    campaign_t c;
    CHECK(absent_wait_fires(volume,inside,0));
    CHECK(!absent_wait_fires(volume,inside,1));       /* the frozen death eye is inside the volume, a dead player is not */
    CHECK(absent_wait_fires(flag,inside,0));
    CHECK(!absent_wait_fires(flag,inside,1));
    fixture(&c);                                      /* the BSP switch volume (players.c:5202) */
    c.state.stage=1;c.state.pc[0]=3;c.state.pc[1]=10;
    c.player_absent=1;
    campaign_update(&c,.1f,in_switch);
    CHECK(!campaign_event(&c));
    c.player_absent=0;
    campaign_update(&c,.1f,in_switch);
    CHECK(campaign_event(&c) && campaign_event(&c)->type==CAMP_BSP);
    campaign_free(&c);
}

/* One wait on a single predicate, with the level's published inverted-look flag and the actions the player took. */
static int input_wait_fires(campaign_predicate_t predicate,int look_inverted,unsigned actions) {
    static campaign_predicate_t predicates[1];
    static campaign_instruction_t instructions[] = {
        {CAMP_OP_WAIT,0,1,0,-1}, {CAMP_OP_EVENT,CAMP_OBJECTIVE,7,0,0}, {CAMP_OP_END,0,0,0,0}
    };
    static campaign_track_t track = {0,3,0,"input"};
    const float player[3]={50,50,50};
    campaign_t c;
    int fired;
    fixture(&c);
    predicates[0]=predicate;
    c.predicates=predicates;c.predicate_count=1;
    c.instructions=instructions;c.instruction_count=3;
    c.tracks=&track;c.track_count=1;c.state.pc[0]=0;
    c.look_inverted=look_inverted;
    campaign_note_actions(&c,actions);
    campaign_update(&c,0,player);
    fired=campaign_event(&c)!=NULL;
    campaign_free(&c);
    return fired;
}

/* CAMP_P_CONV_VARIANT (a conversation participant's variant, ai_communication.c :3531-3600): (seed + participant x 3) mod candidates, the seed in conv_status bits 3..7; the status
 * predicate and the begin / end events read and keep only the low three bits */
static int conv_wait_fires(campaign_predicate_t *p,unsigned n,uint8_t status) {
    static campaign_predicate_t predicates[3];
    static campaign_instruction_t instructions[] = {
        {CAMP_OP_WAIT,0,3,0,-1}, {CAMP_OP_EVENT,CAMP_OBJECTIVE,7,0,0}, {CAMP_OP_END,0,0,0,0}
    };
    static campaign_track_t track = {0,3,0,"conv"};
    const float player[3]={50,50,50};
    campaign_t c;
    int fired;
    fixture(&c);
    for (unsigned i=0;i<n;i++) predicates[i]=p[i];
    instructions[0].b=n;
    c.predicates=predicates;c.predicate_count=n;
    c.instructions=instructions;c.instruction_count=3;
    c.tracks=&track;c.track_count=1;c.state.pc[0]=0;
    c.state.conv_status[3]=status;
    campaign_update(&c,0,player);
    fired=campaign_event(&c)!=NULL;
    campaign_free(&c);
    return fired;
}
static void test_conversation_variants(void) {
    const uint8_t seed=5u<<3;   /* seed 5, status 1 (running) */
    for (unsigned part=0;part<3;part++)
        for (unsigned v=0;v<3;v++) {
            campaign_predicate_t p[3]={{CAMP_P_CONV_VARIANT,3u|part<<8|3u<<16,0},{CAMP_P_CONST,0,(float)v},{CAMP_P_EQ,0,0}};
            CHECK(conv_wait_fires(p,3,(uint8_t)(seed|1u))==(v==(5u+part*3u)%3u));
        }
    campaign_predicate_t st[3]={{CAMP_P_CONV_STATUS,3,0},{CAMP_P_CONST,0,1.0f},{CAMP_P_EQ,0,0}};
    CHECK(conv_wait_fires(st,3,(uint8_t)(seed|1u)) && !conv_wait_fires(st,3,(uint8_t)(seed|6u)));   /* the seed bits never change the status */
}

/* player0_look_pitch_is_inverted and player_action_test_accept / _back (player_control.c:1637, :1816) */
static void test_player_input_predicates(void) {
    campaign_predicate_t inverted={CAMP_P_LOOK_INVERTED,0,0}, accept={CAMP_P_ACTION,CAMP_ACT_ACCEPT,0}, back={CAMP_P_ACTION,CAMP_ACT_BACK,0};
    CHECK(input_wait_fires(inverted,1,0) && !input_wait_fires(inverted,0,0));
    CHECK(input_wait_fires(accept,0,CAMP_ACT_ACCEPT) && !input_wait_fires(accept,0,CAMP_ACT_BACK|CAMP_ACT_JUMP));
    CHECK(input_wait_fires(back,0,CAMP_ACT_BACK|CAMP_ACT_ACCEPT) && !input_wait_fires(back,0,0));
}

static int named_volume(const campaign_t *c,const char *name,float pos[3]) {
    uint32_t i;
    unsigned j,k;
    for(i=0;i<c->volume_count;++i) if(!strcmp(c->volumes[i].name,name)) {
        const campaign_volume_t *v=c->volumes+i;
        for(j=0;j<3;++j) {
            pos[j]=v->origin[j];
            for(k=0;k<3;++k) pos[j]+=v->basis[k*3+j]*v->extent[k]*.5f;
        }
        return 1;
    }
    return 0;
}

/* Walk the authored volume itinerary, with a simulated external actor/device/
 * presentation backend. This checks source gates and phase boundaries; it does
 * not claim collision traversal, renderer performance, or human playthrough. */
static unsigned seen_events[CAMP_SOUND_AT+1],seen_player[8],seen_camera[4],seen_screen[8];
static unsigned seen_vehicle_ops[16];   /* CAMP_VEHICLE events by op (src/campaign.h CAMP_VEH_*) */
static unsigned seen_land;              /* CAMP_AI events of the dropship interim (AI order CAMP_AI_OP_LAND, vehicles spec P-A5) */
static unsigned land_seen[128];   /* by cutscene flag */
static int expect_interim;              /* campaign_test <a30.dccp> a30 interim: the package was compiled with the map module's DROPSHIP_INTERIM */
/* P-C2: tests/pelican_route_test.c includes this file and stands the level's vehicle table in through these hooks: the frame hook runs before each simulated frame
 * (the vehicles move, as vehicles_frame precedes the campaign step), the event hook after each acknowledged event (the level applies CAMP_OBJECT / CAMP_VEHICLE after the ack). */
static void (*event_hook)(campaign_t *c,const campaign_event_t *e);
static void (*frame_hook)(campaign_t *c,float dt);
static int skip_cave_drive;             /* the Pelican route test has a real vehicle table: the fake jeep of test_a30_cave_drive would replace it */
static int (*protect_spawn)(uint32_t id);   /* P-C3: the dropship route test keeps a hostile unit alive while it holds a dropship seat (the backend kills hostiles once placed) */
static void simulate_frame(campaign_t *c,float position[3],float dt,unsigned movies[3],unsigned *checkpoints) {
    unsigned budget=128,i;
    if(frame_hook) frame_hook(c,dt);
    /* Backend actors die once their combat encounter has been completed. */
    for(i=0;i<c->spawn_count;++i) if(c->spawns[i].faction==2 && campaign_spawn_alive(c,i) && !(protect_spawn && protect_spawn(i))) campaign_set_dead(c,i);
    /* Backend device model (the real one is src/devices.c): a powered type-door machine that operates automatically opens
     * when a biped overlaps its bounding sphere (OpenCE machine_update). Platforms move only by script (below). */
    for(i=0;i<c->door_count;++i) {
        const campaign_door_t *d=c->doors+i;
        float dx=d->pos[0]+d->bound_offset[0]-position[0],dy=d->pos[1]+d->bound_offset[1]-position[1],dz=d->pos[2]+d->bound_offset[2]-position[2];
        float reach=d->bound_radius+0.45f;
        if(d->type==0 && !(d->machine_flags&1) && c->state.door_power[d->object_name]>0 && dx*dx+dy*dy+dz*dz<reach*reach)
            c->state.door_position[d->object_name]=1;
    }
    campaign_update(c,dt,position);
    while(campaign_event(c) && budget--) {
        campaign_event_t e=*campaign_event(c);
        if(e.type<=CAMP_SOUND_AT) ++seen_events[e.type];
        if(e.type==CAMP_PLAYER && e.aux<8) ++seen_player[e.aux];
        if(e.type==CAMP_CAMERA && e.aux<4) ++seen_camera[e.aux];
        if(e.type==CAMP_SCREEN && e.aux<8) ++seen_screen[e.aux];
        if(e.type==CAMP_VEHICLE && (e.aux&255u)<16) ++seen_vehicle_ops[e.aux&255u];
        if(e.type==CAMP_AI && (int)e.value==CAMP_AI_OP_LAND) { ++seen_land;if(e.aux<128) ++land_seen[e.aux]; }
        if(e.type==CAMP_MOVIE) ++movies[e.arg];
        if(e.type==CAMP_TELEPORT) { memcpy(position,c->points[e.arg].pos,12);position[2]+=.55f; }
        CHECK(campaign_ack(c,e.id)==0);
        if(event_hook) event_hook(c,&e);
        /* The backend reaches a desired position at once (campaign_ack leaves aux 0 and 4 to the device runtime). */
        if(e.type==CAMP_DOOR && e.aux==CAMP_DOOR_POSITION) c->state.door_position[e.arg]=e.value;
        if(e.type==CAMP_DOOR && (e.aux==CAMP_DOOR_GROUP || e.aux==CAMP_DOOR_GROUP_IMMEDIATE) && e.arg<CAMPAIGN_MAX_GROUPS) c->group_value[e.arg]=e.value;   /* device_group_get */
        if(e.type==CAMP_DOOR && e.aux==CAMP_DOOR_GROUP)
            for(unsigned d=0;d<c->door_count;++d) if(c->doors[d].position_group==e.arg) c->state.door_position[c->doors[d].object_name]=e.value;
        if(e.type==CAMP_CHECKPOINT) {
            campaign_snapshot_t saved;
            ++*checkpoints;
            campaign_save(c,&saved);
            CHECK(campaign_restore(c,&saved)==0);
        }
        campaign_update(c,0,position);
    }
    CHECK(c->state.status!=CAMP_FAILED);
}

static int sim_frames;
/* A backend that has the marines wait for the advance on odd frames and be finished on even ones: tutorial_moving_1 waits for status 2, the mission
 * scripts for 1. */
static int fake_cl_status(void *user,uint32_t ref) { (void)user;(void)ref;return (sim_frames&1) ? 2 : 1; }

static void dump_blocked(const campaign_t *c) {
    for(uint32_t i=0;i<c->track_count;++i) {
        const campaign_instruction_t *in=c->instructions+c->state.pc[i];
        if(in->op==CAMP_OP_END) continue;
        fprintf(stderr,"  %-28s pc %u op %u",c->tracks[i].name,c->state.pc[i]-c->tracks[i].start,in->op);
        if(in->op==CAMP_OP_WAIT || in->op==CAMP_OP_DELAY || in->op==CAMP_OP_BRANCH) {
            fprintf(stderr," [");
            for(uint32_t k=0;k<in->b;++k) fprintf(stderr," %u:%u:%g",c->predicates[in->a+k].op,c->predicates[in->a+k].arg,c->predicates[in->a+k].value);
            fprintf(stderr," ]");
        }
        fprintf(stderr,"\n");
    }
}

/* The opening: tutorial_setup on Normal (the marines' command lists, the sounds, the look, move and action prompts) or fast_setup. The backend looks,
 * presses every control and visits the volumes the tutorial asks for in turn; it stands for a player who does what the tutorial says. */
static int settle_opening(campaign_t *c,unsigned difficulty,float pos[3],unsigned movies[3],unsigned *checkpoints) {
    static const char *const volumes[]={"yellow_square","red_square","moving_1_trigger_1","moving_2_trigger_1"};
    float spots[4][3];
    unsigned frame;
    for(unsigned i=0;i<4;++i) CHECK(named_volume(c,volumes[i],spots[i]));
    c->cl_status=fake_cl_status;
    for(frame=0;frame<9000 && c->state.stage<1;++frame) {
        ++sim_frames;
        campaign_note_actions(c,CAMP_ACT_PRIMARY|CAMP_ACT_GRENADE|CAMP_ACT_JUMP|CAMP_ACT_ACTION|CAMP_ACT_ZOOM|CAMP_ACT_LOOK_ALL|CAMP_ACT_ACCEPT|CAMP_ACT_BACK);
        if(difficulty==1) memcpy(pos,spots[(frame/12)&3],12);
        for(uint32_t i=0;i<c->spawn_count;++i)   /* the eyes sit on a marine of the tutorial (alternating): coincident points count as seen */
            if(c->spawns[i].encounter==0 && c->spawns[i].squad==((frame/5)&1)) { memcpy(c->view_eye,c->spawns[i].pos,12);c->view_eye[2]+=.5f; }
        simulate_frame(c,pos,1.0f/30.0f,movies,checkpoints);
    }
    if(c->state.stage<1) { fprintf(stderr,"opening stuck: difficulty %u frames %u\n",difficulty,frame);dump_blocked(c); }
    CHECK(c->state.stage>=1);
    c->cl_status=NULL;
    return (int)frame;
}

static void test_real_route(campaign_t *c,unsigned difficulty) {
    static const char *route[]={
        "cryo_explosion_trigger_1","cryo_explosion_trigger_2","moving_jump_success",
        "containment_1_trigger_1","containment_1_trigger_2","moving_crouch_success",
        "containment_1_trigger_3","containment_1_trigger_4",
        "first_contact_trigger_1","first_contact_trigger_2","first_contact_trigger_3",
        "bsp0,1","crossfire_trigger_1","crossfire_trigger_2","fetch_trigger_2","fetch_trigger_3",
        "crossfire_trigger_4","crossfire_trigger_5","bridge_trigger_1","bridge_all","bridge_trigger_3",
        "shoot_trigger_1","shoot_trigger_3","cafeteria_trigger_1","cafeteria_trigger_2","cafeteria_trigger_3",
        "bsp1,2","airlock_1_trigger_1","airlock_1_trigger_2","airlock_1_trigger_3","airlock_1_trigger_4","airlock_1_trigger_5",
        "flank_trigger_1","flank_trigger_2","flank_trigger_3","flank_trigger_4",
        "bsp2,3","loop_trigger_1","loop_trigger_2","airlock_2_trigger_1","knot_trigger_1","knot_trigger_2",
        "bsp3,4","stairs_trigger_2","containment_2_trigger_1","lifepod_1_trigger_1",
        "tunnel_trigger_close","tunnel_trigger_2","bsp4,5","tunnel_exit_trigger_1","motiontracker_1","tunnel_exit_trigger_2",
        "cryo_search_trigger_1","cryo_search_trigger_2","boom_trigger_1","boom_trigger_2","boom_trigger_3","boom_trigger_4",
        "bsp5,6","final_trigger_1","final_trigger_6","final_trigger_7","end_trigger"
    };
    unsigned i,frame,movies[3]={0},checkpoints=0;
    float pos[3]={0,0,0};
    campaign_start(c,difficulty);
    memset(seen_events,0,sizeof(seen_events));memset(seen_player,0,sizeof(seen_player));memset(seen_camera,0,sizeof(seen_camera));memset(seen_screen,0,sizeof(seen_screen));
    simulate_frame(c,pos,0,movies,&checkpoints);
    printf("opening difficulty %u settled in %d frames\n",difficulty,settle_opening(c,difficulty,pos,movies,&checkpoints));
    if(difficulty==1) {   /* tutorial_setup: the voice lines, the HUD pieces one by one, the cryo exit, the zapper */
        /* 38 tutorial lines and the first stage-1 line (track 3); a second stage-1 line (track 56) used to land in the frame of the stage
         * switch too, before sleep_until kept OpenCE's 30 tick period (PERF_PLAN phase 6 item 6), and now follows it */
        CHECK(seen_events[CAMP_DIALOGUE]+seen_events[CAMP_SOUND_AT]>=39);   /* #191 67dc3ba3: a line with a speaker is CAMP_SOUND_AT (a10: 22 of the opening) */
        CHECK(seen_player[CAMP_PLAYER_INPUT]>=4 && seen_player[CAMP_PLAYER_HUD_SHOW]>=6 && seen_player[CAMP_PLAYER_HUD_BLINK]>=4);
        CHECK(seen_player[CAMP_PLAYER_MAX]>=3 && seen_player[CAMP_PLAYER_CURRENT]>=9 && seen_player[CAMP_PLAYER_RUMBLE]>=1);
        CHECK(seen_camera[CAMP_CAMERA_CINEMATIC]==2 && seen_camera[CAMP_CAMERA_CONTROL]==2 && seen_camera[CAMP_CAMERA_SET]==2);
        CHECK(seen_screen[CAMP_SCREEN_FLASH]==1 && seen_screen[CAMP_SCREEN_FADE_OUT]>=3);
        CHECK(seen_events[CAMP_TELEPORT]>=1 && seen_events[CAMP_HELP]>=30 && seen_events[CAMP_AI]>=20);
    } else {   /* fast_setup: the cryo exit alone */
        CHECK(seen_camera[CAMP_CAMERA_CINEMATIC]==2 && seen_camera[CAMP_CAMERA_CONTROL]==2 && seen_camera[CAMP_CAMERA_SET]==2 && seen_events[CAMP_HELP]==0);
    }
    CHECK(c->state.stage==1 && movies[0]==1 && movies[1]==0);
    for(i=0;i<sizeof(route)/sizeof(route[0]);++i) {
        /* Clear the transition overlap latch outside any authored switch volume. */
        float far[3]={10000,10000,10000};
        simulate_frame(c,far,0,movies,&checkpoints);
        CHECK(named_volume(c,route[i],pos));
        for(frame=0;frame<120 && c->state.status!=CAMP_FINISHED;++frame)
            simulate_frame(c,pos,.25f,movies,&checkpoints);
        if(!strcmp(route[i],"tunnel_trigger_close")) {
            /* The door closes during the warning, then opens automatically when approached. */
            for(unsigned d=0;d<c->door_count;++d) if(c->doors[d].object_name==68) {
                memcpy(pos,c->doors[d].pos,12);pos[2]+=.55f;
            }
            for(frame=0;frame<120;++frame) simulate_frame(c,pos,.25f,movies,&checkpoints);
        }
        if(!strcmp(route[i],"bridge_trigger_3")) CHECK(c->state.stage==2 && movies[1]==1);
    }
    if(c->state.status!=CAMP_FINISHED) {
        fprintf(stderr,"route stuck: difficulty %u bsp %u stage %u status %u\n",difficulty,c->state.bsp,c->state.stage,c->state.status);
        for(i=0;i<c->track_count;++i) {
            campaign_instruction_t *in=c->instructions+c->state.pc[i];
            if(in->op!=CAMP_OP_END) fprintf(stderr,"  %s pc %u op %u\n",c->tracks[i].name,c->state.pc[i],in->op);
        }
    }
    CHECK(c->state.status==CAMP_FINISHED);
    CHECK(c->state.bsp==6 && c->state.difficulty==difficulty);
    CHECK(movies[0]==1 && movies[1]==1 && movies[2]==1);
    CHECK(checkpoints>=12);
    printf("real route difficulty %u: checkpoints %u, scenes %u/%u/%u\n",difficulty,checkpoints,movies[0],movies[1],movies[2]);
}

/* Level select: every section of the real package starts on its own BSP, with the earlier scripts finished and the later ones live. */
static void test_real_sections(campaign_t *c) {
    static const unsigned bsp[CAMPAIGN_SECTIONS]={0,1,2,4,4,6};   /* the tunnel's first trigger is in a10e, its developer flag in a10f */
    static const unsigned stage[CAMPAIGN_SECTIONS]={0,1,2,2,2,2};
    for(unsigned section=1;section<CAMPAIGN_SECTIONS;++section) {
        campaign_start(c,1);
        const campaign_point_t *p=campaign_begin_at(c,section);
        CHECK(p!=NULL);
        if(!p) continue;
        CHECK(c->state.bsp==bsp[section] && p->bsp==bsp[section] && c->state.stage==stage[section]);
        const campaign_volume_t *first=campaign_section_volume(c,section);   /* the start is inside the first trigger of the segment's thread, eye included */
        float eye[3]={p->pos[0],p->pos[1],p->pos[2]+0.62f};   /* COLL_EYE_STAND */
        CHECK(first && campaign_contains(first,p->pos) && campaign_contains(first,eye));
        CHECK(c->state.pc[0]==c->tracks[0].start+c->tracks[0].count-1);   /* dc_opening already ended */
        CHECK((c->state.pc[1]==c->tracks[1].start+c->tracks[1].count-1)==(stage[section]>=2));   /* dc_bridge ended once past the bridge */
        for(int i=0;i<240;++i) campaign_update(c,1.0f/30.0f,p->pos);
        for(uint32_t t=0;t<c->track_count;++t) if(!strncmp(c->tracks[t].name,"x10_post",32)) {   /* mission_a10 wakes it after the movie: it creates the doors (the events wait for the level's ack, so only the wake is checked) */
            CHECK(!(c->state.dormant[t>>5]&(1u<<(t&31))));
        }
        CHECK(c->state.status==CAMP_PLAYING && !c->error[0]);
        const campaign_event_t *e=campaign_event(c);
        CHECK(!e || e->type!=CAMP_MOVIE || e->arg>=2);   /* the intro and bridge movies of the beginning do not replay */
        CHECK(strlen(campaign_section_name(section))>0);
    }
    campaign_start(c,1);
    CHECK(campaign_begin_at(c,0)==NULL && campaign_begin_at(c,CAMPAIGN_SECTIONS)==NULL);
}

/* ---- Vehicles spec D2 / P-A3: hs_wake (hs_runtime.c) as CAMP_WAKE, dormant tracks, 160 tracks, 64 conversations ---- */
static campaign_predicate_t wake_predicates[] = {
    {CAMP_P_GLOBAL,0,0}, {CAMP_P_CONST,0,0}, {CAMP_P_CONST,0,1000}, {CAMP_P_CONST,0,1}
};
/* globals: 0 go, 2..6 witnesses */
static campaign_instruction_t wake_code[] = {
    /* T0 waker: wait for global 0, wake T1 (a sleeping delay), T2 (dormant), T3 (dormant, woken twice), T4 (finished), T5 (a sleep_until that is false) */
    {CAMP_OP_WAIT,0,1,0,-1},                  /* 0 */
    {CAMP_OP_EVENT,CAMP_WAKE,1,0,0},          /* 1 */
    {CAMP_OP_EVENT,CAMP_WAKE,2,0,0},          /* 2 */
    {CAMP_OP_EVENT,CAMP_WAKE,3,0,0},          /* 3 */
    {CAMP_OP_EVENT,CAMP_WAKE,3,0,0},          /* 4: the early second wake */
    {CAMP_OP_EVENT,CAMP_WAKE,4,0,0},          /* 5 */
    {CAMP_OP_EVENT,CAMP_WAKE,5,0,0},          /* 6 */
    {CAMP_OP_END,0,0,0,0},                    /* 7 */
    /* T1: sleeps 1000 ticks, then sets global 2 */
    {CAMP_OP_DELAY,2,1,0,0},                  /* 8 */
    {CAMP_OP_SET,2,3,1,0},                    /* 9 */
    {CAMP_OP_END,0,0,0,0},                    /* 10 */
    /* T2 dormant: sets global 3 */
    {CAMP_OP_SET,3,3,1,0},                    /* 11 */
    {CAMP_OP_END,0,0,0,0},                    /* 12 */
    /* T3 dormant: sets global 4, sleeps 1000 ticks, sets global 5 */
    {CAMP_OP_SET,4,3,1,0},                    /* 13 */
    {CAMP_OP_DELAY,2,1,0,0},                  /* 14 */
    {CAMP_OP_SET,5,3,1,0},                    /* 15 */
    {CAMP_OP_END,0,0,0,0},                    /* 16 */
    /* T4: already finished */
    {CAMP_OP_END,0,0,0,0},                    /* 17 */
    /* T5: sleep_until a false condition with no timeout, then sets global 6 */
    {CAMP_OP_WAIT,1,1,0,-1},                  /* 18 */
    {CAMP_OP_SET,6,3,1,0},                    /* 19 */
    {CAMP_OP_END,0,0,0,0},                    /* 20 */
};
static campaign_track_t wake_tracks[] = {
    {0,8,0,"waker"}, {8,3,0,"sleeper"}, {11,2,CAMPAIGN_TRACK_DORMANT,"dormant"}, {13,4,CAMPAIGN_TRACK_DORMANT,"twice"},
    {17,1,0,"finished"}, {18,3,0,"sleep_until"}
};

static void wake_fixture(campaign_t *c) {
    static float globals[CAMPAIGN_MAX_GLOBALS];
    memset(c,0,sizeof(*c));
    memset(globals,0,sizeof(globals));
    c->storage=malloc(1);c->package_id=77;
    c->tracks=wake_tracks;c->track_count=sizeof(wake_tracks)/sizeof(wake_tracks[0]);
    c->instructions=wake_code;c->instruction_count=sizeof(wake_code)/sizeof(wake_code[0]);
    c->predicates=wake_predicates;c->predicate_count=sizeof(wake_predicates)/sizeof(wake_predicates[0]);
    c->initial_globals=globals;c->global_count=CAMPAIGN_MAX_GLOBALS;
    campaign_start(c,1);
}

/* run the frames, acknowledging every event the way the level does (one update between acknowledgements) */
static void wake_run(campaign_t *c,unsigned frames) {
    static const float at[3]={0,0,0};
    unsigned i,budget;
    for(i=0;i<frames;++i) {
        campaign_update(c,1.0f/30.0f,at);
        for(budget=64;campaign_event(c) && budget--;) {
            CHECK(campaign_ack(c,campaign_event(c)->id)==0);
            campaign_update(c,0,at);
        }
    }
}

static void test_wake(void) {
    campaign_t c;
    wake_fixture(&c);
    CHECK(c.state.dormant[0]==((1u<<2)|(1u<<3)));                    /* the dormant tracks start asleep */
    wake_run(&c,5);
    CHECK(c.state.pc[0]==0 && c.state.pc[1]==8 && c.state.pc[5]==18);   /* the waker waits, the sleeper sleeps, the dormant ones do not run */
    CHECK(c.state.globals[3]==0 && c.state.globals[4]==0);
    c.state.globals[0]=1;
    wake_run(&c,3);
    CHECK(c.state.globals[2]==1);                                    /* wake cut the 1000 tick delay of a sleeping track */
    CHECK(c.state.globals[3]==1);                                    /* wake started a dormant track */
    CHECK(c.state.globals[4]==1 && c.state.globals[5]==0);           /* the second wake found it running, not asleep: dropped, never queued */
    CHECK(c.state.pc[3]==14);                                        /* still in its own 1000 tick sleep */
    CHECK(c.state.pc[4]==17);                                        /* a wake of a finished track is a no-op */
    CHECK(c.state.globals[6]==1);                                    /* a sleep_until with a false condition ends too (hs_wake pops the sleep_until frame) */
    CHECK(!(c.state.dormant[0]&((1u<<2)|(1u<<3))));
    wake_run(&c,32*30);
    CHECK(c.state.globals[5]==0);                                    /* 1000 ticks (33.3 s) have not passed: no stored wake rescued it */
    wake_run(&c,3*30);
    CHECK(c.state.globals[5]==1);                                    /* its own delay runs out */
    campaign_free(&c);
}

static void test_wake_snapshot(void) {
    campaign_t c;
    campaign_snapshot_t saved,bad;
    wake_fixture(&c);
    wake_run(&c,5);
    campaign_save(&c,&saved);
    CHECK(saved.dormant[0]==((1u<<2)|(1u<<3)));
    c.state.globals[0]=1;
    wake_run(&c,3);
    CHECK(c.state.dormant[0]==0);
    CHECK(campaign_restore(&c,&saved)==0);                           /* the checkpoint brings the sleeping scripts back */
    CHECK(c.state.dormant[0]==((1u<<2)|(1u<<3)) && c.state.globals[3]==0);
    bad=saved;bad.dormant[0]|=1u<<1;                                 /* track 1 is not a dormant script */
    CHECK(campaign_restore(&c,&bad)==-1);
    bad=saved;bad.dormant[CAMPAIGN_MAX_TRACKS/32-1]|=1u<<31;         /* a bit past the last track */
    CHECK(campaign_restore(&c,&bad)==-1);
    campaign_free(&c);
}

/* A package file for the loader checks: tracks, instructions, predicates and the 128 globals only. */
typedef struct { char magic[4]; uint32_t version, bytes, hash, count[9], flags, reserved[2]; } test_header_t;
static const campaign_spawn_t *package_spawns;   /* load_package: an optional spawn table (count[3]), none when 0 */
static unsigned package_spawn_count;
static const float (*package_waypoints)[3];      /* load_package: an optional waypoint table after the globals (header reserved[1]), CAMPAIGN_VERSION 7 */
static unsigned package_waypoint_count;
static int load_package(campaign_t *c,const campaign_track_t *tracks,unsigned track_count,const campaign_instruction_t *code,unsigned code_count,
                        const campaign_predicate_t *predicates,unsigned predicate_count) {
    static float globals[CAMPAIGN_MAX_GLOBALS];
    char path[512];
    const char *dir=getenv("TEMP");
    size_t body_size=package_spawn_count*sizeof(*package_spawns)+track_count*sizeof(*tracks)+code_count*sizeof(*code)+
                     predicate_count*sizeof(*predicates)+sizeof(globals)+package_waypoint_count*sizeof(float[3]);
    unsigned char *body=malloc(body_size),*at=body;
    test_header_t h;
    uint32_t hash=2166136261u;
    FILE *file;
    int result;
    size_t i;
    if(!dir) dir=getenv("TMPDIR");
    if(!dir) dir="/tmp";
    snprintf(path,sizeof(path),"%s/campaign_wake_test.dccp",dir);
    memset(globals,0,sizeof(globals));
    if(package_spawn_count) { memcpy(at,package_spawns,package_spawn_count*sizeof(*package_spawns));at+=package_spawn_count*sizeof(*package_spawns); }
    memcpy(at,tracks,track_count*sizeof(*tracks));at+=track_count*sizeof(*tracks);
    memcpy(at,code,code_count*sizeof(*code));at+=code_count*sizeof(*code);
    memcpy(at,predicates,predicate_count*sizeof(*predicates));at+=predicate_count*sizeof(*predicates);
    memcpy(at,globals,sizeof(globals));at+=sizeof(globals);
    if(package_waypoint_count) memcpy(at,package_waypoints,package_waypoint_count*sizeof(float[3]));
    for(i=0;i<body_size;++i) hash=(hash^body[i])*16777619u;
    memset(&h,0,sizeof(h));
    memcpy(h.magic,"DCAM",4);h.version=CAMPAIGN_VERSION;h.bytes=(uint32_t)(64+body_size);h.hash=hash;
    h.count[3]=package_spawn_count;h.count[5]=track_count;h.count[6]=code_count;h.count[7]=predicate_count;h.count[8]=CAMPAIGN_MAX_GLOBALS;h.reserved[1]=package_waypoint_count;
    file=fopen(path,"wb");
    CHECK(file!=NULL);
    if(!file) { free(body);return -2; }
    fwrite(&h,1,sizeof(h),file);fwrite(body,1,body_size,file);fclose(file);
    free(body);
    result=campaign_load(c,path);
    remove(path);
    return result;
}

/* track 0 = [wake target, END]; every other track = [END]; the last one may be dormant */
static void wake_layout(campaign_track_t *tracks,campaign_instruction_t *code,unsigned count,unsigned target) {
    unsigned i;
    memset(tracks,0,count*sizeof(*tracks));
    tracks[0]=(campaign_track_t){0,2,0,{0}};
    code[0]=(campaign_instruction_t){CAMP_OP_EVENT,CAMP_WAKE,target,0,0};
    code[1]=(campaign_instruction_t){CAMP_OP_END,0,0,0,0};
    for(i=1;i<count;++i) {
        tracks[i]=(campaign_track_t){i+1,1,0,{0}};
        code[i+1]=(campaign_instruction_t){CAMP_OP_END,0,0,0,0};
    }
    for(i=0;i<count;++i) snprintf(tracks[i].name,sizeof(tracks[i].name),"t%u",i);
}

static void test_package_limits(void) {
    static campaign_track_t tracks[CAMPAIGN_MAX_TRACKS+1];
    static campaign_instruction_t code[CAMPAIGN_MAX_TRACKS+4];
    static const campaign_predicate_t predicates[]={{CAMP_P_CONST,0,1}};
    campaign_t c={0};
    CHECK(CAMPAIGN_VERSION==7 && CAMPAIGN_MAX_TRACKS==192 && CAMPAIGN_MAX_CONVERSATIONS==64);
    wake_layout(tracks,code,CAMPAIGN_MAX_TRACKS,CAMPAIGN_MAX_TRACKS-1);
    tracks[CAMPAIGN_MAX_TRACKS-1].gate=CAMPAIGN_TRACK_DORMANT;
    CHECK(load_package(&c,tracks,CAMPAIGN_MAX_TRACKS,code,CAMPAIGN_MAX_TRACKS+1,predicates,1)==0);      /* 192 tracks load, the wake of the last is in range */
    CHECK(c.track_count==CAMPAIGN_MAX_TRACKS && c.state.dormant[(CAMPAIGN_MAX_TRACKS-1)/32]==1u<<((CAMPAIGN_MAX_TRACKS-1)%32));
    {
        unsigned i,ok=0;
        for(i=0;i<8;++i) {   /* the wake of the 192nd track runs end to end */
            campaign_update(&c,1.0f/30.0f,(float[3]){0,0,0});
            if(campaign_event(&c)) { ok=campaign_event(&c)->type==CAMP_WAKE && campaign_ack(&c,campaign_event(&c)->id)==0; break; }
        }
        CHECK(ok && !c.state.dormant[(CAMPAIGN_MAX_TRACKS-1)/32] && c.state.status==CAMP_PLAYING);
    }
    campaign_free(&c);
    wake_layout(tracks,code,CAMPAIGN_MAX_TRACKS+1,CAMPAIGN_MAX_TRACKS);
    CHECK(load_package(&c,tracks,CAMPAIGN_MAX_TRACKS+1,code,CAMPAIGN_MAX_TRACKS+2,predicates,1)==-1);   /* 193 tracks do not */
    campaign_free(&c);
    wake_layout(tracks,code,CAMPAIGN_MAX_TRACKS,CAMPAIGN_MAX_TRACKS);                                  /* a wake of a track that does not exist */
    CHECK(load_package(&c,tracks,CAMPAIGN_MAX_TRACKS,code,CAMPAIGN_MAX_TRACKS+1,predicates,1)==-1);
    campaign_free(&c);
    wake_layout(tracks,code,3,2);
    tracks[1].gate=0x200;                                                                               /* an unknown gate bit */
    CHECK(load_package(&c,tracks,3,code,4,predicates,1)==-1);
    campaign_free(&c);
    tracks[1].gate=3;                                                                                   /* a stage past the last */
    CHECK(load_package(&c,tracks,3,code,4,predicates,1)==-1);
    campaign_free(&c);
    tracks[1].gate=2|CAMPAIGN_TRACK_DORMANT;                                                            /* gate and dormant together are fine */
    CHECK(load_package(&c,tracks,3,code,4,predicates,1)==0);
    campaign_free(&c);
    /* conversations: 63 is the last status slot, 64 is refused (predicate and event) */
    {
        campaign_instruction_t conv[]={{CAMP_OP_EVENT,CAMP_CONVERSATION,CAMPAIGN_MAX_CONVERSATIONS-1,0,0},{CAMP_OP_WAIT,0,3,0,-1},{CAMP_OP_END,0,0,0,0}};
        campaign_track_t one[]={{0,3,0,"conv"}};
        static const campaign_predicate_t ok[]={{CAMP_P_CONV_STATUS,CAMPAIGN_MAX_CONVERSATIONS-1,0},{CAMP_P_CONST,0,1},{CAMP_P_EQ,0,0}};
        static const campaign_predicate_t over[]={{CAMP_P_CONV_STATUS,CAMPAIGN_MAX_CONVERSATIONS,0},{CAMP_P_CONST,0,1},{CAMP_P_EQ,0,0}};
        CHECK(load_package(&c,one,1,conv,3,ok,3)==0);
        campaign_update(&c,0,(float[3]){0,0,0});
        CHECK(campaign_event(&c) && campaign_event(&c)->type==CAMP_CONVERSATION && campaign_ack(&c,campaign_event(&c)->id)==0);
        CHECK(c.state.conv_status[CAMPAIGN_MAX_CONVERSATIONS-1]==1);
        campaign_update(&c,0,(float[3]){0,0,0});
        CHECK(!campaign_event(&c) && c.state.pc[0]==2);              /* the wait on status == 1 passed */
        campaign_free(&c);
        CHECK(load_package(&c,one,1,conv,3,over,3)==-1);
        campaign_free(&c);
        conv[0].b=CAMPAIGN_MAX_CONVERSATIONS;
        CHECK(load_package(&c,one,1,conv,3,ok,3)==-1);
        campaign_free(&c);
    }
}

/* ---- Vehicles spec P-A4 (D3/D4): device_group_get, game_safe_to_save / _speak, ai_living_fraction, game_time ---- */
static void setup_none(campaign_t *c) { (void)c; }
static void setup_group(campaign_t *c) { c->group_value[3]=0.5f; }
static void setup_unsafe_save(campaign_t *c) { c->unsafe_save=1; }
static void setup_unsafe_speak(campaign_t *c) { c->unsafe_speak=1; }
static void setup_two_of_three(campaign_t *c) {   /* encounter 1: three units placed once each, one of them dead */
    c->state.spawn_active[0]=7;c->state.spawn_dead[0]=2;
    c->state.spawn_original_count[0]=c->state.spawn_original_count[1]=c->state.spawn_original_count[2]=1;
}
static void setup_erased_but_counted(campaign_t *c) {   /* all three placed once and erased: no one alive, the original count stays */
    c->state.spawn_active[0]=0;
    c->state.spawn_original_count[0]=c->state.spawn_original_count[1]=c->state.spawn_original_count[2]=1;
}
static void setup_ticks(campaign_t *c) { c->game_ticks=100; }
static void setup_two_of_three_swarm(campaign_t *c) {   /* as setup_two_of_three, and the living spawn 0 is an infection form (the one swarm actor type) */
    setup_two_of_three(c);c->spawns[0].kind=CAMPAIGN_KIND_INFECTION;
}
static void setup_camera_100(campaign_t *c) { c->camera_ticks=100.7f; }
static void setup_camera_negative(campaign_t *c) { c->camera_ticks=-3.0f; }
/* `(sleep_until (<op> <predicate> <value>))`: does the wait pass at once? */
static int new_predicate_fires(campaign_predicate_t predicate,int compare,float value,void (*setup)(campaign_t *)) {
    static campaign_predicate_t predicates[3];
    static campaign_instruction_t instructions[]={ {CAMP_OP_WAIT,0,3,0,-1}, {CAMP_OP_EVENT,CAMP_OBJECTIVE,7,0,0}, {CAMP_OP_END,0,0,0,0} };
    static campaign_track_t track={0,3,0,"new_predicates"};
    const float player[3]={50,50,50};
    campaign_t c;
    int fired;
    fixture(&c);
    predicates[0]=predicate;predicates[1]=(campaign_predicate_t){CAMP_P_CONST,0,value};predicates[2]=(campaign_predicate_t){(uint32_t)compare,0,0};
    c.predicates=predicates;c.predicate_count=3;
    c.instructions=instructions;c.instruction_count=3;
    c.tracks=&track;c.track_count=1;c.state.pc[0]=0;
    setup(&c);
    campaign_update(&c,0,player);
    fired=campaign_event(&c)!=NULL;
    campaign_free(&c);
    return fired;
}

static void test_a30_predicates(void) {
    /* devices.c:824 device_group_get_value */
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_GROUP,3,0},CAMP_P_GT,0.4f,setup_group));
    CHECK(!new_predicate_fires((campaign_predicate_t){CAMP_P_GROUP,3,0},CAMP_P_GT,0.5f,setup_group));
    CHECK(!new_predicate_fires((campaign_predicate_t){CAMP_P_GROUP,3,0},CAMP_P_GT,0.0f,setup_none));   /* never published: 0, as the old table constant */
    /* game.c:538 / :590, published as the inverse so that an unset field is safe */
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_SAFE_SAVE,0,0},CAMP_P_EQ,1.0f,setup_none));
    CHECK(!new_predicate_fires((campaign_predicate_t){CAMP_P_SAFE_SAVE,0,0},CAMP_P_EQ,1.0f,setup_unsafe_save));
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_SAFE_SPEAK,0,0},CAMP_P_EQ,1.0f,setup_unsafe_save));   /* the two are independent */
    CHECK(!new_predicate_fires((campaign_predicate_t){CAMP_P_SAFE_SPEAK,0,0},CAMP_P_EQ,1.0f,setup_unsafe_speak));
    /* ai_script.c:2026: living over the units ever placed; 0 when none was placed */
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_LIVING_FRACTION,1u,0},CAMP_P_GT,0.6f,setup_two_of_three));
    CHECK(!new_predicate_fires((campaign_predicate_t){CAMP_P_LIVING_FRACTION,1u,0},CAMP_P_GT,0.7f,setup_two_of_three));
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_LIVING_FRACTION,1u,0},CAMP_P_EQ,0.0f,setup_none));      /* nothing placed */
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_LIVING_FRACTION,1u,0},CAMP_P_EQ,0.0f,setup_erased_but_counted));
    /* ai_script.c:4656 current_count - current_swarm_count: two living, one of them an infection form */
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_NONSWARM,1u,0},CAMP_P_EQ,2.0f,setup_two_of_three));
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_NONSWARM,1u,0},CAMP_P_EQ,1.0f,setup_two_of_three_swarm));
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_LIVING,1u,0},CAMP_P_EQ,2.0f,setup_two_of_three_swarm));   /* ai_living_count still counts it */
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_CAMERA_TIME,0,0},CAMP_P_EQ,0.0f,setup_none));          /* camera_time: nothing published, 0 */
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_CAMERA_TIME,0,0},CAMP_P_EQ,100.0f,setup_camera_100));  /* the ticks left, a whole number as scripted_camera_time returns a short */
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_CAMERA_TIME,0,0},CAMP_P_EQ,0.0f,setup_camera_negative));
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_GAME_TIME,0,0},CAMP_P_GT,99.0f,setup_ticks));
    CHECK(!new_predicate_fires((campaign_predicate_t){CAMP_P_GAME_TIME,0,0},CAMP_P_GT,100.0f,setup_ticks));
}

#define WPN_PISTOL_PLUS_ONE 1   /* src/weapon.h WPN_PISTOL 0 (+1: campaign_t.player_weapon) */
#define WPN_SNIPER_PLUS_ONE 5   /* WPN_SNIPER 4 */
/* tutorial_sniper (a30): sleep_until the sniper is readied, show the help, sleep_until it is not (or night vision is off), hide it, loop. Before the predicates were real both
 * waits passed at once and the help was shown on every pass of the continuous script. unit_scripting_has_weapon_readied (unit_scripting_commands.c:274), units.c:2441 */
static void test_tutorial_sniper_help(void) {
    static campaign_predicate_t predicates[]={ {CAMP_P_WEAPON_READIED,4u,0}, {CAMP_P_WEAPON_READIED,4u,0}, {CAMP_P_NOT,0,0}, {CAMP_P_NIGHT_VISION,0,0}, {CAMP_P_OR,0,0} };
    static campaign_instruction_t code[]={ {CAMP_OP_WAIT,0,1,0,-1}, {CAMP_OP_EVENT,CAMP_OBJECTIVE,7,0,0}, {CAMP_OP_WAIT,1,4,0,-1}, {CAMP_OP_EVENT,CAMP_OBJECTIVE,8,0,0}, {CAMP_OP_JUMP,0,0,0,0} };
    static campaign_track_t track={0,5,0,"tutorial_sniper"};
    const float player[3]={50,50,50};
    campaign_t c;
    int i, shown=0, hidden=0;
    fixture(&c);
    c.predicates=predicates;c.predicate_count=5;c.instructions=code;c.instruction_count=5;c.tracks=&track;c.track_count=1;c.state.pc[0]=0;
    c.player_weapon=WPN_PISTOL_PLUS_ONE;
    for(i=0;i<20;++i) { campaign_update(&c,0,player); CHECK(!campaign_event(&c)); }   /* a pistol: no help */
    c.player_weapon=WPN_SNIPER_PLUS_ONE;
    for(i=0;i<20;++i) {   /* readied: the help shows ONCE (the event stays pending until acknowledged, then the script waits for the sniper to go away) */
        const campaign_event_t *e;
        campaign_update(&c,0,player);
        e=campaign_event(&c);
        if(e) { CHECK(e->arg==7); ++shown; CHECK(campaign_ack(&c,e->id)==0); }
    }
    CHECK(shown==1);
    c.player_weapon=WPN_PISTOL_PLUS_ONE;   /* put away: hidden once, no re-show */
    for(i=0;i<20;++i) {
        const campaign_event_t *e;
        campaign_update(&c,0,player);
        e=campaign_event(&c);
        if(e) { CHECK(e->arg==8); ++hidden; CHECK(campaign_ack(&c,e->id)==0); }
    }
    CHECK(hidden==1);
    c.player_weapon=WPN_SNIPER_PLUS_ONE;   /* drawn again: the next pass shows it once more */
    campaign_update(&c,0,player);
    CHECK(campaign_event(&c) && campaign_event(&c)->arg==7);
    campaign_ack(&c,campaign_event(&c)->id);
    campaign_update(&c,0,player);
    CHECK(!campaign_event(&c));
    c.night_vision=1;                      /* the player zoomed (Y): the help is hidden by the second wait's `or`, while the sniper is still readied */
    campaign_update(&c,0,player);
    CHECK(campaign_event(&c) && campaign_event(&c)->arg==8);
    campaign_free(&c);
}

static void setup_sniper(campaign_t *c) { c->player_weapon=WPN_SNIPER_PLUS_ONE; }
static void setup_pistol(campaign_t *c) { c->player_weapon=WPN_PISTOL_PLUS_ONE; }
static void setup_night_vision(campaign_t *c) { c->night_vision=1; }

static void test_weapon_readied_and_night_vision(void) {
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_WEAPON_READIED,4u,0},CAMP_P_EQ,1.0f,setup_sniper));
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_WEAPON_READIED,4u,0},CAMP_P_EQ,0.0f,setup_pistol));
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_WEAPON_READIED,0u,0},CAMP_P_EQ,1.0f,setup_pistol));   /* kind 0 is a real weapon: published +1 */
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_WEAPON_READIED,0u,0},CAMP_P_EQ,0.0f,setup_none));     /* never published: none readied */
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_NIGHT_VISION,0,0},CAMP_P_EQ,0.0f,setup_none));
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_NIGHT_VISION,0,0},CAMP_P_EQ,1.0f,setup_night_vision));
}

/* Work item J2a: ai_status (ai_script.c:2988 ai_scripting_status), the level's answer behind campaign_t.ai_status */
static int fake_ai_status(void *user,uint32_t ref) { (void)user;return ref==0x80000007u ? 6 : ref==0x80000008u ? 3 : 0; }
static void setup_ai_status(campaign_t *c) { c->ai_status=fake_ai_status; }
static void test_ai_status_predicate(void) {
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_AI_STATUS,0x80000007u,0},CAMP_P_EQ,6.0f,setup_ai_status));      /* the wait for status 6 (mission_gravity_room) ends when the level says 6 */
    CHECK(!new_predicate_fires((campaign_predicate_t){CAMP_P_AI_STATUS,0x80000008u,0},CAMP_P_EQ,6.0f,setup_ai_status));
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_AI_STATUS,0x80000008u,0},CAMP_P_LT,4.0f,setup_ai_status));      /* dialog_muster_clear: (< (ai_status x) 4) */
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_AI_STATUS,0x80000009u,0},CAMP_P_EQ,0.0f,setup_ai_status));      /* no living unit: 0 */
    CHECK(new_predicate_fires((campaign_predicate_t){CAMP_P_AI_STATUS,0x80000007u,0},CAMP_P_EQ,0.0f,setup_none));           /* no AI (callback NULL): status 0, the wait for 6 does not end */
    CHECK(!new_predicate_fires((campaign_predicate_t){CAMP_P_AI_STATUS,0x80000007u,0},CAMP_P_EQ,6.0f,setup_none));
}

/* Work item J2a: a script's switch_bsp (OpenCE hs.c:15105 scenario_switch_structure_bsp_evaluate -> scenario.c:1056 scenario_switch_structure_bsp): a switch to the BSP that is loaded does nothing and
 * the track goes on at once; another BSP is one event that the level answers by loading it (campaign_ack sets state.bsp and the transition latch, so the switch volume the player stands in does not
 * switch back). OpenCE moves nobody (the objects keep their positions, the script's next object_teleport places the player); the campaign neither reads nor writes a position for it. */
static void test_script_switch_bsp(void) {
    static campaign_instruction_t code[]={ {CAMP_OP_EVENT,CAMP_BSP,0,0,0}, {CAMP_OP_EVENT,CAMP_BSP,1,0,0}, {CAMP_OP_EVENT,CAMP_OBJECTIVE,7,0,0}, {CAMP_OP_END,0,0,0,0} };
    static campaign_track_t track={0,4,0,"script_switch"};
    const float player[3]={50,50,50};
    campaign_t c;
    const campaign_event_t *event;
    fixture(&c);
    c.instructions=code;c.instruction_count=4;c.tracks=&track;c.track_count=1;c.state.pc[0]=0;
    CHECK(c.state.bsp==0);
    campaign_update(&c,0,player);
    event=campaign_event(&c);
    CHECK(event && event->type==CAMP_BSP && event->arg==1 && c.state.bsp==0);            /* the switch to BSP 0 (loaded) passed without an event */
    CHECK(campaign_ack(&c,event->id)==0 && c.state.bsp==1 && c.state.transition_latch);
    campaign_update(&c,0,player);
    event=campaign_event(&c);
    CHECK(event && event->type==CAMP_OBJECTIVE && event->arg==7);                         /* the script goes on after the load */
    CHECK(campaign_ack(&c,event->id)==0);
    campaign_update(&c,0,player);
    CHECK(c.state.bsp==1 && !campaign_event(&c));
    campaign_free(&c);
    {                                                                                    /* a BSP index past the table is refused when the package loads */
        static campaign_track_t one[1]={{0,2,0,"p"}};
        static campaign_instruction_t bad[2]={ {CAMP_OP_EVENT,CAMP_BSP,CAMPAIGN_MAX_BSPS,0,0}, {CAMP_OP_END,0,0,0,0} };
        campaign_t d={0};
        CHECK(load_package(&d,one,1,bad,2,NULL,0)==-1);campaign_free(&d);
        bad[0].b=CAMPAIGN_MAX_BSPS-1u;
        CHECK(load_package(&d,one,1,bad,2,NULL,0)==0);campaign_free(&d);
    }
}

static void test_a30_predicates_are_validated(void) {
    static campaign_track_t one[1]={{0,3,0,"p"}};
    static campaign_instruction_t code[3]={ {CAMP_OP_WAIT,0,1,0,-1}, {CAMP_OP_EVENT,CAMP_OBJECTIVE,1,0,0}, {CAMP_OP_END,0,0,0,0} };
    campaign_predicate_t p[1];
    campaign_t c={0};
    p[0]=(campaign_predicate_t){CAMP_P_GAME_TIME,0,0};
    CHECK(load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_SAFE_SPEAK,0,0};
    CHECK(load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_REVERTED,0,0};                  /* work item F: game_reverted */
    CHECK(load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_AI_STATUS,0x80000001u,0};      /* work item J2a: ai_status of squad 0 of encounter 1 */
    CHECK(load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_NONSWARM,0x80000001u,0};       /* c40 / d20: ai_nonswarm_count */
    CHECK(load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_DIV,0,0};                       /* c40 / d20: `/` */
    CHECK(load_package(&c,one,1,code,3,p,1)==-1);campaign_free(&c);   /* binary: one operand on the stack is malformed */
    p[0]=(campaign_predicate_t){CAMP_P_HUD_TIMER,0,0};                 /* d40: hud_get_timer_ticks */
    CHECK(CAMP_P_HUD_TIMER==CAMP_P_DIV+1 && load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_OBJ_HEALTH,0,0};                 /* unit_get_health of a named object (a50 game_lost_script); arg 0 names nothing in this fixture but the bound alone lets it load */
    CHECK(CAMP_P_OBJ_HEALTH==CAMP_P_HUD_TIMER+1 && load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_PLAYER_HEALTH,0,0};              /* unit_get_health of the player */
    CHECK(CAMP_P_PLAYER_HEALTH==CAMP_P_OBJ_HEALTH+1 && load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_DEVICE_POWER,12,0};              /* d40 enc5_1: device_get_power of the manifold controls */
    CHECK(CAMP_P_DEVICE_POWER==CAMP_P_NONSWARM+5 && load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_ALLEGIANCE_BROKEN,1,0};          /* ai_allegiance_broken of the player: arg 0 the humans, 1 the sentinels */
    CHECK(CAMP_P_ALLEGIANCE_BROKEN==CAMP_P_DEVICE_POWER+1 && load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_CONV_VARIANT,3u|1u<<8|3u<<16,0};  /* a conversation participant's variant: conversation 3, participant 1, 3 candidates */
    CHECK(CAMP_P_CONV_VARIANT==CAMP_P_ALLEGIANCE_BROKEN+1 && CAMP_P_CONV_HOLD==CAMP_P_CONV_VARIANT+1 && CAMP_P_RANDOM_PICK==CAMP_P_CONV_HOLD+1 && CAMP_P_JUMP_TABLE==CAMP_P_RANDOM_PICK+1 && CAMP_P_JUMP_TABLE==CAMP_P_LAST && load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_CONV_HOLD,3,0};                  /* F26: a conversation the level holds */
    CHECK(load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_CONV_HOLD,CAMPAIGN_MAX_CONVERSATIONS+5,0};   /* a line hold of conversation 5 */
    CHECK(load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_CONV_HOLD,2*CAMPAIGN_MAX_CONVERSATIONS,0};   /* beyond the hold table */
    CHECK(load_package(&c,one,1,code,3,p,1)==-1);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_CONV_VARIANT,3u|1u<<8|7u<<16,0};  /* more candidates than the six variants */
    CHECK(load_package(&c,one,1,code,3,p,1)==-1);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_ALLEGIANCE_BROKEN,2,0};          /* a third pair does not exist */
    CHECK(load_package(&c,one,1,code,3,p,1)==-1);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_DEVICE_POWER,CAMPAIGN_MAX_OBJECTS,0};   /* an object name beyond the table */
    CHECK(load_package(&c,one,1,code,3,p,1)==-1);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_LAST+1,0,0};                     /* an op past the table */
    CHECK(load_package(&c,one,1,code,3,p,1)==-1);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_VEH_GOING,12,0};                /* work item E: ai_going_to_vehicle of object 12 */
    CHECK(load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_VEH_GOING,CAMPAIGN_MAX_OBJECTS,0};   /* an object name beyond the table */
    CHECK(load_package(&c,one,1,code,3,p,1)==-1);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_VEH_REC_TIME,12,0};              /* recording_time of object 12 */
    CHECK(load_package(&c,one,1,code,3,p,1)==0);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_VEH_REC_TIME,CAMPAIGN_MAX_OBJECTS,0};   /* an object name beyond the table */
    CHECK(load_package(&c,one,1,code,3,p,1)==-1);campaign_free(&c);
    p[0]=(campaign_predicate_t){CAMP_P_GROUP,0,0};                  /* the package has no device group 0 */
    CHECK(load_package(&c,one,1,code,3,p,1)==-1);campaign_free(&c);
}

/* a50's game_lost_script (lead's ruling 2026-10-29, Dreamcast departure, convert_campaign.py unit_get_health's UNPLACED_ALIVE case): a sleep_until gating on a named biped's
 * health must not pass while the biped is not yet placed (object_health returns -1, and a bare `(<= health 0)` would read -1 <= 0 as true). The compiler's guard for a50's
 * captain_keyes substitutes `(1 - (health >= 0)) * 1000000 + health`, RPN: const 1; obj_health; const 0; >=; -; const 1000000; *; obj_health; +; (then the wait's own const 0; <=).
 * This mirrors exactly what convert_campaign.py emits (verified against a real compile there, 2026-10-29). Checks the real campaign.c evaluate() / campaign_update(), not a
 * hand-written reimplementation. */
/* #95 (her b21 c10 run: bridge_c flickered every 15-20 ticks): random_range a b (CAMP_P_RANDOM_INT, hs_library_external.c) is an integer a <= n < b. The track samples
 * `(random_range 15 75)` and a10's `(* 30 (random_range 5 9))` into globals 0 / 1 once a tick (DELAY 1 tick, JUMP back). */
static void test_random_int(void) {
    static campaign_track_t one[1]={{0,5,0,"r"}};
    static campaign_instruction_t code[5]={ {CAMP_OP_SET,0,0,3,0}, {CAMP_OP_SET,1,3,5,0}, {CAMP_OP_DELAY,8,1,0,0}, {CAMP_OP_JUMP,0,0,0,0}, {CAMP_OP_END,0,0,0,0} };
    static const campaign_predicate_t p[9]={
        {CAMP_P_CONST,0,15.0f}, {CAMP_P_CONST,0,75.0f}, {CAMP_P_RANDOM_INT,0,0},
        {CAMP_P_CONST,0,30.0f}, {CAMP_P_CONST,0,5.0f}, {CAMP_P_CONST,0,9.0f}, {CAMP_P_RANDOM_INT,0,0}, {CAMP_P_MUL,0,0},
        {CAMP_P_CONST,0,1.0f},
    };
    campaign_t c={0};
    unsigned seen_lo=0,seen_hi=0,under45=0,bad=0,n,hit[4]={0};
    CHECK(load_package(&c,one,1,code,5,p,9)==0);
    campaign_start(&c,1);
    for (n=0;n<600;++n) {
        campaign_update(&c,1.0f/30.0f,(const float[3]){0,0,0});
        const float r=c.state.globals[0],m=c.state.globals[1];
        if (r!=(float)(int)r || r<15.0f || r>=75.0f) bad++;
        seen_lo|=r<=17.0f; seen_hi|=r>=72.0f; under45+=r<45.0f;
        if (m!=150.0f && m!=180.0f && m!=210.0f && m!=240.0f) bad++; else hit[(unsigned)(m/30.0f)-5u]++;
    }
    CHECK(bad==0);
    CHECK(seen_lo && seen_hi);   /* the whole range, not the low bound every time */
    CHECK(under45>200 && under45<400);   /* about half of 600 below the mean */
    CHECK(hit[0] && hit[1] && hit[2] && hit[3]);
    campaign_free(&c);
}

/* #359: begin_random (hs_runtime.c:2368-2423). CAMP_P_RANDOM_PICK draws seed_random_range(0, n) on every entry, the one that finds every child run too, runs the first
 * child not yet run at (draw + index) % n and keeps the site's run mask in the snapshot; a bad site or child count is refused at load. */
static void test_begin_random_pick(void) {
    static campaign_track_t one[1]={{0,7,0,"b"}};
    static campaign_instruction_t code[7]={ {CAMP_OP_SET,0,0,1,0}, {CAMP_OP_SET,1,1,1,0}, {CAMP_OP_SET,2,1,1,0}, {CAMP_OP_SET,3,1,1,0}, {CAMP_OP_SET,4,1,1,0},
                                            {CAMP_OP_SET,5,2,1,0}, {CAMP_OP_END,0,0,0,0} };
    static const campaign_predicate_t p[3]={ {CAMP_P_RANDOM_PICK,6,4.0f}, {CAMP_P_RANDOM_PICK,6,4.0f}, {CAMP_P_RANDOM_PICK,63,16.0f} };
    static const campaign_predicate_t bad_site[1]={ {CAMP_P_RANDOM_PICK,64,4.0f} }, bad_n[1]={ {CAMP_P_RANDOM_PICK,0,17.0f} };
    static campaign_instruction_t one_set[2]={ {CAMP_OP_SET,0,0,1,0}, {CAMP_OP_END,0,0,0,0} };
    static campaign_track_t two[1]={{0,2,0,"x"}};
    campaign_t c={0};
    unsigned i,k,mask=0,seen=0;
    CHECK(load_package(&c,one,1,code,7,p,3)==0);
    campaign_start(&c,1);
    uint32_t seed=c.state.random_seed;
    campaign_update(&c,1.0f/30.0f,(const float[3]){0,0,0});
    for (i=0;i<5;++i) {
        seed=seed*1664525u+1013904223u;
        const unsigned draw=4u*(seed>>16)>>16;
        unsigned want=4;
        for (k=0;k<4;++k) if (!(mask>>((draw+k)%4u)&1u)) { want=(draw+k)%4u; mask|=1u<<want; break; }
        CHECK(c.state.globals[i]==(float)want);
        if (want<4) seen|=1u<<want;
    }
    CHECK(seen==15u && c.state.random_mask[6]==0);   /* each child once, then the done entry clears the mask */
    CHECK(c.state.globals[5]>=0.0f && c.state.globals[5]<16.0f && c.state.random_mask[63]==(uint16_t)(1u<<(unsigned)c.state.globals[5]));
    seed=seed*1664525u+1013904223u;
    CHECK(c.state.random_seed==seed);   /* six draws, no more */
    campaign_free(&c);
    campaign_t d={0};
    CHECK(load_package(&d,two,1,one_set,2,bad_site,1)!=0);
    campaign_free(&d);
    campaign_t e={0};
    CHECK(load_package(&e,two,1,one_set,2,bad_n,1)!=0);
    campaign_free(&e);
    /* CAMP_OP_SWITCH, as convert_campaign.py emits a site: pick, the n + 1 targets two a CAMP_P_JUMP_TABLE row, each child sets its global then picks again, the pick n leaves */
    static campaign_track_t sw[1]={{0,7,0,"s"}};
    static campaign_instruction_t swc[7]={ {CAMP_OP_SWITCH,0,1,3,1}, {CAMP_OP_SET,0,2,1,0}, {CAMP_OP_SWITCH,1,1,3,0}, {CAMP_OP_SET,1,2,1,0}, {CAMP_OP_SWITCH,1,1,3,0},
                                           {CAMP_OP_SET,2,2,1,0}, {CAMP_OP_END,0,0,0,0} };
    static campaign_predicate_t swp[5]={ {CAMP_P_RANDOM_PICK,0,2.0f}, {CAMP_P_RANDOM_PICK,0,2.0f}, {CAMP_P_CONST,0,1.0f},
                                         {CAMP_P_JUMP_TABLE,1u|3u<<16,0}, {CAMP_P_JUMP_TABLE,5u,0} };
    campaign_t f={0};
    CHECK(load_package(&f,sw,1,swc,7,swp,5)==0);
    campaign_start(&f,1);
    f.state.random_mask[0]=3u;   /* the first entry (value 1) clears what an earlier pass left */
    campaign_update(&f,1.0f/30.0f,(const float[3]){0,0,0});
    CHECK(f.state.globals[0]==1.0f && f.state.globals[1]==1.0f && f.state.globals[2]==1.0f && f.state.random_mask[0]==0);   /* both children ran, then the way out */
    campaign_free(&f);
    swp[4].arg=7u;   /* a target past the track's end */
    campaign_t g={0};
    CHECK(load_package(&g,sw,1,swc,7,swp,5)!=0);
    campaign_free(&g);
    swp[4].arg=5u; swc[0].c=4;   /* the table runs past the predicates (needs rows 4 and 5) */
    campaign_t h={0};
    CHECK(load_package(&h,sw,1,swc,7,swp,5)!=0);
    campaign_free(&h);
    swc[0].c=2;   /* a table row that is not CAMP_P_JUMP_TABLE */
    campaign_t i2={0};
    CHECK(load_package(&i2,sw,1,swc,7,swp,5)!=0);
    campaign_free(&i2);
    swc[0].c=3; swc[0].a=2;   /* a switch on anything but a pick */
    campaign_t j2={0};
    CHECK(load_package(&j2,sw,1,swc,7,swp,5)!=0);
    campaign_free(&j2);
    swc[0].a=0;
    swc[0].value=2.0f;   /* a first-entry flag that is not 0 or 1 */
    campaign_t k2={0};
    CHECK(load_package(&k2,sw,1,swc,7,swp,5)!=0);
    campaign_free(&k2);
    swc[0].value=1.0f;
    /* the seed (#359): OpenCE's 0xDEADBEEF at a new map, and a restore keeps drawing on from the live seed (random_math_globals is not game state); the run masks revert */
    campaign_t r={0};
    campaign_snapshot_t *snap=calloc(1,sizeof(*snap));
    CHECK(load_package(&r,sw,1,swc,7,swp,5)==0 && snap);
    campaign_start(&r,1);
    CHECK(r.state.random_seed==0xDEADBEEFu);
    r.state.random_mask[0]=1u;
    campaign_save(&r,snap);
    r.state.random_seed=12345u; r.state.random_mask[0]=3u;
    CHECK(campaign_restore(&r,snap)==0 && r.state.random_seed==12345u && r.state.random_mask[0]==1u);
    free(snap);
    campaign_free(&r);
}

static void test_unplaced_biped_health_guard(void) {
    static campaign_track_t one[1]={{0,3,0,"n"}};
    static campaign_instruction_t code[3]={ {CAMP_OP_WAIT,0,11,0,-1}, {CAMP_OP_EVENT,CAMP_LOST,0,0,0}, {CAMP_OP_END,0,0,0,0} };
    static const campaign_predicate_t guarded[11]={
        {CAMP_P_CONST,0,1.0f}, {CAMP_P_OBJ_HEALTH,13,0}, {CAMP_P_CONST,0,0.0f}, {CAMP_P_GE,0,0},
        {CAMP_P_SUB,0,0}, {CAMP_P_CONST,0,1000000.0f}, {CAMP_P_MUL,0,0}, {CAMP_P_OBJ_HEALTH,13,0}, {CAMP_P_ADD,0,0},
        {CAMP_P_CONST,0,0.0f}, {CAMP_P_LE,0,0},
    };
    static campaign_spawn_t spawns[1];
    campaign_t c={0};
    memset(spawns,0,sizeof(spawns));
    spawns[0].id=0;spawns[0].encounter=0;spawns[0].squad=0;spawns[0].platoon=0;
    /* F35: the marine leader bits sit above the name (bits 18-19) and are not part of it */
    CHECK(campaign_spawn_leader_variant(0u,5u)==0u && campaign_spawn_leader_variant(1u<<CAMPAIGN_SPAWN_LEADER_SHIFT,5u)==100u && campaign_spawn_leader_variant(2u<<CAMPAIGN_SPAWN_LEADER_SHIFT,5u)==101u);
    CHECK(campaign_spawn_leader_variant(3u<<CAMPAIGN_SPAWN_LEADER_SHIFT,3u)==100u && campaign_spawn_leader_variant(3u<<CAMPAIGN_SPAWN_LEADER_SHIFT,4u)==101u && campaign_spawn_leader_variant(3u<<CAMPAIGN_SPAWN_LEADER_SHIFT,5u)==102u);
    CHECK((CAMPAIGN_SPAWN_NAMED_MASK&CAMPAIGN_SPAWN_LEADER_MASK)==0u && (CAMPAIGN_SPAWN_NAMED_MASK|CAMPAIGN_SPAWN_LEADER_MASK|CAMPAIGN_SPAWN_SKIP_MASK|CAMPAIGN_SPAWN_LOD_MASK|CAMPAIGN_SPAWN_DISABLED)==(CAMPAIGN_SPAWN_NAMED_MASK^CAMPAIGN_SPAWN_LEADER_MASK^CAMPAIGN_SPAWN_SKIP_MASK^CAMPAIGN_SPAWN_LOD_MASK^CAMPAIGN_SPAWN_DISABLED));   /* no two overlap */
    spawns[0].flags=(13u+1u)<<CAMPAIGN_SPAWN_NAMED_SHIFT;   /* object name index 13 (a stand-in for captain_keyes' real index 49: the guard reads the name, not its value) */
    package_spawns=spawns;package_spawn_count=1;
    /* not placed: spawn_active clear (object_create has not run). campaign_named_spawn finds the row (it exists in the table), object_health returns -1 because it is inactive
     * (campaign.c object_health: `if (!bit_get(spawn_active,row)) return -1.0f`). The guarded expression must read this as NOT <= 0: the wait must not pass, no CAMP_LOST event. */
    CHECK(load_package(&c,one,1,code,3,guarded,11)==0);
    campaign_start(&c,1);
    CHECK(campaign_named_spawn(&c,13)==0);
    CHECK(!(c.state.spawn_active[0]&1u));   /* not placed yet, as the test means it */
    campaign_update(&c,0,(const float[3]){0,0,0});
    CHECK(!campaign_event(&c));   /* the wait did not pass: no lost event while captain_keyes has no spawn row active */
    /* placed and alive: the wait still must not pass (a live reading > 0 is never <= 0). */
    c.state.spawn_active[0]|=1u;c.state.spawn_body_vitality[0]=0.6f;
    campaign_update(&c,0,(const float[3]){0,0,0});
    CHECK(!campaign_event(&c));
    /* placed and dead: object_health returns exactly 0.0 (campaign.c: `bit_get(spawn_dead,row) ? 0.0f : ...`). The guard must not mask a real death: the wait passes. */
    c.state.spawn_dead[0]|=1u;c.state.spawn_body_vitality[0]=0.0f;
    campaign_update(&c,0,(const float[3]){0,0,0});
    CHECK(campaign_event(&c) && campaign_event(&c)->type==CAMP_LOST);
    campaign_free(&c);
    package_spawns=NULL;package_spawn_count=0;
}

/* d40 enc5_1 (device_get_power, 2026-10-30): `(sleep_until (= (device_get_power control) 1))` passes when the level writes the control's power back into state.door_power
 * (level.c, every frame from devices.dev[i].power), and not before; the predicate is campaign.c's CAMP_P_DEVICE_POWER. */
static void test_device_power_predicate(void) {
    static campaign_track_t one[1]={{0,3,0,"n"}};
    static campaign_instruction_t code[3]={ {CAMP_OP_WAIT,0,3,0,-1}, {CAMP_OP_EVENT,CAMP_LOST,0,0,0}, {CAMP_OP_END,0,0,0,0} };
    static const campaign_predicate_t power_is_one[3]={ {CAMP_P_DEVICE_POWER,12,0}, {CAMP_P_CONST,0,1.0f}, {CAMP_P_EQ,0,0} };
    campaign_t c={0};
    CHECK(load_package(&c,one,1,code,3,power_is_one,3)==0);
    campaign_start(&c,1);
    c.state.door_power[12]=0.0f;
    campaign_update(&c,0,(const float[3]){0,0,0});
    CHECK(!campaign_event(&c));                                              /* the control is unpowered: the wait holds */
    c.state.door_power[12]=1.0f;
    campaign_update(&c,0,(const float[3]){0,0,0});
    CHECK(campaign_event(&c) && campaign_event(&c)->type==CAMP_LOST);       /* powered: it passes */
    campaign_free(&c);
}

/* ---- Vehicles spec P-A4: the a30 package in the runtime. A host driver (no collision, no renderer, no AI) walks the first volumes of the mission. ----
 * The backend is simulate_frame: hostile units die once placed, doors reach their desired position at once. a30 specifics: the bridge control
 * (device_control `bridge_control`, position group 1) is a real device in the port (doors spec F1: src/devices.c device_control_*, the action key in
 * level.c control_offer_update / control_player_touch). This driver links neither devices.c nor the player, so it stands in for the press by writing
 * group 1 itself when the route reaches the control; tests/control_route_test.c runs the real chain (the built package's control row, controls.bin, the
 * examine, the touch, the group, the bridge machine following it) and tests/bridge_test.c the bridge's collision. Vehicles are skipped, so every vehicle
 * wait proceeds by the D1 rule. */
static unsigned a30_track(const campaign_t *c,const char *name) {
    for(unsigned i=0;i<c->track_count;++i) if(!strncmp(c->tracks[i].name,name,32)) return i;
    return CAMPAIGN_NONE;
}
static int a30_dormant(const campaign_t *c,const char *name) {
    unsigned t=a30_track(c,name);
    return t!=CAMPAIGN_NONE && (c->state.dormant[t>>5]>>(t&31)&1u);
}
static unsigned a30_placed(const campaign_t *c,unsigned encounter) {
    unsigned n=0;
    for(uint32_t i=0;i<c->spawn_count;++i) n+=c->spawns[i].encounter==encounter && campaign_spawn_placed(c,i);
    return n;
}
static void a30_visit(campaign_t *c,const char *volume,unsigned frames,unsigned movies[3],unsigned *checkpoints) {
    float far[3]={10000,10000,10000},pos[3];
    simulate_frame(c,far,0,movies,checkpoints);   /* clear the BSP switch overlap latch */
    CHECK(named_volume(c,volume,pos));
    pos[2]+=0.1f;
    for(unsigned f=0;f<frames && c->state.status!=CAMP_FINISHED;++f) { ++sim_frames;simulate_frame(c,pos,.25f,movies,checkpoints); }
}

/* the level's vehicle table stood in by one jeep (object name 12) whose driver seat the test fills */
static int fake_seat_driver, fake_vehicle_exists;
static const campaign_t *fake_c;
static float fake_vehicle_point[3];
static int fake_rec_ticks;   /* CAMP_VQ_REC_TIME of the fake jeep (P-C2) */
static int fake_vehicle_query(void *user,uint32_t kind,uint32_t name,uint32_t code,float point[3]) {
    (void)user;
    if(name!=12 || !fake_vehicle_exists || (fake_c && !campaign_object_alive(fake_c,12,0))) return 0;                      /* the jeep is object name 12 in a30 */
    if(kind==CAMP_VQ_REC_TIME) return fake_rec_ticks;
    if(kind==CAMP_VQ_SEAT_TEST) return fake_seat_driver && (code&0xffffu)==campaign_label_hash("w-driver") && (code>>16)==0;
    memcpy(point,fake_vehicle_point,sizeof(float[3]));
    return 1;
}
/* P-B5: the cave section is driven. objective_cave waits for the player to sit in the jeep's w-driver seat (vehicle_test_seat_list, exact label), which used to
 * pass by the skip constant; save_cave_entrance frees the riders of the jeep when the player drives into the cave. The level's vehicle table is a fake jeep here
 * (the real table is tested in vehicle_test.c and tests/test_vehicle_scripts.py); this proves the compiled package asks for the right seat and goes on only when it is taken. */
static int instruction_waits_on(const campaign_t *c,unsigned track,uint32_t predicate_op) {
    const campaign_instruction_t *in=c->instructions+c->state.pc[track];
    int found=0;
    if(in->op!=CAMP_OP_WAIT) return 0;
    for(uint32_t k=0;k<in->b;++k) found|=c->predicates[in->a+k].op==predicate_op;
    return found;
}
static void test_a30_cave_drive(campaign_t *c,unsigned movies[3],unsigned *checkpoints) {
    const unsigned t=a30_track(c,"objective_cave");
    float pos[3];
    CHECK(t!=CAMPAIGN_NONE && !a30_dormant(c,"objective_cave"));
    if(t==CAMPAIGN_NONE) return;
    fake_c=c;fake_seat_driver=0;fake_vehicle_exists=0;
    c->vehicle_query=fake_vehicle_query;
    CHECK(named_volume(c,"cave_entrance",pos));
    memcpy(fake_vehicle_point,pos,sizeof(fake_vehicle_point));
    CHECK(campaign_object_alive(c,12,0));                                  /* mission_first created the jeep (object_create @jeep) */
    fake_vehicle_exists=1;
    a30_visit(c,"cave_entrance",120,movies,checkpoints);
    CHECK(instruction_waits_on(c,t,CAMP_P_VEH_SEAT_TEST));                 /* after its first wait and the "get in the jeep" line it sits on the seat test */
    {
        const uint32_t pc=c->state.pc[t];
        a30_visit(c,"cave_entrance",300,movies,checkpoints);
        CHECK(c->state.pc[t]==pc && instruction_waits_on(c,t,CAMP_P_VEH_SEAT_TEST));   /* nobody drives: it holds (the skip constant used to let it pass) */
        fake_seat_driver=1;                                                 /* the player sits in the w-driver seat */
        a30_visit(c,"cave_entrance",30,movies,checkpoints);
        CHECK(c->state.pc[t]>pc);                                           /* it went on */
    }
    CHECK(seen_vehicle_ops[CAMP_VEH_FREE_RIDERS]>=1);                       /* save_cave_entrance (cave_driving): ai_free_units (vehicle_riders @jeep), then game_save */
    fake_seat_driver=0;fake_vehicle_exists=0;c->vehicle_query=NULL;
}

static void test_a30_route(campaign_t *c) {
    unsigned movies[3]={0},checkpoints=0;
    const campaign_point_t *start;
    float pos[3];
    campaign_start(c,2);
    c->cl_status=fake_cl_status;
    memset(seen_events,0,sizeof(seen_events));
    start=campaign_start_point(c,0);
    CHECK(start!=NULL);
    if(!start) return;
    memcpy(pos,start->pos,12);
    CHECK(c->track_count==142 && c->spawn_count==230 && c->group_count==2);   /* save_cave_bridge is woken by the cave bridge scene since C3 */
    simulate_frame(c,pos,0,movies,&checkpoints);
    /* P-C5 (F3): mission_a30 starts with cutscene_intro, 635 ticks of fades, camera points and sleeps (the camera_time waits are 0 here); the player stands in lz_lifeboat meanwhile */
    for(unsigned f=0;f<700;++f) { ++sim_frames;simulate_frame(c,pos,1.0f/30.0f,movies,&checkpoints); }
    CHECK(c->state.bsp==0 && c->state.status==CAMP_PLAYING && !c->error[0]);
    CHECK(movies[0]==0 && seen_events[CAMP_MOVIE]==0);                   /* a30 has no movie replacement (D3b) */
    CHECK(a30_dormant(c,"mission_first") && a30_dormant(c,"mission_cave") && a30_dormant(c,"mission_cliff"));   /* woken by mission_a30 once the player left the lifeboat */
    a30_visit(c,"lz_bridge",120,movies,&checkpoints);                    /* out of lz_lifeboat: mission_a30 goes on */
    CHECK(!a30_dormant(c,"mission_first") && !a30_dormant(c,"mission_cave") && !a30_dormant(c,"mission_lz"));
    CHECK(a30_dormant(c,"mission_cliff") && a30_placed(c,0)==0);          /* cliff waits for the cave exit; nothing placed before first_arrival */
    a30_visit(c,"first_arrival",240,movies,&checkpoints);
    CHECK(a30_placed(c,0)==6 && !a30_dormant(c,"mission_first_wave_1"));  /* ai_place 17:0, then wave 1 */
    CHECK(checkpoints>=2);                                                /* save_mission_start, save_first_arrival */
    a30_visit(c,"first_trigger_1",240,movies,&checkpoints);
    CHECK(a30_placed(c,1)>0);                                             /* wave 1 (no dropship: its squad is placed where it starts, P-A5) */
    if(expect_interim) {   /* the interim package: the first unload of wave 1 asks for pass_cship_flag; the host driver does not apply the order (the level's ai_land does) */
        unsigned pass=0,named=0;
        for(uint32_t i=0;i<c->point_count && i<128;++i) if(land_seen[i]) {
            const char *n=c->points[i].name;
            named+=strlen(n)>11 && !strcmp(n+strlen(n)-11,"_cship_flag");
            pass+=!strcmp(n,"pass_cship_flag");
        }
        CHECK(seen_land>=2 && pass==1 && named>=2);                       /* lz_cship (the lz_search dropship) and pass_cship (wave 1) have landed by now */
        for(uint32_t i=0;i<c->spawn_count;++i) CHECK(c->landing[i]==0);
    } else CHECK(seen_land==0);                                           /* default: no landing order is in the package */
    CHECK(checkpoints>=4);
    a30_visit(c,"first_welcome",240,movies,&checkpoints);
    a30_visit(c,"first_defend",240,movies,&checkpoints);
    a30_visit(c,"first_back_lz",240,movies,&checkpoints);
    a30_visit(c,"cave_entrance",240,movies,&checkpoints);
    a30_visit(c,"cave_floor_entrance",240,movies,&checkpoints);
    CHECK(a30_placed(c,4)>0);                                             /* mission_cave: ai_place 17:4 */
    a30_visit(c,"cave_gap",240,movies,&checkpoints);
    uint32_t cave_wait_pc=0;
    {   /* mission_cave waits for device group 1 (bridge_control_position): only the player using the bridge control sets it (OpenCE device_controls.c
         * control_toggle). Until then the wait holds: the real device_group_get does not pass by the old table constant. This used to be a deadlock pin
         * (the port had no controls); it is now the "nobody has pulled it yet" half of the chain whose other half is control_route_test. */
        unsigned t=a30_track(c,"mission_cave");
        const campaign_instruction_t *in=c->instructions+c->state.pc[t];
        int on_group=0;
        for(uint32_t k=0;in->op==CAMP_OP_WAIT && k<in->b;++k) on_group|=c->predicates[in->a+k].op==CAMP_P_GROUP && c->predicates[in->a+k].arg==1;
        CHECK(on_group);
        cave_wait_pc=c->state.pc[t];
    }
    c->group_value[1]=1.0f;                                               /* the stand-in for the player's action key on the control (level.c feeds device_group_get from devices.c each frame) */
    a30_visit(c,"cave_gap",30,movies,&checkpoints);
    CHECK(c->state.pc[a30_track(c,"mission_cave")]!=cave_wait_pc);        /* the group is above 0: the cave's last wait ended */
    a30_visit(c,"cave_floor_exit",120,movies,&checkpoints);
    CHECK(!a30_dormant(c,"save_cave_floor_exit"));
    a30_visit(c,"bsp0,1",60,movies,&checkpoints);
    CHECK(c->state.bsp==1);                                               /* the scenario's own BSP switch volume */
    a30_visit(c,"cave_floor_exit",30,movies,&checkpoints);
    CHECK(c->state.status==CAMP_PLAYING && !c->error[0]);
    a30_visit(c,"cave_exit",120,movies,&checkpoints);
    CHECK(!a30_dormant(c,"mission_cliff") && !a30_dormant(c,"mission_rubble") && !a30_dormant(c,"mission_river"));   /* mission_a30 woke the three missions */
    CHECK(seen_events[CAMP_CHECKPOINT]>=10 && seen_events[CAMP_SPAWN]>=8 && seen_events[CAMP_WAKE]>=30 && seen_events[CAMP_AI]>=80);
    if(!skip_cave_drive) test_a30_cave_drive(c,movies,&checkpoints);
    printf("a30 route: %u checkpoints, bsp %u, %u spawn events, %u wake events\n",checkpoints,c->state.bsp,seen_events[CAMP_SPAWN],seen_events[CAMP_WAKE]);
    if(failed) dump_blocked(c);
}

/* ---- Vehicles spec P-B5 (D4/D12): CAMP_P_VEH_SEAT_TEST, CAMP_P_VEH_IN_VOLUME, CAMP_VEHICLE ---- */
static void setup_vehicle_none(campaign_t *c) { fake_seat_driver=0;fake_vehicle_exists=0;c->vehicle_query=fake_vehicle_query; }
static void setup_vehicle_parked(campaign_t *c) { fake_seat_driver=0;fake_vehicle_exists=1;fake_vehicle_point[0]=fake_vehicle_point[1]=fake_vehicle_point[2]=1;c->vehicle_query=fake_vehicle_query; }
static void setup_vehicle_driven(campaign_t *c) { setup_vehicle_parked(c);fake_seat_driver=1; }
static void setup_vehicle_outside(campaign_t *c) { setup_vehicle_parked(c);fake_vehicle_point[0]=11.0f;fake_vehicle_point[1]=fake_vehicle_point[2]=1.0f; }   /* volume 1 holds x 10..12 */
static void setup_vehicle_no_callback(campaign_t *c) { (void)c; }
static void setup_rec_30(campaign_t *c) { setup_vehicle_parked(c);fake_rec_ticks=30; }
static void setup_rec_none(campaign_t *c) { setup_vehicle_parked(c);fake_rec_ticks=0; }

static void test_vehicle_predicates(void) {
    const campaign_predicate_t seat={CAMP_P_VEH_SEAT_TEST,12,(float)campaign_label_hash("w-driver")};
    const campaign_predicate_t seat_short={CAMP_P_VEH_SEAT_TEST,12,(float)campaign_label_hash("driver")};
    const campaign_predicate_t seat_gunner={CAMP_P_VEH_SEAT_TEST,12,(float)campaign_label_hash("w-gunner")};
    const campaign_predicate_t in_volume={CAMP_P_VEH_IN_VOLUME,12,0.0f*2+0};          /* volume 0, volume_test_objects */
    const campaign_predicate_t in_volume_all={CAMP_P_VEH_IN_VOLUME,12,0.0f*2+1};      /* volume 0, volume_test_objects_all */
    const campaign_predicate_t in_other={CAMP_P_VEH_IN_VOLUME,12,1.0f*2+0};           /* volume 1 */
    /* units.c unit_scripting_vehicle_test_seat_list: EXACT label (case blind), the occupant in the list */
    CHECK(new_predicate_fires(seat,CAMP_P_EQ,1.0f,setup_vehicle_driven));
    CHECK(!new_predicate_fires(seat,CAMP_P_EQ,1.0f,setup_vehicle_parked));           /* nobody in the seat */
    CHECK(!new_predicate_fires(seat,CAMP_P_EQ,1.0f,setup_vehicle_none));             /* the object does not exist: FALSE */
    CHECK(!new_predicate_fires(seat,CAMP_P_EQ,1.0f,setup_vehicle_no_callback));      /* a map without vehicles: FALSE */
    CHECK(!new_predicate_fires(seat_short,CAMP_P_EQ,1.0f,setup_vehicle_driven));     /* "driver" is not the label "w-driver" */
    CHECK(!new_predicate_fires(seat_gunner,CAMP_P_EQ,1.0f,setup_vehicle_driven));    /* the player sits in the other seat */
    /* hs_trigger_volume_test_objects: the bounding sphere centre in the volume; none: the result stays `all` */
    CHECK(new_predicate_fires(in_volume,CAMP_P_EQ,1.0f,setup_vehicle_parked));
    CHECK(!new_predicate_fires(in_volume,CAMP_P_EQ,1.0f,setup_vehicle_outside));
    CHECK(new_predicate_fires(in_other,CAMP_P_EQ,1.0f,setup_vehicle_outside));
    CHECK(!new_predicate_fires(in_volume,CAMP_P_EQ,1.0f,setup_vehicle_none));         /* volume_test_objects of nothing: FALSE */
    CHECK(new_predicate_fires(in_volume_all,CAMP_P_EQ,1.0f,setup_vehicle_none));      /* volume_test_objects_all of nothing: TRUE */
    CHECK(!new_predicate_fires(in_volume,CAMP_P_EQ,1.0f,setup_vehicle_no_callback));
    CHECK(new_predicate_fires(in_volume_all,CAMP_P_EQ,1.0f,setup_vehicle_no_callback));
    {   /* cutscene/recorded_animations.c recorded_animation_time: the ticks left, 0 when nothing plays or the object does not exist */
        const campaign_predicate_t rec={CAMP_P_VEH_REC_TIME,12,0.0f};
        CHECK(new_predicate_fires(rec,CAMP_P_EQ,30.0f,setup_rec_30));
        CHECK(!new_predicate_fires(rec,CAMP_P_EQ,0.0f,setup_rec_30));
        CHECK(new_predicate_fires(rec,CAMP_P_EQ,0.0f,setup_rec_none));
        CHECK(new_predicate_fires(rec,CAMP_P_EQ,0.0f,setup_vehicle_none));           /* no such object: 0 */
        CHECK(new_predicate_fires(rec,CAMP_P_EQ,0.0f,setup_vehicle_no_callback));    /* a map without vehicles: 0 */
    }
}

/* work item F: game_reverted (campaign_t.reverted, set by the level when a cinematic skip reverts the game), CAMP_CAMERA_SKIP, CAMP_PLAYER_DAMAGE */
static void setup_reverted(campaign_t *c) { c->reverted=1; }
static void test_skip_window_and_damage(void) {
    static campaign_track_t one[1]={{0,3,0,"s"}};
    static campaign_instruction_t code[3]={ {CAMP_OP_WAIT,0,1,0,-1}, {CAMP_OP_EVENT,CAMP_CAMERA,1,CAMP_CAMERA_SKIP,0}, {CAMP_OP_END,0,0,0,0} };
    static const campaign_predicate_t wait[1]={{CAMP_P_CONST,0,1}};
    campaign_t c={0};
    const campaign_predicate_t reverted={CAMP_P_REVERTED,0,0};
    CHECK(new_predicate_fires(reverted,CAMP_P_EQ,1.0f,setup_reverted));
    CHECK(!new_predicate_fires(reverted,CAMP_P_EQ,1.0f,setup_none));            /* a zeroed campaign has not been reverted */
    struct { uint32_t type,arg,aux; float value; int ok; } rows[]={
        { CAMP_CAMERA, 1, CAMP_CAMERA_SKIP, 0.0f, 1 }, { CAMP_CAMERA, 0, CAMP_CAMERA_SKIP, 0.0f, 1 }, { CAMP_CAMERA, 2, CAMP_CAMERA_SKIP, 0.0f, 0 },   /* the window opens or closes */
        { CAMP_CAMERA, 0, CAMP_CAMERA_NEAR_CLIP, 0.0f, 1 }, { CAMP_CAMERA, 0, CAMP_CAMERA_NEAR_CLIP, 0.01f, 1 },                                      /* cinematic_set_near_clip_distance: 0 = default */
        { CAMP_CAMERA, 0, CAMP_CAMERA_NEAR_CLIP, -0.5f, 0 }, { CAMP_CAMERA, 0, CAMP_CAMERA_NEAR_CLIP, 1.0f, 0 },                                     /* a negative or a 1 wu near plane is refused */
        { CAMP_CAMERA, 0x41, CAMP_CAMERA_DEAD, 0.0f, 1 },                                                                                           /* camera_set_dead of a named biped */
        { CAMP_CAMERA, 0, CAMP_CAMERA_DEAD+1, 0.0f, 0 },                                                                                        /* no other camera op */
        { CAMP_PLAYER, 0x41f00000u, CAMP_PLAYER_DAMAGE, 50.0f, 1 },                                                                                 /* lower bound 30.0 as float bits, upper bound 50 */
        { CAMP_PLAYER, 0, CAMP_PLAYER_DAMAGE+1, 0.0f, 0 }, { CAMP_PLAYER, 0, CAMP_PLAYER_DAMAGE, -1.0f, 0 },
    };
    for(unsigned i=0;i<sizeof(rows)/sizeof(rows[0]);++i) {
        code[1].a=rows[i].type;code[1].b=rows[i].arg;code[1].c=rows[i].aux;code[1].value=rows[i].value;
        CHECK(load_package(&c,one,1,code,3,wait,1)==(rows[i].ok ? 0 : -1));
        campaign_free(&c);
    }
}

static void test_vehicle_events_are_validated(void) {
    static campaign_track_t one[1]={{0,3,0,"v"}};
    static campaign_instruction_t code[3]={ {CAMP_OP_WAIT,0,1,0,-1}, {CAMP_OP_EVENT,CAMP_VEHICLE,0,CAMP_VEH_ENTER|12u<<8,0}, {CAMP_OP_END,0,0,0,0} };
    static const campaign_predicate_t wait[1]={{CAMP_P_CONST,0,1}};
    campaign_t c={0};
    struct { uint32_t arg,aux; float value; int ok; } rows[]={
        { CAMP_VEH_UNIT_PLAYER, CAMP_VEH_ENTER|12u<<8, (float)campaign_label_hash("w-driver"), 1 },
        { 0x80010001u, CAMP_VEH_ENTER|12u<<8, (float)(campaign_label_hash("w-gunner")|1u<<16), 1 },          /* the first living unit of an ai reference */
        { CAMP_VEH_UNIT_SELF, CAMP_VEH_EXIT|12u<<8, 0.0f, 1 },
        { CAMP_VEH_UNIT_PLAYER, CAMP_VEH_EXIT|CAMP_VEH_ANY<<8, 0.0f, 1 },                                     /* whatever the unit sits in */
        { 1, CAMP_VEH_ENTERABLE|12u<<8, 0.0f, 1 },
        { 2, CAMP_VEH_ENTERABLE|12u<<8, 0.0f, 0 },                                                            /* enterable is 0 / 1 */
        { 0, CAMP_VEH_TELEPORT|12u<<8, 0.0f, 0 },                                                             /* arg is a cutscene flag: this package has none */
        { 0, CAMP_VEH_FREE_RIDERS|12u<<8, 0.0f, 1 },
        { 0, CAMP_VEH_ENTER|CAMPAIGN_MAX_OBJECTS<<8, 0.0f, 0 },                                               /* an object name beyond the table */
        { 0, CAMP_VEH_ENTER|CAMP_VEH_ANY<<8, 0.0f, 0 },                                                       /* ANY is for EXIT only */
        { 0, 6u|12u<<8, 0.0f, 0 }, { 0, 28u|12u<<8, 0.0f, 0 }, { 1, CAMP_VEH_NO_DAMAGE|12u<<8, 0.0f, 1 }, { 0, CAMP_VEH_NO_DAMAGE|12u<<8, 0.0f, 1 }, { 2, CAMP_VEH_NO_DAMAGE|12u<<8, 0.0f, 0 },                                                /* 6 and 28 are unknown; 27 is object_cannot_take_damage of a vehicle (18 / 19: A2 FIRST_PERSON / AIM; 20 9c P1 AI_EXIT; 21-26: 9c P3) */
        { 0x80010001u, CAMP_VEH_AI_EXIT|CAMP_VEH_ANY<<8, 0.0f, 1 }, { 0x80010001u, CAMP_VEH_AI_EXIT|12u<<8, 0.0f, 0 },   /* 9c P1 ai_exit_vehicle names no vehicle */
        { 0x80010001u, CAMP_VEH_AI_ENCOUNTER|12u<<8, 0.0f, 1 }, { CAMPAIGN_NONE, CAMP_VEH_AI_ENCOUNTER|12u<<8, 0.0f, 1 },   /* 9c P3 ai_vehicle_encounter: a squad, or NONE (cleared) */
        { CAMP_AI_NAMED | 13u, CAMP_VEH_AI_ENCOUNTER|12u<<8, 0.0f, 0 }, { 1u, CAMP_VEH_AI_ENCOUNTER|12u<<8, 1.0f, 0 },      /* not a named biped; no value */
        { 0, CAMP_VEH_ENTERABLE_DISTANCE|12u<<8, 7.0f, 1 }, { 1, CAMP_VEH_ENTERABLE_DISTANCE|12u<<8, 7.0f, 0 },             /* the radius is the value, arg 0 */
        { 2, CAMP_VEH_ENTERABLE_TEAM|12u<<8, 0.0f, 1 }, { 255, CAMP_VEH_ENTERABLE_TEAM|12u<<8, 0.0f, 1 }, { 16, CAMP_VEH_ENTERABLE_TEAM|12u<<8, 0.0f, 0 },   /* a faction, or none */
        { 2, CAMP_VEH_ENTERABLE_TYPE|12u<<8, 0.0f, 1 }, { 255, CAMP_VEH_ENTERABLE_TYPE|12u<<8, 0.0f, 1 }, { 2, CAMP_VEH_ENTERABLE_TYPE|12u<<8, 1.0f, 0 },    /* a kind, or none */
        { 0x40000003u, CAMP_VEH_ENTERABLE_ACTORS|12u<<8, 0.0f, 1 }, { 0, CAMP_VEH_ENTERABLE_DISABLE|12u<<8, 0.0f, 1 }, { 0, CAMP_VEH_ENTERABLE_DISABLE|12u<<8, 1.0f, 0 },
        { 0, CAMP_VEH_DOOR|12u<<8, 0.0f, 1 }, { 1, CAMP_VEH_DOOR|12u<<8, 0.0f, 1 }, { 2, CAMP_VEH_DOOR|12u<<8, 0.0f, 0 }, { 1, CAMP_VEH_DOOR|12u<<8, 1.0f, 0 },   /* work item F: unit_open / unit_close, arg 0 / 1 */
        { 0, CAMP_VEH_COLLIDEABLE|12u<<8, 0.0f, 1 }, { 1, CAMP_VEH_COLLIDEABLE|12u<<8, 0.0f, 1 }, { 2, CAMP_VEH_COLLIDEABLE|12u<<8, 0.0f, 0 },   /* object_set_collideable, arg 0 / 1 */
        { 0x80010001u, CAMP_VEH_GO_TO|12u<<8, 6.0f, 1 }, { 1u, CAMP_VEH_GO_TO|12u<<8, 510.0f, 1 },             /* work item E: ai_go_to_vehicle, a squad / an encounter, a seat mask */
        { 0x80010001u, CAMP_VEH_GO_TO|12u<<8, 65536.0f + 6.0f, 1 },                                          /* the override form: bit 16 */
        { 0x80010001u, CAMP_VEH_GO_TO|12u<<8, 0.0f, 0 }, { 0x80010001u, CAMP_VEH_GO_TO|12u<<8, 65536.0f, 0 },  /* no seat in the mask */
        { 0x80010001u, CAMP_VEH_GO_TO|12u<<8, 131072.0f + 6.0f, 0 },                                         /* nothing above the override bit */
        { CAMP_AI_NAMED | 13u, CAMP_VEH_GO_TO|12u<<8, 6.0f, 0 }, { CAMPAIGN_NONE, CAMP_VEH_GO_TO|12u<<8, 6.0f, 0 },   /* a go_to reference is an encounter, platoon or squad */
        { CAMP_AI_NAMED | 13u, CAMP_VEH_ENTER|12u<<8, (float)(campaign_label_hash("w-gunner")|1u<<16), 1 },   /* a named biped (the gunner) boards by name */
        { 24, CAMP_VEH_CAMERA|12u<<8, 0.0f, 1 }, { 65536, CAMP_VEH_CAMERA|12u<<8, 0.0f, 0 }, { 24, CAMP_VEH_CAMERA|12u<<8, 30.0f, 1 }, { 24, CAMP_VEH_CAMERA|12u<<8, -1.0f, 0 }, { 24, CAMP_VEH_CAMERA|12u<<8, 40000.0f, 0 },   /* P-C5 camera_set_relative: a camera point, a jump or a transition of ticks (2026-10-30), a negative or too long one no transition */
        { 0x80010001u, CAMP_VEH_LOAD_SQUAD|12u<<8, 510.0f, 1 }, { 0x80010001u, CAMP_VEH_LOAD_SQUAD|12u<<8, 0.0f, 0 },        /* P-C3: a squad into the seats of a mask (bits 1..8) */
        { 0x80010001u, CAMP_VEH_LOAD_SQUAD|12u<<8, 65536.0f, 0 }, { 0, CAMP_VEH_UNLOAD|12u<<8, 510.0f, 1 },                  /* the mask has 16 bits and at least one */
        { 0, CAMP_VEH_UNLOAD|12u<<8, 0.0f, 0 }, { 1, CAMP_VEH_UNLOAD|12u<<8, 510.0f, 0 },                                    /* unload has no unit argument */
        { 51, CAMP_VEH_RECORDING|12u<<8, 0.0f, 1 }, { 51, CAMP_VEH_RECORDING|12u<<8, 1.0f, 1 },               /* recording_play_and_hover / _and_delete of recording 51 */
        { 51, CAMP_VEH_RECORDING|12u<<8, 3.0f, 0 }, { 1024, CAMP_VEH_RECORDING|12u<<8, 0.0f, 0 },             /* the mode is 0 / 1 / 2 (P-C4), the recording index below 1024 */
        { 902, CAMP_VEH_RECORDING|16u<<8, 2.0f, 1 },                                                         /* P-C4: a Banshee flight whose pilot dies at its end */
        { 0, CAMP_VEH_HOVER|12u<<8, 0.0f, 1 }, { 1, CAMP_VEH_HOVER|12u<<8, 0.0f, 1 }, { 2, CAMP_VEH_HOVER|12u<<8, 0.0f, 0 },
        { 13, CAMP_VEH_CARGO|12u<<8, (float)campaign_label_hash("cargo"), 1 },                                /* object 13 boards the carrier 12's cargo seat */
        { CAMPAIGN_MAX_OBJECTS, CAMP_VEH_CARGO|12u<<8, 0.0f, 0 }, { 13, CAMP_VEH_CARGO|12u<<8, 65536.0f, 0 },
        { CAMP_VEH_UNIT_PLAYER, CAMP_VEH_LOAD_MAGIC|12u<<8, (float)campaign_label_hash("p-riderlf"), 1 },     /* the player into a seat at once */
        { 0, CAMP_VEH_LOAD_MAGIC|12u<<8, 0.0f, 0 }, { CAMP_VEH_UNIT_PLAYER, CAMP_VEH_LOAD_MAGIC|12u<<8, 65536.0f, 0 },   /* only the player (the squads: LOAD_SQUAD) */
        { 0, 0u|12u<<8, 0.0f, 0 }, { 0, 1u|12u<<8, 0.0f, 0 },                                                 /* create / destroy ride on CAMP_OBJECT */
        { 0, CAMP_VEH_ENTER|12u<<8, -1.0f, 0 }, { 0, CAMP_VEH_ENTER|12u<<8, 16777216.0f, 0 },
    };
    for(unsigned i=0;i<sizeof(rows)/sizeof(rows[0]);++i) {
        code[1].b=rows[i].arg;code[1].c=rows[i].aux;code[1].value=rows[i].value;
        CHECK(load_package(&c,one,1,code,3,wait,1)==(rows[i].ok ? 0 : -1));
        campaign_free(&c);
    }
    {   /* the predicates: the object name and the volume are range checked, only the players list exists */
        static const campaign_predicate_t ok_seat[3]={{CAMP_P_VEH_SEAT_TEST,12,100},{CAMP_P_CONST,0,1},{CAMP_P_EQ,0,0}};
        static const campaign_predicate_t bad_name[3]={{CAMP_P_VEH_SEAT_TEST,CAMPAIGN_MAX_OBJECTS,100},{CAMP_P_CONST,0,1},{CAMP_P_EQ,0,0}};
        static const campaign_predicate_t bad_list[3]={{CAMP_P_VEH_SEAT_TEST,12,100.0f+65536.0f},{CAMP_P_CONST,0,1},{CAMP_P_EQ,0,0}};
        static const campaign_predicate_t bad_volume[3]={{CAMP_P_VEH_IN_VOLUME,12,4.0f},{CAMP_P_CONST,0,1},{CAMP_P_EQ,0,0}};   /* volume 2 of a package with no volumes */
        static campaign_instruction_t wait3[3]={ {CAMP_OP_WAIT,0,3,0,-1}, {CAMP_OP_EVENT,CAMP_OBJECTIVE,1,0,0}, {CAMP_OP_END,0,0,0,0} };
        CHECK(load_package(&c,one,1,wait3,3,ok_seat,3)==0);campaign_free(&c);
        CHECK(load_package(&c,one,1,wait3,3,bad_name,3)==-1);campaign_free(&c);
        CHECK(load_package(&c,one,1,wait3,3,bad_list,3)==-1);campaign_free(&c);
        CHECK(load_package(&c,one,1,wait3,3,bad_volume,3)==-1);campaign_free(&c);
    }
}

/* Vehicles spec P-A5, the dropship interim: AI order CAMP_AI_OP_LAND (value 20) is only valid with a flag the package has; a landed spawn starts on the ring around its flag
 * (campaign_spawn_start_pos), and a fresh ai_place, a new game and a checkpoint restore all send it back to its start. */
static void test_dropship_landing(void) {
    static campaign_track_t one[1]={{0,3,0,"p"}};
    static campaign_instruction_t code[3]={ {CAMP_OP_WAIT,0,1,0,-1}, {CAMP_OP_EVENT,CAMP_AI,0x80010001u,0,(float)CAMP_AI_OP_LAND}, {CAMP_OP_END,0,0,0,0} };
    static const campaign_predicate_t wait[1]={{CAMP_P_CONST,0,1}};
    campaign_t c={0};
    campaign_snapshot_t saved;
    float at[3],base[3];
    unsigned id;
    CHECK(CAMP_AI_OP_LAND==20);
    CHECK(load_package(&c,one,1,code,3,wait,1)==-1);campaign_free(&c);           /* this package has no cutscene flag 0 to land at */
    code[1].value=9.0f;                                                           /* an ordinary order: no flag involved */
    CHECK(load_package(&c,one,1,code,3,wait,1)==0);campaign_free(&c);
    code[1].value=(float)CAMP_AI_OP_TELEPORT;                                     /* free actors: object_teleport of a named biped needs its flag too */
    CHECK(CAMP_AI_OP_TELEPORT==28 && load_package(&c,one,1,code,3,wait,1)==-1);campaign_free(&c);
    code[1].value=(float)CAMP_AI_OP_LAND;

    fixture(&c);
    c.points[0].pos[0]=100;c.points[0].pos[1]=200;c.points[0].pos[2]=30;
    for(id=0;id<3;++id) { c.spawns[id].pos[0]=(float)id;c.spawns[id].pos[1]=-5;c.spawns[id].pos[2]=1; }
    campaign_spawn_start_pos(&c,1,at);
    CHECK(at[0]==1 && at[1]==-5 && at[2]==1);                                     /* not landed: its row */
    campaign_spawn_start_pos(&c,77,at);
    CHECK(at[0]==0 && at[1]==0 && at[2]==0);                                      /* no such spawn: zeros, never a read past the table */
    c.landing[1]=1;c.landing[2]=1;                                                /* flag 0 */
    campaign_spawn_start_pos(&c,1,at);
    CHECK(at[2]==30 && fabsf(hypotf(at[0]-100,at[1]-200)-0.9f)<1e-4f);           /* the flag's height, the near ring */
    campaign_spawn_start_pos(&c,2,base);
    CHECK((at[0]!=base[0] || at[1]!=base[1]) && fabsf(hypotf(base[0]-100,base[1]-200)-0.9f)<1e-4f);   /* each id its own direction */
    c.landing[1]=2;                                                               /* a flag the package does not have: the start, not a read past the points */
    campaign_spawn_start_pos(&c,1,at);
    CHECK(at[0]==1 && at[1]==-5);
    c.landing[1]=1;

    campaign_save(&c,&saved);
    c.pending=(campaign_event_t){300,CAMP_SPAWN,0x80010001u,0,0};                 /* encounter 1 squad 1 = spawn 1: placed fresh */
    c.pending_track=CAMPAIGN_NONE;c.pending_valid=1;
    CHECK(campaign_ack(&c,300)==0);
    CHECK(c.landing[1]==0 && c.landing[2]==1);                                    /* a new generation starts at its start; spawn 2 was not touched */
    campaign_spawn_start_pos(&c,1,at);
    CHECK(at[0]==1);
    CHECK(campaign_restore(&c,&saved)==0);
    CHECK(c.landing[2]==0);                                                       /* a checkpoint is not saved with the interim spot: back at the start */
    c.landing[0]=1;campaign_start(&c,1);
    CHECK(c.landing[0]==0);
    campaign_free(&c);
}

/* P-A4: the BSP file names and the level select sections are per map */
static void test_map_driven_names(void) {
    campaign_t c;
    CHECK(!strcmp(campaign_bsp_name(0,0),"a10a") && !strcmp(campaign_bsp_name(0,6),"a10g") && !campaign_bsp_name(0,7));   /* a10_space, x10hangar: cutscene sets */
    CHECK(!strcmp(campaign_bsp_name(1,0),"a30_a") && !strcmp(campaign_bsp_name(1,1),"a30_b") && !campaign_bsp_name(1,2));
    CHECK(!strcmp(campaign_bsp_name(2,0),"a50_exterior") && !strcmp(campaign_bsp_name(2,3),"a50_control") && !campaign_bsp_name(2,4));   /* work item J1: a50's four structure BSPs */
    CHECK(!strcmp(campaign_bsp_name(3,0),"b30a") && !strcmp(campaign_bsp_name(3,1),"b30b") && !campaign_bsp_name(3,2));   /* work item K1: b30's two structure BSPs */
    CHECK(!strcmp(campaign_bsp_name(4,0),"b40_a") && !strcmp(campaign_bsp_name(4,12),"b40_c2") && !campaign_bsp_name(4,13) && !strcmp(campaign_bsp_name(5,0),"c10_exteriora") && !strcmp(campaign_bsp_name(6,3),"c20_4") && !campaign_bsp_name(6,4) && !strcmp(campaign_bsp_name(9,8),"d40_terrain") && !campaign_bsp_name(9,9) && !campaign_bsp_name(99,0));   /* work item L1: b40's 13 structure BSPs */
    CHECK(campaign_section_count(0)==CAMPAIGN_SECTIONS && campaign_section_count(1)==1 && campaign_section_count(2)==1 && campaign_section_count(3)==1 && campaign_section_count(4)==1 && campaign_section_count(5)==1 && campaign_section_count(9)==1 && campaign_section_count(10)==0);
    fixture(&c);   /* flags 0: not an a10 package, so its sections beyond the beginning do not exist whatever the points are called */
    CHECK(campaign_begin_at(&c,1)==NULL);
    campaign_free(&c);
}

/* spawn flags: bit 0 disabled, bits 1-2 the dce-map-editor LOD (1 high, 2 low), bits 3-6 the difficulties that do not place the row; LOD 3 and any other bit (7) reject the package */
static void test_spawn_lod_flags(void) {
    static campaign_track_t tracks[1];
    static campaign_instruction_t code[1];
    static const campaign_predicate_t predicates[]={{CAMP_P_CONST,0,1}};
    static campaign_spawn_t spawns[2];
    static const uint32_t flags[][2]={{CAMPAIGN_SPAWN_DISABLED|(1u<<CAMPAIGN_SPAWN_LOD_SHIFT),2u<<CAMPAIGN_SPAWN_LOD_SHIFT},
                                      {3u<<CAMPAIGN_SPAWN_LOD_SHIFT,0},{1u<<7,0}};
    unsigned k;
    tracks[0]=(campaign_track_t){0,1,0,{0}};
    snprintf(tracks[0].name,sizeof(tracks[0].name),"t0");
    code[0]=(campaign_instruction_t){CAMP_OP_END,0,0,0,0};
    CHECK(CAMPAIGN_SPAWN_LOD_MASK==6u);
    for(k=0;k<3;++k) {
        campaign_t c={0};
        memset(spawns,0,sizeof(spawns));
        spawns[0].id=0;spawns[1].id=1;spawns[0].flags=flags[k][0];spawns[1].flags=flags[k][1];
        package_spawns=spawns;package_spawn_count=2;
        CHECK(load_package(&c,tracks,1,code,1,predicates,1)==(k==0 ? 0 : -1));
        if(k==0) CHECK(((c.spawns[0].flags&CAMPAIGN_SPAWN_LOD_MASK)>>CAMPAIGN_SPAWN_LOD_SHIFT)==1 &&
                       ((c.spawns[1].flags&CAMPAIGN_SPAWN_LOD_MASK)>>CAMPAIGN_SPAWN_LOD_SHIFT)==2 &&
                       (c.spawns[0].flags&CAMPAIGN_SPAWN_DISABLED));
        campaign_free(&c);
    }
    package_spawns=NULL;package_spawn_count=0;
}

/* CAMPAIGN_VERSION 7: a spawn row's waypoints live in the package's waypoint table (waypoint_first / waypoint_count); they survive the load and the spare rows
 * campaign_dynamic_enable inserts before the table; a row past the table, more than 8 waypoints or a non-finite point reject the package. */
static void test_spawn_waypoint_table(void) {
    static campaign_track_t tracks[1];
    static campaign_instruction_t code[1];
    static const campaign_predicate_t predicates[]={{CAMP_P_CONST,0,1}};
    static campaign_spawn_t spawns[3];
    static float points[3][3]={{1.0f,2.0f,3.0f},{4.0f,5.0f,6.0f},{-7.5f,8.25f,0.5f}};
    tracks[0]=(campaign_track_t){0,1,0,{0}};
    snprintf(tracks[0].name,sizeof(tracks[0].name),"t0");
    code[0]=(campaign_instruction_t){CAMP_OP_END,0,0,0,0};
    CHECK(sizeof(campaign_spawn_t)==60);
    for(int k=0;k<5;++k) {
        campaign_t c={0};
        memset(spawns,0,sizeof(spawns));
        for(unsigned i=0;i<3;++i) { spawns[i].id=i;spawns[i].squad=0;spawns[i].kind=i==0 ? CAMPAIGN_KIND_CARRIER : CAMPAIGN_KIND_INFECTION; }
        spawns[0].waypoint_first=0;spawns[0].waypoint_count=2;   /* row 0: points 0 and 1; row 1 none; row 2: point 2 */
        spawns[2].waypoint_first=2;spawns[2].waypoint_count=1;
        points[1][1]=5.0f;
        if(k==1) spawns[2].waypoint_first=3;          /* past the table */
        if(k==2) spawns[0].waypoint_count=9;          /* more than 8 */
        if(k==3) points[1][1]=1.0f/0.0f;              /* a point that is not finite */
        package_spawns=spawns;package_spawn_count=3;package_waypoints=(const float (*)[3])points;package_waypoint_count=k==4 ? 0 : 3;
        int loaded=load_package(&c,tracks,1,code,1,predicates,1);
        CHECK(loaded==(k==0 ? 0 : -1));   /* k 4: rows that name points of an empty table */
        if(k==0) {
            CHECK(c.waypoint_point_count==3 && c.spawns[1].waypoint_count==0);
            CHECK(c.waypoints[c.spawns[0].waypoint_first][0]==1.0f && c.waypoints[c.spawns[0].waypoint_first+1][2]==6.0f && c.waypoints[c.spawns[2].waypoint_first][1]==8.25f);
            CHECK(campaign_dynamic_enable(&c)==CAMPAIGN_DYNAMIC_SPAWNS && c.spawn_count==3+CAMPAIGN_DYNAMIC_SPAWNS);   /* a carrier and a form: the spare rows go in before the table */
            CHECK(c.waypoints[c.spawns[0].waypoint_first+1][0]==4.0f && c.waypoints[c.spawns[2].waypoint_first][0]==-7.5f && c.spawns[3].waypoint_count==0);
        }
        campaign_free(&c);
    }
    package_spawns=NULL;package_spawn_count=0;package_waypoints=NULL;package_waypoint_count=0;
}

/* encounters.c:2205 encounter_create places min_count actors on easy and normal, (min + max) / 2 on hard, max_count on impossible: a row whose
 * CAMPAIGN_SPAWN_SKIP_SHIFT + difficulty bit is set is not placed by the ai_place of its squad on that difficulty, the others are. */
static void test_spawn_difficulty_rows(void) {
    static campaign_track_t one[1]={{0,2,0,"d"}};
    static campaign_instruction_t code[2]={ {CAMP_OP_EVENT,CAMP_SPAWN,1,0,0}, {CAMP_OP_END,0,0,0,0} };   /* ai_place of encounter 1 */
    static const campaign_predicate_t predicates[1]={{CAMP_P_CONST,0,1}};
    static campaign_spawn_t spawns[3];
    CHECK(CAMPAIGN_SPAWN_SKIP_SHIFT==3u && CAMPAIGN_SPAWN_SKIP_MASK==0x78u);
    memset(spawns,0,sizeof(spawns));
    for(unsigned k=0;k<3;++k) { spawns[k].id=k;spawns[k].encounter=1; }
    spawns[1].flags=(1u|2u)<<CAMPAIGN_SPAWN_SKIP_SHIFT;          /* a squad of min 1, max 3: row 1 not on easy and normal */
    spawns[2].flags=(1u|2u|4u)<<CAMPAIGN_SPAWN_SKIP_SHIFT;       /* row 2 on impossible only */
    package_spawns=spawns;package_spawn_count=3;
    for(unsigned d=0;d<4;++d) {
        campaign_t c={0};
        CHECK(load_package(&c,one,1,code,2,predicates,1)==0);
        campaign_start(&c,d);
        campaign_event_t e={1,CAMP_SPAWN,1,0,0};
        c.pending=e;c.pending_valid=1;c.pending_track=CAMPAIGN_NONE;
        CHECK(campaign_ack(&c,1)==0);
        CHECK(campaign_spawn_alive(&c,0) && campaign_spawn_alive(&c,1)==(d>=2) && campaign_spawn_alive(&c,2)==(d==3));
        CHECK(!campaign_spawn_placed(&c,2) || d==3);              /* never placed: never counted */
        campaign_free(&c);
    }
    package_spawns=NULL;package_spawn_count=0;
}

/* Work item E: a named biped (a30 gunner) is a spawn row of its squad that the object_create of its CAMP_AI_NAMED reference places and the ai_place of its encounter does not; it is
 * a member of the encounter and the squad for the counts, and nothing else matches the named reference. */
static void test_named_spawns(void) {
    static campaign_track_t one[1]={{0,4,0,"n"}};
    static campaign_instruction_t code[4]={ {CAMP_OP_EVENT,CAMP_SPAWN,1,0,0},                 /* ai_place of encounter 1 */
                                            {CAMP_OP_EVENT,CAMP_SPAWN,CAMP_AI_NAMED|13u,0,0}, /* object_create @gunner (object 13) */
                                            {CAMP_OP_EVENT,CAMP_ERASE,1,0,0}, {CAMP_OP_END,0,0,0,0} };
    static const campaign_predicate_t predicates[1]={{CAMP_P_CONST,0,1}};
    static campaign_spawn_t spawns[3];
    campaign_t c={0};
    memset(spawns,0,sizeof(spawns));
    for(unsigned k=0;k<3;++k) { spawns[k].id=k;spawns[k].encounter=1;spawns[k].squad=k==0 ? 0 : 1;spawns[k].platoon=k==0 ? 0 : 1; }
    spawns[2].flags=(13u+1u)<<CAMPAIGN_SPAWN_NAMED_SHIFT;
    CHECK(campaign_spawn_matches(&spawns[2],1u) && campaign_spawn_matches(&spawns[2],0x80010001u) && campaign_spawn_matches(&spawns[2],0x40010001u));   /* a unit of the encounter, the squad and the platoon */
    CHECK(!campaign_spawn_matches(&spawns[2],0x80000001u) && !campaign_spawn_matches(&spawns[2],0x80010002u));                                        /* not of squad 0, not of encounter 2 */
    CHECK(campaign_spawn_matches(&spawns[2],CAMP_AI_NAMED|13u) && !campaign_spawn_matches(&spawns[2],CAMP_AI_NAMED|12u) && !campaign_spawn_matches(&spawns[2],CAMP_AI_NAMED|14u));
    CHECK(!campaign_spawn_matches(&spawns[0],CAMP_AI_NAMED|13u) && !campaign_spawn_matches(&spawns[1],CAMP_AI_NAMED|13u));                         /* and only the named one matches the name */
    CHECK(!campaign_spawn_matches(&spawns[2],CAMPAIGN_NONE) && !campaign_spawn_matches(&spawns[2],CAMP_AI_NAMED|0x10000u|13u) && !campaign_spawn_matches(&spawns[0],CAMP_AI_NAMED));
    package_spawns=spawns;package_spawn_count=3;
    CHECK(load_package(&c,one,1,code,4,predicates,1)==0);                                    /* the flags are valid */
    CHECK(campaign_named_spawn(&c,13)==2 && campaign_named_spawn(&c,12)==-1 && campaign_named_spawn(&c,0)==-1);
    campaign_free(&c);
    CHECK(load_package(&c,one,1,code,4,predicates,1)==0);
    campaign_start(&c,1);
    {
        campaign_event_t e={1,CAMP_SPAWN,1,0,0};
        c.pending=e;c.pending_valid=1;c.pending_track=CAMPAIGN_NONE;
        CHECK(campaign_ack(&c,1)==0);
        CHECK(campaign_spawn_alive(&c,0) && campaign_spawn_alive(&c,1) && !campaign_spawn_alive(&c,2) && !campaign_spawn_placed(&c,2));
        e.id=2;e.arg=CAMP_AI_NAMED|13u;c.pending=e;c.pending_valid=1;c.pending_track=CAMPAIGN_NONE;     /* object_create @gunner */
        CHECK(campaign_ack(&c,2)==0);
        CHECK(campaign_spawn_alive(&c,2) && campaign_spawn_alive(&c,0));
        CHECK(campaign_nth_living_spawn(&c,CAMP_AI_NAMED|13u,0)==2 && campaign_nth_living_spawn(&c,CAMP_AI_NAMED|13u,1)==-1 && campaign_nth_living_spawn(&c,0x80010001u,1)==2);
        e.id=3;e.type=CAMP_ACTOR;e.arg=CAMP_AI_NAMED|13u;e.aux=CAMP_ACTOR_DESTROY;e.value=0.0f;c.pending=e;c.pending_valid=1;c.pending_track=CAMPAIGN_NONE;   /* object_destroy @gunner */
        CHECK(campaign_ack(&c,3)==0);
        CHECK(!campaign_spawn_alive(&c,2) && campaign_spawn_alive(&c,0));
        campaign_erase_spawn(&c,0);
        CHECK(!campaign_spawn_alive(&c,0) && campaign_spawn_alive(&c,1));                           /* the riders of a deleted vehicle: one unit, no death */
        campaign_erase_spawn(&c,99);                                                               /* past the table: nothing */
    }
    campaign_free(&c);
    package_spawns=NULL;package_spawn_count=0;
}

/* PERF_PLAN phase 6 item 6: a WAIT with a period (sleep_until, hs_runtime.c:2497-2573) evaluates its condition once per period, first one
 * period after the wait began; the timeout ends it on time whatever the condition; c == 0 keeps the every-frame poll. */
static void test_wait_period(void) {
    static campaign_predicate_t predicates[]={ {CAMP_P_VOLUME,0,0} };   /* the player inside volume 0 */
    static campaign_instruction_t instructions[]={
        {CAMP_OP_WAIT,0,1,30,-1},                 /* 0: sleep_until (volume) 30 */
        {CAMP_OP_EVENT,CAMP_OBJECTIVE,1,0,0},
        {CAMP_OP_WAIT,0,1,30,0.5f},               /* 2: sleep_until (volume) 30 15: the timeout comes first */
        {CAMP_OP_EVENT,CAMP_OBJECTIVE,2,0,0},
        {CAMP_OP_WAIT,0,1,0,-1},                  /* 4: the port's own wait: every frame */
        {CAMP_OP_EVENT,CAMP_OBJECTIVE,3,0,0},
        {CAMP_OP_END,0,0,0,0}
    };
    static campaign_track_t track={0,7,0,"periodic"};
    const float inside[3]={1,1,1}, outside[3]={-5,-5,-5};
    campaign_t c;
    unsigned frame,preds;
    fixture(&c);
    c.predicates=predicates;c.predicate_count=1;
    c.instructions=instructions;c.instruction_count=7;
    c.tracks=&track;c.track_count=1;
    c.state.pc[0]=0;c.state.wait[0]=0;c.state.delay_target[0]=-1;
    perf_counters_read_reset(NULL);
    for(frame=1;frame<=95 && !campaign_event(&c);++frame) campaign_update(&c,1.0f/30.0f,outside);
    preds=perf_counters.script_preds;
    CHECK(!campaign_event(&c) && preds==3);                                       /* 95 frames outside: evaluated on frames 30, 60, 90 only */
    for(;frame<=200 && !campaign_event(&c);++frame) campaign_update(&c,1.0f/30.0f,inside);
    CHECK(campaign_event(&c) && campaign_event(&c)->arg==1 && frame-1>=119 && frame-1<=123);   /* inside from frame 96: true at the next evaluation, ~120 */
    CHECK(campaign_ack(&c,campaign_event(&c)->id)==0);
    perf_counters_read_reset(NULL);
    for(frame=1;frame<=40 && !campaign_event(&c);++frame) campaign_update(&c,1.0f/30.0f,outside);
    CHECK(campaign_event(&c) && campaign_event(&c)->arg==2 && frame-1<=16 && perf_counters.script_preds==0);   /* the timeout at 0.5 s, unchanged */
    CHECK(campaign_ack(&c,campaign_event(&c)->id)==0);
    perf_counters_read_reset(NULL);
    for(frame=1;frame<=5;++frame) campaign_update(&c,1.0f/30.0f,outside);
    CHECK(!campaign_event(&c) && perf_counters.script_preds==5);                 /* c == 0: every frame, as before */
    campaign_update(&c,1.0f/30.0f,inside);
    CHECK(campaign_event(&c) && campaign_event(&c)->arg==3);
    campaign_free(&c);
}

/* The scripted HUD timer (interface/hud_messaging.c :696-910), driven by CAMP_HUD_TIMER events the way the scripts do it on d40: set, warn, show, pause, the read and the
 * state hud_render_timer writes (flash below the cutoff, NONE once out). */
static void timer_event(campaign_t *c, uint32_t aux, uint32_t arg, float value) {
    static uint32_t id = 900;
    c->pending.id = ++id; c->pending.type = CAMP_HUD_TIMER; c->pending.arg = arg; c->pending.aux = aux; c->pending.value = value;
    c->pending_valid = 1; c->pending_track = CAMPAIGN_NONE;
    CHECK(campaign_ack(c, id) == 0);
}
static void test_hud_timer(void) {
    campaign_t c;
    int ticks, flash, up;
    fixture(&c);
    CHECK(campaign_hud_timer_ticks(&c) == 0 && !campaign_hud_timer_frame(&c, &ticks, &flash, &up));   /* a new map: no timer (csmemset) */
    c.game_ticks = 100;
    c.state.globals[2] = 1.0f; c.state.globals[3] = 0.0f;                 /* minutes, seconds */
    timer_event(&c, CAMP_TIMER_SET, 2, 0.0f);                             /* hud_set_timer_time 1 0 */
    CHECK(c.state.timer_enabled && !c.state.timer_paused && c.state.timer_reference == 100 && campaign_hud_timer_ticks(&c) == 1800);
    c.game_ticks = 400;
    CHECK(campaign_hud_timer_ticks(&c) == 1500);
    timer_event(&c, CAMP_TIMER_PAUSE, 0, 1.0f);                           /* pause_hud_timer true: the ticks keep what is left */
    c.game_ticks = 1000;
    CHECK(campaign_hud_timer_ticks(&c) == 1500);
    timer_event(&c, CAMP_TIMER_PAUSE, 0, 0.0f);                           /* and run on from there */
    CHECK(campaign_hud_timer_ticks(&c) == 1500);
    c.game_ticks = 1300;
    CHECK(campaign_hud_timer_ticks(&c) == 1200);
    c.state.globals[2] = 0.0f; c.state.globals[3] = 30.0f;
    timer_event(&c, CAMP_TIMER_WARNING, 2, 0.0f);                         /* hud_set_timer_warning_time 0 30 */
    CHECK(campaign_hud_timer_frame(&c, &ticks, &flash, &up) == 1 && ticks == 1200 && !flash && !up);
    c.game_ticks = 1600;                                                  /* 900 left = the cutoff: flashing, rebased on it (hud_messaging.c :883-893, applied the frame it crosses) */
    CHECK(campaign_hud_timer_frame(&c, &ticks, &flash, &up) == 1 && ticks == 900 && flash && !up && c.state.timer_ticks == 900 && c.state.timer_reference == 1600);
    c.game_ticks = 1700;
    CHECK(campaign_hud_timer_frame(&c, &ticks, &flash, &up) == 1 && ticks == 800 && flash && !up && campaign_hud_timer_ticks(&c) == 800);
    c.game_ticks = 2600;                                                  /* out: the time-up colour, ticks NONE, the read is -1 from then on */
    CHECK(campaign_hud_timer_ticks(&c) <= 0);
    CHECK(campaign_hud_timer_frame(&c, &ticks, &flash, &up) == 1 && ticks == 0 && up && flash && c.state.timer_ticks == -1 && campaign_hud_timer_ticks(&c) == -1);
    timer_event(&c, CAMP_TIMER_POSITION, (uint32_t)(uint16_t)20 | (uint32_t)(uint16_t)(int16_t)-8 << 16, 9.0f);   /* a corner past 4 is pinned */
    CHECK(c.state.timer_x == 20 && c.state.timer_y == -8 && c.state.timer_corner == 4);
    timer_event(&c, CAMP_TIMER_SHOW, 0, 0.0f);
    CHECK(campaign_hud_timer_ticks(&c) == 0 && !campaign_hud_timer_frame(&c, &ticks, &flash, &up));
    campaign_free(&c);
}

int main(int argc,char **argv) {
    test_spawn_waypoint_table();
    test_wait_period();
    test_volume();
    test_events_checkpoint_and_timeout();
    test_switch_latch_and_restart();
    test_body_strength_and_restore();
    test_nav_points();
    test_nav_object_points();
    test_actor_flags();
    test_actor_destroy();
    test_objects();
    test_actors_volume();
    test_can_see_and_quiet();
    test_player_absent();
    test_player_input_predicates();
    test_conversation_variants();
    test_wake();
    test_wake_snapshot();
    test_package_limits();
    test_spawn_lod_flags();
    test_map_driven_names();
    test_a30_predicates();
    test_weapon_readied_and_night_vision();
    test_ai_status_predicate();
    test_script_switch_bsp();
    test_tutorial_sniper_help();
    test_a30_predicates_are_validated();
    test_unplaced_biped_health_guard();
    test_random_int();
    test_begin_random_pick();
    test_device_power_predicate();
    test_vehicle_predicates();
    test_vehicle_events_are_validated();
    test_skip_window_and_damage();
    test_named_spawns();
    test_spawn_difficulty_rows();
    test_dropship_landing();
    test_hud_timer();
    if(argc>1) {
        campaign_t c={0};
        int result=campaign_load(&c,argv[1]);
        if(argc>2 && !strcmp(argv[2],"reject")) CHECK(result==-1);
        else if(argc>2 && !strcmp(argv[2],"load")) {   /* any map's package: it loads, validates, and runs a few frames (vehicles spec P-A3: version 5, every .dccp rebuilt) */
            CHECK(result==0);
            if(result==0) {
                float at[3]={0,0,0};
                unsigned i;
                CHECK(c.track_count>=1 && c.track_count<=CAMPAIGN_MAX_TRACKS && c.global_count==CAMPAIGN_MAX_GLOBALS);
                for(i=0;i<30;++i) { campaign_update(&c,1.0f/30.0f,at); if(campaign_event(&c)) campaign_ack(&c,campaign_event(&c)->id); }
                CHECK(c.state.status!=CAMP_FAILED);
                printf("package loads: %u tracks, %u instructions\n",c.track_count,c.instruction_count);
            } else fprintf(stderr,"load: %s\n",c.error);
        } else if(argc>2 && !strcmp(argv[2],"a30")) {   /* the full a30 package: loads, then the host driver walks the first volumes (vehicles spec P-A4) */
            CHECK(result==0);
            expect_interim=argc>3 && !strcmp(argv[3],"interim");
            if(result==0) test_a30_route(&c); else fprintf(stderr,"load: %s\n",c.error);
        } else {
            CHECK(result==0);
            if(result==0) {
                CHECK(c.volume_count==126 && c.switch_count==12);
                CHECK(c.track_count>=21 && c.spawn_count>200);
                CHECK(campaign_start_point(&c,0)!=NULL);
                printf("real package: %u tracks, %u spawns, %u devices\n",c.track_count,c.spawn_count,c.door_count);
                test_real_sections(&c);
                test_real_route(&c,1);
                test_real_route(&c,3);
            } else fprintf(stderr,"load: %s\n",c.error);
        }
        campaign_free(&c);
    }
    printf("campaign checks: %s\n",failed?"FAILED":"passed");
    return failed?1:0;
}

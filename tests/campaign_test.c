/* Host: cc -std=c99 -O2 -Wall -Wextra -Werror -Isrc tests/campaign_test.c src/campaign.c -o campaign_test */
#include "campaign.h"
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

/* objects_can_see_flag / _object (units.c:2927): inside the cone of the looking vector, no range or line of sight; game_all_quiet. */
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

/* players.c:815 player_died: unit_index NONE, so hs_players (hs_library_external.c:184-203) lists nobody and every volume test over the player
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
    fixture(&c);                                      /* the BSP switch volume (players.c:5072) */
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

/* player0_look_pitch_is_inverted and player_action_test_accept / _back (player_control.c:1621, :1816) */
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
static unsigned seen_events[40],seen_player[8],seen_camera[4],seen_screen[8];
static void simulate_frame(campaign_t *c,float position[3],float dt,unsigned movies[3],unsigned *checkpoints) {
    unsigned budget=128,i;
    /* Backend actors die once their combat encounter has been completed. */
    for(i=0;i<c->spawn_count;++i) if(c->spawns[i].faction==2 && campaign_spawn_alive(c,i)) campaign_set_dead(c,i);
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
        if(e.type<40) ++seen_events[e.type];
        if(e.type==CAMP_PLAYER && e.aux<8) ++seen_player[e.aux];
        if(e.type==CAMP_CAMERA && e.aux<4) ++seen_camera[e.aux];
        if(e.type==CAMP_SCREEN && e.aux<8) ++seen_screen[e.aux];
        if(e.type==CAMP_MOVIE) ++movies[e.arg];
        if(e.type==CAMP_TELEPORT) { memcpy(position,c->points[e.arg].pos,12);position[2]+=.55f; }
        CHECK(campaign_ack(c,e.id)==0);
        /* The backend reaches a desired position at once (campaign_ack leaves aux 0 and 4 to the device runtime). */
        if(e.type==CAMP_DOOR && e.aux==CAMP_DOOR_POSITION) c->state.door_position[e.arg]=e.value;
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
        CHECK(seen_events[CAMP_DIALOGUE]>=40);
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
    static const unsigned bsp[CAMPAIGN_SECTIONS]={0,1,2,4,5,6};
    static const unsigned stage[CAMPAIGN_SECTIONS]={0,1,2,2,2,2};
    for(unsigned section=1;section<CAMPAIGN_SECTIONS;++section) {
        campaign_start(c,1);
        const campaign_point_t *p=campaign_begin_at(c,section);
        CHECK(p!=NULL);
        if(!p) continue;
        CHECK(c->state.bsp==bsp[section] && p->bsp==bsp[section] && c->state.stage==stage[section]);
        CHECK(c->state.pc[0]==c->tracks[0].start+c->tracks[0].count-1);   /* dc_opening already ended */
        CHECK((c->state.pc[1]==c->tracks[1].start+c->tracks[1].count-1)==(stage[section]>=2));   /* dc_bridge ended once past the bridge */
        for(int i=0;i<240;++i) campaign_update(c,1.0f/30.0f,p->pos);
        CHECK(c->state.status==CAMP_PLAYING && !c->error[0]);
        const campaign_event_t *e=campaign_event(c);
        CHECK(!e || e->type!=CAMP_MOVIE || e->arg>=2);   /* the intro and bridge movies of the beginning do not replay */
        CHECK(strlen(campaign_section_name(section))>0);
    }
    campaign_start(c,1);
    CHECK(campaign_begin_at(c,0)==NULL && campaign_begin_at(c,CAMPAIGN_SECTIONS)==NULL);
}

int main(int argc,char **argv) {
    test_volume();
    test_events_checkpoint_and_timeout();
    test_switch_latch_and_restart();
    test_body_strength_and_restore();
    test_nav_points();
    test_actor_flags();
    test_objects();
    test_actors_volume();
    test_can_see_and_quiet();
    test_player_absent();
    test_player_input_predicates();
    if(argc>1) {
        campaign_t c={0};
        int result=campaign_load(&c,argv[1]);
        if(argc>2 && !strcmp(argv[2],"reject")) CHECK(result==-1);
        else {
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

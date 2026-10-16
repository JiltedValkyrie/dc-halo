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
    simulate_frame(c,pos,0,movies,&checkpoints);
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

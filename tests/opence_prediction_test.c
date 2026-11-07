#include "net/copyleft/opence_prediction.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static int checks,failed;
#define CHECK(x) do {checks++;if(!(x)){printf("line%d: %s\n",__LINE__,#x);failed++;}}while(0)
typedef struct {int calls,fail;float delta[3];opence_prediction_pose_t pose;} callback_t;
static int apply(void *v,const opence_prediction_pose_t *p,float after[3]) {
    callback_t *c=v;c->calls++;c->pose=*p;
    for(unsigned i=0;i<3;i++)after[i]=p->position[i]+c->delta[i];
    return !c->fail;
}
static opence_unit_state_t unit(int32_t id) {
    opence_unit_state_t u={0};u.unit_id=id;u.player=0;u.vehicle_id=-1;
    u.flags=OPENCE_UNIT_ALIVE|OPENCE_UNIT_PLACED;
    u.forward[0]=32767;u.up[2]=32767;u.velocity[1]=1024;
    return u;
}
int main(void) {
    opence_prediction_t s,before;callback_t c={0};
    opence_unit_state_t u=unit(0x12340001);uint8_t frame[256];
    float p[3]={0,0,0};
    opence_prediction_reset(&s);CHECK(sizeof s==1804 && s.last_tick==-1);
    CHECK(!opence_prediction_take(&s,&u,1,frame,sizeof frame));
    CHECK(!opence_prediction_note(&s,-1,u.unit_id,1,p,-1));
    CHECK(!opence_prediction_note(&s,0,u.unit_id,0,p,-1));
    CHECK(!opence_prediction_note(&s,0,1,1,p,-1));
    CHECK(!opence_prediction_note(&s,0,-1,1,NULL,-1));
    CHECK(opence_prediction_note(&s,10,u.unit_id,1,p,-1));
    before=s;CHECK(!opence_prediction_note(&s,10,u.unit_id,1,p,-1) && !memcmp(&s,&before,sizeof s));
    CHECK(!opence_prediction_note(&s,9,u.unit_id,1,p,-1));
    CHECK(!opence_prediction_take(&s,&u,2,frame,sizeof frame));
    u.position[0]=1;CHECK(!opence_prediction_take(&s,&u,1,frame,sizeof frame));u.position[0]=0;
    CHECK(!opence_prediction_take(&s,&u,1,frame,8) && !s.sent);
    size_t n=opence_prediction_take(&s,&u,1,frame,sizeof frame);
    CHECK(n>8 && frame[2]==OPENCE_DIST_PREDICTION && frame[3]==1 && frame[4]==10);
    opence_dist_iter_t it;opence_dist_view_t view;
    CHECK(opence_dist_init(&it,frame,n,OPENCE_DIST_UDP,OPENCE_DIST_FROM_CLIENT)==OPENCE_DIST_OK &&
          opence_dist_next(&it,&view)==OPENCE_DIST_OK && view.tick==10);
    CHECK(!opence_prediction_take(&s,&u,1,frame,sizeof frame));
    /* Native3wu tolerance, exact boundary; pose velocity/axes applied only outside. */
    u.position[0]=3;CHECK(!opence_prediction_correct(&s,11,&u,1,p,-1,apply,&c) && !c.calls);
    u.position[0]=4;CHECK(opence_prediction_correct(&s,11,&u,1,p,-1,apply,&c)==1 && c.calls==1);
    CHECK(c.pose.position[0]==4 && c.pose.velocity[1]==1 && c.pose.forward[0]==1 && c.pose.up[2]==1);
    CHECK(s.history[10].position[0]==0); /* unpredicted host correction does not shift history */
    /* Echo correction preserves subsequent actual movement, shifts only this life
     * by the callback's actual movement, including collision-limited correction. */
    p[0]=2;CHECK(opence_prediction_note(&s,11,u.unit_id,1,p,-1));
    p[0]=5;CHECK(opence_prediction_note(&s,12,u.unit_id,2,p,-1));
    u.flags|=OPENCE_UNIT_PREDICTED;u.predicted_tick=10;u.position[0]=10;
    p[0]=4;c.delta[0]=-1;
    CHECK(opence_prediction_correct(&s,12,&u,1,p,-1,apply,&c)==1);
    CHECK(c.pose.position[0]==14 && s.history[10].position[0]==9 && s.history[11].position[0]==11);
    CHECK(s.history[12].position[0]==5 && s.round_trip==2);
    /* Different life or overwritten/missing echo falls back to actual host pose. */
    before=s;c.delta[0]=0;
    CHECK(opence_prediction_correct(&s,13,&u,3,p,-1,apply,&c)==1 && c.pose.position[0]==10);
    CHECK(!memcmp(&before,&s,sizeof s));
    p[0]=9;u.position[0]=9;
    CHECK(!opence_prediction_correct(&s,18,&u,1,p,-1,apply,&c));
    CHECK(s.round_trip==2.75f);
    /* Same supported elevator ignores only <=4wu Z with <=3wu horizontal. */
    opence_prediction_reset(&s);memset(p,0,sizeof p);
    CHECK(opence_prediction_note(&s,65535,u.unit_id,1,p,0x12340002));
    u.predicted_tick=-1;u.position[0]=0;u.position[2]=4;
    int calls=c.calls;
    CHECK(!opence_prediction_correct(&s,65537,&u,1,p,0x12340002,apply,&c) && c.calls==calls && s.round_trip==2);
    CHECK(opence_prediction_correct(&s,65537,&u,1,p,-1,apply,&c)==1 && c.pose.position[2]==4);
    opence_prediction_reset(&s);CHECK(opence_prediction_note(&s,65535,u.unit_id,1,p,0x12340002));
    u.position[0]=3;CHECK(!opence_prediction_correct(&s,65537,&u,1,p,0x12340002,apply,&c));
    u.position[0]=3.01f;CHECK(opence_prediction_correct(&s,65537,&u,1,p,0x12340002,apply,&c)==1);
    /* Clock correction gap does not manufacture entries; dead note never sends. */
    CHECK(opence_prediction_note(&s,70000,-1,0,NULL,-1));
    CHECK(!opence_prediction_take(&s,&u,1,frame,sizeof frame));
    CHECK(s.history[65535&63].tick==65535 && s.history[69999&63].tick!=69999);
    CHECK(opence_prediction_note(&s,INT32_MAX,u.unit_id,2,p,-1));
    CHECK(!opence_prediction_note(&s,INT32_MAX,u.unit_id,2,p,-1));
    /* Reject non-finite values even fast-math; malformed callback cannot shift. */
    uint32_t nan=0x7fc00000u;float bad;memcpy(&bad,&nan,4);
    p[1]=bad;CHECK(opence_prediction_correct(&s,INT32_MAX,&u,2,p,-1,apply,&c)==-1);p[1]=0;
    u.forward[0]=0;CHECK(opence_prediction_correct(&s,INT32_MAX,&u,2,p,-1,apply,&c)==-1);u.forward[0]=32767;
    u.parts=OPENCE_UNIT_RIDING;CHECK(opence_prediction_correct(&s,INT32_MAX,&u,2,p,-1,apply,&c)==-1);u.parts=0;
    before=s;c.fail=1;u.flags&=(uint8_t)~OPENCE_UNIT_PREDICTED;
    CHECK(opence_prediction_correct(&s,INT32_MAX,&u,2,p,-1,apply,&c)==-1 && !memcmp(&before,&s,sizeof s));
    int16_t packed[3]={1,2,3};float v[3]={.5f,-.5f,100000};
    CHECK(opence_prediction_pack(packed,v,1) && packed[0]==1 && packed[1]==0 && packed[2]==32767);
    v[0]=-100000;v[1]=1;v[2]=-.5f;
    CHECK(opence_prediction_pack(packed,v,1024) && packed[0]==-32767 && packed[1]==1024 && packed[2]==-512);
    v[0]=bad;CHECK(!opence_prediction_pack(packed,v,1024) && packed[0]==-32767);
    printf("opence_prediction: %d failures, %d checks; state=%zu\n",failed,checks,sizeof s);
    return !!failed;
}

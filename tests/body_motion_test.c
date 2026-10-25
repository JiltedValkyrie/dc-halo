#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "body_motion.h"

/* Actual C spring responses for the three review stills; no Python physics copy. */
static void previews(void) {
    const char *names[3]={"idle","hard_turn","landing"};
    for(int scenario=0;scenario<3;scenario++) {
        jig_state_t hip={0};jig_reset(&hip);body_hair_t hair;body_hair_reset(&hair);
        jig_params_t prm=jig_age_params(30), hp=prm;hp.gain*=BODY_HIP_GAIN;hp.limit*=BODY_HIP_LIMIT;
        float yaw=0,z=0,vz=0,best=-1,chosen[7]={0};
        for(int i=0;i<180;i++) {
            const float t=i/60.0f,dt=1.0f/60.0f;
            if(scenario==1) {
                float w=0;
                if(t>=0.2f && t<0.45f)w=4.18879f*(t-.2f)/.25f;
                else if(t>=.45f && t<1.2f)w=4.18879f;
                else if(t>=1.2f && t<1.25f)w=4.18879f*(1.25f-t)/.05f;
                yaw+=w*dt;
            }
            if(scenario==2){float a=t>=.2f&&t<.65f?-1.0387f:t>=.65f&&t<.77f?3.1161f:0;vz+=a*dt;z+=vz*dt;}
            const float co=cosf(yaw),si=sinf(yaw),r[9]={co,-si,0,si,co,0,0,0,1};
            const float pelvis[3]={-.014f*co,-.014f*si,.095f+z},head[3]={BODY_FACE_X*co,BODY_FACE_X*si,BODY_FACE_Z+z};
            const uint32_t ms=(uint32_t)(t*1000+.5f);
            body_hip_step(&hip,pelvis,r,1,ms,&hp);
            body_hair_step(&hair,head,r,1,ms,prm.gain*BODY_HAIR_GAIN,BODY_HAIR_CAP*prm.limit/JIG_L99);
            shz_vec3_t l=body_hip_offset(&hip,0),right=body_hip_offset(&hip,1);
            assert(body_finite(hair.x) && body_finite(hair.v));
            const float score=shz_sqrtf(shz_vec3_dot(l,l))+hair.x*(scenario==1?100.0f:1.0f);
            if(score>best){best=score;chosen[0]=l.x;chosen[1]=l.y;chosen[2]=l.z;chosen[3]=right.x;chosen[4]=right.y;chosen[5]=right.z;chosen[6]=hair.x;}
        }
        printf("%s",names[scenario]);for(int k=0;k<7;k++)printf(" %.9g",chosen[k]);puts("");
    }
}

int main(int argc, char **argv) {
    if(argc==2 && !strcmp(argv[1],"--preview")){previews();return 0;}
    jig_state_t old = {0}, live = {0}, hip = {0};
    jig_reset(&old); jig_reset(&live); jig_reset(&hip);
    body_hair_t hair; body_hair_reset(&hair);
    const float r[9] = {1,0,0,0,1,0,0,0,1};
    jig_params_t jp = jig_age_params(30), hp = jp;
    hp.gain *= BODY_HIP_GAIN; hp.limit *= BODY_HIP_LIMIT;
    float peak = 0, hpeak = 0;
    for (int i = 0; i < 180; i++) {
        const float t = (float)i / 60.0f;
        float p[3] = {0,0,0.13f};
        if (t >= 0.2f && t < 2.0f) p[2] += (0.02f / (1.7f/0.18f)) * sinf(6.2831853f*2.0f*(t-0.2f));
        const uint32_t ms = (uint32_t)(t*1000.0f+0.5f);
        jig_step(&old,p,r,1,ms,&jp);
        body_hip_step(&hip,p,r,1,ms,&hp);
        body_hair_step(&hair,p,r,1,ms,0.1f,BODY_HAIR_CAP);
        assert(body_finite(hair.x) && body_finite(hair.v));
        jig_step(&live,p,r,1,ms,&jp);
        assert(!memcmp(&old,&live,sizeof(old))); /* bit-for-bit chest state */
        for (unsigned side = 0; side < 2; side++) {
            float a[3], b[3]; jig_offset_model(&old,side,a); jig_offset_model(&live,side,b);
            assert(!memcmp(a,b,sizeof(a))); /* bit-for-bit chest offsets */
            shz_vec3_t h = body_hip_offset(&hip,side);
            if (shz_sqrtf(shz_vec3_dot(h,h)) > hp.limit*JIG_CHEST_W+1e-7f) { printf("CAP %g > %g; xyz %g %g %g state limit %g\n",shz_sqrtf(shz_vec3_dot(h,h)),hp.limit*JIG_CHEST_W,h.x,h.y,h.z,hip.limit); return 2; }
            if (fabsf(a[2])>peak) peak=fabsf(a[2]);
            if (fabsf(h.z)>hpeak) hpeak=fabsf(h.z);
        }
    }
    printf("walk chest %.9g hip %.9g ratio %.6g\n",peak,hpeak,hpeak/peak);
    assert(hpeak / peak >= 1.05f && hpeak / peak <= 1.17f);
    /* Freeze: same clock must preserve complete scalar state. */
    body_hair_t frozen=hair;
    const float far[3]={90,90,90};
    body_hair_step(&hair,far,r,1,hair.ms,1,BODY_HAIR_CAP);
    assert(!memcmp(&hair,&frozen,sizeof(hair)));
    body_hair_step(&hair,far,r,1,hair.ms+1,1,BODY_HAIR_CAP);
    assert(hair.x==0 && hair.v==0); /* teleport resets */
    const float invalid[3]={NAN,0,0};
    body_hair_step(&hair,invalid,r,1,hair.ms+1,1,BODY_HAIR_CAP);
    assert(!hair.seeded && hair.x==0 && hair.v==0);
    assert(!body_finite(INFINITY) && !body_finite(NAN) && body_finite(0));
    assert(body_hair_guard(shz_vec3_init(0,0,0.166f),1,0.01f)==0);
    assert(body_hair_guard(shz_vec3_init(0,0.01f,0.151f),1,-1)==0);
    assert(body_hair_guard(shz_vec3_init(0,-0.01f,0.151f),1,0.01f)==0);
    assert(body_hair_guard(shz_vec3_init(0,0.01f,0.151f),1,0.01f)<=BODY_HAIR_CAP);
    uint8_t data[100]={0},part[40]={0}; uint16_t flag=PART_BODY_MOTION,count=2;
    uint32_t off=40; memcpy(part+2,&flag,2);memcpy(part+36,&off,4);memcpy(data+off,&count,2);
    uint16_t ix[2]={0,3};memcpy(data+off+2,ix,4);data[off+6]=127;data[off+7]=255;
    body_weights_t w=body_weights(data,sizeof(data),part,4);assert(w.count==2 && w.weight[1]==255);
    assert(!body_weights(data,44,part,4).count); /* truncated */
    assert(!body_weights(data,sizeof(data),part,3).count); /* bad index */
    off=41;memcpy(part+36,&off,4);assert(!body_weights(data,sizeof(data),part,4).count); /* alignment */
    body_budget_t budget = {0};
    const int first[4] = {1,2,3,4}, next[4] = {5,2,3,4};
    for (uint32_t ms=0; ms<=300; ms+=100) body_budget_select(&budget,first,4,ms);
    assert(budget.slot[0].mix >= 0.999f);
    body_budget_select(&budget,next,4,316);
    assert(budget.slot[0].key==1 && budget.slot[0].mix>0 && budget.slot[0].mix<1);
    body_budget_t paused=budget;
    body_budget_select(&budget,NULL,0,316);
    assert(!memcmp(&budget,&paused,sizeof(budget)));
    for (uint32_t ms=400; ms<=700; ms+=100) {
        body_budget_select(&budget,next,4,ms);
        unsigned count=0;for(unsigned i=0;i<4;i++)count+=budget.slot[i].key!=0;
        assert(count<=4);
    }
    int has_new=0,has_old=0;
    for(unsigned i=0;i<4;i++){has_new|=budget.slot[i].key==5;has_old|=budget.slot[i].key==1;}
    assert(has_new && !has_old);
    puts("body_motion_test: ok");return 0;
}

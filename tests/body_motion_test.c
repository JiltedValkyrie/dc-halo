#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "body_motion.h"

/* Actual C spring responses for the three review stills; no Python physics copy. */
static void previews(void) {
    const char *names[3]={"idle","hard_turn","landing"};
    for(int scenario=0;scenario<3;scenario++) {
        jig_state_t hip={0};jig_reset(&hip);body_hair_t hair;body_hair_reset(&hair);
        jig_params_t prm=jig_age_params(30); const body_tuning_t tune=body_tuning(&prm); jig_params_t hp=tune.hip;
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
            body_hair_step(&hair,head,r,1,ms,tune.hair_gain,tune.hair_cap);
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
    jig_params_t jp = jig_age_params(30), hp = body_tuning(&jp).hip;
    /* the same weight with AGE (her rule 2026-10-25): the hips take the upper pair's params unchanged */
    assert(hp.gain == jp.gain && hp.limit == jp.limit && hp.turn == jp.turn);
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
    assert(hpeak / peak >= 1.0f && hpeak / peak <= 2.0f);   /* same params, the slower pelvis spring answers a walk a little more (1.66) */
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
    /* Flood soft groups: the chest walk's input (a 2 Hz bob of 1.18 % of the height) on a 0.67 high model; the chest above did not move
     * (bit-for-bit pins), the soft walk peak in model heights is 0.6x the chest's (lead spec F1), never over the cap. */
    {
        jig_state_t chest; jig_reset(&chest);
        body_soft_t soft; body_soft_reset(&soft);
        const float S = 0.67f;
        float cpeak = 0, speak = 0;
        for (int i = 0; i < 180; i++) {
            const float t = (float)i / 60.0f;
            float p[3] = {0,0,0.13f}, q[2][3] = {{0,0,0.4f},{0.1f,0,0.4f}};
            if (t >= 0.2f && t < 2.0f) {
                p[2] += (0.02f / (1.7f/0.18f)) * sinf(6.2831853f*2.0f*(t-0.2f));
                q[0][2] += (0.02f / 1.7f) * S * sinf(6.2831853f*2.0f*(t-0.2f));
                q[1][2] = q[0][2];
            }
            const uint32_t ms = (uint32_t)(t*1000.0f+0.5f);
            jig_step(&chest,p,r,1,ms,&jp);
            body_soft_step(&soft,(const float (*)[3])q,2,1,S,ms);
            float a[3]; jig_offset_model(&chest,0,a);
            if (fabsf(a[2]) > cpeak) cpeak = fabsf(a[2]);
            const float o = body_soft_offset(&soft,0);
            assert(fabsf(o) <= BODY_SOFT_CAP + 1e-7f);
            assert(o == body_soft_offset(&soft,1));   /* two groups, same input: same answer */
            if (fabsf(o) > speak) speak = fabsf(o);
        }
        {   /* the soft constants follow the slider anchor's curve age (not the default, which may move): gain and limit both */
            const jig_params_t dp = jig_age_params(JIG_AGE_ANCHOR);
            assert(fabsf(dp.gain / JIG_G30 - BODY_SOFT_DEF_K) < 1e-5f && fabsf(dp.limit / JIG_L30 - BODY_SOFT_DEF_K) < 1e-5f);
            assert(fabsf(BODY_SOFT_CAP - 0.6f * dp.limit * JIG_CHEST_W / JIG_HEIGHT) < 1e-6f);
        }
        printf("walk soft %.9g chest %.9g ratio %.6g\n", speak, cpeak / JIG_HEIGHT, speak / (cpeak / JIG_HEIGHT));
        assert(speak / (cpeak / JIG_HEIGHT) >= 0.57f && speak / (cpeak / JIG_HEIGHT) <= 0.63f);
        assert(BODY_SOFT_FREQ < 0.61f * JIG_FREQ_LZ && BODY_SOFT_ZETA < JIG_ZETA_L);   /* slower and less damped than the upper pair */
        body_soft_t frozen = soft;   /* paused: the same clock keeps everything */
        const float jump[1][3] = {{50,50,50}};
        body_soft_step(&soft,jump,1,1,S,soft.ms);
        assert(!memcmp(&soft,&frozen,sizeof(soft)));
        body_soft_step(&soft,jump,1,1,S,soft.ms+16);   /* a cut (the anchor jumped): reseeds, no push */
        assert(soft.x[0] == 0 && soft.v[0] == 0 && soft.seeded);
        const float still[1][3] = {{50,50,50}};
        body_soft_step(&soft,still,1,1,S,soft.ms+JIG_GAP_MS+1);   /* a long gap reseeds too */
        assert(soft.x[0] == 0 && !soft.have_motion);
        const float bad[1][3] = {{NAN,0,0}};
        body_soft_step(&soft,bad,1,1,S,soft.ms+16);
        assert(!soft.seeded && soft.x[0] == 0);
        body_soft_step(&soft,still,4,1,S,100);   /* more groups than the state has: refused */
        assert(!soft.seeded);
        /* the soft flag rides on the same sparse channel parser */
        uint8_t sdata[64]={0},spart[40]={0}; uint16_t sflag=PART_BODY_MOTION|PART_BODY_SOFT,scount=2; uint32_t soff=32;
        memcpy(spart+2,&sflag,2);memcpy(spart+36,&soff,4);memcpy(sdata+soff,&scount,2);
        uint16_t six[2]={1,2};memcpy(sdata+soff+2,six,4);sdata[soff+6]=(2u<<6)|63u;sdata[soff+7]=(0u<<6)|1u;
        body_weights_t sw=body_weights(sdata,sizeof(sdata),spart,3);
        assert(sw.count==2 && (sw.weight[0]>>6)==2 && (sw.weight[0]&63)==63);
    }
    /* F2: the per-actor roll is a pure function of the seed (a reloaded save rolls the same), about 70 % on, strength 0.6 .. 1.4 */
    {
        unsigned on = 0; float lo = 9, hi = -9;
        for (uint32_t seed = 0; seed < 20000; seed++) {
            float s1, s2;
            const int a = body_soft_pick(seed * 0x9E3779B1u ^ 0x1297u, &s1), b = body_soft_pick(seed * 0x9E3779B1u ^ 0x1297u, &s2);
            assert(a == b && s1 == s2);
            on += (unsigned)a;
            if (s1 < lo) lo = s1;
            if (s1 > hi) hi = s1;
        }
        printf("soft pick on %.1f%% strength %.3f..%.3f\n", on / 200.0f, lo, hi);
        assert(on > 13600 && on < 14400);
        assert(lo >= BODY_SOFT_STRENGTH_LO && hi <= BODY_SOFT_STRENGTH_HI && lo < 0.62f && hi > 1.38f);
        float sa, sb;   /* neighbours differ: a crowd does not move in step */
        unsigned same = 0;
        for (uint32_t seed = 0; seed < 100; seed++) { body_soft_pick(seed, &sa); body_soft_pick(seed + 1, &sb); same += sa == sb; }
        assert(same < 5);
    }
    puts("body_motion_test: ok");return 0;
}

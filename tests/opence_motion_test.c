/* Synthetic BSPs; real collision/mover. No network or gameplay-tick proof. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "actor_mover.c"
#include "mp_motion.h"
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c); return 1; } } while(0)
static float door(void *ctx,const float a[3],const float b[3],float h,float n[3]) {
    (void)ctx;(void)h;
    if(b[0]<=0.75f || b[0]<=a[0])return 1;
    n[0]=-1;n[1]=n[2]=0;return (0.75f-a[0])/(b[0]-a[0]);
}
int main(int argc,char **argv) {
    CHECK(argc==3);
    bipmove_bsp_t bsp={0};
    CHECK(coll_load(argv[1])==0 && bipmove_load_files(&bsp,argv[1],argv[2])==0);
    M.bsp=&bsp;M.on=1;bipmove_kind_default(&M.player,0.2f);
    M.player.height_standing=.7f;M.player.height_crouching=.5f;
    M.player.jump_velocity=.07f;M.player.crouch_transition_time=.2f;M.fallback=M.player;
    const bipmove_player_info_t pi={.run_forward_speed=2.25f,.run_backward_speed=2,
        .run_sideways_speed=2,.sneak_forward_speed=1,.sneak_backward_speed=1,
        .sneak_sideways_speed=1,.run_acceleration=.32f,.sneak_acceleration=.32f,
        .airborne_acceleration=.035f};
    unsigned jumps=0,landings=0;
    for(unsigned clipped=0;clipped<2;clipped++) {
        mp_motion_t local={0},remote={0};
        float p[3]={0,0,1.3f},q[3]={0,0,1.3f};amove_reset_all();
        for(unsigned t=0;t<240;t++) {
            net_action_t a={.yaw=.2f,.pitch=.3f,.throttle_i=t<100?.8f:-.4f,.throttle_j=.2f};
            if(t==40 || t==160)a.flags|=NET_INPUT_JUMP;
            if(t>=60 && t<100)a.flags|=NET_INPUT_CROUCH;
            float impact1,impact2;
            int one=mp_motion_local_step(&local,&a,&pi,&M.player,1,0,p,clipped?door:NULL,NULL,&impact1);
            CHECK(one>=0);
            body_t saved=bodies[AMOVE_PLAYER_BODY];
            int two=mp_motion_step(&remote,1,101,&a,&pi,&M.player,1,0,q,clipped?door:NULL,NULL,&impact2);
            CHECK(one==two && impact1==impact2);
            CHECK(!memcmp(p,q,sizeof p) && !memcmp(&local,&remote,sizeof local));
            CHECK(!memcmp(&saved,&bodies[AMOVE_PLAYER_BODY],sizeof saved));
            jumps+=(one&MP_MOTION_JUMP)!=0;landings+=(one&MP_MOTION_LAND)!=0;
        }
        M.on=0;mp_motion_t saved=local;float before[3];memcpy(before,p,sizeof p);float impact;
        net_action_t a={0};
        CHECK(mp_motion_local_step(&local,&a,&pi,&M.player,1,0,p,NULL,NULL,&impact)==-1);
        CHECK(!memcmp(&saved,&local,sizeof local) && !memcmp(before,p,sizeof p));M.on=1;
    }
    CHECK(jumps && landings);
    printf("PASS local native movement: 480 real steps, jumps=%u landings=%u; state=%zu\n",jumps,landings,sizeof(mp_motion_t));
    M.bsp=NULL;M.on=0;bipmove_free(&bsp);coll_free();return 0;
}
/* Deterministic position claims against actual host-owned bounds. Synthetic
 * tags and motion, not geometry, an SH-4 build, a live peer or an FPS result. */
#include <stdio.h>
#include <stdlib.h>
#include "mp_prediction_host.h"
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c); exit(1); } } while(0)
#define NEAR(a,b) (shz_fabsf((a)-(b)) < .0001f)
static const bipmove_player_info_t pi = {.run_forward_speed=3,.run_backward_speed=2,.run_sideways_speed=2};
static const bipmove_kind_t kind = {.jump_velocity=.08f,.height_standing=.7f,.height_crouching=.5f};
static const float gravity = .0035651792f;
static void claim(mp_prediction_host_t *h, uint32_t tick, uint32_t life, float x, float z, float vx, float vz) {
    h->pending=(mp_input_prediction_t){.tick=tick,.life=life,.pos={x,0,z},.vel={vx,0,vz},.valid=1};
}
static int step(mp_prediction_host_t *h, uint32_t tick, uint32_t life, int ground, float pos[3], float vel[3]) {
    return mp_prediction_host_step(h,tick,life,&pi,&kind,1,gravity,6,ground,0,pos,vel);
}
static void zero_velocity_bounds(void) {
    mp_prediction_host_t h={0};mp_prediction_bound_t bound;
    const bipmove_player_info_t still_pi={0};const bipmove_kind_t still_kind={0};
    const shz_vec3_t zero=shz_vec3_init(0,-0.0f,0);
    for(uint32_t t=1;t<=2;t++) {
        mp_prediction_bound(&h,t,1,&still_pi,&still_kind,1,gravity,1,zero,zero,&bound);
        CHECK(bound.speed==MP_HOST_PREDICTION_MARGIN && bound.rise==1 && bound.rise_speed==0);
        CHECK(h.noted.speeds[0]==0 && h.noted.speeds[1]==0 && h.noted.rises[0]==0);
    }
    /* A purely downward claim has zero across/up magnitude, yet retains its
     * finite falling velocity through reconciliation (also under fast-math). */
    float pos[3]={0},vel[3]={0};claim(&h,3,1,.1f,0,0,-.01f);
    CHECK(step(&h,3,1,1,pos,vel)==MP_HOST_PREDICTION_APPLIED);
    CHECK(NEAR(pos[0],.05f) && vel[0]==0 && vel[1]==0 && vel[2]==-.01f);
}
static void acceptance_and_echo(void) {
    mp_prediction_host_t h={0};float pos[3]={0},vel[3]={0};uint16_t echo=0;
    CHECK(step(&h,1,1,1,pos,vel)==0 && !mp_prediction_host_echo(&h,1,1,&echo));
    claim(&h,65535,1,.1f,0,30,0);
    CHECK(step(&h,20,1,1,pos,vel)==1 && NEAR(pos[0],.05f));
    CHECK(vel[0]>.28f && vel[0]<.30f && NEAR(h.anchor.position.x,.1f));
    CHECK(mp_prediction_host_echo(&h,20,1,&echo) && echo==65535);
    CHECK(mp_prediction_host_echo(&h,21,1,&echo) && echo==0);
    CHECK(mp_prediction_host_echo(&h,22,1,&echo) && echo==1);
    CHECK(!mp_prediction_host_echo(&h,23,1,&echo) && !mp_prediction_host_echo(&h,21,2,&echo));
    claim(&h,65536,1,10,0,0,0);float before=pos[0];
    CHECK(step(&h,21,1,1,pos,vel)==0 && pos[0]==before && !h.echo_valid && !h.pending.valid);
    /* A previous life cannot move the replacement, even with a fresh tick. */
    claim(&h,65537,1,1,0,0,0);CHECK(step(&h,22,2,1,pos,vel)==0 && !h.anchor.valid);
    claim(&h,65538,2,pos[0],0,20,0);vel[0]=.1f;
    CHECK(step(&h,23,2,1,pos,vel)==MP_HOST_PREDICTION_SAME && vel[0]==.1f); /* identical position keeps host velocity */
    CHECK(step(&h,24,0,1,pos,vel)==0 && !h.noted.life && !h.echo_valid);
    uint32_t nan=0x7fc00001u;memcpy(&pos[0],&nan,4);
    const mp_prediction_host_t saved=h;CHECK(step(&h,25,2,1,pos,vel)==-1 && !memcmp(&saved,&h,sizeof h));
}
static void anchored_time_and_speed(void) {
    mp_prediction_host_t h={0};float pos[3]={0},vel[3]={0};
    claim(&h,1,1,0,0,0,0);CHECK(step(&h,1,1,1,pos,vel)==MP_HOST_PREDICTION_SAME);
    /* Inside the 3.5 wu radius, but further than one tick permits. */
    claim(&h,2,1,1,0,0,0);CHECK(step(&h,2,1,1,pos,vel)==0 && pos[0]==0);
    claim(&h,10000,1,3.4f,0,0,0);CHECK(step(&h,2,1,1,pos,vel)==0); /* forged time cannot buy speed */
    claim(&h,0,1,.1f,0,0,0);CHECK(step(&h,3,1,1,pos,vel)==0); /* backward client clock */
    int rejected=0;
    for(uint32_t t=3;t<30;t++) {
        claim(&h,t,1,pos[0]+.4f,0,0,0);
        if(!step(&h,t,1,1,pos,vel)) rejected++;
    }
    CHECK(rejected>0); /* repeated small radius checks cannot enable speed creep */
    /* Host teleport can establish a new anchor without accepting client warps. */
    pos[0]=100;claim(&h,30,1,100.1f,0,0,0);
    CHECK(step(&h,30,1,1,pos,vel)==1 && h.anchor.host_time==30 && NEAR(h.anchor.position.x,100.1f));
    /* Unsigned tick rollover retains the one-tick bound. */
    mp_prediction_host_reset(&h);memset(pos,0,sizeof pos);memset(vel,0,sizeof vel);
    claim(&h,UINT32_MAX,1,0,0,0,0);CHECK(step(&h,UINT32_MAX,1,1,pos,vel)==MP_HOST_PREDICTION_SAME);
    claim(&h,0,1,.3f,0,0,0);CHECK(step(&h,0,1,1,pos,vel)==1 && NEAR(pos[0],.3f));
}
static void height_impulse_and_lift(void) {
    mp_prediction_host_t h={0};float pos[3]={0},vel[3]={0};
    claim(&h,1,1,0,0,0,0);CHECK(step(&h,1,1,1,pos,vel)==MP_HOST_PREDICTION_SAME);
    unsigned rejects=0;
    for(uint32_t t=2;t<=150;t++) {
        /* A hovering client cannot keep the host floating near its position. */
        claim(&h,t,1,0,.1f,0,0);
        if(!step(&h,t,1,0,pos,vel)) rejects++;
    }
    CHECK(rejects>40 && !h.echo_valid);
    claim(&h,151,1,0,.1f,0,0);CHECK(step(&h,151,1,1,pos,vel)>0); /* landing resets height origin */
    mp_prediction_host_reset(&h);pos[0]=pos[2]=0;vel[0]=1;vel[2]=0;
    claim(&h,1,1,.1f,0,30,-30);CHECK(step(&h,1,1,1,pos,vel)==1);
    CHECK(NEAR(vel[0],1) && NEAR(vel[2],-1)); /* actual host impulse allowed, claims bounded */
    for(uint32_t t=2;t<15;t++) {
        vel[0]=1;vel[2]=0;claim(&h,t,1,pos[0]+.3f,0,30,0);
        CHECK(step(&h,t,1,1,pos,vel)==1 && vel[0]<=1.0001f); /* accepted velocity cannot amplify allowance */
    }
    mp_prediction_host_reset(&h);memset(pos,0,sizeof pos);memset(vel,0,sizeof vel);
    claim(&h,1,1,.1f,10,0,0);
    CHECK(mp_prediction_host_step(&h,1,1,&pi,&kind,1,gravity,6,1,1,pos,vel)==1);
    CHECK(pos[2]==0 && h.anchor.position.z==0); /* only host-provided floor context pins height */
    claim(&h,2,1,.1f,10,0,0);CHECK(step(&h,2,1,0,pos,vel)==0);
    mp_prediction_bound_t b={.speed=.3f,.top_height=10};
    CHECK(mp_prediction_fall_bound(&b,gravity,0)>.3f && mp_prediction_fall_bound(&b,gravity,-1000)==2);
}
static void packet_rejection_is_atomic(void) {
    uint8_t wire[NET_MAX_PAYLOAD],original[NET_MAX_PAYLOAD];
    net_input_host_t host={0};mp_input_prediction_t pending={0};
    net_input_t in={.player=1,.weapon=-1,.grenade=-1,.zoom=-1,.tick=1,.host_time=0};
    mp_input_prediction_t p={.tick=1,.life=3,.pos={2,3,4},.vel={-.125f,.25f,0},.valid=1};
    CHECK(mp_input_put(wire,NET_PROTO,&in,7,9,3,&p)==60);
    CHECK(mp_input_take(&host,NET_PROTO,7,9,3,wire,60,5,&pending));
    CHECK(pending.valid && pending.tick==1 && pending.life==3 && pending.pos[1]==3 && pending.vel[0]==-.125f);
    in.tick=2;p.tick=2;CHECK(mp_input_put(wire,NET_PROTO,&in,7,9,3,&p)==60);memcpy(original,wire,60);
    const net_input_host_t saved=host;const mp_input_prediction_t saved_p=pending;
    const unsigned offsets[]={28,32,36,58,59};
    for(unsigned i=0;i<sizeof offsets/sizeof *offsets;i++) {
        wire[offsets[i]]^=0x80;
        CHECK(!mp_input_take(&host,NET_PROTO,7,9,3,wire,60,5,&pending));
        CHECK(!memcmp(&host,&saved,sizeof host) && !memcmp(&pending,&saved_p,sizeof pending));memcpy(wire,original,60);
    }
    const uint32_t bad[]={0x7fc00001,0x7f800000,0xff800000,0x47000001};
    for(unsigned axis=0;axis<3;axis++) for(unsigned n=0;n<sizeof bad/sizeof *bad;n++) {
        net_put32(wire+40+axis*4,bad[n]);
        CHECK(!mp_input_take(&host,NET_PROTO,7,9,3,wire,60,5,&pending));
        CHECK(!memcmp(&host,&saved,sizeof host) && !memcmp(&pending,&saved_p,sizeof pending));memcpy(wire,original,60);
    }
    for(unsigned len=28;len<60;len++) CHECK(!mp_input_take(&host,NET_PROTO,7,9,3,wire,len,5,&pending));
    wire[58]=0;CHECK(!mp_input_take(&host,NET_PROTO,7,9,3,wire,60,5,&pending)); /* disabled must be zero-filled */
    CHECK(mp_input_put(wire,NET_PROTO,&in,7,9,3,NULL)==60);
    CHECK(mp_input_take(&host,NET_PROTO,7,9,3,wire,60,5,&pending) && !pending.valid);
    CHECK(!mp_input_take(&host,NET_PROTO,7,9,3,wire,60,5,&pending)); /* replay */
    p.tick=3;CHECK(mp_input_put(wire,NET_PROTO,&in,7,9,3,&p)==0);
    for(unsigned proto=NET_PROTO_LEGACY;proto<=NET_PROTO_V2;proto++) {
        net_input_host_reset(&host);CHECK(mp_input_put(wire,proto,&in,7,9,3,NULL)==28);
        CHECK(mp_input_take(&host,proto,7,9,3,wire,28,5,&pending) && !pending.valid);
    }
}
int main(void) {
    zero_velocity_bounds();acceptance_and_echo();anchored_time_and_speed();height_impulse_and_lift();packet_rejection_is_atomic();
    puts("PASS host prediction: radius/time/anchor/speed/height bounds, life/wrap/echo, impulse/lift, atomic wire rejection and legacy");
    return 0;
}

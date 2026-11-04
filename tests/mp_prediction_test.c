/* Known delayed-position traces for OpenCE's correction rule. Synthetic
 * positions, not host prediction acceptance or a full network game. */
#include <stdio.h>
#include <stdlib.h>
#include "mp_prediction.h"
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#c); exit(1); } } while(0)
static net_snap_player_t state(float x, uint16_t tick) {
    net_snap_player_t s={.flags=NET_SNAP_ALIVE|NET_SNAP_PLACED|NET_SNAP_PREDICTED,
        .pos={x,0,0},.predicted_time=tick}; return s;
}
static void delayed_echo(void) {
    mp_prediction_t p;mp_prediction_reset(&p,1);
    float old[3]={5,0,0},now[3]={8,0,0};
    CHECK(mp_prediction_note(&p,10,1,old,-1));
    CHECK(mp_prediction_note(&p,11,1,now,-1));
    net_snap_player_t s=state(5,10);
    CHECK(mp_prediction_correct(&p,12,1,&s,-1,now)==0 && now[0]==8 && p.round_trip==2);
    s.pos[0]=10;
    CHECK(mp_prediction_correct(&p,14,1,&s,-1,now)==1 && now[0]==13);
    CHECK(p.own[10].pos[0]==10 && p.own[11].pos[0]==13 && p.round_trip==2.25f);
    CHECK(mp_prediction_correct(&p,14,1,&s,-1,now)==0 && now[0]==13); /* no double correction */
    s.pos[0]=13; /* exactly the 3 wu tolerance: keep motion */
    CHECK(mp_prediction_correct(&p,14,1,&s,-1,now)==0 && now[0]==13);
    s.flags&=(uint8_t)~NET_SNAP_PREDICTED;s.pos[0]=20;
    CHECK(mp_prediction_correct(&p,14,1,&s,-1,now)==1 && now[0]==20);
    CHECK(p.own[10].pos[0]==10); /* fallback is not an acknowledged history shift */
}
static void gaps_lives_wrap(void) {
    mp_prediction_t p;mp_prediction_reset(&p,7);float x[3]={4,0,0};
    CHECK(mp_prediction_note(&p,20,7,x,-1));
    x[0]=6;CHECK(mp_prediction_note(&p,26,7,x,-1));
    CHECK(p.own[24].life==0); /* six-tick frame did not invent four intermediate positions */
    net_snap_player_t s=state(10,24);x[0]=30;
    CHECK(mp_prediction_correct(&p,27,7,&s,-1,x)==1 && x[0]==10);
    x[0]=12;CHECK(!mp_prediction_note(&p,26,7,x,-1) && p.own[26].pos[0]==6);
    CHECK(!mp_prediction_note(&p,25,7,x,-1));
    CHECK(mp_prediction_note(&p,84,7,x,-1)); /* evicts tick 20 */
    s=state(20,20);x[0]=30;
    CHECK(mp_prediction_correct(&p,85,7,&s,-1,x)==1 && x[0]==20);
    CHECK(mp_prediction_correct(&p,85,8,&s,-1,x)==-1);
    /* A sampling gap must not make an old, unoverwritten slot live forever. */
    mp_prediction_reset(&p,7);x[0]=5;CHECK(mp_prediction_note(&p,10,7,x,-1));
    x[0]=12;s=state(20,10);
    CHECK(mp_prediction_correct(&p,100,7,&s,-1,x)==1 && x[0]==20);
    CHECK(mp_prediction_note(&p,1,8,x,-1));CHECK(p.own[84&63].life==0);
    mp_prediction_reset(&p,8);x[0]=1;
    CHECK(mp_prediction_note(&p,UINT32_MAX-1,8,x,-1));
    x[0]=3;CHECK(mp_prediction_note(&p,0,8,x,-1));
    s=state(6,65534);
    CHECK(mp_prediction_correct(&p,1,8,&s,-1,x)==1 && x[0]==8 && p.round_trip==3);
    CHECK(!mp_prediction_note(&p,UINT32_MAX,8,x,-1));
    /* Future low-16 echo has no matching full tick, so use the fallback. */
    s=state(20,2);CHECK(mp_prediction_correct(&p,1,8,&s,-1,x)==1 && x[0]==20);
}
static void lift_and_invalid(void) {
    mp_prediction_t p;mp_prediction_reset(&p,1);float pos[3]={0,0,0};
    CHECK(mp_prediction_note(&p,1,1,pos,7));
    net_snap_player_t s=state(0,1);s.pos[2]=4;
    CHECK(mp_prediction_correct(&p,2,1,&s,7,pos)==0 && pos[2]==0);
    CHECK(mp_prediction_correct(&p,2,1,&s,-1,pos)==1 && pos[2]==4); /* jumped off */
    mp_prediction_reset(&p,1);memset(pos,0,sizeof pos);CHECK(mp_prediction_note(&p,1,1,pos,7));
    CHECK(mp_prediction_correct(&p,2,1,&s,8,pos)==1 && pos[2]==4); /* another platform */
    mp_prediction_reset(&p,1);memset(pos,0,sizeof pos);CHECK(mp_prediction_note(&p,1,1,pos,7));
    s.pos[0]=4;CHECK(mp_prediction_correct(&p,2,1,&s,7,pos)==1 && pos[0]==4 && pos[2]==4);
    const mp_prediction_t saved=p;const float saved_pos[3]={4,0,4};
    for(unsigned i=0;i<3;i++) {
        s=state(0,1);const uint32_t bits=i==0 ? 0x7fc00001u : i==1 ? 0x7f800000u : 0xff800000u;
        memcpy(&s.pos[0],&bits,4);
        CHECK(mp_prediction_correct(&p,2,1,&s,7,pos)==-1 && !memcmp(pos,saved_pos,sizeof pos));
        CHECK(!mp_prediction_note(&p,3,1,s.pos,-1) && !memcmp(&p,&saved,sizeof p));
    }
    s=state(NET_SNAP_WORLD_BOUND+1,1);CHECK(mp_prediction_correct(&p,2,1,&s,-1,pos)==-1);
    s=state(8,1);s.flags=NET_SNAP_ALIVE;CHECK(mp_prediction_correct(&p,2,1,&s,-1,pos)==-1);
    /* Finite host point but an out-of-world relative target: reject atomically. */
    mp_prediction_reset(&p,1);pos[0]=0;pos[1]=pos[2]=0;CHECK(mp_prediction_note(&p,1,1,pos,-1));
    pos[0]=NET_SNAP_WORLD_BOUND;s=state(4,1);const mp_prediction_t before=p;
    CHECK(mp_prediction_correct(&p,2,1,&s,-1,pos)==-1 && pos[0]==NET_SNAP_WORLD_BOUND);
    CHECK(!memcmp(&p,&before,sizeof p));
    const uint32_t nan=0x7fc00001u;memcpy(&pos[0],&nan,4);s=state(10,1);
    CHECK(mp_prediction_correct(&p,2,1,&s,-1,pos)==1 && pos[0]==10); /* repair invalid local state */
}
int main(void) {
    delayed_echo();gaps_lives_wrap();lift_and_invalid();
    puts("PASS prediction history: retained movement, no double correction, gaps/life/wrap, lifts and invalid states");
    return 0;
}

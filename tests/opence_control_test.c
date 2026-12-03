/* Actual adapter/codec, synthetic accepted-world facts; not a gameplay proof. */
#include "net/opence_control.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
static int checks, failed;
#define CHECK(x) do { ++checks; if (!(x)) { ++failed; printf("FAIL %d %s\n",__LINE__,#x); } } while(0)
static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | (uint16_t)p[1]<<8); }
static uint32_t u32(const uint8_t *p) { return p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24; }
static float real32(const uint8_t *p) { uint32_t u=u32(p);float f;memcpy(&f,&u,4);return f; }
static void alive(opence_player_state_t *p) {
    memset(p,0,sizeof *p);p->active=1;p->content_revision=9;p->local_slot=1;
    p->count=2;p->roster[0]=3;p->roster[1]=17;
    opence_player_inbox_t *b=&p->player[1];
    b->valid=OPENCE_PLAYER_CLOCK|OPENCE_PLAYER_BOUND|OPENCE_PLAYER_POSE|OPENCE_PLAYER_VITALITY;
    b->unit.player=17;b->native_id=0x12340042;b->unit.unit_id=b->native_id;
    b->local_generation=7;b->host_tick=900;
    b->unit.flags=OPENCE_UNIT_ALIVE|OPENCE_UNIT_PLACED;
}
int main(void) {
    opence_control_t s,before;
    opence_player_state_t p;alive(&p);
    controls_out_t co={0};
    opence_control_sample_t v={.generation=4,.observed_host_tick=900,.yaw=1.0f,.pitch=-0.2f,.weapon=1,.grenade=0,.zoom=-1};
    uint8_t frame[64];opence_control_reset(&s);
    CHECK(opence_control_complete(&s,100)==0);
    CHECK(!opence_control_take(&s,frame,sizeof frame));
    co.value[ACT_FORWARD]=1;co.value[ACT_STRAFE_LEFT]=1;co.value[ACT_FIRE]=0.75f;
    co.held=(1u<<ACT_FIRE)|(1u<<ACT_RELOAD)|(1u<<ACT_GRENADE);
    co.pressed=co.held|(1u<<ACT_JUMP)|(1u<<ACT_MELEE);
    CHECK(opence_control_sample(&s,&p,&co,&v)==1);
    CHECK(!opence_control_take(&s,frame,sizeof frame)); /* sample alone is not a tick */
    CHECK(opence_control_complete(&s,100)==1);
    memset(frame,0xcd,sizeof frame);
    CHECK(!opence_control_take(&s,frame,59) && frame[0]==0xcd);
    CHECK(opence_control_take(&s,frame,sizeof frame)==60);
    CHECK(frame[60]==0xcd && frame[2]==OPENCE_DIST_INPUTS && frame[3]==1);
    CHECK(u32(frame+4)==101 && frame[8]==17 && u32(frame+12)==100 && u32(frame+16)==900);
    const uint32_t expected=64u|128u|2048u|4096u|8192u|2u;
    CHECK(u32(frame+20)==expected && u16(frame+52)==expected);
    CHECK(u16(frame+54)==0 && u16(frame+56)==0 && u16(frame+58)==0);
    CHECK(real32(frame+32)>0.706f && real32(frame+32)<0.708f);
    CHECK(real32(frame+36)>0.706f && real32(frame+36)<0.708f);
    CHECK(real32(frame+40)==0.75f && u16(frame+44)==1 && u16(frame+48)==65535u);
    printf("mapped=%u\n",u32(frame+20));
    CHECK(!opence_control_take(&s,frame,sizeof frame)); /* no duplicate send */
    before=s;CHECK(opence_control_complete(&s,100)==-1 && !memcmp(&before,&s,sizeof s));
    CHECK(opence_control_complete(&s,102)==-1 && !memcmp(&before,&s,sizeof s));
    CHECK(opence_control_complete(&s,99)==-1 && !memcmp(&before,&s,sizeof s));
    memset(&co,0,sizeof co);co.value[ACT_BACK]=0.5f;
    CHECK(opence_control_sample(&s,&p,&co,&v)==1);
    CHECK(opence_control_complete(&s,101)==1);
    CHECK(opence_control_take(&s,frame,sizeof frame)==60);
    CHECK(u32(frame+4)==102 && u32(frame+12)==101);
    CHECK(u16(frame+52)==0 && u16(frame+54)==expected && real32(frame+32)==-0.5f);
    /* A press in a zero-tick frame is retained once, with its actual pull. */
    co.pressed=1u<<ACT_FIRE;co.value[ACT_FIRE]=0.4f;
    CHECK(opence_control_sample(&s,&p,&co,&v)==1);
    memset(&co,0,sizeof co);CHECK(opence_control_sample(&s,&p,&co,&v)==1);
    CHECK(opence_control_complete(&s,102)==1);
    CHECK(opence_control_take(&s,frame,sizeof frame)==60 && u16(frame+52)==2048u && real32(frame+40)==0.4f);
    CHECK(opence_control_complete(&s,103)==1); /* real catch-up tick, not invented by adapter */
    CHECK(opence_control_take(&s,frame,sizeof frame)==60 && u16(frame+52)==2048u && u16(frame+54)==2048u);
    /* Blocked controls cancel pending presses, but completed history stays real. */
    co.pressed=(1u<<ACT_MELEE)|(1u<<ACT_JUMP);CHECK(opence_control_sample(&s,&p,&co,&v)==1);
    v.blocked=1;CHECK(opence_control_sample(&s,&p,&co,&v)==1);
    CHECK(!opence_control_take(&s,frame,sizeof frame));
    CHECK(opence_control_complete(&s,104)==1 && opence_control_take(&s,frame,sizeof frame)==60);
    CHECK(u32(frame+20)==0 && u16(frame+52)==0 && u16(frame+54)==2048u && real32(frame+40)==0);
    memset(&co,0,sizeof co);v.blocked=0;
    CHECK(opence_control_sample(&s,&p,&co,&v)==1 && opence_control_complete(&s,105)==1);
    CHECK(opence_control_take(&s,frame,sizeof frame)==60 && u16(frame+52)==0 && u16(frame+54)==0);
    /* Native local PLAYER input survives absent/dead unit and replacement. */
    p.player[1].native_id+=0x10000;p.player[1].unit.unit_id=p.player[1].native_id;
    CHECK(opence_control_sample(&s,&p,&co,&v)==1 && s.clock);
    CHECK(opence_control_complete(&s,106)==1);
    p.player[1].local_generation++;
    CHECK(opence_control_sample(&s,&p,&co,&v)==1 && s.clock);
    CHECK(opence_control_complete(&s,107)==1);
    memset(&p.player[1],0,sizeof p.player[1]);
    CHECK(opence_control_sample(&s,&p,&co,&v)==1 && s.clock);
    CHECK(opence_control_complete(&s,108)==1);
    v.generation++;
    CHECK(opence_control_sample(&s,&p,&co,&v)==1 && !s.clock);
    CHECK(opence_control_complete(&s,700)==1);
    p.content_revision++;
    CHECK(opence_control_sample(&s,&p,&co,&v)==1 && !s.clock);
    CHECK(opence_control_complete(&s,800)==1);
    p.player[1].valid &= (uint8_t)~OPENCE_PLAYER_VITALITY;
    CHECK(opence_control_sample(&s,&p,&co,&v)==1 && s.valid);
    CHECK(opence_control_complete(&s,801)==1);
    p.player[1].unit.parts=OPENCE_UNIT_RIDING;
    CHECK(opence_control_sample(&s,&p,&co,&v)==1); /* runtime rejects unsupported vehicle, clock/input separate */
    opence_control_reset(&s);
    alive(&p);v.pickup_swap=1;co.held=1u<<ACT_RELOAD;
    CHECK(opence_control_sample(&s,&p,&co,&v)==1 && opence_control_complete(&s,20)==1);
    CHECK(opence_control_take(&s,frame,sizeof frame)==60 && u32(frame+20)==(64u|16384u));
    co.held=0;CHECK(opence_control_sample(&s,&p,&co,&v)==1 && opence_control_complete(&s,21)==1);
    CHECK(opence_control_take(&s,frame,sizeof frame)==60 && u32(frame+20)==0);
    co.held=1u<<ACT_JUMP;co.pressed=0;
    CHECK(opence_control_sample(&s,&p,&co,&v)==1 && opence_control_complete(&s,22)==1);
    CHECK(opence_control_take(&s,frame,sizeof frame)==60 && u32(frame+20)==2);
    /* Raw history repeats across catch-up; only native one-shot simulation flags latch. */
    opence_player_input_t action;
    memset(&co,0,sizeof co);co.held=1u<<ACT_RELOAD;co.pressed=1u<<ACT_MELEE;
    CHECK(opence_control_sample(&s,&p,&co,&v)==1);
    before=s;CHECK(opence_control_action(&s,&action)==1 && (action.controls&128u) && !memcmp(&before,&s,sizeof s));
    CHECK(opence_control_complete(&s,23)==1);
    CHECK(opence_control_action(&s,&action)==1 && !(action.controls&(64u|128u)));
    CHECK(opence_control_complete(&s,24)==1 && s.completed.buttons[0]==(64u|128u|16384u));
    CHECK(s.completed.buttons[1]==s.completed.buttons[0]);
    /* Clock correction is not a simulated tick: preserve history/latch, need new sample. */
    const uint16_t history=s.completed.buttons[0], latch=s.latched;
    CHECK(opence_control_rebase(&s,1000)==1 && s.completed.buttons[0]==history && s.latched==latch);
    CHECK(!opence_control_action(&s,&action) && !opence_control_complete(&s,1000));
    CHECK(!opence_control_take(&s,frame,sizeof frame));
    memset(&co,0,sizeof co);
    CHECK(opence_control_sample(&s,&p,&co,&v)==1);
    before=s;CHECK(opence_control_complete(&s,999)==-1 && !memcmp(&before,&s,sizeof s));
    CHECK(opence_control_complete(&s,1000)==1 && s.completed.buttons[1]==history);
    CHECK(opence_control_rebase(&s,1000)==-1);
    /* Held clock clears prior frame accumulation without adding fake history. */
    co.held=1u<<ACT_FIRE;co.value[ACT_FIRE]=.7f;
    CHECK(opence_control_sample(&s,&p,&co,&v)==1);
    memset(&co,0,sizeof co);v.clock_held=1;
    CHECK(opence_control_sample(&s,&p,&co,&v)==1);
    CHECK(opence_control_action(&s,&action)==1 && action.controls==0 && action.trigger==0);
    v.clock_held=0;
    /* Last representable post-tick header. Rejected overflow preserves the
     * prior pending frame and button history; no fabricated wrapping tick. */
    opence_control_reset(&s);
    CHECK(opence_control_sample(&s,&p,&co,&v)==1);
    before=s;
    CHECK(opence_control_complete(&s,INT32_MAX)==-1 && !memcmp(&before,&s,sizeof s));
    CHECK(opence_control_complete(&s,INT32_MAX-1)==1);
    before=s;
    CHECK(opence_control_complete(&s,INT32_MAX)==-1 && !memcmp(&before,&s,sizeof s));
    CHECK(opence_control_take(&s,frame,sizeof frame)==60);
    CHECK(u32(frame+4)==INT32_MAX && u32(frame+12)==INT32_MAX-1u);
    CHECK(!opence_control_take(&s,frame,sizeof frame));
    uint32_t nan=0x7fc00000u;memcpy(&co.value[ACT_FORWARD],&nan,4);
    CHECK(opence_control_sample(&s,&p,&co,&v)==-1 && !s.valid);
    memset(&co,0,sizeof co);v.weapon=4;
    CHECK(opence_control_sample(&s,&p,&co,&v)==-1);
    v.weapon=-1;v.generation=0;CHECK(opence_control_sample(&s,&p,&co,&v)==-1);
    /* F-MP-LOBBY-L4: roster sizes: 0 players is no roster (0, state reset), 1 (the lone player of a dedicated server) and 16 sample, 17, a local slot past
     * the roster and one body twice are no roster */
    {
        opence_player_state_t q;opence_control_sample_t w={.generation=4,.observed_host_tick=900,.yaw=1.0f,.pitch=-0.2f,.weapon=1,.grenade=0,.zoom=-1};
        memset(&co,0,sizeof co);
        alive(&q);q.count=1;q.local_slot=0;q.roster[0]=17;q.player[0]=q.player[1];opence_control_reset(&s);
        CHECK(opence_control_sample(&s,&q,&co,&w)==1 && s.valid && s.slot==0 && s.sampled.player==17);
        alive(&q);q.count=0;q.local_slot=0;opence_control_reset(&s);CHECK(opence_control_sample(&s,&q,&co,&w)==0 && !s.valid);
        alive(&q);q.count=1;q.local_slot=1;opence_control_reset(&s);CHECK(opence_control_sample(&s,&q,&co,&w)==0 && !s.valid);
        alive(&q);q.roster[0]=q.roster[1];opence_control_reset(&s);CHECK(opence_control_sample(&s,&q,&co,&w)==0 && !s.valid);
        alive(&q);q.count=OPENCE_PLAYER_SLOTS;q.local_slot=OPENCE_PLAYER_SLOTS-1;
        for(unsigned i=0;i<OPENCE_PLAYER_SLOTS;i++)q.roster[i]=(uint8_t)(30+i);
        q.player[OPENCE_PLAYER_SLOTS-1]=q.player[1];q.player[OPENCE_PLAYER_SLOTS-1].unit.player=q.roster[OPENCE_PLAYER_SLOTS-1];
        opence_control_reset(&s);CHECK(opence_control_sample(&s,&q,&co,&w)==1 && s.slot==OPENCE_PLAYER_SLOTS-1 && s.sampled.player==30+OPENCE_PLAYER_SLOTS-1);
        q.count=OPENCE_PLAYER_SLOTS+1;opence_control_reset(&s);CHECK(opence_control_sample(&s,&q,&co,&w)==0 && !s.valid);
    }
    printf("opence_control: %d failures, %d checks; state=%zu\n",failed,checks,sizeof s);
    return failed?1:0;
}

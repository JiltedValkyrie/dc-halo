/* Synthetic lifecycle tests using the REAL pinned native session C codec.
 * These tests do not instantiate the DCE level/renderer or Chupathingy. */
#include "copyleft/chupathingy_flow.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(x) do { ++checks; if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); } } while (0)
typedef struct { int verify, load, world, ticks, cancels, events, vresult, lresult, eresult;
    chupa_receipt_t cancelled; } fixture_t;
static int verify(void *v,const opence_session_t *s,chupa_receipt_t r) {
    fixture_t *x=v; ++x->verify; CHECK(s->revision==r.revision); return x->vresult;
}
static int load(void *v,const opence_session_t *s,chupa_receipt_t r) {
    fixture_t *x=v; ++x->load; CHECK(s->phase==OPENCE_LOADING && s->revision==r.revision);return x->lresult;
}
static int event(void *v,unsigned medium,const opence_session_event_t *e,chupa_receipt_t r) {
    fixture_t *x=v;(void)medium;(void)e;CHECK(r.generation && r.revision);++x->events;return x->eresult;
}
static int world(void *v,chupa_receipt_t r){ (void)r; return ((fixture_t*)v)->world; }
static int tick(void *v,int32_t t,chupa_receipt_t r){CHECK(t>=0 && r.generation);++((fixture_t*)v)->ticks;return 1;}
static void cancel(void *v,chupa_receipt_t r){fixture_t*x=v;++x->cancels;x->cancelled=r;}
static const chupa_flow_ops_t ops={verify,load,event,world,tick,cancel};
static void b16(unsigned char*p,unsigned v){p[0]=(unsigned char)(v>>8);p[1]=(unsigned char)v;}
static void l16(unsigned char*p,unsigned v){p[0]=(unsigned char)v;p[1]=(unsigned char)(v>>8);}
static void settings_bytes(unsigned char b[OPENCE_SESSION_SETTINGS_BYTES],unsigned local) {
    memset(b,0,OPENCE_SESSION_SETTINGS_BYTES);
    memcpy(b+36,"levels\\test\\bloodgulch\\bloodgulch",34);
    b[188]=2; b[269]=1; b[270]=2; l16(b+274,2);
    for(unsigned i=0;i<128;i++){b[276+i*68+64]=255;b[8982+i*32+28]=255;}
    b[276+64]=0;b[276+68+64]=1;l16(b+8980,local?2:1);
    unsigned char*p=b+8982; p[0]='P';p[28]=0;p[29]=0;p[31]=0;
    if(local){p+=32;p[0]='D';p[28]=1;p[29]=0;p[31]=1;}
}
static void feed(chupa_flow_t *f,const void*p,size_t n,unsigned chunk,uint32_t now) {
    size_t at=0;
    while(at<n){size_t count=n-at;if(count>chunk)count=chunk;size_t used=0;opence_session_event_t e;
        int r=opence_session_feed(f->session,(const unsigned char*)p+at,count,&used,&e);
        CHECK(r>=0 && used>0 && used<=count);at+=used;
        if(r)CHECK(chupa_flow_event(f,0,&e,now)>=0);
    }
}
static void send_request(chupa_flow_t*f,unsigned wanted,uint32_t now){int req=-1;unsigned char b[350];
    CHECK(chupa_flow_poll(f,now,&req)>=0);CHECK(req==(int)wanted);
    CHECK(opence_session_prepare(f->session,wanted,b,sizeof b)>0);
    CHECK(opence_session_sent(f->session));
}
static void record(chupa_flow_t*f,unsigned local,uint32_t now){unsigned char b[OPENCE_SESSION_SETTINGS_BYTES];settings_bytes(b,local);
    for(unsigned off=0;off<sizeof b;){unsigned take=(unsigned)sizeof b-off;if(take>3584)take=3584;
        unsigned char p[3594]={0};b16(p,(3594u<<4)|12u);p[2]=1;b16(p+3,sizeof b);b16(p+5,off);b16(p+7,take);
        memcpy(p+9,b+off,take);p[3593]=6;feed(f,p,sizeof p,17,now);off+=take;
    }
}
static void start(chupa_flow_t*f,opence_session_t*s,fixture_t*x,int admission){
    memset(f,0,sizeof *f);memset(x,0,sizeof *x);x->vresult=x->lresult=x->eresult=1;
    const unsigned char token[16]={1};CHECK(opence_session_init(s,"DCE","Player",token));
    CHECK(chupa_flow_begin(f,1,1,s,admission?NULL:&ops,x,1,0,admission)==1);
    send_request(f,OPENCE_REQUEST_JOIN,1);
    unsigned char accepted[10]={0,0,1,0,0,0,42,0,1,4};b16(accepted,(10u<<4)|12u);feed(f,accepted,10,1,2);
    send_request(f,OPENCE_REQUEST_SETTINGS,3);record(f,0,4);
    send_request(f,OPENCE_REQUEST_PLAYER,5);record(f,1,6);
}
static void play(chupa_flow_t*f,opence_session_t*s,fixture_t*x){
    start(f,s,x,0);send_request(f,OPENCE_REQUEST_PRECACHE,7);send_request(f,OPENCE_REQUEST_START,8);
    unsigned char begin[6]={0,0,1,0,0,8};b16(begin,(6u<<4)|12u);feed(f,begin,6,2,9);
    CHECK(f->phase==CHUPA_LOAD);send_request(f,OPENCE_REQUEST_LOADED,10);
    /* packet20 can follow LOADED in the SAME transport poll. */
    unsigned char clock[8]={0};opence_session_event_t e={OPENCE_EVENT_PACKET,20,clock,sizeof clock};
    CHECK(chupa_flow_event(f,0,&e,10)==1);CHECK(f->phase==CHUPA_SYNC);
    int req;CHECK(chupa_flow_poll(f,11,&req)==0);CHECK(req==-1);
    CHECK(chupa_flow_tick(f,f->receipt,0)<0);x->world=CHUPA_WORLD_SYNCED;
    CHECK(chupa_flow_poll(f,12,&req)==1);CHECK(f->phase==CHUPA_PLAY);
}
int main(void){
    chupa_flow_t f={0};opence_session_t s;fixture_t x;int req;
    /* OFF touches no native session, callbacks or sockets even with bad args. */
    CHECK(chupa_flow_begin(&f,0,0,NULL,NULL,NULL,0,0,0)==0);CHECK(f.phase==CHUPA_OFF);
    CHECK(chupa_flow_poll(&f,UINT32_MAX,&req)==0 && req==-1);
    CHECK(chupa_flow_begin(&f,1,0,NULL,NULL,NULL,1,0,0)<0 && f.reason==CHUPA_UNAVAILABLE);
    chupa_flow_stop(&f,0);const unsigned char token[16]={0};CHECK(opence_session_init(&s,"DCE","Player",token));
    CHECK(chupa_flow_begin(&f,1,1,&s,NULL,NULL,1,0,0)<0 && f.reason==CHUPA_GAME_BINDING);
    start(&f,&s,&x,1);CHECK(chupa_flow_poll(&f,7,&req)==0 && req==-1);
    CHECK(!s.precached && !s.loaded_revision && !x.verify && !x.load);
    CHECK(chupa_flow_begin(&f,0,1,NULL,NULL,NULL,0,0,0)<0);CHECK(f.phase==CHUPA_ROSTER);
    chupa_flow_stop(&f,CHUPA_CANCELLED);CHECK(!x.cancels);
    CHECK(opence_session_init(&s,"DCE","Player",token));
    CHECK(chupa_flow_begin(&f,1,1,&s,&ops,&x,1,0,0)<0); /* no generation reuse */
    CHECK(chupa_flow_begin(&f,1,1,&s,&ops,&x,2,0,0)==1);chupa_flow_stop(&f,0);
    /* Full synthetic wire lifecycle with real C session and bounded fragments. */
    play(&f,&s,&x);CHECK(x.verify==1 && x.load==1 && x.events==1);
    CHECK(chupa_flow_tick(&f,f.receipt,37)==1);CHECK(chupa_flow_tick(&f,f.receipt,38)==1);
    CHECK(x.ticks==2);chupa_receipt_t stale=f.receipt;stale.generation++;
    CHECK(chupa_flow_tick(&f,stale,39)<0 && x.ticks==2 && f.phase==CHUPA_PLAY);
    CHECK(chupa_flow_rebase(&f,f.receipt,50)==1);CHECK(chupa_flow_tick(&f,f.receipt,50)==1);
    CHECK(chupa_flow_tick(&f,f.receipt,50)<0 && f.reason==CHUPA_TICK_ORDER);
    CHECK(!x.cancels);CHECK(chupa_flow_poll(&f,13,&req)<0 && x.cancels==1);
    chupa_flow_stop(&f,0);CHECK(x.cancels==1);
    play(&f,&s,&x);x.world=CHUPA_WORLD_ENDED;CHECK(chupa_flow_poll(&f,14,&req)==0);
    CHECK(f.phase==CHUPA_ENDED && f.reason==CHUPA_OK && x.cancels==1);
    /* Content checks and load success are never inferred from a host packet. */
    start(&f,&s,&x,0);x.vresult=0;CHECK(chupa_flow_poll(&f,7,&req)==0 && req==-1);
    CHECK(f.phase==CHUPA_VERIFY && !s.content_revision);
    CHECK(chupa_flow_poll(&f,60007,&req)<0 && f.reason==CHUPA_TIMEOUT);
    chupa_flow_stop(&f,0);CHECK(x.cancels==1);
    start(&f,&s,&x,0);x.vresult=-1;CHECK(chupa_flow_poll(&f,7,&req)<0 && !s.precached);chupa_flow_stop(&f,0);
    start(&f,&s,&x,0);send_request(&f,OPENCE_REQUEST_PRECACHE,7);
    /* Identical settings repeat preserves real checked receipt. */
    const unsigned rev=s.revision;record(&f,1,8);CHECK(s.revision==rev);
    send_request(&f,OPENCE_REQUEST_START,9);CHECK(x.verify==1);
    /* New rules invalidate the old pending operation; old receipt canceled. */
    s.revision++;s.content_revision=0;s.precached=0;s.start_requested=0;
    opence_session_event_t ev={OPENCE_EVENT_SETTINGS,6,NULL,0};CHECK(chupa_flow_event(&f,0,&ev,10)==1);
    CHECK(chupa_flow_poll(&f,11,&req)>=0);CHECK(x.cancels==1 && x.verify==2);
    chupa_flow_stop(&f,0);CHECK(x.cancels==2);
    play(&f,&s,&x);s.settings_bytes=0;CHECK(chupa_flow_tick(&f,f.receipt,1)<0 && !x.ticks);
    chupa_flow_stop(&f,0);
    play(&f,&s,&x);ev=(opence_session_event_t){OPENCE_EVENT_PACKET,21,NULL,0};
    CHECK(chupa_flow_event(&f,0,&ev,13)<0 && f.reason==CHUPA_UNSUPPORTED_EVENT);chupa_flow_stop(&f,0);
    play(&f,&s,&x);x.eresult=0;ev=(opence_session_event_t){OPENCE_EVENT_DISTRIBUTED,0,NULL,0};
    CHECK(chupa_flow_event(&f,1,&ev,13)<0);chupa_flow_stop(&f,0);
    play(&f,&s,&x);CHECK(chupa_flow_tick(&f,f.receipt,INT32_MAX)<0);chupa_flow_stop(&f,0);
    play(&f,&s,&x);f.entered_ms=UINT32_MAX-10;f.phase=CHUPA_SYNC;x.world=0;
    CHECK(chupa_flow_poll(&f,CHUPA_SYNC_MS,&req)<0 && f.reason==CHUPA_TIMEOUT);chupa_flow_stop(&f,0);
    play(&f,&s,&x);ev=(opence_session_event_t){OPENCE_EVENT_CLOSED,9,NULL,0};
    CHECK(chupa_flow_event(&f,0,&ev,13)<0 && f.reason==CHUPA_DISCONNECTED);chupa_flow_stop(&f,0);
    CHECK(chupa_flow_reason(255)[0]);
    printf("PASS %u assertions; flow=%zu session=%zu bytes; synthetic lifecycle only\n",checks,sizeof f,sizeof s);
    return 0;
}

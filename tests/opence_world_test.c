/* Portable constructor seam fixtures: NOT native/Dreamcast gameplay evidence. */
#include "net/opence_world.h"
#include <stdio.h>
#include <string.h>
static unsigned checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; printf("FAIL %d: %s\n",__LINE__,#x); } } while(0)
typedef struct { unsigned creates,changes,deletes,states,units,unit_slots,records,last_kind; int refuse; uint8_t bytes[128+4*12]; } fixture_t;
static void put16(uint8_t *p,uint16_t x) { p[0]=(uint8_t)x;p[1]=(uint8_t)(x>>8); }
static void put32(uint8_t *p,uint32_t x) { for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(x>>(i*8)); }
static void putf(uint8_t *p,float f) { uint32_t x;memcpy(&x,&f,4);put32(p,x); }
static int read_content(void *u,uint32_t off,void *out,size_t size) {
    fixture_t *f=u;if(off>sizeof f->bytes || size>sizeof f->bytes-off)return 0;
    memcpy(out,f->bytes+off,size);return 1;
}
static int create(void *u,const opence_world_definition_t *d,const opence_object_change_t *c,uint16_t *h) {
    fixture_t *f=u;(void)d;if(f->refuse)return 0;f->creates++;*h=(uint16_t)((uint32_t)c->object_id&65535u);return 1;
}
static int change(void *u,const opence_world_object_t *b,const opence_object_change_t *c) { (void)b;(void)c;((fixture_t*)u)->changes++;return 1; }
static int destroy(void *u,const opence_world_object_t *b) { (void)b;((fixture_t*)u)->deletes++;return 1; }
static int state(void *u,const opence_world_object_t *b,const opence_object_state_t *s) { (void)b;(void)s;((fixture_t*)u)->states++;return 1; }
static int unit(void *u,unsigned slot,const opence_player_inbox_t *p) { (void)p;((fixture_t*)u)->units++;((fixture_t*)u)->unit_slots|=1u<<slot;return 1; }
static opence_world_ops_t ops={.create=create,.change=change,.destroy=destroy,.state=state,.unit=unit};
static int record(void *u,const opence_dist_view_t *v,int batched) {
    fixture_t *f=u;(void)batched;f->records++;f->last_kind=v->kind;return 1;
}
static void begin(opence_world_t *w,fixture_t *f) {
    memset(f,0,sizeof *f);memset(w,0,sizeof *w);
    static const char cls[4][4]={{'b','i','p','d'},{'w','e','a','p'},{'e','q','i','p'},{'v','e','h','i'}};
    for(unsigned i=0;i<4;i++){put32(f->bytes+128+i*12,0x10000u+i);put32(f->bytes+132+i*12,i);memcpy(f->bytes+136+i*12,cls[i],4);}
    opence_load_ticket_t t={0};t.generation=1;t.revision=7;t.sidecar_crc=44;t.slots[0]=17;t.slots[1]=99;t.count=2;t.local_slot=17;
    opence_content_t c={4,0,0,44,sizeof f->bytes};
    CHECK(opence_world_begin(w,&t,&c,read_content,f,&ops,f)==1);
    CHECK(w->definitions==4 && w->players.local_slot==0);
}
static void begin3(opence_world_t *w,fixture_t *f) {   /* a three-player roster (8-player patch) */
    memset(f,0,sizeof *f);memset(w,0,sizeof *w);
    static const char cls[4][4]={{'b','i','p','d'},{'w','e','a','p'},{'e','q','i','p'},{'v','e','h','i'}};
    for(unsigned i=0;i<4;i++){put32(f->bytes+128+i*12,0x10000u+i);put32(f->bytes+132+i*12,i);memcpy(f->bytes+136+i*12,cls[i],4);}
    opence_load_ticket_t t={0};t.generation=1;t.revision=7;t.sidecar_crc=44;t.slots[0]=17;t.slots[1]=99;t.slots[2]=5;t.count=3;t.local_slot=17;
    opence_content_t c={4,0,0,44,sizeof f->bytes};
    CHECK(opence_world_begin(w,&t,&c,read_content,f,&ops,f)==1 && w->players.count==3);
}
static size_t frame(uint8_t *b,unsigned kind,unsigned count,unsigned tick,size_t payload) {
    unsigned size=(unsigned)payload+8; b[0]=(uint8_t)((size<<4|8)>>8);b[1]=(uint8_t)(size<<4|8);
    b[2]=(uint8_t)kind;b[3]=(uint8_t)count;put32(b+4,tick);return size;
}
static int object(opence_world_t *w,unsigned id,unsigned def,unsigned owner,unsigned tick,int deletion) {
    uint8_t b[140]={0};frame(b,5,1,tick,132);b[8]=(uint8_t)deletion;b[10]=(uint8_t)owner;
    put32(b+12,id);put32(b+16,def);putf(b+24,3);putf(b+36,1);putf(b+56,1);
    return opence_world_take(w,b,sizeof b,OPENCE_DIST_TCP);
}
static int synchronized(opence_world_t *w,unsigned tick) { uint8_t b[8];frame(b,8,0,tick,0);return opence_world_take(w,b,8,OPENCE_DIST_TCP); }
static int pose(opence_world_t *w,unsigned player,unsigned id,unsigned tick) {
    uint8_t b[64]={0};uint8_t *p=b+8;p[0]=(uint8_t)player;p[1]=OPENCE_UNIT_ALIVE|OPENCE_UNIT_PLACED;
    put32(p+3,id);putf(p+7,3);putf(p+11,2);putf(p+15,1);put16(p+25,32767);put16(p+31,16384);put16(p+33,8192);
    size_t n=frame(b,2,1,tick,35);return opence_world_take(w,b,n,OPENCE_DIST_UDP);
}
int main(void) {
    opence_world_t w;fixture_t f;begin(&w,&f);
    CHECK(object(&w,0x20001,0x10000,17,10,0)==1);
    CHECK(object(&w,0x20002,0x10000,99,10,0)==1);
    CHECK(w.objects==2 && f.creates==2 && !w.synchronized);
    CHECK(synchronized(&w,10)==1 && w.synchronized);
    CHECK(pose(&w,17,0x20001,11)==1 && f.units==1);
    CHECK(w.players.player[0].native_id==0x20001 && (w.players.player[0].valid&OPENCE_PLAYER_POSE));
    opence_player_object_t b;CHECK(opence_world_resolve(&w,0x20001,&b)==1 && b.local_generation==1 && b.creation_tick==10);
    CHECK(object(&w,0x20001,0x10000,17,12,0)==1 && f.creates==2 && f.changes==1);
    CHECK(object(&w,0x30001,0x10000,17,13,0)==1 && f.creates==3 && f.deletes==1);
    CHECK(!opence_world_find(&w,0x20001) && opence_world_find(&w,0x30001));
    CHECK(!(w.players.player[0].valid&OPENCE_PLAYER_BOUND));
    CHECK(object(&w,0x20001,0xffffffff,255,14,1)==1 && f.deletes==1); /* stale salted delete ignored */
    CHECK(object(&w,0x30001,0xffffffff,255,15,1)==1 && f.deletes==2);
    CHECK(opence_world_close(&w)==1 && f.deletes==3 && !w.active);
    begin(&w,&f);f.refuse=1;
    CHECK(object(&w,0x20001,0x10000,17,1,0)==1 && !w.failure && (w.soft_mask&(1u<<OPENCE_SOFT_CREATE)));
    CHECK(w.objects==1 && !opence_world_resolve(&w,0x20001,&b) && !w.synchronized);
    CHECK(synchronized(&w,2)==1);opence_world_close(&w);
    begin(&w,&f);CHECK(object(&w,0x20001,0x20000,17,1,0)==1 && !f.creates && !w.failure && (w.soft_mask&(1u<<OPENCE_SOFT_DEFINITION)));opence_world_close(&w);
    begin(&w,&f);CHECK(synchronized(&w,1)==1);opence_world_close(&w); /* no biped yet is fine: a player may be waiting to spawn */
    begin(&w,&f);CHECK(pose(&w,17,0x20001,1)==0 && !w.players.player[0].valid && !f.units && w.retry_objects);opence_world_close(&w);
    begin(&w,&f);
    for(unsigned i=0;i<OPENCE_WORLD_OBJECTS;i++)CHECK(object(&w,0x40000+i,0x10001,255,2,0)==1);
    CHECK(object(&w,0x500ff,0x10002,255,3,0)==1 && f.creates==128 && !w.failure && (w.soft_mask&(1u<<OPENCE_SOFT_CAPACITY)));
    CHECK(opence_world_close(&w)==1 && f.deletes==128);
    begin(&w,&f);uint8_t policy[12]={0};frame(policy,90,1,1,4);put16(policy+8,1);
    CHECK(opence_world_take(&w,policy,12,OPENCE_DIST_TCP)==0 && (w.unapplied[2]&(1u<<26)));
    CHECK(!w.synchronized);opence_world_close(&w);
    begin(&w,&f);CHECK(object(&w,0x20001,0x10000,17,UINT32_MAX,0)==0 && !f.creates && !w.failure && (w.soft_mask&(1u<<OPENCE_SOFT_CLOCK)));opence_world_close(&w);
    begin(&w,&f);CHECK(object(&w,0x20001,0x10000,17,0x40000000u,0)==1 && f.creates==1);opence_world_close(&w);
    begin(&w,&f);CHECK(object(&w,0x20001,0x10000,17,1,0)==1);
    CHECK(pose(&w,17,0x20001,452)==0 && !f.units && !w.failure);
    CHECK(object(&w,0x20001,0x10000,17,452,0)==1 && w.sender_tick==452);
    CHECK(pose(&w,17,0x20001,453)==1 && f.units==1);
    CHECK(object(&w,0x20001,0x10000,17,0,0)==1 && w.sender_tick==0);
    CHECK(pose(&w,17,0x20001,0)==1 && f.units==2);
    CHECK(w.players.player[0].local_generation==1 && w.players.player[0].creation_tick==0);
    CHECK(pose(&w,17,0x20001,1000)==0 && f.units==2);
    CHECK(object(&w,0x30001,0x10000,17,1,0)==1);
    CHECK(pose(&w,17,0x30001,2)==1 && f.units==3);
    opence_world_close(&w);
    begin(&w,&f);CHECK(object(&w,0x20001,0x10000,17,1,0)==1);
    (void)pose(&w,99,0x20001,2);CHECK(!w.failure && (w.soft_mask&(1u<<OPENCE_SOFT_OWNER)));opence_world_close(&w);
    begin(&w,&f);CHECK(object(&w,0x20001,0x10000,17,1,0)==1);
    CHECK(object(&w,0x20001,0x10000,99,2,0)==1 && !w.failure && (w.soft_mask&(1u<<OPENCE_SOFT_OWNER)));opence_world_close(&w);
    /* Security review S3-4: dropped facts with a clean frame between never end the match, however many; OPENCE_SOFT_RUN_MAX in a row
     * (here owner changes) do, as a protocol failure: the world fails and take returns < 0. */
    begin(&w,&f);CHECK(object(&w,0x20001,0x10000,17,1,0)==1);
    for(unsigned i=0;i<3*OPENCE_SOFT_RUN_MAX;i++){ (void)object(&w,0x20002,0x20000,17,2,0); if(i%50==49)CHECK(synchronized(&w,2)==1 && w.soft_run==0); }
    CHECK(!w.failure && w.soft_count>=3*OPENCE_SOFT_RUN_MAX);
    CHECK(synchronized(&w,2)==1 && w.soft_run==0);
    {
        int r=0;unsigned frames=0;
        for(unsigned i=0;i<2*OPENCE_SOFT_RUN_MAX && !w.failure;i++,frames++) r=pose(&w,(i&1)?17:99,0x20001,3+i);
        CHECK(w.failure==OPENCE_WORLD_INVALID && r<0 && frames<=OPENCE_SOFT_RUN_MAX && (w.soft_mask&(1u<<OPENCE_SOFT_OWNER)));
        CHECK(object(&w,0x20003,0x10000,17,500,0)<0);   /* a failed world takes nothing more */
    }
    opence_world_close(&w);
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    begin(&w,&f);w.ops.record=record;
    CHECK(object(&w,0x20001,0x10000,17,10,0)==1);
    static opence_world_t frozen;memcpy(&frozen,&w,sizeof w);
    uint8_t final[1420]={0};
    frame(final,OPENCE_DIST_OBJECTS,1,11,132);
    CHECK(opence_world_take_postgame(&w,final,140,OPENCE_DIST_TCP)==0);
    frame(final,OPENCE_DIST_INVENTORIES,1,11,64);
    CHECK(opence_world_take_postgame(&w,final,72,OPENCE_DIST_UDP)==0);
    frame(final,OPENCE_DIST_SYNCHRONIZED,0,11,0);
    CHECK(opence_world_take_postgame(&w,final,8,OPENCE_DIST_TCP)==0);
    CHECK(!memcmp(&w,&frozen,sizeof w)); /* no lifecycle, clock, pose or sync writes */
    frame(final,OPENCE_DIST_STATISTICS,1,11,64);
    CHECK(opence_world_take_postgame(&w,final,72,OPENCE_DIST_UDP)==1);
    CHECK(f.records==1 && f.last_kind==OPENCE_DIST_STATISTICS);
    CHECK(w.sender_tick==10); /* #244 D3: the drain moves no clock, the sender's included */
    frame(final,OPENCE_DIST_RULES,0,11,1412);
    CHECK(opence_world_take_postgame(&w,final,sizeof final,OPENCE_DIST_TCP)==1);
    CHECK(f.records==2 && f.last_kind==OPENCE_DIST_RULES);
    CHECK(!memcmp(&w,&frozen,sizeof w));
    uint8_t compact[1500]={0},slayer[1412]={0};slayer[0]=1;
    size_t encoded=dce_state_encode(NULL,0,slayer,sizeof slayer,compact+9,sizeof compact-9);
    CHECK(encoded>0);compact[8]=1;
    size_t compact_bytes=frame(compact,OPENCE_DIST_COMPACT_STATE,0,12,encoded+1);
    CHECK(opence_world_take_postgame(&w,compact,compact_bytes,OPENCE_DIST_TCP)==1);
    CHECK(f.records==3 && f.last_kind==OPENCE_DIST_RULES && w.compact.state_size==sizeof slayer);
    CHECK(!memcmp(w.object,frozen.object,sizeof w.object) && !memcmp(&w.players,&frozen.players,sizeof w.players));
    CHECK(f.creates==1 && !f.changes && !f.deletes && !f.states && !f.units && !w.synchronized);
    /* End rules are reliable, while a distributed batch is UDP-only. The
     * impossible rules+object mixed frame must fail before any callback. */
    uint8_t mixed[8+1420+140]={0};frame(mixed,OPENCE_DIST_BATCH,0,13,sizeof mixed-8);
    memcpy(mixed+8,final,sizeof final);put16(mixed+8,sizeof final-2);
    frame(mixed+8+sizeof final,OPENCE_DIST_OBJECTS,1,13,132);
    put16(mixed+8+sizeof final,138);
    CHECK(opence_world_take(&w,mixed,sizeof mixed,OPENCE_DIST_UDP)==0 && f.records==3 && f.creates==1);
    CHECK(opence_world_take(&w,mixed,sizeof mixed,OPENCE_DIST_TCP)==0 && f.records==3 && f.creates==1);
    frame(final,OPENCE_DIST_STATISTICS,1,1000,64);
    CHECK(opence_world_take_postgame(&w,final,72,OPENCE_DIST_UDP)==0 && f.records==3);
    CHECK(opence_world_take_postgame(&w,final,3,OPENCE_DIST_UDP)==0 && f.records==3);
    CHECK(opence_world_close(&w)==1 && f.deletes==1);
    CHECK(opence_world_take_postgame(&w,final,72,OPENCE_DIST_UDP)==OPENCE_WORLD_INVALID);
#else
    (void)record;
#endif
    /* Parity 2026-11-10 (8-player patch): a unit message hands EVERY player's pose to the level, not only players 0 and 1 */
    begin3(&w,&f);
    CHECK(object(&w,0x20001,0x10000,17,10,0)==1 && object(&w,0x20002,0x10000,99,10,0)==1 && object(&w,0x20003,0x10000,5,10,0)==1);
    CHECK(synchronized(&w,10)==1);
    CHECK(pose(&w,5,0x20003,11)==1 && (f.unit_slots&(1u<<2)) && f.units==1);
    opence_world_close(&w);
    printf("opence_world: %u failures / %u assertions; state %zu B\n",failures,checks,sizeof w);
    return failures?1:0;
}

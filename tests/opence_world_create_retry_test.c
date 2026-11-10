/* Network version 42 compact kinds (96 object changes, 98 game state, 97/99/100 ignored): made by the SERVER's encoder
 * (src/net/dce_compact.c, a byte copy of port/linux/game/dce_compact.c), framed as the server frames them, and read by the
 * client's decoders (opence_distributed.c) and world (opence_world.c). Host fixtures, not live play. */
#include "net/opence_world.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; printf("FAIL %d: %s\n",__LINE__,#x); } } while(0)

typedef struct {
    unsigned creates,changes,deletes,records,units,states,attempts;
    opence_unit_state_t last_unit;
    opence_object_state_t last_state;
    int refuse;
    opence_object_change_t last;
    uint8_t rules[1412];
    size_t rules_size;
    int rules_kind;
    uint8_t bytes[128+4*12];
} fixture_t;

static void put32(uint8_t *p,uint32_t x) { for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(x>>(i*8)); }
static int read_content(void *u,uint32_t off,void *out,size_t size) {
    fixture_t *f=u;if(off>sizeof f->bytes || size>sizeof f->bytes-off)return 0;
    memcpy(out,f->bytes+off,size);return 1;
}
static int create(void *u,const opence_world_definition_t *d,const opence_object_change_t *c,uint16_t *h) {
    fixture_t *f=u;(void)d;f->attempts++;if(f->refuse)return 0;f->creates++;f->last=*c;*h=(uint16_t)((uint32_t)c->object_id&65535u);return 1;
}
static int change(void *u,const opence_world_object_t *b,const opence_object_change_t *c) { fixture_t *f=u;(void)b;f->changes++;f->last=*c;return 1; }
static int destroy(void *u,const opence_world_object_t *b) { (void)b;((fixture_t*)u)->deletes++;return 1; }
static int record(void *u,const opence_dist_view_t *v,int batched) {
    fixture_t *f=u;(void)batched;
    f->records++;f->rules_kind=(int)v->kind;f->rules_size=v->size;
    if(v->size<=sizeof f->rules)memcpy(f->rules,v->entries,v->size);
    return 1;
}
static int state(void *u,const opence_world_object_t *b,const opence_object_state_t *s) { fixture_t *f=u;(void)b;f->states++;f->last_state=*s;return 1; }
static int unit(void *u,unsigned slot,const opence_player_inbox_t *p) { fixture_t *f=u;(void)slot;f->units++;f->last_unit=p->unit;return 1; }
static opence_world_ops_t ops={.create=create,.change=change,.destroy=destroy,.state=state,.unit=unit,.record=record};

static unsigned slot_a=17,slot_b=99; /* the roster; the unit chains hold player indices below OPENCE_COMPACT_UNIT_CHAINS */
static void begin(opence_world_t *w,fixture_t *f) {
    memset(f,0,sizeof *f);memset(w,0,sizeof *w);
    static const char cls[4][4]={{'b','i','p','d'},{'w','e','a','p'},{'e','q','i','p'},{'v','e','h','i'}};
    for(unsigned i=0;i<4;i++){put32(f->bytes+128+i*12,0x10000u+i);put32(f->bytes+132+i*12,i);memcpy(f->bytes+136+i*12,cls[i],4);}
    opence_load_ticket_t t={0};t.generation=1;t.revision=7;t.sidecar_crc=44;t.slots[0]=(uint8_t)slot_a;t.slots[1]=(uint8_t)slot_b;t.count=2;t.local_slot=(uint8_t)slot_a;
    opence_content_t c={4,0,0,44,sizeof f->bytes};
    CHECK(opence_world_begin(w,&t,&c,read_content,f,&ops,f)==1);
}

/* the framing of network_reliable.c: be16 (size<<4|8), type, count, u32 tick, then the entries */
static size_t frame(uint8_t *b,unsigned kind,unsigned count,unsigned tick,const uint8_t *payload,size_t payload_size) {
    unsigned size=(unsigned)payload_size+8;
    b[0]=(uint8_t)((size<<4|8)>>8);b[1]=(uint8_t)(size<<4|8);
    b[2]=(uint8_t)kind;b[3]=(uint8_t)count;put32(b+4,tick);
    if(payload_size)memcpy(b+8,payload,payload_size);
    return size;
}

typedef struct { struct dce_change_context enc; uint8_t generation; } sender_t;

/* one kind 96 message of the given changes, from the server's encoder; returns the frame size */
static size_t objects_message(sender_t *s,uint8_t *out,unsigned tick,const struct dce_change *c,unsigned count) {
    uint8_t body[3000];size_t n=0;
    body[n++]=s->generation;
    for(unsigned i=0;i<count;i++){
        size_t r=dce_change_encode(&s->enc,&c[i],body+n,sizeof body-n);
        if(!r)return 0;
        n+=r;
    }
    return frame(out,DCE_MESSAGE_OBJECT_CHANGES,count,tick,body,n);
}

static void sender_reset(sender_t *s,uint8_t generation) { memset(s,0,sizeof *s);dce_change_context_reset(&s->enc);s->generation=generation; }

static void fill_create(struct dce_change *c,int32_t id,int32_t def,unsigned owner,float x,float y,float z) {
    memset(c,0,sizeof *c);
    c->object_index=id;c->definition_index=def;c->owner_player=(uint8_t)owner;c->owner_team=-1;
    c->position[0]=x;c->position[1]=y;c->position[2]=z;
    c->forward[0]=1;c->up[2]=1;
    for(unsigned i=0;i<4;i++)for(unsigned j=0;j<3;j++)c->colors[i][j]=(float)((def+i*3+j*5)&255)/255.0f;
    for(unsigned i=0;i<8;i++)c->regions[i]=(uint8_t)((def+i)&3);
}


static int take(opence_world_t *w,const uint8_t *f,size_t n,enum opence_dist_transport t) { return opence_world_take(w,f,n,t); }

static void send_create(opence_world_t *w,sender_t *s,unsigned tick,int32_t id,int32_t def,
        unsigned owner,unsigned flags) {
    struct dce_change c;uint8_t m[4096];
    fill_create(&c,id,def,owner,1,2,3);c.flags=(uint8_t)flags;
    size_t n=objects_message(s,m,tick,&c,1);CHECK(n>0);
    CHECK(take(w,m,n,OPENCE_DIST_TCP)==1);
}
static void send_delete(opence_world_t *w,sender_t *s,unsigned tick,int32_t id) {
    struct dce_change c;uint8_t m[4096];
    memset(&c,0,sizeof c);c.change=1;c.object_index=id;
    size_t n=objects_message(s,m,tick,&c,1);CHECK(n>0);
    CHECK(take(w,m,n,OPENCE_DIST_TCP)==1);
}
static void send_unit(opence_world_t *w,unsigned tick,int32_t id,int alive) {
    struct dce_unit u;struct dce_unit_chain chain;uint8_t body[200],m[256];
    memset(&u,0,sizeof u);memset(&chain,0,sizeof chain);
    u.player=3;u.unit_index=id;u.body=16384;u.shield=16384;
    u.forward[0]=32767;u.up[2]=32767;
    u.flags=alive?(DCE_UNIT_ALIVE|DCE_UNIT_PLACED):0;
    size_t n=dce_unit_encode(&chain,1,&u,body,sizeof body);CHECK(n>0);
    n=frame(m,DCE_MESSAGE_UNIT_STATES,1,tick,body,n);
    CHECK(take(w,m,n,OPENCE_DIST_UDP)>=0);
}
static void fail_once_and_respawn(void) {
    opence_world_t w;fixture_t f;sender_t s;
    begin(&w,&f);sender_reset(&s,1);
    send_create(&w,&s,10,0x20001,0x10000,3,0);
    send_unit(&w,11,0x20001,1);
    CHECK(f.creates==1 && f.units==1 && w.players.player[0].native_id==0x20001);
    send_unit(&w,12,-1,0);
    CHECK(w.players.player[0].valid&OPENCE_PLAYER_DEATH);
    f.refuse=1;send_create(&w,&s,13,0x20002,0x10000,3,0);
    const opence_world_object_t *b=opence_world_find(&w,0x20002);
    CHECK(b && b->dropped && f.attempts==2 && f.creates==1 && w.objects==2);
    uint32_t generation=b?b->generation:0,created=b?b->created_tick:0;
    send_unit(&w,14,0x20002,1);
    CHECK(w.retry_objects && f.attempts==2 && f.units==2);
    CHECK(w.players.player[0].valid&OPENCE_PLAYER_DEATH);
    f.refuse=0;send_create(&w,&s,15,0x20002,0x10000,3,0);
    b=opence_world_find(&w,0x20002);
    CHECK(b && !b->dropped && b->generation==generation && b->created_tick==created);
    CHECK(f.attempts==3 && f.creates==2 && f.deletes==0 && w.objects==2);
    /* The legitimate unit state predates the list replay, but postdates its
     * host creation. It must still attach to the successfully built handle. */
    send_unit(&w,14,0x20002,1);
    CHECK(f.units==3 && w.players.player[0].native_id==0x20002);
    CHECK(!(w.players.player[0].valid&OPENCE_PLAYER_DEATH));
    CHECK(w.players.player[0].local_generation==generation);
    send_create(&w,&s,16,0x20002,0x10000,3,0);
    CHECK(f.attempts==3 && f.creates==2 && f.changes==1 && w.objects==2);
    opence_world_close(&w);CHECK(f.deletes==2);
}
static void retries_only_on_create(void) {
    opence_world_t w;fixture_t f;sender_t s;
    begin(&w,&f);sender_reset(&s,1);f.refuse=1;
    send_create(&w,&s,10,0x20001,0x10000,3,0);
    for(unsigned tick=11;tick<21;tick++)send_unit(&w,tick,0x20001,1);
    CHECK(f.attempts==1 && f.creates==0 && f.units==0);
    send_create(&w,&s,21,0x20001,0x10000,3,0);
    CHECK(f.attempts==2 && f.creates==0 && w.objects==1);
    f.refuse=0;send_create(&w,&s,22,0x20001,0x10000,3,0);
    CHECK(f.attempts==3 && f.creates==1 && w.objects==1);
    opence_world_close(&w);CHECK(f.deletes==1);
}
static void terminal_placeholders_stay_terminal(void) {
    opence_world_t w;fixture_t f;sender_t s;opence_player_object_t out={0};
    begin(&w,&f);sender_reset(&s,1);
    send_create(&w,&s,10,0x20001,0x10000,3,0);
    opence_world_object_t *b=(opence_world_object_t *)opence_world_find(&w,0x20001);
    CHECK(b && f.creates==1);
    /* level.c reclaims a corpse's local row and leaves dropped=1 so later
     * replay/delete cannot rebuild or destroy the row's new occupant. */
    if(b)b->dropped=1;
    send_create(&w,&s,11,0x20001,0x10000,3,0);
    CHECK(f.attempts==1 && f.creates==1 && f.changes==0 && !opence_world_resolve(&w,0x20001,&out));
    send_delete(&w,&s,12,0x20001);CHECK(!w.objects && !f.deletes);
    /* Unknown definitions, failed non-bipeds, failed corpses, and untracked
     * players stay explicit omissions even if constructor later succeeds. */
    const struct { int32_t definition;unsigned owner,flags; } cases[]={
        {0x10007,3,0},{0x10001,3,0},{0x10000,3,4},{0x10000,7,0}
    };
    for(unsigned i=0;i<sizeof cases/sizeof cases[0];i++) {
        unsigned before=f.attempts;int32_t id=0x20002+(int32_t)i;
        f.refuse=1;send_create(&w,&s,20+2*i,id,cases[i].definition,cases[i].owner,cases[i].flags);
        unsigned after=f.attempts;
        CHECK(after==before+(cases[i].definition==0x10007?0u:1u));
        f.refuse=0;send_create(&w,&s,21+2*i,id,cases[i].definition,cases[i].owner,cases[i].flags);
        b=(opence_world_object_t *)opence_world_find(&w,id);
        CHECK(b && b->dropped && f.attempts==after && !opence_world_resolve(&w,id,&out));
    }
    opence_world_close(&w);CHECK(f.deletes==0);
}
static void a_failed_life_that_died_stays_dead(void) {
    opence_world_t w;fixture_t f;sender_t s;opence_player_object_t out={0};
    begin(&w,&f);sender_reset(&s,1);f.refuse=1;
    send_create(&w,&s,10,0x20001,0x10000,3,0);
    f.refuse=0;send_create(&w,&s,11,0x20001,0x10000,3,4);
    send_create(&w,&s,12,0x20001,0x10000,3,0);
    CHECK(f.attempts==1 && f.creates==0 && !opence_world_resolve(&w,0x20001,&out));
    opence_world_close(&w);CHECK(f.deletes==0);
}
static void stale_delete_and_salt_safety(void) {
    opence_world_t w;fixture_t f;sender_t s;uint8_t m[4096];struct dce_change c;
    begin(&w,&f);sender_reset(&s,1);f.refuse=1;
    send_create(&w,&s,10,0x20001,0x10000,3,0);
    const opence_world_object_t *b=opence_world_find(&w,0x20001);
    uint32_t generation=b?b->generation:0;
    send_delete(&w,&s,11,0x20001);
    CHECK(w.objects==0 && f.deletes==0);
    f.refuse=0;
    fill_create(&c,0x20001,0x10000,3,1,2,3);
    size_t n=objects_message(&s,m,10,&c,1);
    CHECK(take(&w,m,n,OPENCE_DIST_TCP)==0 && f.attempts==1 && !w.objects);
    send_create(&w,&s,12,0x30001,0x10000,3,0);
    b=opence_world_find(&w,0x30001);
    CHECK(b && !b->dropped && b->generation>generation && f.creates==1);
    send_unit(&w,13,0x30001,1);
    CHECK(w.players.player[0].native_id==0x30001);
    send_delete(&w,&s,14,0x20001);
    CHECK(opence_world_find(&w,0x30001) && !f.deletes && w.objects==1);
    send_delete(&w,&s,15,0x30001);
    CHECK(!w.objects && f.deletes==1 && !(w.players.player[0].valid&OPENCE_PLAYER_BOUND));
    opence_world_close(&w);CHECK(f.deletes==1);
}
static void reliable_rebase_and_reserved_generation(void) {
    opence_world_t w;fixture_t f;sender_t s;opence_player_object_t out={0};
    begin(&w,&f);sender_reset(&s,1);f.refuse=1;
    w.next_generation=UINT32_MAX-1u;
    send_create(&w,&s,10,0x20001,0x10000,3,0);
    CHECK(w.next_generation==UINT32_MAX);
    f.refuse=0;sender_reset(&s,2);
    send_create(&w,&s,11,0x20001,0x10000,3,0);
    CHECK(f.attempts==2 && f.creates==1 && opence_world_resolve(&w,0x20001,&out));
    CHECK(out.local_generation==UINT32_MAX && out.creation_tick==10 && w.next_generation==UINT32_MAX);
    send_create(&w,&s,12,0x20002,0x10000,3,0);
    CHECK(f.attempts==2 && w.objects==1 && !opence_world_find(&w,0x20002));
    opence_world_close(&w);CHECK(f.deletes==1);
}
static void legacy_replay_recovers_too(void) {
    opence_world_t w;fixture_t f;opence_player_object_t out={0};uint8_t m[140]={0};
    begin(&w,&f);f.refuse=1;
    frame(m,5,1,10,m+8,132);m[10]=3;put32(m+12,0x20001);put32(m+16,0x10000);
    put32(m+36,0x3f800000);put32(m+56,0x3f800000);
    CHECK(take(&w,m,sizeof m,OPENCE_DIST_TCP)==1 && f.attempts==1 && f.creates==0);
    f.refuse=0;put32(m+4,11);
    CHECK(take(&w,m,sizeof m,OPENCE_DIST_UDP)==0 && f.attempts==1);
    CHECK(take(&w,m,sizeof m,OPENCE_DIST_TCP)==1 && f.attempts==2 && f.creates==1);
    CHECK(opence_world_resolve(&w,0x20001,&out) && out.creation_tick==10);
    opence_world_close(&w);CHECK(f.deletes==1);
}
int main(void) {
    slot_a=3;slot_b=9;
    fail_once_and_respawn();
    retries_only_on_create();
    terminal_placeholders_stay_terminal();
    a_failed_life_that_died_stays_dead();
    stale_delete_and_salt_safety();
    reliable_rebase_and_reserved_generation();
    legacy_replay_recovers_too();
    printf("opence_world_create_retry: %u failures / %u checks; object %zu B, world %zu B\n",
           failures,checks,sizeof(opence_world_object_t),sizeof(opence_world_t));
    return failures!=0;
}

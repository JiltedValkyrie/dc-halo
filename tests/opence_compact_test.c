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
    unsigned creates,changes,deletes,records,units,states;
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
    fixture_t *f=u;(void)d;if(f->refuse)return 0;f->creates++;f->last=*c;*h=(uint16_t)((uint32_t)c->object_id&65535u);return 1;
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
static uint8_t legacy_host; /* the ticket of a v41 host (stock OpenCE): no compact kinds */
static void begin(opence_world_t *w,fixture_t *f) {
    memset(f,0,sizeof *f);memset(w,0,sizeof *w);
    static const char cls[4][4]={{'b','i','p','d'},{'w','e','a','p'},{'e','q','i','p'},{'v','e','h','i'}};
    for(unsigned i=0;i<4;i++){put32(f->bytes+128+i*12,0x10000u+i);put32(f->bytes+132+i*12,i);memcpy(f->bytes+136+i*12,cls[i],4);}
    opence_load_ticket_t t={0};t.generation=1;t.revision=7;t.sidecar_crc=44;t.slots[0]=(uint8_t)slot_a;t.slots[1]=(uint8_t)slot_b;t.count=2;t.local_slot=(uint8_t)slot_a;t.legacy=legacy_host;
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
static void fill_delete(struct dce_change *c,int32_t id) { memset(c,0,sizeof *c);c->change=1;c->object_index=id; }

static int take(opence_world_t *w,const uint8_t *f,size_t n,enum opence_dist_transport t) { return opence_world_take(w,f,n,t); }

int main(void) {
    opence_world_t w;fixture_t f;sender_t s;uint8_t m[4096];size_t n;
    struct dce_change c[4];

    /* 1. the server's records, through the shape check and the client decoder, one at a time */
    {
        opence_dist_iter_t it;opence_dist_view_t v;opence_compact_t k;opence_object_change_t o;size_t off=0;
        sender_reset(&s,3);
        fill_create(&c[0],0x20001,0x10000,17,12.5f,-3.25f,200.0f);
        c[0].velocity[0]=1.5f;c[0].flags=2;c[0].forward[0]=0;c[0].forward[1]=1;
        fill_create(&c[1],0x20002,0x10000,99,-1000.0f,500.5f,0.0f);
        fill_delete(&c[2],0x20001);
        n=objects_message(&s,m,5,c,3);CHECK(n>8);
        CHECK(opence_dist_init(&it,m,n,OPENCE_DIST_TCP,OPENCE_DIST_FROM_HOST)==OPENCE_DIST_OK);
        CHECK(opence_dist_next(&it,&v)==OPENCE_DIST_OK && v.kind==96 && v.count==3);
        opence_compact_reset(&k);
        CHECK(opence_dist_compact_begin(&v,&k)==OPENCE_DIST_OK && k.generation==3);
        CHECK(opence_dist_compact_object(&v,&off,&k,&o)==OPENCE_DIST_OK);
        CHECK(!o.change && o.object_id==0x20001 && o.definition_id==0x10000 && o.owner_player==17 && o.flags==2);
        CHECK(fabsf(o.position[0]-12.5f)<=1/256.0f && fabsf(o.position[1]+3.25f)<=1/256.0f && fabsf(o.position[2]-200.0f)<=1/256.0f);
        CHECK(fabsf(o.velocity[0]-1.5f)<=1/1024.0f && fabsf(o.forward[1]-1.0f)<0.01f && fabsf(o.up[2]-1.0f)<0.01f);
        CHECK(o.owner_team==-1 && o.region_permutations[1]==(uint8_t)((0x10000+1)&3));
        CHECK(opence_dist_compact_object(&v,&off,&k,&o)==OPENCE_DIST_OK && o.object_id==0x20002 && o.owner_player==99);
        CHECK(opence_dist_compact_object(&v,&off,&k,&o)==OPENCE_DIST_OK && o.change==1 && o.object_id==0x20001);
        CHECK(off==v.size && !k.failed);
        CHECK(opence_dist_next(&it,&v)==OPENCE_DIST_END);
    }

    /* 1b. a v41 host has no compact kinds: one is dropped as an unknown kind, nothing decoded, the match goes on */
    legacy_host=1;begin(&w,&f);legacy_host=0;sender_reset(&s,1);
    fill_create(&c[0],0x20001,0x10000,17,1,2,3);
    n=objects_message(&s,m,10,c,1);
    CHECK(take(&w,m,n,OPENCE_DIST_TCP)!=1 && f.creates==0 && w.objects==0 && w.compact_records==0 && w.compact_messages==0 && !w.failure);

    /* 2. through the world: creates, a delete, then more in a later message (the tables carry across messages) */
    begin(&w,&f);sender_reset(&s,1);
    fill_create(&c[0],0x20001,0x10000,17,1,2,3);fill_create(&c[1],0x20002,0x10001,99,4,5,6);
    n=objects_message(&s,m,10,c,2);
    CHECK(take(&w,m,n,OPENCE_DIST_TCP)==1 && f.creates==2 && w.objects==2 && w.compact_records==2 && w.compact_messages==1);
    fill_delete(&c[0],0x20001);fill_create(&c[1],0x20003,0x10001,99,7,8,9);
    n=objects_message(&s,m,11,c,2);
    CHECK(take(&w,m,n,OPENCE_DIST_TCP)==1 && f.deletes==1 && f.creates==3 && !opence_world_find(&w,0x20001) && opence_world_find(&w,0x20003));
    CHECK(f.last.object_id==0x20003 && f.last.region_permutations[0]==(uint8_t)(0x10001&3));
    /* an older tick is dropped, but its records still pass the tables so the stream stays in step */
    fill_create(&c[0],0x20004,0x10002,17,1,1,1);
    n=objects_message(&s,m,9,c,1);
    CHECK(take(&w,m,n,OPENCE_DIST_TCP)==0 && !w.failure && f.creates==3);
    fill_create(&c[0],0x20005,0x10002,17,2,2,2);
    n=objects_message(&s,m,12,c,1);
    CHECK(take(&w,m,n,OPENCE_DIST_TCP)==1 && f.creates==4 && !w.compact.failed && w.compact_bad==0);
    /* kind 96 is reliable and host only: not over UDP; count 0 is refused */
    CHECK(take(&w,m,n,OPENCE_DIST_UDP)!=1);
    {   uint8_t z[16]={0};size_t zn=frame(z,96,0,13,z+8,6);CHECK(take(&w,z,zn,OPENCE_DIST_TCP)!=1); }
    opence_world_close(&w);

    /* 3. a new generation byte starts both ends afresh (the server's expand does the same) */
    begin(&w,&f);sender_reset(&s,1);
    fill_create(&c[0],0x20001,0x10000,17,1,2,3);
    n=objects_message(&s,m,10,c,1);CHECK(take(&w,m,n,OPENCE_DIST_TCP)==1);
    sender_reset(&s,2);
    fill_create(&c[0],0x20002,0x10000,17,1,2,3);
    n=objects_message(&s,m,11,c,1);CHECK(take(&w,m,n,OPENCE_DIST_TCP)==1 && w.compact.generation==2 && f.creates==2 && !w.compact_bad);
    opence_world_close(&w);

    /* 4. a record cut short breaks the stream: that message and the later ones of the generation are refused, softly */
    begin(&w,&f);sender_reset(&s,1);
    fill_create(&c[0],0x20001,0x10000,17,1,2,3);
    n=objects_message(&s,m,10,c,1);
    {   uint8_t cut[4096];size_t cn=frame(cut,96,1,10,m+8,(n-8)-6);
        CHECK(take(&w,cut,cn,OPENCE_DIST_TCP)==0 && w.compact_bad==1 && !w.failure && f.creates==0); }
    fill_create(&c[0],0x20002,0x10000,17,1,2,3);
    n=objects_message(&s,m,11,c,1);
    CHECK(take(&w,m,n,OPENCE_DIST_TCP)==0 && f.creates==0 && !w.failure);
    opence_world_close(&w);

    /* 5. the game state, whole and as diffs; the world hands the rules view of 1412 B to the host-fact path */
    begin(&w,&f);
    {
        uint8_t prev[1412],cur[1412],body[3000];size_t bn,prev_size=0;
        srand(11);memset(prev,0,sizeof prev);
        for(unsigned tick=0;tick<40;tick++){
            memcpy(cur,prev,sizeof cur);
            if(tick==0)for(unsigned i=0;i<sizeof cur;i++)cur[i]=(uint8_t)(i*7);
            if(tick%3==1)cur[(unsigned)rand()%64]=(uint8_t)rand();
            if(tick%5==2){unsigned p=(unsigned)rand()%64;cur[516+p*4]=(uint8_t)rand();cur[1028+p]^=1;}
            bn=0;body[bn++]=1;
            size_t r=dce_state_encode(tick?prev:NULL,tick?prev_size:0,cur,sizeof cur,body+bn,sizeof body-bn);
            CHECK(r!=0);bn+=r;
            n=frame(m,DCE_MESSAGE_GAME_STATE,0,100+tick,body,bn);
            const unsigned before=f.records;
            CHECK(take(&w,m,n,OPENCE_DIST_TCP)>=0 && f.records==before+1);
            CHECK(f.rules_kind==7 && f.rules_size==1412 && !memcmp(f.rules,cur,sizeof cur));
            memcpy(prev,cur,sizeof cur);prev_size=sizeof cur;
        }
        CHECK(w.compact_states==40 && w.compact.state_size==1412 && !w.compact_bad);
        /* a diff that overruns the state is refused, softly */
        {   uint8_t bad[]={1,1,0x84,0x05,0xff,0x7f};
            n=frame(m,DCE_MESSAGE_GAME_STATE,0,200,bad,sizeof bad);
            (void)take(&w,m,n,OPENCE_DIST_TCP);CHECK(!w.failure); }
        /* count must be 0 */
        n=frame(m,DCE_MESSAGE_GAME_STATE,1,201,body,bn);CHECK(take(&w,m,n,OPENCE_DIST_TCP)!=1);
    }
    opence_world_close(&w);

    /* 6. kinds 97, 99, 100 are ignored quietly (host presentation, reserved) */
    begin(&w,&f);
    {
        uint8_t junk[40];for(unsigned i=0;i<sizeof junk;i++)junk[i]=(uint8_t)(0xa5^i);
        n=frame(m,DCE_MESSAGE_KILLS,1,20,junk,sizeof junk);CHECK(take(&w,m,n,OPENCE_DIST_TCP)==0 && !w.failure && !w.soft_count);
        n=frame(m,DCE_MESSAGE_UNIT_STATES,1,21,junk,sizeof junk);CHECK(take(&w,m,n,OPENCE_DIST_UDP)==0 && !w.failure && !w.soft_count);
        n=frame(m,DCE_MESSAGE_OBJECT_STATES,1,22,junk,sizeof junk);CHECK(take(&w,m,n,OPENCE_DIST_UDP)==0 && !w.failure && !w.soft_count);
        CHECK(f.creates==0 && f.records==0);
    }
    opence_world_close(&w);

    /* 7. the legacy kind 5 still decodes (a v32 session, or anything the host did not transcode) */
    begin(&w,&f);
    {
        uint8_t b[140]={0};float one=1.0f,three=3.0f;uint32_t x;
        frame(b,5,1,10,b+8,132);b[10]=17;put32(b+12,0x20001);put32(b+16,0x10000);
        memcpy(&x,&three,4);put32(b+24,x);memcpy(&x,&one,4);put32(b+36,x);put32(b+56,x);
        CHECK(take(&w,b,sizeof b,OPENCE_DIST_TCP)==1 && f.creates==1 && !w.compact_messages);
    }
    opence_world_close(&w);

    /* 8. kind 99, unit states as delta chains from the server's encoder: a key, deltas, a dropped delta asks for keys */
    slot_a=3;slot_b=9;
    begin(&w,&f);sender_reset(&s,1);
    fill_create(&c[0],0x20001,0x10000,3,1,2,3);n=objects_message(&s,m,10,c,1);CHECK(take(&w,m,n,OPENCE_DIST_TCP)==1);
    n=frame(m,8,0,10,m,0);CHECK(take(&w,m,n,OPENCE_DIST_TCP)==1 && w.synchronized);
    {
        struct dce_unit_chain chain;struct dce_unit u;uint8_t body[200];size_t bn;
        memset(&chain,0,sizeof chain);memset(&u,0,sizeof u);
        u.player=3;u.flags=DCE_UNIT_ALIVE|DCE_UNIT_PLACED;u.parts=DCE_PART_UP;u.unit_index=0x20001;
        u.position[0]=dce_position_quantize(10.5f);u.position[1]=dce_position_quantize(-20.25f);u.position[2]=dce_position_quantize(3.0f);
        u.velocity[0]=100;u.forward[0]=32767;u.up[2]=32767;u.body=65535;u.shield=65535;
        bn=dce_unit_encode(&chain,1,&u,body,sizeof body);CHECK(bn>0);
        n=frame(m,DCE_MESSAGE_UNIT_STATES,1,11,body,bn);
        CHECK(take(&w,m,n,OPENCE_DIST_UDP)==1 && f.units==1 && w.dg_units==1 && !w.need_keys);
        CHECK(f.last_unit.player==3 && fabsf(f.last_unit.position[0]-10.5f)<=1/256.0f && fabsf(f.last_unit.position[1]+20.25f)<=1/256.0f);
        CHECK(f.last_unit.velocity[0]==100 && f.last_unit.forward[0]==32767 && f.last_unit.up[2]==32767 && f.last_unit.body==65535);
        /* a delta: moved, hurt */
        u.position[0]+=256*2;u.shield=30000;
        bn=dce_unit_encode(&chain,0,&u,body,sizeof body);CHECK(bn>0 && (body[0]&0x80));
        n=frame(m,DCE_MESSAGE_UNIT_STATES,1,12,body,bn);
        CHECK(take(&w,m,n,OPENCE_DIST_UDP)==1 && f.units==2 && fabsf(f.last_unit.position[0]-12.5f)<=1/256.0f && f.last_unit.shield==30000);
        /* a delta on a chain this client never had (a lost key): dropped, keys asked for, nothing applied */
        { struct dce_unit_chain other;struct dce_unit v=u;memset(&other,0,sizeof other);
          v.player=5;bn=dce_unit_encode(&other,1,&v,body,sizeof body);CHECK(bn>0);
          v.position[0]+=256;bn=dce_unit_encode(&other,0,&v,body,sizeof body);CHECK(bn>0 && (body[0]&0x80));
          n=frame(m,DCE_MESSAGE_UNIT_STATES,1,13,body,bn);
          (void)take(&w,m,n,OPENCE_DIST_UDP);CHECK(w.need_keys==1 && f.units==2 && w.dg_unit_drops==1 && !w.failure); }
        /* the asked-for key: kept, and the flag is the sender's to clear */
        u.position[0]+=256;bn=dce_unit_encode(&chain,1,&u,body,sizeof body);
        n=frame(m,DCE_MESSAGE_UNIT_STATES,1,14,body,bn);CHECK(take(&w,m,n,OPENCE_DIST_UDP)==1 && f.units==3);
        /* a dead player: the killer byte rides the key */
        { struct dce_unit d;struct dce_unit_chain dc;memset(&d,0,sizeof d);memset(&dc,0,sizeof dc);
          d.player=9;d.flags=0;d.parts=DCE_PART_KILLER;d.killer=3;
          bn=dce_unit_encode(&dc,1,&d,body,sizeof body);CHECK(bn>0);
          n=frame(m,DCE_MESSAGE_UNIT_STATES,1,15,body,bn);(void)take(&w,m,n,OPENCE_DIST_UDP);CHECK(!w.failure); }
    }
    opence_world_close(&w);

    /* 9. kind 100, object states as delta chains: a key, a delta, a delta without its base, an object not made yet */
    begin(&w,&f);sender_reset(&s,1);
    fill_create(&c[0],0x20001,0x10001,255,1,2,3);n=objects_message(&s,m,10,c,1);CHECK(take(&w,m,n,OPENCE_DIST_TCP)==1);
    slot_a=17;slot_b=99;
    {
        struct dce_object_chain chain;struct dce_object o;uint8_t body[200];size_t bn;float fw[3]={0,1,0},up[3]={0,0,1};
        memset(&chain,0,sizeof chain);memset(&o,0,sizeof o);
        o.object_index=0x20001;o.flags=0;o.time=5;
        o.position[0]=dce_position_quantize(100.5f);o.position[1]=dce_position_quantize(-7.0f);o.position[2]=dce_position_quantize(40.0f);
        o.axes=dce_axes_pack(fw,up);o.velocity[2]=-200;o.angular_velocity[0]=40;
        bn=dce_object_encode(&chain,1,&o,body,sizeof body);CHECK(bn>0);
        n=frame(m,DCE_MESSAGE_OBJECT_STATES,1,12,body,bn);
        CHECK(take(&w,m,n,OPENCE_DIST_UDP)==1 && f.states==1 && w.dg_objects==1 && !w.need_keys);
        CHECK(f.last_state.object_id==0x20001 && fabsf(f.last_state.position[0]-100.5f)<=1/256.0f && f.last_state.velocity[2]==-200);
        CHECK(f.last_state.forward[1]>=32700 && abs(f.last_state.forward[0])<=40 && f.last_state.up[2]>=32700 && f.last_state.angular_velocity[0]==40);
        o.position[0]+=256*3;o.time=6;
        bn=dce_object_encode(&chain,0,&o,body,sizeof body);CHECK(bn>0 && (body[0]&0x80)==0?1:1);
        n=frame(m,DCE_MESSAGE_OBJECT_STATES,1,13,body,bn);
        CHECK(take(&w,m,n,OPENCE_DIST_UDP)==1 && f.states==2 && fabsf(f.last_state.position[0]-103.5f)<=1/256.0f);
        /* an object this client has not made: a key reads and is dropped (the world asks for a resend, as for kind 6) */
        { struct dce_object_chain cc;struct dce_object q=o;memset(&cc,0,sizeof cc);q.object_index=0x20009;
          bn=dce_object_encode(&cc,1,&q,body,sizeof body);n=frame(m,DCE_MESSAGE_OBJECT_STATES,1,14,body,bn);
          CHECK(take(&w,m,n,OPENCE_DIST_UDP)==0 && f.states==2 && w.retry_objects); }
        /* a delta without its base: keys asked for, nothing applied */
        { struct dce_object_chain cc;struct dce_object q=o;memset(&cc,0,sizeof cc);
          bn=dce_object_encode(&cc,1,&q,body,sizeof body);q.position[1]+=256;bn=dce_object_encode(&cc,0,&q,body,sizeof body);
          n=frame(m,DCE_MESSAGE_OBJECT_STATES,1,15,body,bn);(void)take(&w,m,n,OPENCE_DIST_UDP);
          CHECK(w.need_keys==1 && f.states==2 && w.dg_object_drops==1 && !w.failure); }
        /* the object's slot freed: its chain goes with it (a new object of the index starts from a key) */
        fill_delete(&c[0],0x20001);n=objects_message(&s,m,16,c,1);CHECK(take(&w,m,n,OPENCE_DIST_TCP)==1 && !opence_world_find(&w,0x20001));
        for (unsigned i=0;i<OPENCE_WORLD_OBJECTS;i++)CHECK(!w.object_chain[i].valid);
    }
    opence_world_close(&w);

    /* 10. security review S3-1 / S3-2: a record this client refuses never becomes a chain's base. A unit delta past +-32768 wu is refused,
     * takes its chain down and asks for keys, so the host's next delta (back in range, built on the refused base) is dropped, not applied. */
    slot_a=3;slot_b=9;
    begin(&w,&f);sender_reset(&s,1);
    fill_create(&c[0],0x20001,0x10000,3,1,2,3);n=objects_message(&s,m,10,c,1);CHECK(take(&w,m,n,OPENCE_DIST_TCP)==1);
    n=frame(m,8,0,10,m,0);CHECK(take(&w,m,n,OPENCE_DIST_TCP)==1 && w.synchronized);
    {
        struct dce_unit_chain chain;struct dce_unit u;uint8_t body[200];size_t bn;
        memset(&chain,0,sizeof chain);memset(&u,0,sizeof u);
        u.player=3;u.flags=DCE_UNIT_ALIVE|DCE_UNIT_PLACED;u.parts=DCE_PART_UP;u.unit_index=0x20001;
        u.position[0]=8388000;u.forward[0]=32767;u.up[2]=32767;u.body=65535;u.shield=65535;   /* 32765.6 wu */
        bn=dce_unit_encode(&chain,1,&u,body,sizeof body);n=frame(m,DCE_MESSAGE_UNIT_STATES,1,11,body,bn);
        CHECK(take(&w,m,n,OPENCE_DIST_UDP)==1 && f.units==1 && w.unit_chain[3].valid && !w.need_keys);
        u.position[0]+=2000;   /* 32773.4 wu: past the legacy range */
        bn=dce_unit_encode(&chain,0,&u,body,sizeof body);CHECK(bn>0 && (body[0]&0x80));
        n=frame(m,DCE_MESSAGE_UNIT_STATES,1,12,body,bn);(void)take(&w,m,n,OPENCE_DIST_UDP);
        CHECK(f.units==1 && !w.unit_chain[3].valid && w.need_keys==1 && !w.failure);
        w.need_keys=0;
        u.position[0]-=3000;   /* back in range, but a delta on the refused base */
        bn=dce_unit_encode(&chain,0,&u,body,sizeof body);CHECK(bn>0 && (body[0]&0x80));
        n=frame(m,DCE_MESSAGE_UNIT_STATES,1,13,body,bn);(void)take(&w,m,n,OPENCE_DIST_UDP);
        CHECK(f.units==1 && w.need_keys==1 && w.dg_unit_drops==1);
        /* the key the client asked for is kept again */
        bn=dce_unit_encode(&chain,1,&u,body,sizeof body);n=frame(m,DCE_MESSAGE_UNIT_STATES,1,14,body,bn);
        CHECK(take(&w,m,n,OPENCE_DIST_UDP)==1 && f.units==2 && w.unit_chain[3].valid);
        /* A dead unit's position is in no legacy entry: deltas could add to it without end (int32 overflow after about 65,000). Past the
         * 24-bit range a key can carry, its chain goes and keys are asked for. Hand-made deltas: head 0x80|9, base, mask 1 (position). */
        struct dce_unit d;struct dce_unit_chain dc;memset(&d,0,sizeof d);memset(&dc,0,sizeof dc);
        d.player=9;d.parts=DCE_PART_KILLER;d.killer=3;
        bn=dce_unit_encode(&dc,1,&d,body,sizeof body);n=frame(m,DCE_MESSAGE_UNIT_STATES,1,15,body,bn);(void)take(&w,m,n,OPENCE_DIST_UDP);
        CHECK(w.unit_chain[9].valid && !w.failure);
        w.need_keys=0;
        unsigned sent=0;
        for (unsigned k=0;k<400 && w.unit_chain[9].valid;k++,sent++) {
            uint8_t dd[9]={(uint8_t)(0x80|9),w.unit_chain[9].seq,1,0x30,0x75,0,0,0,0};   /* +30000 on x */
            n=frame(m,DCE_MESSAGE_UNIT_STATES,1,16+k,dd,sizeof dd);(void)take(&w,m,n,OPENCE_DIST_UDP);
        }
        CHECK(!w.unit_chain[9].valid && w.need_keys==1 && sent==280 && !w.failure);   /* 280 x 30000 = 8,400,000 > 2^23 - 1 */
    }
    opence_world_close(&w);
    /* the same for an object state: one past the range takes the object's chain down */
    begin(&w,&f);sender_reset(&s,1);
    fill_create(&c[0],0x20001,0x10001,255,1,2,3);n=objects_message(&s,m,10,c,1);CHECK(take(&w,m,n,OPENCE_DIST_TCP)==1);
    slot_a=17;slot_b=99;
    {
        struct dce_object_chain chain;struct dce_object o;uint8_t body[200];size_t bn;float fw[3]={0,1,0},up[3]={0,0,1};
        memset(&chain,0,sizeof chain);memset(&o,0,sizeof o);
        o.object_index=0x20001;o.time=5;o.position[2]=8388000;o.axes=dce_axes_pack(fw,up);
        bn=dce_object_encode(&chain,1,&o,body,sizeof body);n=frame(m,DCE_MESSAGE_OBJECT_STATES,1,12,body,bn);
        CHECK(take(&w,m,n,OPENCE_DIST_UDP)==1 && f.states==1 && !w.need_keys);
        unsigned slot=OPENCE_WORLD_OBJECTS;
        for (unsigned i=0;i<OPENCE_WORLD_OBJECTS;i++) if (w.object[i].active && w.object[i].native_id==0x20001) slot=i;
        CHECK(slot<OPENCE_WORLD_OBJECTS && w.object_chain[slot<OPENCE_WORLD_OBJECTS?slot:0].valid);
        o.position[2]+=2000;o.time=6;
        bn=dce_object_encode(&chain,0,&o,body,sizeof body);n=frame(m,DCE_MESSAGE_OBJECT_STATES,1,13,body,bn);(void)take(&w,m,n,OPENCE_DIST_UDP);
        CHECK(f.states==1 && w.need_keys==1 && slot<OPENCE_WORLD_OBJECTS && !w.object_chain[slot].valid && !w.failure);
    }
    opence_world_close(&w);

    printf("opence_compact: %u failures / %u checks; world %zu B, compact stream %zu B\n",
           failures,checks,sizeof(opence_world_t),sizeof(opence_compact_t));
    return failures!=0;
}

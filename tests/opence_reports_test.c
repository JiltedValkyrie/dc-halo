/* Actual production queue/content reader/codec, synthetic collision records.
 * No gameplay, sockets, assets or claims that native host accepts a hit. */
#include "net/opence_reports.h"
#include <stdio.h>
#include <string.h>
static unsigned checks,failures,reads,currents;
#define CHECK(x) do{checks++;if(!(x)){failures++;fprintf(stderr,"line%d: %s\n",__LINE__,#x);}}while(0)
static opence_reports_t s,saved;
static opence_content_t content;
static opence_load_ticket_t ticket;
static uint8_t sidecar[128+48*20];
static uint32_t live[4];
static int read_ok;
static void w32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(v>>(i*8));}
static uint32_t u32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static int read_content(void *user,uint32_t off,void *out,size_t size){
    (void)user;reads++;
    if(!read_ok || off>sizeof sidecar || size>sizeof sidecar-off)return 0;
    memcpy(out,sidecar+off,size);return 1;
}
static int current(void *user,int32_t id,uint32_t generation){
    (void)user;currents++;
    return ((uint32_t)id>>16)==0x456 && ((uint32_t)id&65535)<4 &&
        live[(uint32_t)id&65535]==generation;
}
static void setup(void){
    memset(sidecar,0,sizeof sidecar);
    for(unsigned i=0;i<48;i++){
        w32(sidecar+128+12*i,0x9010000u+i);w32(sidecar+132+12*i,i);
        memcpy(sidecar+136+12*i,"jpt!",4);
        w32(sidecar+128+48*12+8*i,0x9010000u+i);w32(sidecar+132+48*12+8*i,i);
    }
    content=(opence_content_t){.tags=48,.damages=48,.crc=123,.bytes=sizeof sidecar};
    ticket=(opence_load_ticket_t){.generation=7,.revision=9,.sidecar_crc=123,.slots={17,23},.count=2,.local_slot=17};
    read_ok=1;for(unsigned i=0;i<4;i++)live[i]=10;
    CHECK(opence_reports_begin(&s,&ticket,&content,read_content,NULL));
}
static opence_hit_report_t report(unsigned serial){
    opence_hit_report_t r={0};r.target_id=0x4560002;
    r.damage.definition_id=0x9010000;r.damage.flags=8;r.damage.owner_player=17;
    r.damage.owner_team=-1;r.damage.owner_object_id=0x1230001;
    r.damage.origin[0]=r.damage.epicenter[0]=4;
    r.damage.origin[1]=r.damage.epicenter[1]=2;
    r.damage.origin[2]=r.damage.epicenter[2]=3;
    r.damage.direction[0]=1;r.damage.scale=.75f;r.damage.multiplier=1;
    r.damage.material_type=-1;r.target_position[0]=5;r.target_position[1]=6;r.target_position[2]=7;
    r.normal[0]=-1;r.node=r.region=r.material=-1;r.has_normal=1;r.observed_host_tick=(int32_t)serial;
    return r;
}
static int observe(int tick,opence_hit_report_t *r,uint32_t generation){
    return opence_reports_observe(&s,ticket.generation,ticket.revision,tick,r,generation);
}
static void validation(void){
    setup();opence_hit_report_t r=report(100);unsigned initial_reads=reads;
    CHECK(sizeof(opence_report_entry_t)==116 && sizeof s==29920);
    saved=s;
    CHECK(!opence_reports_observe(&s,8,9,0,&r,10) && !memcmp(&s,&saved,sizeof s));
    CHECK(!opence_reports_observe(&s,7,8,0,&r,10) && !memcmp(&s,&saved,sizeof s));
    CHECK(!observe(-1,&r,10));CHECK(!observe(0,&r,0));
    r.damage.owner_player=23;CHECK(!observe(0,&r,10));r.damage.owner_player=17;
    r.damage.definition_id=0x9020000;CHECK(!observe(0,&r,10));r.damage.definition_id=0x9010030;
    CHECK(!observe(0,&r,10));r.damage.definition_id=0x901002f;CHECK(observe(0,&r,10));
    r.damage.definition_id=0x9010000;r.target_id=2;CHECK(!observe(0,&r,10));r.target_id=0x4560002;
    r.damage.owner_object_id=-1;CHECK(!observe(0,&r,10));r.damage.owner_object_id=0x1230001;
    r.damage.scale=2;CHECK(!observe(0,&r,10));r.damage.scale=.75f;
    uint32_t nan=0x7fc00000;memcpy(&r.damage.origin[0],&nan,4);CHECK(!observe(0,&r,10));r.damage.origin[0]=4;
    CHECK(observe(0,&r,10) && s.count==2 && reads==initial_reads);
    /* Damage map validated once by actual reader, no frame I/O; full salted ID. */
    content.crc++;CHECK(!opence_reports_begin(&s,&ticket,&content,read_content,NULL) && !s.active);
    setup();read_ok=0;CHECK(!opence_reports_begin(&s,&ticket,&content,read_content,NULL) && !s.active);
    setup();sidecar[136]='p';CHECK(!opence_reports_begin(&s,&ticket,&content,read_content,NULL) && !s.active);
    setup();w32(sidecar+132+48*12+8*47,46);
    CHECK(!opence_reports_begin(&s,&ticket,&content,read_content,NULL) && !s.active);
    setup();ticket.local_slot=18;CHECK(!opence_reports_begin(&s,&ticket,&content,read_content,NULL));
    setup();content.damages=49;CHECK(!opence_reports_begin(&s,&ticket,&content,read_content,NULL));
}
static void transfer(void){
    setup();opence_hit_report_t r=report(100);uint8_t bytes[5000],copy[5000],expected[108];
    opence_reports_receipt_t receipt,old,altered;unsigned initial_reads=reads;
    CHECK(observe(105,&r,10));saved=s;memset(bytes,0xa5,sizeof bytes);memset(&receipt,0xa5,sizeof receipt);
    CHECK(!opence_reports_take(&s,105,current,NULL,bytes,sizeof bytes,&receipt));
    CHECK(!memcmp(&s,&saved,sizeof s) && bytes[0]==0xa5);
    for(unsigned cap=0;cap<116;cap++){
        CHECK(!opence_reports_take(&s,106,current,NULL,bytes,cap,&receipt));
        CHECK(!memcmp(&s,&saved,sizeof s) && bytes[0]==0xa5 && receipt.count==0xa5a5);
    }
    CHECK(opence_reports_take(&s,106,current,NULL,bytes,sizeof bytes,&receipt)==116 && s.count==1);
    CHECK(opence_dist_encode_hit(expected,sizeof expected,&r)==108 && !memcmp(bytes+8,expected,108));
    CHECK(u32(bytes+4)==106 && bytes[2]==OPENCE_DIST_HITS && bytes[3]==1);
    memcpy(copy,bytes,116);old=receipt;
    /* Retained TCP enqueue rejects: no commit; same bytes available again. */
    CHECK(opence_reports_take(&s,106,current,NULL,bytes,sizeof bytes,&receipt)==116 && !memcmp(bytes,copy,116));
    CHECK(s.count==1 && !opence_reports_commit(&s,&old));
    altered=receipt;altered.connection++;CHECK(!opence_reports_commit(&s,&altered));
    altered=receipt;altered.revision++;CHECK(!opence_reports_commit(&s,&altered));
    altered=receipt;altered.count++;CHECK(!opence_reports_commit(&s,&altered));
    CHECK(opence_reports_commit(&s,&receipt) && !s.count);
    CHECK(!opence_reports_commit(&s,&receipt));
    CHECK(!observe(105,&r,10));CHECK(observe(106,&r,10));
    CHECK(opence_reports_take(&s,107,current,NULL,bytes,sizeof bytes,&receipt)==116);
    CHECK(observe(107,&r,10));CHECK(!opence_reports_commit(&s,&receipt) && s.count==2);
    old=receipt;opence_reports_close(&s);CHECK(!opence_reports_commit(&s,&old));
    ticket.generation++;CHECK(opence_reports_begin(&s,&ticket,&content,read_content,NULL));
    CHECK(observe(200,&r,10));CHECK(opence_reports_take(&s,201,current,NULL,bytes,sizeof bytes,&receipt)==116);
    CHECK(!opence_reports_commit(&s,&old));CHECK(opence_reports_commit(&s,&receipt));
    CHECK(reads>initial_reads);
}
static void pressure_and_lives(void){
    setup();opence_hit_report_t r;uint8_t bytes[5000];opence_reports_receipt_t receipt;
    for(unsigned i=0;i<256;i++){r=report(i);CHECK(observe(50,&r,10));}
    CHECK(s.count==256 && s.observed==256);CHECK(!observe(50,&r,10));CHECK(!observe(51,&r,10));
    /* Failed future observation may establish next tick's admission count but
     * never discards queued bytes. Actual next completion still required. */
    unsigned serial=0;
    while(s.count){
        size_t n=opence_reports_take(&s,52,current,NULL,bytes,sizeof bytes,&receipt);
        CHECK(n==8+108u*receipt.count && n<=4095 && receipt.count<=37);
        for(unsigned i=0;i<receipt.count;i++)CHECK(u32(bytes+8+i*108+104)==serial++);
        CHECK(opence_reports_commit(&s,&receipt));
    }
    CHECK(serial==256);r=report(256);CHECK(!observe(50,&r,10));CHECK(observe(52,&r,10) && s.observed==1);
    /* Thrown report keeps original player and old full salted owner object.
     * There is no owner-liveness callback; host remaps stale owner at2430. */
    r.damage.owner_object_id=0x5670003;CHECK(observe(52,&r,10));
    r.observed_host_tick++;CHECK(observe(52,&r,10));r.observed_host_tick++;CHECK(observe(52,&r,10));
    CHECK(opence_reports_take(&s,53,current,NULL,bytes,350,&receipt)==332 && receipt.count==3 && s.count==4);
    CHECK(u32(bytes+8+16)==0x1230001 && u32(bytes+116+16)==0x5670003);
    CHECK(bytes[8+12]==17 && bytes[116+12]==17);CHECK(opence_reports_commit(&s,&receipt) && s.count==1);
    CHECK(opence_reports_take(&s,53,current,NULL,bytes,350,&receipt)==116 && receipt.count==1);
    CHECK(opence_reports_commit(&s,&receipt) && !s.count);
    /* Ring wrap and selective stale-target removal preserve remaining FIFO. */
    for(unsigned tick=53;tick<553;tick++){
        for(unsigned j=0;j<4;j++){r=report(tick*4+j);r.target_id=0x4560000+(int32_t)j;CHECK(observe((int)tick,&r,live[j]));}
        live[1]++;live[3]++;
        CHECK(opence_reports_take(&s,(int32_t)tick+1,current,NULL,bytes,350,&receipt)==224 && receipt.count==2);
        CHECK(u32(bytes+8+104)==tick*4 && u32(bytes+116+104)==tick*4+2);
        CHECK(opence_reports_commit(&s,&receipt) && !s.count);
    }
    r=report(999);CHECK(observe(553,&r,live[2]));
    CHECK(opence_reports_take(&s,554,current,NULL,bytes,350,&receipt)==116);
    live[2]++;CHECK(!opence_reports_take(&s,554,current,NULL,bytes,350,&receipt) && !s.count);
    CHECK(!opence_reports_commit(&s,&receipt));
}
static void overflow(void){
    setup();opence_hit_report_t r=report(10);uint8_t bytes[116];opence_reports_receipt_t receipt;
    s.epoch=UINT32_MAX;CHECK(!observe(0,&r,10) && !s.active);
    setup();CHECK(observe(0,&r,10));s.epoch=UINT32_MAX;
    CHECK(!opence_reports_take(&s,1,current,NULL,bytes,sizeof bytes,&receipt) && !s.active);
    setup();CHECK(observe(INT32_MAX-1,&r,10));
    CHECK(opence_reports_take(&s,INT32_MAX,current,NULL,bytes,sizeof bytes,&receipt)==116 && u32(bytes+4)==INT32_MAX);
    CHECK(opence_reports_commit(&s,&receipt));
}
/* F-MP-LOBBY-L4: roster sizes in the load ticket: 0 refused, 1 (the lone player) and 16 taken, 17 refused, the local slot must be one of the slots */
static void roster_sizes(void){
    setup();ticket.count=0;CHECK(!opence_reports_begin(&s,&ticket,&content,read_content,NULL) && !s.active);
    setup();ticket.count=1;ticket.slots[0]=17;ticket.local_slot=17;CHECK(opence_reports_begin(&s,&ticket,&content,read_content,NULL) && s.active);
    setup();ticket.count=1;ticket.slots[0]=17;ticket.local_slot=23;CHECK(!opence_reports_begin(&s,&ticket,&content,read_content,NULL) && !s.active);   /* the local player is not in the roster */
    setup();ticket.count=OPENCE_XP_PLAYERS;for(unsigned i=0;i<OPENCE_XP_PLAYERS;i++)ticket.slots[i]=(uint8_t)(i+1u);ticket.local_slot=OPENCE_XP_PLAYERS;
    CHECK(opence_reports_begin(&s,&ticket,&content,read_content,NULL) && s.active && s.player==OPENCE_XP_PLAYERS);
    setup();ticket.count=OPENCE_XP_PLAYERS+1;CHECK(!opence_reports_begin(&s,&ticket,&content,read_content,NULL) && !s.active);
}
int main(int argc,char **argv){
    if(argc==2 && !strcmp(argv[1],"--wire")){
        setup();opence_hit_report_t r=report(100);uint8_t bytes[116];opence_reports_receipt_t receipt;
        if(!observe(105,&r,10)||opence_reports_take(&s,106,current,NULL,bytes,sizeof bytes,&receipt)!=116)return 2;
        return fwrite(bytes+8,1,108,stdout)==108?0:3;
    }
    validation();roster_sizes();transfer();pressure_and_lives();overflow();
    printf("opence_reports: %u failures / %u checks; state=%zu entry=%zu receipt=%zu\n",failures,checks,sizeof s,sizeof(opence_report_entry_t),sizeof(opence_reports_receipt_t));
    return failures?1:0;
}

/* Real HKDF/SHA256/Ed25519 and record code; VMU and server simulated. Deterministic public test bytes, never shipped. */
#include "net/directory_console.h"
#include "net/directory_seed.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {const char *name;uint8_t body[128];size_t size;int present;int bad_package;} file_t;
static file_t files[3]={{.name="HALONETR"},{.name="HALONETK"},{.name="OTHERGME"}};
static int blocks,writes,time_calls,posts,fail_write_at=-1,corrupt_readback,read_error,time_error,refuse_register,armed,clock_set;
static uint32_t server_utc=1793800000,armed_expiry,armed_utc;
static uint8_t tls_seen[64];
static char last_register[400],challenge_reply[600];
static const uint8_t master[32]={1,2,3,4,5,6,7,8};
static file_t *find(const char *n){for(unsigned i=0;i<3;i++)if(!strcmp(files[i].name,n))return &files[i];abort();}
static int vmu_read(void *c,const char *n,uint8_t *b,size_t s){(void)c;
    if(read_error)return -1;
    file_t *f=find(n);if(!f->present)return 0;if(f->bad_package||f->size!=s)return -2;memcpy(b,f->body,s);return 1;}
static int vmu_write(void *c,const char *n,const uint8_t *b,size_t s,int replace){(void)c;
    file_t *f=find(n);
    if(fail_write_at==writes++){f->present=1;f->bad_package=1;return 0;} /* power loss mid-write */
    if(f->present&&!replace)return 0;
    if(!f->present){if(blocks<1)return 0;blocks--;}
    f->present=1;f->bad_package=0;f->size=s;memcpy(f->body,b,s);if(corrupt_readback)f->body[9]^=1;return 1;}
static int vmu_free(void *c){(void)c;return blocks;}
static int get_time(void *c,const uint8_t r[64],uint32_t *u,uint8_t salt[32]){(void)c;time_calls++;memcpy(tls_seen,r,64);
    if(time_error)return 1;
    *u=server_utc;memset(salt,0x5a,32);return 0;}
static int do_post(void *c,const char *route,const char *b,size_t n,char *out,size_t cap,size_t *len){(void)c;(void)cap;posts++;
    assert(n<400);
    /* The private key never travels: only these two exact shapes. */
    assert(strstr(b,"publicKey"));assert(!strstr(b,"seed"));
    if(!strcmp(route,"challenge")) {
        strcpy(out,challenge_reply);*len=strlen(out);return 0;
    }
    assert(!strcmp(route,"register"));memcpy(last_register,b,n);last_register[n]=0;
    if(refuse_register)return 1;
    const char *k=strstr(b,"ed25519:");assert(k);
    *len=(size_t)sprintf(out,"{\"ok\": true, \"masterKeyId\": \"x\", \"approved\": true, \"publicKey\": \"%.72s\", \"created\": true, \"serverTime\": 1}",k);
    return 0;}
static void set_clock(void *c,uint32_t u){(void)c;clock_set=(int)u;}
static void do_arm(void *c,const uint8_t m[64],uint32_t u,uint32_t e){(void)c;(void)m;armed++;armed_utc=u;armed_expiry=e;}
static directory_console_ops_t ops={.read=vmu_read,.write=vmu_write,.free_blocks=vmu_free,.signed_time=get_time,.post=do_post,.set_clock=set_clock,.arm=do_arm,.master_key=master};
static void reset(int free_blocks){
    for(unsigned i=0;i<3;i++){files[i].present=0;files[i].bad_package=0;files[i].size=0;}
    blocks=free_blocks;writes=time_calls=posts=armed=clock_set=corrupt_readback=read_error=time_error=refuse_register=0;fail_write_at=-1;server_utc=1793800000;
    files[2].present=1;files[2].size=16;memset(files[2].body,0xee,16);
}
static uint32_t rd32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static void dump(const char *dir,const char *name,const void *p,size_t n){char path[512];snprintf(path,sizeof path,"%s/%s",dir,name);FILE *f=fopen(path,"wb");assert(f);fwrite(p,1,n,f);fclose(f);}
int main(int argc,char **argv) {
    assert(argc==3);
    const char *dir=argv[1];
    FILE *cr=fopen(argv[2],"rb");assert(cr);size_t got=fread(challenge_reply,1,sizeof challenge_reply-1,cr);challenge_reply[got]=0;fclose(cr);
    uint8_t root[32];memset(root,0x11,32);
    /* Pool: credit rules. */
    directory_pool_t pool;directory_pool_init(&pool);
    for(unsigned i=0;i<1000;i++)directory_pool_input(&pool,0,0,0,10,10,i);
    assert(directory_pool_percent(&pool)==0);                  /* held pad */
    for(unsigned i=0;i<1000;i++)directory_pool_input(&pool,0,0,0,(uint8_t)i,(uint8_t)i,i);
    assert(directory_pool_percent(&pool)>=50&&directory_pool_percent(&pool)<53); /* steady script slope: axes count, samples do not */
    uint8_t r[32];assert(directory_pool_finish(&pool,r)==DCON_ENTROPY);for(unsigned i=0;i<32;i++)assert(!r[i]);
    directory_pool_init(&pool);
    for(unsigned i=0;i<600;i++)directory_pool_input(&pool,0,(uint8_t)(i*7),0,(uint8_t)(100+(i%3)),100,i); /* trigger only */
    assert(directory_pool_percent(&pool)==50);                 /* samples alone: half, never 100 */
    assert(directory_pool_finish(&pool,r)==DCON_ENTROPY);
    /* Percent: exact parts, 100 only when every threshold is met, never falls. */
    {
        directory_pool_t t;
        memset(&t,0,sizeof t);assert(directory_pool_percent(&t)==0);
        t.events=128;assert(directory_pool_percent(&t)==25);
        t.events=255;t.max_x=t.max_y=64;assert(directory_pool_percent(&t)==99);
        t.events=256;t.max_x=63;assert(directory_pool_percent(&t)==99);
        t.max_x=64;t.max_y=63;assert(directory_pool_percent(&t)==99);
        t.max_y=64;assert(directory_pool_percent(&t)==100);
        t.events=100000;t.max_x=t.max_y=255;assert(directory_pool_percent(&t)==100);
        memset(&t,0,sizeof t);t.events=256;t.max_x=32;assert(directory_pool_percent(&t)==62); /* lagging axis still counts */
        directory_pool_init(&t);uint32_t s=9;unsigned last=0,hits=0;
        for(unsigned i=0;i<2000;i++){s=s*1103515245u+12345u;directory_pool_input(&t,0,0,0,(uint8_t)(s>>16),(uint8_t)(s>>24),i);
            const unsigned now=directory_pool_percent(&t);assert(now>=last&&now<=100);last=now;
            if(now==100){hits++;assert(t.events>=DCON_EVENTS_NEEDED&&t.max_x-t.min_x>=64&&t.max_y-t.min_y>=64);}}
        assert(hits);uint8_t done[32];assert(directory_pool_finish(&t,done)==DCON_OK);
    }
    uint8_t first[32];
    for(unsigned run=0;run<2;run++) {
        directory_pool_init(&pool);uint32_t s=run?77u:5u;
        for(unsigned i=0;i<600;i++){s=s*1103515245u+12345u;directory_pool_input(&pool,s>>28,(uint8_t)(s>>8),(uint8_t)(s>>12),(uint8_t)(s>>16),(uint8_t)(s>>20),i*16000000ull);}
        assert(directory_pool_percent(&pool)==100);
        assert(directory_pool_finish(&pool,r)==DCON_OK);
        if(run)assert(memcmp(first,r,32));
        memcpy(first,r,32);
    }
    /* Fresh card: both written, read back, other save intact, clock and session set. */
    reset(200);
    assert(directory_console_setup(&ops,root,0)==DCON_OK);
    assert(find("HALONETK")->present&&find("HALONETR")->present&&writes==2&&time_calls==1&&blocks==198);
    assert(files[2].body[0]==0xee&&files[2].size==16&&clock_set==(int)server_utc&&armed==1&&armed_expiry==server_utc+DCON_WINDOW_SECONDS);
    const uint8_t *rec=find("HALONETR")->body;
    assert(directory_seed_intact(rec)&&rd32(rec+44)==2&&rd32(rec+48)==server_utc&&rd32(rec+56)==server_utc+DCON_WINDOW_SECONDS);
    /* Flag 2 alone never passes the attested-clock rule; only a session does. */
    assert(directory_seed_validate(rec,server_utc)==DIRECTORY_SEED_CLOCK);
    assert(memcmp(rec+8,tls_seen,32)&&memcmp(find("HALONETK")->body+8,rec+8,32)&&memcmp(find("HALONETK")->body+8,tls_seen,32));
    dump(dir,"HALONETK",find("HALONETK")->body,104);dump(dir,"HALONETR",rec,96);
    /* Enrollment: exact proof, oracle in Python. */
    assert(directory_console_enroll(&ops)==DCON_OK&&posts==2);
    dump(dir,"register.json",last_register,strlen(last_register));
    uint8_t key[104];memcpy(key,find("HALONETK")->body,104);
    /* Second setup never replaces the identity. */
    writes=0;uint8_t seed_before[96];memcpy(seed_before,rec,96);
    assert(directory_console_setup(&ops,root,1)==DCON_OK);assert(!memcmp(key,find("HALONETK")->body,104));
    assert(memcmp(seed_before+8,rec+8,32)); /* ratcheted */
    /* Renewal: ratchet persists before output; window reopens; counter up; output differs from every stored seed. */
    memcpy(seed_before,rec,96);server_utc+=40u*86400u;writes=0;armed=0;
    const uint8_t extra[4]={9,9,9,9};
    assert(directory_console_sync(&ops,extra,4)==DCON_OK);
    assert(writes==2&&armed==1&&rd32(rec+40)==rd32(seed_before+40)+1&&rd32(rec+56)==server_utc+DCON_WINDOW_SECONDS);
    assert(memcmp(rec+8,seed_before+8,32)&&memcmp(tls_seen,seed_before+8,32)&&memcmp(tls_seen,rec+8,32));
    /* Network down after ratchet: state advanced, not rewound, nothing armed. */
    memcpy(seed_before,rec,96);time_error=1;armed=0;
    assert(directory_console_sync(&ops,extra,4)==DCON_NET&&!armed&&memcmp(rec+8,seed_before+8,32));time_error=0;
    /* Older signed time than last use: refused. */
    memcpy(seed_before,rec,96);uint32_t past=server_utc;server_utc=past-1;armed=0;
    assert(directory_console_sync(&ops,extra,4)==DCON_STALE&&!armed);server_utc=past;
    /* Readback mismatch: no output. */
    corrupt_readback=1;armed=0;time_calls=0;assert(directory_console_sync(&ops,extra,4)==DCON_IO&&!armed&&!time_calls);corrupt_readback=0;
    /* That left a bad record: sync refuses; setup replaces it, identity untouched. */
    assert(!directory_seed_intact(rec)&&directory_console_sync(&ops,extra,4)==DCON_SEED_BAD);
    assert(directory_console_setup(&ops,root,1)==DCON_OK&&directory_seed_intact(rec)&&!memcmp(key,find("HALONETK")->body,104));
    /* Refusals. */
    reset(0);time_calls=0;assert(directory_console_setup(&ops,root,0)==DCON_FULL&&!writes&&!time_calls);
    reset(1);assert(directory_console_setup(&ops,root,1)==DCON_FULL&&!writes&&!time_calls);
    reset(1);assert(directory_console_setup(&ops,root,0)==DCON_OK&&!find("HALONETK")->present&&find("HALONETR")->present); /* join only */
    assert(directory_console_enroll(&ops)==DCON_KEY_BAD&&!posts);
    reset(200);read_error=1;assert(directory_console_setup(&ops,root,0)==DCON_IO&&!writes);
    reset(200);time_error=1;assert(directory_console_setup(&ops,root,0)==DCON_NET&&!writes&&!find("HALONETR")->present);
    /* Corrupt identity: hosting refuses, join leaves it alone. */
    reset(200);file_t *k=find("HALONETK");k->present=1;k->size=104;memset(k->body,0x33,104);uint8_t junk[104];memcpy(junk,k->body,104);
    assert(directory_console_setup(&ops,root,1)==DCON_KEY_BAD&&!writes);
    assert(directory_console_setup(&ops,root,0)==DCON_OK&&!memcmp(junk,k->body,104));
    /* Power loss on key write: no seed, no armed session. */
    reset(200);fail_write_at=0;assert(directory_console_setup(&ops,root,0)==DCON_IO&&!armed&&!find("HALONETR")->present);
    /* Power loss on seed write: key stays; retry replaces only the seed. */
    reset(200);fail_write_at=1;assert(directory_console_setup(&ops,root,0)==DCON_IO&&!armed&&find("HALONETK")->present);
    memcpy(key,find("HALONETK")->body,104);fail_write_at=-1;
    assert(directory_console_setup(&ops,root,0)==DCON_OK&&!memcmp(key,find("HALONETK")->body,104)&&armed==1);
    /* Enrollment failures keep the VMU. */
    refuse_register=1;assert(directory_console_enroll(&ops)==DCON_ENROLL&&!memcmp(key,find("HALONETK")->body,104));refuse_register=0;
    /* Hostile challenge: tampered master id or binding shape is not signed. */
    char saved[600];strcpy(saved,challenge_reply);
    char *m=strstr(challenge_reply,"masterKeyId\": \"");assert(m);m[15]^=1;posts=0;
    assert(directory_console_enroll(&ops)==DCON_ENROLL&&posts==1);strcpy(challenge_reply,saved);
    m=strstr(challenge_reply,"sessionBinding\": \"");assert(m);m[18]='Z';posts=0;
    assert(directory_console_enroll(&ops)==DCON_ENROLL&&posts==1);strcpy(challenge_reply,saved);
    m=strstr(challenge_reply,"\"expires\": ");assert(m);m[11]=m[11]=='9'?'8':'9';posts=0;
    assert(directory_console_enroll(&ops)==DCON_ENROLL&&posts==1);
    /* Session arming used by directory_seed_take: no VMU write after arm. */
    directory_seed_session_t session;memset(&session,0,sizeof session);uint8_t material[64]={7},out1[64],out2[64];
    directory_seed_arm(&session,&ops,material,1000,2000);assert(session.armed);
    assert(directory_seed_take(&session,&ops,NULL,NULL,1500,out1)==DIRECTORY_SEED_OK);
    assert(directory_seed_take(&session,&ops,NULL,NULL,1500,out2)==DIRECTORY_SEED_OK&&memcmp(out1,out2,64));
    (void)armed_utc;
    puts("directory console pool/setup/sync/refusal/enroll checks PASS");return 0;
}

/* KOS side of console setup: silent key pool (#271), TLS worker, VMU files. Menu only, all heap, freed at the end. */
#include "directory_console_kos.h"
#include "../vmu_save_icon.h"
#include "directory_console.h"
#include "directory_fetch.h"
#include "directory_dce.h"
#include "directory_platform.h"
#include "directory_setup.h"
#include "directory_seed.h"
#include "directory_crypto.h"
#include "../net.h"
#include "../net_proto.h"
#include <kos.h>
#include <arch/rtc.h>
#include <dc/maple.h>
#include <dc/syscalls.h>
#include <dc/maple/controller.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mbedtls/platform_util.h"
#include "../dce_mem.h"
#define MIN_HEAP (256u*1024u)
mutex_t *directory_platform_lock(void);
directory_seed_session_t *directory_platform_session(void);
typedef struct {
    directory_pool_t pool;
    mbedtls_sha256_context jit;   /* #271: timing at each socket step + the server's bytes of the first TLS request (the key's second source) */
    directory_request_t request;
    directory_endpoint_t endpoint;
    directory_dce_response_t dce;
    uint8_t root[32],random[64];
    void *device;
    kthread_t *thread;
    volatile int cancel,done;
    int result;
    uint8_t gather,hosting,gathered,random_ready;
    uint8_t why;   /* #339: DWHY_NO_CONFIG when the worker found no usable DIRDCE.CFG; else the result says it */
} console_t;
static console_t *c;
static void console_tap(const void *bytes,size_t size) {
    console_t *j=c;if(!j)return;
    const uint64_t ns=timer_ns_gettime64();
    mbedtls_sha256_update(&j->jit,(const uint8_t *)&ns,sizeof ns);
    if(size)mbedtls_sha256_update(&j->jit,(const uint8_t *)bytes,size);
}
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
/* Test images only: one row per step, never a secret. Heap low point sampled on the game thread each frame. */
static uint32_t heap_low=UINT32_MAX;
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
static const char *dcon_last_step="none";
static int dcon_last_result=-1;
void directory_fetch_last_text(char *out,size_t size);
void directory_console_last_text(char *out,size_t size) {
    char fetch[40];directory_fetch_last_text(fetch,sizeof fetch);
    snprintf(out,size,"%s R%d %s",dcon_last_step,dcon_last_result,fetch);
}
#endif
static void dcon_log(const char *step) {
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
    dcon_last_step=step;
#endif
    const uint32_t heap=directory_platform_heap_free();
    if(heap<heap_low)heap_low=heap;
    printf("DCON %s ms=%u heap=%u low=%u\n",step,(unsigned)timer_ms_gettime64(),(unsigned)heap,(unsigned)heap_low);
}
#else
#define dcon_log(step) ((void)0)
#endif
/* #339: one row a setup attempt on every image (step, result, link state, heap): release images said nothing (dcon_log is SERIAL_VERBOSE only). About 70 B, once a try. */
static uint8_t try_said;
static void try_row(const char *step,int result) {
    if(try_said)return;
    try_said=1;
    printf("ONLINE SETUP: %s r=%d link=%d heap=%u KB\n",step,result,(int)net_link_state(),(unsigned)(directory_platform_heap_free()/1024u));
}
static volatile uint8_t vmu_writing; /* worker sets it around the real write; the game thread shows the save line only then */
int directory_console_active(void){return c!=NULL;}
void directory_console_kos_set_clock(uint32_t utc) {
    /* RAM only. The RTC, BIOS clock and other software keep their time. */
    dc_boot_time=(time_t)utc-(time_t)(timer_ms_gettime64()/1000);
}
#ifdef DCON_TEST_PULL_VMU
static int pulled; /* test image only: the second write fails once, as if the card left and came back */
#endif
static int file_read(void *context,const char *name,uint8_t *body,size_t size) {
#ifdef DCON_TEST_PULL_VMU
#endif
    void *data=NULL;int length=0,result=-1;vmu_pkg_t package;
    if((void *)maple_enum_type(0,MAPLE_FUNC_MEMCARD)!=context)return -1;
    if(mutex_lock_timed(directory_platform_lock(),3000))return -1;
    const int status=vmufs_read(context,name,&data,&length);
    if(status==-2)result=0;
    else if(status>=0) {
        if(length>=128&&!vmu_pkg_parse(data,(size_t)length,&package)&&package.data_len==(int)size){dce_memcpy(body,package.data,size);result=1;}
        else result=-2;
    }
    if(data){if(length>0)mbedtls_platform_zeroize(data,(size_t)length);free(data);}
    mutex_unlock(directory_platform_lock());return result;
}
static int file_write(void *context,const char *name,const uint8_t *body,size_t size,int replace) {
    vmu_pkg_t package;uint8_t *data=NULL;int length=0,result=0;
    const int key=!strcmp(name,"HALONETK");
#ifdef DCON_TEST_PULL_VMU
    if(++pulled==2)return 0;
#endif
    dce_memset(&package,0,sizeof package);
    strcpy(package.desc_short,key?"Halo host key":"Halo network RNG");
    strcpy(package.desc_long,key?"Private directory host identity":"Private device network seed");strcpy(package.app_id,"HaloDCE");
    vmu_halo_icon_apply(&package);
    package.data=(uint8_t *)body;package.data_len=(int)size;
    if((void *)maple_enum_type(0,MAPLE_FUNC_MEMCARD)!=context||vmu_pkg_build(&package,&data,&length)<0)return 0;
    if(!mutex_lock_timed(directory_platform_lock(),3000)) {
        /* No VMUFS_OVERWRITE: vmufs refuses an existing file. */
        dcon_log(key?"write-key":"write-seed");
        vmu_writing=1;
        result=vmufs_write(context,name,data,length,replace?VMUFS_OVERWRITE:0)>=0;
        vmu_writing=0;
        dcon_log(result?"write-ok":"write-fail");
        mutex_unlock(directory_platform_lock());
    }
    mbedtls_platform_zeroize(data,(size_t)length);free(data);return result;
}
static int file_space(void *context) {
    if(mutex_lock_timed(directory_platform_lock(),3000))return -1;
    const int blocks=vmufs_free_blocks(context);
    mutex_unlock(directory_platform_lock());return blocks;
}
static void set_clock(void *context,uint32_t utc){(void)context;directory_console_kos_set_clock(utc);}
static void arm(void *context,const uint8_t material[64],uint32_t utc,uint32_t expiry) {
    if(mutex_lock_timed(directory_platform_lock(),3000))return;
    directory_seed_arm(directory_platform_session(),context,material,utc,expiry);
    mutex_unlock(directory_platform_lock());
}
void directory_console_kos_vmu_ops(directory_console_ops_t *o,void *device) {
    dce_memset(o,0,sizeof *o);o->context=device;o->read=file_read;o->write=file_write;o->free_blocks=file_space;o->set_clock=set_clock;o->arm=arm;
}
#ifndef DIRECTORY_CONSOLE_VMU_ONLY
#include "directory_runtime.h"
#include <mbedtls/hkdf.h>
#include <mbedtls/md.h>
static int stopped(void *context){return ((console_t *)context)->cancel;}
static uint32_t ms(void *context){(void)context;return (uint32_t)timer_ms_gettime64();}
static int bootstrap_seed(void *context,uint8_t out[64],uint32_t *utc) {
    console_t *j=context;
    if(!j->random_ready)return DB_ERR_ENTROPY;
    dce_memcpy(out,j->random,64);mbedtls_platform_zeroize(j->random,64);j->random_ready=0;*utc=1;return DB_ERR_NONE;
}
static int live_seed(void *context,uint8_t out[64],uint32_t *utc){(void)context;return directory_platform_seed(out,utc);}
/* ops.context is the card for VMU calls; network seams use c, alive until join. */
static int signed_time(void *context,const uint8_t random[64],uint32_t *utc,uint8_t salt[32]) {
    (void)context;console_t *j=c;
    const directory_fetch_ops_t ops={j,stopped,ms,bootstrap_seed};
    /* Freshness: the server signs this nonce (F-DIR-SIGNED-TIME). */
    uint8_t keys[64+64+16];char nonce[33];char path[80];
    if(mbedtls_hkdf(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),NULL,0,random,64,(const unsigned char *)"HaloDCE time",12,keys,sizeof keys))return DB_ERR_ENTROPY;
    for(unsigned i=0;i<16;i++)snprintf(nonce+i*2,3,"%02x",keys[128+i]);
    snprintf(path,sizeof path,"/v1/dce/servers?limit=1&nonce=%s",nonce);
    directory_http_request_t http={"GET",path,NULL,NULL,0,200,1,0};
    directory_http_reply_t reply;
    dce_memcpy(j->random,keys,64);j->random_ready=1;
    dcon_log("time-start");
    mbedtls_sha256_init(&j->jit);mbedtls_sha256_starts(&j->jit,0);directory_fetch_tap=console_tap;
    int error=directory_https(&j->request,&j->endpoint,&ops,&http,&reply);
    directory_fetch_tap=NULL;
    j->random_ready=0;mbedtls_platform_zeroize(j->random,64);mbedtls_platform_zeroize(keys,sizeof keys);
    dcon_log(error?"time-fail":"time-reply");
    if(error)return error;
    /* Signature-Time is unsigned: only a guess for the parser, which requires it to match signed master.time. */
    uint32_t stamp=0;
    for(const char *p=reply.signature_time;*p;p++)stamp=stamp*10u+(uint32_t)(*p-'0');
    directory_headers_t headers={{reply.signature,strlen(reply.signature)},{reply.key,strlen(reply.key)}};
    directory_trust_t trust={0};dce_memcpy(trust.key,j->endpoint.master_key,32);
    trust.now=stamp;trust.time_trusted=1;trust.network_version=NET_DIRECTORY_VERSION;trust.nonce=nonce;
    directory_crypto_t crypto;directory_crypto_native(&crypto);
    if(!stamp||!directory_dce_read(&j->dce,j->request.response,j->request.length,&headers,&trust,&crypto,reply.signature_time))return DB_ERR_VERIFY;
    *utc=j->dce.master_time;
    /* salt = SHA-256(reply || jitter digest): the key's HKDF salt now also holds the timing of every socket step and the server's handshake bytes (#271; ESTIMATE: tens of bits at best) */
    uint8_t jitter[32];mbedtls_sha256_context h;
    mbedtls_sha256_init(&h);
    int bad=mbedtls_sha256_finish(&j->jit,jitter)||mbedtls_sha256_starts(&h,0)||mbedtls_sha256_update(&h,j->request.response,j->request.length)||mbedtls_sha256_update(&h,jitter,sizeof jitter)||mbedtls_sha256_finish(&h,salt);
    mbedtls_sha256_free(&h);mbedtls_sha256_free(&j->jit);mbedtls_platform_zeroize(jitter,sizeof jitter);
    return bad?DB_ERR_VERIFY:DB_ERR_NONE;
}
static int post(void *context,const char *route,const char *body,size_t size,char *out,size_t capacity,size_t *length) {
    (void)context;console_t *j=c;char path[64];
    snprintf(path,sizeof path,"/v1/public-enrollment/%s",route);
    const directory_fetch_ops_t ops={j,stopped,ms,live_seed};
    dcon_log(route);
    const directory_http_request_t http={"POST",path,NULL,(const uint8_t *)body,size,200,0,1};
    directory_http_reply_t reply;
    const int error=directory_https(&j->request,&j->endpoint,&ops,&http,&reply);
    if(error)return error;
    if(j->request.length>capacity)return DB_ERR_VERIFY;
    dce_memcpy(out,j->request.response,j->request.length);*length=j->request.length;return 0;
}
/* The listing worker's enrollment, on its own request and thread: only after a PUT was refused as not approved. */
static directory_request_t *listing_request;
static const directory_endpoint_t *listing_endpoint;
static const directory_fetch_ops_t *listing_ops;
static int listing_post(void *context,const char *route,const char *body,size_t size,char *out,size_t capacity,size_t *length) {
    (void)context;char path[64];
    snprintf(path,sizeof path,"/v1/public-enrollment/%s",route);
    dcon_log(route);
    const directory_http_request_t http={"POST",path,NULL,(const uint8_t *)body,size,200,0,1};
    directory_http_reply_t reply;
    const int error=directory_https(listing_request,listing_endpoint,listing_ops,&http,&reply);
    if(error)return error;
    if(listing_request->length>capacity)return DB_ERR_VERIFY;
    dce_memcpy(out,listing_request->response,listing_request->length);*length=listing_request->length;return 0;
}
int directory_console_enroll_listing(directory_request_t *request,const directory_endpoint_t *endpoint,const directory_fetch_ops_t *ops) {
    directory_console_ops_t o;
    directory_console_kos_vmu_ops(&o,(void *)directory_platform_device());
    o.post=listing_post;o.master_key=endpoint->master_key;
    listing_request=request;listing_endpoint=endpoint;listing_ops=ops;
    return directory_console_enroll(&o);
}
static void *worker(void *context) {
    directory_stack_paint();
    console_t *j=context;directory_console_ops_t o;
    dcon_log("worker-start");
    directory_console_kos_vmu_ops(&o,j->device);
    o.signed_time=signed_time;o.post=post;o.master_key=j->endpoint.master_key;
    if(!directory_runtime_endpoint(&j->endpoint,DB_PROTOCOL_DCE)||j->endpoint.network_version!=NET_DIRECTORY_VERSION){j->result=DCON_NET;j->why=DWHY_NO_CONFIG;}   /* #339: no DIRDCE.CFG, or one of another version */
    else if(j->gather)j->result=directory_console_setup(&o,j->root,j->hosting);
    else if(!directory_platform_session()->armed) {
        const struct {uint64_t ns;time_t rtc;uintptr_t stack;uint32_t ip;} extra={timer_ns_gettime64(),rtc_unix_secs(),(uintptr_t)&o,net_link_ip()};
        j->result=directory_console_sync(&o,(const uint8_t *)&extra,sizeof extra);
    }
    if(!j->result&&j->gather&&!j->cancel)(void)directory_console_enroll(&o); /* failure keeps VMU; a refused PUT enrolls again */
    mbedtls_platform_zeroize(j->root,sizeof j->root);
    dcon_log(j->result?"worker-fail":"worker-ok");
    directory_stack_row();
    __sync_synchronize();j->done=1;return NULL;
}
static void passive_step(void);
#ifndef DIRECTORY_CONFIG_ROOT
#define DIRECTORY_CONFIG_ROOT "/cd"   /* as directory_runtime.c */
#endif
/* #339: the disc's public directory config (DIRDCE.CFG, tools/net/stage_directory_config.py) is there: checked before any dial, so a disc without it says so at once. */
static int disc_configured(void) {
    FILE *f=fopen(DIRECTORY_CONFIG_ROOT "/DIRDCE.CFG","rb");
    if(!f)return 0;
    fclose(f);return 1;
}
int directory_console_disc_configured(void){return disc_configured();}
int directory_console_begin(int gather,int hosting) {
    if(c)return 1;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    printf("DCON job=%u\n",(unsigned)sizeof(console_t));heap_low=UINT32_MAX;dcon_log("begin");
#endif
    try_said=0;directory_setup_why_clear();
    maple_device_t *device=maple_enum_type(0,MAPLE_FUNC_MEMCARD);
    if(!disc_configured()){try_row("no-config",DCON_NET);directory_setup_fail(DSET_SETUP_FAILED,DWHY_NO_CONFIG);return 0;}
    if(!device){try_row("no-vmu",DCON_IO);directory_setup_fail(DSET_SETUP_FAILED,DWHY_NO_VMU);return 0;}
    if(directory_platform_heap_free()<MIN_HEAP||!(c=calloc(1,sizeof *c))){try_row("memory",DCON_IO);directory_setup_fail(DSET_SETUP_FAILED,DWHY_MEMORY);return 0;}
    c->device=device;c->gather=(uint8_t)(gather!=0);c->hosting=(uint8_t)(hosting!=0);
    if(gather){directory_pool_init(&c->pool);passive_step();}   /* #271: no wiggle screen; the pad is a free bonus while the link comes up */
    else c->gathered=1;
    directory_setup_present(DSET_CONNECTING,0);
    return 1;
}
static uint8_t link_opened; /* this module opened the link (open_link); the link closes with it (close_opened_link) */
static void release(void) {
    if(!c)return;
    if(c->thread)thd_join(c->thread,NULL);
    mbedtls_platform_zeroize(c,sizeof *c);free(c);c=NULL;
}
/* Networking review C5 / E-2 (2026-11-09), narrowed by the 2026-11-10 rework (review 21): this console closes a link it opened only while its own
 * setup runs: on a cancel (menu_online_cancel: B, or any d-pad press on the page) and on a failed setup. A finished setup hands the link on to its
 * next step (the list, the host, the lobby) and forgets it, so no later cancel from those screens closes a link they are using. */
static int open_link(void) {
    if(net_link_open(0,NULL)<0)return -1;
    link_opened=1;
    return 0;
}
static void close_opened_link(void) {
    if(!link_opened)return;
    link_opened=0;
    net_link_close();
}
void directory_console_cancel(void) {
    if(!c)return;   /* no setup running: nothing this console opened is still its to close (a finished setup handed its link on) */
    c->cancel=1;
    if(!c->thread){release();close_opened_link();}
}
static void passive_step(void) {
    maple_device_t *pad=maple_enum_type(0,MAPLE_FUNC_CONTROLLER);
    cont_state_t *s=pad?maple_dev_status(pad):NULL;
    if(s)directory_pool_input(&c->pool,s->buttons,(uint8_t)s->ltrig,(uint8_t)s->rtrig,(uint8_t)s->joyx,(uint8_t)s->joyy,timer_ns_gettime64());
}
static void fail(uint8_t why,const char *step){try_row(step,-1);release();close_opened_link();directory_setup_fail(DSET_SETUP_FAILED,why);}
int directory_console_poll(void) {
    if(!c)return 0;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    {const uint32_t heap=directory_platform_heap_free();if(heap<heap_low)heap_low=heap;}
#endif
    if(!c->thread) {
        if(!c->gathered)passive_step();
        if(net_link_state()==NET_L_DOWN){if(open_link()<0)fail(DWHY_NO_NETWORK,"link-open");return 0;}
        if(net_link_state()==NET_L_FAILED){net_link_close();fail(DWHY_NO_NETWORK,"link-failed");return 0;}
        if(net_link_state()!=NET_L_UP)return 0;
        if(!c->gathered) {   /* the key is made once the link is up (its timing is in the pool): boot clock, timers, uptime, stack, the console's own ID */
            const struct {uint64_t ns,ms,id;time_t rtc;uintptr_t stack;} extra={timer_ns_gettime64(),timer_ms_gettime64(),syscall_sysinfo_id(),rtc_unix_secs(),(uintptr_t)&c};
            directory_pool_mix(&c->pool,&extra,sizeof extra);
            if(directory_pool_finish(&c->pool,c->root)){fail(DWHY_OTHER,"key");return 0;}
            c->gathered=1;dcon_log("key-made");
        }
        const kthread_attr_t attr={.create_detached=false,.stack_size=32*1024,.prio=PRIO_DEFAULT,.label="online-setup"};
        c->thread=thd_create_ex(&attr,worker,c);
        if(!c->thread)fail(DWHY_MEMORY,"thread");
        return 0;
    }
    if(!c->done){if(!c->cancel)directory_setup_present(vmu_writing?DSET_SAVING:DSET_CONNECTING,0);return 0;}
    __sync_synchronize();
    const int result=c->result,cancelled=c->cancel,no_config=c->why==DWHY_NO_CONFIG;release();
    if(cancelled||result)close_opened_link();   /* the setup did not finish: the link it opened goes with it */
    else link_opened=0;                          /* finished: the link is handed on to the next step, not closed here */
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG && defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    dcon_last_result=result;
#endif
    try_row(cancelled?"cancelled":!result?"ok":no_config?"no-config":"worker",result);
    if(cancelled){directory_setup_present(DSET_CANCELLED,0);return 0;}
    if(!result)return 1;
    if(result==DCON_FULL){directory_setup_present(DSET_FULL,0);return 0;}   /* its own note names the blocks it needs */
    const uint8_t why=no_config?DWHY_NO_CONFIG:result==DCON_NET?DWHY_SERVER:result==DCON_VERIFY||result==DCON_ENROLL?DWHY_VERIFY:result==DCON_IO?DWHY_VMU_SAVE:
                      result==DCON_KEY_BAD||result==DCON_SEED_BAD?DWHY_DAMAGED:result==DCON_STALE?DWHY_CLOCK:DWHY_OTHER;
    directory_setup_fail(result==DCON_KEY_BAD||result==DCON_SEED_BAD||result==DCON_STALE?DSET_CORRUPT:DSET_SETUP_FAILED,why);
    return 0;
}
#endif

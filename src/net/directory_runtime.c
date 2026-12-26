/* KOS owner-thread/worker boundary. OpenCE master_list.c's authenticated fetch,
 * adapted to bounded menu-only storage and KOS sockets/VMU entropy. */
#include "directory_runtime.h"
#include "../vmu_save_icon.h"
#include "directory_fetch.h"
#include "directory_seed.h"
#include "directory_platform.h"
#include "directory_setup.h"
#include "directory_crypto.h"
#include "opence_session.h"
#include "../net.h"
#include "../net_limits.h"
#include "../map_mp.h"
#include "../mp_data.h"
#include "../net_proto.h"
#include <kos.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../dce_mem.h"
#ifdef __DREAMCAST__
#include <malloc.h>
#include <arch/arch.h>
#include <arch/stack.h>
#include <kos/mm.h>
#endif
#include "mbedtls/platform_util.h"
#include "mbedtls/sha256.h"
#include "monocypher-ed25519.h"
#define SEED_FILE "HALONETR"
#ifndef DIRECTORY_CONFIG_ROOT
#define DIRECTORY_CONFIG_ROOT "/cd"
#endif
typedef struct {
    directory_request_t request;
    directory_endpoint_t endpoint;
    directory_dce_response_t dce;
    uint8_t compatible[DIRECTORY_ROWS_MAX];
    kthread_t *thread;
    volatile int cancel,done;
    int error;
    uint32_t started, trusted_utc, trusted_ms;
    uint8_t protocol;
} directory_job_t;
static directory_job_t *job;
static directory_browser_view_t view;
static unsigned pending_protocol;
static int wanted;
static mutex_t seed_lock=MUTEX_INITIALIZER;
static directory_seed_session_t seed_session;
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
#include "directory_console_kos.h"
void directory_platform_disarm(void){
    if(mutex_lock_timed(&seed_lock,100))return;
    mbedtls_platform_zeroize(&seed_session,sizeof seed_session);
    mutex_unlock(&seed_lock);
}
mutex_t *directory_platform_lock(void){return &seed_lock;}
directory_seed_session_t *directory_platform_session(void){return &seed_session;}
#endif

uintptr_t directory_platform_device(void) {
    return (uintptr_t)maple_enum_type(0,MAPLE_FUNC_MEMCARD);
}
void directory_platform_check(int hosting,directory_setup_result_t *out) {
    dce_memset(out,0,sizeof *out);out->state=DSET_NO_CARD;
    maple_device_t *device=(maple_device_t *)directory_platform_device();
    if(!device)return;
    out->device=(uintptr_t)device;out->port=(uint8_t)device->port;out->unit=(uint8_t)device->unit;
    if(mutex_lock_timed(&seed_lock,3000)){out->state=DSET_IO;return;}
    const char *const names[2]={"HALONETR","HALONETK"};
    uint8_t secret[64]={0},public_key[32]={0},seed_bytes[32]={0},digest[32]={0};
    time_t now=time(NULL);out->state=DSET_READY;
    for(unsigned i=0;i<(hosting?2u:1u);i++) {
        void *data=NULL;int length=0;vmu_pkg_t package;
        int result=vmufs_read(device,names[i],&data,&length);
        if(result==-2){out->needed+=2;continue;}
        if(result<0){out->state=DSET_IO;break;}
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
        /* The ONLINE SETUP page's "valid until": the seed record's expiry, whatever else this check finds. */
        if(!i&&length>=128&&!vmu_pkg_parse(data,(size_t)length,&package)&&package.data_len==(int)DIRECTORY_SEED_BYTES&&directory_seed_intact(package.data))
            out->until=net_get32(package.data+56);
#endif
        if(length<128||vmu_pkg_parse(data,(size_t)length,&package)||package.data_len!=(i?104:(int)DIRECTORY_SEED_BYTES))
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
            out->state=i?DSET_CORRUPT:DSET_NEEDS_TRANSFER; /* a torn seed write fails the package CRC: fresh gather replaces it */
#else
            out->state=DSET_CORRUPT;
#endif
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
        else if(!i&&!directory_seed_intact(package.data))out->state=DSET_NEEDS_TRANSFER; /* fresh gather replaces it, old bytes never reused */
        else if(!i&&net_get32(package.data+44)==2) {
            const int armed=seed_session.armed&&seed_session.device==(void *)device;
            if(!armed)out->state=DSET_SYNC;
        }
#endif
        else if(!i) {
            if(now<0||(uint64_t)now>UINT32_MAX)out->state=DSET_CLOCK;
            else {
                result=directory_seed_validate(package.data,(uint32_t)now);
                if(result==DIRECTORY_SEED_CLOCK)out->state=
                    net_get32(package.data+44)!=1||(uint32_t)now>net_get32(package.data+56)?DSET_RENEW:DSET_CLOCK;
                else if(result)out->state=DSET_CORRUPT;
            }
        } else if(memcmp(package.data,"DCESIGN1",8)||mbedtls_sha256(package.data,72,digest,0)||memcmp(digest,package.data+72,32))out->state=DSET_CORRUPT;
        else {
            dce_memcpy(seed_bytes,package.data+8,32);crypto_ed25519_key_pair(secret,public_key,seed_bytes);
            if(memcmp(public_key,package.data+40,32))out->state=DSET_CORRUPT;
        }
        if(data){if(length>0)mbedtls_platform_zeroize(data,(size_t)length);free(data);}
        if(out->state!=DSET_READY)break;
    }
    if(out->state==DSET_READY&&out->needed) {
        int free_blocks=vmufs_free_blocks(device);
        out->state=free_blocks<0?DSET_IO:free_blocks<out->needed?DSET_FULL:DSET_NEEDS_TRANSFER;
    }
    if(directory_platform_device()!=(uintptr_t)device)out->state=DSET_CHANGED;
    mbedtls_platform_zeroize(secret,sizeof secret);mbedtls_platform_zeroize(public_key,sizeof public_key);
    mbedtls_platform_zeroize(seed_bytes,sizeof seed_bytes);mbedtls_platform_zeroize(digest,sizeof digest);
    mutex_unlock(&seed_lock);
}

static int seed_read(void *context,uint8_t out[DIRECTORY_SEED_BYTES]) {
    maple_device_t *device=context;void *data=NULL;int length=0,result=0;
    if(vmufs_read(device,SEED_FILE,&data,&length)<0)return 0;
    vmu_pkg_t package;
    if(length>=128&&vmu_pkg_parse(data,(size_t)length,&package)==0&&package.data_len==DIRECTORY_SEED_BYTES) {
        dce_memcpy(out,package.data,DIRECTORY_SEED_BYTES);result=1;
    }
    if(data){if(length>0)mbedtls_platform_zeroize(data,(size_t)length);free(data);}return result;
}
static int seed_write(void *context,const uint8_t in[DIRECTORY_SEED_BYTES]) {
    vmu_pkg_t package={0};uint8_t *data=NULL;int length=0;
    strcpy(package.desc_short,"Halo network RNG");
    strcpy(package.desc_long,"Private device network seed");strcpy(package.app_id,"HaloDCE");
    vmu_halo_icon_apply(&package);
    package.data=(uint8_t *)in;package.data_len=DIRECTORY_SEED_BYTES;
    if(vmu_pkg_build(&package,&data,&length)<0)return 0;
    int result=vmufs_write(context,SEED_FILE,data,length,VMUFS_OVERWRITE)>=0;
    mbedtls_platform_zeroize(data,(size_t)length);free(data);return result;
}
/* #338: the entropy is the VMU ratchet (directory_seed.c: HKDF over the seed the console setup provisioned from the PC's OS entropy, a counter step and a write-back
 * each take), the clock only bounds its use; on purpose no timer or RAM heuristic is mixed in. Its strength is the provisioning's: a copied or rolled-back VMU
 * repeats a state, which this hardware cannot detect (directory_seed.c header). */
int directory_platform_seed(uint8_t out[64],uint32_t *utc) {
    if(!out||!utc)return DB_ERR_ENTROPY;
    dce_memset(out,0,64);*utc=0;
    time_t now=time(NULL);
    if(now<0||(uint64_t)now>UINT32_MAX)return DB_ERR_CLOCK;
    maple_device_t *device=maple_enum_type(0,MAPLE_FUNC_MEMCARD);
    if(!device)return DB_ERR_ENTROPY;
    if(mutex_lock_timed(&seed_lock,3000))return DB_ERR_ENTROPY;
    int error=directory_seed_take(&seed_session,device,seed_read,seed_write,(uint32_t)now,out);
    mutex_unlock(&seed_lock);
    if(error)return error==DIRECTORY_SEED_CLOCK?DB_ERR_CLOCK:DB_ERR_ENTROPY;
    *utc=(uint32_t)now;return DB_ERR_NONE;
}
static int seed(void *context,uint8_t out[64],uint32_t *utc) {
    directory_job_t *j=context;
    int error=directory_platform_seed(out,utc);
    if(!error){j->trusted_utc=*utc;j->trusted_ms=(uint32_t)timer_ms_gettime64();}
    return error;
}
uint32_t directory_platform_heap_free(void) {
#ifdef __DREAMCAST__
    const struct mallinfo info=mallinfo();   /* same number as NET link and LOADRAM (sys_free_ram) */
    return directory_heap_allocatable((uint32_t)info.fordblks,(uintptr_t)mm_sbrk(0),_arch_mem_top-THD_KERNEL_STACK_SIZE);
#else
    return UINT32_MAX;
#endif
}
int directory_platform_identity(uint8_t secret[64],uint8_t public_key[32]) {
    if(!secret||!public_key)return DB_ERR_IDENTITY;
    dce_memset(secret,0,64);dce_memset(public_key,0,32);
    maple_device_t *device=maple_enum_type(0,MAPLE_FUNC_MEMCARD);
    if(!device||mutex_lock_timed(&seed_lock,3000))return DB_ERR_IDENTITY;
    void *data=NULL;int length=0,error=DB_ERR_IDENTITY;
    uint8_t seed_bytes[32]={0},digest[32]={0};vmu_pkg_t package;
    if(vmufs_read(device,"HALONETK",&data,&length)<0)goto done;
    if(length<128||vmu_pkg_parse(data,(size_t)length,&package)||package.data_len!=104||memcmp(package.data,"DCESIGN1",8))goto done;
    if(mbedtls_sha256(package.data,72,digest,0)||memcmp(digest,package.data+72,32))goto done;
    dce_memcpy(seed_bytes,package.data+8,32);crypto_ed25519_key_pair(secret,public_key,seed_bytes);
    if(memcmp(public_key,package.data+40,32))goto done;
    error=DB_ERR_NONE;
done:
    if(data){if(length>0)mbedtls_platform_zeroize(data,(size_t)length);free(data);}
    mbedtls_platform_zeroize(seed_bytes,sizeof seed_bytes);mbedtls_platform_zeroize(digest,sizeof digest);
    if(error){mbedtls_platform_zeroize(secret,64);dce_memset(public_key,0,32);}
    mutex_unlock(&seed_lock);return error;
}
static int cancelled(void *context) { return ((directory_job_t *)context)->cancel; }
static uint32_t milliseconds(void *context) { (void)context;return (uint32_t)timer_ms_gettime64(); }
int directory_runtime_endpoint(directory_endpoint_t *e,unsigned protocol) {
    /* Public configuration only. Never stores private seed/signing keys. */
    FILE *f=fopen(protocol==DB_PROTOCOL_NATIVE?DIRECTORY_CONFIG_ROOT "/DIRNATIVE.CFG":DIRECTORY_CONFIG_ROOT "/DIRDCE.CFG","rb");
    if(!f)return 0;
    setvbuf(f,NULL,_IONBF,0);
    uint8_t header[46];int good=0;
    if(fread(header,1,sizeof header,f)!=sizeof header||
       (memcmp(header,"DCEDIR01",8)&&memcmp(header,"DCEDIR02",8)))goto done;
    e->advertised_port=0;
    if(header[7]=='2') {
        uint8_t port[2];if(fread(port,1,2,f)!=2)goto done;
        e->advertised_port=port[0]|(uint16_t)port[1]<<8;
        if(e->advertised_port&&e->advertised_port<1024)goto done;
    }
    unsigned host=header[10]|(unsigned)header[11]<<8,ca=header[12]|(unsigned)header[13]<<8;
    e->network_version=header[8]|(uint16_t)header[9]<<8;
    if(!host||host>=sizeof e->hostname||!ca||ca>sizeof e->certificate)goto done;
    dce_memcpy(e->master_key,header+14,32);
    if(fread(e->hostname,1,host,f)!=host||fread(e->certificate,1,ca,f)!=ca||fgetc(f)!=EOF)goto done;
    e->hostname[host]=0;e->certificate_size=ca;good=1;
done:fclose(f);return good;
}
static int fetch_dce(directory_job_t *j,const directory_fetch_ops_t *ops) {
    const directory_http_request_t http={"GET","/v1/dce/servers?limit=16",NULL,NULL,0,200};
    directory_http_reply_t reply;int error=directory_https(&j->request,&j->endpoint,ops,&http,&reply);
    if(error)return error;
    directory_headers_t h={{reply.signature,strlen(reply.signature)},{reply.key,strlen(reply.key)}};
    directory_trust_t trust={0};dce_memcpy(trust.key,j->endpoint.master_key,32);
    trust.now=reply.utc;trust.time_trusted=1;trust.network_version=NET_DIRECTORY_VERSION;
    directory_crypto_t crypto;directory_crypto_native(&crypto);
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    const int read=directory_dce_read(&j->dce,j->request.response,j->request.length,&h,&trust,&crypto,reply.signature_time);
    directory_read_diagnostic(read,trust.now,reply.signature_time,j->request.length,j->dce.count);
    if(!read)return DB_ERR_VERIFY;
#else
    if(!directory_dce_read(&j->dce,j->request.response,j->request.length,&h,&trust,&crypto,reply.signature_time))return DB_ERR_VERIFY;
#endif
    /* Rows age from the list's signed time, not the console's clock, and the console's clock takes that time. */
    if(j->dce.master_time){j->trusted_utc=j->dce.master_time;j->trusted_ms=(uint32_t)timer_ms_gettime64();}
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    directory_console_kos_set_clock(j->dce.master_time);
#endif
    /* The version value and the map's value from the build: no disc read (11-05, src/net/mp_data_kos.c) */
    const uint32_t build=mp_data_build();
    for(unsigned i=0;i<j->dce.count;i++) {
        const directory_dce_entry_t *e=&j->dce.entries[i];
        if(e->build!=build||e->map>=MAP_MP_COUNT)continue;
        j->compatible[i]=mp_data_map_crc(e->map)==e->map_crc;
    }
    return cancelled(j)?DB_ERR_NETWORK:DB_ERR_NONE;
}
static void *fetch_worker(void *context) {
    directory_job_t *j=context;
    directory_fetch_ops_t ops={j,cancelled,milliseconds,seed};
    const unsigned version=j->protocol==DB_PROTOCOL_DCE?NET_DIRECTORY_VERSION:OPENCE_SESSION_NETWORK_VERSION;
    j->error=directory_runtime_endpoint(&j->endpoint,j->protocol)&&j->endpoint.network_version==version?
        (j->protocol==DB_PROTOCOL_DCE?fetch_dce(j,&ops):directory_fetch(&j->request,&j->endpoint,&ops)):DB_ERR_CONFIG;
    __sync_synchronize();j->done=1;return NULL;
}
static void *fetch_worker_painted(void *context) {directory_stack_paint();void *r=fetch_worker(context);directory_stack_row();return r;}
static void release_job(void) {
    if(!job)return;
    const int close_native=!wanted&&job->protocol==DB_PROTOCOL_NATIVE;
    if(job->thread)thd_join(job->thread,NULL);
    mbedtls_platform_zeroize(job,sizeof *job);free(job);job=NULL;
    if(close_native)net_link_close_unless_held();   /* F-NET-CONNECT-FIRST: the MULTIPLAYER menus keep an UP link; menu_net_leave drops it */
}
static void clean_text(char *out,size_t cap,const char *in) {
    size_t n=0;
    /* Current console font has no UTF8 decoder. Restrict display to printable
     * ASCII; signature verification still uses untouched authenticated bytes. */
    while(*in&&n+1<cap) { unsigned c=(unsigned char)*in++;out[n++]=c>=32&&c<127?(char)c:'?'; }
    out[n]=0;
}
void directory_runtime_refresh(unsigned protocol) {
    if(protocol!=DB_PROTOCOL_DCE&&protocol!=DB_PROTOCOL_NATIVE)return;
    if(view.protocol!=protocol)view.count=0;
    wanted=1;pending_protocol=protocol;
    if(job)job->cancel=1;
    view.protocol=(uint8_t)protocol;view.state=DB_LOADING;view.error=0;view.revision++;
    /* Retained rows may be drawn dim, but cannot join while refresh pending. */
}
void directory_runtime_cancel(void) {
    wanted=0;if(job)job->cancel=1;
    else if(view.protocol==DB_PROTOCOL_NATIVE&&net_link_state()!=NET_L_DOWN)net_link_close_unless_held();
    view.state=DB_CANCELLED;view.count=0;view.revision++;
}
/* Signed lifetime is checked at join; this shows it. An expired row stops
 * reading joinable, and a list with no live row left says so explicitly. */
static void expire_rows(void) {
    if(!job||!job->done||job->cancel||view.state!=DB_READY||!job->trusted_utc)return;
    const uint32_t elapsed=(uint32_t)(net_link_ms()-job->trusted_ms)/1000;
    if(elapsed>UINT32_MAX-job->trusted_utc)return;
    const uint32_t now=job->trusted_utc+elapsed;
    int live=0;
    for(unsigned i=0;i<view.count;i++) {
        const int expired=job->protocol==DB_PROTOCOL_DCE?job->dce.entries[i].expires<=now:
            job->request.result.entries[i].updated<=now&&now-job->request.result.entries[i].updated>=90;
        if(expired)view.rows[i].joinable=0;else live=1;
    }
    if(!live){view.state=DB_STALE;view.revision++;}
}
void directory_runtime_fail(unsigned error) {
    view.state=DB_ERROR;view.error=(uint8_t)error;view.count=0;view.revision++;
}
void directory_runtime_poll(void) {
    expire_rows();
    if(job&&job->done) {
        __sync_synchronize();
        if(job->cancel||!wanted)release_job();
        else if(view.state==DB_LOADING) {
            view.count=0;view.error=(uint8_t)job->error;
            if(job->error)view.state=DB_ERROR;
            else {
                if(job->protocol==DB_PROTOCOL_DCE)for(unsigned i=0;i<job->dce.count;i++) {
                    const directory_dce_entry_t *e=&job->dce.entries[i];
                    directory_browser_row_t *row=&view.rows[view.count++];
                    dce_memset(row,0,sizeof *row);
                    dce_memcpy(row->id,e->id,sizeof row->id);clean_text(row->name,sizeof row->name,e->name);
                    const map_mp_t *map=map_mp(MAP_MP_FIRST+e->map);
                    clean_text(row->map,sizeof row->map,map?map->info.title:"UNAVAILABLE");
                    clean_text(row->mode,sizeof row->mode,net_game_name(e->mode));
                    row->players=e->players;row->capacity=e->capacity;row->protocol=DB_PROTOCOL_DCE;
                    row->joinable=job->compatible[i]&&net_limit_row_open(e->players,e->capacity,e->flags,net_link_type())&&net_limit_w5500_room_ok(e->capacity,net_link_w5500());
                }
                else for(unsigned i=0;i<job->request.result.count;i++) {
                    const directory_entry_t *entry=&job->request.result.entries[i];
                    const directory_listing_t *l=&entry->listing;
                    directory_browser_row_t *row=&view.rows[view.count++];
                    dce_memset(row,0,sizeof *row);
                    dce_memcpy(row->id,entry->id,sizeof row->id);
                    clean_text(row->name,sizeof row->name,l->name);
                    clean_text(row->map,sizeof row->map,l->map);
                    clean_text(row->mode,sizeof row->mode,l->gametype);
                    row->players=l->players;row->capacity=l->capacity;row->protocol=job->protocol;
                    /* Native listing is invite discovery, never raw-IP/custom
                     * compatibility. Native invite transport enables this only
                     * after its authenticated resolution path is installed. */
                    row->joinable=0;
                }
                view.state=view.count?DB_READY:DB_EMPTY;
            }
            view.revision++;
            if(job->thread){thd_join(job->thread,NULL);job->thread=NULL;}
        }
    }
    if(!wanted||job)return;
    if(net_link_state()==NET_L_DOWN) {
        if(net_link_open(0,NULL)<0){view.state=DB_ERROR;view.error=DB_ERR_NETWORK;view.revision++;wanted=0;}
        return;
    }
    if(net_link_state()==NET_L_FAILED){view.state=DB_ERROR;view.error=DB_ERR_NETWORK;view.revision++;wanted=0;net_link_close();return;}
    if(net_link_state()!=NET_L_UP)return;
    job=calloc(1,sizeof *job);
    if(!job){view.state=DB_ERROR;view.error=DB_ERR_MEMORY;view.revision++;wanted=0;return;}
    job->protocol=(uint8_t)pending_protocol;job->started=net_link_ms();
    const kthread_attr_t attr={.create_detached=false,.stack_size=32*1024,.prio=PRIO_DEFAULT,.label="directory"};
    job->thread=thd_create_ex(&attr,fetch_worker_painted,job);
    if(!job->thread){release_job();view.state=DB_ERROR;view.error=DB_ERR_MEMORY;view.revision++;wanted=0;}
}
int directory_runtime_drained(void) { return !job; }
const directory_browser_view_t *directory_runtime_view(void) { return &view; }
int directory_runtime_select(unsigned row,directory_entry_t *out) {
    if(!out||!job||job->protocol!=DB_PROTOCOL_NATIVE||!job->done||job->cancel||view.state!=DB_READY||row>=view.count||!view.rows[row].joinable)return 0;
    const directory_entry_t *entry=&job->request.result.entries[row];
    const uint32_t elapsed=(uint32_t)(net_link_ms()-job->trusted_ms)/1000;
    if(!job->trusted_utc||elapsed>UINT32_MAX-job->trusted_utc)return 0;
    const uint32_t now=job->trusted_utc+elapsed;
    if(entry->updated<=now&&now-entry->updated>=90)return 0;
    *out=*entry;return 1;
}
int directory_runtime_select_dce(unsigned row,directory_dce_entry_t *out) {
    if(!out||!job||job->protocol!=DB_PROTOCOL_DCE||!job->done||job->cancel||view.state!=DB_READY||row>=view.count||!view.rows[row].joinable)return 0;
    const directory_dce_entry_t *entry=&job->dce.entries[row];
    const uint32_t elapsed=(uint32_t)(net_link_ms()-job->trusted_ms)/1000;
    if(!job->trusted_utc||elapsed>UINT32_MAX-job->trusted_utc||entry->expires<=job->trusted_utc+elapsed)return 0;
    *out=*entry;return 1;
}

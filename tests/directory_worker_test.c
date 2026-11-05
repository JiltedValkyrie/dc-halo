int net_link_type(void);
#include "net/directory_runtime.h"
#include "net/directory_fetch.h"
#include "net/directory_seed.h"
#include "net/opence_session.h"
#include "net.h"
#include "map_mp.h"
#include "net_manifest_io.h"
#include <time.h>
#include <kos.h>
#include <dc/vmu_pkg.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static kthread_t thread;
static int running,joins,closed,opens,fetches,link_state;
static unsigned clock_ms;
static uint32_t expected_build,expected_crc;
static int incompatible;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
static unsigned schema_failure,diagnostics;
void directory_read_diagnostic(int read,uint32_t now,const char *stamp,size_t bytes,unsigned rows) {
    assert(now&&!bytes&&stamp);assert(read==!schema_failure);
    assert(rows==(schema_failure?0u:1u));diagnostics++;
}
#endif
static unsigned passes,sleeps,boot_reads,catalog_reads,boot_opens,catalog_opens;
static unsigned cancel_boot_read,cancel_sleep;
static int fail_boot_open;
static FILE *boot_file,*catalog_file;
disc_stats_t disc_stats;
FILE *disc_fopen(const char *path,const char *mode) {
    if(strstr(path,"1ST_READ.BIN")) {
        boot_opens++;if(fail_boot_open)return NULL;
        return boot_file=fopen(path,mode);
    }
    assert(strstr(path,"pvp_manifest.bin"));catalog_opens++;
    return catalog_file=fopen(path,mode);
}
size_t disc_fread(void *p,size_t size,size_t count,FILE *f) {
    if(f==catalog_file)catalog_reads++;
    else {assert(f==boot_file&&size*count==8192);boot_reads++;}
    size_t n=fread(p,size,count,f);
    if(f==boot_file&&cancel_boot_read==boot_reads)directory_runtime_cancel();
    return n;
}
kthread_t *thd_create_ex(const kthread_attr_t *a,void *(*fn)(void *),void *arg) {
    assert(!running&&a->stack_size==32768&&!a->create_detached);
    thread=(kthread_t){fn,arg,0};running=1;return &thread;
}
int thd_join(kthread_t *t,void **ret){(void)ret;assert(t==&thread&&t->done&&running);joins++;running=0;return 0;}
uint64_t timer_ms_gettime64(void){return clock_ms;}
void thd_pass(void) {passes++;}
void thd_sleep(unsigned n) {
    assert(n==1);clock_ms+=n;sleeps++;
    /* Real reader: first yield after31 CRC chunks plus pre-open callback.
     * Second yield crosses boot/catalog boundary, before first record read. */
    if(sleeps==1)assert(boot_reads==8&&!catalog_reads);
    if(sleeps==2)assert(boot_reads==16&&catalog_reads==1);
    if(cancel_sleep==sleeps)directory_runtime_cancel();
}
maple_device_t *maple_enum_type(int n,int f){static maple_device_t device;(void)n;(void)f;return &device;}
int mutex_lock_timed(mutex_t *m,unsigned t){(void)m;(void)t;return 0;}
int mutex_unlock(mutex_t *m){(void)m;return 0;}
int vmufs_read(maple_device_t *m,const char *n,void **p,int *s){(void)m;(void)n;(void)p;(void)s;return -1;}
int vmufs_write(maple_device_t *m,const char *n,const void *p,int s,int f){(void)m;(void)n;(void)p;(void)s;(void)f;return -1;}
int vmufs_free_blocks(maple_device_t *m){(void)m;return 200;}
int vmu_pkg_parse(void *p,size_t n,vmu_pkg_t *v){(void)p;(void)n;(void)v;return -1;}
int vmu_pkg_build(vmu_pkg_t *v,uint8_t **p,int *n){(void)v;(void)p;(void)n;return -1;}
void mbedtls_platform_zeroize(void *p,size_t n){memset(p,0,n);}
int directory_seed_take(directory_seed_session_t *s,void *c,directory_seed_read_fn r,directory_seed_write_fn w,uint32_t t,uint8_t o[64]){(void)s;(void)c;(void)r;(void)w;(void)t;memset(o,42,64);return 0;}
int directory_seed_validate(const uint8_t r[DIRECTORY_SEED_BYTES],uint32_t t){(void)r;(void)t;return DIRECTORY_SEED_OK;}
int mbedtls_sha256(const uint8_t *p,size_t n,uint8_t o[32],int s){(void)p;(void)n;(void)o;(void)s;assert(0);return -1;}
void crypto_ed25519_key_pair(uint8_t a[64],uint8_t b[32],uint8_t c[32]){(void)a;(void)b;(void)c;assert(0);}
void directory_crypto_native(directory_crypto_t *c){memset(c,0,sizeof *c);}
const map_mp_t *map_mp(unsigned id) {
    static const map_mp_t map={.info={.title="TEST MAP"},.folder="test"};
    return id==MAP_MP_FIRST+9?&map:NULL;
}
int directory_https(directory_request_t *r,const directory_endpoint_t *e,const directory_fetch_ops_t *o,
                    const directory_http_request_t *http,directory_http_reply_t *reply) {
    memset(reply,0,sizeof *reply);
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    reply->diagnostic_http_status=200;
#endif
    (void)r;assert(e->network_version==NET_DIRECTORY_VERSION&&e->advertised_port==45150);
    assert(!strcmp(http->path,"/v1/dce/servers?limit=16"));uint8_t seed_bytes[64];
    assert(!o->seed(o->context,seed_bytes,&reply->utc));strcpy(reply->signature,"fixture");strcpy(reply->key,"fixture");
    return o->cancelled(o->context)?DB_ERR_NETWORK:0;
}
int directory_dce_read(directory_dce_response_t *out,const uint8_t *b,size_t n,const directory_headers_t *h,
                       const directory_trust_t *t,const directory_crypto_t *c,const char *s) {
    (void)b;(void)n;(void)h;(void)c;(void)s;
    memset(out,0,sizeof *out);
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    if(schema_failure)return 0;
#endif
    out->count=1;directory_dce_entry_t *e=&out->entries[0];
    strcpy(e->id,"0123456789abcdef");strcpy(e->name,"Known host");
    e->build=expected_build+(incompatible==1);e->map_crc=expected_crc+(incompatible==2);e->map=9;e->mode=1;e->score=25;
    e->ip=0x0a000001;e->port=45150;e->players=1;e->capacity=2;e->updated=t->now;e->expires=t->now+90;return 1;
}
static void fixture_catalog(void) {
    expected_build=TEST_BUILD_CRC; /* independent Python zlib oracle */
    const char *names[]={"test/bsp/test.dcc","test/map.bin","test/mpgame.bin","test/tagindex.bin","test/weapons.bin"};
    uint8_t records[5][NET_MANIFEST_RECORD]={{0}},header[16]={'D','P','M','1'};
    expected_crc=TEST_CATALOG_CRC;
    for(unsigned i=0;i<5;i++){strcpy((char *)records[i],names[i]);net_put32(records[i]+128,1);}
    net_put16(header+4,1);net_put16(header+6,5);net_put32(header+8,expected_crc);net_put32(header+12,5);
    FILE *f=fopen(DIRECTORY_CONFIG_ROOT "/test/pvp_manifest.bin","wb");assert(f);
    assert(fwrite(header,1,sizeof header,f)==sizeof header);assert(fwrite(records,1,sizeof records,f)==sizeof records);fclose(f);
}
int net_link_open(uint16_t p,const net_static_t *s){(void)p;(void)s;opens++;link_state=NET_L_UP;return 0;}
int net_link_state(void){return link_state;}
void net_link_close(void){closed++;link_state=NET_L_DOWN;}
uint32_t net_link_ms(void){return clock_ms;}
int directory_fetch(directory_request_t *r,const directory_endpoint_t *e,const directory_fetch_ops_t *o) {
    assert(e->network_version==OPENCE_SESSION_NETWORK_VERSION);fetches++;
    if(o->cancelled(o->context))return DB_ERR_NETWORK;
    r->status=DIRECTORY_READY;r->result.count=1;
    strcpy(r->result.entries[0].id,"0123456789abcdef");
    strcpy(r->result.entries[0].listing.name,"remote\nname\033");
    r->result.entries[0].listing.capacity=8;
    return 0;
}
static void finish_worker(void){assert(running&&!thread.done);thread.run(thread.argument);thread.done=1;}
static void reset_reads(void) {
    passes=sleeps=boot_reads=catalog_reads=boot_opens=catalog_opens=0;
    cancel_boot_read=cancel_sleep=0;fail_boot_open=0;boot_file=catalog_file=NULL;
}
static void begin_dce(void) {
    reset_reads();directory_runtime_refresh(DB_PROTOCOL_DCE);
    directory_runtime_poll();directory_runtime_poll();assert(running&&!directory_runtime_drained());
}
static void finish_dce(void) {finish_worker();directory_runtime_poll();assert(!running&&!passes);}
static void end_dce(void) {directory_runtime_cancel();directory_runtime_poll();assert(directory_runtime_drained());}
static void assert_catalog_ready(void) {
    assert(directory_runtime_view()->state==DB_READY&&directory_runtime_view()->rows[0].joinable);
    assert(sleeps==2&&boot_reads==16&&catalog_reads==7&&boot_opens==1&&catalog_opens==1);
}
int main(void) {
    directory_runtime_refresh(DB_PROTOCOL_NATIVE);directory_runtime_poll();directory_runtime_poll();
    assert(running&&!directory_runtime_drained()&&opens==1);
    directory_runtime_cancel();assert(!closed&&!joins); /* never close live TLS link */
    finish_worker();directory_runtime_poll();assert(closed==1&&joins==1&&directory_runtime_drained());
    assert(directory_runtime_view()->state==DB_CANCELLED);
    directory_runtime_refresh(DB_PROTOCOL_NATIVE);directory_runtime_poll();directory_runtime_poll();
    finish_worker();directory_runtime_poll();assert(!running&&directory_runtime_view()->count==1);
    assert(directory_runtime_view()->state==DB_READY);
    assert(!strcmp(directory_runtime_view()->rows[0].name,"remote?name?"));
    directory_entry_t selected;assert(!directory_runtime_select(0,&selected)); /* no fake invite->IP */
    directory_runtime_refresh(DB_PROTOCOL_NATIVE);assert(directory_runtime_view()->state==DB_LOADING);
    directory_runtime_poll();assert(running);finish_worker();directory_runtime_poll();
    assert(fetches==3&&directory_runtime_view()->state==DB_READY);
    directory_runtime_cancel();directory_runtime_poll();assert(directory_runtime_drained()&&!running);
    FILE *config=fopen(DIRECTORY_CONFIG_ROOT "/DIRNATIVE.CFG","r+b");assert(config);
    assert(!fseek(config,8,SEEK_SET));unsigned wrong_version=OPENCE_SESSION_NETWORK_VERSION-1;
    fputc((int)(wrong_version&255),config);fputc((int)(wrong_version>>8),config);fclose(config);
    directory_runtime_refresh(DB_PROTOCOL_NATIVE);directory_runtime_poll();directory_runtime_poll();
    finish_worker();directory_runtime_poll();assert(fetches==3&&directory_runtime_view()->error==DB_ERR_CONFIG);
    directory_runtime_cancel();directory_runtime_poll();assert(directory_runtime_drained());
    fixture_catalog();begin_dce();finish_dce();assert_catalog_ready();
    directory_dce_entry_t dce;assert(directory_runtime_select_dce(0,&dce));assert(dce.map==9&&dce.mode==1&&dce.score==25&&dce.port==45150);
    clock_ms+=89000;directory_runtime_poll();assert(directory_runtime_view()->state==DB_READY&&directory_runtime_view()->rows[0].joinable);
    clock_ms+=1000;assert(!directory_runtime_select_dce(0,&dce));
    const unsigned before_stale=directory_runtime_view()->revision;directory_runtime_poll();
    assert(directory_runtime_view()->state==DB_STALE&&directory_runtime_view()->count==1&&!directory_runtime_view()->rows[0].joinable);
    assert(directory_runtime_view()->revision==before_stale+1);directory_runtime_poll();assert(directory_runtime_view()->revision==before_stale+1);
    directory_runtime_fail(DB_ERR_JOIN);assert(directory_runtime_view()->state==DB_ERROR&&directory_runtime_view()->error==DB_ERR_JOIN&&!directory_runtime_view()->count);
    incompatible=1;begin_dce();finish_dce();
    assert(!directory_runtime_view()->rows[0].joinable&&!directory_runtime_select_dce(0,&dce));
    assert(sleeps==1&&!catalog_opens);end_dce();
    incompatible=2;begin_dce();finish_dce();
    assert(!directory_runtime_view()->rows[0].joinable&&!directory_runtime_select_dce(0,&dce));end_dce();incompatible=0;
    /* Same immutable expected fingerprint, one changed actual boot byte. */
    FILE *boot=fopen(DIRECTORY_CONFIG_ROOT "/1ST_READ.BIN","r+b");assert(boot);fputc(255,boot);fclose(boot);
    begin_dce();finish_dce();assert(!directory_runtime_view()->rows[0].joinable&&!catalog_opens);end_dce();
    boot=fopen(DIRECTORY_CONFIG_ROOT "/1ST_READ.BIN","r+b");assert(boot);fputc(0,boot);fclose(boot);
    begin_dce();fail_boot_open=1;finish_dce();
    assert(directory_runtime_view()->state==DB_ERROR&&directory_runtime_view()->error==DB_ERR_CONFIG);
    assert(!boot_reads&&!catalog_opens&&!sleeps);end_dce();
    /* Cancellation within a32-call batch, before any voluntary sleep. */
    begin_dce();cancel_boot_read=2;unsigned prior_joins=(unsigned)joins;
    finish_worker();assert((unsigned)joins==prior_joins&&running&&!directory_runtime_drained());
    directory_runtime_poll();assert(directory_runtime_drained()&&directory_runtime_view()->state==DB_CANCELLED);
    assert(boot_reads==2&&!sleeps&&!catalog_opens&&!passes);
    /* Cancel inside sleep at catalog boundary: no following record read. */
    begin_dce();cancel_sleep=2;finish_dce();
    assert(directory_runtime_drained()&&directory_runtime_view()->state==DB_CANCELLED);
    assert(sleeps==2&&catalog_reads==1);
    begin_dce();finish_dce();assert_catalog_ready();end_dce(); /* clean retry owns fresh cadence */
    /* Malformed catalog still cannot become joinable; retry re-reads it. */
    FILE *catalog=fopen(DIRECTORY_CONFIG_ROOT "/test/pvp_manifest.bin","r+b");assert(catalog);
    fputc('X',catalog);fclose(catalog);
    begin_dce();finish_dce();assert(!directory_runtime_view()->rows[0].joinable);end_dce();
    fixture_catalog();begin_dce();finish_dce();assert_catalog_ready();end_dce();
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    {unsigned before=diagnostics;schema_failure=1;begin_dce();finish_dce();
    assert(directory_runtime_view()->state==DB_ERROR&&directory_runtime_view()->error==DB_ERR_VERIFY);
    assert(diagnostics==before+1);end_dce();schema_failure=0;}
#endif
    puts("directory worker cancel/drain/refresh/sanitize/protocol/catalog/select/read-cadence checks PASS");return 0;
}
/* directory_runtime reads it to judge rows for this console (src/net_limits.h); broadband here. */
int net_link_type(void) { return 1; }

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
kthread_t *thd_create_ex(const kthread_attr_t *a,void *(*fn)(void *),void *arg) {
    assert(!running&&a->stack_size==32768&&!a->create_detached);
    thread=(kthread_t){fn,arg,0};running=1;return &thread;
}
int thd_join(kthread_t *t,void **ret){(void)ret;assert(t==&thread&&t->done&&running);joins++;running=0;return 0;}
uint64_t timer_ms_gettime64(void){return clock_ms;}
void thd_pass(void) {}
void thd_sleep(unsigned n) {clock_ms+=n;}
maple_device_t *maple_enum_type(int n,int f){static maple_device_t device;(void)n;(void)f;return &device;}
int mutex_lock_timed(mutex_t *m,unsigned t){(void)m;(void)t;return 0;}
int mutex_unlock(mutex_t *m){(void)m;return 0;}
int vmufs_read(maple_device_t *m,const char *n,void **p,int *s){(void)m;(void)n;(void)p;(void)s;return -1;}
int vmufs_write(maple_device_t *m,const char *n,const void *p,int s,int f){(void)m;(void)n;(void)p;(void)s;(void)f;return -1;}
int vmufs_free_blocks(maple_device_t *m){(void)m;return 200;}
int vmu_pkg_parse(void *p,size_t n,vmu_pkg_t *v){(void)p;(void)n;(void)v;return -1;}
int vmu_pkg_build(vmu_pkg_t *v,uint8_t **p,int *n){(void)v;(void)p;(void)n;return -1;}
void mbedtls_platform_zeroize(void *p,size_t n){memset(p,0,n);}
int directory_seed_consume(void *c,directory_seed_read_fn r,directory_seed_write_fn w,uint32_t t,uint8_t o[64]){(void)c;(void)r;(void)w;(void)t;memset(o,42,64);return 0;}
int directory_seed_validate(const uint8_t r[DIRECTORY_SEED_BYTES],uint32_t t){(void)r;(void)t;return DIRECTORY_SEED_OK;}
int mbedtls_sha256(const uint8_t *p,size_t n,uint8_t o[32],int s){(void)p;(void)n;(void)o;(void)s;assert(0);return -1;}
void crypto_ed25519_key_pair(uint8_t a[64],uint8_t b[32],uint8_t c[32]){(void)a;(void)b;(void)c;assert(0);}
void directory_crypto_native(directory_crypto_t *c){memset(c,0,sizeof *c);}
const map_mp_t *map_mp(unsigned id) {
    static const map_mp_t map={.info={.title="TEST MAP"},.folder="test"};
    return id==MAP_MP_FIRST+9?&map:NULL;
}
int net_manifest_read_open(FILE *f,uint32_t *size,uint32_t *crc,net_manifest_continue_fn more,void *context) {
    (void)f;if(!more(context))return NET_DATA_CANCEL;*size=1;*crc=123;return NET_DATA_OK;
}
int directory_https(directory_request_t *r,const directory_endpoint_t *e,const directory_fetch_ops_t *o,
                    const directory_http_request_t *http,directory_http_reply_t *reply) {
    memset(reply,0,sizeof *reply);
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    reply->diagnostic_http_status=200;
#endif
    (void)r;assert(e->network_version==NET_PROTO&&e->advertised_port==45150);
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
    e->build=expected_build+(unsigned)incompatible;e->map_crc=expected_crc;e->map=9;e->mode=1;e->score=25;
    e->ip=0x0a000001;e->port=45150;e->players=1;e->capacity=2;e->updated=t->now;e->expires=t->now+90;return 1;
}
static void fixture_catalog(void) {
    FILE *f=fopen(DIRECTORY_CONFIG_ROOT "/1ST_READ.BIN","wb");assert(f);fputc(1,f);fclose(f);
    uint8_t suffix[8]={'D','C','V','1'};net_put32(suffix+4,1);expected_build=net_manifest_crc(123,suffix,8);
    const char *names[]={"test/bsp/test.dcc","test/map.bin","test/mpgame.bin","test/tagindex.bin","test/weapons.bin"};
    uint8_t records[5][NET_MANIFEST_RECORD]={{0}},header[16]={'D','P','M','1'};
    expected_crc=0;for(unsigned i=0;i<5;i++){strcpy((char *)records[i],names[i]);net_put32(records[i]+128,1);expected_crc=net_manifest_crc(expected_crc,records[i],sizeof records[i]);}
    net_put16(header+4,1);net_put16(header+6,5);net_put32(header+8,expected_crc);net_put32(header+12,5);
    f=fopen(DIRECTORY_CONFIG_ROOT "/test/pvp_manifest.bin","wb");assert(f);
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
    fixture_catalog();directory_runtime_refresh(DB_PROTOCOL_DCE);directory_runtime_poll();directory_runtime_poll();
    finish_worker();directory_runtime_poll();assert(directory_runtime_view()->state==DB_READY);
    assert(directory_runtime_view()->rows[0].joinable);
    directory_dce_entry_t dce;assert(directory_runtime_select_dce(0,&dce));assert(dce.map==9&&dce.mode==1&&dce.score==25&&dce.port==45150);
    clock_ms+=90000;assert(!directory_runtime_select_dce(0,&dce));
    incompatible=1;directory_runtime_refresh(DB_PROTOCOL_DCE);directory_runtime_poll();finish_worker();directory_runtime_poll();
    assert(!directory_runtime_view()->rows[0].joinable&&!directory_runtime_select_dce(0,&dce));
    directory_runtime_cancel();directory_runtime_poll();assert(directory_runtime_drained());
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    schema_failure=1;directory_runtime_refresh(DB_PROTOCOL_DCE);
    directory_runtime_poll();finish_worker();directory_runtime_poll();
    assert(directory_runtime_view()->state==DB_ERROR&&directory_runtime_view()->error==DB_ERR_VERIFY);
    assert(diagnostics==3);directory_runtime_cancel();directory_runtime_poll();
    assert(directory_runtime_drained());
#endif
    puts("directory worker cancel/drain/refresh/sanitize/protocol/catalog/select checks PASS");return 0;
}

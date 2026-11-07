/* Actual publisher worker/lifetime and mailbox with explicit transport/crypto
 * seams. Cryptography bytes are checked separately against server Go vectors. */
#include "net/directory_publish.h"
#include "net/directory_runtime.h"
#include "net/directory_crypto.h"
#include "net/directory_platform.h"
#include "net/directory_sign.h"
#include "net_proto.h"
#include "net.h"
#include <kos.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static kthread_t thread;
static directory_publish_info_t info={.build=123,.map_crc=456,.port=5150,.map=9,.mode=1,.score=25,.players=1,.name="TEST"};
static unsigned grant_mode,hellos,clock_ms,running,in_worker,puts_sent,deletes,acks,proofs,joins,fail_mode;
static uint8_t challenge[121];
static char session_id[17];
kthread_t *thd_create_ex(const kthread_attr_t *a,void *(*run)(void *),void *arg) {
    assert(!running&&a->stack_size==32768&&!a->create_detached);running=1;
    thread=(kthread_t){run,arg,0};return &thread;
}
int thd_join(kthread_t *t,void **ret) {(void)ret;assert(t==&thread&&t->done&&running);joins++;running=0;return 0;}
uint64_t timer_ms_gettime64(void) {return clock_ms;}
int net_link_state(void) {return NET_L_UP;}
int net_link_send(uint32_t ip,uint16_t port,const void *bytes,unsigned n) {
    if(n==24){assert(!in_worker&&ip==0xc0000207&&port==5400&&!memcmp(bytes,"DCERLY1",8)&&((const uint8_t *)bytes)[8]==9);hellos++;return 24;}
    assert(!in_worker&&ip==0x0a000002&&port==41000&&n==121&&((const uint8_t *)bytes)[8]==3);acks++;return (int)n;
}
int thd_set_prio(kthread_t *t,int prio) {(void)t;(void)prio;return 0;}
kthread_t *thd_get_current(void) {return &thread;}
void thd_sleep(unsigned ms) {
    assert(in_worker);clock_ms+=ms;in_worker=0;
    directory_publish_poll(&info);
    /* Master's bounded identical retries: support a lost first ACK. */
    if(clock_ms==2000||clock_ms==4000)assert(directory_publish_intercept(challenge,121,0x0a000002,41000));
    if(clock_ms>=31000)directory_publish_stop();
    in_worker=1;
}
void mbedtls_platform_zeroize(void *p,size_t n) {memset(p,0,n);}
int directory_runtime_endpoint(directory_endpoint_t *e,unsigned family) {
    assert(in_worker&&family==DB_PROTOCOL_DCE);memset(e,0,sizeof *e);e->network_version=NET_DIRECTORY_VERSION;e->advertised_port=45150;
    return fail_mode!=1;
}
int directory_platform_identity(uint8_t secret[64],uint8_t pub[32]) {
    assert(in_worker);memset(secret,1,64);memset(pub,2,32);return fail_mode==2?DB_ERR_IDENTITY:0;
}
int directory_platform_seed(uint8_t seed[64],uint32_t *utc) {
    assert(in_worker);memset(seed,3,64);*utc=1793800000+clock_ms/1000;return fail_mode==3?DB_ERR_ENTROPY:0;
}
uint32_t directory_platform_heap_free(void) {return UINT32_MAX;}
void directory_key_id(const uint8_t p[32],char out[17]) {(void)p;strcpy(out,"0123456789abcdef");}
void directory_server_id(const char k[17],const char i[17],char out[17]) {(void)k;assert(strlen(i)==16);strcpy(out,"fedcba9876543210");strcpy(session_id,out);}
int directory_authorization(const uint8_t s[64],const uint8_t p[32],const uint8_t m[32],const char *method,const char *path,uint32_t utc,const uint8_t n[16],const uint8_t *body,size_t length,char out[257]) {
    (void)s;(void)p;(void)m;(void)n;assert(in_worker&&utc&&strstr(path,session_id));
    if(!strcmp(method,"PUT")){assert(length&&strstr((const char *)body,"\"game_port\":45150"));assert(strstr((const char *)body,"\"build\":123"));}
    else assert(!strcmp(method,"DELETE")&&!length);
    strcpy(out,"fixture");return 1;
}
void directory_crypto_native(directory_crypto_t *c) {memset(c,0,sizeof *c);}
int directory_dce_ticket_read(directory_dce_ticket_t *t,const uint8_t *b,size_t n,const directory_headers_t *h,const directory_trust_t *trust,const directory_crypto_t *c,const char *stamp) {
    (void)b;(void)n;(void)h;(void)c;(void)stamp;memset(t,0,sizeof *t);strcpy(t->id,session_id);memset(t->ticket,7,16);if(grant_mode){t->relay_ip=0xc0000207;t->relay_port=5400;memset(t->relay_token,9,16);}t->master_time=trust->now;t->expires=trust->now+30;return 1;
}
int directory_https(directory_request_t *r,const directory_endpoint_t *e,const directory_fetch_ops_t *o,const directory_http_request_t *http,directory_http_reply_t *reply) {
    (void)r;(void)e;assert(in_worker);memset(reply,0,sizeof *reply);reply->utc=1793800000+clock_ms/1000;
    if(!strcmp(http->method,"DELETE")){assert(!o->cancelled(o->context));deletes++;return 0;}
    puts_sent++;assert(!o->cancelled(o->context)&&http->expected_status==202);
    /* Challenge arrives BEFORE signed HTTP ticket. No frame crypto or reply. */
    const unsigned before=proofs;in_worker=0;
    assert(directory_publish_intercept(challenge,121,0x0a000002,41000));
    assert(proofs==before);in_worker=1;return 0;
}
int directory_proof_reply(const uint8_t in[121],const uint8_t ticket[16],const uint8_t key[32],const uint8_t secret[64],uint8_t out[121]) {
    (void)key;(void)secret;assert(in_worker&&ticket[0]==7&&!memcmp(in,challenge,121));
    proofs++;memcpy(out,in,121);out[8]=3;return 1;
}
static void finish(void) {assert(running&&!thread.done);in_worker=1;thread.run(thread.argument);in_worker=0;thread.done=1;}
int main(void) {
    memcpy(challenge,"DCEDIR1\0",8);challenge[8]=2;
    assert(!directory_publish_intercept(challenge,120,1,2));
    directory_publish_poll(&info);assert(!directory_publish_drained()&&running);
    finish();assert(puts_sent==2&&deletes==1&&proofs==4&&acks==4);
    directory_publish_poll(NULL);assert(directory_publish_drained()&&joins==1);
    for(fail_mode=1;fail_mode<=3;fail_mode++) {
        directory_publish_poll(&info);finish();assert(!directory_publish_drained());
        directory_publish_poll(NULL);assert(directory_publish_drained());
        assert(puts_sent==2&&deletes==1);
    }
    assert(!hellos);fail_mode=0;grant_mode=1;clock_ms=0;
    {const unsigned p0=puts_sent;directory_publish_poll(&info);finish();assert(puts_sent==p0+2);
     /* 31 s, two grants: first send at once, then about each 10 s; none after stop. */
     assert(hellos>=3&&hellos<=5);directory_publish_poll(NULL);assert(directory_publish_drained());}
    assert(joins==5);puts("directory publisher early-proof/retry/port/heartbeat/delete/failure/drain checks PASS");return 0;
}

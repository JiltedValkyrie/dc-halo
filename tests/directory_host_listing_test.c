/* F-HOST-LISTING: actual publisher worker on a fake clock against a model of the
 * master (internal/dcedirectory). Worker runs inline; each 20 ms step is one game
 * tick unless frozen. A row is visible while now<expires, as server list() does.
 * Modelled only: no live service, TLS or SH-4 timing is measured here. */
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
#include <stdlib.h>
#include <string.h>
static kthread_t thread;
static directory_publish_info_t info={.build=123,.map_crc=456,.port=5150,.map=9,.mode=1,.score=25,.players=1,.name="TEST"};
static uint32_t clock_ms,stop_at,window_end,frozen_from,frozen_to,heap_low_from,heap_low_to,outage_from,outage_to;
static uint32_t tls_before,tls_after,fail_after_mask,no_probe_mask,heap_low_attempts;
static uint32_t expires,first_listed,gap_ms,puts_sent,seeds,deletes,attempts,last_attempt,min_spacing;
static uint32_t peak,probe_at[3],probes_left,polls,last_sequence;
static uint8_t in_worker,ticket[16],ticket_live,running;
#ifndef BASELINE
static directory_publish_status_t seen;
static unsigned saw_approval,saw_verify,saw_expired,saw_expired_listed,saw_expired_zero,saw_retry_zero,saw_listed;
#endif
#ifdef DIRECTORY_CONSOLE_SETUP
static unsigned approved=1,enroll_approves,enrolls,refused;
#endif
static int game_runs(void) {return !(clock_ms>=frozen_from&&clock_ms<frozen_to);}
static void tick(void) {
    const uint8_t was=in_worker;in_worker=0;
    if(first_listed&&!(expires&&clock_ms<expires))gap_ms+=20;
    if(game_runs()) {
        polls++;
        while(probes_left&&ticket_live&&clock_ms>=probe_at[3-probes_left]) {
            uint8_t c[121];memset(c,0,121);memcpy(c,"DCEDIR1\0",8);c[8]=2;memcpy(c+9,ticket,16);
            assert(directory_publish_intercept(c,121,0x0a000002,41000));probes_left--;
        }
        const uint32_t before=clock_ms;
        directory_publish_poll(clock_ms>=stop_at?NULL:&info);
        assert(clock_ms==before); /* no game-thread stall */
#ifndef BASELINE
        directory_publish_status(&seen);
        if(seen.state==DPUB_LISTED)saw_listed=1;
        if(seen.error==DB_ERR_APPROVAL)saw_approval=1;
        if(seen.error==DB_ERR_VERIFY)saw_verify=1;
        if(seen.state==DPUB_RETRYING&&!seen.listed_s)saw_retry_zero=1;
        if(seen.state==DPUB_EXPIRED) {
            saw_expired=1;if(seen.listed_s)saw_expired_listed=1;else saw_expired_zero=1;
        }
#endif
    }
    in_worker=was;
}
static void advance(uint32_t ms) {for(uint32_t i=0;i<ms;i+=20){clock_ms+=20;tick();}}
kthread_t *thd_create_ex(const kthread_attr_t *a,void *(*run)(void *),void *arg) {
    assert(!running&&!a->create_detached);running=1;thread=(kthread_t){run,arg,0};return &thread;
}
int thd_join(kthread_t *t,void **r) {(void)r;assert(t==&thread&&t->done);running=0;return 0;}
uint64_t timer_ms_gettime64(void) {return clock_ms;}
int net_link_state(void) {return NET_L_UP;}
int net_link_send(uint32_t ip,uint16_t port,const void *b,unsigned n) {
    const uint8_t *p=b;assert(!in_worker&&ip==0x0a000002&&port==41000&&n==121&&p[8]==3);
    if(ticket_live&&!memcmp(p+9,ticket,16)) {
        expires=peak=clock_ms+90000;ticket_live=0;if(!first_listed)first_listed=clock_ms;
    }
    return (int)n;
}
void thd_sleep(unsigned ms) {assert(in_worker);advance(ms);}
static int prio_now=11,prio_sets;
int thd_set_prio(kthread_t *t,int prio) {(void)t;prio_now=prio;prio_sets++;return 0;}
kthread_t *thd_get_current(void) {return &thread;}
void mbedtls_platform_zeroize(void *p,size_t n) {memset(p,0,n);}
int directory_runtime_endpoint(directory_endpoint_t *e,unsigned f) {
    (void)f;assert(in_worker);memset(e,0,sizeof *e);e->network_version=NET_DIRECTORY_VERSION;return 1;
}
int directory_platform_identity(uint8_t s[64],uint8_t p[32]) {assert(in_worker);memset(s,1,64);memset(p,2,32);return 0;}
int directory_platform_seed(uint8_t o[64],uint32_t *utc) {
    assert(in_worker);if(window_end&&clock_ms>=window_end)return DB_ERR_CLOCK;
    seeds++;memset(o,(int)seeds,64);*utc=1793800000+clock_ms/1000;return 0;
}
static int heap_low(void) {return clock_ms>=heap_low_from&&clock_ms<heap_low_to;}
uint32_t directory_platform_heap_free(void) {return heap_low()?1000000u:9000000u;}
void directory_key_id(const uint8_t p[32],char o[17]) {(void)p;strcpy(o,"0123456789abcdef");}
void directory_server_id(const char k[17],const char i[17],char o[17]) {(void)k;(void)i;strcpy(o,"fedcba9876543210");}
int directory_authorization(const uint8_t s[64],const uint8_t p[32],const uint8_t m[32],const char *me,const char *pa,uint32_t u,const uint8_t n[16],const uint8_t *b,size_t l,char o[257]) {
    (void)s;(void)p;(void)m;(void)pa;(void)u;(void)n;assert(in_worker);
    if(!strcmp(me,"PUT")) {
        const char *q=strstr((const char *)b,"\"sequence\":");assert(q&&l);
        const uint32_t seq=(uint32_t)strtoul(q+11,NULL,10);assert(seq>last_sequence);last_sequence=seq;
    }
    strcpy(o,"fixture");return 1;
}
void directory_crypto_native(directory_crypto_t *c) {memset(c,0,sizeof *c);}
int directory_dce_ticket_read(directory_dce_ticket_t *t,const uint8_t *b,size_t n,const directory_headers_t *h,const directory_trust_t *tr,const directory_crypto_t *c,const char *st) {
    (void)b;(void)n;(void)h;(void)c;(void)st;memset(t,0,sizeof *t);strcpy(t->id,"fedcba9876543210");
    memcpy(t->ticket,ticket,16);t->master_time=tr->now;t->expires=tr->now+30;return 1;
}
int directory_https(directory_request_t *r,const directory_endpoint_t *e,const directory_fetch_ops_t *o,const directory_http_request_t *h,directory_http_reply_t *rep) {
    /* No lobby pump for a while (load or match): never boosted. */
    if(frozen_to&&clock_ms>=frozen_from+1000&&clock_ms<frozen_to)assert(prio_now==11);
    (void)r;(void)e;assert(in_worker);memset(rep,0,sizeof *rep);
    uint8_t s[64];uint32_t u;const int err=o->seed(o->context,s,&u);if(err)return err;
    if(!strcmp(h->method,"DELETE")){deletes++;expires=0;return 0;}
#ifdef DIRECTORY_CONSOLE_SETUP
    if(!approved){refused++;return DB_ERR_APPROVAL;}
#endif
    if(heap_low())heap_low_attempts++;
    if(attempts&&clock_ms-last_attempt<min_spacing)min_spacing=clock_ms-last_attempt;
    last_attempt=clock_ms;const uint32_t n=attempts++,bit=n<31?n:31;
    advance(tls_before);
    if(clock_ms>=outage_from&&clock_ms<outage_to)return DB_ERR_NETWORK;
    puts_sent++;memset(ticket,(int)(n%250+1),16);ticket_live=1;probes_left=0;
    if(!(no_probe_mask>>bit&1)){probes_left=3;for(unsigned i=0;i<3;i++)probe_at[i]=clock_ms+200+2000*i;}
    advance(tls_after);
    return fail_after_mask>>bit&1?DB_ERR_VERIFY:0;
}
#ifdef DIRECTORY_CONSOLE_SETUP
int directory_console_enroll_listing(directory_request_t *,const directory_endpoint_t *,const directory_fetch_ops_t *);
int directory_console_enroll_listing(directory_request_t *r,const directory_endpoint_t *e,const directory_fetch_ops_t *o) {
    (void)r;(void)e;(void)o;assert(in_worker);enrolls++;approved=enroll_approves;return 0;
}
#endif
int directory_proof_reply(const uint8_t in[121],const uint8_t t[16],const uint8_t k[32],const uint8_t s[64],uint8_t out[121]) {
    (void)k;(void)s;assert(in_worker);
    if(memcmp(in+9,t,16))return 0;
    advance(500); /* verify + sign on the low priority worker */
    memcpy(out,in,121);out[8]=3;return 1;
}
static void reset(void) {
    clock_ms=peak=expires=first_listed=gap_ms=puts_sent=seeds=deletes=attempts=last_attempt=polls=last_sequence=heap_low_attempts=0;
    window_end=frozen_from=frozen_to=heap_low_from=heap_low_to=outage_from=outage_to=0;
    min_spacing=UINT32_MAX;fail_after_mask=no_probe_mask=0;tls_before=2000;tls_after=1000;
    ticket_live=0;probes_left=0;info.players=1;
#ifndef BASELINE
    saw_expired=saw_expired_listed=saw_expired_zero=saw_retry_zero=saw_listed=0;
#endif
}
static void run(const char *name,uint32_t until) {
    stop_at=until;directory_publish_poll(&info);assert(running);
    in_worker=1;thread.done=0;thread.run(thread.argument);in_worker=0;thread.done=1;
    directory_publish_poll(NULL);assert(directory_publish_drained());
    printf("%-10s gap_ms=%lu puts=%lu attempts=%lu seeds=%lu min_spacing=%lu\n",name,(unsigned long)gap_ms,
        (unsigned long)puts_sent,(unsigned long)attempts,(unsigned long)seeds,(unsigned long)(min_spacing==UINT32_MAX?0:min_spacing));
}
#ifdef BASELINE
#define CHECK(x) ((void)0)
#else
#define CHECK(x) assert(x)
#endif
int main(void) {
    setvbuf(stdout,NULL,_IOLBF,0);
#ifdef DIRECTORY_CONSOLE_SETUP
    /* Approved: no enrollment. */
    reset();approved=1;enrolls=refused=0;run("approved",120000);
    assert(!enrolls&&!refused&&first_listed);
    /* Not approved: one enrollment, the next PUT lists it. */
    reset();approved=0;enroll_approves=1;enrolls=refused=0;run("enroll",120000);
    assert(enrolls==1&&refused==1&&first_listed&&saw_listed);
    /* Enrollment does not help: one only, spaced retries, no row. */
    reset();approved=0;enroll_approves=0;enrolls=refused=0;run("no-approve",120000);
    assert(enrolls==1&&refused>=3&&!first_listed&&!saw_listed&&saw_verify&&!saw_approval);
    approved=1;
#endif
    /* Healthy for most of a signed window: no gap, 30 s cadence. */
    reset();run("healthy",14*60000);
    assert(!gap_ms&&puts_sent>=27&&puts_sent<=29&&min_spacing>=29000);
    CHECK(saw_listed);

    /* The flip: two PUTs accepted, replies lost, slow reply latches a stale probe. */
    reset();fail_after_mask=6;tls_after=6000;run("flip",300000);
    CHECK(!gap_ms);assert(deletes==1);

    /* 44 s network outage: retries land inside the TTL. */
    reset();outage_from=31000;outage_to=75000;tls_after=5000;run("outage44",300000);
    CHECK(!gap_ms);CHECK(min_spacing>=5000);

    /* TTL boundary: row is gone exactly 90 s after last ACK, host says so, then returns. */
    reset();outage_from=31000;outage_to=200000;run("ttl",300000);
    CHECK(gap_ms>=60000&&gap_ms<=140000&&peak>200000&&saw_retry_zero);

    /* Load: pump frozen 40 s, heap under floor 60 s. No TLS under the floor, no gap. */
    reset();frozen_from=40000;frozen_to=80000;heap_low_from=40000;heap_low_to=100000;run("load",300000);
    CHECK(!gap_ms&&!heap_low_attempts);

    /* Stall beyond the TTL: row gone truthfully, back soon after the pump returns. */
    reset();frozen_from=40000;frozen_to=170000;run("load-long",260000);
    CHECK(gap_ms&&gap_ms<140000&&peak>170000);

    /* Match: starved worker (9.5 s PUT), lobby full. TLS only on worker, no gap. */
    reset();info.players=2;tls_before=7000;tls_after=2500;run("match",600000);
    assert(polls>20000);CHECK(!gap_ms);

    /* Probe loss: PUT fine, no challenge; retry well before the next 30 s. */
    reset();no_probe_mask=6;run("noprobe",300000);
    CHECK(!gap_ms);

    /* Permanent refusal: bounded, spaced for server limiter, no spin. */
    reset();fail_after_mask=UINT32_MAX;no_probe_mask=UINT32_MAX;run("refused",600000);
    CHECK(min_spacing>=5000&&attempts<=30);

    /* Seed window closes mid match: truthful, no further seed or PUT, no DELETE. */
    reset();window_end=120000;run("expiry",400000);
    assert(!deletes);
    CHECK(last_attempt<120000&&gap_ms>=100000&&saw_expired&&saw_expired_listed&&saw_expired_zero);

    /* Window closed before hosting: EXPIRED at once, nothing signed or spent. */
    reset();window_end=1;clock_ms=5;run("closed",60000);
    assert(!attempts&&!seeds&&!deletes&&!first_listed);
    CHECK(saw_expired&&!saw_expired_listed);
    /* The guard's number: a nearly full arena with 9 MB left to sbrk is above the floor (hosts saw fordblks 8 KB). */
    assert(directory_heap_allocatable(8000u,0x8c400000u,0x8cc00000u)>=2097152u+65536u);
    assert(directory_heap_allocatable(8000u,0x8cc00000u,0x8cc00000u)==8000u);
    assert(prio_sets&&prio_now==11);
    puts("host listing checks PASS");return 0;
}

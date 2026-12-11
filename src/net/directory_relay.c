/* PUT /v1/dce/servers/<id>/join. Heap only while joining: freed before the lobby opens. */
#include "directory_relay.h"
#include "directory_runtime.h"
#include "directory_platform.h"
#include "directory_sign.h"
#include "directory_crypto.h"
#include "../net_proto.h"
#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mbedtls/platform_util.h"
#include "../dce_mem.h"
typedef struct {
    directory_endpoint_t endpoint;
    directory_request_t request;
    directory_dce_join_t join;
    kthread_t *thread;
    char id[17];
    volatile unsigned cancel,done;
    int ok,refused;
} job_t;
static job_t *job;
static int stopped(void *c) {return ((job_t *)c)->cancel;}
static uint32_t ms(void *c) {(void)c;return (uint32_t)timer_ms_gettime64();}
static int entropy(void *c,uint8_t out[64],uint32_t *utc) {(void)c;return directory_platform_seed(out,utc);}
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
int directory_console_enroll_listing(directory_request_t *,const directory_endpoint_t *,const directory_fetch_ops_t *);
#endif
static int put_join(job_t *j,const directory_fetch_ops_t *ops,const uint8_t *secret,const uint8_t *public_key,directory_http_reply_t *reply) {
    uint8_t random[64]={0};uint32_t utc=0;char auth[257],path[64];int error=DB_ERR_CONFIG;
    if(!entropy(j,random,&utc)&&snprintf(path,sizeof path,"/v1/dce/servers/%s/join",j->id)>0&&
       directory_authorization(secret,public_key,j->endpoint.master_key,"PUT",path,utc,random,(const uint8_t *)"",0,auth)) {
        const directory_http_request_t http={"PUT",path,auth,(const uint8_t *)"",0,200};
        error=directory_https(&j->request,&j->endpoint,ops,&http,reply);
    }
    mbedtls_platform_zeroize(random,sizeof random);return error;
}
static void *worker(void *context) {
    job_t *j=context;uint8_t secret[64]={0},public_key[32];
    if(directory_runtime_endpoint(&j->endpoint,DB_PROTOCOL_DCE)&&j->endpoint.network_version==NET_DIRECTORY_VERSION&&
       !directory_platform_identity(secret,public_key)) {
        const directory_fetch_ops_t ops={j,stopped,ms,entropy};
        directory_http_reply_t reply;
        int error=put_join(j,&ops,secret,public_key,&reply);
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
        /* Refused as not approved: enroll once for this join, then one more PUT. An approved key spends nothing here. */
        if(error==DB_ERR_APPROVAL&&!j->cancel) {
            (void)directory_console_enroll_listing(&j->request,&j->endpoint,&ops);
            if(!j->cancel)error=put_join(j,&ops,secret,public_key,&reply);
        }
#endif
        /* Only "no relay here" may try the listed address: a relayed row's address answers nobody without a token. */
        if(error&&error!=DB_ERR_NOT_FOUND)j->refused=1;
        if(!error) {
            directory_headers_t h={{reply.signature,strlen(reply.signature)},{reply.key,strlen(reply.key)}};
            directory_trust_t trust={0};dce_memcpy(trust.key,j->endpoint.master_key,32);
            trust.now=reply.utc;trust.time_trusted=1;trust.network_version=NET_DIRECTORY_VERSION;
            directory_crypto_t crypto;directory_crypto_native(&crypto);
            j->ok=directory_dce_join_read(&j->join,j->id,j->request.response,j->request.length,&h,&trust,&crypto,reply.signature_time);
        }
    }
    mbedtls_platform_zeroize(secret,sizeof secret);
    __sync_synchronize();j->done=1;return NULL;
}
int directory_relay_begin(const char id[17]) {
    if(job)return -1;
    job=calloc(1,sizeof *job);if(!job)return -1;
    dce_memcpy(job->id,id,17);
    /* Same priority as the menu, like the search worker: menu submit is CPU, so one step lower gets a 10 ms slice
       about every 138 ms and TLS crypto outlasts the 30 s fetch budget. Lives only during a join. */
    const kthread_attr_t attr={.create_detached=false,.stack_size=32*1024,.prio=PRIO_DEFAULT,.label="directory-join"};
    job->thread=thd_create_ex(&attr,worker,job);
    if(!job->thread){free(job);job=NULL;return -1;}
    return 0;
}
int directory_relay_poll(directory_dce_join_t *out) {
    if(!job||!job->done)return 0;
    __sync_synchronize();
    if(job->ok&&!job->cancel){*out=job->join;return 1;}
    return job->refused?-2:-1;
}
int directory_relay_was_cancelled(void) {return job&&job->cancel;}
void directory_relay_release(void) {
    if(!job)return;
    thd_join(job->thread,NULL);
    mbedtls_platform_zeroize(job,sizeof *job);free(job);job=NULL;
}
void directory_relay_cancel(void) {if(job)job->cancel=1;}
int directory_relay_drained(void) {return !job;}

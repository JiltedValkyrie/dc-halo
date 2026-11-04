/* DCE namespace signed registration and same-game-socket ownership proof.
 * Worker TLS/VMU/signature work; game thread copies at most121 bytes each way. */
#include "directory_publish.h"
#include "directory_runtime.h"
#include "directory_platform.h"
#include "directory_sign.h"
#include "directory_crypto.h"
#include "../net.h"
#include "../net_proto.h"
#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mbedtls/platform_util.h"
#if SERIAL_VERBOSE
#define DIAG(code) do { code; } while(0)
enum { DP_CONFIG=1, DP_IDENTITY, DP_SEED, DP_SIGN, DP_HTTP, DP_TICKET, DP_PROOF };
#else
#define DIAG(code) ((void)0)
#endif
typedef struct {
    uint8_t bytes[121];uint32_t ip;uint16_t port;volatile unsigned ready;
} mailbox_t;
typedef struct {
    directory_publish_info_t info;
    directory_endpoint_t endpoint;
    directory_request_t request;
    kthread_t *thread;
    mailbox_t incoming,outgoing;
    /* Relay hello: worker fills grant, game thread copies, then sends from the game socket. */
    uint8_t grant[24],hello[24];uint32_t grant_ip,hello_ip,hello_at;uint16_t grant_port,hello_port;volatile unsigned grant_ready;
    volatile unsigned stop,done,players;
    unsigned deleting;
    int error;
    uint8_t secret[64],public_key[32];
    char instance[17],id[17];
#if SERIAL_VERBOSE
    uint16_t diagnostic_status;
    uint8_t diagnostic_phase,diagnostic_ticket,diagnostic_lines;
    volatile uint8_t diagnostic_rx,diagnostic_sent,diagnostic_send_failed;
#endif
} publisher_t;
static publisher_t *publisher;
#if SERIAL_VERBOSE
/* Hard lifetime cap, worker only. Counts cumulative/saturating, not packet data.
 * send means local net_link_send accepted 121 bytes, never remote ACK receipt. */
static void diagnostic(publisher_t *p) {
    if(p->diagnostic_lines>=8)return;
    p->diagnostic_lines++;
    printf("DIRPUB phase=%u error=%d http=%u ticket=%u challenge_rx=%u ack_sent=%u ack_send_fail=%u\n",
        (unsigned)p->diagnostic_phase,p->error,(unsigned)p->diagnostic_status,
        (unsigned)p->diagnostic_ticket,(unsigned)p->diagnostic_rx,
        (unsigned)p->diagnostic_sent,(unsigned)p->diagnostic_send_failed);
}
#define DIAG_INC(value) do { if((value)<255)(value)++; } while(0)
#endif
static int stopped(void *context) {publisher_t *p=context;return p->stop&&!p->deleting;}
static uint32_t ms(void *context) {(void)context;return (uint32_t)timer_ms_gettime64();}
static int entropy(void *context,uint8_t out[64],uint32_t *utc) {(void)context;return directory_platform_seed(out,utc);}
static void hex8(const uint8_t in[8],char out[17]) {
    static const char digits[]="0123456789abcdef";
    for(unsigned i=0;i<8;i++){out[i*2]=digits[in[i]>>4];out[i*2+1]=digits[in[i]&15];}out[16]=0;
}
static int exchange(publisher_t *p,uint32_t sequence,int remove,directory_dce_ticket_t *ticket) {
    uint8_t random[64]={0};uint32_t utc=0;char body[640],auth[257],path[64];
    DIAG(p->diagnostic_phase=DP_SEED; p->diagnostic_status=0; p->diagnostic_ticket=0);
    int error=entropy(p,random,&utc);if(error)return error;
    const int n=remove?0:snprintf(body,sizeof body,
        "{\"protocol\":1,\"family\":\"dce-net\",\"network_version\":%u,\"build\":%lu,\"map\":%u,\"map_crc\":%lu,\"mode\":%u,\"score\":%u,\"players\":%u,\"capacity\":2,\"name\":\"%s\",\"sequence\":%lu,\"time\":%lu,\"instance\":\"%s\",\"game_port\":%u,\"relay\":1}",
        NET_DIRECTORY_VERSION,(unsigned long)p->info.build,p->info.map,(unsigned long)p->info.map_crc,p->info.mode,p->info.score,
        (unsigned)p->players,p->info.name,(unsigned long)sequence,(unsigned long)utc,p->instance,p->info.port);
    if(n<0||(size_t)n>=sizeof body){error=DB_ERR_CONFIG;goto done;}
    snprintf(path,sizeof path,"/v1/dce/servers/%s",p->id);
    DIAG(p->diagnostic_phase=DP_SIGN);
    if(!directory_authorization(p->secret,p->public_key,p->endpoint.master_key,remove?"DELETE":"PUT",path,utc,random,(const uint8_t *)body,(size_t)n,auth)){error=DB_ERR_VERIFY;goto done;}
    const directory_fetch_ops_t ops={p,stopped,ms,entropy};
    const directory_http_request_t http={remove?"DELETE":"PUT",path,auth,(const uint8_t *)body,(size_t)n,remove?200:202};
    directory_http_reply_t reply;
    DIAG(p->diagnostic_phase=DP_HTTP);
    error=directory_https(&p->request,&p->endpoint,&ops,&http,&reply);
    DIAG(p->diagnostic_status=(uint16_t)reply.diagnostic_http_status);
    if(error||remove)goto done;
    DIAG(p->diagnostic_phase=DP_TICKET);
    directory_headers_t h={{reply.signature,strlen(reply.signature)},{reply.key,strlen(reply.key)}};
    directory_trust_t trust={0};memcpy(trust.key,p->endpoint.master_key,32);
    trust.now=reply.utc;trust.time_trusted=1;trust.network_version=NET_DIRECTORY_VERSION;
    directory_crypto_t crypto;directory_crypto_native(&crypto);
    if(!directory_dce_ticket_read(ticket,p->request.response,p->request.length,&h,&trust,&crypto,reply.signature_time)||strcmp(ticket->id,p->id))error=DB_ERR_VERIFY;
    DIAG(if(!error){p->diagnostic_ticket=1;p->diagnostic_phase=DP_PROOF;});
done:mbedtls_platform_zeroize(random,sizeof random);return error;
}
static void *publish_worker(void *context) {
    publisher_t *p=context;uint8_t random[64]={0};uint32_t utc=0;
    DIAG(p->diagnostic_phase=DP_CONFIG);
    if(!directory_runtime_endpoint(&p->endpoint,DB_PROTOCOL_DCE)||p->endpoint.network_version!=NET_DIRECTORY_VERSION){p->error=DB_ERR_CONFIG;goto done;}
    if(p->endpoint.advertised_port)p->info.port=p->endpoint.advertised_port;
    DIAG(p->diagnostic_phase=DP_IDENTITY);
    p->error=directory_platform_identity(p->secret,p->public_key);if(p->error)goto done;
    DIAG(p->diagnostic_phase=DP_SEED);
    p->error=entropy(p,random,&utc);if(p->error)goto done;
    hex8(random,p->instance);char key_id[17];directory_key_id(p->public_key,key_id);directory_server_id(key_id,p->instance,p->id);
    mbedtls_platform_zeroize(random,sizeof random);
    uint32_t sequence=0;int attempted=0;
    while(!p->stop&&sequence<UINT32_MAX) {
        directory_dce_ticket_t ticket;memset(&ticket,0,sizeof ticket);
        const uint32_t started=ms(p);attempted=1;
        p->error=exchange(p,++sequence,0,&ticket);
        if(!p->error&&ticket.relay_ip&&!p->grant_ready) {
            memcpy(p->grant,"DCERLY1",8);memcpy(p->grant+8,ticket.relay_token,16);
            p->grant_ip=ticket.relay_ip;p->grant_port=ticket.relay_port;
            __sync_synchronize();p->grant_ready=1;
        }
        uint32_t next_proof=ms(p);unsigned replied=0;
        while(!p->stop&&(uint32_t)(ms(p)-started)<30000) {
            const uint32_t now=ms(p);
            if(!p->error&&replied<3&&p->incoming.ready&&!p->outgoing.ready&&(int32_t)(now-next_proof)>=0) {
                __sync_synchronize();
                /* Ticket expiry uses elapsed monotonic time from PUT start;
                 * server enforces exact expiry independently. */
                if(directory_proof_reply(p->incoming.bytes,ticket.ticket,p->endpoint.master_key,p->secret,p->outgoing.bytes)) {
                    p->outgoing.ip=p->incoming.ip;p->outgoing.port=p->incoming.port;
                    __sync_synchronize();p->outgoing.ready=1;replied++;
                }
                __sync_synchronize();p->incoming.ready=0;next_proof=now+334;
            }
            thd_sleep(20);
        }
        DIAG(diagnostic(p));
    }
    if(attempted) {p->deleting=1;(void)exchange(p,sequence,1,NULL);}
done:
    DIAG(if(!p->diagnostic_lines)diagnostic(p));
    mbedtls_platform_zeroize(random,sizeof random);mbedtls_platform_zeroize(p->secret,sizeof p->secret);
    __sync_synchronize();p->done=1;return NULL;
}
int directory_publish_failed(void) {return publisher&&publisher->done&&!publisher->stop;}
void directory_publish_stop(void) {if(publisher)publisher->stop=1;}
int directory_publish_drained(void) {return !publisher;}
void directory_publish_poll(const directory_publish_info_t *info) {
    if(publisher) {
        publisher_t *p=publisher;
        if(!info)p->stop=1;else p->players=info->players;
        if(p->outgoing.ready) {
            __sync_synchronize();
#if SERIAL_VERBOSE
            if(!p->stop&&net_link_state()==NET_L_UP) {
                int sent=net_link_send(p->outgoing.ip,p->outgoing.port,p->outgoing.bytes,121);
                if(sent==121)DIAG_INC(p->diagnostic_sent);else DIAG_INC(p->diagnostic_send_failed);
            }
#else
            if(!p->stop&&net_link_state()==NET_L_UP)(void)net_link_send(p->outgoing.ip,p->outgoing.port,p->outgoing.bytes,121);
#endif
            __sync_synchronize();p->outgoing.ready=0;
        }
        if(p->grant_ready) {
            __sync_synchronize();
            memcpy(p->hello,p->grant,24);p->hello_ip=p->grant_ip;p->hello_port=p->grant_port;p->hello_at=ms(p)-10000;
            __sync_synchronize();p->grant_ready=0;
        }
        if(p->hello_ip&&!p->stop&&(uint32_t)(ms(p)-p->hello_at)>=10000&&net_link_state()==NET_L_UP) {
            (void)net_link_send(p->hello_ip,p->hello_port,p->hello,24);p->hello_at=ms(p);
        }
        if(p->done&&p->stop) {
            __sync_synchronize();if(p->thread)thd_join(p->thread,NULL);
            mbedtls_platform_zeroize(p,sizeof *p);free(p);publisher=NULL;
        }
        return;
    }
    if(!info)return;
    publisher=calloc(1,sizeof *publisher);if(!publisher)return;
    publisher->info=*info;publisher->players=info->players;
    /* Publisher's player-visible name is local, not remote JSON. Escape-free
     * safe ASCII subset; replace quotes/backslashes/control bytes before PUT. */
    size_t count=0;
    for(;count<32&&publisher->info.name[count];count++) {
        unsigned c=(unsigned char)publisher->info.name[count];
        if(c<33||c>126||c=='"'||c=='\\')publisher->info.name[count]='_';
    }
    publisher->info.name[count]=0;if(!count)strcpy(publisher->info.name,"SPARTAN");
    const kthread_attr_t attr={.create_detached=false,.stack_size=32*1024,.prio=PRIO_DEFAULT+1,.label="directory-publish"};
    publisher->thread=thd_create_ex(&attr,publish_worker,publisher);
    if(!publisher->thread){free(publisher);publisher=NULL;}
}
int directory_publish_intercept(const void *data,unsigned size,uint32_t ip,uint16_t port) {
    if(size!=121||memcmp(data,"DCEDIR1\0",8))return 0;
    publisher_t *p=publisher;
    if(p&&!p->stop&&!p->done&&!p->incoming.ready&&((const uint8_t *)data)[8]==2) {
        DIAG(DIAG_INC(p->diagnostic_rx));
        memcpy(p->incoming.bytes,data,121);p->incoming.ip=ip;p->incoming.port=port;
        __sync_synchronize();p->incoming.ready=1;
    }
    return 1;
}

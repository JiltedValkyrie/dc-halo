/* DCE namespace signed registration and same-game-socket ownership proof.
 * Worker TLS/VMU/signature work; game thread copies at most121 bytes each way. */
#include "directory_publish.h"
#include "directory_runtime.h"
#include "directory_platform.h"
#include "directory_sign.h"
#include "directory_crypto.h"
#include "../ram_floor.h"
#include "../net.h"
#include "../net_proto.h"
#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mbedtls/platform_util.h"
#include "../dce_mem.h"
#if SERIAL_VERBOSE
#define DIAG(code) do { code; } while(0)
enum { DP_CONFIG=1, DP_IDENTITY, DP_SEED, DP_SIGN, DP_HTTP, DP_TICKET, DP_PROOF };
#else
#define DIAG(code) ((void)0)
#endif
/* Registry contract: listing lives 90 s after an accepted ACK; PUT every 30 s
 * (the signed ticket pins interval 30, server allows one PUT per 5 s, burst 4).
 * After a failed attempt retry sooner, so several tries fit inside the 90 s. */
#define PUBLISH_INTERVAL_MS 30000u
#define PUBLISH_LISTING_MS 90000u
/* Server sends 3 probes over about 4.4 s from PUT, so silence past this is loss. */
#define PUBLISH_PROOF_WAIT_MS 8000u
/* A match's heap floor (ram_floor.h, 1 MiB) plus the TLS transient; under it a PUT waits (no frame cost). */
#define PUBLISH_HEAP_FLOOR (RAM_FLOOR_MATCH+65536u)
/* Worker shares the CPU only while the lobby pump is seen this recently: a load or a match stops the pump, so the boost lapses by itself. */
#define PUBLISH_LOBBY_LEASE_MS 500u
static const uint16_t backoff_ms[]={5000,8000,8000,8000,8000,8000,15000,30000};
typedef struct {
    uint8_t bytes[121];uint32_t ip;uint16_t port;volatile unsigned ready,claimed,writing;
} mailbox_t;
typedef struct {
    directory_publish_info_t info;
    directory_endpoint_t endpoint;
    directory_request_t request;
    kthread_t *thread;
    mailbox_t incoming,outgoing;
    /* Relay hello: worker fills grant, game thread copies, then sends from the game socket. */
    uint8_t grant[24],hello[24];uint32_t grant_ip,hello_ip,hello_at;uint16_t grant_port,hello_port;volatile unsigned grant_ready;
    volatile unsigned stop,done,players,capacity,flags,held,exchanging;
    unsigned deleting;
    int error;
    volatile uint8_t state,status_error,failures,acks;
    volatile uint8_t ever_acked;
    volatile uint32_t last_ack;
    uint8_t secret[64],public_key[32];
    char instance[17],id[17];
#if SERIAL_VERBOSE
    uint16_t diagnostic_status;
    uint8_t diagnostic_phase,diagnostic_ticket,diagnostic_lines;
    volatile uint8_t diagnostic_rx,diagnostic_sent,diagnostic_send_failed;
#endif
    volatile uint32_t lobby_ms;
    int worker_prio;
} publisher_t;
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
int directory_console_enroll_listing(directory_request_t *,const directory_endpoint_t *,const directory_fetch_ops_t *);
#endif
static publisher_t *publisher;
#if SERIAL_VERBOSE
/* Hard lifetime cap, worker only. Counts cumulative/saturating, not packet data.
 * send means local net_link_send accepted 121 bytes, never remote ACK receipt. */
static void diagnostic(publisher_t *p) {
    static unsigned stack_rows;
    if(stack_rows<60){stack_rows++;directory_stack_row();}
    if(p->diagnostic_lines>=8)return;
    p->diagnostic_lines++;
    printf("DIRPUB phase=%u error=%d http=%u ticket=%u challenge_rx=%u ack_sent=%u ack_send_fail=%u\n",
        (unsigned)p->diagnostic_phase,p->error,(unsigned)p->diagnostic_status,
        (unsigned)p->diagnostic_ticket,(unsigned)p->diagnostic_rx,
        (unsigned)p->diagnostic_sent,(unsigned)p->diagnostic_send_failed);
}
#define DIAG_INC(value) do { if((value)<255)(value)++; } while(0)
#endif
static void worker_prio(publisher_t *,int);
static int stopped(void *context) {worker_prio(context,1);publisher_t *p=context;return p->stop&&!p->deleting;}
static uint32_t ms(void *context) {(void)context;return (uint32_t)timer_ms_gettime64();}
static void worker_prio(publisher_t *p,int boost) {
    /* The closing DELETE keeps game-thread priority: below the menu it starves, and the row stays listed until the server ages it out. */
    const int want=p->deleting||(boost&&!p->stop&&(uint32_t)(ms(p)-p->lobby_ms)<PUBLISH_LOBBY_LEASE_MS)?PRIO_DEFAULT:PRIO_DEFAULT+1;
    if(want!=p->worker_prio){p->worker_prio=want;thd_set_prio(thd_get_current(),want);}
}
static int entropy(void *context,uint8_t out[64],uint32_t *utc) {(void)context;return directory_platform_seed(out,utc);}
static void idle(publisher_t *p,uint32_t span) {
    const uint32_t from=ms(p);
    while(!p->stop&&(uint32_t)(ms(p)-from)<span)thd_sleep(20);
}
static uint32_t record_failure(publisher_t *p,int error) {
    const unsigned n=p->failures,last=sizeof backoff_ms/sizeof *backoff_ms-1;
    if(n<255)p->failures=(uint8_t)(n+1);
    p->status_error=(uint8_t)error;p->state=DPUB_RETRYING;
    return backoff_ms[n<last?n:last];
}
static void hex8(const uint8_t in[8],char out[17]) {
    static const char digits[]="0123456789abcdef";
    for(unsigned i=0;i<8;i++){out[i*2]=digits[in[i]>>4];out[i*2+1]=digits[in[i]&15];}out[16]=0;
}
static int exchange(publisher_t *p,uint32_t sequence,int remove,directory_dce_ticket_t *ticket) {
    uint8_t random[64]={0};uint32_t utc=0;char body[640],auth[257],path[64];
    DIAG(p->diagnostic_phase=DP_SEED; p->diagnostic_status=0; p->diagnostic_ticket=0);
    int error=entropy(p,random,&utc);if(error)return error;
    const int n=remove?0:snprintf(body,sizeof body,
        "{\"protocol\":1,\"family\":\"dce-net\",\"network_version\":%u,\"build\":%lu,\"map\":%u,\"map_crc\":%lu,\"mode\":%u,\"score\":%u,\"players\":%u,\"capacity\":%u,\"flags\":%u,\"name\":\"%s\",\"sequence\":%lu,\"time\":%lu,\"instance\":\"%s\",\"game_port\":%u,\"relay\":1}",
        NET_DIRECTORY_VERSION,(unsigned long)p->info.build,p->info.map,(unsigned long)p->info.map_crc,p->info.mode,p->info.score,
        (unsigned)p->players,(unsigned)p->capacity,(unsigned)p->flags,p->info.name,(unsigned long)sequence,(unsigned long)utc,p->instance,p->info.port);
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
    directory_trust_t trust={0};dce_memcpy(trust.key,p->endpoint.master_key,32);
    trust.now=reply.utc;trust.time_trusted=1;trust.network_version=NET_DIRECTORY_VERSION;
    directory_crypto_t crypto;directory_crypto_native(&crypto);
    if(!directory_dce_ticket_read(ticket,p->request.response,p->request.length,&h,&trust,&crypto,reply.signature_time)||strcmp(ticket->id,p->id))error=DB_ERR_VERIFY;
    DIAG(if(!error){p->diagnostic_ticket=1;p->diagnostic_phase=DP_PROOF;});
done:mbedtls_platform_zeroize(random,sizeof random);return error;
}
static void *publish_worker(void *context) {
    publisher_t *p=context;uint8_t random[64]={0};uint32_t utc=0,sequence=0;int attempted=0;
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    int enroll_tried=0;
#endif

    DIAG(p->diagnostic_phase=DP_CONFIG);
    if(!directory_runtime_endpoint(&p->endpoint,DB_PROTOCOL_DCE)||p->endpoint.network_version!=NET_DIRECTORY_VERSION){p->error=DB_ERR_CONFIG;goto done;}
    if(p->endpoint.advertised_port)p->info.port=p->endpoint.advertised_port;
    DIAG(p->diagnostic_phase=DP_IDENTITY);
    p->error=directory_platform_identity(p->secret,p->public_key);if(p->error)goto done;
    DIAG(p->diagnostic_phase=DP_SEED);
    /* Busy or absent VMU can recover. A closed seed window cannot: offline only. */
    while((p->error=entropy(p,random,&utc))!=DB_ERR_NONE) {
        if(p->error==DB_ERR_CLOCK){p->status_error=(uint8_t)p->error;p->state=DPUB_EXPIRED;goto park;}
        idle(p,record_failure(p,p->error));
        if(p->stop)goto done;
    }
    hex8(random,p->instance);char key_id[17];directory_key_id(p->public_key,key_id);directory_server_id(key_id,p->instance,p->id);
    mbedtls_platform_zeroize(random,sizeof random);
    uint8_t seen=p->acks;
    while(!p->stop&&sequence<UINT32_MAX) {
        directory_dce_ticket_t ticket;dce_memset(&ticket,0,sizeof ticket);
        const uint32_t started=ms(p);
        while(p->held&&!p->stop)thd_sleep(20);
        if(p->stop)break;
        p->exchanging=1;
        if(directory_platform_heap_free()<PUBLISH_HEAP_FLOOR)p->error=DB_ERR_MEMORY;
        else {
            attempted=1;worker_prio(p,1);p->error=exchange(p,++sequence,0,&ticket);
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
            /* Refused as not approved: enroll once for this listing, then one more PUT. An approved key spends nothing here. */
            if(p->error==DB_ERR_APPROVAL&&!enroll_tried&&!p->stop) {
                const directory_fetch_ops_t ops={p,stopped,ms,entropy};
                enroll_tried=1;(void)directory_console_enroll_listing(&p->request,&p->endpoint,&ops);
                if(!p->stop)p->error=exchange(p,++sequence,0,&ticket);
            }
#endif
            if(p->error==DB_ERR_APPROVAL)p->error=DB_ERR_VERIFY; /* the player sees the refusal as before */
            worker_prio(p,0);
        }
        p->exchanging=0;
        if(!p->error&&ticket.relay_ip&&!p->grant_ready) {
            dce_memcpy(p->grant,"DCERLY1",8);dce_memcpy(p->grant+8,ticket.relay_token,16);
            p->grant_ip=ticket.relay_ip;p->grant_port=ticket.relay_port;
            __sync_synchronize();p->grant_ready=1;
        }
        if(p->error==DB_ERR_CLOCK){p->status_error=(uint8_t)p->error;p->state=DPUB_EXPIRED;break;}
        const uint32_t settled=ms(p);uint32_t next_proof=settled,base=started,span=PUBLISH_INTERVAL_MS;
        unsigned replied=0,waiting=!p->error;
        if(p->error){base=settled;span=record_failure(p,p->error);}
        while(!p->stop&&(uint32_t)(ms(p)-base)<span) {
            const uint32_t now=ms(p);
            if(!p->error&&replied<3&&p->incoming.ready&&!p->outgoing.ready&&(int32_t)(now-next_proof)>=0) {
                p->incoming.claimed=1;__sync_synchronize();
                if(p->incoming.writing)p->incoming.claimed=0;
                else {
                    /* Ticket expiry uses elapsed monotonic time from PUT start;
                     * server enforces exact expiry independently. */
                    if(directory_proof_reply(p->incoming.bytes,ticket.ticket,p->endpoint.master_key,p->secret,p->outgoing.bytes)) {
                        p->outgoing.ip=p->incoming.ip;p->outgoing.port=p->incoming.port;
                        __sync_synchronize();p->outgoing.ready=1;replied++;waiting=0;
                    }
                    p->incoming.ready=0;__sync_synchronize();p->incoming.claimed=0;next_proof=now+334;
                }
            }
            if(p->acks!=seen){seen=p->acks;waiting=0;p->failures=0;p->status_error=0;p->state=DPUB_LISTED;}
            else if(waiting&&(uint32_t)(now-settled)>=PUBLISH_PROOF_WAIT_MS) {
                waiting=0;base=now;span=record_failure(p,DB_ERR_NETWORK);
            }
            thd_sleep(20);
        }
        DIAG(diagnostic(p));
    }
park:
    /* Expired: nothing else can be signed, and no seed is spent. Row ages out. */
    while(!p->stop&&p->state==DPUB_EXPIRED)thd_sleep(20);
    if(attempted) {p->deleting=1;(void)exchange(p,sequence,1,NULL);}
done:
    if(p->state!=DPUB_EXPIRED&&p->error&&!attempted){p->status_error=(uint8_t)p->error;p->state=DPUB_FAILED;}
    DIAG(if(!p->diagnostic_lines)diagnostic(p));
    mbedtls_platform_zeroize(random,sizeof random);mbedtls_platform_zeroize(p->secret,sizeof p->secret);
    __sync_synchronize();p->done=1;return NULL;
}
static void *publish_worker_painted(void *context) {directory_stack_paint();return publish_worker(context);}
int directory_publish_failed(void) {return publisher&&publisher->done&&!publisher->stop;}
void directory_publish_stop(void) {if(publisher)publisher->stop=1;}
int directory_publish_drained(void) {return !publisher;}
int directory_publish_idle(void) {return !publisher||(publisher->held&&!publisher->exchanging);}
void directory_publish_poll(const directory_publish_info_t *info) {
    if(publisher) {
        publisher_t *p=publisher;
        if(!info)p->stop=1;else {p->players=info->players;p->capacity=info->capacity;p->flags=info->flags;p->held=info->held;if(!info->match)p->lobby_ms=ms(p);}
        if(p->outgoing.ready) {
            __sync_synchronize();
            if(!p->stop&&net_link_state()==NET_L_UP) {
                int sent=net_link_send(p->outgoing.ip,p->outgoing.port,p->outgoing.bytes,121);
                if(sent==121) {
                    p->last_ack=ms(p);p->ever_acked=1;p->acks++;DIAG(DIAG_INC(p->diagnostic_sent));
                } else DIAG(DIAG_INC(p->diagnostic_send_failed));
            }
            __sync_synchronize();p->outgoing.ready=0;
        }
        if(p->grant_ready) {
            __sync_synchronize();
            dce_memcpy(p->hello,p->grant,24);p->hello_ip=p->grant_ip;p->hello_port=p->grant_port;p->hello_at=ms(p)-10000;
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
    publisher->info=*info;publisher->players=info->players;publisher->capacity=info->capacity;publisher->flags=info->flags;publisher->state=DPUB_STARTING;publisher->held=info->held;publisher->lobby_ms=ms(publisher);publisher->worker_prio=PRIO_DEFAULT+1;
    /* Publisher's player-visible name is local, not remote JSON. Escape-free
     * safe ASCII subset; replace quotes/backslashes/control bytes before PUT. */
    size_t count=0;
    for(;count<32&&publisher->info.name[count];count++) {
        unsigned c=(unsigned char)publisher->info.name[count];
        if(c<33||c>126||c=='"'||c=='\\')publisher->info.name[count]='_';
    }
    publisher->info.name[count]=0;if(!count)strcpy(publisher->info.name,"SPARTAN");
    const kthread_attr_t attr={.create_detached=false,.stack_size=32*1024,.prio=PRIO_DEFAULT+1,.label="directory-publish"};
    publisher->thread=thd_create_ex(&attr,publish_worker_painted,publisher);
    if(!publisher->thread){free(publisher);publisher=NULL;}
}
int directory_publish_intercept(const void *data,unsigned size,uint32_t ip,uint16_t port) {
    if(size!=121||memcmp(data,"DCEDIR1\0",8))return 0;
    publisher_t *p=publisher;
    /* Newest challenge replaces an unread one: a stale ticket from a failed
     * cycle must never block its successor. Dekker pair with worker's claim. */
    if(p&&!p->stop&&!p->done&&((const uint8_t *)data)[8]==2) {
        p->incoming.writing=1;__sync_synchronize();
        if(!p->incoming.claimed) {
            DIAG(DIAG_INC(p->diagnostic_rx));
            dce_memcpy(p->incoming.bytes,data,121);p->incoming.ip=ip;p->incoming.port=port;
            __sync_synchronize();p->incoming.ready=1;
        }
        __sync_synchronize();p->incoming.writing=0;
    }
    return 1;
}
void directory_publish_status(directory_publish_status_t *out) {
    dce_memset(out,0,sizeof *out);
    const publisher_t *p=publisher;
    if(!p||p->stop)return;
    out->state=p->state;out->error=p->status_error;out->failures=p->failures;
    if(p->ever_acked) {
        const uint32_t age=(uint32_t)timer_ms_gettime64()-p->last_ack;
        if(age<PUBLISH_LISTING_MS)out->listed_s=(uint8_t)((PUBLISH_LISTING_MS-age+999)/1000);
    }
    if(out->state==DPUB_LISTED&&!out->listed_s)out->state=DPUB_RETRYING;
}

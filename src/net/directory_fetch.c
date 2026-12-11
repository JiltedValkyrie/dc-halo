#define _POSIX_C_SOURCE 200809L
#include "directory_fetch.h"
#include "directory_http.h"
#include "directory_crypto.h"
#include "net_dns_retry.h"
#include <stdio.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <netdb.h>
#include "mbedtls/ssl.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/platform_util.h"
#include "../dce_mem.h"
#ifdef __DREAMCAST__
#include <kos/thread.h>
#include <kos/timer.h>
mbedtls_ms_time_t mbedtls_ms_time(void) { return (mbedtls_ms_time_t)timer_ms_gettime64(); }
#endif
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
#ifdef __DREAMCAST__
#include <arch/irq.h>
#include "directory_platform.h"
static uint8_t diagnostic_lines;
static int diagnostic_reserve(void) {
    irq_mask_t saved=irq_disable();
    int allowed=diagnostic_lines<8;
    if(allowed)diagnostic_lines++;
    irq_restore(saved);return allowed;
}
#else
#include <stdatomic.h>
static atomic_uint diagnostic_lines;
static int diagnostic_reserve(void) {
    unsigned value=atomic_load_explicit(&diagnostic_lines,memory_order_relaxed);
    while(value<8)if(atomic_compare_exchange_weak_explicit(&diagnostic_lines,&value,value+1,
        memory_order_relaxed,memory_order_relaxed))return 1;
    return 0;
}
#endif
static const char *diagnostic_stage(unsigned phase) {
    if(phase<=DF_HOSTNAME)return "cfg";
    if(phase==DF_DNS)return "dns";
    if(phase<=DF_CONNECT_CHECK)return "connect";
    if(phase==DF_HANDSHAKE)return "hs";
    if(phase==DF_CERT_VERIFY)return "verify";
    if(phase<=DF_HTTP)return "http";
    return "auth";
}
static unsigned diagnostic_heap(void) {
#ifdef __DREAMCAST__
    return (unsigned)directory_platform_heap_free();
#else
#ifndef DIRECTORY_DIAGNOSTIC_HOST_HEAP_BYTES
#define DIRECTORY_DIAGNOSTIC_HOST_HEAP_BYTES 0u
#endif
    return DIRECTORY_DIAGNOSTIC_HOST_HEAP_BYTES; /* Host fixture seam; target ignores. */
#endif
}
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
static struct {unsigned phase,status;int error,tls;uint32_t ms;} fetch_last;
void directory_fetch_last_text(char *out,size_t size) {
    snprintf(out,size,"P%u E%d T%d H%u %ums",fetch_last.phase,fetch_last.error,fetch_last.tls,fetch_last.status,(unsigned)fetch_last.ms);
}
#endif
void directory_fetch_diagnostic(unsigned phase,int error,int result,uint32_t verify,
                                unsigned status,uint32_t elapsed,uint32_t dns_ms,
                                uint32_t handshake_ms,int is_active,int system_error,
                                uint32_t setup_ms,uint32_t auth_ms) {
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
    fetch_last.phase=phase;fetch_last.status=status;fetch_last.error=error;fetch_last.tls=result;fetch_last.ms=elapsed;
#endif
    if(!diagnostic_reserve())return;
    printf("DIR stage=%s tls=%d flags=%lx http=%u ms_dns=%u ms_hs=%u ms_total=%u active=%d heap=%u phase=%u error=%d sys=%d ms_setup=%u ms_auth=%u\n",
        diagnostic_stage(phase),result,(unsigned long)verify,status,(unsigned)dns_ms,
        (unsigned)handshake_ms,(unsigned)elapsed,is_active,diagnostic_heap(),phase,error,system_error,(unsigned)setup_ms,(unsigned)auth_ms);
}
void directory_read_diagnostic(int read,uint32_t now,const char *signature_time,
                               size_t bytes,unsigned rows) {
    if(!diagnostic_reserve())return;
    uint32_t stamp=0;unsigned i=0;
    /* Header storage is 16 bytes. Never print remote strings, even on failure. */
    if(signature_time)for(;i<15&&signature_time[i];i++) {
        unsigned digit=(unsigned char)signature_time[i]-'0';
        if(digit>9||stamp>(UINT32_MAX-digit)/10){stamp=0;break;}
        stamp=stamp*10+digit;
    }
    if(!signature_time||!i||i==15)stamp=0;
    printf("DIR read=%d now=%u sigtime=%u body=%zu rows=%u\n",
        read,(unsigned)now,(unsigned)stamp,bytes,rows);
}
#define FETCH_PHASE(value) (phase=(value))
#define FETCH_CALL(value,call) (phase=(value),r=(call))
#define FETCH_DNS(call) (phase=DF_DNS,phase_started=ops->milliseconds(ops->context),r=(call),dns_ms=(uint32_t)(ops->milliseconds(ops->context)-phase_started),r)
#else
#define FETCH_PHASE(value) ((void)0)
#define FETCH_CALL(value,call) (call)
#define FETCH_DNS(call) (call)
#if defined(NET_MODEM_DIAG) && NET_MODEM_DIAG
/* #504 quiet test image (NET_MODEM_DIAG without SERIAL_VERBOSE): the fetch is not traced, the pop-up's code stands alone (menu_draw.c page_mp_browser) */
void directory_fetch_last_text(char *out,size_t size) { if(size)out[0]='\0'; }
#endif
#endif

typedef struct {
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config config;
    mbedtls_x509_crt ca;
    mbedtls_entropy_context entropy;
    mbedtls_ctr_drbg_context drbg;
    directory_http_t http;
    uint8_t seed[64], input[1024];
    unsigned seed_available;
} fetch_t;
static int entropy_source(void *context,unsigned char *out,size_t n,size_t *written) {
    fetch_t *f=context;*written=0;
    if(!f->seed_available||n<sizeof f->seed)return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
    dce_memcpy(out,f->seed,sizeof f->seed);*written=sizeof f->seed;f->seed_available=0;
    mbedtls_platform_zeroize(f->seed,sizeof f->seed);return 0;
}
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
void (*directory_fetch_tap)(const void *bytes,size_t size);
#define FETCH_TAP(p,n) do{if(directory_fetch_tap)directory_fetch_tap((p),(n));}while(0)
#else
#define FETCH_TAP(p,n) ((void)0)
#endif
static int send_bytes(void *context,const unsigned char *p,size_t n) {
    ssize_t r=send(*(int *)context,p,n,0);
    FETCH_TAP(NULL,0);
    if(r>=0)return (int)r;
    return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR?MBEDTLS_ERR_SSL_WANT_WRITE:MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}
static int recv_bytes(void *context,unsigned char *p,size_t n) {
    ssize_t r=recv(*(int *)context,p,n,0);
    FETCH_TAP(p,r>0?(size_t)r:0);
    if(r>=0)return (int)r;
    return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR?MBEDTLS_ERR_SSL_WANT_READ:MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
/* Signed-time request only: console clock unknown. Chain, anchor and hostname still bind. */
static int ignore_certificate_time(void *context,mbedtls_x509_crt *crt,int depth,uint32_t *flags) {
    (void)context;(void)crt;(void)depth;*flags&=~(uint32_t)(MBEDTLS_X509_BADCERT_EXPIRED|MBEDTLS_X509_BADCERT_FUTURE);return 0;
}
#endif
static int active(const directory_fetch_ops_t *o,uint32_t started) {
    return !o->cancelled(o->context)&&(uint32_t)(o->milliseconds(o->context)-started)<DIRECTORY_TLS_TIMEOUT_MS;
}
/* The DNS retry's wait (net_dns_retry.h): a worker thread sleeps between lookups; a cancel or the fetch's own limit ends it. */
typedef struct {const directory_fetch_ops_t *o;uint32_t started;} dns_wait_t;
static int dns_go(void *context) {const dns_wait_t *d=context;return active(d->o,d->started);}
static void dns_nap(unsigned ms) {
#ifdef __DREAMCAST__
    thd_sleep((int)ms);
#else
    const struct timespec t={(time_t)(ms/1000u),(long)(ms%1000u)*1000000L};nanosleep(&t,NULL);
#endif
}
static int wait_io(int fd,int code,const directory_fetch_ops_t *o,uint32_t started) {
    if(code!=MBEDTLS_ERR_SSL_WANT_READ&&code!=MBEDTLS_ERR_SSL_WANT_WRITE)return 0;
    struct pollfd p={fd,code==MBEDTLS_ERR_SSL_WANT_READ?POLLIN:POLLOUT,0};
    return active(o,started)&&poll(&p,1,100)>=0;
}
int directory_https(directory_request_t *request,const directory_endpoint_t *endpoint,
                    const directory_fetch_ops_t *ops,const directory_http_request_t *http,
                    directory_http_reply_t *reply) {
    if(!request||!endpoint||!ops||!ops->seed||!ops->milliseconds||!ops->cancelled||!http||!reply)return DB_ERR_CONFIG;
    dce_memset(reply,0,sizeof *reply);
    if(!http->method||!http->path||http->path[0]!='/'||strlen(http->path)>128||
       (strcmp(http->method,"GET")&&strcmp(http->method,"PUT")&&strcmp(http->method,"DELETE")
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
        &&(!http->unsigned_reply||strcmp(http->method,"POST"))
#endif
       )||
       http->body_size>2048||(!http->body&&http->body_size)||
       (http->expected_status!=200&&http->expected_status!=202))return DB_ERR_CONFIG;
    for(const char *p=http->path;*p;p++)if((unsigned char)*p<=32||(unsigned char)*p>=127)return DB_ERR_CONFIG;
    if(http->authorization&&(strlen(http->authorization)>256||strchr(http->authorization,'\r')||strchr(http->authorization,'\n')))return DB_ERR_CONFIG;
    if(!endpoint->hostname[0]||!memchr(endpoint->hostname,0,sizeof endpoint->hostname)||
       !endpoint->certificate_size||endpoint->certificate_size>sizeof endpoint->certificate)return DB_ERR_CONFIG;
    for(const char *p=endpoint->hostname;*p;p++)
        if(!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='.'||*p=='-'))return DB_ERR_CONFIG;
    fetch_t *f=calloc(1,sizeof *f);if(!f)return DB_ERR_MEMORY;
    mbedtls_ssl_init(&f->ssl);mbedtls_ssl_config_init(&f->config);mbedtls_x509_crt_init(&f->ca);
    mbedtls_entropy_init(&f->entropy);mbedtls_ctr_drbg_init(&f->drbg);
    int error=DB_ERR_CONFIG,fd=-1,r=0;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    unsigned phase=DF_REQUEST;
    uint32_t phase_started=0,dns_ms=0,handshake_ms=0,setup_ms=0,auth_ms=0;
#endif
    struct addrinfo *addresses=NULL;
    uint32_t utc=0,started=ops->milliseconds(ops->context);
    uint32_t generation=directory_request_begin(request,started,1);
    if(!generation)goto done;
    directory_http_init(&f->http,request,generation);
    directory_http_expect(&f->http,http->expected_status);
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    f->http.unsigned_reply=http->unsigned_reply;
#endif
    FETCH_PHASE(DF_SEED);
    error=ops->seed(ops->context,f->seed,&utc);if(error)goto done;
    if(!utc){error=DB_ERR_CLOCK;goto done;}
    f->seed_available=1;error=DB_ERR_VERIFY;
    if(FETCH_CALL(DF_CERT,mbedtls_x509_crt_parse_der(&f->ca,endpoint->certificate,endpoint->certificate_size)))goto done;
    if(FETCH_CALL(DF_ENTROPY,mbedtls_entropy_add_source(&f->entropy,entropy_source,f,32,MBEDTLS_ENTROPY_SOURCE_STRONG)))goto done;
    if(FETCH_CALL(DF_DRBG,mbedtls_ctr_drbg_seed(&f->drbg,mbedtls_entropy_func,&f->entropy,
        (const unsigned char *)"HaloDCE directory TLS",21)))goto done;
    if(FETCH_CALL(DF_CONFIG,mbedtls_ssl_config_defaults(&f->config,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT)))goto done;
    mbedtls_ssl_conf_authmode(&f->config,MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&f->config,&f->ca,NULL);
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    if(http->clock_unknown)mbedtls_ssl_conf_verify(&f->config,ignore_certificate_time,NULL);
#endif
    mbedtls_ssl_conf_rng(&f->config,mbedtls_ctr_drbg_random,&f->drbg);
    if(FETCH_CALL(DF_SETUP,mbedtls_ssl_setup(&f->ssl,&f->config))||FETCH_CALL(DF_HOSTNAME,mbedtls_ssl_set_hostname(&f->ssl,endpoint->hostname)))goto done;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    setup_ms=(uint32_t)(ops->milliseconds(ops->context)-started);
#endif
    error=DB_ERR_NETWORK;
    if(!active(ops,started))goto done;
    struct addrinfo hints={0};hints.ai_socktype=SOCK_STREAM;hints.ai_family=AF_INET;
    dns_wait_t dns_wait={ops,started};   /* a link that just came up may not resolve yet (ONLINE SETUP, modem 2026-11-10): tried again, bounded */
    if(FETCH_DNS(net_dns_lookup(getaddrinfo,endpoint->hostname,"443",&hints,&addresses,dns_go,&dns_wait,dns_nap,NULL))||!active(ops,started))goto done;
    fd=FETCH_CALL(DF_SOCKET,socket(addresses->ai_family,addresses->ai_socktype,addresses->ai_protocol));if(fd<0)goto done;
    int flags=FETCH_CALL(DF_FLAGS,fcntl(fd,F_GETFL,0));if(flags<0||FETCH_CALL(DF_FLAGS,fcntl(fd,F_SETFL,flags|O_NONBLOCK))<0)goto done;
    FETCH_PHASE(DF_CONNECT);
    r=connect(fd,addresses->ai_addr,addresses->ai_addrlen);
    if(r&&errno!=EINPROGRESS)goto done;
    if(r) {
        while(active(ops,started)) {
            FETCH_PHASE(DF_CONNECT_WAIT);
            struct pollfd p={fd,POLLOUT,0};r=poll(&p,1,100);
            if(r<0&&errno==EINTR)continue;
            if(r<0)goto done;
            if(r)break;
        }
        FETCH_PHASE(DF_CONNECT_CHECK);
        int socket_error=0;socklen_t length=sizeof socket_error;
        if(!active(ops,started)||getsockopt(fd,SOL_SOCKET,SO_ERROR,&socket_error,&length)||socket_error)goto done;
    }
    mbedtls_ssl_set_bio(&f->ssl,&fd,send_bytes,recv_bytes,NULL);
    error=DB_ERR_VERIFY;
    FETCH_PHASE(DF_HANDSHAKE);
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    phase_started=ops->milliseconds(ops->context);
#endif
    while((r=mbedtls_ssl_handshake(&f->ssl))!=0)if(!wait_io(fd,r,ops,started)) {
        /* A deadline, cancel or poll failure while waiting is the network. A certificate or TLS failure stays VERIFY. */
        if(r==MBEDTLS_ERR_SSL_WANT_READ||r==MBEDTLS_ERR_SSL_WANT_WRITE)error=DB_ERR_NETWORK;
        goto done;
    }
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    handshake_ms=(uint32_t)(ops->milliseconds(ops->context)-phase_started);
#endif
    FETCH_PHASE(DF_CERT_VERIFY);
    if(mbedtls_ssl_get_verify_result(&f->ssl))goto done;
    if(!active(ops,started)){error=DB_ERR_NETWORK;goto done;}
    FETCH_PHASE(DF_FORMAT);
    /* No "Connection: close": the reply ends at its length. KOS takes a FIN that arrives ahead of missing data as the end of the stream. */
    char message[1024];
    int length=snprintf(message,sizeof message,"%s %s HTTP/1.1\r\nHost: %s\r\nAccept-Encoding: identity\r\nContent-Type: application/json\r\nContent-Length: %u\r\n%s%s%s\r\n",
        http->method,http->path,endpoint->hostname,(unsigned)http->body_size,
        http->authorization?"Authorization: ":"",http->authorization?http->authorization:"",http->authorization?"\r\n":"");
    error=DB_ERR_CONFIG;if(length<0||(size_t)length>=sizeof message)goto done;
    error=DB_ERR_NETWORK;
    FETCH_PHASE(DF_WRITE_HEADER);
    for(size_t sent=0;sent<(size_t)length;) {
        if(!active(ops,started))goto done;
        r=mbedtls_ssl_write(&f->ssl,(const unsigned char *)message+sent,(size_t)length-sent);
        if(r>0)sent+=(size_t)r;else if(!wait_io(fd,r,ops,started))goto done;
    }
    FETCH_PHASE(DF_WRITE_BODY);
    for(size_t sent=0;sent<http->body_size;) {
        if(!active(ops,started))goto done;
        r=mbedtls_ssl_write(&f->ssl,http->body+sent,http->body_size-sent);
        if(r>0)sent+=(size_t)r;else if(!wait_io(fd,r,ops,started))goto done;
    }
    while(!directory_http_complete(&f->http)) {
        FETCH_PHASE(DF_READ);
        if(!active(ops,started))goto done;
        r=mbedtls_ssl_read(&f->ssl,f->input,sizeof f->input);
        if(r>0) { FETCH_PHASE(DF_HTTP); if(!directory_http_feed(&f->http,f->input,(size_t)r)){const int signed_put=http->authorization&&!strcmp(http->method,"PUT");
            error=f->http.status==403&&signed_put?DB_ERR_APPROVAL:f->http.status==404&&signed_put&&http->expected_status==200?DB_ERR_NOT_FOUND:DB_ERR_VERIFY;goto done;} }
        else if(!wait_io(fd,r,ops,started))goto done;
    }
    directory_headers_t headers;directory_http_headers(&f->http,&headers);
    directory_crypto_t crypto;directory_crypto_native(&crypto);
    char key_id[17];
    FETCH_PHASE(DF_AUTH);
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    phase_started=ops->milliseconds(ops->context);
#endif
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    if(http->unsigned_reply)error=DB_ERR_NONE;else
#endif
    error=directory_response_authenticate(request->response,request->length,&headers,endpoint->master_key,&crypto,key_id)?DB_ERR_NONE:DB_ERR_VERIFY;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    auth_ms=(uint32_t)(ops->milliseconds(ops->context)-phase_started);
#endif
    if(!error) {
        reply->utc=utc+(uint32_t)(ops->milliseconds(ops->context)-started)/1000;
        strcpy(reply->signature_time,f->http.signature_time);
        strcpy(reply->signature,f->http.signature);strcpy(reply->key,f->http.key);
    }
done:
    reply->http_status=f->http.status;
#if SERIAL_VERBOSE
    const int system_error=errno;
    reply->diagnostic_http_status=f->http.status;
    if(phase==DF_HANDSHAKE)handshake_ms=(uint32_t)(ops->milliseconds(ops->context)-phase_started);
    const int is_active=active(ops,started);
    directory_fetch_diagnostic(phase,error,r,
        phase>=DF_HANDSHAKE?mbedtls_ssl_get_verify_result(&f->ssl):0,
        f->http.status,(uint32_t)(ops->milliseconds(ops->context)-started),dns_ms,handshake_ms,is_active,system_error,setup_ms,auth_ms);
#endif
    if(fd>=0)close(fd);
    if(addresses)freeaddrinfo(addresses);
    mbedtls_ssl_free(&f->ssl);mbedtls_ssl_config_free(&f->config);mbedtls_x509_crt_free(&f->ca);
    mbedtls_ctr_drbg_free(&f->drbg);mbedtls_entropy_free(&f->entropy);
    mbedtls_platform_zeroize(f,sizeof *f);free(f);
    if(error)directory_request_cancel(request);
    return error;
}
int directory_fetch(directory_request_t *request,const directory_endpoint_t *endpoint,
                    const directory_fetch_ops_t *ops) {
    if(!endpoint)return DB_ERR_CONFIG;
    char path[64];snprintf(path,sizeof path,"/v1/servers?network_version=%u",endpoint->network_version);
    const directory_http_request_t http={"GET",path,NULL,NULL,0,200};directory_http_reply_t reply;
    int error=directory_https(request,endpoint,ops,&http,&reply);if(error)return error;
    directory_headers_t headers={{reply.signature,strlen(reply.signature)},{reply.key,strlen(reply.key)}};
    directory_trust_t trust={0};dce_memcpy(trust.key,endpoint->master_key,32);
    trust.now=reply.utc;trust.time_trusted=1;trust.network_version=endpoint->network_version;
    directory_crypto_t crypto;directory_crypto_native(&crypto);
    if(directory_request_finish(request,request->generation,&headers,&trust,&crypto))return DB_ERR_NONE;
    directory_request_cancel(request);return DB_ERR_VERIFY;
}

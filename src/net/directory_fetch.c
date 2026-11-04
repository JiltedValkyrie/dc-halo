#define _POSIX_C_SOURCE 200809L
#include "directory_fetch.h"
#include "directory_http.h"
#include "directory_crypto.h"
#include <stdio.h>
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
#ifdef __DREAMCAST__
#include <kos/timer.h>
mbedtls_ms_time_t mbedtls_ms_time(void) { return (mbedtls_ms_time_t)timer_ms_gettime64(); }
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
    memcpy(out,f->seed,sizeof f->seed);*written=sizeof f->seed;f->seed_available=0;
    mbedtls_platform_zeroize(f->seed,sizeof f->seed);return 0;
}
static int send_bytes(void *context,const unsigned char *p,size_t n) {
    ssize_t r=send(*(int *)context,p,n,0);
    if(r>=0)return (int)r;
    return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR?MBEDTLS_ERR_SSL_WANT_WRITE:MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}
static int recv_bytes(void *context,unsigned char *p,size_t n) {
    ssize_t r=recv(*(int *)context,p,n,0);
    if(r>=0)return (int)r;
    return errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR?MBEDTLS_ERR_SSL_WANT_READ:MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}
static int active(const directory_fetch_ops_t *o,uint32_t started) {
    return !o->cancelled(o->context)&&(uint32_t)(o->milliseconds(o->context)-started)<DIRECTORY_TIMEOUT_MS;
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
    memset(reply,0,sizeof *reply);
    if(!http->method||!http->path||http->path[0]!='/'||strlen(http->path)>128||
       (strcmp(http->method,"GET")&&strcmp(http->method,"PUT")&&strcmp(http->method,"DELETE"))||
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
    struct addrinfo *addresses=NULL;
    uint32_t utc=0,started=ops->milliseconds(ops->context);
    uint32_t generation=directory_request_begin(request,started,1);
    if(!generation)goto done;
    directory_http_init(&f->http,request,generation);
    directory_http_expect(&f->http,http->expected_status);
    error=ops->seed(ops->context,f->seed,&utc);if(error)goto done;
    if(!utc){error=DB_ERR_CLOCK;goto done;}
    f->seed_available=1;error=DB_ERR_VERIFY;
    if(mbedtls_x509_crt_parse_der(&f->ca,endpoint->certificate,endpoint->certificate_size))goto done;
    if(mbedtls_entropy_add_source(&f->entropy,entropy_source,f,32,MBEDTLS_ENTROPY_SOURCE_STRONG))goto done;
    if(mbedtls_ctr_drbg_seed(&f->drbg,mbedtls_entropy_func,&f->entropy,
        (const unsigned char *)"HaloDCE directory TLS",21))goto done;
    if(mbedtls_ssl_config_defaults(&f->config,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT))goto done;
    mbedtls_ssl_conf_authmode(&f->config,MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&f->config,&f->ca,NULL);
    mbedtls_ssl_conf_rng(&f->config,mbedtls_ctr_drbg_random,&f->drbg);
    if(mbedtls_ssl_setup(&f->ssl,&f->config)||mbedtls_ssl_set_hostname(&f->ssl,endpoint->hostname))goto done;
    error=DB_ERR_NETWORK;
    if(!active(ops,started))goto done;
    struct addrinfo hints={0};hints.ai_socktype=SOCK_STREAM;hints.ai_family=AF_INET;
    if(getaddrinfo(endpoint->hostname,"443",&hints,&addresses)||!active(ops,started))goto done;
    fd=socket(addresses->ai_family,addresses->ai_socktype,addresses->ai_protocol);if(fd<0)goto done;
    int flags=fcntl(fd,F_GETFL,0);if(flags<0||fcntl(fd,F_SETFL,flags|O_NONBLOCK)<0)goto done;
    r=connect(fd,addresses->ai_addr,addresses->ai_addrlen);
    if(r&&errno!=EINPROGRESS)goto done;
    if(r) {
        while(active(ops,started)) {
            struct pollfd p={fd,POLLOUT,0};r=poll(&p,1,100);
            if(r<0&&errno==EINTR)continue;
            if(r<0)goto done;
            if(r)break;
        }
        int socket_error=0;socklen_t length=sizeof socket_error;
        if(!active(ops,started)||getsockopt(fd,SOL_SOCKET,SO_ERROR,&socket_error,&length)||socket_error)goto done;
    }
    mbedtls_ssl_set_bio(&f->ssl,&fd,send_bytes,recv_bytes,NULL);
    error=DB_ERR_VERIFY;
    while((r=mbedtls_ssl_handshake(&f->ssl))!=0)if(!wait_io(fd,r,ops,started))goto done;
    if(mbedtls_ssl_get_verify_result(&f->ssl)||!active(ops,started))goto done;
    char message[1024];
    int length=snprintf(message,sizeof message,"%s %s HTTP/1.1\r\nHost: %s\r\nAccept-Encoding: identity\r\nConnection: close\r\nContent-Type: application/json\r\nContent-Length: %u\r\n%s%s%s\r\n",
        http->method,http->path,endpoint->hostname,(unsigned)http->body_size,
        http->authorization?"Authorization: ":"",http->authorization?http->authorization:"",http->authorization?"\r\n":"");
    error=DB_ERR_CONFIG;if(length<0||(size_t)length>=sizeof message)goto done;
    error=DB_ERR_NETWORK;
    for(size_t sent=0;sent<(size_t)length;) {
        if(!active(ops,started))goto done;
        r=mbedtls_ssl_write(&f->ssl,(const unsigned char *)message+sent,(size_t)length-sent);
        if(r>0)sent+=(size_t)r;else if(!wait_io(fd,r,ops,started))goto done;
    }
    for(size_t sent=0;sent<http->body_size;) {
        if(!active(ops,started))goto done;
        r=mbedtls_ssl_write(&f->ssl,http->body+sent,http->body_size-sent);
        if(r>0)sent+=(size_t)r;else if(!wait_io(fd,r,ops,started))goto done;
    }
    while(!directory_http_complete(&f->http)) {
        if(!active(ops,started))goto done;
        r=mbedtls_ssl_read(&f->ssl,f->input,sizeof f->input);
        if(r>0) { if(!directory_http_feed(&f->http,f->input,(size_t)r)){error=DB_ERR_VERIFY;goto done;} }
        else if(!wait_io(fd,r,ops,started))goto done;
    }
    directory_headers_t headers;directory_http_headers(&f->http,&headers);
    directory_crypto_t crypto;directory_crypto_native(&crypto);
    char key_id[17];
    error=directory_response_authenticate(request->response,request->length,&headers,endpoint->master_key,&crypto,key_id)?DB_ERR_NONE:DB_ERR_VERIFY;
    if(!error) {
        reply->utc=utc+(uint32_t)(ops->milliseconds(ops->context)-started)/1000;
        strcpy(reply->signature_time,f->http.signature_time);
        strcpy(reply->signature,f->http.signature);strcpy(reply->key,f->http.key);
    }
done:
#if SERIAL_VERBOSE
    reply->diagnostic_http_status=f->http.status;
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
    directory_trust_t trust={0};memcpy(trust.key,endpoint->master_key,32);
    trust.now=reply.utc;trust.time_trusted=1;trust.network_version=endpoint->network_version;
    directory_crypto_t crypto;directory_crypto_native(&crypto);
    if(directory_request_finish(request,request->generation,&headers,&trust,&crypto))return DB_ERR_NONE;
    directory_request_cancel(request);return DB_ERR_VERIFY;
}

/* Actual TLS worker with deterministic transport/mbedTLS return seams.
 * No sockets, credentials or production traffic. */
#define _POSIX_C_SOURCE 200809L
#include "net/directory_fetch.h"
#include "net/directory_crypto.h"
#include "net/directory_http.h"
#include "mbedtls/ssl.h"
#include <assert.h>
#include <errno.h>
#include <netdb.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
static int fail_at,closed,freed,read_once,writes,callback_cancel;
static unsigned read_bytes;
static unsigned now_ms,wire_hash=2166136261u;
static struct addrinfo address;
static struct sockaddr sockaddr_value;
static int failure(int phase) {return fail_at==phase?-7000-phase:0;}
void __wrap_mbedtls_ssl_init(void *p){(void)p;}
void __wrap_mbedtls_ssl_config_init(void *p){(void)p;}
void __wrap_mbedtls_x509_crt_init(void *p){(void)p;}
void __wrap_mbedtls_entropy_init(void *p){(void)p;}
void __wrap_mbedtls_ctr_drbg_init(void *p){(void)p;}
void __wrap_mbedtls_ssl_free(void *p){(void)p;freed++;}
void __wrap_mbedtls_ssl_config_free(void *p){(void)p;freed++;}
void __wrap_mbedtls_x509_crt_free(void *p){(void)p;freed++;}
void __wrap_mbedtls_entropy_free(void *p){(void)p;freed++;}
void __wrap_mbedtls_ctr_drbg_free(void *p){(void)p;freed++;}
int __wrap_mbedtls_x509_crt_parse_der(void *p,const unsigned char *b,size_t n){(void)p;(void)b;(void)n;return failure(3);}
int __wrap_mbedtls_entropy_add_source(void *p,void *fn,void *ctx,size_t n,int strong){(void)p;(void)fn;(void)ctx;(void)n;(void)strong;return failure(4);}
int __wrap_mbedtls_ctr_drbg_seed(void *p,void *fn,void *ctx,const unsigned char *b,size_t n){(void)p;(void)fn;(void)ctx;(void)b;(void)n;return failure(5);}
int __wrap_mbedtls_entropy_func(void *p,unsigned char *b,size_t n){(void)p;memset(b,0,n);return 0;}
int __wrap_mbedtls_ctr_drbg_random(void *p,unsigned char *b,size_t n){(void)p;memset(b,0,n);return 0;}
int __wrap_mbedtls_ssl_config_defaults(void *p,int a,int b,int c){(void)p;(void)a;(void)b;(void)c;return failure(6);}
void __wrap_mbedtls_ssl_conf_authmode(void *p,int mode){(void)p;assert(mode==2);}
void __wrap_mbedtls_ssl_conf_ca_chain(void *p,void *ca,void *crl){(void)p;(void)ca;assert(!crl);}
void __wrap_mbedtls_ssl_conf_rng(void *p,void *fn,void *ctx){(void)p;(void)fn;(void)ctx;}
int __wrap_mbedtls_ssl_setup(void *p,void *cfg){(void)p;(void)cfg;return failure(7);}
int __wrap_mbedtls_ssl_set_hostname(void *p,const char *name){(void)p;assert(!strcmp(name,"fixture.invalid"));return failure(8);}
void __wrap_mbedtls_ssl_set_bio(void *p,void *ctx,void *send_fn,void *recv_fn,void *timeout_fn){(void)p;(void)ctx;(void)send_fn;(void)recv_fn;assert(!timeout_fn);}
int __wrap_mbedtls_ssl_handshake(void *p){
    (void)p;now_ms+=7;
    if(fail_at==32){callback_cancel=1;return MBEDTLS_ERR_SSL_WANT_READ;}
    if(fail_at==33){now_ms=30001;return MBEDTLS_ERR_SSL_WANT_READ;}
    if(fail_at==41&&now_ms<10001){now_ms=10001;return MBEDTLS_ERR_SSL_WANT_READ;} /* past the old limit: keeps going */
    return failure(15);
}
uint32_t __wrap_mbedtls_ssl_get_verify_result(void *p){(void)p;return fail_at==16?0x1234u:0;}
int __wrap_mbedtls_ssl_write(void *p,const unsigned char *b,size_t n){
    (void)p;writes++;
    if(fail_at==35){callback_cancel=1;return MBEDTLS_ERR_SSL_WANT_WRITE;}
    if(fail_at==(writes==1?18:19))return -7000-fail_at;
    for(size_t i=0;i<n;i++)wire_hash=(wire_hash^b[i])*16777619u;
    return (int)n;
}
int __wrap_mbedtls_ssl_read(void *p,unsigned char *b,size_t n){
    (void)p;if(fail_at!=36)assert(!read_once++);
    if(fail_at==20)return -7020;
    if(fail_at==34){callback_cancel=1;return MBEDTLS_ERR_SSL_WANT_READ;}
    const char *ok="HTTP/1.1 200 OK\r\nSignature: fixture\r\nSignature-Key: fixture\r\nSignature-Time: 1000\r\nContent-Length: 2\r\n\r\n{}";
    const char *bad="HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\n\r\n";
    const char *s=fail_at==21?bad:ok;
    if(fail_at==36){size_t size=strlen(s)-read_bytes;if(size>7)size=7;assert(size&&size<=n);memcpy(b,s+read_bytes,size);read_bytes+=(unsigned)size;return (int)size;}
    assert(strlen(s)<=n);memcpy(b,s,strlen(s));return (int)strlen(s);
}
void __wrap_mbedtls_platform_zeroize(void *p,size_t n){memset(p,0,n);}
int __wrap_snprintf(char *out,size_t n,const char *format,...) {
    if(fail_at==17)return -1;
    va_list args;va_start(args,format);int result=vsnprintf(out,n,format,args);va_end(args);return result;
}
int __wrap_getaddrinfo(const char *host,const char *port,const struct addrinfo *hint,struct addrinfo **out){
    assert(!strcmp(host,"fixture.invalid")&&!strcmp(port,"443")&&hint->ai_family==AF_INET);
    now_ms+=5;if(fail_at==9)return EAI_FAIL;
    /* 42: a link that just came up (ONLINE SETUP on a modem, 2026-11-10: DIR stage=dns ms_dns=0): two lookups fail, the third resolves */
    static unsigned fresh_fails;if(fail_at==42&&fresh_fails<2){fresh_fails++;return EAI_AGAIN;}
    memset(&address,0,sizeof address);address.ai_family=AF_INET;address.ai_socktype=SOCK_STREAM;address.ai_addr=&sockaddr_value;address.ai_addrlen=sizeof sockaddr_value;*out=&address;return 0;
}
void __wrap_freeaddrinfo(struct addrinfo *p){assert(p==&address);}
int __wrap_socket(int a,int b,int c){(void)a;(void)b;(void)c;return fail_at==10?-1:77;}
int __wrap_fcntl(int fd,int command,...){(void)command;assert(fd==77);return fail_at==11?-1:0;}
int __wrap_connect(int fd,const struct sockaddr *p,socklen_t n){assert(fd==77&&p==&sockaddr_value&&n==sizeof sockaddr_value);if(fail_at==12){errno=ECONNREFUSED;return -1;}if(fail_at==13||fail_at==14){errno=EINPROGRESS;return -1;}return 0;}
int __wrap_poll(struct pollfd *p,nfds_t n,int timeout){assert(p&&n==1&&timeout==100);return fail_at==13?-1:1;}
int __wrap_getsockopt(int fd,int level,int option,void *out,socklen_t *n){(void)level;(void)option;assert(fd==77&&*n==sizeof(int));*(int*)out=fail_at==14?ECONNREFUSED:0;return 0;}
int __wrap_close(int fd){assert(fd==77);closed++;return 0;}
ssize_t __wrap_send(int fd,const void *p,size_t n,int flags){(void)fd;(void)p;(void)flags;return (ssize_t)n;}
ssize_t __wrap_recv(int fd,void *p,size_t n,int flags){(void)fd;(void)p;(void)flags;return (ssize_t)n;}
void directory_crypto_native(directory_crypto_t *p){memset(p,0,sizeof *p);}
int directory_response_authenticate(const uint8_t *b,size_t n,const directory_headers_t *h,const uint8_t key[32],const directory_crypto_t *c,char id[17]){
    (void)h;(void)key;(void)c;assert(n==2&&!memcmp(b,"{}",2));memset(id,0,17);return fail_at!=22;
}
static uint32_t milliseconds(void *ctx){(void)ctx;return now_ms;}
static int cancelled(void *ctx){(void)ctx;return callback_cancel;}
static int seed(void *ctx,uint8_t out[64],uint32_t *utc){(void)ctx;memset(out,7,64);*utc=1000;if(fail_at==30)callback_cancel=1;if(fail_at==31)now_ms=30001;return fail_at==2?DB_ERR_ENTROPY:0;}
int main(int argc,char **argv){
    assert(argc==2);fail_at=atoi(argv[1]);
    for(unsigned i=0;i<(fail_at==40?12u:1u);i++) {
        directory_request_t request={0};directory_endpoint_t endpoint={0};directory_http_reply_t reply;
        strcpy(endpoint.hostname,"fixture.invalid");endpoint.certificate_size=1;
        directory_fetch_ops_t ops={NULL,cancelled,milliseconds,seed};
        directory_http_request_t http={"PUT","/fixture",NULL,(const uint8_t*)"BODY",4,200};
        if(fail_at==1)request.generation=UINT32_MAX;
        read_bytes=0;read_once=writes=closed=freed=0;wire_hash=2166136261u;
        int error=directory_https(&request,&endpoint,&ops,&http,&reply);
        assert(freed==5);assert(closed==((fail_at>=11&&fail_at<=22)||(fail_at>=32&&fail_at<=36)||!fail_at||fail_at==40||fail_at==41||fail_at==42));
        assert(error?request.status==DIRECTORY_CANCELLED:request.status==DIRECTORY_PENDING);
        printf("RESULT error=%d status=%u closed=%d freed=%d wire=%u\n",error,(unsigned)request.status,closed,freed,wire_hash);
    }
    return 0;
}

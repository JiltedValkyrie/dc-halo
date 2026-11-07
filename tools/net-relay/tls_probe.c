/* The game's own TLS profile against a real host, from a PC: tls_probe <host> <ca.der> <ip>
 * Answers whether the image's pin and cipher accept the certificate chain the server sends. Test only: fixed DRBG seed. */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/error.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
static int fd;
static int tx(void *c,const unsigned char *p,size_t n){(void)c;return (int)send(fd,p,n,0);}
static int rx(void *c,unsigned char *p,size_t n){(void)c;return (int)recv(fd,p,n,0);}
static int src(void *c,unsigned char *o,size_t n,size_t *w){(void)c;FILE *f=fopen("/dev/urandom","rb");*w=fread(o,1,n,f);fclose(f);return 0;}
int main(int argc,char **argv){
    if(argc!=4)return 2;
    static unsigned char der[4096];FILE *f=fopen(argv[2],"rb");if(!f)return 2;size_t n=fread(der,1,sizeof der,f);fclose(f);
    mbedtls_ssl_context ssl;mbedtls_ssl_config cfg;mbedtls_x509_crt ca;mbedtls_entropy_context e;mbedtls_ctr_drbg_context d;
    mbedtls_ssl_init(&ssl);mbedtls_ssl_config_init(&cfg);mbedtls_x509_crt_init(&ca);mbedtls_entropy_init(&e);mbedtls_ctr_drbg_init(&d);
    int r=mbedtls_x509_crt_parse_der(&ca,der,n);if(r){printf("pin parse -0x%x\n",-r);return 1;}
    mbedtls_entropy_add_source(&e,src,NULL,32,MBEDTLS_ENTROPY_SOURCE_STRONG);
    if((r=mbedtls_ctr_drbg_seed(&d,mbedtls_entropy_func,&e,NULL,0))){printf("drbg -0x%x\n",-r);return 1;}
    mbedtls_ssl_config_defaults(&cfg,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT);
    mbedtls_ssl_conf_authmode(&cfg,MBEDTLS_SSL_VERIFY_REQUIRED);mbedtls_ssl_conf_ca_chain(&cfg,&ca,NULL);mbedtls_ssl_conf_rng(&cfg,mbedtls_ctr_drbg_random,&d);
    mbedtls_ssl_setup(&ssl,&cfg);mbedtls_ssl_set_hostname(&ssl,argv[1]);mbedtls_ssl_set_bio(&ssl,NULL,tx,rx,NULL);
    fd=socket(AF_INET,SOCK_STREAM,0);struct sockaddr_in a={0};a.sin_family=AF_INET;a.sin_port=htons(443);inet_pton(AF_INET,argv[3],&a.sin_addr);
    if(connect(fd,(void *)&a,sizeof a)){puts("connect failed");return 1;}
    while((r=mbedtls_ssl_handshake(&ssl))==MBEDTLS_ERR_SSL_WANT_READ||r==MBEDTLS_ERR_SSL_WANT_WRITE){}
    if(r){printf("handshake -0x%x verify 0x%x\n",-r,mbedtls_ssl_get_verify_result(&ssl));return 1;}
    printf("handshake OK %s %s\n",mbedtls_ssl_get_version(&ssl),mbedtls_ssl_get_ciphersuite(&ssl));return 0;
}

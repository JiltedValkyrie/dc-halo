#define _POSIX_C_SOURCE 200809L
#include "net/directory_http.h"
#include "net/directory_seed.h"
#include "net/directory_fetch.h"
#include "net/copyleft/opence_session.h"
#include "mbedtls/sha256.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/random.h>
#include <errno.h>
static unsigned checks;
static int parse(const char *message,size_t size,unsigned split,int want,size_t body) {
    directory_request_t r={0};directory_http_t h;
    directory_http_init(&h,&r,directory_request_begin(&r,0,1));
    int good=1;
    for(size_t p=0;p<size&&good;) {
        size_t n=size-p;if(n>split)n=split;
        good=directory_http_feed(&h,message+p,n);p+=n;
    }
    good=good&&directory_http_complete(&h);
    assert(good==want);if(want)assert(r.length==body);checks++;return good;
}
static void http_tests(void) {
    const char *fixed="HTTP/1.1 200 OK\r\nSignature: test\r\nSignature-Key: key\r\nContent-Length: 3\r\n\r\nabc";
    const char *chunked="HTTP/1.1 200 OK\r\nSignature: test\r\nSignature-Key: key\r\nTransfer-Encoding: chunked\r\n\r\n1\r\na\r\n2\r\nbc\r\n0\r\n\r\n";
    for(unsigned i=1;i<=128;i++){parse(fixed,strlen(fixed),i,1,3);parse(chunked,strlen(chunked),i,1,3);}
    const char *bad[]={
        "HTTP/1.1 302 Found\r\nContent-Length: 0\r\n\r\n",
        "HTTP/1.1 200 OK\r\nSignature: x\r\nSignature: x\r\nSignature-Key: k\r\nContent-Length: 0\r\n\r\n",
        "HTTP/1.1 200 OK\r\nSignature: x\r\nSignature-Key: k\r\nContent-Length: 0\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n",
        "HTTP/1.1 200 OK\r\nSignature: x\r\nSignature-Key: k\r\nContent-Length: 0\r\nContent-Encoding: gzip\r\n\r\n",
        "HTTP/1.1 200 OK\r\nSignature: x\r\nSignature-Key: k\r\nContent-Length: 16385\r\n\r\n",
        "HTTP/1.1 200 OK\r\nSignature: x\r\nSignature-Key: k\r\nContent-Length: 0\r\n\r\nx",
        "HTTP/1.1 200 OK\r\nSignature: x\r\nSignature-Key: k\r\nTransfer-Encoding: chunked\r\n\r\n0\r\nX: trailer\r\n\r\n",
        "HTTP/1.1 200 OK\nSignature: x\n\n",
    };
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++)parse(bad[i],strlen(bad[i]),1,0,0);
    parse(fixed,strlen(fixed)-1,17,0,0);
    parse(chunked,strlen(chunked)-1,17,0,0);
    char large[1200];memset(large,'x',sizeof large);memcpy(large,"HTTP/1.1 200 ",13);parse(large,sizeof large,32,0,0);
    const char *accepted="HTTP/1.1 202 Accepted\r\nSignature: test\r\nSignature-Key: key\r\nSignature-Time: 1793800000\r\nX-Robots-Tag: none\r\nX-Robots-Tag: none\r\nContent-Length: 3\r\n\r\nabc";
    directory_request_t request={0};directory_http_t parser;
    directory_http_init(&parser,&request,directory_request_begin(&request,0,1));directory_http_expect(&parser,202);
    for(size_t i=0;i<strlen(accepted);i++)assert(directory_http_feed(&parser,accepted+i,1));
    assert(directory_http_complete(&parser)&&parser.status==202&&!strcmp(parser.signature_time,"1793800000"));checks++;
    parse(accepted,strlen(accepted),1,0,0); /* ordinary GET does not accept202 */
    const char *duplicate_time="HTTP/1.1 200 OK\r\nSignature: test\r\nSignature-Key: key\r\nSignature-Time: 1793800000\r\nsignature-time: 1793800000\r\nContent-Length: 0\r\n\r\n";
    parse(duplicate_time,strlen(duplicate_time),1,0,0);
}
typedef struct {uint8_t record[96];int missing,write_fail,corrupt;unsigned writes;} memory_t;
static int read_seed(void *v,uint8_t out[96]){memory_t *m=v;if(m->missing)return 0;memcpy(out,m->record,96);if(m->corrupt&&m->writes)out[8]^=1;return 1;}
static int write_seed(void *v,const uint8_t in[96]){memory_t *m=v;m->writes++;if(m->write_fail)return 0;memcpy(m->record,in,96);return 1;}
static void put32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(8*i));}
static void initialize(memory_t *m) {
    memset(m,0,sizeof *m);memcpy(m->record,"DCERN001",8);
    /* Public deterministic TEST fixture only, never runtime provisioning. */
    for(unsigned i=0;i<32;i++)m->record[8+i]=(uint8_t)(i+1);
    put32(m->record+44,1);put32(m->record+48,100);put32(m->record+52,100);put32(m->record+56,200);
    assert(!mbedtls_sha256(m->record,64,m->record+64,0));
}
static void seed_tests(void) {
    memory_t m;uint8_t a[64],b[64],zero[64]={0};initialize(&m);
    assert(directory_seed_consume(&m,read_seed,write_seed,110,a)==0);
    assert(directory_seed_consume(&m,read_seed,write_seed,111,b)==0);
    assert(memcmp(a,b,64)&&memcmp(a,zero,64)&&m.writes==2);checks+=3;
    {   /* Session: one VMU write, every output differs, new device and bad clock leave the session. */
        directory_seed_session_t s={0};uint8_t c[64],d[64];memory_t other=m;const unsigned w=m.writes;
        assert(directory_seed_take(&s,&m,read_seed,write_seed,112,c)==0);
        assert(directory_seed_take(&s,&m,read_seed,write_seed,113,d)==0);
        assert(memcmp(c,d,64)&&m.writes==w+1);
        uint8_t after[96];memcpy(after,m.record,96);
        directory_seed_session_t rerun={0};memory_t copy=m;uint8_t e[64];
        assert(directory_seed_take(&rerun,&copy,read_seed,write_seed,114,e)==0);
        assert(memcmp(e,c,64)&&memcmp(e,d,64)&&memcmp(after,copy.record,96));
        assert(directory_seed_take(&s,&other,read_seed,write_seed,115,e)==0);assert(s.device==(void *)&other);
        directory_seed_session_t late={0};assert(directory_seed_take(&late,&m,read_seed,write_seed,114,e)==0);
        memset(e,99,64);assert(directory_seed_take(&late,&m,read_seed,write_seed,1,e)!=0&&!memcmp(e,zero,64)&&!late.armed);
        checks+=6;
    }
    for(int mode=0;mode<7;mode++) {
        initialize(&m);uint32_t now=110;
        if(mode==0)m.missing=1;
        if(mode==1)m.record[8]^=1;
        if(mode==2)m.write_fail=1;
        if(mode==3)m.corrupt=1;
        if(mode==4)now=99;
        if(mode==5)now=201;
        if(mode==6){put32(m.record+44,0);mbedtls_sha256(m.record,64,m.record+64,0);}
        memset(a,99,64);assert(directory_seed_consume(&m,read_seed,write_seed,now,a)!=0);assert(!memcmp(a,zero,64));checks++;
    }
}
static uint32_t ms(void *p){(void)p;struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint32_t)(t.tv_sec*1000+t.tv_nsec/1000000);}
static int no_cancel(void *p){return p!=NULL;}
static int host_seed(void *p,uint8_t out[64],uint32_t *utc) {
    (void)p;size_t n=0;while(n<64){ssize_t got=getrandom(out+n,64-n,0);if(got<0&&errno==EINTR)continue;if(got<=0)return DB_ERR_ENTROPY;n+=(size_t)got;}
    *utc=(uint32_t)time(NULL);return 0;
}
int main(int argc,char **argv) {
    http_tests();seed_tests();printf("directory HTTP/seed checks=%u PASS\n",checks);
    if(argc==4) {
        directory_endpoint_t e={0};directory_request_t r={0};
        assert(strlen(argv[1])<sizeof e.hostname);strcpy(e.hostname,argv[1]);e.network_version=OPENCE_SESSION_NETWORK_VERSION;
        FILE *f=fopen(argv[2],"rb");assert(f);e.certificate_size=fread(e.certificate,1,sizeof e.certificate,f);fclose(f);
        assert(strlen(argv[3])==64);for(unsigned i=0;i<32;i++){unsigned v;assert(sscanf(argv[3]+i*2,"%2x",&v)==1);e.master_key[i]=(uint8_t)v;}
        directory_fetch_ops_t ops={NULL,no_cancel,ms,host_seed};
        int error=directory_fetch(&r,&e,&ops);printf("actual HTTPS + signed envelope error=%d status=%d rows=%u\n",error,r.status,r.result.count);
        assert(!error&&r.status==DIRECTORY_READY);
        e.master_key[0]^=1;error=directory_fetch(&r,&e,&ops);assert(error==DB_ERR_VERIFY&&r.status==DIRECTORY_CANCELLED);
        puts("wrong pinned master key refused PASS");
        ops.context=&r;error=directory_fetch(&r,&e,&ops);assert(error!=0);puts("pre-cancel refuses network PASS");
    }
    return 0;
}

#include "directory_http.h"
#include <string.h>
#include <stdint.h>
#include "../dce_mem.h"
enum { H_STATUS, H_HEADERS, H_FIXED, H_CHUNK_SIZE, H_CHUNK, H_CHUNK_CR,
       H_CHUNK_LF, H_TRAILER, H_DONE, H_ERROR };
static int equal(const char *a,const char *b) {
    while (*a && *b) {
        unsigned x=(unsigned char)*a++, y=(unsigned char)*b++;
        if(x>='A'&&x<='Z')x+=32;
        if(y>='A'&&y<='Z')y+=32;
        if(x!=y)return 0;
    }
    return !*a && !*b;
}
static int number(const char *p,unsigned base,size_t *out) {
    size_t n=0;unsigned digits=0;
    for (;*p;p++) {
        unsigned c=(unsigned char)*p,v;
        if(c>='0'&&c<='9')v=c-'0';
        else if(base==16&&c>='a'&&c<='f')v=c-'a'+10;
        else if(base==16&&c>='A'&&c<='F')v=c-'A'+10;
        else return 0;
        if(v>=base||n>(DIRECTORY_RESPONSE_MAX-v)/base)return 0;
        n=n*base+v;digits++;
    }
    *out=n;return digits!=0;
}
static int line_done(directory_http_t *h) {
    char *s=h->line;
    if(h->state==H_STATUS) {
        if(strlen(s)<12||(strncmp(s,"HTTP/1.1 ",9)&&strncmp(s,"HTTP/1.0 ",9)))return 0;
        for(unsigned i=9;i<12;i++)if(s[i]<'0'||s[i]>'9')return 0;
        h->status=(unsigned)(s[9]-'0')*100+(unsigned)(s[10]-'0')*10+(unsigned)(s[11]-'0');
        if(h->status!=h->expected_status)return 0;
        if(s[12]&&s[12]!=' ')return 0;
        h->state=H_HEADERS;return 1;
    }
    if(h->state==H_CHUNK_SIZE) {
        /* Extensions intentionally refused; no unsigned chunk metadata needed. */
        if(!number(s,16,&h->remaining)||h->remaining>DIRECTORY_RESPONSE_MAX-h->request->length)return 0;
        h->state=h->remaining?H_CHUNK:H_TRAILER;return 1;
    }
    if(h->state==H_TRAILER) { if(*s)return 0;h->state=H_DONE;return 1; }
    if(!*s) {
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
        if((!h->unsigned_reply&&(!h->have_signature||!h->have_key))||h->chunked==h->have_length)return 0;
#else
        if(!h->have_signature||!h->have_key||h->chunked==h->have_length)return 0;
#endif
        h->state=h->chunked?H_CHUNK_SIZE:h->remaining?H_FIXED:H_DONE;
        return 1;
    }
    if(*s==' '||*s=='\t')return 0;
    char *colon=strchr(s,':');if(!colon||colon==s)return 0;
    *colon++=0;
    for(char *p=s;*p;p++)if(!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='-'))return 0;
    /* HTTP allows repeated unrelated metadata (e.g. proxy X-Robots-Tag).
     * Never combine repeated authenticity/framing/encoding fields. */
    if(equal(s,"signature")||equal(s,"signature-key")||equal(s,"signature-time")||
       equal(s,"content-length")||equal(s,"transfer-encoding")||equal(s,"content-encoding")) {
        uint32_t hash=2166136261u;
        for(const char *p=s;*p;p++){unsigned c=(unsigned char)*p;if(c>='A'&&c<='Z')c+=32;hash=(hash^c)*16777619u;}
        if(h->header_count>=6)return 0;
        for(unsigned i=0;i<h->header_count;i++)if(h->header_names[i]==hash)return 0;
        h->header_names[h->header_count++]=hash;
    }
    while(*colon==' '||*colon=='\t')colon++;
    char *end=colon+strlen(colon);while(end>colon&&(end[-1]==' '||end[-1]=='\t'))*--end=0;
    if(equal(s,"content-length")) {
        if(h->have_length||!number(colon,10,&h->remaining))return 0;
        h->have_length=1;
    } else if(equal(s,"transfer-encoding")) {
        if(h->chunked||!equal(colon,"chunked"))return 0;
        h->chunked=1;
    } else if(equal(s,"content-encoding")) {
        if(!equal(colon,"identity"))return 0;
    } else if(equal(s,"signature")) {
        if(h->have_signature||!*colon||strlen(colon)>=sizeof h->signature)return 0;
        strcpy(h->signature,colon);h->have_signature=1;
    } else if(equal(s,"signature-key")) {
        if(h->have_key||!*colon||strlen(colon)>=sizeof h->key)return 0;
        strcpy(h->key,colon);h->have_key=1;
    } else if(equal(s,"signature-time")) {
        if(!*colon||strlen(colon)>=sizeof h->signature_time)return 0;
        for(const char *p=colon;*p;p++)if(*p<'0'||*p>'9')return 0;
        strcpy(h->signature_time,colon);
    }
    return 1;
}
void directory_http_init(directory_http_t *h,directory_request_t *r,uint32_t generation) {
    dce_memset(h,0,sizeof *h);h->request=r;h->generation=generation;h->expected_status=200;
}
void directory_http_expect(directory_http_t *h,unsigned status) { h->expected_status=status; }
int directory_http_feed(directory_http_t *h,const void *bytes,size_t size) {
    if(!h||(!bytes&&size)||!h->request)return 0;
    const unsigned char *p=bytes;
    while(size--) {
        unsigned c=*p++;
        if(h->state==H_DONE||h->state==H_ERROR)goto bad;
        if(h->state==H_FIXED||h->state==H_CHUNK) {
            const unsigned char b=(unsigned char)c;
            if(!directory_request_append(h->request,h->generation,&b,1))goto bad;
            if(!--h->remaining)h->state=h->state==H_FIXED?H_DONE:H_CHUNK_CR;
        } else if(h->state==H_CHUNK_CR) { if(c!='\r')goto bad;h->state=H_CHUNK_LF; }
        else if(h->state==H_CHUNK_LF) { if(c!='\n')goto bad;h->state=H_CHUNK_SIZE; }
        else {
            if(h->state<=H_HEADERS&&++h->header_bytes>8192)goto bad;
            if(h->cr) {
                if(c!='\n')goto bad;
                h->line[h->line_size]=0;
                if(!line_done(h))goto bad;
                h->line_size=0;h->cr=0;
            } else if(c=='\r')h->cr=1;
            else {
                if(c<32&&c!='\t')goto bad;
                if(c==127||h->line_size+1>=sizeof h->line)goto bad;
                h->line[h->line_size++]=(char)c;
            }
        }
    }
    return 1;
bad:h->state=H_ERROR;return 0;
}
int directory_http_complete(const directory_http_t *h) { return h&&h->state==H_DONE; }
void directory_http_headers(const directory_http_t *h,directory_headers_t *out) {
    out->signature=(directory_text_t){h->signature,strlen(h->signature)};
    out->signature_key=(directory_text_t){h->key,strlen(h->key)};
}

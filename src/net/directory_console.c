#include "directory_console.h"
#include "directory_seed.h"
#include "directory_json.h"
#include "directory_sign.h"
#include "monocypher-ed25519.h"
#include "mbedtls/hkdf.h"
#include "mbedtls/platform_util.h"
#include <stdio.h>
#include <string.h>
#define WIPE(x) mbedtls_platform_zeroize((x),sizeof (x))
#define KEY_BYTES 104u
static const char seed_name[]="HALONETR",key_name[]="HALONETK";
static int derive(const uint8_t *salt,size_t salt_size,const uint8_t *ikm,size_t ikm_size,const char *info,uint8_t *out,size_t size) {
    return mbedtls_hkdf(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),salt,salt_size,ikm,ikm_size,(const uint8_t *)info,strlen(info),out,size);
}
void directory_pool_init(directory_pool_t *p) {
    memset(p,0,sizeof *p);mbedtls_sha256_init(&p->sha);mbedtls_sha256_starts(&p->sha,0);
}
void directory_pool_mix(directory_pool_t *p,const void *bytes,size_t size) {mbedtls_sha256_update(&p->sha,bytes,size);}
void directory_pool_input(directory_pool_t *p,uint32_t buttons,uint8_t left,uint8_t right,uint8_t x,uint8_t y,uint64_t ns) {
    const uint8_t sample[]={(uint8_t)buttons,(uint8_t)(buttons>>8),left,right,x,y,(uint8_t)ns,(uint8_t)(ns>>8),(uint8_t)(ns>>16),(uint8_t)(ns>>24),(uint8_t)(ns>>32)};
    directory_pool_mix(p,sample,sizeof sample);
    if(!p->started) {
        p->started=1;p->min_x=p->max_x=x;p->min_y=p->max_y=y;
    } else {
        const int dx=(int)x-p->x,dy=(int)y-p->y;
        const int changed=dx||dy||left!=p->left||right!=p->right||buttons!=p->buttons;
        /* A held state or a steady scripted slope earns nothing. */
        if(changed&&!((dx||dy)&&dx==p->last_dx&&dy==p->last_dy)&&p->events<UINT32_MAX)p->events++;
        p->last_dx=dx;p->last_dy=dy;
        if(x<p->min_x)p->min_x=x;
        if(x>p->max_x)p->max_x=x;
        if(y<p->min_y)p->min_y=y;
        if(y>p->max_y)p->max_y=y;
    }
    p->x=x;p->y=y;p->left=left;p->right=right;p->buttons=buttons;
}
static unsigned part(unsigned have,unsigned need){return have>=need?100u:have*100u/need;}
unsigned directory_pool_percent(const directory_pool_t *p) {
    /* Samples half, each axis a quarter: any real progress moves it. Only full parts total 100, and it never falls. */
    const unsigned events=part(p->events,DCON_EVENTS_NEEDED);
    const unsigned x=part((unsigned)(p->max_x-p->min_x),DCON_SPREAD_NEEDED),y=part((unsigned)(p->max_y-p->min_y),DCON_SPREAD_NEEDED);
    return (2u*events+x+y)/4u;
}
int directory_pool_finish(directory_pool_t *p,uint8_t root[32]) {
    uint8_t digest[32];const int ready=directory_pool_percent(p)==100u;int result=DCON_ENTROPY;
    memset(root,0,32);
    if(!mbedtls_sha256_finish(&p->sha,digest)&&ready&&!derive(NULL,0,digest,sizeof digest,"HaloDCE console root v1",root,32))result=DCON_OK;
    mbedtls_sha256_free(&p->sha);mbedtls_platform_zeroize(p,sizeof *p);WIPE(digest);return result;
}
static int put(const directory_console_ops_t *o,const char *name,const uint8_t *body,size_t size,int replace) {
    uint8_t check[KEY_BYTES];int result=DCON_IO;
    if(size>sizeof check)return result;
    if(o->write(o->context,name,body,size,replace)&&o->read(o->context,name,check,size)==1&&!memcmp(check,body,size))result=DCON_OK;
    WIPE(check);return result;
}
static int key_intact(const uint8_t body[KEY_BYTES],uint8_t secret[64],uint8_t public_key[32]) {
    uint8_t digest[32],seed[32];int good=0;
    if(!memcmp(body,"DCESIGN1",8)&&!mbedtls_sha256(body,72,digest,0)&&!memcmp(digest,body+72,32)) {
        memcpy(seed,body+8,32);crypto_ed25519_key_pair(secret,public_key,seed);
        good=!memcmp(public_key,body+40,32);
    }
    WIPE(digest);WIPE(seed);return good;
}
static int key_create(const directory_console_ops_t *o,const uint8_t seed[32]) {
    uint8_t body[KEY_BYTES],secret[64],public_key[32],copy[32];int result=DCON_IO;
    memcpy(body,"DCESIGN1",8);memcpy(body+8,seed,32);memcpy(copy,seed,32);
    crypto_ed25519_key_pair(secret,public_key,copy);memcpy(body+40,public_key,32);
    if(!mbedtls_sha256(body,72,body+72,0))result=put(o,key_name,body,sizeof body,0);
    WIPE(body);WIPE(secret);WIPE(copy);return result;
}
static uint32_t get32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
int directory_console_sync(const directory_console_ops_t *o,const uint8_t *extra,size_t extra_size) {
    uint8_t old[DIRECTORY_SEED_BYTES],next[DIRECTORY_SEED_BYTES],material[128],salt[32],session[64];
    uint32_t utc=0;int result=DCON_SEED_BAD;
    if(o->read(o->context,seed_name,old,sizeof old)!=1||!directory_seed_intact(old))goto done;
    if(derive(extra,extra_size,old+8,32,"HaloDCE console ratchet v1",material,sizeof material))goto done;
    /* Old window kept until signed time arrives. Unused state on a later failure, never rewound. */
    if(directory_seed_build(next,material,get32(old+40)+1,get32(old+44),get32(old+48),get32(old+52),get32(old+56))){result=DCON_IO;goto done;}
    result=put(o,seed_name,next,sizeof next,1);if(result)goto done;
    if(o->signed_time(o->context,material+32,&utc,salt)){result=DCON_NET;goto done;}
    result=DCON_STALE;
    if((get32(old+44)==2&&utc<get32(old+52))||utc>UINT32_MAX-DCON_WINDOW_SECONDS)goto done;
    result=DCON_IO;
    if(directory_seed_build(next,material,get32(old+40)+1,2,utc,utc,utc+DCON_WINDOW_SECONDS))goto done;
    result=put(o,seed_name,next,sizeof next,1);if(result)goto done;
    result=DCON_VERIFY;
    if(derive(salt,sizeof salt,material+96,32,"HaloDCE console session v1",session,sizeof session))goto done;
    o->set_clock(o->context,utc);o->arm(o->context,session,utc,utc+DCON_WINDOW_SECONDS);result=DCON_OK;
done:
    WIPE(old);WIPE(next);WIPE(material);WIPE(salt);WIPE(session);return result;
}
int directory_console_setup(const directory_console_ops_t *o,const uint8_t root[32],int hosting) {
    uint8_t seed_record[DIRECTORY_SEED_BYTES],key_body[KEY_BYTES],secret[64],public_key[32],tls[64],salt[32],okm[128];
    uint32_t utc=0;int result=DCON_IO;
    const int seed_file=o->read(o->context,seed_name,seed_record,sizeof seed_record);
    const int key_file=o->read(o->context,key_name,key_body,sizeof key_body);
    if(seed_file==-1||key_file==-1)goto done;
    const int seed_good=seed_file==1&&directory_seed_intact(seed_record);
    const int key_bad=key_file==-2||(key_file==1&&!key_intact(key_body,secret,public_key));
    if(key_bad&&hosting){result=DCON_KEY_BAD;goto done;}
    /* Checked before any network or write. A replaced bad seed keeps its block. */
    const int blocks=o->free_blocks(o->context);
    if(blocks<0)goto done;
    const int seed_block=seed_file==0;
    const int make_key=key_file==0&&(hosting||blocks>=seed_block+1);
    if(blocks<seed_block+make_key){result=DCON_FULL;goto done;}
    if(seed_good) {
        result=directory_console_sync(o,root,32);if(result)goto done;
        result=DCON_VERIFY;
        if(make_key) {
            if(derive(NULL,0,root,32,"HaloDCE console key v1",okm,32))goto done;
            result=key_create(o,okm);if(result)goto done;
        }
        result=DCON_OK;goto done;
    }
    result=DCON_VERIFY;
    if(derive(NULL,0,root,32,"HaloDCE console tls v1",tls,sizeof tls))goto done;
    if(o->signed_time(o->context,tls,&utc,salt)){result=DCON_NET;goto done;}
    if(utc>UINT32_MAX-DCON_WINDOW_SECONDS||derive(salt,sizeof salt,root,32,"HaloDCE console setup v1",okm,sizeof okm))goto done;
    if(make_key){result=key_create(o,okm);if(result)goto done;}
    result=DCON_IO;
    if(directory_seed_build(seed_record,okm+32,0,2,utc,utc,utc+DCON_WINDOW_SECONDS))goto done;
    result=put(o,seed_name,seed_record,sizeof seed_record,seed_file!=0);if(result)goto done;
    o->set_clock(o->context,utc);o->arm(o->context,okm+64,utc,utc+DCON_WINDOW_SECONDS);result=DCON_OK;
done:
    WIPE(seed_record);WIPE(key_body);WIPE(secret);WIPE(public_key);WIPE(tls);WIPE(salt);WIPE(okm);return result;
}
static void hex32(const uint8_t in[32],char out[65]) {
    static const char digits[]="0123456789abcdef";
    for(unsigned i=0;i<32;i++){out[i*2]=digits[in[i]>>4];out[i*2+1]=digits[in[i]&15];}out[64]=0;
}
static void base64_64(const uint8_t in[64],char out[89]) {
    static const char a[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t n=0;
    for(unsigned i=0;i<64;i+=3) {
        const unsigned left=64-i,word=(unsigned)in[i]<<16|(left>1?(unsigned)in[i+1]<<8:0u)|(left>2?in[i+2]:0u);
        out[n++]=a[word>>18&63];out[n++]=a[word>>12&63];out[n++]=left>1?a[word>>6&63]:'=';out[n++]=left>2?a[word&63]:'=';
    }
    out[n]=0;
}
static int field_is(directory_json_span_t s,const char *want) {
    char text[80];return directory_json_text(s,text,sizeof text)&&!strcmp(text,want);
}
static int word_is(directory_json_span_t s,const char *want){return s.n==strlen(want)&&!memcmp(s.p,want,s.n);}
int directory_console_enroll(const directory_console_ops_t *o) {
    uint8_t body[KEY_BYTES],secret[64],public_key[32],signature[64];
    char reply[1024],request[320],proof[320],text[73],hex[65],master_id[17],key_id[17],challenge[33]={0},binding[65]={0},signed_text[89],key[32];
    size_t length=0;uint32_t expires=0,server_time=0;unsigned seen=0;int result=DCON_ENROLL,more,n;
    directory_json_iter_t it;directory_json_span_t f,all;
    if(o->read(o->context,key_name,body,sizeof body)!=1||!key_intact(body,secret,public_key)){result=DCON_KEY_BAD;goto done;}
    hex32(public_key,hex);snprintf(text,sizeof text,"ed25519:%s",hex);
    directory_key_id(public_key,key_id);directory_key_id(o->master_key,master_id);
    n=snprintf(request,sizeof request,"{\"publicKey\":\"%s\"}",text);
    if(o->post(o->context,"challenge",request,(size_t)n,reply,sizeof reply,&length))goto done;
    all=(directory_json_span_t){(const uint8_t *)reply,length};
    if(!directory_json_valid(all.p,all.n)||!directory_json_begin(&it,all,'{'))goto done;
    while((more=directory_json_next(&it,key,&f))>0) {
        unsigned bit=0,good=1;
        if(!strcmp(key,"protocol")){bit=1;good=word_is(f,"1");}
        else if(!strcmp(key,"masterKeyId")){bit=2;good=field_is(f,master_id);}
        else if(!strcmp(key,"keyId")){bit=4;good=field_is(f,key_id);}
        else if(!strcmp(key,"publicKey")){bit=8;good=field_is(f,text);}
        else if(!strcmp(key,"challenge")){bit=16;good=directory_json_text(f,challenge,sizeof challenge)&&strlen(challenge)==32&&directory_json_lower_hex(challenge,32);}
        else if(!strcmp(key,"expires")){bit=32;good=directory_json_uint(f,&expires);}
        else if(!strcmp(key,"serverTime")){bit=64;good=directory_json_uint(f,&server_time);}
        else if(!strcmp(key,"sessionBinding")){bit=128;good=directory_json_text(f,binding,sizeof binding)&&strlen(binding)==64&&directory_json_lower_hex(binding,64);}
        if(!good||!bit||seen&bit)goto done;
        seen|=bit;
    }
    if(more||seen!=255||server_time>UINT32_MAX-60||expires!=server_time+60)goto done;
    /* Only this domain text is ever signed, every line checked above. */
    n=snprintf(proof,sizeof proof,"DCE-Device-Enrollment-v1\n%s\n%s\n%s\n%lu\n%s",master_id,text,challenge,(unsigned long)expires,binding);
    if(n<0||(size_t)n>=sizeof proof)goto done;
    crypto_ed25519_sign(signature,secret,(const uint8_t *)proof,(size_t)n);base64_64(signature,signed_text);
    n=snprintf(request,sizeof request,"{\"publicKey\":\"%s\",\"challenge\":\"%s\",\"signature\":\"%s\"}",text,challenge,signed_text);
    if(n<0||(size_t)n>=sizeof request||o->post(o->context,"register",request,(size_t)n,reply,sizeof reply,&length))goto done;
    all=(directory_json_span_t){(const uint8_t *)reply,length};seen=0;
    if(!directory_json_valid(all.p,all.n)||!directory_json_begin(&it,all,'{'))goto done;
    while((more=directory_json_next(&it,key,&f))>0) {
        if(!strcmp(key,"ok")&&word_is(f,"true"))seen|=1;
        else if(!strcmp(key,"approved")&&word_is(f,"true"))seen|=2;
        else if(!strcmp(key,"publicKey")&&field_is(f,text))seen|=4;
    }
    if(!more&&seen==7)result=DCON_OK;
done:
    WIPE(body);WIPE(secret);return result;
}

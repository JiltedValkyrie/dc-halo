/* Exact upstream OpenCE-Master-v1 canonical request authentication and DCE
 * namespace UDP ownership proof. Ed25519 is unchanged Monocypher RFC8032. */
#include "directory_sign.h"
#include "directory_crypto.h"
#include "monocypher-ed25519.h"
#include "mbedtls/sha256.h"
#include "mbedtls/platform_util.h"
#include <stdio.h>
#include <string.h>
#include "../dce_mem.h"
static void hex(const uint8_t *in,size_t n,char *out) {
    static const char digits[]="0123456789abcdef";
    for(size_t i=0;i<n;i++){out[i*2]=digits[in[i]>>4];out[i*2+1]=digits[in[i]&15];}out[n*2]=0;
}
void directory_key_id(const uint8_t public_key[32],char out[17]) {
    uint8_t digest[32];mbedtls_sha256(public_key,32,digest,0);hex(digest,8,out);
}
void directory_server_id(const char key_id[17],const char instance[17],char out[17]) {
    uint8_t message[32],digest[32];dce_memcpy(message,key_id,16);dce_memcpy(message+16,instance,16);
    mbedtls_sha256(message,sizeof message,digest,0);hex(digest,8,out);
}
static void base64_signature(const uint8_t signature[64],char out[89]) {
    static const char alphabet[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t used=0;
    for(unsigned i=0;i<64;i+=3) {
        unsigned n=64-i,word=(unsigned)signature[i]<<16;
        if(n>1)word|=(unsigned)signature[i+1]<<8;
        if(n>2)word|=signature[i+2];
        out[used++]=alphabet[(word>>18)&63];out[used++]=alphabet[(word>>12)&63];
        out[used++]=n>1?alphabet[(word>>6)&63]:'=';out[used++]=n>2?alphabet[word&63]:'=';
    }
    out[used]=0;
}
int directory_authorization(const uint8_t secret[64],const uint8_t public_key[32],
    const uint8_t master_key[32],const char *method,const char *path,uint32_t utc,
    const uint8_t nonce[16],const uint8_t *body,size_t n,char out[257]) {
    if(!secret||!public_key||!master_key||!method||!path||!nonce||!out||(!body&&n)||n>2048||
       (strcmp(method,"PUT")&&strcmp(method,"DELETE"))||path[0]!='/'||strlen(path)>96||strchr(path,'?'))return 0;
    for(const char *p=path;*p;p++)if((unsigned char)*p<=32||(unsigned char)*p>=127)return 0;
    char key_id[17],master_id[17],nonce_text[33],body_hash[65],canonical[320],signature_text[89];
    uint8_t digest[32],signature[64];
    directory_key_id(public_key,key_id);directory_key_id(master_key,master_id);hex(nonce,16,nonce_text);
    if(mbedtls_sha256(body,n,digest,0))return 0;
    hex(digest,32,body_hash);
    int size=snprintf(canonical,sizeof canonical,"OpenCE-Master-v1\n%s\n%s\n%s\n%lu\n%s\n%s",
        master_id,method,path,(unsigned long)utc,nonce_text,body_hash);
    if(size<0||(size_t)size>=sizeof canonical)return 0;
    crypto_ed25519_sign(signature,secret,(const uint8_t *)canonical,(size_t)size);
    base64_signature(signature,signature_text);
    size=snprintf(out,257,"OpenCE-Ed25519 keyid=%s, ts=%lu, nonce=%s, sig=%s",key_id,(unsigned long)utc,nonce_text,signature_text);
    mbedtls_platform_zeroize(signature,sizeof signature);
    return size>0&&size<257;
}
int directory_proof_reply(const uint8_t challenge[121],const uint8_t ticket[16],
    const uint8_t master_key[32],const uint8_t secret[64],uint8_t ack[121]) {
    static const uint8_t domain[]="DCE-Directory-UDP-v1\n";
    uint8_t digest[32],message[sizeof domain-1+8+57];
    if(!challenge||!ticket||!master_key||!secret||!ack)return 0;
    dce_memset(ack,0,121);
    if(memcmp(challenge,"DCEDIR1\0",8)||challenge[8]!=2||memcmp(challenge+9,ticket,16))return 0;
    mbedtls_sha256(master_key,32,digest,0);
    dce_memcpy(message,domain,sizeof domain-1);dce_memcpy(message+sizeof domain-1,digest,8);
    dce_memcpy(message+sizeof domain-1+8,challenge,57);
    directory_crypto_t crypto;directory_crypto_native(&crypto);
    if(crypto.verify(NULL,master_key,message,sizeof message,challenge+57)!=1)return 0;
    dce_memcpy(ack,challenge,57);ack[8]=3;
    dce_memcpy(message+sizeof domain-1+8,ack,57);
    crypto_ed25519_sign(ack+57,secret,message,sizeof message);return 1;
}

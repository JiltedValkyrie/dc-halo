/* Private OS-seeded VMU state; HKDF-SHA256 (RFC5869) domain separates ratchet
 * state and entropy. No device RAM/timer heuristic and no shared disc secret.
 * Clock trust is EXPLICIT provisioning policy, not inferred from a lower bound.
 * Provisioning records user confirmation that RTC is correct; subsequently
 * require UTC >= provision/last-use and within provisioned trust lifetime.
 * Hostile clock/VMU rollback remains outside this hardware's guarantees. */
#include "directory_seed.h"
#include <string.h>
#include "mbedtls/hkdf.h"
#include "mbedtls/sha256.h"
#include "mbedtls/platform_util.h"
static uint32_t u32(const uint8_t *p) {
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static void put32(uint8_t *p,uint32_t n) {
    for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(8*i));
}
int directory_seed_validate(const uint8_t record[DIRECTORY_SEED_BYTES],uint32_t utc) {
    uint8_t hash[32]={0};int result=DIRECTORY_SEED_BAD;
    if(!record||memcmp(record,"DCERN001",8)||mbedtls_sha256(record,64,hash,0)||
       memcmp(hash,record+64,32)||u32(record+40)==UINT32_MAX)goto done;
    result=u32(record+44)==1&&utc>=u32(record+48)&&utc>=u32(record+52)&&utc<=u32(record+56)?
        DIRECTORY_SEED_OK:DIRECTORY_SEED_CLOCK;
done:mbedtls_platform_zeroize(hash,sizeof hash);return result;
}
int directory_seed_consume(void *context,directory_seed_read_fn read,
    directory_seed_write_fn write,uint32_t utc,uint8_t entropy[64]) {
    uint8_t old[DIRECTORY_SEED_BYTES]={0},next[DIRECTORY_SEED_BYTES]={0},
        check[DIRECTORY_SEED_BYTES]={0},material[96]={0};
    static const uint8_t domain[]="HaloDCE directory VMU ratchet v1";
    int result=DIRECTORY_SEED_MISSING;
    if(!entropy)return DIRECTORY_SEED_BAD;
    memset(entropy,0,64);
    if(!read||!write||!read(context,old))goto done;
    result=DIRECTORY_SEED_BAD;
    /* Flag1 can only be set by explicit --trust-console-clock provisioning.
     * Bounds are misuse detection, not a network-authenticated clock source. */
    result=directory_seed_validate(old,utc);if(result)goto done;
    result=DIRECTORY_SEED_BAD;
    if(mbedtls_hkdf(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),old+40,4,
        old+8,32,domain,sizeof domain-1,material,sizeof material))goto done;
    memcpy(next,old,sizeof next);memcpy(next+8,material,32);
    put32(next+40,u32(old+40)+1);put32(next+52,utc);
    if(mbedtls_sha256(next,64,next+64,0))goto done;
    result=DIRECTORY_SEED_WRITE;
    if(!write(context,next)||!read(context,check)||memcmp(next,check,sizeof next))goto done;
    memcpy(entropy,material+32,64);result=DIRECTORY_SEED_OK;
done:
    mbedtls_platform_zeroize(old,sizeof old);mbedtls_platform_zeroize(next,sizeof next);
    mbedtls_platform_zeroize(check,sizeof check);mbedtls_platform_zeroize(material,sizeof material);
    return result;
}

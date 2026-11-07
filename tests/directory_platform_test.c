/* Real record SHA256/Ed25519; VMU transport/package-parser seams simulated.
 * Public deterministic test seeds only. No private state written anywhere. */
#include "net/directory_setup.h"
#include "net/directory_seed.h"
#include "mbedtls/sha256.h"
#include "monocypher-ed25519.h"
#include <kos.h>
#include <dc/vmu_pkg.h>
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
static maple_device_t cards[2]={{0,1},{1,1}};
static unsigned card=1,locked,reads,writes,free_reads,swap_on_read;
static int free_blocks=200,result[2],bad_package,short_file;
static uint8_t bodies[2][104];
maple_device_t *maple_enum_type(int n,int f){(void)n;(void)f;return card?&cards[card-1]:NULL;}
int mutex_lock_timed(mutex_t *m,unsigned ms){(void)m;(void)ms;assert(!locked);locked=1;return 0;}
int mutex_unlock(mutex_t *m){(void)m;assert(locked);locked=0;return 0;}
int vmufs_read(maple_device_t *dev,const char *name,void **out,int *size) {
    assert(locked&&dev);reads++;unsigned which=!strcmp(name,"HALONETK");assert(which||!strcmp(name,"HALONETR"));
    if(result[which])return result[which];
    *size=short_file?64:512;*out=calloc(1,(size_t)*size);assert(*out);
    if(!short_file){((uint8_t *)*out)[0]=(uint8_t)which;memcpy((uint8_t *)*out+128,bodies[which],which?104:96);}
    if(swap_on_read)card=2;
    return 0;
}
int vmufs_write(maple_device_t *dev,const char *name,const void *p,int n,int flags) {
    (void)dev;(void)name;(void)p;(void)n;(void)flags;writes++;assert(0);return -1;
}
int vmufs_free_blocks(maple_device_t *dev){assert(locked&&dev);free_reads++;return free_blocks;}
int vmu_pkg_parse(void *raw,size_t size,vmu_pkg_t *pkg) {
    assert(size>=128);if(bad_package)return -1;
    pkg->data=(uint8_t *)raw+128;pkg->data_len=((uint8_t *)raw)[0]?104:96;return 0;
}
static void put32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(n>>(8*i));}
static void rehash(unsigned which){assert(!mbedtls_sha256(bodies[which],which?72:64,bodies[which]+(which?72:64),0));}
static void initialize(void) {
    memset(bodies,0,sizeof bodies);memcpy(bodies[0],"DCERN001",8);memset(bodies[0]+8,0x42,32);
    const uint32_t now=(uint32_t)time(NULL);put32(bodies[0]+44,1);put32(bodies[0]+48,now-100);put32(bodies[0]+52,now-50);put32(bodies[0]+56,now+100);rehash(0);
    memcpy(bodies[1],"DCESIGN1",8);memset(bodies[1]+8,0x21,32);
    uint8_t seed[32],secret[64];memcpy(seed,bodies[1]+8,32);crypto_ed25519_key_pair(secret,bodies[1]+40,seed);rehash(1);
    result[0]=result[1]=0;bad_package=short_file=swap_on_read=0;card=1;free_blocks=200;
}
static directory_setup_result_t check(int host,unsigned state) {
    uint8_t before[sizeof bodies];memcpy(before,bodies,sizeof bodies);unsigned prior=writes;
    directory_setup_result_t out;directory_platform_check(host,&out);
    assert(out.state==state&&!locked&&prior==writes&&!memcmp(before,bodies,sizeof bodies));return out;
}
int main(void) {
    initialize();free_blocks=0;unsigned before=free_reads;check(1,DSET_READY);assert(free_reads==before);
    card=0;check(0,DSET_NO_CARD);card=1;
    result[1]=-2;check(0,DSET_READY);free_blocks=1;assert(check(1,DSET_NEEDS_TRANSFER).needed==1);
    free_blocks=0;check(1,DSET_FULL);free_blocks=-1;check(1,DSET_IO);
    initialize();result[0]=-2;result[1]=-2;assert(check(1,DSET_NEEDS_TRANSFER).needed==2);
    initialize();result[0]=-3;check(0,DSET_IO);
    initialize();bad_package=1;check(0,DSET_CORRUPT);
    initialize();short_file=1;check(0,DSET_CORRUPT);
    initialize();bodies[0][8]^=1;check(0,DSET_CORRUPT);
    initialize();put32(bodies[0]+44,0);rehash(0);check(0,DSET_RENEW);
    initialize();put32(bodies[0]+56,(uint32_t)time(NULL)-1);rehash(0);check(0,DSET_RENEW);
    initialize();put32(bodies[0]+48,(uint32_t)time(NULL)+100);rehash(0);check(0,DSET_CLOCK);
    initialize();put32(bodies[0]+40,UINT32_MAX);rehash(0);check(0,DSET_CORRUPT);
    initialize();bodies[1][40]^=1;rehash(1);check(1,DSET_CORRUPT);check(0,DSET_READY);
    initialize();swap_on_read=1;check(1,DSET_CHANGED);
    assert(!writes&&reads>10);puts("directory platform nonconsuming/slot/corruption/identity/clock/full/IO checks PASS");return 0;
}

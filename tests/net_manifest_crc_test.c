/* Nibble net_manifest_crc against the bitwise reference: edge lengths, split calls, optional real admission tree.
 * argv: [root map boot]. Timing is HOST only, not console. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "net_manifest_io.h"
static uint32_t bit_crc(uint32_t crc,const uint8_t *p,size_t n) {
    crc=~crc;
    while(n--) {crc^=*p++;for(unsigned b=0;b<8;b++)crc=(crc>>1)^(0xEDB88320u&(0u-(crc&1u)));}
    return ~crc;
}
static unsigned long calls;
static int counted(void *u){(void)u;calls++;return 1;}
static double crc_bit_s,crc_nib_s;static uint64_t total;
static uint8_t chunk[NET_MANIFEST_CRC_BYTES];
static uint32_t both(const char *path,uint32_t *size) {
    FILE *f=fopen(path,"rb");assert(f);
    uint32_t a=0,b=0;size_t n;*size=0;
    while((n=fread(chunk,1,sizeof chunk,f))) {
        clock_t t=clock();a=bit_crc(a,chunk,n);crc_bit_s+=(double)(clock()-t)/CLOCKS_PER_SEC;
        t=clock();b=net_manifest_crc(b,chunk,(unsigned)n);crc_nib_s+=(double)(clock()-t)/CLOCKS_PER_SEC;
        assert(a==b);*size+=(uint32_t)n;total+=n;
    }
    assert(!fclose(f));return b;
}
static void edges(void) {
    static uint8_t d[5000];uint32_t seed=1;
    static const uint8_t check[]="123456789";
    assert(net_manifest_crc(0,check,9)==0xCBF43926u);
    assert(net_manifest_crc(0,NULL,0)==0&&net_manifest_crc(0x12345678u,NULL,0)==0x12345678u);
    for(int fill=0;fill<3;fill++) {
        for(size_t i=0;i<sizeof d;i++){seed=seed*1664525u+1013904223u;d[i]=fill==0?0:fill==1?0xFF:(uint8_t)(seed>>24);}
        for(unsigned n=0;n<=sizeof d;n+=n<300?1:n<2040?97:n<2060?1:233) {
            assert(net_manifest_crc(0,d,n)==bit_crc(0,d,n));
            assert(net_manifest_crc(0xDEADBEEFu,d,n)==bit_crc(0xDEADBEEFu,d,n));
            const unsigned cut=n/3;
            assert(net_manifest_crc(net_manifest_crc(0,d,cut),d+cut,n-cut)==bit_crc(0,d,n));
        }
    }
}
int main(int argc,char **argv) {
    edges();
    if(argc<3){puts("ok");return 0;}
    char path[512],rel[256];
    snprintf(path,sizeof path,"%s/%s/pvp_manifest.bin",argv[1],argv[2]);
    FILE *f=fopen(path,"rb");assert(f);
    uint8_t h[NET_MANIFEST_HEADER],r[NET_MANIFEST_RECORD];assert(fread(h,1,sizeof h,f)==sizeof h);
    unsigned files=0;
    while(fread(r,1,sizeof r,f)==sizeof r) {
        uint32_t size;snprintf(rel,sizeof rel,"%s",(const char *)r);snprintf(path,sizeof path,"%s/%s",argv[1],rel);
        const uint32_t crc=both(path,&size);
        assert(size==net_get32(r+128)&&crc==net_get32(r+132));files++;
    }
    assert(!fclose(f));
    if(argc>3){uint32_t size;(void)both(argv[3],&size);}
    uint32_t map_crc=0;
    clock_t t=clock();
    assert(net_manifest_verify(argv[1],argv[2],&map_crc,counted,NULL)==NET_DATA_OK);
    const double verify_s=(double)(clock()-t)/CLOCKS_PER_SEC;
    assert(map_crc==net_get32(h+8));
    printf("ok files=%u bytes=%llu verify_calls=%lu bit_s=%.3f nib_s=%.3f ratio=%.2f verify_s=%.3f\n",files,(unsigned long long)total,calls,crc_bit_s,crc_nib_s,crc_bit_s/crc_nib_s,verify_s);
    return 0;
}

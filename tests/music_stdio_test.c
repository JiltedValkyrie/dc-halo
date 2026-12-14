/* Exercise the production audio.c open helper plus production musicstream.c.
 * Observe FILE setup order and caller read geometry, not host libc internals.
 */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32   /* the Windows CRT (mingw host tests) has no aligned_alloc: its own aligned pair */
#include <malloc.h>
#define ring_alloc(n) _aligned_malloc((n), 32)
#define ring_free(p) _aligned_free(p)
#else
#define ring_alloc(n) aligned_alloc(32, (n))
#define ring_free(p) free(p)
#endif
#include "musicstream.h"
#include "io_prof.h"
static FILE *opened;
static int configured, configure_fail, open_fail, closes, reads;
static size_t large_reads;
static uint8_t *ring;
static FILE *observe_open(const char *path,const char *mode) {
    configured=0;
    return opened=open_fail?NULL:fopen(path,mode);
}
static int observe_setvbuf(FILE *f,char *buf,int mode,size_t size) {
    assert(f==opened && !configured && !buf && mode==_IONBF && !size);
    if(configure_fail)return -1;
    int result=setvbuf(f,buf,mode,size);
    if(!result)configured=1;
    return result;
}
static int observe_close(FILE *f) {assert(f==opened);closes++;return fclose(f);}
#define fopen observe_open
#define setvbuf observe_setvbuf
#define fclose observe_close
#include "asset_open.h"   /* sh4der_asset_fopen (audio.c music_fopen calls it): its fopen is observe_open too */
#include "music_fopen.inc"
#undef fopen
#undef setvbuf
#undef fclose
static size_t observe_read(void *p,size_t size,size_t count,FILE *f) {
    assert(f==opened && configured);reads++;
    if(size*count==MUSIC_SLOT_BYTES) {
        assert(!((uintptr_t)p&31));
        assert((uint8_t *)p>=ring && (uint8_t *)p+count<=ring+MUSIC_RING_BYTES);
        assert(ftell(f)%DCM_SECTOR==0);large_reads++;
    }
    return fread(p,size,count,f);
}
#define fread observe_read
#include "musicstream.c"
#undef fread
static void put32(uint8_t *p,uint32_t n) {for(int i=0;i<4;i++)p[i]=(uint8_t)(n>>(8*i));}
static void fixture(const char *path,int version) {
    uint8_t head[2048]={0},block[1024];size_t h=version==2?2048:16;
    memcpy(head,version==2?"DCM2":"DCM1",4);put32(head+4,44100);put32(head+8,64);
    put32(head+12,5*MUSIC_SLOT_BYTES);put32(head+16,2048);
    FILE *f=fopen(path,"wb");assert(f);assert(fwrite(head,1,h,f)==h);
    for(unsigned i=0;i<sizeof(block);i++)block[i]=(uint8_t)i;
    for(unsigned i=0;i<5*MUSIC_SLOT_BYTES/sizeof(block);i++)assert(fwrite(block,1,sizeof(block),f)==sizeof(block));
    assert(!fclose(f));
}
int main(int argc,char **argv) {
    assert(argc==2);ring=ring_alloc(MUSIC_RING_BYTES);assert(ring);
    open_fail=1;assert(!music_fopen(argv[1],"rb"));assert(!configured&&!closes);
    open_fail=0;fixture(argv[1],2);configure_fail=1;
    assert(!music_fopen(argv[1],"rb"));assert(closes==1&&!configured);
    configure_fail=0;
    for(int version=1;version<=2;version++) {
        music_t track;music_stats_t stats={0};uint8_t pcm[4096];fixture(argv[1],version);large_reads=0;
        assert(music_open(&track,music_fopen(argv[1],"rb"),ring,&stats)==DCM_OK);
        assert(track.info.version==(uint32_t)version);
        assert(!music_prefill(&track));
#if MUSIC_READAHEAD
        if(version==2)assert(large_reads==MUSIC_SLOTS);
#else
        assert(!large_reads);
#endif
        assert(music_read(&track,pcm,sizeof(pcm))==sizeof(pcm));
        for(unsigned i=0;i<sizeof(pcm);i++)assert(pcm[i]==(uint8_t)i);
        music_close(&track);
    }
    assert(reads>0);ring_free(ring);puts("music stdio ok");return 0;
}

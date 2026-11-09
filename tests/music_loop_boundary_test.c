/* Loop-boundary I/O of production musicstream.c under the KOS fs_iso9660 iso_read rule (2.3.0 d81aa3f):
 * a read starting off a sector, or into a buffer not 32-byte aligned, falls to one single-sector CD read per sector.
 * A multi-sector read needs both aligned. Model counts commands; console/Flycast time is not modelled here. */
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
static unsigned single_reads,multi_reads,worst_singles;
static size_t model_read(void *p,size_t size,size_t count,FILE *f) {
    long at=ftell(f);size_t left=size*count,one=0;uintptr_t dst=(uintptr_t)p;
    while(left) {
        const size_t thissect=2048u-(size_t)at%2048u;
        if(thissect==2048u&&left>=2048u&&!(dst&31u)) {
            const size_t whole=left/2048u*2048u;
            multi_reads++;at+=(long)whole;dst+=whole;left-=whole;
        } else {
            const size_t step=left<thissect?left:thissect;
            single_reads++;one++;at+=(long)step;dst+=step;left-=step;
        }
    }
    if(one>worst_singles)worst_singles=one;
    return fread(p,size,count,f);
}
#define fread model_read
#include "musicstream.c"
#undef fread
#define BIG (5u*MUSIC_SLOT_BYTES+4096u)
static uint8_t *ring;
static uint8_t pcm_at(uint32_t i){return (uint8_t)(i*2654435761u>>24);}
static void put32(uint8_t *p,uint32_t n){for(int i=0;i<4;i++)p[i]=(uint8_t)(n>>(8*i));}
static void fixture(const char *path,int version,uint32_t loop,uint32_t payload) {
    uint8_t head[2048]={0};const size_t h=version==2?2048:16;
    memcpy(head,version==2?"DCM2":"DCM1",4);put32(head+4,44100);put32(head+8,loop);put32(head+12,payload);put32(head+16,2048);
    FILE *f=fopen(path,"wb");assert(f);assert(fwrite(head,1,h,f)==h);
    for(uint32_t i=0;i<payload;i++)assert(fputc(pcm_at(i),f)!=EOF);
    assert(!fclose(f));
}
static void open_track(music_t *m,music_stats_t *s,const char *path) {
    FILE *f=fopen(path,"rb");assert(f);assert(!setvbuf(f,NULL,_IONBF,0));
    memset(s,0,sizeof(*s));assert(music_open(m,f,ring,s)==DCM_OK);
}
/* Consume in AICA-sized fills, top up as pump does, check every byte against the looped stream. */
static void play_and_check(music_t *m,uint32_t from,uint32_t loop,uint32_t payload,uint32_t total) {
    static uint8_t out[8192];uint32_t src=from;
    for(uint32_t done=0;done<total;done+=sizeof(out)) {
        assert(music_read(m,out,sizeof(out))==sizeof(out));
        for(size_t i=0;i<sizeof(out);i++) {
            if(src>=payload)src=loop;
            assert(out[i]==pcm_at(src));src++;
        }
        (void)music_topup(m,1,1);
        assert(!m->failed);
    }
}
static void reset_model(void){single_reads=multi_reads=worst_singles=0;}
static void loop_case(const char *path,int version,uint32_t loop,unsigned max_singles) {
    music_t m;music_stats_t s;fixture(path,version,loop,BIG);open_track(&m,&s,path);
    reset_model();assert(!music_prefill(&m));
    play_and_check(&m,0,loop,BIG,3u*BIG);
    assert(worst_singles<=max_singles);
    music_close(&m);
}
int main(int argc,char **argv) {
    assert(argc==2);char path[1024];snprintf(path,sizeof path,"%s/loop.dcm",argv[1]);
    ring=ring_alloc(MUSIC_RING_BYTES);assert(ring);
    /* title geometry: music.dat loop abs%2048 1144, head 904 not 32-byte multiple */
    loop_case(path,2,1144u+64u*2048u,1u);
    loop_case(path,2,2044u,1u);     /* 4-byte head */
    loop_case(path,2,64u,1u);       /* off sector, 32-aligned */
    loop_case(path,2,4096u,0u);     /* on sector: no single reads at all */
    loop_case(path,2,0u,0u);
    loop_case(path,1,0u,1u);        /* DCM1: header 16, every open and restart off sector */
    loop_case(path,1,1144u,1u);
    /* loop point in the last sector: head reaches payload end, then wraps */
    loop_case(path,2,BIG-1024u,1u);
    {   /* off-sector restart uses a short slot, next slot is ring-aligned multi-sector */
        music_t m;music_stats_t s;fixture(path,2,1144u,BIG);open_track(&m,&s,path);
        music_seek(&m,1144u);reset_model();
        assert(!music_prefill(&m));
        assert(m.slot_len[0]==904u&&m.slot_len[1]==MUSIC_SLOT_BYTES);
        assert(single_reads==1u&&multi_reads==3u);
        assert(s.unaligned_reads==1u);
        play_and_check(&m,1144u,1144u,BIG,2u*MUSIC_SLOT_BYTES);
        music_close(&m);
    }
    {   /* once: no restart, tail then silence, no off-sector read */
        music_t m;music_stats_t s;fixture(path,2,1144u,3u*MUSIC_SLOT_BYTES);open_track(&m,&s,path);m.once=1;
        reset_model();assert(!music_prefill(&m)||m.src==3u*MUSIC_SLOT_BYTES);
        static uint8_t out[8192];uint32_t src=0;
        for(uint32_t done=0;done<4u*MUSIC_SLOT_BYTES;done+=sizeof(out)) {
            assert(music_read(&m,out,sizeof(out))==sizeof(out));
            for(size_t i=0;i<sizeof(out);i++,src++) assert(out[i]==(src<3u*MUSIC_SLOT_BYTES?pcm_at(src):0));
            assert(!m.failed);
        }
        assert(!single_reads);
        music_close(&m);
    }
    {   /* file ends on an unaligned byte: final slot stops at payload end */
        const uint32_t payload=2u*MUSIC_SLOT_BYTES+1000u;
        music_t m;music_stats_t s;fixture(path,2,0u,payload);open_track(&m,&s,path);
        reset_model();assert(!music_prefill(&m));
        assert(m.slot_len[2]==1000u);
        play_and_check(&m,0,0,payload,3u*payload);
        music_close(&m);
    }
    {   /* paused once track resumes inside the last ring: prefill is not a failure, then tail and silence */
        const uint32_t payload=3u*MUSIC_SLOT_BYTES,at=payload-5000u;
        music_t m;music_stats_t s;fixture(path,2,0u,payload);open_track(&m,&s,path);m.once=1;
        music_seek(&m,at);assert(!music_prefill(&m));assert(!m.failed);
        static uint8_t out[8192];
        assert(music_read(&m,out,sizeof(out))==sizeof(out));
        for(uint32_t i=0;i<sizeof(out);i++)assert(out[i]==(i<5000u?pcm_at(at+i):0));
        music_seek(&m,payload);assert(!music_prefill(&m));   /* exactly at the end */
        assert(music_read(&m,out,sizeof(out))==sizeof(out));assert(!m.failed);
        music_close(&m);
    }
    ring_free(ring);puts("ok");return 0;
}

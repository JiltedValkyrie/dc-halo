/* Synthetic wire/state checks plus optional independently native-encoded records. */
#include "net/copyleft/opence_clock.h"
#include <stdio.h>
#include <string.h>
static unsigned checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("FAIL %d %s\n",__LINE__,#x); } } while (0)
static void put32(uint8_t *p,uint32_t v) {
    p[0]=(uint8_t)(v>>24); p[1]=(uint8_t)(v>>16); p[2]=(uint8_t)(v>>8); p[3]=(uint8_t)v;
}
static size_t frame(uint8_t *p,unsigned count) {
    size_t n=17+30*count; memset(p,0x95,n);
    unsigned h=(unsigned)(n<<4)|12; p[0]=(uint8_t)(h>>8); p[1]=(uint8_t)h;
    p[2]=1; put32(p+3,0xfedcba98); put32(p+7,0x81234567);
    put32(p+11,0x12345678); p[15]=(uint8_t)count; p[n-1]=20; return n;
}
int main(int argc,char **argv) {
    uint8_t p[4096],copy[4096];
    opence_clock_update_t v={0},before;
    CHECK(sizeof(opence_clock_t)==8 && sizeof(opence_clock_update_t)==16);
    for(unsigned c=0;c<=128;c++) {
        size_t n=frame(p,c); CHECK(opence_clock_decode(&v,p,n));
        CHECK(v.update_number==0xfedcba98 && v.random_seed==(-2147483647-1)+0x1234567 &&
              v.game_time==0x12345678 && v.action_count==c);
        before=v;
        for(size_t cut=0;cut<n;cut++) CHECK(!opence_clock_decode(&v,p,cut));
        CHECK(!memcmp(&v,&before,sizeof v));
        memcpy(copy,p,n); copy[n]=0; CHECK(!opence_clock_decode(&v,copy,n+1));
    }
    size_t n=frame(p,0);
    for(unsigned bits=0;bits<16;bits++) if(bits!=12) {
        p[1]=(uint8_t)((p[1]&0xf0)|bits); CHECK(!opence_clock_decode(&v,p,n));
    }
    frame(p,0); p[2]=0; CHECK(!opence_clock_decode(&v,p,n));
    p[2]=2; CHECK(!opence_clock_decode(&v,p,n));
    frame(p,0); p[n-1]=19; CHECK(!opence_clock_decode(&v,p,n));
    frame(p,128); p[15]=129; CHECK(!opence_clock_decode(&v,p,3857));
    CHECK(!opence_clock_decode(NULL,p,3857) && !opence_clock_decode(&v,NULL,17));
    frame(p,0);put32(p+7,0xffffffff);put32(p+11,0x80000000);
    CHECK(opence_clock_decode(&v,p,17) && v.random_seed==-1 && v.game_time==INT32_MIN);
    /* Misaligned complete frame must remain safe. */
    memcpy(copy+1,p,17); CHECK(opence_clock_decode(&v,copy+1,17));

    opence_clock_t s, saved; uint32_t target=0xdeadbeef;
    opence_clock_reset(&s); saved=s;
    CHECK(opence_clock_held(&s) && opence_clock_held(NULL));
    CHECK(opence_clock_observe(&s,0,&v,&target)==OPENCE_CLOCK_HOLD && !memcmp(&saved,&s,sizeof s));
    opence_clock_start(&s); CHECK(opence_clock_held(&s));
    v.update_number=UINT32_MAX; v.game_time=-1;
    CHECK(opence_clock_observe(&s,100,&v,&target)==OPENCE_CLOCK_HOLD && s.next_update_number==0 && s.pending);
    v.game_time=0x40000000;v.update_number=5;
    CHECK(opence_clock_observe(&s,100,&v,&target)==OPENCE_CLOCK_HOLD && s.next_update_number==6);
    v.game_time=101;
    CHECK(opence_clock_observe(&s,100,&v,&target)==OPENCE_CLOCK_CORRECT && target==101 && !s.pending);
    CHECK(!opence_clock_held(&s));
    target=0xdeadbeef; v.game_time=130; v.update_number=1;
    CHECK(opence_clock_observe(&s,100,&v,&target)==OPENCE_CLOCK_UNCHANGED && s.next_update_number==2);
    CHECK(target==0xdeadbeef);
    v.game_time=131;
    CHECK(opence_clock_observe(&s,100,&v,&target)==OPENCE_CLOCK_CORRECT && target==131);
    v.game_time=50;
    CHECK(opence_clock_observe(&s,100,&v,&target)==OPENCE_CLOCK_UNCHANGED && !opence_clock_held(&s));
    v.game_time=-1;
    CHECK(opence_clock_observe(&s,100,&v,&target)==OPENCE_CLOCK_UNCHANGED);
    for(unsigned host=0;host<=101;host+=host==0?100:1) {
        opence_clock_start(&s);v.game_time=(int32_t)host;
        CHECK(opence_clock_observe(&s,100,&v,&target)==(host>100?OPENCE_CLOCK_CORRECT:OPENCE_CLOCK_UNCHANGED));
        CHECK(!s.pending);
    }
    saved=s;
    CHECK(opence_clock_observe(NULL,0,&v,&target)==OPENCE_CLOCK_HOLD);
    CHECK(opence_clock_observe(&s,0,NULL,&target)==OPENCE_CLOCK_HOLD && !memcmp(&s,&saved,sizeof s));
    CHECK(opence_clock_observe(&s,0,&v,NULL)==OPENCE_CLOCK_HOLD && !memcmp(&s,&saved,sizeof s));
    v.game_time=OPENCE_CLOCK_MAX_TIME;
    CHECK(opence_clock_observe(&s,UINT32_MAX,&v,&target)==OPENCE_CLOCK_UNCHANGED);
    opence_clock_reset(&s); CHECK(opence_clock_held(&s) && !s.next_update_number);
    if(argc==2) {
        FILE *f=fopen(argv[1],"rb"); CHECK(f!=NULL);
        if(f) {
            for(unsigned count=0;count<=128;count++) {
                unsigned lo=(unsigned)fgetc(f),hi=(unsigned)fgetc(f); n=lo|(hi<<8);
                CHECK(n==17+30*count && n<=sizeof p);
                if(n>sizeof p) break;
                CHECK(fread(p,1,n,f)==n && opence_clock_decode(&v,p,n));
                CHECK(v.update_number==0xfedcba98 && v.random_seed==(-2147483647-1)+0x1234567 &&
                      v.game_time==0x12345678 && v.action_count==count);
            }
            CHECK(fgetc(f)==EOF); fclose(f);
        }
    }
    printf("opence_clock: %u failures / %u checks\n",failures,checks);
    return failures?1:0;
}

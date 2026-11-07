#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "grenade_throw.h"
#define CHECK(c) do { if (!(c)) { printf("FAIL %d: %s\n",__LINE__,#c);exit(1); } } while (0)
int main(void) {
    _Static_assert(sizeof(gthrow_t)==8 && offsetof(gthrow_t,start)==4,"reuse throw padding");
    gthrow_t t={0};
    CHECK(!gthrow_begin_online(&t,0,1,38) && !gthrow_begin_online(&t,0,8,8));
    CHECK(!gthrow_begin_online(&t,0,256,300) && !gthrow_begin_online(&t,0,8,65536));
    for(unsigned variant=0;variant<2;variant++) {
        const unsigned key=variant?6:8,frames=variant?24:38,start=variant?0xfffffff0u:100;
        CHECK(gthrow_begin_online(&t,start,(int)key,(int)frames));
        CHECK(gthrow_release_tick(&t)==start+key-1);
        int releases=0;
        for(unsigned elapsed=0;elapsed<=frames+5;elapsed++) {
            const int event=gthrow_step_online(&t,start+elapsed,1);
            if(event==GTHROW_EV_RELEASE) { releases++;CHECK(elapsed==key-1); }
            CHECK(gthrow_busy(&t)==(elapsed<frames));
            CHECK(!gthrow_begin_online(&t,start+elapsed,(int)key,(int)frames));
        }
        CHECK(releases==1 && t.state==GTHROW_WAIT_RELEASE);
        CHECK(gthrow_step_online(&t,start+frames+6,0)==GTHROW_EV_NONE && t.state==GTHROW_IDLE);
    }
    CHECK(gthrow_begin_online(&t,10,6,24));
    CHECK(gthrow_step_online(&t,100,0)==GTHROW_EV_RELEASE && !gthrow_busy(&t));
    CHECK(gthrow_step_online(&t,100,0)==GTHROW_EV_NONE);
    CHECK(gthrow_interrupt(&t,100)<0);
    CHECK(gthrow_begin_online(&t,200,6,24));
    CHECK(gthrow_interrupt(&t,201)<0);
    CHECK(gthrow_begin_online(&t,200,6,24));
    float power=gthrow_interrupt(&t,204);
    CHECK(power>2.0f/7.0f-1e-5f && power<2.0f/7.0f+1e-5f);
    CHECK(gthrow_begin_online(&t,300,6,24));
    CHECK(gthrow_step_online(&t,305,0)==GTHROW_EV_RELEASE);
    CHECK(gthrow_interrupt(&t,306)<0 && !gthrow_busy(&t));
    CHECK(gthrow_begin(&t,400)); /* old offline path still ends at key 8 */
    CHECK(gthrow_step(&t,407)==GTHROW_EV_RELEASE && !gthrow_busy(&t));
    puts("mp_grenade_test: ok");
    return 0;
}

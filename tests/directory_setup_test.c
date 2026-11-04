#include "net/directory_setup.h"
#include <kos.h>
#include <assert.h>
#include <stdio.h>
static kthread_t thread;
static unsigned running,joins,checks,hosting,expected=DSET_READY;
static uintptr_t device=1;
kthread_t *thd_create_ex(const kthread_attr_t *a,void *(*run)(void *),void *arg) {
    assert(!running&&a->stack_size==16384&&!a->create_detached);
    thread=(kthread_t){run,arg,0};running=1;return &thread;
}
int thd_join(kthread_t *t,void **ret){(void)ret;assert(t==&thread&&running&&t->done);running=0;joins++;return 0;}
uintptr_t directory_platform_device(void){return device;}
void directory_platform_check(int host,directory_setup_result_t *out) {
    checks++;hosting=(unsigned)host;*out=(directory_setup_result_t){.state=(uint8_t)expected,.port=1,.unit=1,.device=device};
}
static void finish(void){assert(running&&!thread.done);thread.run(thread.argument);thread.done=1;}
int main(void) {
    uint32_t first=directory_setup_begin(0);directory_setup_poll();assert(running&&!directory_setup_drained());
    uint32_t second=directory_setup_begin(1);assert(second==first+1);
    finish();directory_setup_poll();assert(running&&directory_setup_view()->state==DSET_CHECKING&&!checks);
    finish();directory_setup_poll();assert(hosting&&checks==1&&directory_setup_drained());
    assert(directory_setup_view()->state==DSET_READY&&directory_setup_view()->generation==second);
    directory_setup_begin(0);directory_setup_poll();finish();device=2;directory_setup_poll();
    assert(directory_setup_view()->state==DSET_CHANGED&&directory_setup_device_changed());
    directory_setup_begin(0);directory_setup_poll();finish();directory_setup_cancel();directory_setup_poll();
    assert(directory_setup_view()->state==DSET_CANCELLED&&directory_setup_drained());
    const unsigned before=checks;directory_setup_begin(1);directory_setup_cancel();directory_setup_poll();
    assert(!running&&checks==before&&directory_setup_drained());
    expected=DSET_NO_CARD;device=0;directory_setup_begin(0);directory_setup_poll();finish();directory_setup_poll();
    assert(directory_setup_view()->state==DSET_NO_CARD&&!directory_setup_device_changed());
    device=3;assert(directory_setup_device_changed());
    expected=DSET_READY;directory_setup_begin(0);directory_setup_poll();finish();directory_setup_poll();
    assert(directory_setup_view()->state==DSET_READY&&!hosting&&directory_setup_view()->port==1);
    assert(joins==6);puts("directory setup generation/cancel/device/host/read-only checks PASS");return 0;
}

/* Bounded asynchronous VMU inspection; cancellation drains before reuse.
 * KOS worker never retains a menu pointer or consumes private RNG state. */
#include "directory_setup.h"
#include <kos.h>
#include <string.h>
#include "../dce_mem.h"
static directory_setup_view_t view;
static struct {
    kthread_t *thread;
    directory_setup_result_t result;
    uint32_t generation;
    volatile uint8_t done,cancel;
    uint8_t hosting,wanted,requested_host;
} job;
static void *check_worker(void *unused) {
    (void)unused;
    if(!job.cancel)directory_platform_check(job.hosting,&job.result);
    __sync_synchronize();job.done=1;return NULL;
}
uint32_t directory_setup_begin(int hosting) {
    if(view.generation==UINT32_MAX)return 0;
    ++view.generation;view.state=DSET_CHECKING;view.needed=0;view.revision++;
    job.requested_host=(uint8_t)(hosting!=0);job.wanted=1;
    if(job.thread)job.cancel=1;
    return view.generation;
}
void directory_setup_cancel(void) {
    job.wanted=0;if(job.thread)job.cancel=1;
    view.state=DSET_CANCELLED;view.why=DWHY_NONE;view.revision++;
}
void directory_setup_why_clear(void) {if(view.why){view.why=DWHY_NONE;view.revision++;}}
void directory_setup_poll(void) {
    if(job.thread&&job.done) {
        __sync_synchronize();thd_join(job.thread,NULL);job.thread=NULL;
        if(!job.cancel&&job.wanted&&job.generation==view.generation) {
            view.state=job.result.device==directory_platform_device()?job.result.state:DSET_CHANGED;
            view.port=job.result.port;view.unit=job.result.unit;view.needed=job.result.needed;view.until=job.result.until;
            view.revision++;job.wanted=0;
        }
    }
    if(job.thread||!job.wanted)return;
    dce_memset(&job.result,0,sizeof job.result);job.cancel=job.done=0;job.generation=view.generation;job.hosting=job.requested_host;
    job.result.device=directory_platform_device(); /* failed thread allocation is not a hotplug */
    const kthread_attr_t attr={.create_detached=false,.stack_size=16*1024,.prio=PRIO_DEFAULT+1,.label="online-vmu-check"};
    job.thread=thd_create_ex(&attr,check_worker,NULL);
    if(!job.thread){job.wanted=0;view.state=DSET_IO;view.revision++;}
}
int directory_setup_drained(void) {return !job.thread&&!job.wanted;}
int directory_setup_device_changed(void) {return job.result.device!=directory_platform_device();}
const directory_setup_view_t *directory_setup_view(void) {return &view;}
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
void directory_setup_present(uint8_t state,uint8_t needed) {
    if(view.state!=state||view.needed!=needed){view.state=state;view.needed=needed;view.revision++;}
}
void directory_setup_fail(uint8_t state,uint8_t why) {
    directory_setup_present(state,0);
    if(view.why!=why){view.why=why;view.revision++;}
}
#endif

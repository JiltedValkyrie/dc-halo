/* Actual production serialized worker using real host threads. This does not
 * establish KOS scheduling, GD-ROM latency, modem responsiveness or gameplay. */
#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#include <time.h>
#endif
#include <kos/thread.h>
#include "mp_data.h"
#include "map_mp.h"
struct test_thread {
#ifdef _WIN32
    HANDLE handle;
#else
    pthread_t handle;
#endif
    void *(*fn)(void *); void *arg, *result;
};
static const char *root;
static int failures, live_threads, joins, fail_create;
static atomic_int allowed, park, sleeping;
static atomic_uint fake_clock;
static atomic_uint sleep_calls;
static unsigned reference_calls;
int cdrom_get_status(int *status, int *disc_type) { *status=0; *disc_type=0; return 0; }
uint64_t timer_ms_gettime64(void) { return atomic_fetch_add(&fake_clock,1000000u); }
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n",__LINE__,#c); } } while (0)
const char *mp_data_test_root(void) { return root; }
static void pause_ms(unsigned ms) {
#ifdef _WIN32
    Sleep(ms);
#else
    struct timespec time={ms/1000,(long)(ms%1000)*1000000}; nanosleep(&time,NULL);
#endif
}
#ifdef _WIN32
static DWORD WINAPI entry(void *arg) {
#else
static void *entry(void *arg) {
#endif
    kthread_t *thread=arg;
    while (!atomic_load(&allowed)) pause_ms(1);
    thread->result=thread->fn(thread->arg);
    return 0;
}
kthread_t *thd_create_ex(const kthread_attr_t *attr, void *(*fn)(void *), void *arg) {
    CHECK(!attr->create_detached && attr->stack_size==16*1024 && attr->prio==PRIO_DEFAULT+1);
    CHECK(live_threads==0);
    if (fail_create) return NULL;
    kthread_t *thread=calloc(1,sizeof *thread); if (!thread) return NULL;
    thread->fn=fn; thread->arg=arg;
#ifdef _WIN32
    thread->handle=CreateThread(NULL,0,entry,thread,0,NULL);
    if (!thread->handle) { free(thread); return NULL; }
#else
    if (pthread_create(&thread->handle,NULL,entry,thread)) { free(thread); return NULL; }
#endif
    live_threads++; return thread;
}
int thd_join(kthread_t *thread, void **result) {
#ifdef _WIN32
    CHECK(WaitForSingleObject(thread->handle,5000)==WAIT_OBJECT_0);
    CloseHandle(thread->handle);
#else
    CHECK(pthread_join(thread->handle,NULL)==0);
#endif
    if (result) *result=thread->result;
    free(thread); live_threads--; joins++; return 0;
}
void thd_sleep(unsigned ms) {
    CHECK(ms==1); atomic_fetch_add(&sleep_calls,1);
    atomic_store(&sleeping,1);
    while (atomic_load(&park)) pause_ms(1);
    pause_ms(ms);
}
static int count_continue(void *user) { (void)user; reference_calls++; return 1; }
static int finish_native(int *error) {
    for (unsigned i=0;i<5000;++i) { int st=mp_data_poll_native(error); if (st) return st; pause_ms(1); }
    CHECK(0); return 0;
}
static int finish_dc(mp_data_result_t *out) {
    for (unsigned i=0;i<5000;++i) { int st=mp_data_poll(out); if (st) return st; pause_ms(1); }
    CHECK(0); return 0;
}
const char *halo_version_long(void) { return "test"; }
int main(int argc, char **argv) {
    if (argc!=2) return 99;
    root=argv[1]; opence_verified_content_t native; mp_data_result_t dc; int error=99;
    CHECK(opence_content_verify(root,"bloodgulch",&native,count_continue,NULL)==0);
    CHECK(reference_calls>=32); /* native fixture exercises voluntary sleep */
    CHECK(mp_data_begin_native(-1,&native)==-1 && mp_data_begin_native(13,&native)==-1);
    CHECK(mp_data_begin_native(13,&native)==-1 && mp_data_begin_native(MAP_MP_DEFAULT,NULL)==-1);
    fail_create=1; CHECK(mp_data_begin_native(MAP_MP_DEFAULT,&native)==-1); fail_create=0;
    CHECK(live_threads==0 && joins==0);
    for (unsigned i=0;i<3;++i) {
        atomic_store(&sleep_calls,0);
        atomic_store(&allowed,0);
        CHECK(mp_data_begin_native(MAP_MP_DEFAULT,&native)==0);
        CHECK(mp_data_begin(MAP_MP_DEFAULT)==-1 && mp_data_begin_native(MAP_MP_DEFAULT,&native)==-1);
        CHECK(mp_data_poll(&dc)==-1 && mp_data_poll_native(&error)==0 && live_threads==1);
        atomic_store(&allowed,1);
        CHECK(finish_native(&error)==1 && error==0 && native.view.tags==3 && native.manifest_crc);
        /* Yields by elapsed time now: at least one on this long fixture, at most one per call. */
        CHECK(atomic_load(&sleep_calls)>=1 && atomic_load(&sleep_calls)<=reference_calls);
        CHECK(live_threads==0 && mp_data_poll_native(&error)==-1);
    }
    atomic_store(&allowed,0);
    CHECK(mp_data_begin_native(MAP_MP_DEFAULT,&native)==0);
    mp_data_cancel();
    CHECK(mp_data_begin(-1)==-1 && live_threads==1); /* not reaped merely by cancel */
    atomic_store(&allowed,1);
    CHECK(finish_native(&error)==-1 && error==NET_DATA_CANCEL && !native.view.tags && live_threads==0);
    atomic_store(&allowed,0);
    CHECK(mp_data_begin(-1)==0);
    CHECK(mp_data_poll_native(&error)==-1 && live_threads==0);   /* a DC request has no thread */
    atomic_store(&allowed,1); CHECK(finish_dc(&dc)==1 && dc.build && !dc.error);
    CHECK(mp_data_begin(MAP_MP_DEFAULT)==0 && finish_dc(&dc)==1 && dc.map_crc);
    atomic_store(&sleeping,0); atomic_store(&park,1);
    CHECK(mp_data_begin_native(MAP_MP_DEFAULT,&native)==0);
    unsigned waited=0;
    while (!atomic_load(&sleeping) && waited++<5000) pause_ms(1);
    CHECK(atomic_load(&sleeping) && mp_data_poll_native(&error)==0);
    mp_data_cancel(); atomic_store(&park,0);
    CHECK(finish_native(&error)==-1 && error==NET_DATA_CANCEL && !native.view.tags && live_threads==0);
    CHECK(mp_data_begin_native(MAP_MP_DEFAULT,&native)==0 && finish_native(&error)==1);
    CHECK(joins==6 && live_threads==0); /* native jobs only: DC requests have no thread */
    printf("opence_content_worker: %d failures; joins=%d output=%zu\n",failures,joins,sizeof native);
    return failures!=0;
}

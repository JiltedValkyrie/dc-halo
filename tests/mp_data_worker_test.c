/* Real production worker and map table over synthetic files and Windows threads.
 * Tests lifecycle/wiring; KOS scheduling/ABI and hardware I/O remain separate. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <kos/thread.h>
#include "mp_data.h"
struct test_thread { HANDLE handle; void *(*fn)(void *); void *arg, *result; };
static const char *root;
static int failures, live_threads, fail_create;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
const char *mp_data_test_root(void) { return root; }
static DWORD WINAPI entry(void *arg) {
    kthread_t *thread = (kthread_t *)arg;
    thread->result = thread->fn(thread->arg);
    return 0;
}
kthread_t *thd_create_ex(const kthread_attr_t *attr, void *(*fn)(void *), void *arg) {
    CHECK(!attr->create_detached && attr->stack_size == 16 * 1024 && attr->prio == PRIO_DEFAULT + 1);
    if (fail_create) return NULL;
    kthread_t *thread = (kthread_t *)calloc(1, sizeof *thread);
    if (!thread) return NULL;
    thread->fn = fn; thread->arg = arg;
    thread->handle = CreateThread(NULL, 0, entry, thread, 0, NULL);
    if (!thread->handle) { free(thread); return NULL; }
    live_threads++;
    return thread;
}
int thd_join(kthread_t *thread, void **result) {
    CHECK(WaitForSingleObject(thread->handle, 5000) == WAIT_OBJECT_0);
    if (result) *result = thread->result;
    CloseHandle(thread->handle); free(thread); live_threads--;
    return 0;
}
void thd_sleep(unsigned ms) { Sleep(ms); }
static int finish(mp_data_result_t *out) {
    for (unsigned i = 0; i < 5000; i++) {
        int state = mp_data_poll(out);
        if (state) return state;
        Sleep(1);
    }
    CHECK(0); return 0;
}
int main(int argc, char **argv) {
    if (argc != 2) return 99;
    root = argv[1];
    mp_data_result_t result;
    CHECK(mp_data_begin(-2) == -1 && mp_data_begin(13) == -1);
    fail_create = 1; CHECK(mp_data_begin(0) == -1); fail_create = 0;
    uint32_t build = 0, map_crc = 0;
    for (int i = 0; i < 3; i++) {
        CHECK(mp_data_begin(0) == 0); /* real map_mp table stores a relative folder */
        CHECK(mp_data_begin(0) == -1);
        CHECK(finish(&result) == 1 && result.error == 0 && live_threads == 0);
        if (i) CHECK(build == result.build && map_crc == result.map_crc);
        build = result.build; map_crc = result.map_crc;
    }
    CHECK(mp_data_begin(-1) == 0 && finish(&result) == 1 && result.build == build && result.map_crc == 0);
    CHECK(mp_data_begin(0) == 0); mp_data_cancel();
    CHECK(finish(&result) == -1 && result.error != 0 && live_threads == 0);
    CHECK(mp_data_begin(1) == 0); /* another valid map id, absent on this fixture */
    CHECK(finish(&result) == -1 && result.error != 0 && live_threads == 0);
    CHECK(mp_data_begin(0) == 0 && finish(&result) == 1); /* errors do not poison the next job */
    printf("mp_data_worker: %d failures\n", failures);
    return failures != 0;
}

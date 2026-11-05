/* Actual production worker/map table on real host threads, synthetic files.
 * KOS scheduling/ABI, disc latency and responsiveness remain runtime gates. */
#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#include <time.h>
#endif
#include <dc/cdrom.h>
#include <kos/thread.h>
#include "mp_data.h"
#include "net_manifest_io.h"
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
static atomic_int allowed, strict_sleeps, ask_absent, parked, lid_open;
static atomic_uint reads, sleeps, stop_on_read, ask_on_read, park_on_read;
static unsigned reference_calls, expected_sleeps, sleep_reads[1024];
static atomic_uint fake_clock;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %d: %s\n", __LINE__, #c); } } while (0)
const char *mp_data_test_root(void) { return root; }
uint64_t timer_ms_gettime64(void) { return atomic_fetch_add(&fake_clock, 1u); }
static void pause_ms(unsigned ms) {
#ifdef _WIN32
    Sleep(ms);
#else
    struct timespec time = {ms / 1000, (long)(ms % 1000) * 1000000}; nanosleep(&time, NULL);
#endif
}
#ifdef DISCIO_REAL
disc_stats_t disc_stats;
FILE *disc_fopen(const char *path, const char *mode) { return fopen(path, mode); }
size_t disc_fread(void *dst, size_t size, size_t count, FILE *f) {
    if (size * count >= 2048) CHECK(size * count == 8192 && !((uintptr_t)dst & 31u));
    size_t n = fread(dst, size, count, f);
    unsigned call = atomic_fetch_add(&reads, 1) + 1;
    /* The page's request lands mid-read: game thread waits while this calls it. */
    if (call == atomic_load(&ask_on_read)) atomic_store(&ask_absent, mp_data_begin(1) == 0 ? 1 : -1);
    if (call == atomic_load(&park_on_read)) { atomic_store(&parked, 1); while (atomic_load(&parked) == 1) pause_ms(1); }
    return n;
}
#endif
#ifdef _WIN32
static DWORD WINAPI entry(void *arg) {
#else
static void *entry(void *arg) {
#endif
    kthread_t *thread = arg;
    while (!atomic_load(&allowed)) pause_ms(1);
    thread->result = thread->fn(thread->arg);
    return 0;
}
kthread_t *thd_create_ex(const kthread_attr_t *attr, void *(*fn)(void *), void *arg) {
    CHECK(!attr->create_detached && attr->stack_size == 16 * 1024 && attr->prio == PRIO_DEFAULT + 1);
    CHECK(live_threads == 0);
    if (fail_create) return NULL;
    kthread_t *thread = calloc(1, sizeof *thread);
    if (!thread) return NULL;
    thread->fn = fn; thread->arg = arg;
#ifdef _WIN32
    thread->handle = CreateThread(NULL, 0, entry, thread, 0, NULL);
    if (!thread->handle) { free(thread); return NULL; }
#else
    if (pthread_create(&thread->handle, NULL, entry, thread)) { free(thread); return NULL; }
#endif
    live_threads++; return thread;
}
int thd_join(kthread_t *thread, void **result) {
#ifdef _WIN32
    CHECK(WaitForSingleObject(thread->handle, 5000) == WAIT_OBJECT_0);
    CloseHandle(thread->handle);
#else
    CHECK(pthread_join(thread->handle, NULL) == 0);
#endif
    if (result) *result = thread->result;
    free(thread); live_threads--; joins++; return 0;
}
void thd_sleep(unsigned ms) {
    unsigned call = atomic_fetch_add(&sleeps, 1);
    CHECK(ms == 1);
    if (atomic_load(&strict_sleeps)) {
        CHECK(call < expected_sleeps && call < 1024);
        if (call < expected_sleeps && call < 1024) CHECK(atomic_load(&reads) == sleep_reads[call]);
    }
    pause_ms(ms);
}
int cdrom_get_status(int *status, int *disc_type) {
    *status = atomic_load(&lid_open) ? CD_STATUS_OPEN : 0; *disc_type = 0; return 0;
}
static int reference_continue(void *user) {
    (void)user;
    if (!(++reference_calls & 31u)) {
        CHECK(expected_sleeps < 1024);
        if (expected_sleeps < 1024) sleep_reads[expected_sleeps++] = atomic_load(&reads);
    }
    return 1;
}
static mp_data_result_t reference(int map) {
    mp_data_result_t out = {0};
    reference_calls = expected_sleeps = 0; atomic_store(&reads, 0);
    out.error = net_manifest_boot(root, &out.build, reference_continue, NULL);
    if (!out.error && map >= 0)
        out.error = net_manifest_verify(root, "beavercreek", &out.map_crc, reference_continue, NULL);
    CHECK(out.error == 0);
    atomic_store(&reads, 0); atomic_store(&sleeps, 0);
    return out;
}
static void reset(void) {
    atomic_store(&allowed, 0); atomic_store(&reads, 0); atomic_store(&sleeps, 0);
    atomic_store(&stop_on_read, 0); atomic_store(&ask_on_read, 0); atomic_store(&park_on_read, 0);
    atomic_store(&parked, 0); atomic_store(&ask_absent, 0); atomic_store(&strict_sleeps, 0);
}
static int finish(mp_data_result_t *out) {
    for (unsigned i = 0; i < 5000; i++) {
        int state = mp_data_poll(out);
        if (state) return state;
        pause_ms(1);
    }
    CHECK(0); return 0;
}
/* Join what is left without keeping a request. */
static void drain(void) {
    atomic_store(&allowed, 1);
    for (unsigned i = 0; i < 5000 && mp_data_background_busy(); i++) { mp_data_background(); pause_ms(1); }
    mp_data_background();
    for (unsigned i = 0; i < 5000 && mp_data_background_busy(); i++) { mp_data_background(); pause_ms(1); }
    CHECK(!mp_data_background_busy());
}
static void background_to_end(void) { atomic_store(&allowed, 1); mp_data_background(); drain(); }
int main(int argc, char **argv) {
    if (argc != 2 && argc != 4) return 99;
    root = argv[1];
    mp_data_result_t result, expected = reference(0);
    if (argc == 4) {
        CHECK(expected.build == (uint32_t)strtoul(argv[2], NULL, 16));
        CHECK(expected.map_crc == (uint32_t)strtoul(argv[3], NULL, 16));
        CHECK(expected_sleeps > 2); /* scheduling fixture must cross several batches */
    }
    CHECK(mp_data_begin(-2) == -1 && mp_data_begin(13) == -1);
    fail_create = 1; CHECK(mp_data_begin(0) == -1); fail_create = 0;
    CHECK(live_threads == 0 && joins == 0 && mp_data_poll(&result) == -1);

    /* A page asks first: same bytes, same CRC and same yield cadence as the plain
     * reader, one thread, busy while it runs. The rest of the disc follows. */
    reset(); atomic_store(&strict_sleeps, 1); CHECK(mp_data_begin(0) == 0); /* real table stores relative folder */
    CHECK(mp_data_begin(0) == -1 && mp_data_poll(&result) == 0 && live_threads == 1);
    atomic_store(&allowed, 1);
    CHECK(finish(&result) == 1 && result.error == 0);
    CHECK(result.build == expected.build && result.map_crc == expected.map_crc);
    CHECK(mp_data_poll(&result) == -1);
    drain();
    CHECK(atomic_load(&sleeps) == expected_sleeps && live_threads == 0);

    /* Once: HOST and JOIN again, no disc read, no thread, answer on the first poll. */
    int first_joins = joins;
    reset();
    for (int i = 0; i < 3; i++) {
        CHECK(mp_data_begin(0) == 0 && live_threads == 0);
        CHECK(mp_data_poll(&result) == 1 && result.build == expected.build && result.map_crc == expected.map_crc);
        CHECK(mp_data_begin(-1) == 0 && live_threads == 0);
        CHECK(mp_data_poll(&result) == 1 && result.build == expected.build && result.map_crc == 0);
    }
    CHECK(atomic_load(&reads) == 0 && atomic_load(&sleeps) == 0 && joins == first_joins);

    /* Under the menu: no page, whole disc checked once, then idle for good. */
    mp_data_forget(); reset(); atomic_store(&allowed, 1);
    background_to_end();
    const unsigned read_once = atomic_load(&reads);
    CHECK(read_once > 0 && live_threads == 0);
    first_joins = joins;
    for (int i = 0; i < 100; i++) mp_data_background();
    CHECK(live_threads == 0 && joins == first_joins && atomic_load(&reads) == read_once);
    CHECK(mp_data_begin(0) == 0 && mp_data_poll(&result) == 1);
    CHECK(result.build == expected.build && result.map_crc == expected.map_crc && atomic_load(&reads) == read_once);

    /* A failed check is not kept: asks the disc every time, success survives it. */
    reset(); atomic_store(&allowed, 1);
    for (int i = 0; i < 2; i++) {
        CHECK(mp_data_begin(1) == 0); /* valid map id absent from fixture */
        CHECK(finish(&result) == -1 && result.error != 0 && !result.map_crc);
        drain();
    }
    CHECK(mp_data_begin(0) == 0 && finish(&result) == 1 && result.map_crc == expected.map_crc);
    CHECK(atomic_load(&reads) == 0);

    /* Page arrives mid-check: same worker, waits only for what is left. */
    mp_data_forget(); reset();
    mp_data_background(); CHECK(live_threads == 1 && mp_data_background_busy());
    CHECK(mp_data_begin(0) == 0 && mp_data_poll(&result) == 0 && live_threads == 1);
    atomic_store(&allowed, 1);
    CHECK(finish(&result) == 1 && result.map_crc == expected.map_crc);
    drain();
    CHECK(atomic_load(&reads) == read_once);

    /* Cancel ends the request, not the check. */
    mp_data_forget(); reset();
    CHECK(mp_data_begin(0) == 0); mp_data_cancel();
    CHECK(mp_data_poll(&result) == -1 && live_threads == 1 && mp_data_begin(-1) == 0);
    atomic_store(&allowed, 1);
    CHECK(finish(&result) == 1 && result.build == expected.build);
    background_to_end();
    CHECK(atomic_load(&reads) == read_once);

    /* Level: a held check starts nothing on a pause menu's frames, goes on after. */
    mp_data_forget(); reset(); atomic_store(&allowed, 1);
    mp_data_hold(1);
    for (int i = 0; i < 10; i++) mp_data_background();
    CHECK(live_threads == 0 && atomic_load(&reads) == 0);
    mp_data_hold(0);
    background_to_end();
    CHECK(atomic_load(&reads) == read_once);

    /* Lid: result gone, nothing starts while it is open, new check after. */
    atomic_fetch_add(&fake_clock, 5000u); atomic_store(&lid_open, 1); reset(); atomic_store(&allowed, 1);
    mp_data_background();
    CHECK(live_threads == 0 && !mp_data_background_busy());
    CHECK(atomic_load(&reads) == 0);
    atomic_fetch_add(&fake_clock, 5000u); atomic_store(&lid_open, 0);
    background_to_end();
    CHECK(atomic_load(&reads) == read_once);
    CHECK(mp_data_begin(0) == 0 && mp_data_poll(&result) == 1 && result.map_crc == expected.map_crc);
#ifdef DISCIO_REAL
    if (argc == 4) {
        /* Level load: stop joins now, mid-read, nothing kept of that unit, no read after.
         * Next menu frames finish it, same bytes. */
        mp_data_forget(); reset(); atomic_store(&allowed, 1); atomic_store(&park_on_read, 3);
        mp_data_background();
        for (unsigned i = 0; i < 5000 && !atomic_load(&parked); i++) pause_ms(1);
        CHECK(atomic_load(&parked) == 1);
        atomic_store(&parked, 2); mp_data_stop();
        CHECK(live_threads == 0 && !mp_data_background_busy());
        const unsigned stopped_at = atomic_load(&reads);
        pause_ms(5);
        CHECK(atomic_load(&reads) == stopped_at);
        atomic_store(&park_on_read, 0);
        background_to_end();
        CHECK(mp_data_begin(0) == 0 && mp_data_poll(&result) == 1 && result.build == expected.build && result.map_crc == expected.map_crc);

        /* Another map asked during the map being read: dropped, answered, then redone. */
        mp_data_forget(); reset(); atomic_store(&allowed, 1); atomic_store(&ask_on_read, read_once - 1u);
        mp_data_background();
        for (unsigned i = 0; i < 5000 && !atomic_load(&ask_absent); i++) pause_ms(1);
        CHECK(atomic_load(&ask_absent) == 1);
        CHECK(finish(&result) == -1 && result.error != 0);
        background_to_end();
        CHECK(atomic_load(&reads) > read_once);
        CHECK(mp_data_begin(0) == 0 && mp_data_poll(&result) == 1 && result.map_crc == expected.map_crc);
    }
#endif
    CHECK(live_threads == 0);
    printf("mp_data_worker: %d failures; joins=%d build=%08lx map=%08lx callbacks=%u sleeps=%u\n",
           failures, joins, (unsigned long)result.build, (unsigned long)result.map_crc,
           reference_calls, atomic_load(&sleeps));
    return failures != 0;
}

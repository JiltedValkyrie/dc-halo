/* Admission reads on a low-priority worker so PPP/menus continue polling while
 * checking the map. Same KOS thread publish/join pattern as net_kos.c.
 * Temporary heap: one 16 KiB stack + KOS thread object and two unbuffered FILEs;
 * no asset buffer allocation. Static state <= 64 B on SH-4. Stack read buffer
 * 2 KiB plus paths/parser, within the 16 KiB. VRAM/AICA 0 B. Not measured on DC.
 * Worker is joined on completion/cancel before a level or another job starts.
 * No caching across sessions or disc changes; no hash computed on a frame. */
#include <stdbool.h>
#include <kos/thread.h>
#include "../mp_data.h"
#include "../map_mp.h"
#include "../net_manifest_io.h"

#ifndef MP_DATA_ROOT
#define MP_DATA_ROOT "/cd"
#endif

static struct {
    kthread_t *thread;
    volatile int done, cancel;
    mp_data_result_t result;
    char map[16];
} data_job;

static int data_continue(void *user) {
    (void)user;
    if (data_job.cancel) return 0;
    thd_sleep(1); /* cap admission CPU work and let the game/PPP run */
    return !data_job.cancel;
}

static void *data_read(void *user) {
    (void)user;
    mp_data_result_t result = {0};
    result.error = net_manifest_boot(MP_DATA_ROOT, &result.build, data_continue, NULL);
    if (!result.error && data_job.map[0])
        result.error = net_manifest_verify(MP_DATA_ROOT, data_job.map, &result.map_crc, data_continue, NULL);
    data_job.result = result;
    __sync_synchronize();
    data_job.done = 1;
    return NULL;
}

int mp_data_begin(int map) {
    if (data_job.thread || map < -1 || map >= MP_DATA_CE_MAPS) return -1;
    memset(&data_job, 0, sizeof data_job);
    if (map >= 0) {
        const map_mp_t *m = map_mp(MAP_MP_FIRST + (unsigned)map);
        const char *name = m ? m->folder : NULL; /* folder is relative, e.g. beavercreek */
        if (!name || !name[0] || strchr(name, '/') || strlen(name) >= sizeof data_job.map) return -1;
        strcpy(data_job.map, name); /* trusted static map table, no packet path */
    }
    const kthread_attr_t attr = { .create_detached = false, .stack_size = 16 * 1024,
                                  .prio = PRIO_DEFAULT + 1, .label = "mp-data" };
    data_job.thread = thd_create_ex(&attr, data_read, NULL);
    return data_job.thread ? 0 : -1;
}

int mp_data_poll(mp_data_result_t *result) {
    if (!data_job.thread) return -1;
    if (!data_job.done) return 0;
    __sync_synchronize();
    thd_join(data_job.thread, NULL);
    data_job.thread = NULL;
    *result = data_job.result;
    return result->error ? -1 : 1;
}

void mp_data_cancel(void) { data_job.cancel = 1; }

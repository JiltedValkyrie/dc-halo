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
#ifndef SERIAL_VERBOSE
#define SERIAL_VERBOSE 0
#endif
#if SERIAL_VERBOSE
#include <arch/timer.h>
#endif

static struct {
    kthread_t *thread;
    volatile int done, cancel; /* done bit0 published, bit1 native kind */
    union {
        mp_data_result_t dc;
#if DCE_OPENCE
        struct { opence_verified_content_t *output; int error; } native;
#endif
    } result;
    char map[16];
} data_job;

/* PARITYTEST diagnostics are worker-local and capped: queued/start, boot/map
 * boundary, at most8 progress rows, completion. A non-progressing I/O call
 * cannot print a heartbeat; the last phase/callback identifies that limit.
 * No per-frame logging and no global progress counters. */
#if SERIAL_VERBOSE || DCE_OPENCE
typedef struct {
    uint32_t calls;
#if SERIAL_VERBOSE
    uint32_t started, last;
    unsigned reports;
    const char *phase;
#endif
} data_progress_t;
static void data_progress_begin(data_progress_t *p, const char *phase) {
    memset(p,0,sizeof *p);
#if SERIAL_VERBOSE
    p->started=(uint32_t)timer_ms_gettime64(); p->last=5000u; p->phase=phase;
    printf("MPDATA start phase=%s map=%s\n",phase,data_job.map[0]?data_job.map:"boot");
#else
    (void)phase;
#endif
}
static void data_progress_step(data_progress_t *p) {
#if SERIAL_VERBOSE || DCE_OPENCE
    p->calls++;
#else
    (void)p;
#endif
#if SERIAL_VERBOSE
    uint32_t now=(uint32_t)timer_ms_gettime64();
    /* Exponential5/10/20/40/80/160/320/640s thresholds retain late evidence
     * without a serial heartbeat flood during a long or stalled check. */
    if (p->reports<8 && (uint32_t)(now-p->started)>=p->last) {
        printf("MPDATA progress phase=%s checks=%lu elapsed_ms=%lu\n",p->phase,
               (unsigned long)p->calls,(unsigned long)(uint32_t)(now-p->started));
        p->last*=2u; p->reports++;
    }
#endif
}
static void data_progress_end(const data_progress_t *p, int error) {
#if SERIAL_VERBOSE
    printf("MPDATA done phase=%s error=%d checks=%lu elapsed_ms=%lu\n",p->phase,error,
           (unsigned long)p->calls,(unsigned long)(uint32_t)((uint32_t)timer_ms_gettime64()-p->started));
#else
    (void)p; (void)error;
#endif
}
#endif
static int data_continue(void *user) {
#if SERIAL_VERBOSE
    data_progress_t *p=user;
#else
    (void)user;
#endif
    if (data_job.cancel) return 0;
#if SERIAL_VERBOSE
    data_progress_step(p);
#endif
    thd_sleep(1); /* cap admission CPU work and let the game/PPP run */
    return !data_job.cancel;
}

static void *data_read(void *user) {
    (void)user;
    mp_data_result_t result = {0};
#if SERIAL_VERBOSE
    data_progress_t progress; data_progress_begin(&progress,"boot");
    void *context=&progress;
#else
    void *context=NULL;
#endif
    result.error = net_manifest_boot(MP_DATA_ROOT, &result.build, data_continue, context);
    if (!result.error && data_job.map[0]) {
#if SERIAL_VERBOSE
        progress.phase="map";
        printf("MPDATA phase=map boot_checks=%lu elapsed_ms=%lu\n",(unsigned long)progress.calls,
               (unsigned long)(uint32_t)((uint32_t)timer_ms_gettime64()-progress.started));
#endif
        result.error = net_manifest_verify(MP_DATA_ROOT, data_job.map, &result.map_crc, data_continue, context);
    }
#if SERIAL_VERBOSE
    data_progress_end(&progress,result.error);
#endif
    data_job.result.dc = result;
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
#if SERIAL_VERBOSE
    printf("MPDATA queued kind=dc map=%s created=%d\n",data_job.map[0]?data_job.map:"boot",data_job.thread!=NULL);
#endif
    return data_job.thread ? 0 : -1;
}

int mp_data_poll(mp_data_result_t *result) {
    if (!data_job.thread) return -1;
#if DCE_OPENCE
    if (data_job.done & 2) return -1; /* native owner must reap its own job */
#endif
    if (!data_job.done) return 0;
    __sync_synchronize();
    thd_join(data_job.thread, NULL);
    data_job.thread = NULL;
    *result = data_job.result.dc;
    return result->error ? -1 : 1;
}

void mp_data_cancel(void) { data_job.cancel = 1; }

#if DCE_OPENCE
/* No second stack/thread: native admission borrows the same job union. The
 * larger result lives in the caller's phase-owned native arena, never BSS.
 * Cancellation stays per read/record, but only every32 callbacks voluntarily
 * sleeps. Sleeping after each128B sidecar read would add minutes on100Hz KOS.
 * Actual disc I/O itself remains blocking; console responsiveness is a gate. */
static int native_continue(void *user) {
    data_progress_t *p=user;
    if (data_job.cancel) return 0;
    data_progress_step(p);
    if (!(p->calls & 31u)) thd_sleep(1);
    return !data_job.cancel;
}
static void *native_read(void *user) {
    (void)user; data_progress_t progress; data_progress_begin(&progress,"native");
    opence_verified_content_t result;
    int error=opence_content_verify(MP_DATA_ROOT,data_job.map,&result,native_continue,&progress);
    if (data_job.cancel) error=NET_DATA_CANCEL;
    data_progress_end(&progress,error);
    if (!error) *data_job.result.native.output=result;
    data_job.result.native.error=error;
    __sync_synchronize();
    data_job.done=3;
    return NULL;
}
int mp_data_begin_native(int map, opence_verified_content_t *output) {
    if (!output || data_job.thread || map<0 || map>=MP_DATA_CE_MAPS) return -1;
    const map_mp_t *m=map_mp(MAP_MP_FIRST+(unsigned)map);
    if (!m || strcmp(m->folder,"bloodgulch")) return -1;
    memset(&data_job,0,sizeof data_job);
    memset(output,0,sizeof *output);
    strcpy(data_job.map,m->folder);
    data_job.done=2; data_job.result.native.output=output;
    const kthread_attr_t attr={.create_detached=false,.stack_size=16*1024,
        .prio=PRIO_DEFAULT+1,.label="mp-native-data"};
    data_job.thread=thd_create_ex(&attr,native_read,NULL);
#if SERIAL_VERBOSE
    printf("MPDATA queued kind=native map=%s created=%d\n",data_job.map,data_job.thread!=NULL);
#endif
    return data_job.thread?0:-1;
}
int mp_data_poll_native(int *error) {
    if (!error || !data_job.thread || !(data_job.done&2)) return -1;
    if (!(data_job.done&1)) return 0;
    __sync_synchronize();
    thd_join(data_job.thread,NULL);
    data_job.thread=NULL;
    *error=data_job.result.native.error;
    return *error?-1:1;
}
#endif

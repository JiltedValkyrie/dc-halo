/* The connect check, 11-05: "checking game data needs to not happen ... outside of a version check". No disc read and no worker on HOST, JOIN or the match list.
 * build and map_crc come from the build: the version string, build number and commit (src/version.c), the same value on every console of one image, different on any other
 * image. tools/net/net_version.py checks the staged files against their manifest when the image is made. Lost: a disc with corrupt or modified data on a matching build
 * is not found at connect; it shows at the read (load error pop-up, or a missing asset). Static state 8 B. VRAM/AICA 0 B.
 * MP_OPENCE images only: the PC admission still reads and hashes on a worker (opence_content_verify), it needs the staged content itself. */
#include <stdbool.h>
#include "../mp_data.h"
#include "../map_mp.h"
#include "../net_version.h"
#include "../version.h"
#include <string.h>
#include "../dce_mem.h"
#if DCE_OPENCE
#include <stdio.h>
#include <kos/thread.h>
#include <arch/timer.h>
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
    struct { opence_verified_content_t *output; int error; } native;
    char map[16];
} data_job;
static inline int data_native_busy(void) { return data_job.thread != NULL; }
#else
#define data_native_busy() 0
#endif
#ifndef DCE_OPENCE_WORLD_PROBE
#define DCE_OPENCE_WORLD_PROBE 0
#endif

static int request_map;
static uint8_t request_active;

uint32_t mp_data_build(void) {
    return net_version_build(halo_version_long(), (DCE_OPENCE ? 1u : 0u) | (DCE_OPENCE_WORLD_PROBE ? 2u : 0u));   /* a PC-admission image never meets a plain one */
}
uint32_t mp_data_map_crc(int map) {
    const map_mp_t *m = map >= 0 && map_mp_installed(map) ? map_mp(MAP_MP_FIRST + (unsigned)map) : NULL;   /* #589: a Map Pack map this disc lacks has no value: never equal to a host's */
    return m ? net_version_map(mp_data_build(), (unsigned)map, m->folder) : 0u;
}
int mp_data_begin(int map) {
    if (request_active || data_native_busy() || map < -1 || (map >= 0 && (!mp_data_net_row((unsigned)map) || !map_mp_installed(map)))) return -1;
    request_map = map; request_active = 1;
    return 0;
}
int mp_data_poll(mp_data_result_t *result) {
    if (!request_active) return -1;
    request_active = 0;
    result->build = mp_data_build(); result->map_crc = request_map < 0 ? 0u : mp_data_map_crc(request_map); result->error = 0;
    return 1;
}
void mp_data_stop(void) {
#if DCE_OPENCE
    if (data_native_busy()) {
        data_job.cancel = 1;
        thd_join(data_job.thread, NULL);
        data_job.thread = NULL;
        printf("MPDATA: content read stopped for a disc prompt\n");
    }
#endif
    request_active = 0;
}

void mp_data_cancel(void) {
#if DCE_OPENCE
    if (data_native_busy()) data_job.cancel = 1;
#endif
    request_active = 0;
}

#if DCE_OPENCE
/* PARITYTEST diagnostics are worker-local and capped: queued/start, at most 8
 * progress rows, completion. A non-progressing I/O call
 * cannot print a heartbeat; the last phase/callback identifies that limit.
 * No per-frame logging and no global progress counters. */
typedef struct {
    uint32_t calls;
#if SERIAL_VERBOSE
    uint32_t started, last;
    unsigned reports;
    const char *phase;
#endif
} data_progress_t;
static void data_progress_begin(data_progress_t *p, const char *phase) {
    dce_memset(p,0,sizeof *p);
#if SERIAL_VERBOSE
    p->started=(uint32_t)timer_ms_gettime64(); p->last=5000u; p->phase=phase;
    printf("MPDATA start phase=%s map=%s\n",phase,data_job.map[0]?data_job.map:"boot");
#else
    (void)phase;
#endif
}
static void data_progress_step(data_progress_t *p) {
    p->calls++;
#if SERIAL_VERBOSE
    uint32_t now=(uint32_t)timer_ms_gettime64();
    /* Exponential 5/10/20/40/80/160/320/640 s thresholds retain late evidence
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
/* No second stack/thread: native admission borrows the same job union. The
 * larger result lives in the caller's phase-owned native arena, never BSS.
 * Cancellation stays per read/record, but only every32 callbacks voluntarily
 * sleeps. Sleeping after each128B sidecar read would add minutes on100Hz KOS.
 * Actual disc I/O itself remains blocking; console responsiveness is a gate. */
static int native_continue(void *user) {
    data_progress_t *p=user;
    if (data_job.cancel) return 0;
    data_progress_step(p);
    /* Yield by time, not by call: first boot took over 50 s on 128 B reads. */
    { static uint32_t yielded; const uint32_t now=(uint32_t)timer_ms_gettime64();
      if ((uint32_t)(now-yielded)>=20u) { yielded=now; thd_sleep(1); } }
    return !data_job.cancel;
}
static void *native_read(void *user) {
    (void)user; data_progress_t progress; data_progress_begin(&progress,"native");
    opence_verified_content_t result;
    int error=opence_content_verify(MP_DATA_ROOT,data_job.map,&result,native_continue,&progress);
    if (data_job.cancel) error=NET_DATA_CANCEL;
    data_progress_end(&progress,error);
    if (!error) *data_job.native.output=result;
    data_job.native.error=error;
    __sync_synchronize();
    data_job.done=3;
    return NULL;
}
int mp_data_begin_native(int map, opence_verified_content_t *output) {
    if (!output || data_native_busy() || map<0 || map>=MP_DATA_NET_MAPS) return -1;
    const map_mp_t *m=map_mp(MAP_MP_FIRST+(unsigned)map);
    if (!m || !opence_content_folder_map(m->folder) || opence_content_folder_map(m->folder)->mp_index!=map) return -1;
    dce_memset(&data_job,0,sizeof data_job);
    dce_memset(output,0,sizeof *output);
    strcpy(data_job.map,m->folder);
    data_job.done=2; data_job.native.output=output;
    const kthread_attr_t attr={.create_detached=false,.stack_size=16*1024,
        .prio=PRIO_DEFAULT,.label="mp-native-data"};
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
    *error=data_job.native.error;
    return *error?-1:1;
}
#endif

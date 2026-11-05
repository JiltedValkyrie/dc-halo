/* Admission reads on a low-priority worker. The check runs once per disc this
 * power-on: menu_net_tick starts it at the first menu frame, HOST/JOIN then take
 * the CRCs from RAM. A request the worker has not reached yet moves to the front
 * and the page waits only for that. Real bytes every session: nothing stored on
 * VMU, only success kept, a failed check runs again on the next HOST/JOIN.
 * Temporary heap: one 16 KiB stack + KOS thread object and two unbuffered FILEs,
 * freed when the worker ends; no asset buffer allocation. Static state <= 128 B on
 * SH-4 (session result 64 B). Stack read buffer 8 KiB plus paths/parser, separate
 * from KOS fopen's 8 KiB path scratch. VRAM/AICA 0 B.
 * main.c joins the worker before any level load and holds it until back on the
 * menu (mp_data_hold: pause menus inside a level tick too); the run restarts at
 * the unit it lost. No hash on a frame.
 * Lid open or a disc prompt forgets the result: new disc, new check. */
#include <stdbool.h>
#include <arch/timer.h>
#include <dc/cdrom.h>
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
#define DATA_LID_POLL_MS 1000u
enum { DATA_NONE = -2, DATA_BOOT = -1 };

static struct {
    kthread_t *thread;
    volatile int done, cancel; /* done bit0 published, bit1 native kind */
#if DCE_OPENCE
    struct { opence_verified_content_t *output; int error; } native;
#endif
    char map[16];
} data_job;

/* Worker writes, game thread reads; each field one writer while a worker lives. */
static struct {
    uint32_t build, map_crc[MP_DATA_CE_MAPS];
    volatile uint16_t map_ok, map_tried;
    volatile uint8_t boot_ok, boot_tried, all_tried;
} session;
_Static_assert(sizeof session <= 64, "session result RAM budget");

/* One-slot mailbox: game thread writes want then seq, worker writes error then ack. */
static struct { volatile int want, error; volatile uint32_t seq, ack; } ask;
static int request_map;
static uint8_t request_active, lid_held, data_hold;
static uint32_t lid_next;

static inline int session_has(int map) {
    return session.boot_ok && (map < 0 || (session.map_ok >> map & 1u));
}

/* PARITYTEST diagnostics are worker-local and capped: queued/start, one row per
 * checked unit, at most 8 progress rows, completion. A non-progressing I/O call
 * cannot print a heartbeat; the last phase/callback identifies that limit.
 * No per-frame logging and no global progress counters. */
typedef struct {
    uint32_t calls;
    int unit;
#if SERIAL_VERBOSE
    uint32_t started, last;
    unsigned reports;
    const char *phase;
#endif
} data_progress_t;
static void data_progress_begin(data_progress_t *p, const char *phase) {
    memset(p,0,sizeof *p);
    p->unit=DATA_BOOT;
#if SERIAL_VERBOSE
    p->started=(uint32_t)timer_ms_gettime64(); p->last=5000u; p->phase=phase;
    printf("MPDATA start phase=%s map=%s\n",phase,data_job.map[0]?data_job.map:"boot");
#else
    (void)phase;
#endif
}
static void data_progress_phase(data_progress_t *p, const char *phase) {
#if SERIAL_VERBOSE
    p->phase=phase;
#else
    (void)p; (void)phase;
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
static void data_progress_unit(const data_progress_t *p, const char *unit, int error) {
#if SERIAL_VERBOSE
    printf("MPDATA unit=%s error=%d checks=%lu elapsed_ms=%lu\n",unit,error,
           (unsigned long)p->calls,(unsigned long)(uint32_t)((uint32_t)timer_ms_gettime64()-p->started));
#else
    (void)p; (void)unit; (void)error;
#endif
}
/* Stop, or drop this map because a page now waits on another one. Boot is never
 * dropped: every request needs it. */
static inline int data_goes_on(const data_progress_t *p) {
    if (data_job.cancel) return 0;
    return p->unit < 0 || ask.seq == ask.ack || ask.want == p->unit;
}
static int data_continue(void *user) {
    data_progress_t *p=user;
    if (!data_goes_on(p)) return 0;
    data_progress_step(p);
    /* At most 32 x 2048 B CRC chunk work between voluntary sleeps. The worker
     * sits below the menu thread, so it only gets what the frame leaves. I/O
     * itself may block; stop is checked even inside a batch. */
    if (!(p->calls & 31u)) thd_sleep(1);
    return data_goes_on(p);
}

static int data_check_boot(data_progress_t *p) {
    uint32_t build=0;
    p->unit=DATA_BOOT;
    data_progress_phase(p,"boot");
    const int error=net_manifest_boot(MP_DATA_ROOT,&build,data_continue,p);
    if (error==NET_DATA_CANCEL) return error;
    if (!error) { session.build=build; __sync_synchronize(); session.boot_ok=1; }
    session.boot_tried=1;
    data_progress_unit(p,"boot",error);
    return error;
}
static int data_check_map(data_progress_t *p, int map) {
    const map_mp_t *m=map_mp(MAP_MP_FIRST+(unsigned)map);
    const char *name=m?m->folder:NULL; /* folder is relative, e.g. beavercreek */
    uint32_t crc=0;
    int error=NET_DATA_FORMAT;
    p->unit=map;
    data_progress_phase(p,"map");
    if (name && name[0] && !strchr(name,'/') && strlen(name)<sizeof data_job.map) {
        strcpy(data_job.map,name); /* trusted static map table, no packet path */
        error=net_manifest_verify(MP_DATA_ROOT,name,&crc,data_continue,p);
    }
    if (error==NET_DATA_CANCEL) return error;
    if (!error) { session.map_crc[map]=crc; __sync_synchronize(); session.map_ok|=(uint16_t)(1u<<map); }
    session.map_tried|=(uint16_t)(1u<<map);
    /* A map not on this disc is normal under the menu: a row only if a page asked. */
    if (error!=NET_DATA_IO || (ask.seq!=ask.ack && ask.want==map)) data_progress_unit(p,data_job.map,error);
    return error;
}
/* MAP_MP_DEFAULT first: the MAP row's first value. Then the rest of the disc. */
static int data_next_map(void) {
    const unsigned left=~(unsigned)session.map_tried&((1u<<MP_DATA_CE_MAPS)-1u);
    if (left>>MAP_MP_DEFAULT&1u) return MAP_MP_DEFAULT;
    for (int i=0;i<MP_DATA_CE_MAPS;i++) if (left>>i&1u) return i;
    return DATA_NONE;
}
static void *data_read(void *user) {
    (void)user;
    data_progress_t progress; data_progress_begin(&progress,"boot");
    while (!data_job.cancel) {
        const uint32_t seq=ask.seq;
        __sync_synchronize();
        const int want=seq!=ask.ack?ask.want:DATA_NONE;
        int error=NET_DATA_OK;
        if (!session.boot_ok && (want!=DATA_NONE || !session.boot_tried)) {
            error=data_check_boot(&progress);
        } else if (want>=0 && session.boot_ok && !session_has(want)) {
            error=data_check_map(&progress,want);
        } else if (want==DATA_NONE) {
            const int next=session.boot_ok?data_next_map():DATA_NONE;
            if (next==DATA_NONE) { session.all_tried=1; break; }
            error=data_check_map(&progress,next);
        }
        if (error==NET_DATA_CANCEL) continue; /* stop, or a page asked for another map */
        if (want!=DATA_NONE && (error || session_has(want))) {
            ask.error=error; __sync_synchronize(); ask.ack=seq;
        }
    }
    data_progress_phase(&progress,"session");
    data_progress_end(&progress,data_job.cancel?NET_DATA_CANCEL:NET_DATA_OK);
    __sync_synchronize();
    data_job.done=1;
    return NULL;
}

static int data_worker_start(void) {
    memset(&data_job,0,sizeof data_job);
    const kthread_attr_t attr = { .create_detached = false, .stack_size = 16 * 1024,
                                  .prio = PRIO_DEFAULT + 1, .label = "mp-data" };
    data_job.thread = thd_create_ex(&attr, data_read, NULL);
#if SERIAL_VERBOSE
    printf("MPDATA queued kind=dc created=%d\n",data_job.thread!=NULL);
#endif
    return data_job.thread ? 0 : -1;
}
/* Only a finished DC worker; a native job stays with its owner. */
static void data_worker_reap(void) {
    if (!data_job.thread || data_job.done!=1) return;
    __sync_synchronize();
    thd_join(data_job.thread, NULL);
    data_job.thread = NULL;
}
static inline int data_native_busy(void) {
    return data_job.thread && (data_job.done&2);
}

int mp_data_begin(int map) {
    if (request_active || data_native_busy() || map < -1 || map >= MP_DATA_CE_MAPS) return -1;
    data_worker_reap();
    if (!session_has(map)) {
        ask.want=map; __sync_synchronize(); ask.seq=ask.seq+1u;
        if (!data_job.thread && data_worker_start() < 0) { ask.ack=ask.seq; return -1; }
    }
    request_map=map; request_active=1;
    return 0;
}

int mp_data_poll(mp_data_result_t *result) {
    if (!request_active) return -1;
    data_worker_reap();
    if (session_has(request_map)) {
        __sync_synchronize();
        result->build=session.build; result->map_crc=request_map<0?0u:session.map_crc[request_map]; result->error=0;
        request_active=0;
        return 1;
    }
    if (ask.seq==ask.ack) {
        __sync_synchronize();
        result->build=result->map_crc=0; result->error=ask.error;
        request_active=0;
        return -1;
    }
    /* Worker ended or was stopped before it reached this request. */
    if (!data_job.thread && data_worker_start() < 0) {
        ask.ack=ask.seq; result->build=result->map_crc=0; result->error=NET_DATA_IO;
        request_active=0;
        return -1;
    }
    return 0;
}

/* Only this request ends; the once-per-disc check keeps going under the menu. */
void mp_data_cancel(void) {
    if (data_native_busy()) data_job.cancel=1;
    else request_active=0;
}

void mp_data_background(void) {
    data_worker_reap();
    if (data_job.thread || data_hold) return;
    /* Worker idle only: this waits out any disc command in progress. KOS itself
     * reinits on the next open after the lid opened; this drops the old result. */
    const uint32_t now=(uint32_t)timer_ms_gettime64();
    if ((int32_t)(now-lid_next)>=0) {
        int status=0,type=0;
        lid_next=now+DATA_LID_POLL_MS;
        if (cdrom_get_status(&status,&type)>=0) {
            lid_held=status==CD_STATUS_OPEN||status==CD_STATUS_NO_DISC;
            if (lid_held&&(session.boot_tried||session.map_tried)) mp_data_forget();
        }
    }
    if (lid_held||session.all_tried) return;
    if (data_worker_start()<0) session.all_tried=1; /* no heap now: the page's own request tries again */
}

void mp_data_stop(void) {
    if (!data_job.thread || (data_job.done&2)) return;
    data_job.cancel=1;
    thd_join(data_job.thread,NULL);
    data_job.thread=NULL;
}

void mp_data_hold(int on) {
    data_hold=on!=0;
    if (on) mp_data_stop();
}

void mp_data_forget(void) {
    mp_data_stop();
    memset(&session,0,sizeof session);
}

int mp_data_background_busy(void) { return data_job.thread && !(data_job.done&2); }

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
    if (!error) *data_job.native.output=result;
    data_job.native.error=error;
    __sync_synchronize();
    data_job.done=3;
    return NULL;
}
int mp_data_begin_native(int map, opence_verified_content_t *output) {
    if (!output || data_native_busy() || map<0 || map>=MP_DATA_CE_MAPS) return -1;
    const map_mp_t *m=map_mp(MAP_MP_FIRST+(unsigned)map);
    if (!m || strcmp(m->folder,"bloodgulch")) return -1;
    mp_data_stop(); /* joins the menu's check, at most one read; it restarts after this job */
    memset(&data_job,0,sizeof data_job);
    memset(output,0,sizeof *output);
    strcpy(data_job.map,m->folder);
    data_job.done=2; data_job.native.output=output;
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
    *error=data_job.native.error;
    return *error?-1:1;
}
#endif

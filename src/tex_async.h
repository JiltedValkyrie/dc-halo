/* In-play texture reads off the game thread (#596). A picture asked for the first time in play used to be read from the disc in the draw (upload_texture:
 * fseek + fread), so a GD seek froze the frame. Now the draw queues it and draws without it (the failed-upload path: an effect or decal not drawn, a model
 * plain) until the read is done; the next ask takes the read bytes and uploads them on the game thread (the PVR is touched there only).
 *
 * One reader thread, alive between the end of a load and the start of the next (tex_async_start / tex_async_stop): the only in-play texture reader, never
 * reading while a load reads. It opens each source by path (its own file handle: no seek shared with the game thread) and reads one request at a time into
 * memalign(32). At most TEX_ASYNC_READY read buffers wait to be taken, and nothing is queued under TEX_ASYNC_RAM_FLOOR of free heap.
 * KOS reads the GD by DMA under its G1 semaphore (hardware/cdrom.c), so the thread sleeps while the disc works and the game thread runs on.
 * DEPARTURE (Dreamcast disc latency): OpenCE reads a texture in the frame that first draws it. */
#ifndef DCE_TEX_ASYNC_H
#define DCE_TEX_ASYNC_H
#include <kos.h>
#include <malloc.h>
#include <string.h>
#include "stack_peak.h"
#include "asset_open.h"
#include "dce_mem.h"

#define TEX_ASYNC_SLOTS 16u                      /* requests queued or in flight: an effect asks for a few pictures at once, a gun pickup about 10 */
#define TEX_ASYNC_READY 2u                       /* read buffers waiting to be taken, at most */
#define TEX_ASYNC_SOURCES 3u                     /* bitmaps.pak, a Halo 2 arena's .h2bm, Zanzibar's sky (level.c upload_src) */
#define TEX_ASYNC_STACK (4u * 1024u)             /* -fstack-usage: fs_seek / fs_read -> iso_read -> bread_cache -> cdrom_read_sectors_ex -> the G1 wait -> thd_schedule about 330 B, a disc-change
                                                  * re-init +440, malloc a few hundred: about 1.5 KB at worst (interrupts run on the KOS kernel stack). fs_open (fs_hnd_open 4,116 B) runs on
                                                  * the game thread (tex_async_start). Painted; the peak is printed at each stop */
#define TEX_ASYNC_PRIO (PRIO_DEFAULT + 1)        /* one below the game thread */
#define TEX_ASYNC_RAM_FLOOR (512u * 1024u)       /* no request queued with less heap than this plus its bytes free */
#define TEX_ASYNC_PATH 96u                       /* map_file's buffer */
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
#define TEX_ASYNC_ROWS 8u   /* serial rows per start: requests queued, reads ended */
typedef struct {
    int32_t entry;
    uint32_t ms;
    uint8_t ok;
} tex_async_end_t;
#endif
static size_t sys_free_ram(void);   /* level.c */
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
static const char *tex_async_name(int entry, unsigned long *tag);   /* level.c */
#endif

enum { TA_FREE, TA_QUEUED, TA_READING, TA_READY, TA_FAILED };
typedef struct {
    int32_t entry;
    uint32_t off, size, t0_ms, ms;
    void *buf;
    uint8_t src, state;
} tex_async_req_t;

static struct {
    tex_async_req_t req[TEX_ASYNC_SLOTS];
    char path[TEX_ASYNC_SOURCES][TEX_ASYNC_PATH];
    file_t fd[TEX_ASYNC_SOURCES];                /* the thread's own handles (-1 not open), opened and closed on the game thread */
    mutex_t lock;
    semaphore_t wake;
    kthread_t *thd;
    uint32_t *stack;                             /* the thread's stack (ours: painted; KOS does not free a stack it was given) */
    unsigned reads;                              /* reads since the start: the stack row only after some */
    volatile int quit;
    unsigned rows, taken;                        /* TEX async rows printed (FULL serial), pictures taken from the reader since the start */
    uint32_t max_ms;                             /* the slowest of them, from the ask to the end of the read */
    int ready;                                   /* the mutex and semaphore exist */
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    tex_async_end_t ended[TEX_ASYNC_ROWS];   /* reader writes, game prints */
    unsigned ended_n, ended_shown, queued_rows, refused_rows, dropped;
#endif
} tex_async;

/* The source's path for the next start ("" none). Called at the load, while no thread runs. */
static void tex_async_source(unsigned src, const char *path) {
    if (src >= TEX_ASYNC_SOURCES) return;
    snprintf(tex_async.path[src], TEX_ASYNC_PATH, "%s", path ? path : "");
}

static int tex_async_running(void) { return tex_async.thd != NULL; }

static void *tex_async_main(void *arg) {
    (void)arg;
    for (;;) {
        sem_wait(&tex_async.wake);
        if (tex_async.quit) break;
        for (;;) {
            tex_async_req_t *r = NULL;
            unsigned waiting = 0;
            mutex_lock(&tex_async.lock);
            for (unsigned i = 0; i < TEX_ASYNC_SLOTS; i++) waiting += tex_async.req[i].state == TA_READY;
            if (waiting < TEX_ASYNC_READY)
                for (unsigned i = 0; i < TEX_ASYNC_SLOTS && !r; i++) if (tex_async.req[i].state == TA_QUEUED) { r = &tex_async.req[i]; r->state = TA_READING; }
            mutex_unlock(&tex_async.lock);
            if (!r || tex_async.quit) break;
            void *buf = memalign(32, (r->size + 31u) & ~31u);
            int ok = buf != NULL;
            const file_t fd = tex_async.fd[r->src];
            ok = ok && fd >= 0 && fs_seek(fd, (off_t)r->off, SEEK_SET) == (off_t)r->off && fs_read(fd, buf, r->size) == (ssize_t)r->size;
            if (!ok) { free(buf); buf = NULL; }
            tex_async.reads++;
            mutex_lock(&tex_async.lock);
            r->buf = buf;
            r->ms = (uint32_t)timer_ms_gettime64() - r->t0_ms;
            r->state = ok ? TA_READY : TA_FAILED;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
            if (tex_async.ended_n < TEX_ASYNC_ROWS) {
                tex_async.ended[tex_async.ended_n].entry = r->entry;
                tex_async.ended[tex_async.ended_n].ms = r->ms;
                tex_async.ended[tex_async.ended_n].ok = (uint8_t)ok;
                tex_async.ended_n++;
            }
#endif
            mutex_unlock(&tex_async.lock);
        }
    }
    return NULL;
}

/* After a load: the thread starts (no heap for its stack: in-play reads stay on the game thread, as before). */
static void tex_async_start(void) {
    if (tex_async.thd) return;
    if (!tex_async.ready) { mutex_init(&tex_async.lock, MUTEX_TYPE_NORMAL); sem_init(&tex_async.wake, 0); tex_async.ready = 1; }
    dce_memset(tex_async.req, 0, sizeof(tex_async.req));
    tex_async.quit = 0;
    tex_async.rows = serial_verbose ? 0u : 64u;   /* the per-picture rows (upload_texture, 64 a load): FULL serial only; QUIET spends them here */
    tex_async.reads = tex_async.taken = 0; tex_async.max_ms = 0;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    tex_async.ended_n = tex_async.ended_shown = 0;
    tex_async.queued_rows = tex_async.refused_rows = tex_async.dropped = 0;
#endif
    for (unsigned s = 0; s < TEX_ASYNC_SOURCES; s++) tex_async.fd[s] = -1;
    if (!(tex_async.stack = memalign(32, TEX_ASYNC_STACK))) { printf("TEX async: no thread (no heap for its stack): in-play pictures read in the frame\n"); return; }
    for (unsigned i = 0; i < TEX_ASYNC_STACK / 4u; i++) tex_async.stack[i] = STACK_PEAK_PATTERN;
    for (unsigned s = 0; s < TEX_ASYNC_SOURCES; s++) if (tex_async.path[s][0]) tex_async.fd[s] = sh4der_asset_open(tex_async.path[s], O_RDONLY);   /* here, never on the reader's stack */
    kthread_attr_t attr = { .create_detached = false, .stack_size = TEX_ASYNC_STACK, .stack_ptr = tex_async.stack, .prio = TEX_ASYNC_PRIO, .label = "tex_async" };
    tex_async.thd = thd_create_ex(&attr, tex_async_main, NULL);
    if (!tex_async.thd) {
        free(tex_async.stack); tex_async.stack = NULL;
        for (unsigned s = 0; s < TEX_ASYNC_SOURCES; s++) if (tex_async.fd[s] >= 0) { fs_close(tex_async.fd[s]); tex_async.fd[s] = -1; }
        printf("TEX async: no thread: in-play pictures read in the frame\n");
    }
}

/* Before a load or the unload: the read in flight ends, the thread goes, unread and untaken buffers are freed. */
static void tex_async_stop(void) {
    if (!tex_async.thd) return;
    tex_async.quit = 1;
    sem_signal(&tex_async.wake);
    thd_join(tex_async.thd, NULL);
    tex_async.thd = NULL;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    if (tex_async.dropped)
        printf("TEX async: %u finished reads given up for a free slot\n", tex_async.dropped);
#endif
    if (tex_async.reads) printf("TEX async: %u reads, %u pictures taken, slowest %lu ms; stack %lu of %lu B used%s\n", tex_async.reads, tex_async.taken, (unsigned long)tex_async.max_ms,
                                (unsigned long)stack_peak_used(tex_async.stack, TEX_ASYNC_STACK), (unsigned long)TEX_ASYNC_STACK,
                                stack_peak_painted(tex_async.stack) ? "" : " (FULL: it overflowed)");   /* one summary per run with reads, every serial tier; the high-water mark */
    free(tex_async.stack); tex_async.stack = NULL;
    for (unsigned s = 0; s < TEX_ASYNC_SOURCES; s++) if (tex_async.fd[s] >= 0) { fs_close(tex_async.fd[s]); tex_async.fd[s] = -1; }
    for (unsigned i = 0; i < TEX_ASYNC_SLOTS; i++) { free(tex_async.req[i].buf); tex_async.req[i].buf = NULL; tex_async.req[i].state = TA_FREE; }
}

#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
/* Full serial only: the first requests queued, refused, and the first reads that ended. */
static void tex_async_rows(int entry, uint32_t size, int queued, int refused) {
    if (!serial_verbose)
        return;
    if (queued && tex_async.queued_rows < TEX_ASYNC_ROWS) {
        tex_async.queued_rows++;
        unsigned long tag = 0;
        const char *name = tex_async_name(entry, &tag);
        printf("TEX async: queued entry %d (tag %lu %s), %lu B\n", (int)entry, tag, name,
               (unsigned long)size);
    }
    if (refused && tex_async.refused_rows < TEX_ASYNC_ROWS) {
        tex_async.refused_rows++;
        printf("TEX async: entry %d not queued (no free slot or heap), %lu KB heap free\n",
               (int)entry, (unsigned long)(sys_free_ram() / 1024u));
    }
    tex_async_end_t shown[TEX_ASYNC_ROWS];
    unsigned n = 0;
    mutex_lock(&tex_async.lock);
    while (tex_async.ended_shown < tex_async.ended_n)
        shown[n++] = tex_async.ended[tex_async.ended_shown++];
    mutex_unlock(&tex_async.lock);
    for (unsigned i = 0; i < n; i++) {
        unsigned long tag = 0;
        const char *name = tex_async_name(shown[i].entry, &tag);
        printf("TEX async: read of entry %d (tag %lu %s) %s after %lu ms\n",
               (int)shown[i].entry, tag, name, shown[i].ok ? "ended" : "FAILED",
               (unsigned long)shown[i].ms);
    }
}
#else
#define tex_async_rows(entry, size, queued, refused) ((void)0)
#endif

/* Called with the lock held, when no slot is free: the oldest finished read nobody took gives
   its slot up (its picture is read again when asked for). -1 when there is none. */
static int tex_async_drop_ready(void) {
    int oldest = -1;
    for (unsigned i = 0; i < TEX_ASYNC_SLOTS; i++) {
        if (tex_async.req[i].state != TA_READY)
            continue;
        if (oldest < 0 || (int32_t)(tex_async.req[i].t0_ms - tex_async.req[oldest].t0_ms) < 0)
            oldest = (int)i;
    }
    if (oldest < 0)
        return -1;
    free(tex_async.req[oldest].buf);
    tex_async.req[oldest].buf = NULL;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    tex_async.dropped++;
#endif
    tex_async.req[oldest].state = TA_FREE;
    return oldest;
}

/* The draw's ask for an entry not in VRAM. A source whose file did not open is read in the frame, as before. 1: queued or still reading (draw without it this frame); 0: the thread is not running or the read failed (the caller
 * reads it in the frame, as before: a failed read is retried there, its own rules). A full queue or a short heap is 1: asked again next frame. */
static int tex_async_want(int entry, unsigned src, uint32_t off, uint32_t size) {
    if (!tex_async.thd || src >= TEX_ASYNC_SOURCES || tex_async.fd[src] < 0) return 0;
    int found = -1, free_slot = -1, wake = 0, failed = 0;
    mutex_lock(&tex_async.lock);
    for (unsigned i = 0; i < TEX_ASYNC_SLOTS; i++) {
        if (tex_async.req[i].state != TA_FREE && tex_async.req[i].entry == entry) { found = (int)i; break; }
        if (tex_async.req[i].state == TA_FREE && free_slot < 0) free_slot = (int)i;
    }
    if (found < 0 && free_slot < 0)
        free_slot = tex_async_drop_ready();
    if (found >= 0) {
        tex_async_req_t *r = &tex_async.req[found];
        if (r->state == TA_FAILED) { r->state = TA_FREE; failed = 1; }
        else if (r->state == TA_READY) found = -2;   /* taken below by the caller (tex_async_take) */
    } else if (free_slot >= 0 && sys_free_ram() >= TEX_ASYNC_RAM_FLOOR + size) {
        tex_async_req_t *r = &tex_async.req[free_slot];
        r->entry = entry; r->src = (uint8_t)src; r->off = off; r->size = size; r->buf = NULL; r->ms = 0;
        r->t0_ms = (uint32_t)timer_ms_gettime64();
        r->state = TA_QUEUED;
        wake = 1;
    }
    mutex_unlock(&tex_async.lock);
    if (wake) sem_signal(&tex_async.wake);
    tex_async_rows(entry, size, wake, found == -1 && !wake);
    return found == -2 ? 0 : !failed;
}

/* The read bytes of an entry, or NULL; the caller frees them. ms: the time from the ask to the end of the read. */
static void *tex_async_take(int entry, uint32_t *ms) {
    void *buf = NULL;
    if (!tex_async.thd) return NULL;
    mutex_lock(&tex_async.lock);
    for (unsigned i = 0; i < TEX_ASYNC_SLOTS; i++)
        if (tex_async.req[i].state == TA_READY && tex_async.req[i].entry == entry) {
            buf = tex_async.req[i].buf; *ms = tex_async.req[i].ms;
            tex_async.taken++; if (*ms > tex_async.max_ms) tex_async.max_ms = *ms;   /* the summary at the stop */
            tex_async.req[i].buf = NULL; tex_async.req[i].state = TA_FREE;
            break;
        }
    mutex_unlock(&tex_async.lock);
    if (buf) sem_signal(&tex_async.wake);   /* a ready slot freed: the next queued read may start */
    return buf;
}
/* The RAM copy of the play's first-use pictures (decision 2026-12-11): read at the end of the load while the heap keeps its floor free (a match 1 MB, the campaign 2 MB, plus
 * TEX_RAM_MARGIN), uploaded from RAM the first time one is drawn (no disc in play) and kept, so a picture whose VRAM goes comes back from it. What does not fit goes through the
 * reader thread above. level.c tex_ram_fill fills it. */
#define TEX_RAM_MARGIN (256u * 1024u)
static struct {
    uint8_t *block;      /* one memalign(32): the index (entry and offset pairs), then the pictures */
    int32_t *entry;      /* ascending */
    uint32_t *off;       /* into block; UINT32_MAX: its read failed */
    uint32_t n, bytes;
} tex_ram;

/* An entry's RAM copy, or NULL. */
static const void *tex_ram_bytes(int entry) {
    uint32_t lo = 0, hi = tex_ram.n;
    while (lo < hi) { const uint32_t m = (lo + hi) / 2u; if (tex_ram.entry[m] < entry) lo = m + 1u; else hi = m; }
    return lo < tex_ram.n && tex_ram.entry[lo] == entry && tex_ram.off[lo] != UINT32_MAX ? tex_ram.block + tex_ram.off[lo] : NULL;
}
static void tex_ram_drop(void) { free(tex_ram.block); dce_memset(&tex_ram, 0, sizeof(tex_ram)); }
#endif

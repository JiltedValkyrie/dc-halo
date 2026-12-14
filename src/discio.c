/* Disc reads: see discio.h. */
#include <sys/stat.h>
#include "discio.h"
#include "asset_open.h"
#include "io_prof.h"   /* the IO tab: time on the game thread inside disc calls (docs/plans/FEATURE_GAPS.md F127) */
#include "dce_mem.h"
#if defined(_arch_dreamcast) || defined(DISCIO_REAL)
#include <string.h>
#if defined(_arch_dreamcast)
#include <stdbool.h>
#include <dc/cdrom.h>
#include <kos/thread.h>
#include <arch/timer.h>
#include "gd_read.h"
#endif

#define DISC_SECTOR 2048u
#define DISC_BOUNCE 16384u   /* 8 sectors: a misaligned destination streams through this in order */

disc_stats_t disc_stats;
#ifdef _arch_dreamcast
io_prof_t io_prof;   /* the one IO account (io_prof.h): bss, about 0.9 KB */
#endif
#if DISC_UNBUFFERED
static uint8_t bounce[DISC_BOUNCE] __attribute__((aligned(32)));
#endif

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER && defined(_arch_dreamcast)
/* F15.a (b5 log: Hitch 'ai 306 io 306 files 306' at the first frames after the human's death, 324 / 366 ms): which file a read in play waits on. The last
 * eight opens by FILE pointer; a read or open of 25 ms or more once a frame has run names its file. At most six rows a boot (serial 1 KB = 94 ms), 8 x 36 B bss, MP ELF only. */
#define SLOW_MS_US 25000u
#define SLOW_ROWS 6u
static struct { const FILE *f; char name[28]; } recent[8];
static unsigned recent_at, slow_said;
static void slow_note(const char *what, const FILE *f, const char *path, uint32_t us, size_t bytes) {
    if (slow_said >= SLOW_ROWS || !io_prof.win.frames) return;
    slow_said++;
    if (!path) for (unsigned i = 0; i < 8; i++) if (recent[i].f == f) { path = recent[i].name; break; }
    printf("IO SLOW %s %s %lu ms %lu B\n", what, path ? path : "(opened at the load)", (unsigned long)(us / 1000u), (unsigned long)bytes);
}
#endif

FILE *disc_fopen(const char *path, const char *mode) {
    const uint64_t io_t = IO_T0();
    FILE *f = sh4der_asset_fopen(path, mode);
    io_open_done(io_ctx_cur(), io_t);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER && defined(_arch_dreamcast)
    if (f) {
        const size_t n = strlen(path), skip = n > 27 ? n - 27 : 0;
        recent[recent_at].f = f; dce_memcpy(recent[recent_at].name, path + skip, n - skip + 1); recent_at = (recent_at + 1) & 7u;
        const uint32_t us = (uint32_t)(IO_NOW() - io_t);
        if (us >= SLOW_MS_US) slow_note("open", f, path, us, 0);
    }
#endif
    if (!f)
        return NULL;
    disc_stats.opens++;
#if DISC_UNBUFFERED
    if (mode[0] == 'r' && !strchr(mode, '+'))
        setvbuf(f, NULL, _IONBF, 0);   /* before any read: each fread goes to iso_read with the caller's buffer */
#endif
    return f;
}

static size_t disc_fread_impl(void *dst, size_t size, size_t count, FILE *f) {
    disc_stats.reads++;
#if !DISC_UNBUFFERED
    const size_t got = fread(dst, size, count, f);
    disc_stats.bytes += (uint64_t)got * size;
    return got;
#else
    const size_t n = size * count;
    if (!n)
        return 0;
    if (n < DISC_SECTOR) {   /* small reads: KOS's sector cache */
        const size_t got = fread(dst, size, count, f);
        disc_stats.bytes += (uint64_t)got * size;
        return got;
    }
    uint8_t *p = dst;
    size_t done = 0;
    const long pos = ftell(f);
    size_t head = pos < 0 ? 0 : (DISC_SECTOR - (size_t)pos % DISC_SECTOR) % DISC_SECTOR;
    if (head > n)
        head = n;
    if (head && (done = fread(p, 1, head, f)) != head)
        goto out;
#if defined(_arch_dreamcast)   /* #435: the campaign ELF too (c20_3.dcm ends 4 B short of a sector, c20 ambient.bin 24 B); it was MP only */
    /* F-MP-DISC-TAIL: a read ending in the last 31 B of a sector can end a KOS stream on its own under-32 B tail request (fs_iso9660.c iso_read), which never came back
     * (Lockout's .dcn, 8,168 B, Flycast, every load). A misaligned destination goes sector by sector through KOS's cache, no stream. */
    /* The read really ends at end of file when it asks past it: judge that end. models.pak's last 8 KiB request stopped 28 B short of a sector and hung the native data check. */
    size_t end = pos < 0 ? 0 : (size_t)pos + n;
    { struct stat st; if (pos >= 0 && !fstat(fileno(f), &st) && st.st_size > 0 && (size_t)st.st_size < end) end = (size_t)st.st_size; }
    if (pos >= 0 && end % DISC_SECTOR > DISC_SECTOR - 32u) {
        /* Only the last sector goes by KOS's cache: everything before it still streams, up to the whole sector below that real end. Not n: a request past end of file
         * would stream to end of file and end on the tail request (review 2026-11-09 S1, an 8 KiB chunk with under ~6 KiB left). */
        const size_t whole = end - end % DISC_SECTOR, at = (size_t)pos + done;
        size_t stream = whole > at ? whole - at : 0;
        while (stream) {
            size_t want = stream;
            if (!((uintptr_t)(p + done) & 31u)) { const size_t got = fread(p + done, 1, want, f); done += got; if (got != want) goto out; break; }
            if (want > DISC_BOUNCE) want = DISC_BOUNCE;
            const size_t got = fread(bounce, 1, want, f);
            dce_memcpy(p + done, bounce, got);
            done += got;
            stream -= got;
            disc_stats.bounced++;
            if (got != want) goto out;
        }
        while (done < n) {
            size_t want = n - done;
            if (want > DISC_BOUNCE - 1u) want = DISC_BOUNCE - 1u;
            const size_t got = fread(bounce + 1, 1, want, f);
            dce_memcpy(p + done, bounce + 1, got);
            done += got;
            disc_stats.bounced++;
            if (got != want) break;
        }
        goto out;
    }
#endif
    while (done < n) {   /* from here the file position is on a sector boundary */
        size_t want = n - done;
        if (!((uintptr_t)(p + done) & 31u)) {
            done += fread(p + done, 1, want, f);
            break;
        }
        if (want > DISC_BOUNCE)
            want = DISC_BOUNCE;
        const size_t got = fread(bounce, 1, want, f);
        dce_memcpy(p + done, bounce, got);
        done += got;
        disc_stats.bounced++;
        if (got != want)
            break;
    }
out:
    disc_stats.bytes += done;
    return done / size;
#endif
}

#if defined(_arch_dreamcast)
/* F-MP-DISC-RETRY: KOS iso_read fails a read with EIO when it finds its own last stream request still marked in progress (cdrom_stream_request, "Previous DMA
 * request"): a read under 32 B on the stream fd (fs_iso9660.c) asks without blocking and polls the transfer count, the flag clears later, in the G1 interrupt, so the
 * next request on that stream can come first. Which reads meet it follows the heap's alignment (only a 32 B aligned destination starts a stream).
 * Two layers. The link wraps cdrom_stream_request (both ELFs): every reader, also the raw freads of the files that stream (sfx.c, audio.c, aivox.c), waits for the interrupt
 * and asks again, no EIO. disc_fread_retry below is for any other failed read of a routed file: it has moved the file position, so go back, wait, ask again. A true
 * read error still fails after the tries. The wrap is in both ELFs; disc_fread_retry is MP only. */
#define DISC_RETRIES 8u
#define DISC_STREAM_TRIES 500u   /* 2 ms each: up to 1 s for the G1 interrupt (Carousel guest, load under other work: 8 tries, 16 ms, was too short and the load failed) */
#define DISC_RETRY_ROWS 6u
#define DISC_STREAM_LATE_US 2000000u   /* a transfer still running this late prints a row */
static unsigned disc_retry_rows;

/* A request that does not block returns with its transfer still running (iso_read then
   polls it): the GD-ROM read bracket stays shut until the transfer has ended. */
static void stream_transfer_wait(size_t size) {
    const uint64_t t0 = timer_us_gettime64();
    int said = 0;
    while (cdrom_stream_progress(NULL) == 1) {
        if (!said && timer_us_gettime64() - t0 >= DISC_STREAM_LATE_US) {
            said = 1;
            printf("DISC DMA: a %lu B stream transfer still runs after %u s\n",
                   (unsigned long)size, DISC_STREAM_LATE_US / 1000000u);
        }
        thd_pass();
    }
}

int __real_cdrom_stream_request(void *buffer, size_t size, bool block);
int __wrap_cdrom_stream_request(void *buffer, size_t size, bool block);
int __wrap_cdrom_stream_request(void *buffer, size_t size, bool block) {
    if (vram_gd_read_begin())
        return ERR_TIMEOUT;   /* a PVR copy kept the channel: no transfer was started */
    int rv = __real_cdrom_stream_request(buffer, size, block);
    for (unsigned i = 0; rv == ERR_SYS && i < DISC_STREAM_TRIES; i++) {
        if (disc_retry_rows < DISC_RETRY_ROWS) {
            disc_retry_rows++;
            printf("DISC RETRY stream request %lu B, try %u\n", (unsigned long)size, i + 1);
        }
        thd_sleep(2);
        rv = __real_cdrom_stream_request(buffer, size, block);
    }
    if (rv == ERR_OK && !block)
        stream_transfer_wait(size);
    vram_gd_read_end();
    return rv;
}
#endif

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER && defined(_arch_dreamcast)
static size_t disc_fread_retry(void *dst, size_t size, size_t count, FILE *f) {
    const long pos = ftell(f);
    size_t got = disc_fread_impl(dst, size, count, f);
    for (unsigned i = 0; got != count && ferror(f) && pos >= 0 && i < DISC_RETRIES; i++) {
        if (disc_retry_rows < DISC_RETRY_ROWS) {
            disc_retry_rows++;
            printf("DISC RETRY read at %ld, %lu B, try %u\n", pos,
                   (unsigned long)(size * count), i + 1);
        }
        clearerr(f);
        thd_sleep(2);
        if (fseek(f, pos, SEEK_SET)) break;
        got = disc_fread_impl(dst, size, count, f);
    }
    return got;
}
#define disc_fread_impl disc_fread_retry
#endif

size_t disc_fread(void *dst, size_t size, size_t count, FILE *f) {
    const uint64_t io_t = IO_T0();
    const size_t got = disc_fread_impl(dst, size, count, f);
    io_read_done(io_ctx_cur(), io_t, (uint32_t)(got * size));
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER && defined(_arch_dreamcast)
    { const uint32_t us = (uint32_t)(IO_NOW() - io_t); if (us >= SLOW_MS_US) slow_note("read", f, NULL, us, got * size); }
#endif
    return got;
}
#endif

/* Disc reads: see discio.h. */
#include "discio.h"
#include "io_prof.h"   /* the IO tab: time on the game thread inside disc calls (docs/plans/FEATURE_GAPS.md F127) */
#if defined(_arch_dreamcast) || defined(DISCIO_REAL)
#include <string.h>

#define DISC_SECTOR 2048u
#define DISC_BOUNCE 16384u   /* 8 sectors: a misaligned destination streams through this in order */

disc_stats_t disc_stats;
#ifdef _arch_dreamcast
io_prof_t io_prof;   /* the one IO account (io_prof.h): bss, about 0.9 KB */
#endif
#if DISC_UNBUFFERED
static uint8_t bounce[DISC_BOUNCE] __attribute__((aligned(32)));
#endif

FILE *disc_fopen(const char *path, const char *mode) {
    const uint64_t io_t = IO_T0();
    FILE *f = fopen(path, mode);
    io_open_done(io_ctx_cur(), io_t);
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
    while (done < n) {   /* from here the file position is on a sector boundary */
        size_t want = n - done;
        if (!((uintptr_t)(p + done) & 31u)) {
            done += fread(p + done, 1, want, f);
            break;
        }
        if (want > DISC_BOUNCE)
            want = DISC_BOUNCE;
        const size_t got = fread(bounce, 1, want, f);
        memcpy(p + done, bounce, got);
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

size_t disc_fread(void *dst, size_t size, size_t count, FILE *f) {
    const uint64_t io_t = IO_T0();
    const size_t got = disc_fread_impl(dst, size, count, f);
    io_read_done(io_ctx_cur(), io_t, (uint32_t)(got * size));
    return got;
}
#endif

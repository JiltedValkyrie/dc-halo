/* F-MP-DISC-RETRY (tests/test_discio_retry.py): src/discio.c as the MP ELF builds it, against a model of KOS fs_iso9660.c iso_read over cdrom.c cdrom_stream_request, under
 * the stdio calls discio.c makes, as newlib answers them on the unbuffered stream disc_fopen leaves (fread goes straight to read with the caller's buffer, an error sets
 * the error bit, glibc's own unbuffered stdio reads a byte at a time so it cannot stand in). The model has the real rule: a read under 32 B on the stream fd asks without blocking and returns once the
 * count is done, the in-progress flag stays set until an interrupt, here the next thd_sleep. Every request while it is set fails ("Previous DMA request") and iso_read says EIO.
 * Usage: discio_retry_test {raw|routed|wrapped-raw|dead|tail}. Prints reads and failures, exit 0 if the bytes came back right.
 * tail (F-MP-DISC-TAIL): reads near and past the end of a file whose end falls in the last 31 B of a sector. tail_hangs counts stream tail requests (under 32 B, no
 * block) staged in the last 32 B of a sector, the request that never came back in KOS; the guard must keep them at 0. */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <dc/cdrom.h>
#include <arch/timer.h>
#include <kos/thread.h>

/* Host stand-in for SH4DER-PVR's file opener: this test never opens a file through it. */
FILE *sh4der_asset_fopen(const char *path, const char *mode) {
    return fopen(path, mode);
}

#define SIZE 65536u
static uint8_t disc[SIZE];
static size_t pos, fsize = SIZE;   /* the one file: disc[0, fsize) */
static int streaming, stream_part, in_progress, use_wrap, dead;
static uint8_t stream_data[32];
static unsigned failed_requests, sleeps, tail_hangs;

int __real_cdrom_stream_request(void *buffer, size_t size, bool block);
int __wrap_cdrom_stream_request(void *buffer, size_t size, bool block);

int __real_cdrom_stream_request(void *buffer, size_t size, bool block) {
    if (in_progress || dead) { failed_requests++; return ERR_SYS; }
    memcpy(buffer, disc + (pos & ~(size_t)31), size);   /* the stream's next bytes */
    if (!block) in_progress = 1;
    return 0;
}

static int request(void *buffer, size_t size, bool block) {
    return use_wrap ? __wrap_cdrom_stream_request(buffer, size, block) : __real_cdrom_stream_request(buffer, size, block);
}

/* fs_iso9660.c iso_read: same branches, disc bytes in place of the sector cache */
static long model_read(void *buf, size_t bytes) {
    uint8_t *out = buf;
    long rv = 0;
    while (bytes > 0) {
        size_t toread = pos >= fsize ? 0 : bytes > fsize - pos ? fsize - pos : bytes;
        if (!toread) break;
        if (stream_part > 0) {
            const size_t avail = 32u - (size_t)stream_part, given = toread > avail ? avail : toread;
            memcpy(out, stream_data + stream_part, given);
            stream_part = (int)((stream_part + given) & 31u);
            out += given; pos += given; bytes -= given; rv += (long)given; toread -= given;
            if (!toread) continue;
        }
        size_t thissect = 2048u - pos % 2048u;
        if (!(thissect & 31u) && toread >= 32u && !((uintptr_t)out & 31u) && (streaming || thissect == 2048u)) {
            streaming = 1;
            toread &= ~(size_t)31;
            if (request(out, toread, true)) goto fail;
        } else if (streaming && toread < 32u) {
            if (toread > thissect) toread = thissect;
            if (pos % 2048u >= 2016u) tail_hangs++;   /* staged in a sector's last 32 B: KOS never returns (F-MP-DISC-TAIL) */
            if (request(stream_data, 32u, false)) goto fail;
            memcpy(out, stream_data, toread);
            stream_part = (int)(toread & 31u);
        } else {
            streaming = 0; stream_part = 0;   /* a sector cache read stops the stream */
            if (toread > thissect) toread = thissect;
            memcpy(out, disc + pos, toread);
        }
        out += toread; pos += toread; bytes -= toread; rv += (long)toread;
    }
    return rv;
fail:
    errno = EIO;
    return -1;
}

static int error_bit;
static size_t model_fread(void *dst, size_t size, size_t count, FILE *f) {
    (void)f;
    const long got = model_read(dst, size * count);
    if (got < 0) { error_bit = 1; return 0; }
    return (size_t)got / size;
}
static int model_fseek(FILE *f, long offset, int whence) {
    (void)f; (void)whence;   /* SEEK_SET: all discio.c asks */
    if ((size_t)offset != pos) { streaming = 0; stream_part = 0; }
    pos = (size_t)offset;
    return 0;
}
static long model_ftell(FILE *f) { (void)f; return (long)pos; }
static int model_ferror(FILE *f) { (void)f; return error_bit; }
static void model_clearerr(FILE *f) { (void)f; error_bit = 0; }
static int model_fstat(int fd, struct stat *st) { (void)fd; memset(st, 0, sizeof *st); st->st_size = (off_t)fsize; return 0; }
#define fread model_fread
#define fseek model_fseek
#define ftell model_ftell
#undef ferror
#define ferror model_ferror
#undef clearerr
#define clearerr model_clearerr
#define fstat(fd, st) model_fstat(fd, st)
#include "discio.c"
#undef fread
/* The GD-ROM read bracket the stream wrap calls: each begin is ended. */
static int gd_open;
int vram_gd_read_begin(void) { gd_open++; return 0; }
void vram_gd_read_end(void) { gd_open--; }

static uint8_t buffer[16384 + 64] __attribute__((aligned(32)));
static size_t expect_at;
static unsigned wrong;

static size_t step(FILE *f, size_t n, int routed) {
    memset(buffer, 0, sizeof buffer);
    const size_t got = routed ? disc_fread(buffer, 1, n, f) : model_fread(buffer, 1, n, f);
    if (got == n && memcmp(buffer, disc + expect_at, n)) wrong++;
    if (got == n) expect_at += n;
    return got;
}

/* F-MP-DISC-TAIL cases: file end 28 B short of a sector, as bloodgulch models.pak (14,308 = 6 x 2,048 + 2,020); plain_end ends mid-sector (control). */
static const struct { const char *name; size_t fsize, at, n; } tail_cases[] = {
    { "inside", 14308, 0, 2 * 2048 + 2030 },          /* ends in a sector's last 31 B before end of file */
    { "at_eof", 14308, 4096, 10212 },                 /* ends exactly at end of file */
    { "past_100", 14308, 4096, 10212 + 100 },         /* under 1 sector past */
    { "past_2030", 14308, 4096, 10212 + 2030 },       /* under 1 sector past, more than the last sector's 2,020 B */
    { "past_5000", 14308, 4096, 10212 + 5000 },       /* over 1 sector past */
    { "larger_than_left", 14308, 14308 - 5000, 8192 }, /* an 8 KiB chunk with 5,000 B left, misaligned start */
    { "plain_end", 13288, 4096, 9192 + 3000 },        /* end of file mid-sector: no guard */
};

static int tail_mode(FILE *f) {
    unsigned bad = 0, hangs = 0;
    use_wrap = 1;   /* the MP ELF links the wrap */
    for (unsigned c = 0; c < sizeof tail_cases / sizeof tail_cases[0]; c++)
        for (size_t off = 0; off <= 4; off += 4) {   /* 32 B aligned destination streams direct, misaligned through the bounce */
            fsize = tail_cases[c].fsize; pos = tail_cases[c].at; streaming = stream_part = in_progress = error_bit = 0;
            const unsigned hangs0 = tail_hangs;
            const size_t n = tail_cases[c].n, expect = n < fsize - pos ? n : fsize - pos;
            memset(buffer, 0, sizeof buffer);
            const size_t got = disc_fread(buffer + off, 1, n, f);
            const int wrong_bytes = got != expect || memcmp(buffer + off, disc + tail_cases[c].at, expect);
            printf("case %s dst=%lu got=%lu expect=%lu wrong=%d tail_hangs=%u\n", tail_cases[c].name, (unsigned long)off, (unsigned long)got, (unsigned long)expect,
                   wrong_bytes, tail_hangs - hangs0);
            bad += (unsigned)wrong_bytes;
            hangs += tail_hangs - hangs0;
        }
    printf("tail wrong=%u tail_hangs=%u\n", bad, hangs);
    return bad || hangs;
}

int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : "routed";
    const int routed = !strcmp(mode, "routed") || !strcmp(mode, "dead");
    use_wrap = !strcmp(mode, "wrapped-raw");
    dead = !strcmp(mode, "dead");
    for (unsigned i = 0; i < SIZE; i++) disc[i] = (uint8_t)(i * 2654435761u >> 13);
    FILE *const f = stdin;   /* a token: the model has one file */
    if (!strcmp(mode, "tail")) return tail_mode(f);
    /* what a pak's rows do: a stream start, two short reads inside one 32 B stage, then the next request. Twice, then a short read straight after a stage ran out. */
    static const size_t pattern[] = { 64, 16, 16, 64, 16, 16, 8, 24, 2048 };
    unsigned short_reads = 0;
    for (unsigned i = 0; i < sizeof pattern / sizeof pattern[0]; i++) {
        if (step(f, pattern[i], routed) != pattern[i]) { short_reads++; break; }
    }
    printf("%s short=%u wrong=%u failed_requests=%u sleeps=%u at=%lu\n", mode, short_reads, wrong, failed_requests, sleeps, (unsigned long)expect_at);
    if (gd_open) {
        printf("FAIL: %d GD-ROM read brackets left open\n", gd_open);
        return 1;
    }
    return short_reads || wrong;
}

/* The fixture's KOS calls discio.c reaches */
void thd_sleep(unsigned ms) { (void)ms; sleeps++; in_progress = 0; }   /* the G1 interrupt ran */
void thd_pass(void) { in_progress = 0; }
int cdrom_stream_progress(size_t *size) {
    if (size)
        *size = 0;
    return in_progress;
}
uint64_t timer_us_gettime64(void) { return 0; }

/* Sector-staged reads of a pak entry for the campaign audio streams (docs/archive/audio/AUDIO.md "Real hardware: stream margins", 07_audio_readahead). Portable (stdio only), host
 * tested by tests/streamread_test.c.
 *
 * A KOS iso9660 file opened with fopen reads through a 512 byte stdio buffer, so every 2 KB sector of a refill is its own single-sector GD-ROM command (and each one
 * that misses the sector cache aborts the disc's CD stream: fs_iso9660.c bread_cache). Only a read straight into a 32 byte aligned buffer from a sector boundary takes
 * KOS's multi-sector path (iso_read, `read_loop`; docs/archive/campaign/DISC_LOAD_PLAN.md, src/discio.h). This reader keeps one such buffer per stream, the STAGE: whole sectors from
 * a sector boundary into the aligned stage with one fread of an unbuffered file, and hands out views into it. An 8 KB refill that took 4 commands (8 for a stereo
 * source) is now half of one command, 16 KB at a time, and the next refill needs no disc at all.
 *
 * The stage covers file bytes [base, base + len). A view of any offset inside it costs nothing; an offset outside refills it from that offset's own sector, which is
 * where a sequential reader always lands (the stage ends on a sector boundary), so one clip is read once, front to back, never the same sector twice except the first
 * (a clip does not start on a sector boundary: its first sector is read whole). `limit` stops the reads at the end of the clip's last sector, never at the next clip. */
#ifndef DCE_STREAMREAD_H
#define DCE_STREAMREAD_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "io_prof.h"   /* the IO tab: the stage read is the voice stream's disc read (no-ops off the console) */

#define SREAD_SECTOR 2048u

typedef struct {
    FILE *file;
    uint8_t *stage;          /* 32 byte aligned, cap bytes */
    uint32_t cap;            /* a multiple of SREAD_SECTOR */
    uint32_t base, len;      /* the stage holds file bytes [base, base + len); base is on a sector boundary, len 0 when empty */
    uint32_t limit;          /* no read reaches this file offset or past it */
    long at;                 /* the file position after the last read, -1 unknown */
    uint32_t reads, bytes;   /* freads of the stage and the bytes they returned */
    int failed;              /* a seek or a read failed, or the file is shorter than limit */
} sread_t;

static inline void sread_open(sread_t *r, FILE *f, uint8_t *stage, uint32_t cap, uint32_t limit) {
    *r = (sread_t){ .file = f, .stage = stage, .cap = cap, .limit = limit, .at = -1 };
}

/* The bytes of the file from `offset`: a pointer into the stage and how many follow contiguously (at least 1). Refills the stage first when `offset` is outside it.
 * NULL when there is nothing at `offset` (at or past the limit) or the read failed (failed is then set). */
static inline const uint8_t *sread_view(sread_t *r, uint32_t offset, size_t *avail) {
    if (r->failed || !r->file || !r->stage || !r->cap) return NULL;
    if (!(r->len && offset >= r->base && offset - r->base < r->len)) {
        const uint32_t base = offset - offset % SREAD_SECTOR;
        if (base >= r->limit) return NULL;
        uint32_t want = r->cap;
        if (want > r->limit - base) want = r->limit - base;
        r->len = 0;   /* the stage is invalid until the read has completed */
        if (r->at != (long)base) {
            if (fseek(r->file, (long)base, SEEK_SET)) { r->failed = 1; r->at = -1; return NULL; }
            r->at = (long)base;
        }
        const uint64_t io_t = IO_T0();
        const size_t got = fread(r->stage, 1, want, r->file);
        io_read_done(IOS_DIALOGUE, io_t, (uint32_t)got);
        r->reads++;
        r->bytes += (uint32_t)got;
        r->at = got == want ? (long)base + (long)got : -1;   /* after a short read the position is not known */
        if (got != want) r->failed = 1;                      /* the file is shorter than the index says */
        r->base = base;
        r->len = (uint32_t)got;
        if (r->failed || !(offset - base < got)) return NULL;
    }
    *avail = r->len - (offset - r->base);
    return r->stage + (offset - r->base);
}

#endif

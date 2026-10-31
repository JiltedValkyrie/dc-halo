/* Disc reads (docs/archive/campaign/DISC_LOAD_PLAN.md D1). KallistiOS's iso9660 reports st_blksize 512 (fs_iso9660.c iso_stat), so a plain fopen stream
 * reads through a 512 B stdio buffer and every 2 KB sector becomes its own single-sector GD-ROM command (iso_read -> bdread). Only a read
 * straight into a 32 B aligned buffer from a sector boundary takes KOS's multi-sector DMA / CD stream path. disc_fopen opens a read stream
 * unbuffered; disc_fread reads the head of a range up to the next sector boundary through KOS's sector cache, the rest straight into the
 * caller's buffer when it is 32 B aligned, else through an aligned bounce buffer.
 * Dreamcast I/O only: OpenCE reads its map from the Z: copy (cache_files_windows.c:849 cache_file_read); nothing here changes what is read.
 * -DDISC_UNBUFFERED=0 restores plain fopen + fread (the counters still count). Streams (music, dialogue, sfx clip paks, video) keep their own
 * fopen. disc_stats feeds the LOADTIME rows (level.c load_phase). */
#ifndef HALO_DISCIO_H
#define HALO_DISCIO_H
#include <stdint.h>
#include <stdio.h>

#ifndef DISC_UNBUFFERED
#define DISC_UNBUFFERED 1
#endif

typedef struct {
    uint32_t opens;     /* disc_fopen calls that opened a file */
    uint32_t reads;     /* disc_fread calls */
    uint32_t bounced;   /* bounce buffer fills (destination not 32 B aligned) */
    uint64_t bytes;     /* bytes disc_fread returned */
} disc_stats_t;

#if defined(_arch_dreamcast) || defined(DISCIO_REAL)
extern disc_stats_t disc_stats;
FILE *disc_fopen(const char *path, const char *mode);
size_t disc_fread(void *dst, size_t size, size_t count, FILE *f);
#else
/* Host builds (tests): plain stdio, nothing counted. */
static disc_stats_t disc_stats __attribute__((unused));
static inline FILE *disc_fopen(const char *path, const char *mode) { return fopen(path, mode); }
static inline size_t disc_fread(void *dst, size_t size, size_t count, FILE *f) { return fread(dst, size, count, f); }
#endif
#endif

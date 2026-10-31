/* Music files streamed from the CD (title music, the DREAMCAST MAGIC tracks, the credits): the file format, a read-ahead ring in main RAM and the margin
 * accounting. Portable (stdio only, no KOS): src/audio.c feeds the AICA stream from it, tests/musicstream_test.c tests it on the host.
 * docs/archive/audio/AUDIO.md "Music streaming for the model viewer (2026-10-22)".
 *
 * DCM1 = 'DCM1' | rate | loop byte | payload bytes, then stereo signed 16-bit little endian PCM (16 byte header, what the title music and the credits were).
 * DCM2 = 'DCM2' | rate | loop byte | payload bytes | data offset (a multiple of 2048, 2048 for every file the tools write), the payload starts on a disc
 *        sector, so the first read of a track and every later one is a whole sector run (discio.h: only reads from a sector boundary take KOS's multi-sector
 *        path; a DCM1 payload at byte 16 pays a head sector through the sector cache). A DCM1 file still plays.
 * Play order: byte 0 to the end, then from the loop byte again, for ever (the title music: intro once, then the theme; a track with loop byte 0: whole file). */
#ifndef DCE_MUSICSTREAM_H
#define DCE_MUSICSTREAM_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Kill switch: 0 reads straight from the file into the AICA transfer buffer, as src/audio.c did until 2026-10-22 (no ring, DCM files still parse). */
#ifndef MUSIC_READAHEAD
#define MUSIC_READAHEAD 1
#endif
/* KOS stream buffer per channel (stereo PCM16: SND_STREAM_BUFFER_MAX_PCM16 is 128 KB). 64 KB is what the title music always ran on: half = 0.37 s of 44100 Hz
 * stereo PCM16. 128 KB doubles that for +64 KB main RAM (KOS's separation buffer) and +128 KB AICA RAM; not proven on Demul, so not the default. */
#ifndef MUSIC_BUFFER_KB
#define MUSIC_BUFFER_KB 64
#endif
#define MUSIC_SLOT_BYTES (64u * 1024u)   /* one read: 64 KB = 32 sectors (0.37 s of the 44100 Hz stereo stream) */
#ifndef MUSIC_SLOTS
#define MUSIC_SLOTS 4u                   /* 4 x 64 KB = 256 KB of main RAM = 1.49 s of read-ahead */
#endif
#define MUSIC_RING_BYTES (MUSIC_SLOT_BYTES * MUSIC_SLOTS)
#define MUSIC_PAYLOAD_MAX (100u * 1024u * 1024u)
#define DCM_SECTOR 2048u

typedef struct {
    uint32_t version;        /* 1 or 2 */
    uint32_t rate;           /* 22050, 32000 or 44100 */
    uint32_t loop_byte;      /* payload byte the track restarts from */
    uint32_t payload_bytes;  /* stereo PCM16 bytes */
    uint32_t data_offset;    /* file byte the payload starts at: 16 (DCM1) or the header's field (DCM2) */
} dcm_info_t;

enum { DCM_OK = 0, DCM_SHORT = -1, DCM_MAGIC = -2, DCM_RATE = -3, DCM_LOOP = -4, DCM_SIZE = -5, DCM_OFFSET = -6, DCM_IO = -7 };

/* head: the first min(file size, 2048) bytes. The file must be exactly data offset + payload bytes long (a truncated copy is refused). */
int dcm_parse(const uint8_t *head, size_t head_len, uint64_t file_size, dcm_info_t *out);

/* ---- the margin accounting: the gap between two polls of the stream is the hole the music has to survive ---- */
typedef struct {
    uint32_t half_ms, full_ms;     /* KOS refills a half buffer when it is free: the stream can ride out a gap of about half_ms for sure, never more than full_ms */
    uint64_t last_ms;
    int primed;
    uint32_t polls;
    uint32_t max_gap_ms;           /* longest gap between two polls since the reset */
    uint32_t late_polls;           /* gaps over half_ms: the AICA buffer may have run dry (an underrun the ear can hear) */
    uint32_t dry_polls;            /* gaps over full_ms: it certainly ran dry */
    uint32_t gulps;                /* top-up reads and the longest one in ms */
    uint32_t max_gulp_ms;
    uint32_t ring_misses;          /* the AICA asked for bytes the ring did not hold: a read the poll had to wait for */
    uint32_t reads, unaligned_reads;   /* disc reads of the stream; reads that did not start on a sector (a DCM1 payload, the restart at the loop byte) */
} music_stats_t;

/* Time one half of a KOS stereo PCM16 stream buffer of buffer_bytes per channel lasts at `rate`: half the buffer over the channel's byte rate (rate x 2). */
uint32_t music_half_ms(uint32_t buffer_bytes, uint32_t rate);
void music_stats_reset(music_stats_t *s, uint32_t half_ms, uint32_t full_ms);
void music_stats_skip(music_stats_t *s);   /* the next poll starts a new gap (a track change, a stream restart: a wait the caller chose) */
int music_stats_poll(music_stats_t *s, uint64_t now_ms, uint32_t *gap_ms);   /* 0 in time, 1 late (over half_ms), 2 dry (over full_ms) */
void music_stats_gulp(music_stats_t *s, uint32_t ms);
size_t music_stats_format(const music_stats_t *s, char *out, size_t size);

/* ---- one open track ---- */
typedef struct {
    FILE *file;
    dcm_info_t info;
    uint8_t *mem;                         /* MUSIC_RING_BYTES of read-ahead (32 byte aligned), NULL = no ring: every read goes straight to the caller */
    uint32_t slot_len[MUSIC_SLOTS], slot_used;
    uint32_t first, count;                /* the filled slots, oldest first */
    uint32_t src;                         /* next payload byte to read from the file */
    long file_at;                         /* the FILE position, -1 unknown */
    int failed;
    int once;                             /* 1: play the payload once; past its end music_read returns silence instead of wrapping to the loop byte (the DISCOGRAPHY player) */
    uint64_t consumed;                    /* stream bytes music_read has returned since the open or the last seek (silence after a once end counts) */
    music_stats_t *stats;                 /* may be NULL */
} music_t;

/* Takes the FILE (closed on failure and by music_close). mem may be NULL. Reads the header only; music_prefill fills the ring. */
int music_open(music_t *m, FILE *f, uint8_t *mem, music_stats_t *stats);
int music_probe(FILE *f, dcm_info_t *out);   /* header check of a file, position and ownership untouched afterwards (rewound) */
void music_close(music_t *m);
int music_prefill(music_t *m);               /* fills every free slot; 0 ok */
/* Top-up of the read-ahead: when at least min_free slots are free, reads up to max_fill slots (sequential, whole sectors). Returns the slots read.
 * The steady poll uses (1, 1): one 64 KB read per 64 KB the AICA took, the pattern the title music always had. A load uses (2, 2): one 128 KB read
 * per two slots, so the model pak reads are interrupted half as often. */
uint32_t music_topup(music_t *m, uint32_t min_free, uint32_t max_fill);
/* The next n bytes of the stream (n a multiple of 4), looping at the end. Returns n; on a read error the rest is zeros, m->failed is set, the result is short. */
size_t music_read(music_t *m, void *dst, size_t n);
/* Moves the stream to payload byte `byte` (rounded down to 4, at most the payload size), the ring emptied: call music_prefill after it. Position and consumed follow. */
void music_seek(music_t *m, uint32_t byte);
/* The payload byte being heard: what music_read returned minus lead_bytes (what the AICA buffer still holds), wrapped like the stream (from the loop byte again; a once track stops at the
 * payload size). The DISCOGRAPHY player's clock. */
uint32_t music_position(const music_t *m, uint32_t lead_bytes);

/* The track the viewer cycles to: the next present entry after current (wrapping), or -1 when no other track is present. */
int music_track_next(const uint8_t *present, int count, int current);
/* The track a caller asked for (an OUTPOST page's track, src/outpost_music.h): `wanted` when it is usable, else the title theme (index 0) when that is, else -1. */
int music_track_pick(const uint8_t *usable, int count, int wanted);

#endif

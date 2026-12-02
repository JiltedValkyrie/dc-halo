/*
   SH4DER-PVR: a looping music player that streams AICA ADPCM tracks from the disc

   include/sh4der_music.h
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Measurements and recommended settings: wiki/effects/music.md
   Version and maturity: wiki/status/maturity.md
   Cost:       RAM: SH4DER_MUSIC_RING (128 KB) and a 32 KB bounce buffer; sound RAM: the stream's two 32 KB channel buffers;
               two threads that mostly sleep. Disc: one 16 KB read a third of a second at 44.1 kHz. No cost in a frame.
   Start with: SH4DER_MUSIC_VOLUME 180 (0 .. 255), SH4DER_MUSIC_READ 16384, tracks made by tools/music_adpcm.py.
   Status:     The plain C parts (file header, the random first track, the track order, the ring) are host tested
               (test/music_test.c). The stream, the threads and the sound driver are NOT RUN on a console.
   Do:         call sh4der_music_start from a load tick (the disc is read there), sh4der_music_stop before a
               program is started or the sound is used for anything else, and show sh4der_music_why somewhere a person
               sees it when the music is off.
   Do not:     read the disc from the stream's callback or from a frame (the player's reader thread owns every read), start
               it on a vertex-DMA or any program that needs the AICA for something else, or mix tracks of different rates.
   Needs:      <kos.h> for the Dreamcast part (under _arch_dreamcast); tracks written by tools/music_adpcm.py.

   Why: a menu that loops its own music, with nothing in a frame to pay for it and no silent failure.

   THE TRACK FILE. 2048 bytes of header (the magic "SH4MUS01", then the rate in Hz, the data bytes and the channel count,
   each a little-endian 32-bit word), then the data: AICA 4-bit ADPCM, stereo, interleaved as KallistiOS's
   wav2adpcm -i writes it, a multiple of 2048 bytes. The converter fades the track in and out and ends it in digital
   silence, so a track that follows another does not click where the ADPCM predictor carries over.

   THE ORDER. sh4der_music_pick(seed, n) gives the first track (an integer hash of the seed, not the C library's rand).
   From there the tracks play in file order and wrap: with three tracks, a start on the second plays 2, 3, 1 and then
   2, 3, 1 again. Every cycle holds each track exactly once.

     static sh4der_music_t music;
     ...
     sh4der_music_start(&music, paths, 3, sh4der_music_pick(seed, 3), SH4DER_MUSIC_VOLUME);   (a 0 return: music.why says why)
     ...
     sh4der_music_stop(&music);                                      (before a program is started)
*/

#ifndef SH4DER_MUSIC_H
#define SH4DER_MUSIC_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define SH4DER_MUSIC_MAX     8u               /* tracks */
#define SH4DER_MUSIC_SECTOR  2048u
#define SH4DER_MUSIC_RING    131072u          /* bytes of read-ahead, a power of two */
#define SH4DER_MUSIC_BOUNCE  32768u           /* the biggest request the stream makes, in bytes */
#define SH4DER_MUSIC_READ    16384u           /* the biggest disc read, a multiple of the sector */
#ifndef SH4DER_MUSIC_VOLUME
#define SH4DER_MUSIC_VOLUME  180
#endif

/* ---- the track file's header ---------------------------------------------------------------- */

typedef struct sh4der_music_info {
    uint32_t rate, bytes, channels;
} sh4der_music_info_t;

static inline void sh4der_music_put32_(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static inline uint32_t sh4der_music_get32_(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/** \brief Write a track header into h (SH4DER_MUSIC_SECTOR bytes). */
static inline void sh4der_music_hdr_make(uint8_t *h, uint32_t rate, uint32_t bytes) {
    memset(h, 0, SH4DER_MUSIC_SECTOR);
    memcpy(h, "SH4MUS01", 8);
    sh4der_music_put32_(h + 8, rate);
    sh4der_music_put32_(h + 12, bytes);
    sh4der_music_put32_(h + 16, 2u);
}

/** \brief 1 when h is a track header this player can play (stereo, a rate the AICA takes, whole sectors of data). */
static inline int sh4der_music_hdr_parse(const uint8_t *h, sh4der_music_info_t *o) {
    if (memcmp(h, "SH4MUS01", 8) != 0) return 0;
    o->rate = sh4der_music_get32_(h + 8);
    o->bytes = sh4der_music_get32_(h + 12);
    o->channels = sh4der_music_get32_(h + 16);
    return o->channels == 2u && o->rate >= 8000u && o->rate <= 48000u && o->bytes >= SH4DER_MUSIC_SECTOR &&
           o->bytes % SH4DER_MUSIC_SECTOR == 0u;
}

/* ---- the first track ------------------------------------------------------------------------ */

/** \brief An integer hash (a 32-bit mixer): the same seed gives the same value on a host and on the console. */
static inline uint32_t sh4der_music_hash(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

/** \brief The first track, 0 .. n - 1, from a seed (the clock). 0 when n is 0. */
static inline unsigned sh4der_music_pick(uint32_t seed, unsigned n) {
    return n ? (unsigned)(sh4der_music_hash(seed) % n) : 0u;
}

/* ---- the order of the tracks ---------------------------------------------------------------- */

typedef struct sh4der_music_seq {
    unsigned n;                               /* tracks */
    unsigned track;                           /* the track the next byte comes from */
    uint32_t pos;                             /* the next byte of that track's data */
    uint32_t done;                            /* tracks finished since the start (a cycle is n of them) */
    uint32_t size[SH4DER_MUSIC_MAX];          /* each track's data bytes */
} sh4der_music_seq_t;

/** \brief 1 when the order starts: 1 .. SH4DER_MUSIC_MAX tracks, each a whole number of sectors, first < n. */
static inline int sh4der_music_seq_init(sh4der_music_seq_t *s, unsigned n, const uint32_t *size, unsigned first) {
    unsigned i;

    memset(s, 0, sizeof *s);
    if (n == 0u || n > SH4DER_MUSIC_MAX || first >= n) return 0;
    for (i = 0; i < n; i++) {
        if (size[i] == 0u || size[i] % SH4DER_MUSIC_SECTOR) return 0;
        s->size[i] = size[i];
    }
    s->n = n;
    s->track = first;
    return 1;
}

/** \brief Move the order to the byte `pos` of track `track` (a resume). 0 when it is not a place in the tracks. */
static inline int sh4der_music_seq_seek(sh4der_music_seq_t *s, unsigned track, uint32_t pos) {
    if (track >= s->n || pos >= s->size[track] || pos % SH4DER_MUSIC_SECTOR) return 0;
    s->track = track;
    s->pos = pos;
    return 1;
}

/** \brief The next piece to read: up to `want` bytes of the current track, never across its end. Gives the track and the
    byte in its data; returns the length. Moves on to the next track (wrapping to the first) when this one is used up. */
static inline uint32_t sh4der_music_seq_take(sh4der_music_seq_t *s, uint32_t want, unsigned *track, uint32_t *at) {
    const uint32_t left = s->size[s->track] - s->pos;
    const uint32_t len = want < left ? want : left;

    *track = s->track;
    *at = s->pos;
    s->pos += len;
    if (s->pos == s->size[s->track]) {
        s->pos = 0u;
        s->track = (s->track + 1u) % s->n;
        s->done++;
    }
    return len;
}

/* ---- where the listener is -------------------------------------------------------------------- */

/* Bytes the AICA's two channel buffers hold ahead of what is heard, taken as half of them (the buffers are 2 x 32 KB). */
#define SH4DER_MUSIC_LAG     32768u

/** \brief The place `back` bytes before the order's read position: the track and the byte in it (a whole sector). The player
    uses it with what is still in the ring and the AICA's buffer, so a resume starts a little before what was last heard. */
static inline void sh4der_music_back(const sh4der_music_seq_t *s, uint32_t back, unsigned *track, uint32_t *pos) {
    unsigned t = s->track;
    uint32_t p = s->pos;

    while (back > p) {
        back -= p;
        t = (t + s->n - 1u) % s->n;
        p = s->size[t];
    }
    p -= back;
    *track = t;
    *pos = p & ~(SH4DER_MUSIC_SECTOR - 1u);
}

/* ---- the read-ahead ring --------------------------------------------------------------------- */

/* One thread writes (the reader), one reads (the stream's callback). head and tail only ever grow; the bytes in the ring
   are head - tail. */
typedef struct sh4der_music_ring {
    uint8_t *buf;
    uint32_t size, mask;                      /* size is a power of two */
    volatile uint32_t head, tail;
} sh4der_music_ring_t;

static inline int sh4der_music_ring_init(sh4der_music_ring_t *r, uint8_t *buf, uint32_t size) {
    if (!buf || size < 2u || (size & (size - 1u))) return 0;
    r->buf = buf; r->size = size; r->mask = size - 1u; r->head = r->tail = 0u;
    return 1;
}
static inline uint32_t sh4der_music_ring_used(const sh4der_music_ring_t *r) { return r->head - r->tail; }
static inline uint32_t sh4der_music_ring_free(const sh4der_music_ring_t *r) { return r->size - (r->head - r->tail); }

/** \brief Where the writer may write and how many bytes in one piece (up to the ring's end). */
static inline uint8_t *sh4der_music_ring_wspan(const sh4der_music_ring_t *r, uint32_t *len) {
    const uint32_t off = r->head & r->mask, room = sh4der_music_ring_free(r), to_end = r->size - off;

    *len = room < to_end ? room : to_end;
    return r->buf + off;
}
static inline void sh4der_music_ring_commit(sh4der_music_ring_t *r, uint32_t n) { r->head += n; }

/** \brief Copy n bytes out (across the ring's end) and free them. 0 and nothing taken when fewer than n are there. */
static inline int sh4der_music_ring_pop(sh4der_music_ring_t *r, uint8_t *dst, uint32_t n) {
    const uint32_t off = r->tail & r->mask, first = r->size - off < n ? r->size - off : n;

    if (sh4der_music_ring_used(r) < n) return 0;
    memcpy(dst, r->buf + off, first);
    if (first < n) memcpy(dst + first, r->buf, n - first);
    r->tail += n;
    return 1;
}

/* ---- the player (Dreamcast) ------------------------------------------------------------------ */

#ifdef _arch_dreamcast
#include <kos.h>
#include <dc/sound/sound.h>
#include <dc/sound/stream.h>
#include <stdio.h>

typedef struct sh4der_music {
    sh4der_music_ring_t ring;
    sh4der_music_seq_t seq;
    uint8_t *mem;                             /* the ring's bytes */
    uint8_t *bounce;                          /* what the stream's callback hands back: 32 KB, 32-byte aligned */
    int volume, ramp_ms;                      /* the level to reach, and how long the rise from 0 takes (0: at once) */
    int fd[SH4DER_MUSIC_MAX];
    unsigned n;
    snd_stream_hnd_t hnd;
    volatile int run, poll_live, read_live, on;
    int have_stream;                          /* snd_stream_alloc succeeded (a handle may be 0) */
    volatile uint32_t underruns, reads, read_fail;
    char why[160];                            /* "playing", or why there is no music */
} sh4der_music_t;

static sh4der_music_t *sh4der_music_cur_;     /* the stream's callback has no user pointer */

/* The stream asks for bytes (both channels, interleaved) and gets them from the ring, copied: nothing is read from the
   disc here. Fewer than asked for are never handed back (the rest of the half buffer would be stale): the stream gets
   silence and the miss is counted. */
static inline void *sh4der_music_cb_(snd_stream_hnd_t hnd, int req, int *recv) {
    sh4der_music_t *m = sh4der_music_cur_;

    (void)hnd;
    *recv = 0;
    if (!m || !m->bounce || req <= 0 || (unsigned)req > SH4DER_MUSIC_BOUNCE || (req & 7)) return NULL;
    if (!sh4der_music_ring_pop(&m->ring, m->bounce, (uint32_t)req)) { m->underruns++; return NULL; }
    *recv = req;
    return m->bounce;
}

/* One disc read into the ring: up to SH4DER_MUSIC_READ bytes of the track that is next. 1 when it read, 0 when the
   ring has no room for a read, -1 when the read failed. */
static inline int sh4der_music_read_(sh4der_music_t *m) {
    uint32_t room, len, at;
    unsigned track;
    uint8_t *dst;
    ssize_t got;

    dst = sh4der_music_ring_wspan(&m->ring, &room);
    if (room < SH4DER_MUSIC_SECTOR) return 0;
    if (sh4der_music_ring_free(&m->ring) < SH4DER_MUSIC_READ) return 0;
    len = room < SH4DER_MUSIC_READ ? room : SH4DER_MUSIC_READ;
    len = sh4der_music_seq_take(&m->seq, len, &track, &at);
    if (fs_seek(m->fd[track], (off_t)(SH4DER_MUSIC_SECTOR + at), SEEK_SET) < 0) return -1;
    got = fs_read(m->fd[track], dst, len);
    if (got != (ssize_t)len) return -1;
    sh4der_music_ring_commit(&m->ring, len);
    m->reads++;
    return 1;
}

static inline void *sh4der_music_reader_(void *arg) {
    sh4der_music_t *m = arg;

    while (m->run) {
        const int r = sh4der_music_read_(m);

        if (r < 0) { m->read_fail++; snprintf(m->why, sizeof m->why, "music stopped: a disc read failed"); m->on = 0; break; }
        if (r == 0) thd_sleep(20);
    }
    m->read_live = 0;
    return NULL;
}

static inline void *sh4der_music_poller_(void *arg) {
    sh4der_music_t *m = arg;

    const uint64_t t0 = timer_ms_gettime64();

    while (m->run) {
        snd_stream_poll(m->hnd);
        if (m->ramp_ms > 0) {                 /* a resume starts from silence: the decoder has no history, so it rises over ramp_ms */
            const uint64_t dt = timer_ms_gettime64() - t0;

            if (dt >= (uint64_t)m->ramp_ms) { snd_stream_volume(m->hnd, m->volume); m->ramp_ms = 0; }
            else snd_stream_volume(m->hnd, (int)((uint64_t)m->volume * dt / (uint64_t)m->ramp_ms));
        }
        thd_sleep(10);
    }
    m->poll_live = 0;
    return NULL;
}

/** \brief Stop the music and give the sound driver back (the AICA is shut down). Safe to call when it never started. */
static inline void sh4der_music_stop(sh4der_music_t *m) {
    unsigned i, waited = 0;

    if (!m->have_stream && !m->run && !m->mem && !m->bounce) return;
    m->run = 0;
    while ((m->poll_live || m->read_live) && waited < 300u) { thd_sleep(10); waited++; }   /* a read on a real drive may take a while */
    if (m->have_stream) { snd_stream_destroy(m->hnd); snd_stream_shutdown(); snd_shutdown(); }
    for (i = 0; i < m->n; i++) if (m->fd[i] >= 0) fs_close(m->fd[i]);
    if (!m->read_live && !m->poll_live) { free(m->mem); free(m->bounce); }    /* a thread still in a read keeps its buffers: leaked, not freed under it */
    m->mem = NULL;
    m->bounce = NULL;
    m->have_stream = 0;
    m->on = 0;
    m->n = 0;
    sh4der_music_cur_ = NULL;
}

/** \brief Where the music is: the track and the byte in it (a whole sector), for sh4der_music_start_at. 0 when it is not playing. */
static inline int sh4der_music_where(const sh4der_music_t *m, unsigned *track, uint32_t *pos) {
    if (!m->on || m->n == 0u) return 0;
    sh4der_music_back(&m->seq, sh4der_music_ring_used(&m->ring) + SH4DER_MUSIC_LAG, track, pos);
    return 1;
}

/** \brief Open the n track files, read ahead, start the stream and the two threads. Returns 1 when it plays; 0 when not,
    with m->why saying why (the menu then stays silent). Reads the disc: call it from a load tick. */
static inline int sh4der_music_start_at(sh4der_music_t *m, const char *const *paths, unsigned n, unsigned first, uint32_t at,
                                        int volume, int ramp_ms) {
    static uint8_t head[SH4DER_MUSIC_SECTOR] __attribute__((aligned(32)));
    uint32_t size[SH4DER_MUSIC_MAX];
    sh4der_music_info_t info, ref = { 0, 0, 0 };
    unsigned i;

    memset(m, 0, sizeof *m);
    for (i = 0; i < SH4DER_MUSIC_MAX; i++) m->fd[i] = -1;
    if (n == 0u || n > SH4DER_MUSIC_MAX) { snprintf(m->why, sizeof m->why, "music off: no tracks"); return 0; }
    m->n = n;
    for (i = 0; i < n; i++) {
        m->fd[i] = fs_open(paths[i], O_RDONLY);
        if (m->fd[i] < 0) { snprintf(m->why, sizeof m->why, "music off: %.60s is not on the disc", paths[i]); goto fail; }
        if (fs_read(m->fd[i], head, SH4DER_MUSIC_SECTOR) != (ssize_t)SH4DER_MUSIC_SECTOR || !sh4der_music_hdr_parse(head, &info)) {
            snprintf(m->why, sizeof m->why, "music off: %.60s is not a track file", paths[i]); goto fail;
        }
        if (fs_total(m->fd[i]) < (ssize_t)(SH4DER_MUSIC_SECTOR + info.bytes)) {
            snprintf(m->why, sizeof m->why, "music off: %.60s is shorter than its header says", paths[i]); goto fail;
        }
        if (i == 0u) ref = info;
        else if (info.rate != ref.rate) { snprintf(m->why, sizeof m->why, "music off: the tracks' rates differ"); goto fail; }
        size[i] = info.bytes;
    }
    if (!sh4der_music_seq_init(&m->seq, n, size, first) || (at && !sh4der_music_seq_seek(&m->seq, first, at))) {
        snprintf(m->why, sizeof m->why, "music off: the track sizes or the place are not usable"); goto fail;
    }
    m->volume = volume;
    m->ramp_ms = ramp_ms;
    m->bounce = aligned_alloc(32, SH4DER_MUSIC_BOUNCE);
    m->mem = aligned_alloc(32, SH4DER_MUSIC_RING);
    if (!m->bounce || !m->mem || !sh4der_music_ring_init(&m->ring, m->mem, SH4DER_MUSIC_RING)) { snprintf(m->why, sizeof m->why, "music off: no RAM for the ring"); goto fail; }
    while (sh4der_music_ring_used(&m->ring) < SH4DER_MUSIC_RING / 2u) {      /* the first half second or more: read here, in the load tick */
        if (sh4der_music_read_(m) != 1) { snprintf(m->why, sizeof m->why, "music off: the first disc reads failed"); goto fail; }
    }
    sh4der_music_cur_ = m;
    if (snd_stream_init() < 0) { snprintf(m->why, sizeof m->why, "music off: the sound driver did not start"); goto fail; }
    m->hnd = snd_stream_alloc(sh4der_music_cb_, SND_STREAM_BUFFER_MAX_ADPCM);
    if (m->hnd == SND_STREAM_INVALID) {
        snd_stream_shutdown(); snd_shutdown();
        snprintf(m->why, sizeof m->why, "music off: no stream could be made"); goto fail;
    }
    m->have_stream = 1;
    m->run = m->poll_live = m->read_live = 1;
    m->on = 1;
    snd_stream_start_adpcm(m->hnd, ref.rate, 1);
    snd_stream_volume(m->hnd, ramp_ms > 0 ? 0 : volume);
    thd_create(1, sh4der_music_poller_, m);
    thd_create(1, sh4der_music_reader_, m);
    snprintf(m->why, sizeof m->why, "music playing, %u Hz, volume %d", (unsigned)ref.rate, volume);
    return 1;
fail:
    for (i = 0; i < n; i++) if (m->fd[i] >= 0) { fs_close(m->fd[i]); m->fd[i] = -1; }
    free(m->mem);
    free(m->bounce);
    m->mem = NULL;
    m->bounce = NULL;
    m->n = 0;
    sh4der_music_cur_ = NULL;
    return 0;
}

/** \brief Start at the beginning of track `first`, at the full volume. */
static inline int sh4der_music_start(sh4der_music_t *m, const char *const *paths, unsigned n, unsigned first, int volume) {
    return sh4der_music_start_at(m, paths, n, first, 0u, volume, 0);
}
#endif /* _arch_dreamcast */

#endif /* SH4DER_MUSIC_H */

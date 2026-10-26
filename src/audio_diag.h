/* Real-hardware audio diagnostics (docs/AUDIO.md "Real hardware: stream margins"). Portable (no KOS, no AICA), host tested by tests/audio_diag_test.c.
 *
 * The campaign's music and dialogue are KOS snd_stream ADPCM rings in AICA RAM that dialogue_poll refills once per frame from the render loop. When a
 * ring runs dry the AICA keeps looping stale data (and, in ADPCM long-stream mode, decodes it with the wrong predictor: a burst of noise or a jump in
 * level). Nothing in the engine noticed. This module keeps a WALL-CLOCK MODEL of each ring: the AICA plays in real time from the key-on, so
 *     margin = (samples handed to the AICA) / rate  -  (now - key-on)
 * is the audio still buffered, exact whatever the cause of a late refill (a long frame, a slow disc read, a stalled DMA). A negative margin is an
 * underrun; a margin that is large when KOS asks for more data means KOS read a play position that was too far ahead (a bogus AICA position register).
 * The counters were shown on the old VERBOSE rows (gone with the KOS panel, docs/PROFILING.md) and are printed on the serial port, so a real-hardware boot says which hypothesis was
 * right without a debugger. */
#ifndef DCE_AUDIO_DIAG_H
#define DCE_AUDIO_DIAG_H

#include <stdint.h>
#include <stdio.h>

/* One stream's ring model. rate in Hz, ring_samples the AICA ring in samples (a 16 KB ADPCM ring is 32768). */
typedef struct {
    uint32_t rate, ring_samples;
    uint64_t key_ms;         /* queue_go time; meaningful once keyed */
    uint64_t fed_samples;    /* everything the fill callback handed to KOS since the start (the prefill of both halves too, padding too) */
    uint64_t last_poll_ms;   /* the previous dialogue_poll of this stream, 0 none */
    uint8_t keyed, in_deficit;
} adiag_stream_t;

/* Events per whole second: `last` is the count of the previous full second, `peak` the highest so far. */
typedef struct { uint32_t window_start_ms, count, last, peak, total; } adiag_rate_t;

static inline void adiag_rate_add(adiag_rate_t *r, uint64_t now_ms, uint32_t n) {
    if (!r->window_start_ms || now_ms - r->window_start_ms >= 1000u) {
        r->last = now_ms - r->window_start_ms >= 2000u ? 0 : r->count;   /* a quiet second between two events is zero, not the older count */
        if (r->last > r->peak) r->peak = r->last;
        r->window_start_ms = (uint32_t)(now_ms ? now_ms : 1);
        r->count = 0;
    }
    r->count += n;
    r->total += n;
}

/* Counters of every stream since the level began. Margins are in ms; margin_min_ms is INT32_MAX until a poll measured one. */
typedef struct {
    uint32_t polls, late_polls;            /* polls of an active stream; those whose gap to the previous exceeded half the ring */
    uint32_t dry_polls, episodes;          /* polls that found a negative margin; separate underruns (a poll with margin >= 0 ends one) */
    uint32_t refills, early_refills, tight_refills;   /* fills after the key-on; margin before > 3/4 of the ring (KOS asked too early); margin before < 1/8 (barely in time) */
    uint32_t gap_max_ms;
    int32_t margin_min_ms;
    uint32_t fill_ms_total, fill_ms_max;   /* time inside the fill callback: the disc read */
    uint32_t poll_ms_max;                  /* one snd_stream_poll (fill + DMA wait) */
    uint32_t frame_ms_max;                 /* one dialogue_poll, every stream */
    uint32_t starts, steals, restarts;     /* stream starts, sounds replaced by a higher priority newcomer, loop restarts */
    uint32_t disc_reads, disc_kb;          /* freads of the audio paks and the KB they returned (one per refill, or one per two with the read-ahead) */
    uint32_t start_ms_max;                 /* one whole start_channel: the fopen (the iso9660 path walk), the sizes, the prefill of both ring halves, the queue */
    uint32_t vol_skipped, pan_writes;
    adiag_rate_t vol;                      /* snd_stream_volume calls per second */
} adiag_t;

static inline void adiag_reset(adiag_t *d) {
    *d = (adiag_t){ .margin_min_ms = INT32_MAX };
}

static inline void adiag_stream_begin(adiag_stream_t *s, uint32_t rate, uint32_t ring_samples) {
    *s = (adiag_stream_t){ .rate = rate, .ring_samples = ring_samples };
}

static inline void adiag_stream_fed(adiag_stream_t *s, uint32_t adpcm_bytes) { s->fed_samples += (uint64_t)adpcm_bytes * 2u; }

static inline void adiag_stream_key(adiag_stream_t *s, uint64_t now_ms) {
    s->key_ms = now_ms;
    s->keyed = 1;
    s->last_poll_ms = 0;
    s->in_deficit = 0;
}

static inline uint32_t adiag_ring_ms(const adiag_stream_t *s) {
    return s->rate ? (uint32_t)((uint64_t)s->ring_samples * 1000u / s->rate) : 0;
}

/* The audio still buffered at `now`, ms (negative: the AICA has played past what it was given). A stream not keyed yet holds all it was fed. */
static inline int32_t adiag_margin_ms(const adiag_stream_t *s, uint64_t now_ms) {
    if (!s->rate) return 0;
    const int64_t fed = (int64_t)(s->fed_samples * 1000u / s->rate);
    const int64_t played = s->keyed ? (int64_t)(now_ms - s->key_ms) : 0;
    const int64_t margin = fed - played;
    return margin > INT32_MAX ? INT32_MAX : margin < INT32_MIN ? INT32_MIN : (int32_t)margin;
}

/* A poll of an active stream, BEFORE snd_stream_poll runs (so the refill it triggers does not hide the hole). Returns 0 fine, 1 the gap since the
 * previous poll exceeded half the ring, 2 the ring is dry (margin below zero). */
static inline int adiag_poll(adiag_t *d, adiag_stream_t *s, uint64_t now_ms) {
    if (!s->keyed) return 0;
    int verdict = 0;
    const uint32_t half = adiag_ring_ms(s) / 2u;
    if (s->last_poll_ms && now_ms >= s->last_poll_ms) {
        const uint32_t gap = (uint32_t)(now_ms - s->last_poll_ms);
        if (gap > d->gap_max_ms) d->gap_max_ms = gap;
        if (half && gap > half) { d->late_polls++; verdict = 1; }
    }
    s->last_poll_ms = now_ms ? now_ms : 1;
    d->polls++;
    const int32_t margin = adiag_margin_ms(s, now_ms);
    if (margin < d->margin_min_ms) d->margin_min_ms = margin;
    if (margin < 0) {
        d->dry_polls++;
        if (!s->in_deficit) d->episodes++;
        s->in_deficit = 1;
        verdict = 2;
    } else {
        s->in_deficit = 0;
    }
    return verdict;
}

/* A fill after the key-on (not the prefill), called as KOS asks for data: `fill_ms` the time the callback spent reading. KOS refills when half the ring
 * has been played, so the margin on entry should be near half the ring: far above that KOS read a play position that was too far ahead, far below that
 * the refill only just made it. */
static inline void adiag_refill(adiag_t *d, const adiag_stream_t *s, uint64_t now_ms, uint32_t fill_ms) {
    d->refills++;
    d->fill_ms_total += fill_ms;
    if (fill_ms > d->fill_ms_max) d->fill_ms_max = fill_ms;
    const int32_t ring = (int32_t)adiag_ring_ms(s), margin = adiag_margin_ms(s, now_ms);
    if (ring && margin > ring / 4 * 3) d->early_refills++;
    else if (ring && margin < ring / 8) d->tight_refills++;
}

static inline void adiag_poll_time(adiag_t *d, uint32_t ms) { if (ms > d->poll_ms_max) d->poll_ms_max = ms; }
static inline void adiag_frame_time(adiag_t *d, uint32_t ms) { if (ms > d->frame_ms_max) d->frame_ms_max = ms; }
static inline void adiag_start_time(adiag_t *d, uint32_t ms) { if (ms > d->start_ms_max) d->start_ms_max = ms; }

/* One snd_stream_volume call (written) or a skipped duplicate. */
static inline void adiag_volume(adiag_t *d, uint64_t now_ms, int written) {
    if (written) adiag_rate_add(&d->vol, now_ms, 1); else d->vol_skipped++;
}

/* The three rows of the streams (about 95 characters is what a row holds; level.c no longer draws them). row 0: the ring margins; row 1: the times and the writes; row 2: the disc. */
static inline size_t adiag_format(const adiag_t *d, unsigned live, int row, char *out, size_t size) {
    if (!out || !size) return 0;
    int n;
    if (row == 0) {
        const int margin = d->margin_min_ms == INT32_MAX ? -1 : (int)d->margin_min_ms;
        n = snprintf(out, size, "AUDIO %u live  margin min %d ms  dry %u (%u runs)  late %u  early %u  tight %u", live, margin, (unsigned)d->dry_polls,
                     (unsigned)d->episodes, (unsigned)d->late_polls, (unsigned)d->early_refills, (unsigned)d->tight_refills);
    } else if (row == 2) {
        n = snprintf(out, size, "AUDIO disc %u reads %u KB  %u refills %u ms  %u starts %u again  start max %u ms", (unsigned)d->disc_reads, (unsigned)d->disc_kb,
                     (unsigned)d->refills, (unsigned)d->fill_ms_total, (unsigned)d->starts, (unsigned)d->restarts, (unsigned)d->start_ms_max);
    } else {
        n = snprintf(out, size, "AUDIO gap max %u  fill max %u  poll max %u  frame max %u ms  vol %u/s (pk %u)  steals %u", (unsigned)d->gap_max_ms,
                     (unsigned)d->fill_ms_max, (unsigned)d->poll_ms_max, (unsigned)d->frame_ms_max, (unsigned)d->vol.last, (unsigned)d->vol.peak,
                     (unsigned)d->steals);
    }
    if (n < 0) { out[0] = 0; return 0; }
    return (size_t)n < size ? (size_t)n : size - 1;
}

#endif

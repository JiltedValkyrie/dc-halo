/* SH4DER-PVR: test for include/sh4der_music.h (the track header, the first track, the order of the tracks, the ring; plain C) */
#include <stdio.h>
#include <stdlib.h>
#include "sh4der_music.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void test_header(void) {
    uint8_t h[SH4DER_MUSIC_SECTOR];
    sh4der_music_info_t i;

    sh4der_music_hdr_make(h, 44100u, 6 * SH4DER_MUSIC_SECTOR);
    CHECK(sh4der_music_hdr_parse(h, &i));
    CHECK(i.rate == 44100u && i.bytes == 6 * SH4DER_MUSIC_SECTOR && i.channels == 2u);
    h[0] = 'X';
    CHECK(!sh4der_music_hdr_parse(h, &i));                       /* wrong magic */
    sh4der_music_hdr_make(h, 44100u, 5000u);
    CHECK(!sh4der_music_hdr_parse(h, &i));                       /* not whole sectors */
    sh4der_music_hdr_make(h, 100u, SH4DER_MUSIC_SECTOR);
    CHECK(!sh4der_music_hdr_parse(h, &i));                       /* a rate the AICA does not take */
    sh4der_music_hdr_make(h, 44100u, 0u);
    CHECK(!sh4der_music_hdr_parse(h, &i));                       /* no data */
}

static void test_pick(void) {
    unsigned seen[3] = { 0, 0, 0 }, k;
    uint32_t seed;

    CHECK(sh4der_music_pick(1234u, 0u) == 0u);
    CHECK(sh4der_music_pick(1234u, 1u) == 0u);
    for (seed = 0; seed < 3000u; seed++) {
        const unsigned p = sh4der_music_pick(seed, 3u);
        CHECK(p < 3u);
        seen[p < 3u ? p : 0u]++;
        CHECK(p == sh4der_music_pick(seed, 3u));                 /* the same seed, the same track */
    }
    for (k = 0; k < 3u; k++) CHECK(seen[k] > 800u && seen[k] < 1200u);   /* about a third each */
    seen[0] = seen[1] = seen[2] = 0;                              /* clock-like seeds: a microsecond count a second apart */
    for (seed = 0; seed < 300u; seed++) seen[sh4der_music_pick(seed * 1000003u + 17u, 3u)]++;
    for (k = 0; k < 3u; k++) CHECK(seen[k] > 60u);
}

/* A walk over the tracks in pieces of odd sizes: every cycle holds each track once, from the first, and the bytes add up. */
static void test_order(void) {
    static const uint32_t size[3] = { 5u * SH4DER_MUSIC_SECTOR, 3u * SH4DER_MUSIC_SECTOR, 8u * SH4DER_MUSIC_SECTOR };
    static const uint32_t want[5] = { SH4DER_MUSIC_READ, 2048u, 6144u, 4096u, 10240u };
    unsigned first, step;

    for (first = 0; first < 3u; first++) {
        sh4der_music_seq_t s;
        uint32_t got[3] = { 0, 0, 0 }, total = 0u;
        unsigned order[16], norder = 0u, last = 99u, c;

        CHECK(sh4der_music_seq_init(&s, 3u, size, first));
        for (step = 0; step < 400u; step++) {
            unsigned track;
            uint32_t at, len = sh4der_music_seq_take(&s, want[step % 5u], &track, &at);

            CHECK(len > 0u && len <= want[step % 5u]);
            CHECK(track < 3u && at + len <= size[track]);         /* never across a track's end */
            CHECK(at == got[track] % size[track]);                /* in order within a track */
            got[track] += len;
            total += len;
            if (track != last && norder < 16u) { order[norder++] = track; last = track; }
        }
        CHECK(norder >= 9u);
        CHECK(order[0] == first);
        for (c = 0; c + 3u <= norder && c < 9u; c += 3u) {         /* each cycle of three tracks holds each once */
            unsigned seen = 0u, j;
            for (j = 0; j < 3u; j++) seen |= 1u << order[c + j];
            CHECK(seen == 7u);
        }
        for (c = 0; c + 1u < norder && c < 9u; c++) CHECK(order[c + 1u] == (order[c] + 1u) % 3u);   /* file order, wrapping */
        CHECK(got[0] + got[1] + got[2] == total);
        CHECK(s.done > 3u);                                       /* it looped past one cycle */
    }
    {
        sh4der_music_seq_t s;
        static const uint32_t bad_size[2] = { 4096u, 1000u };
        static const uint32_t zero[1] = { 0u };

        CHECK(!sh4der_music_seq_init(&s, 0u, size, 0u));
        CHECK(!sh4der_music_seq_init(&s, 3u, size, 3u));          /* the first track must exist */
        CHECK(!sh4der_music_seq_init(&s, 2u, bad_size, 0u));      /* not whole sectors */
        CHECK(!sh4der_music_seq_init(&s, 1u, zero, 0u));
        CHECK(!sh4der_music_seq_init(&s, SH4DER_MUSIC_MAX + 1u, size, 0u));
    }
    {   /* a start on the second of three: 2, 3, 1, then 2, 3, 1 */
        sh4der_music_seq_t s;
        unsigned t, k, expect[6] = { 1, 2, 0, 1, 2, 0 };
        uint32_t at;

        CHECK(sh4der_music_seq_init(&s, 3u, size, 1u));
        for (k = 0; k < 6u; k++) {
            const uint32_t before = s.done;
            sh4der_music_seq_take(&s, 1u << 30, &t, &at);
            CHECK(t == expect[k] && at == 0u && s.done == before + 1u);
        }
    }
}

/* Where the listener is: a number of bytes back from the read position, across the start of a track, wrapping round the
   first; always a whole sector; a resume at that place continues in the same order. */
static void test_back(void) {
    static const uint32_t size[3] = { 5u * SH4DER_MUSIC_SECTOR, 3u * SH4DER_MUSIC_SECTOR, 8u * SH4DER_MUSIC_SECTOR };
    sh4der_music_seq_t s;
    unsigned t;
    uint32_t p, k;

    CHECK(sh4der_music_seq_init(&s, 3u, size, 1u));
    sh4der_music_back(&s, 2048u, &t, &p);                          /* at the start of track 2: back 1 sector is the end of track 1 */
    CHECK(t == 0u && p == 4u * SH4DER_MUSIC_SECTOR);               /* (a start on the second plays 2, 3, 1: back from 2's start is 1's end) */
    CHECK(sh4der_music_seq_seek(&s, 2u, 3u * SH4DER_MUSIC_SECTOR));
    sh4der_music_back(&s, 0u, &t, &p);
    CHECK(t == 2u && p == 3u * SH4DER_MUSIC_SECTOR);
    sh4der_music_back(&s, 11u * SH4DER_MUSIC_SECTOR, &t, &p);      /* 3 sectors into track 2, all 3 of track 1, 5 of track 0: its start */
    CHECK(t == 0u && p == 0u);
    CHECK(sh4der_music_seq_seek(&s, 0u, SH4DER_MUSIC_SECTOR));
    sh4der_music_back(&s, 11u * SH4DER_MUSIC_SECTOR, &t, &p);      /* 1 sector in track 0, 8 of track 2, then 2 back from track 1's end */
    CHECK(t == 1u && p == SH4DER_MUSIC_SECTOR);
    CHECK(sh4der_music_seq_seek(&s, 1u, 2048u));
    sh4der_music_back(&s, 1000u, &t, &p);                          /* not a whole sector: rounded down */
    CHECK(t == 1u && p == 0u);
    for (k = 0; k < 40000u; k += 777u) {                           /* any distance: a place inside the tracks, a whole sector */
        sh4der_music_back(&s, k, &t, &p);
        CHECK(t < 3u && p < size[t] && p % SH4DER_MUSIC_SECTOR == 0u);
    }
    CHECK(!sh4der_music_seq_seek(&s, 3u, 0u));
    CHECK(!sh4der_music_seq_seek(&s, 0u, 5u * SH4DER_MUSIC_SECTOR));   /* past the end */
    CHECK(!sh4der_music_seq_seek(&s, 0u, 100u));                       /* not a sector */
    {   /* a resume continues in file order from the place */
        sh4der_music_seq_t r;
        unsigned track;
        uint32_t at;

        CHECK(sh4der_music_seq_init(&r, 3u, size, 0u));
        CHECK(sh4der_music_seq_seek(&r, 1u, 2048u));
        CHECK(sh4der_music_seq_take(&r, 1u << 30, &track, &at) == 2u * SH4DER_MUSIC_SECTOR && track == 1u && at == 2048u);
        CHECK(sh4der_music_seq_take(&r, 1u << 30, &track, &at) == size[2] && track == 2u && at == 0u);
        CHECK(sh4der_music_seq_take(&r, 1u << 30, &track, &at) == size[0] && track == 0u);
    }
}

/* The ring against a plain byte counter: writes and reads of mixed sizes across the end keep the bytes in order. */
static void test_ring(void) {
    static uint8_t mem[4096];
    sh4der_music_ring_t r;
    uint32_t wrote = 0u, read = 0u, rnd = 12345u, k;
    uint8_t out[3000];

    CHECK(!sh4der_music_ring_init(&r, mem, 3000u));               /* not a power of two */
    CHECK(sh4der_music_ring_init(&r, mem, sizeof mem));
    CHECK(sh4der_music_ring_free(&r) == sizeof mem && sh4der_music_ring_used(&r) == 0u);
    CHECK(!sh4der_music_ring_pop(&r, out, 1u));                   /* nothing there */
    for (k = 0; k < 20000u; k++) {
        uint32_t len, n, i;
        uint8_t *w;

        rnd = rnd * 1664525u + 1013904223u;
        if (rnd >> 31) {                                          /* write as much as the first piece allows, up to n */
            w = sh4der_music_ring_wspan(&r, &len);
            n = (rnd >> 8) % 1500u + 1u;
            if (n > len) n = len;
            for (i = 0; i < n; i++) w[i] = (uint8_t)(wrote + i);
            sh4der_music_ring_commit(&r, n);
            wrote += n;
        } else {
            n = (rnd >> 8) % 2000u + 1u;
            if (sh4der_music_ring_pop(&r, out, n)) {
                for (i = 0; i < n; i++) CHECK(out[i] == (uint8_t)(read + i));
                read += n;
            } else CHECK(sh4der_music_ring_used(&r) < n);
        }
        CHECK(sh4der_music_ring_used(&r) == wrote - read);
        CHECK(sh4der_music_ring_used(&r) + sh4der_music_ring_free(&r) == sizeof mem);
    }
    CHECK(wrote > 100000u && read > 100000u);
}

int main(void) {
    test_header();
    test_pick();
    test_order();
    test_back();
    test_ring();
    if (fails) { printf("music_test: %d FAILED\n", fails); return 1; }
    printf("music_test: all passed\n");
    return 0;
}

/* Host driver for src/musicstream.c (tests/test_musicstream.py). argv[1] = a scratch directory. Built twice: as is, and with -DMUSIC_READAHEAD=0 (the kill
 * switch: the same bytes, no ring). Prints "ok" or the first failing check. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "musicstream.h"

#define N_PAYLOAD 700000u   /* multiple of 4, not of 2048 */
#define LOOP_AT 100000u

static int fails;

/* 32 byte aligned scratch (leaked: the process is short lived; MinGW has no aligned_alloc) */
static void *alloc32(size_t n) {
    uint8_t *raw = malloc(n + 32);
    return raw ? (void *)(((uintptr_t)raw + 31u) & ~(uintptr_t)31u) : NULL;
}
#define CHECK(cond, what) do { if (!(cond)) { printf("FAIL %s (line %d)\n", what, __LINE__); fails++; } } while (0)

static uint8_t pay(uint64_t i) { return (uint8_t)(i * 131u + (i >> 8) * 7u + 5u); }
/* the byte at stream position i: the payload once, then the part after the loop byte for ever */
static uint8_t want_at(uint64_t i) { return i < N_PAYLOAD ? pay(i) : pay(LOOP_AT + (i - N_PAYLOAD) % (N_PAYLOAD - LOOP_AT)); }

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

static int write_file(const char *path, int version, uint32_t rate, uint32_t loop, uint32_t payload, uint32_t offset_field) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    uint8_t head[DCM_SECTOR];
    memset(head, 0, sizeof(head));
    memcpy(head, version == 1 ? "DCM1" : "DCM2", 4);
    put32(head + 4, rate); put32(head + 8, loop); put32(head + 12, payload);
    if (version == 2) put32(head + 16, offset_field);
    fwrite(head, 1, version == 1 ? 16 : (offset_field && offset_field <= DCM_SECTOR ? offset_field : DCM_SECTOR), f);
    for (uint32_t i = 0; i < payload; i++) fputc(pay(i), f);
    fclose(f);
    return 0;
}

static void parse_cases(void) {
    uint8_t h[DCM_SECTOR];
    dcm_info_t d;
    memset(h, 0, sizeof(h));
    memcpy(h, "DCM1", 4); put32(h + 4, 44100); put32(h + 8, 100); put32(h + 12, 4000);
    CHECK(dcm_parse(h, 16, 4016, &d) == DCM_OK && d.version == 1 && d.data_offset == 16 && d.rate == 44100 && d.loop_byte == 100 && d.payload_bytes == 4000, "dcm1 ok");
    CHECK(dcm_parse(h, 16, 4015, &d) == DCM_SIZE, "dcm1 truncated");
    CHECK(dcm_parse(h, 16, 4017, &d) == DCM_SIZE, "dcm1 padded");
    CHECK(dcm_parse(h, 15, 4016, &d) == DCM_SHORT, "dcm1 short head");
    put32(h + 4, 48000);
    CHECK(dcm_parse(h, 16, 4016, &d) == DCM_RATE, "rate");
    put32(h + 4, 22050);
    CHECK(dcm_parse(h, 16, 4016, &d) == DCM_OK, "22050 ok");
    put32(h + 4, 32000);
    CHECK(dcm_parse(h, 16, 4016, &d) == DCM_OK, "32000 ok");
    put32(h + 4, 44100); put32(h + 8, 4000);
    CHECK(dcm_parse(h, 16, 4016, &d) == DCM_LOOP, "loop at the end");
    put32(h + 8, 2);
    CHECK(dcm_parse(h, 16, 4016, &d) == DCM_LOOP, "loop not a multiple of 4");
    put32(h + 8, 0); put32(h + 12, 0);
    CHECK(dcm_parse(h, 16, 16, &d) == DCM_SIZE, "empty payload");
    put32(h + 12, 4002);
    CHECK(dcm_parse(h, 16, 4018, &d) == DCM_SIZE, "payload not a multiple of 4");
    put32(h + 12, MUSIC_PAYLOAD_MAX + 4);
    CHECK(dcm_parse(h, 16, (uint64_t)MUSIC_PAYLOAD_MAX + 20, &d) == DCM_SIZE, "payload over the limit");
    h[0] = 'X';
    put32(h + 12, 4000);
    CHECK(dcm_parse(h, 16, 4016, &d) == DCM_MAGIC, "magic");

    memset(h, 0, sizeof(h));
    memcpy(h, "DCM2", 4); put32(h + 4, 44100); put32(h + 8, 0); put32(h + 12, 4000); put32(h + 16, 2048);
    CHECK(dcm_parse(h, sizeof(h), 2048 + 4000, &d) == DCM_OK && d.version == 2 && d.data_offset == 2048 && d.loop_byte == 0, "dcm2 ok");
    CHECK(dcm_parse(h, 19, 2048 + 4000, &d) == DCM_SHORT, "dcm2 short head");
    put32(h + 16, 16);
    CHECK(dcm_parse(h, sizeof(h), 16 + 4000, &d) == DCM_OFFSET, "dcm2 offset 16");
    put32(h + 16, 3000);
    CHECK(dcm_parse(h, sizeof(h), 3000 + 4000, &d) == DCM_OFFSET, "dcm2 offset not a sector multiple");
    put32(h + 16, 4096);
    CHECK(dcm_parse(h, sizeof(h), 4096 + 4000, &d) == DCM_OK && d.data_offset == 4096, "dcm2 offset 4096");
    put32(h + 16, 2048);
    CHECK(dcm_parse(h, sizeof(h), 2048 + 3999, &d) == DCM_SIZE, "dcm2 truncated");
}

/* Reads `total` bytes of the stream through the ring the way the player does and compares them with the model. */
static void stream_case(const char *path, int version, int with_topup, uint32_t min_free, uint32_t max_fill, uint32_t *misses, uint32_t *unaligned, uint64_t total) {
    uint8_t *ring = alloc32(MUSIC_RING_BYTES);
    music_stats_t st;
    music_t m;
    music_stats_reset(&st, 371, 742);
    CHECK(ring != NULL, "ring alloc");
    CHECK(music_open(&m, fopen(path, "rb"), ring, &st) == DCM_OK, "open");
    CHECK(m.info.version == (uint32_t)version, "version");
    CHECK(music_prefill(&m) == 0, "prefill");
#if MUSIC_READAHEAD
    CHECK(m.count == MUSIC_SLOTS, "prefill fills every slot");
#else
    CHECK(m.count == 0, "kill switch: no ring");
#endif
    static const size_t sizes[] = { 65536, 4, 1000, 131072, 65536, 8, 262144, 65536, 36, 4096 };
    uint8_t *buf = malloc(262144);
    uint64_t pos = 0;
    size_t k = 0;
    int bad = 0;
    while (pos < total) {
        size_t n = sizes[k++ % (sizeof(sizes) / sizeof(sizes[0]))];
        if (n > total - pos) n = (size_t)(total - pos);
        n &= ~(size_t)3;
        if (!n) break;
        const size_t got = music_read(&m, buf, n);
        if (got != n) { bad = 1; break; }
        for (size_t i = 0; i < n && !bad; i++)
            if (buf[i] != want_at(pos + i)) { printf("first wrong byte at stream %llu\n", (unsigned long long)(pos + i)); bad = 1; }
        pos += n;
        if (with_topup) music_topup(&m, min_free, max_fill);
        if (bad) break;
    }
    CHECK(!bad, "stream bytes match the model");
    CHECK(!m.failed, "no read error");
    *misses = st.ring_misses;
    *unaligned = st.unaligned_reads;
    music_close(&m);
    free(buf);
}

static void ring_cases(const char *dir) {
    char p1[512], p2[512];
    snprintf(p1, sizeof(p1), "%s/a.dcm1", dir);
    snprintf(p2, sizeof(p2), "%s/a.dcm2", dir);
    CHECK(!write_file(p1, 1, 44100, LOOP_AT, N_PAYLOAD, 0), "write dcm1");
    CHECK(!write_file(p2, 2, 44100, LOOP_AT, N_PAYLOAD, 2048), "write dcm2");
    const uint64_t total = 3ull * N_PAYLOAD + 12345 * 4;   /* two wraps and a bit */
    const uint64_t wraps = 2;
    (void)wraps;
    uint32_t miss, off;
    stream_case(p2, 2, 1, 1, 1, &miss, &off, total);
#if MUSIC_READAHEAD
    CHECK(off <= wraps + 1, "dcm2: only the restart at the loop byte starts off a sector");
#endif
    stream_case(p1, 1, 1, 1, 1, &miss, &off, total);   /* a DCM1 payload starts at byte 16 */
#if MUSIC_READAHEAD
    CHECK(off >= 1 && off <= wraps + 2, "dcm1: the first read and the restarts start off a sector");
#endif
    stream_case(p2, 2, 1, 2, 2, &miss, &off, total);   /* the load pattern: 128 KB at a time */
    stream_case(p2, 2, 0, 1, 1, &miss, &off, total);   /* never topped up: every byte still right, the ring runs dry */
#if MUSIC_READAHEAD
    CHECK(miss > 0, "ring misses are counted when nobody tops up");
#endif
    stream_case(p2, 2, 1, 1, 1, &miss, &off, 4096);
}

/* once, seek and position (the DISCOGRAPHY player): a once track plays its payload and then silence without a failure, never the loop; seek lands on any byte; position = consumed - lead */
static void player_cases(const char *dir) {
    char path[512];
    snprintf(path, sizeof(path), "%s/p.dcm2", dir);
    CHECK(!write_file(path, 2, 32000, LOOP_AT, N_PAYLOAD, 2048), "write player file");
    music_stats_t stats;
    memset(&stats, 0, sizeof(stats));
    music_t m;
    CHECK(music_open(&m, fopen(path, "rb"), MUSIC_READAHEAD ? alloc32(MUSIC_RING_BYTES) : NULL, &stats) == DCM_OK, "open once file");
    m.once = 1;
    CHECK(music_prefill(&m) == 0, "prefill");
    static uint8_t buf[8192];
    uint64_t at = 0;
    int bad = 0;
    while (at < N_PAYLOAD) {
        const size_t got = music_read(&m, buf, sizeof(buf));
        CHECK(got == sizeof(buf), "a once track never reads short");
        for (size_t i = 0; i < sizeof(buf) && at + i < N_PAYLOAD; i++) if (buf[i] != pay(at + i)) bad++;
        for (size_t i = 0; i < sizeof(buf); i++) if (at + i >= N_PAYLOAD && buf[i]) bad++;   /* past the end: zeros, not the loop */
        at += sizeof(buf);
        music_topup(&m, 1, 1);
    }
    CHECK(!bad && !m.failed, "once: the payload, then silence, no failure");
    CHECK(music_position(&m, 0) == N_PAYLOAD, "a once track's position stops at the payload size");
    CHECK(music_position(&m, (uint32_t)(m.consumed - 1000)) == 1000 || m.consumed < 1000, "position = consumed - lead");
    /* seek: the next bytes are the payload from there, position follows, the loop wraps as before when once is off */
    m.once = 0;
    music_seek(&m, 250001);   /* not a multiple of 4: rounds down */
    CHECK(music_position(&m, 0) == 250000, "seek rounds to 4 and the position follows");
    CHECK(music_prefill(&m) == 0, "prefill after a seek");
    CHECK(music_read(&m, buf, 4096) == 4096, "read after a seek");
    int seek_bad = 0;
    for (size_t i = 0; i < 4096; i++) if (buf[i] != pay(250000 + i)) seek_bad++;
    CHECK(!seek_bad, "seek: the bytes are the payload from that byte");
    CHECK(music_position(&m, 0) == 254096 && music_position(&m, 4096) == 250000, "position after a read");
    music_seek(&m, N_PAYLOAD - 8);
    music_prefill(&m);
    CHECK(music_read(&m, buf, 16) == 16 && buf[0] == pay(N_PAYLOAD - 8) && buf[8] == pay(LOOP_AT), "a looping track wraps to the loop byte");
    CHECK(music_position(&m, 0) == LOOP_AT + 8, "the position of a looping track wraps with the stream");
    m.once = 1;
    music_seek(&m, 0xFFFFFFF0u);   /* past the end: clamps to the payload size */
    CHECK(music_position(&m, 0) == N_PAYLOAD, "seek clamps to the payload size");
    music_close(&m);
}

static void topup_policy(const char *dir) {
#if MUSIC_READAHEAD
    char p[512];
    snprintf(p, sizeof(p), "%s/a.dcm2", dir);
    uint8_t *ring = alloc32(MUSIC_RING_BYTES);
    uint8_t *buf = malloc(MUSIC_RING_BYTES);
    music_stats_t st;
    music_t m;
    music_stats_reset(&st, 371, 742);
    CHECK(music_open(&m, fopen(p, "rb"), ring, &st) == DCM_OK && music_prefill(&m) == 0, "open");
    CHECK(music_topup(&m, 1, 1) == 0, "a full ring reads nothing");
    music_read(&m, buf, MUSIC_SLOT_BYTES);
    CHECK(m.count == MUSIC_SLOTS - 1, "one slot taken");
    CHECK(music_topup(&m, 2, 2) == 0, "load pattern waits for two free slots");
    CHECK(music_topup(&m, 1, 1) == 1, "steady pattern refills the slot at once");
    music_read(&m, buf, 2 * MUSIC_SLOT_BYTES);
    CHECK(music_topup(&m, 2, 2) == 2, "load pattern: 128 KB at once");
    CHECK(m.count == MUSIC_SLOTS, "full again");
    music_read(&m, buf, 3 * MUSIC_SLOT_BYTES + 100 * 4);
    CHECK(music_topup(&m, 1, 8) == 3 && m.count == MUSIC_SLOTS, "never more than the free slots");
    CHECK(MUSIC_RING_BYTES == 256u * 1024u, "ring is 256 KB");
    music_close(&m);
    free(buf);
#else
    (void)dir;
#endif
}

static void stats_cases(void) {
    music_stats_t s;
    uint32_t gap = 99;
    CHECK(music_half_ms(65536, 44100) == 371, "half buffer of 64 KB at 44100 is 371 ms");
    CHECK(music_half_ms(131072, 44100) == 743, "half buffer of 128 KB at 44100 is 743 ms");
    CHECK(music_half_ms(65536, 22050) == 743, "half buffer of 64 KB at 22050 is 743 ms");
    CHECK(music_half_ms(65536, 0) == 0, "no rate, no time");
    music_stats_reset(&s, 371, 742);
    CHECK(music_stats_poll(&s, 1000, &gap) == 0 && gap == 0, "first poll only primes");
    CHECK(music_stats_poll(&s, 1016, &gap) == 0 && gap == 16, "in time");
    CHECK(music_stats_poll(&s, 1016 + 371, &gap) == 0 && gap == 371, "exactly half is still in time");
    CHECK(music_stats_poll(&s, 1016 + 371 + 372, &gap) == 1 && gap == 372, "over half is late");
    CHECK(music_stats_poll(&s, 1016 + 371 + 372 + 743, &gap) == 2 && gap == 743, "over the whole buffer is dry");
    CHECK(s.late_polls == 2 && s.dry_polls == 1 && s.max_gap_ms == 743 && s.polls == 5, "counters");
    music_stats_skip(&s);
    CHECK(music_stats_poll(&s, 9000, &gap) == 0 && gap == 0 && s.max_gap_ms == 743 && s.late_polls == 2, "a skipped gap is not counted");
    CHECK(music_stats_poll(&s, 8000, &gap) == 0 && gap == 0, "a clock that went back is no gap");
    music_stats_gulp(&s, 60);
    music_stats_gulp(&s, 90);
    music_stats_gulp(&s, 70);
    CHECK(s.gulps == 3 && s.max_gulp_ms == 90, "gulps");
    char line[256];
    const size_t n = music_stats_format(&s, line, sizeof(line));
    CHECK(n == strlen(line) && strstr(line, "max 743 ms") && strstr(line, "late 2 dry 1"), "stats row");
    char tiny[16];
    CHECK(music_stats_format(&s, tiny, sizeof(tiny)) == sizeof(tiny) - 1 && strlen(tiny) == sizeof(tiny) - 1, "row fits a small buffer");
}

static void track_cases(void) {
    const uint8_t both[2] = { 1, 1 }, only_title[2] = { 1, 0 }, three[3] = { 1, 0, 1 }, none[2] = { 0, 0 };
    CHECK(music_track_next(both, 2, 0) == 1 && music_track_next(both, 2, 1) == 0, "two tracks cycle");
    CHECK(music_track_next(only_title, 2, 0) == -1, "one track: nothing to cycle to");
    CHECK(music_track_next(three, 3, 0) == 2 && music_track_next(three, 3, 2) == 0, "a missing track is skipped");
    CHECK(music_track_next(none, 2, 0) == -1, "no tracks");
    CHECK(music_track_next(both, 2, -1) == 0, "from nothing, the first");
    /* music_track_pick: the wanted track when usable, else the title theme, else nothing (OUTPOST pages, audio_music_select) */
    const uint8_t gap[5] = { 1, 0, 1, 0, 1 }, no_title[3] = { 0, 1, 1 };
    CHECK(music_track_pick(gap, 5, 2) == 2 && music_track_pick(gap, 5, 4) == 4, "a usable wanted track is picked");
    CHECK(music_track_pick(gap, 5, 1) == 0 && music_track_pick(gap, 5, 3) == 0, "a missing or hidden track falls back to the title theme");
    CHECK(music_track_pick(gap, 5, 9) == 0 && music_track_pick(gap, 5, -1) == 0, "out of range falls back to the title theme");
    CHECK(music_track_pick(no_title, 3, 2) == 2 && music_track_pick(no_title, 3, 0) == -1, "no title theme and a wanted track that is not there: nothing");
    CHECK(music_track_pick(none, 2, 1) == -1 && music_track_pick(none, 0, 0) == -1, "no tracks: nothing");
}

static void bad_files(const char *dir) {
    char p[512];
    snprintf(p, sizeof(p), "%s/bad.dcm", dir);
    music_t m;
    FILE *f = fopen(p, "wb");
    fwrite("DCM2", 1, 4, f);
    fclose(f);
    CHECK(music_open(&m, fopen(p, "rb"), NULL, NULL) == DCM_SHORT, "four bytes");
    CHECK(music_open(&m, NULL, NULL, NULL) == DCM_IO, "no file");
    char q[512];
    snprintf(q, sizeof(q), "%s/trunc.dcm", dir);
    CHECK(!write_file(q, 2, 44100, 0, 4000, 2048), "write");
    f = fopen(q, "rb+");
    fseek(f, 0, SEEK_END);
    fclose(f);
    FILE *g = fopen(q, "rb");
    uint8_t *all = malloc(2048 + 4000);
    size_t got = fread(all, 1, 2048 + 4000, g);
    fclose(g);
    g = fopen(q, "wb");
    fwrite(all, 1, got - 8, g);
    fclose(g);
    free(all);
    CHECK(music_open(&m, fopen(q, "rb"), NULL, NULL) == DCM_SIZE, "truncated file refused");
    memset(&m, 0, sizeof(m));
    m.failed = 1;
    uint8_t out[16];
    memset(out, 0xee, sizeof(out));
    CHECK(music_read(&m, out, sizeof(out)) == 0 && out[0] == 0 && out[15] == 0, "a failed track plays silence");
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    parse_cases();
    ring_cases(argv[1]);
    topup_policy(argv[1]);
    player_cases(argv[1]);
    stats_cases();
    track_cases();
    bad_files(argv[1]);
    if (fails) return 1;
    puts("ok");
    return 0;
}

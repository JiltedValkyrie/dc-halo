/* Host test of src/dialogue.c's gapless looping sounds (LOOP_GAPLESS, LOOP_PLAYLIST: FIREFIGHT's fight music, tools/assets/outpost_music.py). A fake KOS stream records every byte
 * the fill callback hands the AICA, so the test sees exactly what would be heard: a gapless row's passes back to back in ONE stream (no stop, no restart, no padding between
 * them), a playlist row's two songs in turn, and a plain row (the campaign's) still ending with padding and restarting as before.
 * Run by tests/test_dialogue_gapless.py: gcc -std=gnu17 tests/dialogue_gapless_test.c src/map.c src/spatial.c <sh4zam xmtrx> -lm, then the exe with a scratch folder. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef int snd_stream_hnd_t;
#define SND_STREAM_INVALID (-1)
typedef void *(*callback_t)(int, int, int *);
static callback_t callbacks[4];
static uint64_t clock_ms;
static int allocated, starts[4], stopped[4];
#define HEARD_MAX (1u << 20)
static unsigned char heard[4][HEARD_MAX];
static size_t heard_len[4];
static uint64_t timer_ms_gettime64(void) { return clock_ms; }
static int snd_stream_init_ex(int channels, size_t bytes) { assert(channels == 1 && bytes == 16384); return 0; }
static int snd_stream_alloc(callback_t callback, int bytes) { assert(bytes == 16384); callbacks[allocated] = callback; return allocated++; }
static void snd_stream_destroy(int handle) { assert(handle >= 0 && handle < 4); }
static void snd_stream_shutdown(void) { allocated = 0; }
static void snd_stream_stop(int handle) { ++stopped[handle]; }
static void snd_stream_volume(int handle, int volume) { (void)handle; assert(volume >= 0 && volume <= 255); }
static void snd_stream_queue_enable(int handle) { (void)handle; }
static void snd_stream_queue_go(int handle) { (void)handle; }
static void pull(int handle) {   /* one KOS request of half the ring: what the callback returns is what the AICA plays next */
    int received = 0;
    const unsigned char *data = callbacks[handle](handle, 8192, &received);
    assert(data && received == 8192 && heard_len[handle] + 8192 <= HEARD_MAX);
    memcpy(heard[handle] + heard_len[handle], data, 8192);
    heard_len[handle] += 8192;
}
static void snd_stream_start_adpcm(int handle, uint32_t rate, int stereo) {
    assert(rate == 32000 && !stereo);
    ++starts[handle];
    heard_len[handle] = 0;   /* a (re)start: the AICA plays from the new prefill */
    pull(handle);            /* snd_stream_start_type prefills both halves of the ring back to back */
    pull(handle);
}
static int snd_stream_poll(int handle) { pull(handle); return 0; }
static void snd_stream_pan(int handle, int left, int right) { (void)handle; (void)left; (void)right; }
#include "../src/dialogue.c"

enum { A_TAG = 10, B_TAG = 11, GAPLESS = 20, PLAYLIST = 21, PLAIN = 22 };
#define A_BYTES 3000u   /* 6000 samples: 188 ms at 32 kHz */
#define B_BYTES 5004u
static unsigned char clip_a[A_BYTES], clip_b[B_BYTES];

static void write_fixture(const char *dir) {
    for (unsigned i = 0; i < A_BYTES; i++) clip_a[i] = (unsigned char)(0x10 + i % 61);
    for (unsigned i = 0; i < B_BYTES; i++) clip_b[i] = (unsigned char)(0x80 + i % 37);
    const uint32_t b_offset = (A_BYTES + 31u) / 32u * 32u;
    char path[512];
    snprintf(path, sizeof(path), "%s/music.bin", dir);
    FILE *f = fopen(path, "wb");
    assert(f);
    fwrite(clip_a, 1, A_BYTES, f);
    for (uint32_t i = A_BYTES; i < b_offset; i++) fputc(0, f);
    fwrite(clip_b, 1, B_BYTES, f);
    fclose(f);
    entry_t e[2] = { { A_TAG, 0, A_BYTES, A_BYTES * 2, 32000, 1, 2 << 4, 256, 0, 0, 0 }, { B_TAG, b_offset, B_BYTES, B_BYTES * 2, 32000, 1, 2 << 4, 256, 0, 0, 0 } };
    loop_t l[3] = { { GAPLESS, NO_TAG, A_TAG, NO_TAG, 256, LOOP_GAPLESS, 1 }, { PLAYLIST, NO_TAG, A_TAG, NO_TAG, 256, LOOP_GAPLESS | LOOP_PLAYLIST, 1 },
                    { PLAIN, NO_TAG, A_TAG, NO_TAG, 256, 0, 1 } };
    alt_t a[3] = { { NO_TAG, NO_TAG }, { B_TAG, NO_TAG }, { NO_TAG, NO_TAG } };
    const uint32_t head[6] = { 0x4C444344u /* "DCDL" */, 4, 2, 3, sizeof(entry_t), sizeof(loop_t) };
    snprintf(path, sizeof(path), "%s/dialogue_index.bin", dir);
    f = fopen(path, "wb");
    assert(f);
    fwrite(head, sizeof(head), 1, f);
    fwrite(e, sizeof(e), 1, f);
    fwrite(l, sizeof(l), 1, f);
    fwrite(a, sizeof(a), 1, f);
    fclose(f);
}

/* the heard bytes of channel k are the clips of `order` (A or B, cycled) back to back, from the first byte to the last: 1 */
static int heard_is(unsigned k, const char *order) {
    size_t at = 0, step = 0;
    while (at < heard_len[k]) {
        const int b = order[step % strlen(order)] == 'B';
        const unsigned char *clip = b ? clip_b : clip_a;
        const size_t n = b ? B_BYTES : A_BYTES;
        for (size_t i = 0; i < n && at < heard_len[k]; i++, at++)
            if (heard[k][at] != clip[i]) { printf("heard %u differs at byte %zu (pass %zu, byte %zu of the clip)\n", k, at, step, i); return 0; }
        step++;
    }
    return 1;
}

int main(int argc, char **argv) {
    assert(argc == 2);
    write_fixture(argv[1]);
    assert(dialogue_init(argv[1]) == DIALOGUE_OK);
    dialogue_set_volumes(255, 255);
    assert(dialogue_duration_ms(A_TAG) == 188);

    /* a gapless row: one start, then pass after pass in the same stream; the end moves with every join, so the poll never restarts it */
    assert(dialogue_music_start(GAPLESS, 255) == DIALOGUE_OK && channels[3].active && starts[3] == 1);
    assert(channels[3].chains == 16384 / A_BYTES);   /* the prefill alone holds five whole passes and a part of the sixth */
    assert(channels[3].end == channels[3].start + (uint64_t)(channels[3].chains + 1) * 188);
    for (int i = 0; i < 60; i++) { clock_ms += 100; dialogue_poll(); }
    assert(starts[3] == 1 && stopped[3] == 0 && channels[3].active && channels[3].entry->tag == A_TAG);
    assert(heard_len[3] == 16384u + 60u * 8192u && heard_is(3, "A"));   /* no 0x08 padding, no gap: A A A ... byte for byte */
    assert(clock_ms < channels[3].end);
    /* late refills (the review 2026-10-27): each poll 600 ms apart pulls only 512 ms of sound (8 KB of mono ADPCM at 32 kHz), so the summed clip lengths fall behind the wall clock; the end must still
     * stay ahead (now + the ring + the clip at every join) and the poll must never restart the clip from its start. A fresh start: nothing banked by the fast polls above */
    dialogue_music_kill();
    clock_ms += 1000; dialogue_poll();
    assert(dialogue_music_start(GAPLESS, 255) == DIALOGUE_OK && starts[3] == 2);
    for (int i = 0; i < 40; i++) { clock_ms += 600; dialogue_poll(); assert(clock_ms < channels[3].end); }
    assert(starts[3] == 2 && channels[3].active && heard_is(3, "A"));
    assert(channels[3].end >= clock_ms + 1024u);   /* the floor holds: a ring (16 KB of mono ADPCM at 32 kHz = 1024 ms) and the clip past the last join */
    dialogue_music_kill();

    /* the playlist: HOLD THE DOOR, THE WELD GIVES WAY, in turn, in the same stream */
    clock_ms += 1000;
    assert(dialogue_music_start(PLAYLIST, 255) == DIALOGUE_OK && starts[3] == 3);
    for (int i = 0; i < 40; i++) { clock_ms += 100; dialogue_poll(); }
    assert(starts[3] == 3 && heard_is(3, "AB") && channels[3].chains >= 80);   /* 344064 bytes of 3000 + 5004 byte pairs: 85 joins */
    /* a stop is still a stop (no tail here), and the next start begins at the loop sound, not the alternate */
    dialogue_music_stop();
    assert(!channels[3].active);
    clock_ms += 1000; dialogue_poll();
    assert(dialogue_music_start(PLAYLIST, 255) == DIALOGUE_OK && heard[3][0] == clip_a[0] && heard_is(3, "AB"));
    dialogue_music_kill();

    /* a plain row (every campaign loop): the clip ends with ADPCM padding and the poll restarts it, as before */
    clock_ms += 1000; dialogue_poll();
    const int before = starts[3];
    assert(dialogue_music_start(PLAIN, 255) == DIALOGUE_OK && starts[3] == before + 1 && channels[3].chains == 0);
    assert(memcmp(heard[3], clip_a, A_BYTES) == 0 && heard[3][A_BYTES] == 0x08 && heard[3][16383] == 0x08);
    clock_ms += 187; dialogue_poll();
    assert(starts[3] == before + 1);
    clock_ms += 1; dialogue_poll();
    assert(starts[3] == before + 2 && channels[3].chains == 0);   /* restarted at its end */
    dialogue_music_kill();

    dialogue_shutdown();
    printf("dialogue_gapless_test: ok\n");
    return 0;
}

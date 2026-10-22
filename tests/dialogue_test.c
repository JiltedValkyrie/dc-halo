/* Host fake backend exercises the actual loader, bounded callback and lifecycle.
 * gcc -std=c11 -Wall -Wextra tests/dialogue_test.c -o out/dialogue_test.exe
 * Run with a synthetic fixture directory created by test_dialogue.py. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef int snd_stream_hnd_t;
#define SND_STREAM_INVALID (-1)
typedef void *(*callback_t)(int, int, int *);
static callback_t callbacks[3];
static uint64_t clock_ms;
static int allocated, live, starts[3], stopped[3], volumes[3];
static uint64_t timer_ms_gettime64(void) { return clock_ms; }
static int snd_stream_init_ex(int channels, size_t bytes) { assert(channels == 1 && bytes == 16384); ++live; return 0; }   /* channels PER STREAM: mono */
static int snd_stream_alloc(callback_t callback, int bytes) { assert(bytes == 16384); callbacks[allocated] = callback; return allocated++; }
static void snd_stream_destroy(int handle) { assert(handle >= 0 && handle < 3); }
static void snd_stream_shutdown(void) { --live; allocated = 0; }
static void snd_stream_stop(int handle) { ++stopped[handle]; }
static void snd_stream_volume(int handle, int volume) { assert(volume >= 0 && volume <= 255); volumes[handle] = volume; }
static void snd_stream_queue_enable(int handle) { (void)handle; }
static void snd_stream_queue_go(int handle) { (void)handle; }
static void snd_stream_start_adpcm(int handle, uint32_t rate, int stereo) {
    assert(rate == 8000 && !stereo);
    ++starts[handle];
    int received = 0;
    const unsigned char *data = callbacks[handle](handle, 16384, &received);
    assert(data && received == 16384);
    if (data[0] == 0xca) assert(data[199] == 0xca && data[200] == 0x08);
    else assert(data[0] == 0x12 && data[400] == 0x08);
}
static int snd_stream_poll(int handle) { (void)handle; return 0; }
#include "../src/dialogue.c"

int main(int argc, char **argv) {
    assert(argc == 2);
    assert(dialogue_init(argv[1]) == DIALOGUE_OK && live == 1);
    assert(dialogue_duration_ms(12) == 100);
    assert(dialogue_duration_ms(99) == 0);
    dialogue_set_volumes(128, 0);
    assert(dialogue_play(99, 255) == DIALOGUE_MISSING && !dialogue_busy());
    assert(dialogue_play(12, 255) == DIALOGUE_OK && dialogue_busy());
    assert(volumes[0] == 128 && dialogue_remaining_ms() == 100);
    assert(dialogue_play(13, 255) == DIALOGUE_BUSY);
    /* The playing permutation's OpenCE mouth curve (fixture bytes 0, 204: 30 Hz, scaled 0..1); past its end the last byte holds
     * (sound_permutation_get_real_mouth_aperture pins the tick). */
    assert(dialogue_mouth_aperture() == 0.0f);                                                    /* tick 0 */
    clock_ms = 34; assert(dialogue_mouth_aperture() > 0.79f && dialogue_mouth_aperture() < 0.81f);   /* tick 1 */
    clock_ms = 80; assert(dialogue_mouth_aperture() > 0.79f && dialogue_mouth_aperture() < 0.81f);   /* tick 2: held */
    /* Fill already reached EOF during start; the actual voice must still play. */
    clock_ms = 99; dialogue_poll();
    assert(dialogue_busy() && dialogue_remaining_ms() == 1);
    clock_ms = 100; dialogue_poll();
    assert(!dialogue_busy() && !dialogue_remaining_ms());
    assert(dialogue_mouth_aperture() == 0.0f);   /* the voice ended: the mouth closes */
    assert(dialogue_music_start(20, 255) == DIALOGUE_OK);
    assert(starts[1] == 1 && volumes[1] == 0);
    clock_ms = 200; dialogue_poll();
    assert(starts[1] == 2); /* start -> loop */
    clock_ms = 300; dialogue_poll();
    assert(starts[1] == 3); /* independent ADPCM loop restarts decoder */
    dialogue_music_stop();
    assert(starts[1] == 4); /* stop track */
    clock_ms = 400; dialogue_poll();
    assert(starts[1] == 4 && !channels[1].active);
    /* sound_looping_set_alternate: the alternate loop plays at once, comes back at each loop end, and the tail is the alternate's */
    assert(dialogue_music_start(21, 255) == DIALOGUE_OK && channels[1].entry->tag == 12 && !music_alternate[0]);
    dialogue_music_set_alternate(20, 1);   /* another looping sound, or none: nothing happens */
    assert(channels[1].entry->tag == 12 && !music_alternate[0]);
    dialogue_music_set_alternate(21, 1);
    assert(channels[1].entry->tag == 13 && music_alternate[0]);
    clock_ms += 200; dialogue_poll();
    assert(channels[1].entry->tag == 13);
    dialogue_music_stop();
    assert(channels[1].entry->tag == 14 && !music_alternate[0]);
    clock_ms += 200; dialogue_poll();
    assert(!channels[1].active);
    /* a "not a loop" lsnd plays its start sound, then its loop sound ONCE, and the track ends (sound_manager.c:3037) */
    assert(dialogue_music_take_finished() == 0xFFFFFFFFu);
    int before = starts[1];
    assert(dialogue_music_start(22, 255) == DIALOGUE_OK && channels[1].entry->tag == 12 && starts[1] == before + 1);
    clock_ms += 100; dialogue_poll();
    assert(channels[1].active && channels[1].entry->tag == 13 && starts[1] == before + 2 && dialogue_music_take_finished() == 0xFFFFFFFFu);   /* start -> loop sound */
    clock_ms += 100; dialogue_poll();
    assert(!channels[1].active && starts[1] == before + 2 && music_loop[0] == NULL);   /* played once: no restart */
    assert(dialogue_music_take_finished() == 22 && dialogue_music_take_finished() == 0xFFFFFFFFu);
    clock_ms += 500; dialogue_poll();
    assert(!channels[1].active && starts[1] == before + 2);   /* and it stays ended */
    before = starts[1];
    assert(dialogue_music_start(23, 255) == DIALOGUE_OK && channels[1].entry->tag == 14);
    clock_ms += 100; dialogue_poll();
    assert(!channels[1].active && starts[1] == before + 1 && dialogue_music_take_finished() == 23);   /* no start sound: the loop sound once */
    assert(dialogue_music_start(23, 255) == DIALOGUE_OK);
    dialogue_music_stop();   /* stopped while playing: not reported as finished */
    assert(!channels[1].active && dialogue_music_take_finished() == 0xFFFFFFFFu);
    /* two looping sounds at once (a cutscene's music and its foley, OpenCE game_sound.c): the second takes the other stream, a tagged stop
     * ends only its own; starting a third replaces the oldest */
    clock_ms += 1000; dialogue_poll();
    assert(dialogue_music_start(20, 255) == DIALOGUE_OK && channels[1].active && !channels[2].active);
    clock_ms += 10;
    assert(dialogue_music_start(21, 255) == DIALOGUE_OK && channels[1].active && channels[2].active && channels[2].entry->tag == 12);
    dialogue_music_stop_tag(21);
    assert(channels[1].active && music_tag[0] == 20 && music_tag[1] == 0xFFFFFFFFu);   /* 21 stopped (its tail, if any, plays), 20 plays on */
    clock_ms += 200; dialogue_poll();
    assert(channels[1].active && !channels[2].active);
    clock_ms += 10;
    assert(dialogue_music_start(21, 255) == DIALOGUE_OK && channels[2].active);
    clock_ms += 10;
    assert(dialogue_music_start(23, 255) == DIALOGUE_OK && music_tag[0] == 23 && music_tag[1] == 21);   /* the oldest (20) made room */
    dialogue_music_kill();
    assert(!channels[1].active && !channels[2].active && music_tag[0] == 0xFFFFFFFFu && music_tag[1] == 0xFFFFFFFFu);
    /* ducking, OpenCE nondialog_gain (sound_manager.c :3429-3443): tag 15 is of a scripted dialogue class (index pak bit 7), tags 12 13 14 are not. While it plays every other
     * stream moves toward 0.7 by 0.03 a game tick, back toward 1.0 by 0.007; a dialogue class stream itself is never ducked. */
    dialogue_set_volumes(255, 255);
    clock_ms += 2000; dialogue_poll();
    assert(dialogue_duck_gain() == 1.0f);
    assert(dialogue_music_start(21, 255) == DIALOGUE_OK && channels[1].entry->tag == 12 && !(channels[1].entry->pak & PAK_DIALOGUE));
    const int full = volumes[1];
    assert(full > 200);
    assert(dialogue_play(15, 255) == DIALOGUE_OK && (channels[0].entry->pak & PAK_DIALOGUE) && volumes[0] == 255);
    clock_ms += 34; dialogue_poll();                                       /* 1.02 ticks of dialogue: 1 - 0.0306 */
    assert(dialogue_duck_gain() > 0.968f && dialogue_duck_gain() < 0.970f && volumes[1] < full && volumes[0] == 255);
    for (int i = 0; i < 14; ++i) {                                         /* sustained dialogue: down to 0.7 and held there */
        if (!dialogue_busy()) assert(dialogue_play(15, 255) == DIALOGUE_OK);
        clock_ms += 33; dialogue_poll();
    }
    assert(dialogue_duck_gain() == DUCK_GAIN && volumes[1] == (int)(full * 0.7f + 0.5f) && volumes[0] == 255);
    dialogue_stop();
    clock_ms += 667; dialogue_poll();                                      /* 20.01 ticks without dialogue: up by 0.14 */
    assert(dialogue_duck_gain() > 0.838f && dialogue_duck_gain() < 0.842f);
    assert(dialogue_play(12, 255) == DIALOGUE_OK && volumes[0] > 200 && volumes[0] < 255);   /* a sound of another class on the voice stream is ducked too (x20's foley) */
    dialogue_stop();
    clock_ms += 10000; dialogue_poll();
    assert(dialogue_duck_gain() == 1.0f && volumes[1] == full);
    dialogue_music_kill();
    assert(dialogue_init(argv[1]) == DIALOGUE_OK && live == 1);
    assert(dialogue_play(12, 255) == DIALOGUE_OK);
    for (int i = 0; i < 16; ++i) assert(dialogue_enqueue(13, 200) == DIALOGUE_OK);
    assert(dialogue_enqueue(14, 200) == DIALOGUE_BUSY);
    clock_ms += 100; dialogue_poll();
    assert(dialogue_busy() && channels[0].entry->tag == 13);
    dialogue_stop();
    assert(!dialogue_busy() && queue_read == queue_write);
    assert(dialogue_play(13, 255) == DIALOGUE_OK && dialogue_mouth_aperture() == 0.0f);   /* no curve in the index: no mouth */
    dialogue_stop();
    assert(dialogue_play(15, 255) == DIALOGUE_OK);
    dialogue_stop();
    assert(dialogue_play(12, 255) == DIALOGUE_OK);
    int received = 5;
    assert(!fill(channels[0].handle, CHANNEL_BYTES * 2 + 4, &received) && !received);
    dialogue_poll();
    assert(!dialogue_busy() && dialogue_last_error() == DIALOGUE_IO_ERROR);
    dialogue_shutdown(); dialogue_shutdown();
    assert(!live && !dialogue_busy());
    char path[512]; snprintf(path, sizeof(path), "%s/dialogue_index.bin", argv[1]);
    FILE *file = fopen(path, "r+b"); assert(file);
    fseek(file, 24 + 18, SEEK_SET); fputc(3, file); fclose(file); /* channels invalid */
    assert(dialogue_init(argv[1]) == DIALOGUE_INVALID && !live);
    puts("dialogue lifecycle, prefetch timing, music sequencing and corruption checks passed");
    return 0;
}

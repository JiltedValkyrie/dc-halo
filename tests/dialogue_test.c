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
static callback_t callbacks[4];
static uint64_t clock_ms;
static int allocated, live, starts[4], stopped[4], volumes[4];
static uint64_t timer_ms_gettime64(void) { return clock_ms; }
static int snd_stream_init_ex(int channels, size_t bytes) { assert(channels == 1 && bytes == 16384); ++live; return 0; }   /* channels PER STREAM: mono */
static int snd_stream_alloc(callback_t callback, int bytes) { assert(bytes == 16384); callbacks[allocated] = callback; return allocated++; }
static void snd_stream_destroy(int handle) { assert(handle >= 0 && handle < 4); }
static void snd_stream_shutdown(void) { --live; allocated = 0; }
static void snd_stream_stop(int handle) { ++stopped[handle]; }
static void snd_stream_volume(int handle, int volume) { assert(volume >= 0 && volume <= 255); volumes[handle] = volume; }
static void snd_stream_queue_enable(int handle) { (void)handle; }
static void snd_stream_queue_go(int handle) { (void)handle; }
static void snd_stream_start_adpcm(int handle, uint32_t rate, int stereo) {
    assert(rate == 8000 && !stereo);
    ++starts[handle];
    int received = 0;
    /* snd_stream_start_type prefills both halves of the ring back to back (snd_stream.c:544-545), each a request of half the ring */
    const unsigned char *data = callbacks[handle](handle, 8192, &received);
    assert(data && received == 8192);
    if (data[0] == 0xca) assert(data[199] == 0xca && data[200] == 0x08);
    else assert(data[0] == 0x12 && data[400] == 0x08);
    const unsigned char *second = callbacks[handle](handle, 8192, &received);
    assert(second && second != data && received == 8192 && second[0] == 0x08);   /* the clip ended in the first half: padding, in the other buffer */
    if (data[0] == 0xca) assert(data[199] == 0xca && data[200] == 0x08);          /* the second fill did not touch the first block */
    else assert(data[0] == 0x12 && data[400] == 0x08);
}
static int snd_stream_poll(int handle) { (void)handle; return 0; }
static char row_buffer[160];
static int pans[4] = { 128, 128, 128, 128 }, pan_calls;
static void snd_stream_pan(int handle, int left, int right) { assert(left == right && left >= 0 && left <= 255); pans[handle] = left; ++pan_calls; }
#include "../src/dialogue.c"

static float source_at[3];
static int source_known;
static int resolve_source(uint32_t object, float out[3], void *context) {   /* level.c cinematic_head */
    (void)context;
    if (!source_known || object != 5) return 0;
    memcpy(out, source_at, sizeof(float) * 3);
    return 1;
}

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
    assert(starts[3] == 1 && volumes[3] == 0);
    clock_ms = 200; dialogue_poll();
    assert(starts[3] == 2); /* start -> loop */
    clock_ms = 300; dialogue_poll();
    assert(starts[3] == 3); /* independent ADPCM loop restarts decoder */
    dialogue_music_stop();
    assert(starts[3] == 4); /* stop track */
    clock_ms = 400; dialogue_poll();
    assert(starts[3] == 4 && !channels[3].active);
    /* sound_looping_set_alternate: the alternate loop plays at once, comes back at each loop end, and the tail is the alternate's */
    assert(dialogue_music_start(21, 255) == DIALOGUE_OK && channels[3].entry->tag == 12 && !music_alternate[3]);
    dialogue_music_set_alternate(20, 1);   /* another looping sound, or none: nothing happens */
    assert(channels[3].entry->tag == 12 && !music_alternate[3]);
    dialogue_music_set_alternate(21, 1);
    assert(channels[3].entry->tag == 13 && music_alternate[3]);
    clock_ms += 200; dialogue_poll();
    assert(channels[3].entry->tag == 13);
    dialogue_music_stop();
    assert(channels[3].entry->tag == 14 && !music_alternate[3]);
    clock_ms += 200; dialogue_poll();
    assert(!channels[3].active);
    /* a "not a loop" lsnd plays its start sound, then its loop sound ONCE, and the track ends (sound_manager.c:3056) */
    assert(dialogue_music_take_finished() == 0xFFFFFFFFu);
    int before = starts[3];
    assert(dialogue_music_start(22, 255) == DIALOGUE_OK && channels[3].entry->tag == 12 && starts[3] == before + 1);
    clock_ms += 100; dialogue_poll();
    assert(channels[3].active && channels[3].entry->tag == 13 && starts[3] == before + 2 && dialogue_music_take_finished() == 0xFFFFFFFFu);   /* start -> loop sound */
    clock_ms += 100; dialogue_poll();
    assert(!channels[3].active && starts[3] == before + 2 && music_loop[3] == NULL);   /* played once: no restart */
    assert(dialogue_music_take_finished() == 22 && dialogue_music_take_finished() == 0xFFFFFFFFu);
    clock_ms += 500; dialogue_poll();
    assert(!channels[3].active && starts[3] == before + 2);   /* and it stays ended */
    before = starts[3];
    assert(dialogue_music_start(23, 255) == DIALOGUE_OK && channels[3].entry->tag == 14);
    clock_ms += 100; dialogue_poll();
    assert(!channels[3].active && starts[3] == before + 1 && dialogue_music_take_finished() == 23);   /* no start sound: the loop sound once */
    assert(dialogue_music_start(23, 255) == DIALOGUE_OK);
    dialogue_music_stop();   /* stopped while playing: not reported as finished */
    assert(!channels[3].active && dialogue_music_take_finished() == 0xFFFFFFFFu);
    /* looping sounds share the four streams with the voice (a cutscene's music and its foley, OpenCE game_sound.c: every looping sound is independent): the
     * second takes the next stream down, a tagged stop ends only its own, a third still has room */
    clock_ms += 1000; dialogue_poll();
    assert(dialogue_music_start(20, 255) == DIALOGUE_OK && channels[3].active && !channels[2].active);
    clock_ms += 10;
    assert(dialogue_music_start(21, 255) == DIALOGUE_OK && channels[3].active && channels[2].active && channels[2].entry->tag == 12);
    dialogue_music_stop_tag(21);
    assert(channels[3].active && music_tag[3] == 20 && music_tag[2] == 0xFFFFFFFFu);   /* 21 stopped (its tail, if any, plays), 20 plays on */
    clock_ms += 200; dialogue_poll();
    assert(channels[3].active && !channels[2].active);
    clock_ms += 10;
    assert(dialogue_music_start(21, 255) == DIALOGUE_OK && channels[2].active);
    clock_ms += 10;
    assert(dialogue_music_start(23, 255) == DIALOGUE_OK && music_tag[1] == 23 && music_tag[2] == 21 && music_tag[3] == 20);   /* a third loop: no eviction */
    dialogue_music_kill();
    for (unsigned i = 0; i < STREAMS; ++i) assert(!channels[i].active && music_tag[i] == 0xFFFFFFFFu);
    /* Pooled allocation (sound_manager.c sound_find_best_channel / sound_preempts_sound). Priorities, sound_classes.c: the fixture index gives tag 15 (a dialogue
     * line) 6 and tag 13 4; tags 12 and 14 carry none, so a voice sound falls back to 1 and a looping sound to 2. */
    clock_ms += 1000; dialogue_poll();
    assert(prio_of(find_entry(15, 0), CH_VOICE) == 6 && prio_of(find_entry(13, 0), CH_VOICE) == 4);
    assert(prio_of(find_entry(12, 0), CH_VOICE) == 1 && prio_of(find_entry(12, 0), CH_LOOP) == 2);
    assert(dialogue_music_start(20, 255) == DIALOGUE_OK);
    clock_ms += 10;
    assert(dialogue_music_start(21, 255) == DIALOGUE_OK);
    clock_ms += 10;
    assert(dialogue_music_start(23, 255) == DIALOGUE_OK);                                                  /* the loops on 3, 2, 1, oldest first */
    assert(dialogue_play(12, 255) == DIALOGUE_OK && channels[0].active && channels[0].kind == CH_VOICE);   /* the voice sound on 0: all four streams busy */
    assert(dialogue_busy() && dialogue_play(14, 255) == DIALOGUE_BUSY);                                    /* gameplay: one voice sound at a time, as before */
    /* a scene's second line of priority 1 outranks nothing (equal priority, distance 0 on both: OpenCE keeps the sound it has and drops the newcomer) */
    assert(dialogue_play_over(14, 255) == DIALOGUE_BUSY && channels[0].entry->tag == 12 && music_tag[1] == 23 && dialogue_last_error() == DIALOGUE_BUSY);
    /* tag 13 (4) outranks the voice sound (1) and the loops (2): the lowest priority goes, the voice sound; every loop plays on */
    assert(dialogue_play_over(13, 255) == DIALOGUE_OK && channels[0].entry->tag == 13 && music_tag[1] == 23 && music_tag[2] == 21 && music_tag[3] == 20);
    /* the dialogue line (6) takes the oldest loop (20, started first), not the voice sound of priority 4 */
    clock_ms += 10;
    assert(dialogue_play_over(15, 255) == DIALOGUE_OK && channels[3].kind == CH_VOICE && channels[3].entry->tag == 15 && music_tag[3] == 0xFFFFFFFFu);
    assert(channels[0].entry->tag == 13 && music_tag[2] == 21 && music_tag[1] == 23);
    /* the same sound again replaces itself (scripted_sound_new :537-540) and takes no further stream */
    assert(dialogue_play_over(15, 255) == DIALOGUE_OK && channels[3].kind == CH_VOICE && channels[3].entry->tag == 15 && channels[0].entry->tag == 13);
    /* a looping sound of priority 2 outranks neither voice sound nor an equal loop: refused, the streams are untouched; a loop already playing restarts in place */
    assert(dialogue_music_start(22, 255) == DIALOGUE_BUSY && music_tag[1] == 23 && music_tag[2] == 21 && channels[3].entry->tag == 15);
    const int restarts = starts[2];
    assert(dialogue_music_start(21, 255) == DIALOGUE_OK && starts[2] == restarts + 1 && music_tag[2] == 21);
    /* stopping a sound by tag ends that one only; a free stream takes the next loop */
    dialogue_stop_tag(15);
    assert(!channels[3].active && channels[0].active && dialogue_busy());
    assert(dialogue_music_start(22, 255) == DIALOGUE_OK && music_tag[3] == 22);
    /* the skip of a scene (dialogue_stop) ends every voice sound and the queue, never a loop */
    assert(dialogue_play_over(15, 255) == DIALOGUE_OK && channels[1].kind == CH_VOICE && music_tag[1] == 0xFFFFFFFFu);   /* all four busy again: a dialogue line takes the oldest loop (23) */
    dialogue_stop();
    for (unsigned i = 0; i < STREAMS; ++i) assert(channels[i].kind != CH_VOICE && !(channels[i].kind == CH_FREE && channels[i].active));
    assert(!dialogue_busy() && queue_read == queue_write);
    dialogue_music_kill();
    for (unsigned i = 0; i < STREAMS; ++i) assert(!channels[i].active && music_tag[i] == 0xFFFFFFFFu);
    /* two lines at once: the mouth follows the newest, and shuts when the newest ends while an older one plays on (tag 12 has a curve, 13 has none) */
    clock_ms += 1000; dialogue_poll();
    assert(dialogue_play_over(12, 255) == DIALOGUE_OK && dialogue_play_over(13, 255) == DIALOGUE_OK && channels[0].entry->tag == 12 && channels[1].entry->tag == 13);
    clock_ms += 34; assert(dialogue_mouth_aperture() == 0.0f);                                              /* the newest (13) has no curve */
    dialogue_stop_tag(13);
    assert(channels[0].active && dialogue_mouth_aperture() == 0.0f);                                        /* the older line's curve is not drawn on the newer speaker */
    dialogue_stop();
    assert(!dialogue_busy());
    /* teardown with all four busy (a retry, a map change): every stream stops and its AICA channel is released with the stream system */
    assert(dialogue_play_over(12, 255) == DIALOGUE_OK && dialogue_play_over(13, 255) == DIALOGUE_OK);
    assert(dialogue_music_start(20, 255) == DIALOGUE_OK && dialogue_music_start(21, 255) == DIALOGUE_OK);
    int stopped_before[STREAMS];
    for (unsigned i = 0; i < STREAMS; ++i) { assert(channels[i].active); stopped_before[i] = stopped[i]; }
    dialogue_stop(); dialogue_music_kill();
    for (unsigned i = 0; i < STREAMS; ++i) assert(!channels[i].active && stopped[i] == stopped_before[i] + 1);
    clock_ms += 10000; dialogue_poll();
    /* ducking, OpenCE nondialog_gain (sound_manager.c :3429-3443): tag 15 is of a scripted dialogue class (index pak bit 7), tags 12 13 14 are not. While it plays every other
     * stream moves toward 0.7 by 0.03 a game tick, back toward 1.0 by 0.007; a dialogue class stream itself is never ducked. */
    dialogue_set_volumes(255, 255);
    clock_ms += 2000; dialogue_poll();
    assert(dialogue_duck_gain() == 1.0f);
    assert(dialogue_music_start(21, 255) == DIALOGUE_OK && channels[3].entry->tag == 12 && !(channels[3].entry->pak & PAK_DIALOGUE));
    const int full = volumes[3];
    assert(full > 200);
    assert(dialogue_play(15, 255) == DIALOGUE_OK && (channels[0].entry->pak & PAK_DIALOGUE) && volumes[0] == 255);
    clock_ms += 34; dialogue_poll();                                       /* 1.02 ticks of dialogue: 1 - 0.0306 */
    assert(dialogue_duck_gain() > 0.968f && dialogue_duck_gain() < 0.970f && volumes[3] < full && volumes[0] == 255);
    for (int i = 0; i < 14; ++i) {                                         /* sustained dialogue: down to 0.7 and held there */
        if (!dialogue_busy()) assert(dialogue_play(15, 255) == DIALOGUE_OK);
        clock_ms += 33; dialogue_poll();
    }
    assert(dialogue_duck_gain() == DUCK_GAIN && volumes[3] == (int)(full * 0.7f + 0.5f) && volumes[0] == 255);
    dialogue_stop();
    clock_ms += 2000; dialogue_poll();                                     /* #492 C1: a 2 s stall moves the duck 4 ticks (DUCK_MAX_TICKS), not 60: no snap */
    assert(dialogue_duck_gain() > 0.727f && dialogue_duck_gain() < 0.729f);
    for (int i = 0; i < 16; ++i) { clock_ms += 33; dialogue_poll(); }      /* + 15.84 ticks without dialogue: 4 + 15.84 ticks, up by 0.139 */
    assert(dialogue_duck_gain() > 0.837f && dialogue_duck_gain() < 0.841f);
    assert(dialogue_play(12, 255) == DIALOGUE_OK && volumes[0] > 200 && volumes[0] < 255);   /* a sound of another class on the voice stream is ducked too (x20's foley) */
    dialogue_stop();
    for (int i = 0; i < 40; ++i) { clock_ms += 33; dialogue_poll(); }      /* back to 1.0 a frame at a time */
    assert(dialogue_duck_gain() == 1.0f && volumes[3] == full);
    dialogue_music_kill();
    /* a scene line with a source object (dialogue_play_at): OpenCE gain min / d beyond the snd!'s minimum distance, nothing beyond its maximum, the pan of the listener
     * frame (spatial.c). The camera at the origin looks along +y, its right is +x; class distances 3 and 20 wu. */
    {
        const float eye[3] = { 0, 0, 0 }, forward[3] = { 0, 1, 0 }, right[3] = { 1, 0, 0 };
        dialogue_set_volumes(255, 255);
        source_known = 1; source_at[0] = 0; source_at[1] = 3; source_at[2] = 0;
        assert(dialogue_play_at(12, 255, 5, 3.0f, 20.0f) == DIALOGUE_OK && channels[0].spatial && channels[0].source == 5);
        const int near_volume = volumes[0], calls = pan_calls;
        dialogue_spatial_update(eye, forward, right, resolve_source, NULL);
        assert(volumes[0] == near_volume && channels[0].pan == 128 && pan_calls == calls);   /* at the minimum distance: full, centred, no packet */
        source_at[0] = 6; source_at[1] = 0;                                                  /* 6 wu to the right: min / d = 0.5, pan 128 + 127 x 0.75 */
        dialogue_spatial_update(eye, forward, right, resolve_source, NULL);
        assert(volumes[0] == (int)(near_volume * 0.5f + 0.5f) && pans[0] == 223 && channels[0].pan == 223);
        source_at[0] = -12;                                                                  /* 12 wu to the left: 0.25, pan 128 - 95 */
        dialogue_spatial_update(eye, forward, right, resolve_source, NULL);
        assert(volumes[0] == (int)(near_volume * 0.25f + 0.5f) && pans[0] == 33);
        source_at[0] = 0; source_at[1] = -10;                                                /* behind: 0.3, centred */
        dialogue_spatial_update(eye, forward, right, resolve_source, NULL);
        assert(volumes[0] == (int)(near_volume * 0.3f + 0.5f) && pans[0] == 128);
        source_at[0] = 21; source_at[1] = 0;                                                 /* beyond the maximum distance: inaudible, the line runs on */
        dialogue_spatial_update(eye, forward, right, resolve_source, NULL);
        assert(volumes[0] == 0 && channels[0].muted && channels[0].active);
        source_at[0] = 0; source_at[1] = 2;                                                  /* inside the minimum distance: full, the pan shrunk (centred here) */
        dialogue_spatial_update(eye, forward, right, resolve_source, NULL);
        assert(volumes[0] == near_volume && !channels[0].muted && pans[0] == 128);
        source_known = 0;                                                                    /* an object the scene does not have: unspatialized */
        dialogue_spatial_update(eye, forward, right, resolve_source, NULL);
        assert(volumes[0] == near_volume && channels[0].pan == 128);
        dialogue_stop();
        /* no source (or no distances): unspatialized, as every line was before; a stream reused for a plain sound starts at full and centred */
        assert(dialogue_play_at(12, 255, 0xFFFFFFFFu, 3.0f, 20.0f) == DIALOGUE_OK && !channels[0].spatial);
        dialogue_stop();
        assert(dialogue_play_at(12, 255, 5, 0.0f, 0.0f) == DIALOGUE_OK && !channels[0].spatial);
        dialogue_stop();
        source_known = 1; source_at[0] = 12;
        assert(dialogue_play_at(12, 255, 5, 3.0f, 20.0f) == DIALOGUE_OK);
        dialogue_spatial_update(eye, forward, right, resolve_source, NULL);
        assert(channels[0].fade < 0.3f);
        dialogue_stop();
        assert(dialogue_play(12, 255) == DIALOGUE_OK && !channels[0].spatial && channels[0].fade == 1.0f && channels[0].pan == 128 && volumes[0] == near_volume);
        dialogue_stop();
    }
    /* long clips through fill, a stereo one (left nibbles) and a mono one, at offsets that are not on a sector: the output is exactly the left nibbles / the bytes of the pak,
     * block after block, then the padding; the stage reads each sector once (07_audio_readahead) */
    {
        char big_path[512];
        snprintf(big_path, sizeof(big_path), "%s/bigpak.bin", argv[1]);
        enum { PAK = 40000 };
        static uint8_t pak[PAK];
        for (int i = 0; i < PAK; i++) pak[i] = (uint8_t)(i * 7 + (i >> 8) * 13 + 3);
        FILE *w = fopen(big_path, "wb");
        assert(w && fwrite(pak, 1, PAK, w) == PAK);
        fclose(w);
        static const struct { uint32_t offset, size; uint8_t channels; uint32_t stage_reads; } cases[] = {
            { 1696, 30000, 2, 2 },   /* stereo: base 0, 16 KB a read, up to the end of the clip's last sector (32768): two */
            { 96, 20000, 1, 2 },     /* mono: base 0, 20480: two */
            { 4096, 8192, 1, 1 },    /* a clip on a sector boundary, half a stage: one */
        };
        for (unsigned k = 0; k < 3; k++) {
            static entry_t entry;
            entry = (entry_t){ .tag = 99, .offset = cases[k].offset, .size = cases[k].size, .samples = cases[k].size, .rate = 8000, .channels = cases[k].channels, .pak = 1 };
            channel_t *c = &channels[1];
            assert(!c->active && !c->file);
            c->file = fopen(big_path, "rb");
            assert(c->file);
#if DIALOGUE_READAHEAD
            setvbuf(c->file, NULL, _IONBF, 0);
#endif
            c->entry = &entry; c->position = 0; c->failed = 0; c->flip = 0;
            assert(!fseek(c->file, (long)entry.offset, SEEK_SET));   /* start_channel leaves the file at the clip, the plain read (DIALOGUE_READAHEAD 0) reads on from there */
            sread_open(&c->sr, c->file, STAGE(c), CHANNEL_BYTES, (entry.offset + entry.size + 2047u) / 2048u * 2048u);
            uint32_t made = 0;
            for (int block = 0; block < 12; block++) {
                int got = 0;
                const uint8_t *out = fill(c->handle, 8192, &got);
                assert(out && got == 8192 && !c->failed && ((uintptr_t)out & 31) == 0);
                for (int i = 0; i < 8192; i++, made++) {
                    uint8_t expect = 0x08;   /* past the clip: the padding */
                    if (cases[k].channels == 1) { if (made < entry.size) expect = pak[entry.offset + made]; }
                    else if (made < entry.size / 2) expect = (uint8_t)((pak[entry.offset + 2 * made] >> 4) | (pak[entry.offset + 2 * made + 1] & 0xf0));
                    assert(out[i] == expect);
                }
                if (c->position == entry.size) break;
            }
            assert(c->position == entry.size);
#if DIALOGUE_READAHEAD
            assert(c->sr.reads == cases[k].stage_reads && !c->sr.failed);
            assert(c->sr.base % 2048 == 0 && c->sr.limit % 2048 == 0);
#endif
            fclose(c->file);
            c->file = NULL; c->entry = NULL;
        }
    }
    /* the stage (07_audio_readahead): a clip is read from its own sector whole, once; the fixture's clips are far smaller than the 16 KB stage */
    {
        assert(dialogue_play(12, 255) == DIALOGUE_OK);
        channel_t *c = &channels[0];
        (void)c;
#if DIALOGUE_READAHEAD
        assert(c->sr.reads == 1 && c->sr.base == 0 && c->sr.len == c->sr.limit && c->sr.limit <= 1648 && c->sr.stage == STAGE(c));   /* the whole clip's sectors in one read */
        assert(c->file && c->sr.file == c->file && !c->sr.failed);
        assert(diag.disc_reads >= 1);
#endif
        dialogue_stop();
        assert(dialogue_diag_line(2, row_buffer, sizeof(row_buffer)) > 0 && strstr(row_buffer, "AUDIO disc "));
    }
    /* real hardware diagnostics (audio_diag.h): the wall-clock model of the ring, the underrun that no emulator shows, the rows */
    {
        adiag_reset(&diag);
        underrun_lines = 0;
        dialogue_set_volumes(255, 255);
        assert(dialogue_play(12, 255) == DIALOGUE_OK && !channels[1].active);
        assert(diag.starts == 1 && channels[0].dg.keyed && channels[0].dg.fed_samples == 32768 && adiag_ring_ms(&channels[0].dg) == 4096);   /* the prefill fed the whole ring: 32768 samples at 8000 Hz */
        assert(adiag_margin_ms(&channels[0].dg, clock_ms) == 4096);
        const unsigned skipped = diag.vol_skipped;
        dialogue_set_volumes(255, 255);
        assert(diag.vol_skipped == skipped + 1);   /* the same volume is not sent again */
        clock_ms += 30; dialogue_poll();
        assert(diag.polls == 1 && diag.dry_polls == 0 && diag.margin_min_ms == 4066 && diag.episodes == 0);   /* a healthy poll */
        int refilled = 0;
        assert(fill(channels[0].handle, 8192, &refilled) && refilled == 8192);
        assert(diag.refills == 1 && diag.early_refills == 1 && channels[0].dg.fed_samples == 32768 + 16384);   /* KOS asked with 4066 of 4096 ms still buffered: a bogus play position */
        channels[0].dg.fed_samples = 0;            /* nothing arrived: the AICA is playing stale data */
        clock_ms += 10; dialogue_poll();
        assert(diag.dry_polls == 1 && diag.episodes == 1 && diag.margin_min_ms == -40 && channels[0].dg.in_deficit);
        clock_ms += 10; dialogue_poll();
        assert(diag.dry_polls == 2 && diag.episodes == 1 && diag.margin_min_ms == -50 && underrun_lines == 1);   /* one run, counted once, printed once */
        char row[160];
        assert(dialogue_diag_line(0, row, sizeof(row)) > 0 && strstr(row, "AUDIO 1 live") && strstr(row, "margin min -50 ms") && strstr(row, "dry 2 (1 runs)"));
        assert(dialogue_diag_line(1, row, sizeof(row)) > 0 && strstr(row, "gap max 10") && strstr(row, "steals 0"));
        /* #492: the crash page / VERBOSE audio row: stream 0 plays tag 12 at the volume last sent, the other three idle */
        snprintf(row_buffer, sizeof(row_buffer), "A %d - - - D1 S0 K100 M255 R%u", channels[0].sent_volume, (unsigned)diag.fill_ms_max);   /* the crash page's short form */
        assert(dialogue_volume_line(row, sizeof(row), 0) == strlen(row_buffer) && !strcmp(row, row_buffer));
        snprintf(row_buffer, sizeof(row_buffer), "AUD %d/12 - - - DRY 1 ST 0 DK 100 M 255 R %u", channels[0].sent_volume, (unsigned)diag.fill_ms_max);   /* VERBOSE, with the tags and R the longest refill (level.c adds IO) */
        assert(dialogue_volume_line(row, sizeof(row), 1) == strlen(row_buffer) && !strcmp(row, row_buffer));
        assert(dialogue_volume_line(row, 12, 1) == 11 && strlen(row) == 11);   /* a short buffer: cut, still terminated */
        {   /* the crash page's worst case: four 3 digit volumes, held counts and refill, + " F" and 4 digits, inside its 46 columns */
            const unsigned e = diag.episodes, st = diag.steals, f = diag.fill_ms_max;
            const int v[4] = { channels[0].sent_volume, channels[1].sent_volume, channels[2].sent_volume, channels[3].sent_volume }, a[4] = { channels[0].active, channels[1].active, channels[2].active, channels[3].active };
            diag.episodes = 12345; diag.steals = 678; diag.fill_ms_max = 54321; duck = 1.0f;
            for (int i = 0; i < 4; ++i) { channels[i].active = 1; channels[i].sent_volume = 255; }
            assert(dialogue_volume_line(row, sizeof(row), 0) == 40 && !strcmp(row, "A 255 255 255 255 D99 S99 K100 M255 R999"));
            assert(strlen(row) + strlen(" F1915") <= 46);
            assert(dialogue_volume_line(row, sizeof(row), 1) > 0 && strstr(row, " R 54321") && strlen(row) + strlen(" IO 4294967") <= 125);   /* the VERBOSE row + level.c IO inside vb_text's 126 */
            diag.episodes = e; diag.steals = st; diag.fill_ms_max = f;
            for (int i = 0; i < 4; ++i) { channels[i].active = a[i]; channels[i].sent_volume = v[i]; }
        }
        assert(dialogue_play(12, 255) == DIALOGUE_BUSY);
        assert(dialogue_play_over(12, 255) == DIALOGUE_OK && diag.steals == 0 && diag.starts == 2);   /* the same sound again: stops its twin first, no steal */
        dialogue_stop();
        assert(dialogue_play_over(13, 255) == DIALOGUE_OK && dialogue_play_over(14, 255) == DIALOGUE_OK);
        assert(dialogue_music_start(20, 255) == DIALOGUE_OK && dialogue_music_start(21, 255) == DIALOGUE_OK);
        const unsigned steals = diag.steals;
        assert(dialogue_play_over(15, 255) == DIALOGUE_OK && diag.steals == steals + 1);   /* all four busy: the line took a loop's stream */
        dialogue_stop(); dialogue_music_kill();
        assert(!live_streams());
    }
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
    /* ping-pong output (07_audio_pingpong): consecutive fills write alternate halves, so the block KOS is still DMA-ing from is never the one being written */
    {
        channel_t *c = &channels[0];
        uint8_t *prefill = c->buffer + OUT_BYTES * (size_t)c->flip;   /* the start's own fill wrote the half flip points at */
        int got1 = 0, got2 = 0, got3 = 0;
        uint8_t *a = fill(c->handle, 4096, &got1);
        uint8_t keep[4096];
        memcpy(keep, a, sizeof(keep));
        uint8_t *b = fill(c->handle, 4096, &got2);
        assert(got1 == 4096 && got2 == 4096 && a != b && (size_t)(a > b ? a - b : b - a) == OUT_BYTES && a != prefill);
        assert(!memcmp(keep, a, sizeof(keep)));                                           /* the second fill left the first block alone */
        uint8_t *a2 = fill(c->handle, 4096, &got3);
        assert(a2 == a && a >= c->buffer && b >= c->buffer && a + OUT_BYTES <= STAGE(c) && b + OUT_BYTES <= STAGE(c));   /* both halves lie before the stage */
        assert(((uintptr_t)a & 31) == 0 && ((uintptr_t)b & 31) == 0);                      /* both halves stay 32 byte aligned for the G2 DMA */
        int none = 5;
        assert(!fill(c->handle, CHANNEL_BYTES + 4, &none) && !none);                       /* more than a half holds: refused */
        c->failed = 0;
    }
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

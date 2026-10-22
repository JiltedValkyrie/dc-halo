/* Title music stays on CD. AICA and SH4 buffers stay bounded. */
#include <kos.h>
#include <dc/sound/stream.h>
#include <dc/sound/sfxmgr.h>
#include <stdio.h>
#include <string.h>
#include "audio.h"

#define BUFFER_BYTES (64 * 1024)
static int16_t samples[BUFFER_BYTES] __attribute__((aligned(32)));
static snd_stream_hnd_t stream = SND_STREAM_INVALID;
static FILE *music;
static uint32_t payload_bytes, loop_byte, position;
static int failed, ready, last_volume = -1;
static sfxhnd_t effects[3];

static void *fill(snd_stream_hnd_t handle, int requested, int *received) {
    (void)handle;
    /* Installed KOS snd_stream_fill passes BYTES (its header says samples). */
    if (requested < 0 || (requested & 3) || (size_t)requested > sizeof(samples)) {
        failed = 1;
        *received = 0;
        return NULL;
    }
    size_t bytes = (size_t)requested, done = 0;
    while (done < bytes && !failed) {
        if (position == payload_bytes) {
            if (fseek(music, 16 + loop_byte, SEEK_SET)) {
                failed = 1;
                break;
            }
            position = loop_byte;
        }
        size_t count = payload_bytes - position;
        if (count > bytes - done) count = bytes - done;
        size_t got = fread((char *)samples + done, 1, count, music);
        position += got;
        done += got;
        if (got != count) failed = 1;
    }
    if (done < bytes) memset((char *)samples + done, 0, bytes - done);
    *received = requested;
    return samples;
}

void audio_init(void) {
    if (snd_stream_init_ex(2, BUFFER_BYTES) < 0) return;
    static const char *paths[] = {"/cd/cursor.pcm", "/cd/forward.pcm", "/cd/back.pcm"};
    for (int i = 0; i < 3; ++i)
        effects[i] = snd_sfx_load_ex(paths[i], 22050, 16, 1);

    music = fopen("/cd/music.dat", "rb");
    if (!music) return;
    uint32_t header[4];
    /* header[1] is the stream's sample rate: 44100 since 2026-10-22 (tools/extract-menu-audio.py MUSIC_RATE, the retail rate), 22050 in a file made before. The buffers need
     * no change at the higher rate: BUFFER_BYTES per channel is bytes, not time (64 KB per channel = 0.37 s of 44100 Hz stereo PCM16, 176 KB/s, refilled by audio_update every frame). */
    if (fread(header, 1, 16, music) != 16 || memcmp(header, "DCM1", 4) ||
        (header[1] != 22050 && header[1] != 32000 && header[1] != 44100) || header[2] >= header[3] ||
        (header[2] & 3) || (header[3] & 3) || header[3] > 100 * 1024 * 1024u)
        goto invalid;
    if (fseek(music, 0, SEEK_END) || ftell(music) != (long)header[3] + 16 ||
        fseek(music, 16, SEEK_SET)) goto invalid;
    loop_byte = header[2];
    payload_bytes = header[3];
    stream = snd_stream_alloc(fill, BUFFER_BYTES);
    if (stream == SND_STREAM_INVALID) goto invalid;
    snd_stream_start(stream, header[1], 1);
    snd_stream_volume(stream, 204);
    ready = !failed;
    return;
invalid:
    fclose(music);
    music = NULL;
}

void audio_shutdown(void) {
    if (stream != SND_STREAM_INVALID) {
        snd_stream_stop(stream);
        snd_stream_destroy(stream);
        stream = SND_STREAM_INVALID;
    }
    if (music) {
        fclose(music);
        music = NULL;
    }
    for (int i = 0; i < 3; ++i)
        if (effects[i]) {
            snd_sfx_unload(effects[i]);
            effects[i] = 0;
        }
    snd_stream_shutdown();
    ready = 0;
    failed = 0;
    last_volume = -1;
    position = 0;
}

void audio_update(const menu_t *menu, menu_sound_t event) {
    if (stream != SND_STREAM_INVALID) {
        int volume = menu->music_enabled ? menu->music_volume * 255 / 10 : 0;
        if (volume != last_volume) {
            snd_stream_volume(stream, volume);
            last_volume = volume;
        }
        if (snd_stream_poll(stream) < 0 || failed) {
            snd_stream_destroy(stream);
            stream = SND_STREAM_INVALID;
            fclose(music);
            music = NULL;
            ready = 0;
        }
    }
    if (menu->effects_enabled && event >= MENU_MOVE && event <= MENU_BACK && effects[event])
        snd_sfx_play(effects[event], 180, 128);
}

/* Keeps the music stream fed outside the menu loop (level viewer). */
void audio_poll(void) {
    if (stream != SND_STREAM_INVALID && (snd_stream_poll(stream) < 0 || failed)) {
        snd_stream_destroy(stream);
        stream = SND_STREAM_INVALID;
        fclose(music);
        music = NULL;
        ready = 0;
    }
}

int audio_music_ready(void) { return ready; }

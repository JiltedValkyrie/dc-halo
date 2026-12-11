/* Bounded pre-encoded PowerVR frames + PCM. Playback follows elapsed time;
 * late frames are skipped, not queued. CPU never decodes video. */
#include "map.h"
#include <kos.h>
#include <dc/sound/stream.h>
#include <limits.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include "video.h"
#include "dce_mem.h"

#define AUDIO_BUFFER (32 * 1024)
static FILE *pcm;
static int audio_failed;
static int16_t audio_chunk[AUDIO_BUFFER / 2] __attribute__((aligned(32)));

static void *fill(snd_stream_hnd_t hnd, int bytes, int *received) {
    (void)hnd;
    /* Installed KOS passes bytes, despite its callback header comment. */
    if (bytes <= 0 || (bytes & 3) || (size_t)bytes > sizeof(audio_chunk)) {
        static uint8_t rejected_once;   /* named once: KOS asks every half buffer */
        if (!rejected_once) { rejected_once = 1; printf("VIDEO: audio fill rejected (%s) requested %d bytes cap %u\n", bytes <= 0 ? "empty size" : (bytes & 3) ? "not a multiple of 4" : "over the cap", bytes, (unsigned)sizeof(audio_chunk)); }
        audio_failed = 1;
        *received = 0;
        return NULL;
    }
    size_t got = fread(audio_chunk, 1, (size_t)bytes, pcm);
    if (ferror(pcm)) audio_failed = 1;
    if (got < (size_t)bytes)
        dce_memset((char *)audio_chunk + got, 0, (size_t)bytes - got);
    *received = bytes;
    return audio_chunk;
}

static int valid_name(const char *name) {
    if (!name || !*name || strlen(name) > 31) return 0;
    for (const char *p = name; *p; ++p)
        if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_' || *p == '-'))
            return 0;
    return 1;
}

static video_result_t open_movie(const char *name, FILE **video, FILE **sound, uint32_t head[8]) {
    char path[80];
    *video = *sound = NULL;
    if (!valid_name(name)) return VIDEO_INVALID;
    snprintf(path, sizeof(path), "%s/video/%s.vqv", map_root(), name);
    *video = fopen(path, "rb");
    snprintf(path, sizeof(path), "%s/video/%s.pcm", map_root(), name);
    *sound = fopen(path, "rb");
    if (!*video || !*sound) return VIDEO_MISSING;
    if (fread(head, 1, 32, *video) != 32 || memcmp(head, "DCVV", 4)) return VIDEO_INVALID;
    uint32_t frames = head[1], fps = head[2], side = head[3], frame_bytes = head[4];
    if (!frames || !fps || fps > 60 || side < 16 || side > 512 || (side & (side - 1)) ||
        frame_bytes != 2048 + (side / 2) * (side / 2) || frames > (INT32_MAX - 32u) / frame_bytes)
        return VIDEO_INVALID;
    if (fseek(*video, 0, SEEK_END) || ftell(*video) != (long)(32 + frames * frame_bytes) ||
        fseek(*video, 32, SEEK_SET) || fseek(*sound, 0, SEEK_END)) return VIDEO_INVALID;
    long audio_bytes = ftell(*sound);
    if (audio_bytes <= 0 || (audio_bytes & 3) || fseek(*sound, 0, SEEK_SET)) return VIDEO_INVALID;
    return VIDEO_COMPLETE;
}

video_result_t video_check(const char *name) {
    FILE *video, *sound;
    uint32_t head[8];
    video_result_t result = open_movie(name, &video, &sound, head);
    if (video) fclose(video);
    if (sound) fclose(sound);
    return result;
}

/* A 4:3 movie needs pillarboxing on a display stretched wider: the 640x480 frame is squeezed by xsq (menu.h video_xsq: 1 on 4:3, 0.833 on 16:10, 0.75 on 16:9). */
static void draw_frame(const pvr_poly_hdr_t *header, float xsq) {
    float x0 = 320.0f - 320.0f * xsq, x1 = 320.0f + 320.0f * xsq;
    pvr_vertex_t v = {0};
    v.argb = 0xffffffff;
    v.z = 1.0f;
    pvr_wait_ready();
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim((void *)header, sizeof(*header));
    v.flags = PVR_CMD_VERTEX; v.x = x0; v.y = 0; v.u = 0; v.v = 0; pvr_prim(&v, sizeof(v));
    v.x = x1; v.u = 1; pvr_prim(&v, sizeof(v));
    v.x = x0; v.y = 480; v.u = 0; v.v = 1; pvr_prim(&v, sizeof(v));
    v.flags = PVR_CMD_VERTEX_EOL; v.x = x1; v.u = 1; pvr_prim(&v, sizeof(v));
    pvr_list_finish();
    pvr_scene_finish();
}

static unsigned buttons(void) {
    maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st = dev ? maple_dev_status(dev) : NULL;
    return st ? st->buttons : 0;
}

video_result_t video_play(const char *name, float xsq, int volume) {
    FILE *video;
    uint32_t head[8];
    void *buffer = NULL;
    pvr_ptr_t texture = NULL;
    snd_stream_hnd_t stream = SND_STREAM_INVALID;
    int stream_system = 0;
    video_result_t result = open_movie(name, &video, &pcm, head);
    if (result < 0) goto cleanup;
    uint32_t frames = head[1], fps = head[2], side = head[3], frame_bytes = head[4];
    buffer = memalign(32, frame_bytes);
    texture = pvr_mem_malloc(frame_bytes);
    if (!buffer || !texture) { result = VIDEO_NO_MEMORY; goto cleanup; }
    pvr_poly_cxt_t cxt;
    pvr_poly_hdr_t header;
    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED | PVR_TXRFMT_VQ_ENABLE,
                     side, side, texture, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile(&header, &cxt);
    if (snd_stream_init_ex(2, AUDIO_BUFFER) < 0) { result = VIDEO_AUDIO_ERROR; goto cleanup; }
    stream_system = 1;
    stream = snd_stream_alloc(fill, AUDIO_BUFFER);
    if (stream == SND_STREAM_INVALID) { result = VIDEO_AUDIO_ERROR; goto cleanup; }
    audio_failed = 0;
    /* Queueing ensures initial sound never plays briefly at full volume. */
    snd_stream_queue_enable(stream);
    snd_stream_start(stream, 22050, 1);
    snd_stream_volume(stream, volume < 0 ? 0 : volume > 255 ? 255 : volume);
    uint64_t start = timer_ms_gettime64();
    snd_stream_queue_go(stream);
    unsigned shown = ~0u, previous = buttons();
    for (;;) {
        unsigned current = buttons(), pressed = current & ~previous;
        previous = current;
        if (pressed & (CONT_START | CONT_A)) { result = VIDEO_SKIPPED; break; }
        unsigned frame = (unsigned)((timer_ms_gettime64() - start) * fps / 1000);
        if (frame >= frames) break;
        if (snd_stream_poll(stream) < 0 || audio_failed) { result = VIDEO_AUDIO_ERROR; break; }
        if (frame != shown) {
            if (fseek(video, 32 + (long)frame * (long)frame_bytes, SEEK_SET) ||
                fread(buffer, 1, frame_bytes, video) != frame_bytes) { result = VIDEO_IO_ERROR; break; }
            pvr_wait_ready();  /* last scene may still sample this texture */
            pvr_txr_load(buffer, texture, frame_bytes);
            shown = frame;
        }
        draw_frame(&header, xsq);
    }
cleanup:
    if (stream != SND_STREAM_INVALID) {
        snd_stream_stop(stream);
        snd_stream_destroy(stream);
    }
    if (stream_system) snd_stream_shutdown();
    if (texture) { pvr_wait_ready(); pvr_mem_free(texture); }
    free(buffer);
    if (video) fclose(video);
    if (pcm) fclose(pcm);
    pcm = NULL;
    return result;
}

int intro_play(float xsq) { return video_play("intro", xsq, 255); }

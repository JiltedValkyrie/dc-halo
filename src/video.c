/* Intro movie: pre-encoded PowerVR VQ frames (tools/assets/convert_video.py) + 16-bit PCM audio.
 * The audio clock drives the frame number; START or A skips. */
#include <kos.h>
#include <dc/sound/stream.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include "video.h"

#define AUDIO_BUFFER (32 * 1024)

static FILE *pcm;
static int audio_ended;
static int16_t audio_chunk[AUDIO_BUFFER / 2] __attribute__((aligned(32)));

static void *fill(snd_stream_hnd_t hnd, int bytes, int *received) {
    (void)hnd;
    if (bytes < 0 || (size_t)bytes > sizeof(audio_chunk)) {   /* installed KOS passes BYTES here */
        *received = 0;
        return NULL;
    }
    size_t got = pcm ? fread(audio_chunk, 1, (size_t)bytes, pcm) : 0;
    if (got < (size_t)bytes) {
        memset((char *)audio_chunk + got, 0, (size_t)bytes - got);
        audio_ended = 1;
    }
    *received = bytes;
    return audio_chunk;
}

static void draw_frame(const pvr_poly_hdr_t *header) {
    pvr_vertex_t v = { 0 };
    v.argb = 0xffffffff;
    v.z = 1.0f;
    pvr_wait_ready();
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim((void *)header, sizeof(*header));
    v.flags = PVR_CMD_VERTEX; v.x = 0; v.y = 0; v.u = 0; v.v = 0; pvr_prim(&v, sizeof(v));
    v.x = 640; v.u = 1; pvr_prim(&v, sizeof(v));
    v.x = 0; v.y = 480; v.u = 0; v.v = 1; pvr_prim(&v, sizeof(v));
    v.flags = PVR_CMD_VERTEX_EOL; v.x = 640; v.u = 1; pvr_prim(&v, sizeof(v));
    pvr_list_finish();
    pvr_scene_finish();
}

int intro_play(void) {
    FILE *video = fopen("/cd/a10/video/intro.vqv", "rb");
    pcm = fopen("/cd/a10/video/intro.pcm", "rb");
    if (!video || !pcm) {
        if (video) fclose(video);
        if (pcm) fclose(pcm);
        pcm = NULL;
        return -1;
    }
    uint32_t head[8];
    if (fread(head, 1, sizeof(head), video) != sizeof(head) || memcmp(head, "DCVV", 4)) goto fail;
    uint32_t frames = head[1], fps = head[2], side = head[3], frame_bytes = head[4];
    if (!frames || !fps || fps > 60 || side < 8 || side > 512 || frame_bytes != 2048 + (side / 2) * (side / 2)) goto fail;

    void *buffer = memalign(32, frame_bytes);
    pvr_ptr_t texture = pvr_mem_malloc(frame_bytes);
    if (!buffer || !texture) {
        free(buffer);
        goto fail;
    }
    pvr_poly_cxt_t cxt;
    pvr_poly_hdr_t header;
    pvr_poly_cxt_txr(&cxt, PVR_LIST_OP_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED | PVR_TXRFMT_VQ_ENABLE,
                     side, side, texture, PVR_FILTER_BILINEAR);
    cxt.gen.culling = PVR_CULLING_NONE;
    cxt.txr.uv_clamp = PVR_UVCLAMP_UV;
    pvr_poly_compile(&header, &cxt);

    snd_stream_init_ex(2, AUDIO_BUFFER);
    snd_stream_hnd_t stream = snd_stream_alloc(fill, AUDIO_BUFFER);
    audio_ended = 0;
    if (stream != SND_STREAM_INVALID)
        snd_stream_start(stream, 22050, 1);   /* stereo, interleaved */

    uint64_t start = timer_ms_gettime64();
    unsigned shown = ~0u, previous = 0;
    for (;;) {
        maple_device_t *dev = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
        cont_state_t *st = dev ? maple_dev_status(dev) : NULL;
        unsigned pressed = st ? st->buttons & ~previous : 0;
        previous = st ? st->buttons : 0;
        if (pressed & (CONT_START | CONT_A))
            break;
        unsigned frame = (unsigned)((timer_ms_gettime64() - start) * fps / 1000);
        if (frame >= frames)
            break;
        if (stream != SND_STREAM_INVALID && snd_stream_poll(stream) < 0)
            break;
        if (frame != shown) {
            if (fseek(video, 32 + (long)frame * (long)frame_bytes, SEEK_SET) == 0 &&
                fread(buffer, 1, frame_bytes, video) == frame_bytes) {
                pvr_txr_load(buffer, texture, frame_bytes);
                shown = frame;
            } else {
                break;
            }
        }
        draw_frame(&header);
    }
    if (stream != SND_STREAM_INVALID) {
        snd_stream_stop(stream);
        snd_stream_destroy(stream);
    }
    snd_stream_shutdown();
    pvr_wait_ready();
    pvr_mem_free(texture);
    free(buffer);
    fclose(video);
    fclose(pcm);
    pcm = NULL;
    return 0;
fail:
    fclose(video);
    fclose(pcm);
    pcm = NULL;
    return -1;
}

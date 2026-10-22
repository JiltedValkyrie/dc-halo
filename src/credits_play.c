/* The credits roll on the Dreamcast (src/credits.h): untextured PVR polygons for the drawn background, the HUD font for the text, the movie's music streamed
 * from the CD like the title music (src/audio.c). Coordinates are the movie's 640 x 480 picture. */
#include <kos.h>
#include <dc/sound/stream.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "credits.h"
#include "hud.h"
#include "musicstream.h"

/* ---- music: a DCM file (src/musicstream.h; tools/assets/export_credits_audio.py writes DCM1 at 22050 Hz, or 44100 Hz with --rate 44100): stereo signed 16-bit PCM, played once ---- */
#define CREDITS_BUFFER (64 * 1024)
static int16_t pcm[CREDITS_BUFFER] __attribute__((aligned(32)));
static FILE *music;
static uint32_t payload, played;
static void *fill(snd_stream_hnd_t handle, int requested, int *received) {
    (void)handle;
    size_t want = requested < 0 ? 0 : (size_t)requested > sizeof(pcm) ? sizeof(pcm) : (size_t)requested, got = 0;
    if (music && played < payload) {
        size_t left = payload - played;
        got = fread(pcm, 1, want < left ? want : left, music);
        played += (uint32_t)got;
    }
    if (got < want) memset((char *)pcm + got, 0, want - got);   /* past the end: silence */
    *received = (int)want;
    return pcm;
}
static snd_stream_hnd_t music_start(const char *path, int volume) {
    dcm_info_t info;
    music = path ? fopen(path, "rb") : NULL;
    if (!music) return SND_STREAM_INVALID;
    if (music_probe(music, &info) != DCM_OK || fseek(music, (long)info.data_offset, SEEK_SET)) { fclose(music); music = NULL; return SND_STREAM_INVALID; }
    payload = info.payload_bytes; played = 0;
    if (snd_stream_init_ex(2, CREDITS_BUFFER) < 0) { fclose(music); music = NULL; return SND_STREAM_INVALID; }
    snd_stream_hnd_t s = snd_stream_alloc(fill, CREDITS_BUFFER);
    if (s == SND_STREAM_INVALID) { snd_stream_shutdown(); fclose(music); music = NULL; return s; }
    snd_stream_start(s, info.rate, 1);   /* the file's rate: 64 KB per channel is bytes, 0.37 s at 44100 Hz, 0.74 s at 22050 Hz; nothing else reads the disc during the roll */
    snd_stream_volume(s, volume);
    return s;
}
static void music_stop(snd_stream_hnd_t s) {
    if (s != SND_STREAM_INVALID) { snd_stream_stop(s); snd_stream_destroy(s); snd_stream_shutdown(); }
    if (music) { fclose(music); music = NULL; }
}

/* ---- drawing ---- */
static pvr_poly_hdr_t flat;
static uint32_t argb(float a, uint32_t rgb) { int k = (int)(shz_clampf(a, 0.0f, 1.0f) * 255.0f); return (uint32_t)k << 24 | (rgb & 0xffffffu); }
static void quad4(const float x[4], const float y[4], const uint32_t c[4], float z) {   /* corners 0 1 2 3 = top left, top right, bottom left, bottom right */
    pvr_prim(&flat, sizeof(flat));
    pvr_vertex_t v;
    memset(&v, 0, sizeof(v));
    for (int i = 0; i < 4; i++) {
        v.flags = i == 3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v.x = x[i] * hud_scale_x; v.y = y[i] * hud_scale; v.z = z; v.argb = c[i];
        pvr_prim(&v, sizeof(v));
    }
}
static void rect(float x0, float y0, float x1, float y1, uint32_t top, uint32_t bottom, float z) {
    const float x[4] = { x0, x1, x0, x1 }, y[4] = { y0, y0, y1, y1 };
    const uint32_t c[4] = { top, top, bottom, bottom };
    quad4(x, y, c, z);
}
/* a ring of `segments` quads between radii r0 and r1, from angle a0 to a1 */
static void arc(float cx, float cy, float r0, float r1, float a0, float a1, int segments, uint32_t color, float z) {
    for (int i = 0; i < segments; i++) {
        shz_sincos_t s = shz_sincosf(shz_lerpf(a0, a1, (float)i / (float)segments)), e = shz_sincosf(shz_lerpf(a0, a1, (float)(i + 1) / (float)segments));
        const float x[4] = { cx + s.cos * r0, cx + e.cos * r0, cx + s.cos * r1, cx + e.cos * r1 };
        const float y[4] = { cy + s.sin * r0, cy + e.sin * r0, cy + s.sin * r1, cy + e.sin * r1 };
        const uint32_t c[4] = { color, color, color, color };
        quad4(x, y, c, z);
    }
}

/* the movie's background: blue-black, the ring emblem (two rings, the notched band on the right), the diagonal streak, the left rule */
static void draw_background(float a, float t) {
    rect(0, CREDITS_TOP, 640, CREDITS_BOTTOM, argb(a, 0x05090e), argb(a, 0x0b1822), 100.0f);
    const float cx = 380.0f, cy = 236.0f, spin = t * 0.01f;
    arc(cx, cy, 178.0f, 181.0f, spin, spin + 6.2832f, 48, argb(a * 0.45f, 0x2d5466), 110.0f);
    arc(cx, cy, 128.0f, 130.0f, spin, spin + 6.2832f, 40, argb(a * 0.35f, 0x2d5466), 110.0f);
    for (int k = 0; k < 9; k++)   /* the notches of the band */
        arc(cx, cy, 140.0f, 168.0f, spin - 0.9f + k * 0.2f, spin - 0.9f + k * 0.2f + 0.12f, 2, argb(a * 0.30f, 0x2d5466), 111.0f);
    const float sx[4] = { -20.0f, 660.0f, -20.0f, 660.0f }, sy[4] = { 250.0f, 412.0f, 256.0f, 420.0f };
    const uint32_t sc[4] = { argb(a * 0.35f, 0x6fa3c8), argb(a * 0.45f, 0x8a5a7a), argb(a * 0.10f, 0x6fa3c8), argb(a * 0.15f, 0x8a5a7a) };
    quad4(sx, sy, sc, 120.0f);
    rect(56.0f, CREDITS_TOP, 58.0f, CREDITS_BOTTOM, argb(a * 0.55f, 0x7d8b96), argb(a * 0.55f, 0x7d8b96), 130.0f);
}

static void draw_text(float t, float a) {
    const float scale = shz_divf(CREDITS_PITCH * 0.85f, hud_text_height(1.0f));
    for (unsigned i = 0; i < credits_line_count; i++) {
        const credits_line_t *l = &credits_lines[i];
        float y = credits_line_y(i, t);
        if (l->kind == CREDITS_BLANK || y < CREDITS_TOP - CREDITS_PITCH || y > CREDITS_BOTTOM) continue;
        hud_text(CREDITS_X, y, l->text, scale, 64, argb(a, l->kind == CREDITS_HEADER ? 0xe4ecf2 : 0x4f9ee6));
    }
}

static void draw_stars(float a, float t) {
    rect(0, CREDITS_TOP, 640, CREDITS_BOTTOM, argb(a, 0x04030c), argb(a, 0x0a0816), 100.0f);
    uint32_t seed = 0x1234567u;
    for (int i = 0; i < 160; i++) {   /* a fixed field: the same stars every frame */
        seed = seed * 1664525u + 1013904223u; float x = (float)(seed >> 22) * 0.625f;
        seed = seed * 1664525u + 1013904223u; float y = CREDITS_TOP + (float)(seed >> 23) * 0.703f;
        seed = seed * 1664525u + 1013904223u; float b = 0.25f + (float)(seed >> 24) / 340.0f;
        rect(x, y, x + 1.5f, y + 1.5f, argb(a * b, 0xdfe6ff), argb(a * b, 0xdfe6ff), 105.0f);
    }
    const float grow = 1.0f + (t - CREDITS_STARS_IN) * 0.04f;   /* the slow push in */
    for (int k = 0; k < 4; k++) {   /* the blue star: a glow of four widening layers */
        float r = (3.0f + k * k * 4.0f) * grow, o = a * (k == 0 ? 1.0f : 0.35f / (float)k);
        arc(235.0f, 128.0f, 0.0f, r, 0.0f, 6.2832f, 16, argb(o, k == 0 ? 0xeef4ff : 0x3d5cff), 106.0f + k);
    }
}

static void draw_logo(float a) {
    rect(0, 0, 640, 480, argb(a, 0xf4fafd), argb(a, 0xcfe4ef), 100.0f);
    const float scale = 3.2f, w = hud_text_width("BUNGIE", scale), x = (640.0f - w) * 0.5f, y = 268.0f;
    arc(330.0f, 330.0f, 120.0f, 125.0f, 3.65f, 4.95f, 24, argb(a * 0.8f, 0x8e9499), 110.0f);   /* the swoosh over the letters */
    arc(x + w * 0.79f, y - 18.0f, 0.0f, 13.0f, 0.0f, 6.2832f, 16, argb(a, 0x2f8fd4), 111.0f);   /* the blue dot of the i */
    hud_text(x, y, "BUNGIE", scale, 8, argb(a, 0x262a2e));
}

void credits_roll(const char *audio_path, int volume) {
    pvr_poly_cxt_t ctx;
    pvr_poly_cxt_col(&ctx, PVR_LIST_TR_POLY);
    ctx.gen.culling = PVR_CULLING_NONE;
    ctx.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    ctx.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&flat, &ctx);
    snd_stream_hnd_t stream = music_start(audio_path, volume);
    const uint64_t start = timer_ms_gettime64();
    unsigned previous[4] = { ~0u, ~0u, ~0u, ~0u };   /* a button already held when the roll starts is no press */
    credits_frame_t f;
    do {
        const float t = (float)(timer_ms_gettime64() - start) * 0.001f;
        /* OpenCE bink_playback.c:998 bink_query_analog_controller_buttons (flags 0x2e: button_click_stops_movie): a press of START, BACK or any analog
         * button (A B X Y black white, the triggers) on any gamepad stops the movie. The Dreamcast pad: START, A B X Y, the L / R triggers */
        int skip = 0;
        for (int p = 0; p < 4; p++) {
            maple_device_t *pad = maple_enum_type(p, MAPLE_FUNC_CONTROLLER);
            cont_state_t *st = pad ? maple_dev_status(pad) : NULL;
            unsigned buttons = st ? (st->buttons & (CONT_START | CONT_A | CONT_B | CONT_X | CONT_Y)) | (st->ltrig > 128 ? 1u << 30 : 0) | (st->rtrig > 128 ? 1u << 31 : 0) : 0;
            if (buttons & ~previous[p]) skip = 1;
            previous[p] = buttons;
        }
        if (skip) break;
        credits_frame(t, &f);
        if (stream != SND_STREAM_INVALID) snd_stream_poll(stream);
        pvr_wait_ready(); pvr_scene_begin(); pvr_list_begin(PVR_LIST_TR_POLY);
        if (f.background > 0.0f) { draw_background(f.background, t); draw_text(t, 1.0f); }
        if (f.stars > 0.0f) draw_stars(f.stars, t);
        if (f.flash > 0.0f) rect(0, 0, 640, 480, argb(f.flash, 0xffffff), argb(f.flash, 0xffffff), 3500.0f);
        if (f.logo > 0.0f) draw_logo(f.logo);
        rect(0, 0, 640, CREDITS_TOP, 0xff000000u, 0xff000000u, 3000.0f);   /* the letterbox over the text */
        rect(0, CREDITS_BOTTOM, 640, 480, 0xff000000u, 0xff000000u, 3000.0f);
        pvr_list_finish(); pvr_scene_finish();
    } while (!f.done);
    music_stop(stream);
    pvr_wait_ready();
}

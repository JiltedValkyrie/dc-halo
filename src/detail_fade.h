/* Detail layer fade at the end of the VIDEO MORE detail distance (docs/archive/graphics/DETAIL_MAPS.md). Portable (no KOS / PVR), host tested by
 * tests/detail_fade_test.c; level.c draw_detail / draw_chunk / emit / strip_put use it.
 *
 * Dreamcast departure: OpenCE has no detail distance and no runtime fade (rasterizer_xbox_environment.c draws the detail layers
 * at every distance; the bitmap tool's grey mips are the only fade). The port stops the detail pass at a distance D to save fill
 * rate, and fades the layer to neutral over the last 30% of D so the stop leaves no seam:
 *   f      = clamp((r - 0.7 D) / 0.3 D, 0, 1)           r = eye distance of the vertex (view space length)
 *   colour = 1 - f, offset = n f                         PVR MODULATE + specular: src = tex * colour + offset
 *   src    = tex (1 - f) + n f                            n = the layer's neutral value: 0.5 for 2ab (2 x 0.5 x dst = dst),
 *                                                         1.0 for ab (1 x dst = dst)
 * r, not view depth z: draw_detail drops whole chunks whose nearest box point is past D, and every vertex of such a chunk has
 * r > D (so f = 1, neutral) while its z can be less than D off the view axis; with z a dropped chunk next to a drawn one would
 * show a seam. Colour and offset are both linear in f, so clipping (which interpolates the colour) and Gouraud shading keep
 * src exact: the offset is derived from the interpolated colour, offset = n (1 - colour). */
#ifndef DETAIL_FADE_H
#define DETAIL_FADE_H

#include <stdint.h>
#include <sh4zam/shz_scalar.h>

#define DETAIL_FADE_START 0.7f       /* fraction of D where the fade begins */
#define DETAIL_NEUTRAL_MUL2 0.5f     /* 2ab: src = 0.5 leaves the frame as it is */
#define DETAIL_NEUTRAL_MUL 1.0f      /* ab: src = 1 leaves the frame as it is */

/* Per-frame constants: f = saturate(r * scale + bias). far <= 0 (detail off) gives f = 1 everywhere. */
typedef struct { float scale, bias; } detail_fade_t;

static inline detail_fade_t detail_fade_init(float far) {
    detail_fade_t p = { 0.0f, 1.0f };
    if (far > 0.0f) {
        p.scale = shz_invf(far * (1.0f - DETAIL_FADE_START));
        p.bias = -DETAIL_FADE_START * shz_invf(1.0f - DETAIL_FADE_START);
    }
    return p;
}

/* Fade at eye distance r: 0 = full detail, 1 = neutral. */
static inline float detail_fade_at(detail_fade_t p, float r) {
    return shz_saturatef(r * p.scale + p.bias);
}

/* Vertex colour channel for fade f (written to the transformed vertex's r g b; pack_color turns it into argb). */
static inline float detail_fade_colour(float f) {
    return 1.0f - f;
}

/* A masked object layer (the Chief's armor): OpenCE rasterizer_xbox_models.c:750-780 mixes T1 = (1 - mask) n + mask detail, mask the
 * multipurpose RED (inverse: 1 - RED). The fade already mixes src = n + colour (tex - n), so the mask scales the colour: src =
 * n + mask (1 - f) (tex - n). Dreamcast departure: red is the vertex pad byte (a per vertex fit of the texture's RED, interpolated). */
static inline float detail_mask_colour(float colour, uint8_t red, int inverse) {
    float k = (float)red * (1.0f / 255.0f);
    return colour * (inverse ? 1.0f - k : k);
}

/* Offset colour (pvr_vertex_t.oargb) for an interpolated vertex colour channel and the layer's neutral value n. Rounded to the
 * nearest step so a fully faded 2ab layer gives 128 (2 x 128/255 >= 1: the frame is kept, at worst clamped). Alpha 0: the offset
 * alpha only matters for per-vertex fog, which the detail headers disable. */
static inline uint32_t detail_fade_offset(float colour, float n) {
    float o = n * (1.0f - shz_saturatef(colour)) * 255.0f + 0.5f;
    uint32_t b = (uint32_t)o;
    if (b > 255u)
        b = 255u;
    return (b << 16) | (b << 8) | b;
}

#endif

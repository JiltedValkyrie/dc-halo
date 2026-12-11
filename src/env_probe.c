/* RAM copy of a reflection sphere map for the fake environment reflection (src/env_probe.h). */
#include "env_probe.h"

#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

static unsigned spread(unsigned v) {   /* bits 0..4 -> even bits 0..8 */
    unsigned r = 0;
    for (unsigned b = 0; b < 5; b++)
        r |= ((v >> b) & 1u) << (2 * b);
    return r;
}

long env_probe_level_offset(unsigned side, unsigned fmt, unsigned flags, unsigned height, uint32_t size) {
    if (fmt != 1 || (flags & 1u) == 0 || (flags & 2u) != 0 || (flags & 4u) == 0 || height != 0 || side < ENV_PROBE_SIDE || (side & (side - 1)))
        return -1;
    /* 6 byte pad, then 1x1, 2x2, ... 16x16 (each 2 bytes a texel): 2 x (1 + 4 + 16 + 64 + 256) = 2 x (32^2 - 1) / 3 */
    long offset = 6 + 2 * ((ENV_PROBE_SIDE * ENV_PROBE_SIDE - 1) / 3);
    if ((uint64_t)offset + ENV_PROBE_BYTES > size)
        return -1;
    return offset;
}

void env_probe_build(env_probe_t *p, const uint8_t *level) {
    float sum[3] = { 0.0f, 0.0f, 0.0f };
    unsigned inside = 0;
    for (unsigned y = 0; y < ENV_PROBE_SIDE; y++)
        for (unsigned x = 0; x < ENV_PROBE_SIDE; x++) {
            unsigned t = (spread(x) << 1) | spread(y);
            unsigned px = (unsigned)level[2 * t] | ((unsigned)level[2 * t + 1] << 8);
            unsigned r = (px >> 11) & 31u, g = (px >> 5) & 63u, b = px & 31u;
            r = (r << 3) | (r >> 2); g = (g << 2) | (g >> 4); b = (b << 3) | (b >> 2);
            p->rgb[y * ENV_PROBE_SIDE + x] = (r << 16) | (g << 8) | b;
            float dx = ((float)x + 0.5f) * (2.0f / ENV_PROBE_SIDE) - 1.0f, dy = ((float)y + 0.5f) * (2.0f / ENV_PROBE_SIDE) - 1.0f;
            if (shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)) <= 1.0f) {   /* the sphere's disc: the corners hold no direction */
                sum[0] += (float)r; sum[1] += (float)g; sum[2] += (float)b;
                inside++;
            }
        }
    float k = inside ? 1.0f / (255.0f * (float)inside) : 0.0f;
    for (int c = 0; c < 3; c++)
        p->mean[c] = sum[c] * k;
}

void env_probe_sample(const env_probe_t *p, float u, float v, float rgb[3]) {
    float fx = shz_clampf(u * ENV_PROBE_SIDE - 0.5f, 0.0f, ENV_PROBE_SIDE - 1.0f);
    float fy = shz_clampf(v * ENV_PROBE_SIDE - 0.5f, 0.0f, ENV_PROBE_SIDE - 1.0f);
    unsigned x0 = (unsigned)fx, y0 = (unsigned)fy;
    unsigned x1 = x0 + 1 < ENV_PROBE_SIDE ? x0 + 1 : x0, y1 = y0 + 1 < ENV_PROBE_SIDE ? y0 + 1 : y0;
    float ax = fx - (float)x0, ay = fy - (float)y0;
    uint32_t a = p->rgb[y0 * ENV_PROBE_SIDE + x0], b = p->rgb[y0 * ENV_PROBE_SIDE + x1];
    uint32_t c = p->rgb[y1 * ENV_PROBE_SIDE + x0], d = p->rgb[y1 * ENV_PROBE_SIDE + x1];
    const float w00 = (1.0f - ax) * (1.0f - ay) * (1.0f / 255.0f), w10 = ax * (1.0f - ay) * (1.0f / 255.0f);
    const float w01 = (1.0f - ax) * ay * (1.0f / 255.0f), w11 = ax * ay * (1.0f / 255.0f);
    for (int k = 0; k < 3; k++) {
        unsigned s = 16u - 8u * (unsigned)k;
        rgb[k] = (float)((a >> s) & 255u) * w00 + (float)((b >> s) & 255u) * w10 + (float)((c >> s) & 255u) * w01 + (float)((d >> s) & 255u) * w11;
    }
}

uint32_t env_probe_pack(float r, float g, float b) {
    uint32_t ri = (uint32_t)(shz_saturatef(r) * 255.0f + 0.5f), gi = (uint32_t)(shz_saturatef(g) * 255.0f + 0.5f),
             bi = (uint32_t)(shz_saturatef(b) * 255.0f + 0.5f);
    return (ri << 16) | (gi << 8) | bi;
}

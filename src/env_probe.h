/* A small RAM copy of a world reflection sphere map, for the fake environment reflection (VIDEO MORE ENVIRONMENT REFLECTIONS BASIC / MEDIUM).
 * Portable (no KOS / PVR), host tested by tests/env_probe_test.c (tests/test_depth_cues.py).
 *
 * The real reflection (FULL) is OpenCE's: one more pass of the surface with the reflection map (rasterizer_xbox_environment.c
 * _rasterizer_environment_reflection_draw; on the Dreamcast the cube baked to a sphere map, level.c draw_world_reflections). That pass transforms
 * and submits every reflective vertex a second time. Dreamcast departure, for the CPU budget: BASIC and MEDIUM add the same colour per vertex
 * through the base pass's offset colour (PVR: texture x vertex colour + offset), so there is no second pass. The vertex colour is the real pass's
 * (env_reflect.h env_vertex: the shader's tints, Fresnel, the pole fade) times the map: its mean (BASIC) or a bilinear sample of this 32 x 32 copy
 * at the vertex's sphere map uv (MEDIUM). Between vertices the colour is Gouraud: a soft sheen, not a mirror image.
 *
 * Source: the sphere map's own 32 x 32 mip level in bitmaps.pak (tools/assets/convert_bitmaps.py raw_encode: RGB565, twiddled with x on the odd
 * bits and y on the even bits, mip chain smallest first after a 6 byte pad). */
#ifndef DCE_ENV_PROBE_H
#define DCE_ENV_PROBE_H

#include <stdint.h>

#define ENV_PROBE_SIDE 32
#define ENV_PROBE_BYTES (ENV_PROBE_SIDE * ENV_PROBE_SIDE * 2)

typedef struct {
    uint32_t rgb[ENV_PROBE_SIDE * ENV_PROBE_SIDE];   /* 0x00RRGGBB, row major (row = v) */
    float mean[3];                                    /* mean colour inside the sphere's disc, 0..1 */
} env_probe_t;

/* Byte offset of the 32 x 32 level inside a pak texture entry, or -1 when the entry is not a twiddled, mipmapped RGB565 square of at least 32
 * (fmt / flags as bitmaps.pak: fmt 1 = RGB565; flags 1 twiddled, 2 VQ, 4 mipmapped) or is shorter than that level. */
long env_probe_level_offset(unsigned side, unsigned fmt, unsigned flags, unsigned height, uint32_t size);

/* Untwiddle a 32 x 32 RGB565 level (ENV_PROBE_BYTES, little endian) into p. */
void env_probe_build(env_probe_t *p, const uint8_t *level);

/* Bilinear sample at sphere map (u, v) in 0..1 (as the PVR samples the real pass), 0..1 per channel. */
void env_probe_sample(const env_probe_t *p, float u, float v, float rgb[3]);

/* Pack 0..1 floats as an offset colour (alpha 0: the offset alpha is only per vertex fog, which the port does not use). */
uint32_t env_probe_pack(float r, float g, float b);

#endif

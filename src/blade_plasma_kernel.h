/* The Halo 2 energy sword's blade texture for one frame: the glow, cut by thin dark seams
 * where the sliding second noise meets the offset map, made from the plasma record's planes
 * (tools/assets/h2_weapon_model.py plasma_record; plasma_make there is the reference). Plain
 * C, no hardware: the host test builds it too. Every plane is width x height, row by row;
 * width and height are powers of two. */
#ifndef BLADE_PLASMA_KERNEL_H
#define BLADE_PLASMA_KERNEL_H

#include <stdint.h>

#define BLADE_PLASMA_RIDGE 256u         /* line strengths, by |A - B| x 255 */
#define BLADE_PLASMA_EDGE_STEPS 32u     /* edge colours, by (255 - mask alpha) / 8 */
#define BLADE_PLASMA_EDGE_SHIFT 3u
#define BLADE_PLASMA_ONE 256u           /* a weight of 1 */
#define BLADE_PLASMA_ONE_SHIFT 8u
#define BLADE_PLASMA_HALF 128u          /* 0.5 in the planes' 0..255 */
#define BLADE_PLASMA_STEP_SHIFT 5u      /* a line strength runs 0..32 */
#define BLADE_PLASMA_RED_BLUE 0xF81Fu   /* the 565 red and blue fields */
#define BLADE_PLASMA_GREEN 0x07E0u      /* the 565 green field */

typedef struct {
    const uint8_t *ridge;      /* BLADE_PLASMA_RIDGE line strengths, 0..32 */
    const uint16_t *edge;      /* BLADE_PLASMA_EDGE_STEPS edge colours, 565 */
    const uint8_t *noise2;     /* the second noise's alpha */
    const uint8_t *offset;     /* the offset map's alpha */
    const uint8_t *keep;       /* 255 - the mask's alpha */
    const uint16_t *glow;      /* the mask's colour x the glow colour, 565 */
    uint16_t width;
    uint16_t height;
    uint16_t noise2_weight;    /* the second noise against 0.5, 0..256 */
    uint8_t noise1_level;      /* the first noise's alpha, the same everywhere */
} blade_plasma_in_t;

typedef struct {
    unsigned weight;     /* the first noise against the offset map, 0..256 */
    unsigned shift[2];   /* texel shifts of the second noise: u, v */
} blade_plasma_frame_t;

/* A 565 colour times steps / 32: red and blue in one multiply, green in another. */
static inline uint16_t blade_plasma_scale565(uint16_t colour, unsigned steps) {
    const uint32_t rb = (uint32_t)(colour & BLADE_PLASMA_RED_BLUE) * steps;
    const uint32_t g = (uint32_t)(colour & BLADE_PLASMA_GREEN) * steps;
    const uint32_t rb_out = (rb >> BLADE_PLASMA_STEP_SHIFT) & BLADE_PLASMA_RED_BLUE;
    const uint32_t g_out = (g >> BLADE_PLASMA_STEP_SHIFT) & BLADE_PLASMA_GREEN;
    return (uint16_t)(rb_out | g_out);
}

/* One texel. A mixes the first noise's level with the offset map, B noise 2 with 0.5; the
 * mask pulls both to 0.5, so their gap is |A - B| x (1 - mask alpha). A small gap glows, a
 * large one is a dark seam. The edge colour is added; the record keeps glow + edge under 565
 * white in every channel. */
static inline uint16_t blade_plasma_texel(const blade_plasma_in_t *in, unsigned i, unsigned n2,
                                          unsigned weight) {
    const unsigned w2 = in->noise2_weight;
    const unsigned n1 = in->noise1_level;
    const unsigned a = (weight * n1 + (BLADE_PLASMA_ONE - weight) * in->offset[i])
                       >> BLADE_PLASMA_ONE_SHIFT;
    const unsigned b = (w2 * n2 + (BLADE_PLASMA_ONE - w2) * BLADE_PLASMA_HALF)
                       >> BLADE_PLASMA_ONE_SHIFT;
    const unsigned gap = a > b ? a - b : b - a;
    const unsigned keep = in->keep[i];
    const unsigned strength = in->ridge[(gap * keep) >> BLADE_PLASMA_ONE_SHIFT];
    const uint16_t line = blade_plasma_scale565(in->glow[i], strength);
    return (uint16_t)(line + in->edge[keep >> BLADE_PLASMA_EDGE_SHIFT]);
}

/* The whole texture into out (width x height texels): texel (x, y) reads the second noise
 * at (x + shift 0, y + shift 1), wrapped. */
static inline void blade_plasma_make(const blade_plasma_in_t *in, const blade_plasma_frame_t *f,
                                     uint16_t *out) {
    const unsigned wrap_x = in->width - 1u;
    const unsigned wrap_y = in->height - 1u;
    for (unsigned y = 0; y < in->height; y++) {
        const uint8_t *row2 = in->noise2 + ((y + f->shift[1]) & wrap_y) * in->width;
        const unsigned at = y * in->width;
        for (unsigned x = 0; x < in->width; x++) {
            const unsigned n2 = row2[(x + f->shift[0]) & wrap_x];
            out[at + x] = blade_plasma_texel(in, at + x, n2, f->weight);
        }
    }
}

#endif

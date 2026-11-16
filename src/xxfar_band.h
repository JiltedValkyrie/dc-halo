/* #265 diag (PARITYTEST / SERIAL_VERBOSE images only): how many hostile characters a frame draws in each distance band, and how many of them take the SUPER XFAR body, so the boot proves the
 * xxfar rule (Senior's code: enemies past 55 wu as xxfar, fading in from 80 wu) costs what Junior's memo_265 estimated. Bands: 16-55 wu, 55-80 wu, 80 wu and beyond. The row is the per-second
 * MAXIMUM of the frame counts (a squad seen for one frame does not hide in an average), sent once a second, only while some band is not empty, at most XBAND_ROWS a level.
 * Portable and host tested (tests/xxfar_band_test.c). */
#ifndef DCE_XXFAR_BAND_H
#define DCE_XXFAR_BAND_H

#include <stdint.h>

#define XBAND_COUNT 3
#define XBAND_EDGE_A 16.0f   /* wu: the first band starts (nearer ones are the near / far tiers' own business) */
#define XBAND_EDGE_B 55.0f
#define XBAND_EDGE_C 80.0f
#define XBAND_FRAMES 30u     /* one row a second at 30 fps */
#define XBAND_ROWS 120u      /* a level; about 110 B a row */

typedef struct {
    uint8_t cur[XBAND_COUNT], cur_sx[XBAND_COUNT];   /* this frame */
    uint8_t max[XBAND_COUNT], max_sx[XBAND_COUNT];   /* the largest frame since the last row */
    uint8_t frames, rows;
} xband_t;

/* the band of a squared distance, -1 under 16 wu */
static inline int xband_of(float dist2) {
    if (dist2 < XBAND_EDGE_A * XBAND_EDGE_A) return -1;
    if (dist2 < XBAND_EDGE_B * XBAND_EDGE_B) return 0;
    if (dist2 < XBAND_EDGE_C * XBAND_EDGE_C) return 1;
    return 2;
}

static inline void xband_count(xband_t *x, float dist2, int sx) {
    const int b = xband_of(dist2);
    if (b < 0) return;
    if (x->cur[b] < 255u) x->cur[b]++;
    if (sx && x->cur_sx[b] < 255u) x->cur_sx[b]++;
}

/* end of a frame (called at the start of the next opaque pass): fold the frame into the maxima and clear it. 1: a row is due now (the caller prints x->max / x->max_sx, then xband_sent). */
static inline int xband_frame(xband_t *x) {
    int any = 0;
    for (int i = 0; i < XBAND_COUNT; i++) {
        if (x->cur[i] > x->max[i]) x->max[i] = x->cur[i];
        if (x->cur_sx[i] > x->max_sx[i]) x->max_sx[i] = x->cur_sx[i];
        x->cur[i] = x->cur_sx[i] = 0;
        any |= x->max[i] != 0;
    }
    if (++x->frames < XBAND_FRAMES) return 0;
    x->frames = 0;
    if (!any) return 0;
    return x->rows < XBAND_ROWS;
}

static inline void xband_sent(xband_t *x) {
    x->rows++;
    for (int i = 0; i < XBAND_COUNT; i++) x->max[i] = x->max_sx[i] = 0;
}

#endif

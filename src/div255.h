#ifndef DCE_DIV255_H
#define DCE_DIV255_H

/* (n + 127) / 255 without a division, exact for 0 <= n <= 65025 (a channel times 255 minus an alpha, the blends of font.c and menu_sink_frame.c): the SH4 has no
 * integer divide instruction, so every / 255 in a per pixel loop is a call of about a hundred cycles. tests/test_menu_perf.py checks every n. */
static inline unsigned div255_round(unsigned n) {
    n += 127;
    return (n + 1 + (n >> 8)) >> 8;
}

#endif

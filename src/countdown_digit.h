/* The digit of OpenCE's numeric countdown timer (shaders/shaders.c:745-800 numeric_countdown_timer_get): a countdown display (the d40 `countdown timer` device) is a chicago shader
 * with the numeric countdown extra flag whose base bitmap holds one image per digit; the digit shown on the quad with shader permutation `index` is this value of the timer's
 * milliseconds (rasterizer_xbox_transparent_geometry.c:2467-2469). Portable, host tested by tests/countdown_digit_test.c. */
#ifndef DCE_COUNTDOWN_DIGIT_H
#define DCE_COUNTDOWN_DIGIT_H

#include <stdint.h>

/* index NONE (-1): the milliseconds themselves (as the engine returns a short); 0..8: the digits of ms, centiseconds, tenths, seconds, tens of seconds (mod 6), minutes,
 * tens of minutes (mod 6), hours, tens of hours; any other index 0. */
static inline int countdown_digit(int32_t ms, int index) {
    long digit = 0;
    switch (index) {
        case -1: digit = ms; break;
        case 0: digit = ms % 10; break;
        case 1: digit = ms / 10 % 10; break;
        case 2: digit = ms / 100 % 10; break;
        case 3: digit = ms / 1000 % 10; break;
        case 4: digit = ms / 10000 % 6; break;
        case 5: digit = ms / 60000 % 10; break;
        case 6: digit = ms / 600000 % 6; break;
        case 7: digit = ms / 3600000 % 10; break;
        case 8: digit = ms / 36000000 % 10; break;
        default: break;
    }
    return (int)(int16_t)digit;
}

#endif

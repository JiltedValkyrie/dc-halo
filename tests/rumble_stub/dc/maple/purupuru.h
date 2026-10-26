/* host stub of KallistiOS dc/maple/purupuru.h for tests/rumble_behavior_test.c: just what src/rumble.c uses (the test counts every effect sent) */
#ifndef RUMBLE_STUB_PURUPURU_H
#define RUMBLE_STUB_PURUPURU_H
#include <stdbool.h>
#include <stdint.h>
#define MAPLE_FUNC_PURUPURU 0x00010000u
#define MAPLE_EOK 0
typedef struct maple_device { int valid; } maple_device_t;
typedef union purupuru_effect {
    uint32_t raw;
    struct { uint32_t cont : 1, motor : 4, fpow : 3, conv : 1, freq : 8, inc : 8; };
} purupuru_effect_t;
maple_device_t *maple_enum_type(int n, unsigned func);
int purupuru_rumble(maple_device_t *dev, const purupuru_effect_t *effect);
#endif

#ifndef DCE_FINITE_F32_H
#define DCE_FINITE_F32_H
#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

/* A float that is neither NaN nor an infinity, tested on its bits. The game builds with -ffast-math, which includes -ffinite-math-only: isfinite() and isnan() fold to a constant
 * (isfinite -> 1, measured with kos-cc), so a check made with them tests nothing on the Dreamcast. tests/test_finite_f32.py keeps isfinite / isnan / isinf out of src/. */
static inline int finite_f32(float v) {
    uint32_t u;
    dce_memcpy(&u, &v, sizeof u);
    return ((u >> 23) & 0xFFu) != 0xFFu;
}
#endif

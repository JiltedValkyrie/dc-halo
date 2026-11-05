/* Host test seam for the capped worker diagnostics; no KOS timing claim. */
#ifndef TEST_MP_DATA_TIMER_H
#define TEST_MP_DATA_TIMER_H
#include <stdint.h>
uint64_t timer_ms_gettime64(void);
uint64_t timer_us_gettime64(void);
#endif

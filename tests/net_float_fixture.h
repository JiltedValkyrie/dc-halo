#ifndef DCE_TEST_NET_FLOAT_FIXTURE_H
#define DCE_TEST_NET_FLOAT_FIXTURE_H
/* Construct malformed storage at runtime, without a NaN/Inf floating literal or
 * float argument whose use fast-math is allowed to assume finite. */
static void net_test_float_bits(float *p, uint32_t bits) {
    volatile uint32_t stored = bits;
    const uint32_t word = stored;
    memcpy(p, &word, sizeof word);
}
#endif

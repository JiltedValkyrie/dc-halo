/* src/heap_probe.h (RAM diet D0): the bounded binary search finds the largest block a fake heap gives, in few tries. */
#include <stdio.h>
#include "../src/heap_probe.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

typedef struct { size_t largest; unsigned tries; } fake_heap_t;

static int fake_fits(size_t bytes, void *user) {
    fake_heap_t *h = user;
    h->tries++;
    return bytes <= h->largest;
}

static size_t probe(size_t largest, size_t hi, unsigned *tries) {
    fake_heap_t h = { largest, 0 };
    size_t r = heap_probe_largest(4096, hi, fake_fits, &h);
    *tries = h.tries;
    return r;
}

int main(void) {
    unsigned tries;
    CHECK(probe(128 * 1024, 12u * 1024 * 1024, &tries) == 128 * 1024 && tries <= 13);   /* the sfx block */
    CHECK(probe(128 * 1024 + 100, 12u * 1024 * 1024, &tries) == 128 * 1024);            /* rounded down to the step */
    CHECK(probe(12u * 1024 * 1024, 12u * 1024 * 1024, &tries) == 12u * 1024 * 1024);    /* the whole free heap in one piece */
    CHECK(probe(20u * 1024 * 1024, 8u * 1024 * 1024, &tries) == 8u * 1024 * 1024);      /* never asks above hi */
    CHECK(probe(1000, 12u * 1024 * 1024, &tries) == 0);                                  /* not even one step */
    CHECK(probe(4096, 4095, &tries) == 0 && tries == 0);                                 /* hi below the step: no try */
    CHECK(heap_probe_largest(0, 1u << 20, fake_fits, NULL) == 0);
    CHECK(heap_probe_largest(4096, 1u << 20, NULL, NULL) == 0);
    for (size_t largest = 0; largest <= 300 * 1024; largest += 1531) {                  /* every answer is the exact step floor */
        CHECK(probe(largest, 1u << 20, &tries) == largest / 4096 * 4096);
        CHECK(tries <= 9);
    }
    printf("heap_probe_test: %d failures\n", failures);
    return failures != 0;
}

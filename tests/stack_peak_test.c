/* tests/stack_peak_test: the pattern logic of src/stack_peak.h on a host buffer standing for the main thread's stack (it grows down from the top). */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#define STACK_PEAK_ROW 1
#include "stack_peak.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "stack_peak check failed at line %d: %s\n", __LINE__, #c); return 2; } } while (0)

#define SIZE 4096u
static uint32_t stack[SIZE / 4];

/* a call chain that touched `depth` bytes below the top: the words are written as a real stack would (non-pattern values) */
static void touch(size_t depth) {
    for (size_t off = 4; off <= depth; off += 4) stack[(SIZE - off) / 4] = 0xDEADBEEFu ^ (uint32_t)off;
}

int main(void) {
    const uintptr_t top = (uintptr_t)stack + SIZE;

    /* paint with the live stack pointer 512 B under the top: everything under sp - margin is the pattern, the 512 + 256 B above the base-side end stay */
    memset(stack, 0, sizeof stack);
    stack_peak_paint(stack, SIZE, top - 512u);
    CHECK(stack[0] == STACK_PEAK_PATTERN && stack[(SIZE - 512u - STACK_PEAK_MARGIN) / 4 - 1] == STACK_PEAK_PATTERN);
    CHECK(stack[(SIZE - 512u - STACK_PEAK_MARGIN) / 4] == 0);   /* the margin and the live part are not painted */
    CHECK(stack[SIZE / 4 - 1] == 0);
    CHECK(stack_peak_painted(stack));

    /* nothing touched since: the unpainted top part (margin + live frame) counts as used, 768 B */
    CHECK(stack_peak_used(stack, SIZE) == 512u + STACK_PEAK_MARGIN);

    /* a deeper call chain: the high-water mark follows the deepest word written */
    touch(1000u);
    CHECK(stack_peak_used(stack, SIZE) == 1000u);
    touch(700u);   /* a shallower one later does not lower it */
    CHECK(stack_peak_used(stack, SIZE) == 1000u);
    touch(2048u);
    CHECK(stack_peak_used(stack, SIZE) == 2048u);
    CHECK(stack_peak_painted(stack));

    /* the stack reaches its base: the pattern is gone at word 0, used is the whole size, painted reads 0 (an overflow) */
    touch(SIZE);
    CHECK(stack_peak_used(stack, SIZE) == SIZE);
    CHECK(!stack_peak_painted(stack));

    /* never painted (zeros): the whole size, painted 0 */
    memset(stack, 0, sizeof stack);
    CHECK(stack_peak_used(stack, SIZE) == SIZE && !stack_peak_painted(stack));

    /* a stack pointer too close to the base paints nothing; one above the top is clamped to the top */
    memset(stack, 0, sizeof stack);
    stack_peak_paint(stack, SIZE, (uintptr_t)stack + STACK_PEAK_MARGIN - 4u);
    CHECK(stack[0] == 0);
    stack_peak_paint(stack, SIZE, top + 4096u);
    CHECK(stack[0] == STACK_PEAK_PATTERN && stack[(SIZE - STACK_PEAK_MARGIN) / 4 - 1] == STACK_PEAK_PATTERN && stack[(SIZE - STACK_PEAK_MARGIN) / 4] == 0);

    /* a word that equals the pattern inside the used part ends the scan only where the pattern run ends: used counts from the first word that differs */
    memset(stack, 0, sizeof stack);
    stack_peak_paint(stack, SIZE, top);
    stack[SIZE / 4 - 100] = 1u;
    CHECK(stack_peak_used(stack, SIZE) == 400u);

    printf("stack_peak_test: ok\n");
    return 0;
}

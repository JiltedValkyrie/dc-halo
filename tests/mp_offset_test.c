/* F-MP-OFFSET: devices_t's head alone (level.c: a match reads only the head; since PR #55 S1-1 the block is real BSS) answers every devices.c call a match can reach, with nothing past the head read or written.
 *   gcc -std=gnu17 -Wall -Wextra -Werror -DDCE_MULTIPLAYER=1 -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/mp_offset_test.c src/devices.c -lm */
#include <assert.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "devices.h"

int coll_model_trace(const coll_model_t *m, const float a[3], const float b[3], float radius, coll_trace_t *t) {
    (void)m; (void)a; (void)b; (void)radius;
    t->fraction = 1;
    return 0;
}

_Static_assert(offsetof(devices_t, dev) == 16, "the head is four words");

/* The head and a canary where dev[0] would start: a read or write there is a test failure only if it changes the canary (reads are covered by the count of 0 in each loop). */
static struct { uint32_t head[4]; uint8_t canary[sizeof(device_t)]; } stub;

int main(void) {
    devices_t *d = (devices_t *)stub.head;
    memset(stub.canary, 0xA5, sizeof(stub.canary));
    const float a[3] = { 0, 0, 0 }, b[3] = { 1, 1, 1 };
    float n[3];
    int hit = 7;
    assert(devices_trace(d, a, b, 0.5f, n) == 1.0f);
    assert(devices_trace_unfeatured(d, a, b, 0.5f, n) == 1.0f);
    assert(devices_trace_hit(d, a, b, 0.5f, n, &hit) == 1.0f && hit == -1);
    assert(!devices_box_open_passable(d, 0));
    device_sound_t sound;
    assert(!devices_pop_sound(d, &sound));
    for (size_t i = 0; i < sizeof(stub.canary); i++) assert(stub.canary[i] == 0xA5);
    assert(d->count == 0 && d->group_count == 0);
    puts("PASS head alone");
    return 0;
}

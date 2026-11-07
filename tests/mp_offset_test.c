/* F-MP-OFFSET, PR55 S1-1: a match's machine table is a whole devices_t. Every devices.c call a match reaches stays inside it and leaves it empty.
 *   gcc -std=gnu17 -Wall -Wextra -Werror -DDCE_MULTIPLAYER=1 -Isrc -Ithird_party/sh4zam/include tests/mp_offset_test.c src/devices.c -lm */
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

/* Canaries on both sides: devices_clear_area walks all DEVICE_NAMES rows. */
static struct { uint8_t before[64]; devices_t table; uint8_t after[64]; } stub;

int main(void) {
    devices_t *d = &stub.table;
    memset(stub.before, 0xA5, sizeof(stub.before));
    memset(stub.after, 0xA5, sizeof(stub.after));
    const float a[3] = { 0, 0, 0 }, b[3] = { 1, 1, 1 };
    float n[3];
    int hit = 7;
    devices_clear_area(d);
    assert(devices_trace(d, a, b, 0.5f, n) == 1.0f);
    assert(devices_trace_unfeatured(d, a, b, 0.5f, n) == 1.0f);
    assert(devices_trace_hit(d, a, b, 0.5f, n, &hit) == 1.0f && hit == -1);
    assert(!devices_box_open_passable(d, 0));
    device_sound_t sound;
    assert(!devices_pop_sound(d, &sound));
    devices_clear_area(d);
    for (size_t i = 0; i < sizeof(stub.before); i++) assert(stub.before[i] == 0xA5 && stub.after[i] == 0xA5);
    assert(d->count == 0 && d->group_count == 0);
    puts("PASS whole table");
    return 0;
}

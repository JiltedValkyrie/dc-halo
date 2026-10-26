/* src/alloc_guard.h on the host: the retry guard of level.c detail_store. tests/test_alloc_guard.py compiles and runs it. */
#include <assert.h>
#include <stdio.h>
#include "alloc_guard.h"

int main(void) {
    alloc_guard_t g = {0};
    assert(!alloc_guard_blocked(&g, 0));                 /* nothing failed: never blocked */
    alloc_guard_fail(&g, 131072, 200000);
    assert(g.failures == 1);
    assert(alloc_guard_blocked(&g, 200000));             /* no growth */
    assert(alloc_guard_blocked(&g, 100000));             /* shrank */
    assert(alloc_guard_blocked(&g, 200000 + 131071));    /* one byte short */
    assert(!alloc_guard_blocked(&g, 200000 + 131072));   /* grew by the request */
    alloc_guard_fail(&g, 131072, 331072);                /* failed again: new baseline, count 2 */
    assert(g.failures == 2 && alloc_guard_blocked(&g, 331072));
    alloc_guard_ok(&g);
    assert(!alloc_guard_blocked(&g, 0) && g.failures == 2);
    alloc_guard_fail(&g, 131072, 5);
    alloc_guard_reset(&g);                               /* a new level */
    assert(!alloc_guard_blocked(&g, 5) && g.failures == 0);
    printf("alloc guard ok\n");
    return 0;
}

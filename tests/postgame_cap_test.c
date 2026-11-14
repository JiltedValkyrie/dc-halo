/* tests/postgame_cap_test: src/postgame_cap.h (the postgame drain's wall cap, PR #222-#226 perf re-review P3). */
#include <stdio.h>
#include <stdint.h>
#include "postgame_cap.h"
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "postgame_cap_test failed at line %d: %s\n", __LINE__, #c); return 2; } } while (0)
int main(void) {
    CHECK(!mp_postgame_drain_over(0, 99999u));                               /* the end not seen yet */
    CHECK(!mp_postgame_drain_over(1000u, 1000u));
    CHECK(!mp_postgame_drain_over(1000u, 1000u + MP_POSTGAME_DRAIN_MS - 1u)); /* 29.999 s */
    CHECK(mp_postgame_drain_over(1000u, 1000u + MP_POSTGAME_DRAIN_MS));      /* 30 s */
    CHECK(mp_postgame_drain_over(1000u, 1000u + 10u * MP_POSTGAME_DRAIN_MS));
    CHECK(!mp_postgame_drain_over(5000u, 4000u));                            /* a clock before the start is not expiry */
    CHECK(mp_postgame_drain_over(0xffffff00u, 0xffffff00u + MP_POSTGAME_DRAIN_MS));   /* wraps through zero */
    CHECK(!mp_postgame_drain_over(0xffffff00u, 0x100u));                     /* 0x200 ms across the wrap */
    printf("postgame_cap_test: ok\n");
    return 0;
}

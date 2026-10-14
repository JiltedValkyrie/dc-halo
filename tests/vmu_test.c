/* Host test for src/vmu_icon.h:  gcc -std=c11 -Wall -Wextra -Isrc tests/vmu_test.c -o build/vmu-test */
#include <stdint.h>
#include <stdio.h>
#include "vmu_icon.h"

int main(void) {
    int lit = 0;
    for (unsigned i = 0; i < sizeof(vmu_icon_halo); ++i)
        for (int b = 0; b < 8; ++b) lit += (vmu_icon_halo[i] >> b) & 1;
    int ok = sizeof(vmu_icon_halo) == 48 * 32 / 8 && lit > 100 && lit < 48 * 32 - 100
          && ((uintptr_t)vmu_icon_halo % 4 == 0);
    printf("%s: %d of %d pixels lit\n", ok ? "ok" : "FAIL", lit, 48 * 32);
    return ok ? 0 : 1;
}

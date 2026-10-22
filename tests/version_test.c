/* src/version.c: prints both strings (tests/test_version.py compiles it with and without the Makefile's defines). */
#include <stdio.h>
#include "version.h"

int main(void) {
    printf("%s\n%s\n", halo_version_string(), halo_version_long());
    return 0;
}

/* Host harness: src/dce_stdio.c's three entry points against the C library's own, same format and arguments, to two
 * files; tests/test_dce_stdio.py compares the files. stdio.h first, so the renames below touch only the source. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define printf dce_printf
#define fprintf dce_fprintf
#define vprintf dce_vprintf
#include "../src/dce_stdio.c"
#undef printf
#undef fprintf
#undef vprintf

static void via_v_dce(const char *fmt, ...) { va_list ap; va_start(ap, fmt); dce_vprintf(fmt, ap); va_end(ap); }
static void via_v_lib(const char *fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); }

#define ROWS(P, F, V) do { \
    P("plain row\n"); \
    P("%d %5d %-5d| %05d %+d %u %x %X %o %c %s %p\n", -7, 42, 42, 42, 42, 7u, 255, 255, 8, 'q', "text", (void *)0); \
    P("%f %.0f %.3f %10.4f %e %.2e %g %G %g %g\n", 3.14159, 2.5, -0.0005, 1e6, 1.5e-30, 12345.678, 0.0001, 1e20, 100000.0, 1e300); \
    P("%ld %lu %lld %llu %zu %hd %hhu\n", -5L, 5UL, -9000000000LL, 9000000000ULL, (size_t)12, (short)-3, (unsigned char)200); \
    P("%*d %.*f %%\n", 6, 1, 2, 1.25); \
    F(stderr, "stderr row %08lx %s\n", 0xabcdUL, "tail"); \
    P("no line end %d", 1); P(" joined\n"); P("%s", ""); \
    V("via v %d %.2f\n", 9, 1.5); \
    for (size_t k = 0; k < sizeof(lens) / sizeof(lens[0]); k++) { \
        memset(fill, 'a' + (int)(k % 26), lens[k]); fill[lens[k]] = 0; \
        const int r = P("%s|%d\n", fill, (int)lens[k]); P("r=%d\n", r); \
    } \
} while (0)

int main(int argc, char **argv) {
    static char fill[6001];
    static const size_t lens[] = {0, 240, 250, 251, 252, 253, 254, 255, 256, 257, 1000, 2030, 2040, 2041, 2042, 2043, 2044, 2045, 2050, 6000};
    if (argc != 2) return 2;
    if (!strcmp(argv[1], "dce")) ROWS(dce_printf, dce_fprintf, via_v_dce);
    else ROWS(printf, fprintf, via_v_lib);
    return 0;
}

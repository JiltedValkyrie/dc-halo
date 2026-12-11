/* One printf engine (F-SIZE-PRINTF). newlib carries two 12 KB copies of the format engine: _vfprintf_r (printf,
 * fprintf, vprintf only, per the linker's cross reference) and _svfprintf_r (the sprintf family). These definitions
 * take the three stream entry points at link time, for the game and for every KOS library: format in a buffer with the
 * string engine, write through stdio to the same stream. newlib's vfprintf member is then never linked. No KOS change.
 * Both engines are one source file in newlib (vfprintf.c, STRING_ONLY), so the bytes are the same, floats included.
 * A row over 256 B formats again in a bigger buffer, so nothing is ever cut unless the heap fails on a row over 2 KB. */
#include "dce_mem.h"
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#define DCE_STDIO_STACK_ROW 256
#define DCE_STDIO_STACK_LONG_ROW 2048

static int dce_stdio_put(FILE *stream, const char *row, size_t n) {
    return fwrite(row, 1, n, stream) == n ? (int)n : -1;
}

/* Own frame: the bigger stack buffer is paid only by a long row */
static __attribute__((noinline)) int dce_stdio_long_row(FILE *stream, const char *fmt, va_list ap, int n) {
    char row[n + 1];
    vsnprintf(row, sizeof(row), fmt, ap);
    return dce_stdio_put(stream, row, (size_t)n);
}

static int dce_stdio_vfprintf(FILE *stream, const char *fmt, va_list ap) {
    char row[DCE_STDIO_STACK_ROW];
    va_list again;
    va_copy(again, ap);
    const int n = vsnprintf(row, sizeof(row), fmt, ap);
    int written;
    if (n < 0) written = -1;
    else if (n < (int)sizeof(row)) written = dce_stdio_put(stream, row, (size_t)n);
    else if (n < DCE_STDIO_STACK_LONG_ROW) written = dce_stdio_long_row(stream, fmt, again, n);
    else {
        char *big = malloc((size_t)n + 1);
        if (big) {
            vsnprintf(big, (size_t)n + 1, fmt, again);
            written = dce_stdio_put(stream, big, (size_t)n);
            free(big);
        } else {
            dce_stdio_put(stream, row, sizeof(row) - 1);
            written = -1;
        }
    }
    va_end(again);
    return written;
}

int vprintf(const char *fmt, va_list ap) {
    return dce_stdio_vfprintf(stdout, fmt, ap);
}

int printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int n = dce_stdio_vfprintf(stdout, fmt, ap);
    va_end(ap);
    return n;
}

int fprintf(FILE *stream, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int n = dce_stdio_vfprintf(stream, fmt, ap);
    va_end(ap);
    return n;
}

#if defined(__sh__)
#include <time.h>

/* Local time is UTC: nothing sets a time zone (no TZ), so newlib's localtime_r gives the same
   result. This one takes its place at link time (the VMU file stamp is its only caller), and
   newlib's time zone code and the scanner it uses are never linked. Setting TZ anywhere
   (setenv, putenv) would make this wrong without a sound: keep it unset. */
struct tm *localtime_r(const time_t *when, struct tm *out) {
    return gmtime_r(when, out);
}
#endif
#endif

#if defined(__sh__)
#include <stdarg.h>
#include <stdio.h>

int vsiscanf(const char *str, const char *fmt, va_list ap);

/* sscanf reads integers only, in both ELFs: newlib's integer scanner takes it at link time, and
   its float scanner and strtod are never linked. Every caller (the menu's version label, the
   KallistiOS pty) reads no %e, %f or %g; a new caller that needs one must not use sscanf. */
int sscanf(const char *str, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int n = vsiscanf(str, fmt, ap);
    va_end(ap);
    return n;
}
#endif

/* Bounded text building without printf (src/text_put.h). */
#include "text_put.h"
#include "dce_mem.h"

#define TEXT_PUT_DIGITS_MAX 10u

/* Appends at most `count` bytes of `text`. */
unsigned text_put_n(char *dst, unsigned at, unsigned cap, const char *text, unsigned count) {
    while (count && *text && at + 1u < cap) {
        dst[at] = *text;
        at++;
        text++;
        count--;
    }
    dst[at] = '\0';
    return at;
}

/* Appends `text`. */
unsigned text_put(char *dst, unsigned at, unsigned cap, const char *text) {
    return text_put_n(dst, at, cap, text, ~0u);
}

/* Appends `value` in decimal. */
unsigned text_put_unsigned(char *dst, unsigned at, unsigned cap, unsigned value) {
    char digits[TEXT_PUT_DIGITS_MAX + 1u];
    unsigned n = TEXT_PUT_DIGITS_MAX;
    digits[n] = '\0';
    do {
        n--;
        digits[n] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value);
    return text_put(dst, at, cap, digits + n);
}

/* Writes `format` with each "%s" in it replaced by the next of the `count` texts in `args`;
 * a "%s" past the last text is left out. Only "%s" is read: translated formats keep that. */
unsigned text_fill(char *dst, unsigned cap, const char *format, const char *const *args,
                   unsigned count) {
    unsigned at = 0;
    unsigned next = 0;
    dst[0] = '\0';
    while (*format) {
        if (format[0] == '%' && format[1] == 's') {
            if (next < count)
                at = text_put(dst, at, cap, args[next]);
            next++;
            format += 2;
            continue;
        }
        at = text_put_n(dst, at, cap, format, 1u);
        format++;
    }
    return at;
}

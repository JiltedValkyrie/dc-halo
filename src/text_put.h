/* Bounded text building without printf. Each call writes at `at` in `dst` (room for `cap` bytes,
 * cap at least 1), cuts what does not fit, always ends the text with its end byte and returns the
 * new end, so calls chain: at = text_put(dst, at, cap, "a"); at = text_put(dst, at, cap, b); */
#ifndef TEXT_PUT_H
#define TEXT_PUT_H

/* Appends at most `count` bytes of `text`. */
unsigned text_put_n(char *dst, unsigned at, unsigned cap, const char *text, unsigned count);
/* Appends `text`. */
unsigned text_put(char *dst, unsigned at, unsigned cap, const char *text);
/* Appends `value` in decimal. */
unsigned text_put_unsigned(char *dst, unsigned at, unsigned cap, unsigned value);
/* Writes `format` with each "%s" in it replaced by the next of the `count` texts in `args`;
 * a "%s" past the last text is left out. Only "%s" is read: translated formats keep that. */
unsigned text_fill(char *dst, unsigned cap, const char *format, const char *const *args,
                   unsigned count);

#endif

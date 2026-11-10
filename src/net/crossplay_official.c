/* See crossplay_official.h. Static storage only: the parsed pins (4 x 81 bytes + a count) and
 * a loaded flag; the file is read through a stack buffer on the list worker. No heap. */
#include "crossplay_official.h"
#include <string.h>

static crossplay_official_set_t official;
static unsigned char loaded;

static int lower_hex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }

int crossplay_official_parse(const char *text, size_t size, crossplay_official_set_t *out) {
    if (!out) return -1;
    memset(out, 0, sizeof *out);
    if (!text || !size || size > CROSSPLAY_OFFICIAL_FILE_MAX) return -1;
    for (size_t at = 0; at < size;) {
        if (out->count == CROSSPLAY_OFFICIAL_PIN_MAX) goto refuse;
        size_t end = at;
        while (end < size && text[end] != '\n') end++;
        size_t len = end - at;
        if (end < size && len && text[end - 1u] == '\r') len--; /* CR only as part of CRLF */
        const char *line = text + at;
        if (len < CROSSPLAY_OFFICIAL_INVITE_HEX + 2u || line[CROSSPLAY_OFFICIAL_INVITE_HEX] != '\t') goto refuse;
        const size_t name_len = len - CROSSPLAY_OFFICIAL_INVITE_HEX - 1u;
        if (name_len > CROSSPLAY_OFFICIAL_NAME_MAX) goto refuse;
        for (size_t i = 0; i < CROSSPLAY_OFFICIAL_INVITE_HEX; i++)
            if (!lower_hex(line[i])) goto refuse;
        const char *name = line + CROSSPLAY_OFFICIAL_INVITE_HEX + 1u;
        for (size_t i = 0; i < name_len; i++)
            if ((unsigned char)name[i] < 0x20u || (unsigned char)name[i] > 0x7eu) goto refuse;
        for (unsigned q = 0; q < out->count; q++)
            if (!memcmp(out->pins[q].invite, line, CROSSPLAY_OFFICIAL_HASH_HEX)) goto refuse; /* one key, one pin */
        crossplay_official_pin_t *pin = &out->pins[out->count++];
        memcpy(pin->invite, line, CROSSPLAY_OFFICIAL_INVITE_HEX);
        memcpy(pin->name, name, name_len);
        at = end + 1u;
    }
    return 0;
refuse:
    memset(out, 0, sizeof *out);
    return -1;
}
void crossplay_official_load(void) {
    if (loaded) return;
    char text[CROSSPLAY_OFFICIAL_FILE_MAX + 1u]; /* one byte over: a longer file is refused, not cut */
    size_t n = crossplay_platform_pins(text, sizeof text);
    if (n > sizeof text) n = 0;
    if (crossplay_official_parse(text, n, &official)) official.count = 0;
    loaded = 1;
}
unsigned crossplay_official_count(void) { return official.count; }
const crossplay_official_pin_t *crossplay_official_get(unsigned index) {
    return index < official.count ? &official.pins[index] : NULL;
}
int crossplay_official_exists(void) { return official.count > 0; }
int crossplay_official_is(const char *invite) {
    return crossplay_official_exists() && invite && strlen(invite) == CROSSPLAY_OFFICIAL_INVITE_HEX &&
        !memcmp(invite, official.pins[0].invite, CROSSPLAY_OFFICIAL_HASH_HEX);
}
int crossplay_official_pin(const char *invite) {
    if (!invite || strlen(invite) != CROSSPLAY_OFFICIAL_INVITE_HEX) return -1;
    for (unsigned i = 0; i < official.count; i++)
        if (!memcmp(invite, official.pins[i].invite, CROSSPLAY_OFFICIAL_HASH_HEX)) return (int)i;
    return -1;
}

/* Host harness of src/subtitles.c's core (tests/test_subtitles.py): the reader's checks, the lookup, the wrap.
 *   subtitles_test check <blob> <language> [<clip> <perm>]...   OK / BAD <reason>, then per key FOUND <speaker or ->|<hold ms>|<text> or NONE
 *   subtitles_test wrap <width> <prefix px> <text>               a line per row: <px> <text>; the advance is 8 px a byte, 4 a space */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "subtitles.h"

static unsigned advance(unsigned char c) { return c == ' ' ? 4u : 8u; }

int main(int argc, char **argv) {
    if (argc >= 4 && !strcmp(argv[1], "check")) {
        FILE *f = fopen(argv[2], "rb");
        if (!f) return 2;
        static uint8_t blob[1 << 20];
        const size_t size = fread(blob, 1, sizeof(blob), f);
        fclose(f);
        subs_blob_t b;
        const char *why = subs_check(blob, size, atoi(argv[3]), &b);
        if (why) { printf("BAD %s\n", why); return 0; }
        printf("OK %u %u %u\n", (unsigned)b.count, (unsigned)b.speaker_count, (unsigned)b.high);
        for (int i = 4; i + 1 < argc; i += 2) {
            const char *text, *speaker;
            unsigned hold;
            if (subs_find(&b, (unsigned)atoi(argv[i]), (unsigned)atoi(argv[i + 1]), &text, &speaker, &hold)) printf("FOUND %s|%u|%s\n", speaker ? speaker : "-", hold, text);
            else printf("NONE\n");
        }
        return 0;
    }
    if (argc == 5 && !strcmp(argv[1], "wrap")) {
        subs_line_t lines[SUBS_LINES];
        const unsigned n = subs_wrap(argv[4], (unsigned)atoi(argv[3]), (unsigned)atoi(argv[2]), advance, lines);
        for (unsigned i = 0; i < n; i++) printf("%u %.*s\n", (unsigned)lines[i].w, (int)lines[i].n, lines[i].s);
        return 0;
    }
    return 2;
}

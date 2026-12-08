/* tests/ja_pages_dump (tests/test_ja_pool.py): stdin lines "<speaker px> <text hex>"; prints "start,len" of each page of the line, cut by src/subtitles.c subs_page at the
 * subtitle width (2 lines of 16 px characters; a letter 9 px, a space 5 px: the page cut of a ja line, which the pool's slots are counted by). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "subtitles.h"
static unsigned adv(unsigned char c) { return c == ' ' ? 5u : 9u; }
static unsigned pair_adv(unsigned char a, unsigned char b) { (void)a; (void)b; return 16u; }
int main(void) {
    static char line[8192];
    subs_set_pair_advance(pair_adv);
    while (fgets(line, sizeof line, stdin)) {
        unsigned prefix = (unsigned)atoi(line);
        char *hex = strchr(line, ' ');
        if (!hex) continue;
        hex++;
        static char text[4096];
        size_t n = 0;
        while (hex[0] && hex[1] && hex[0] != '\n') { char b[3] = { hex[0], hex[1], 0 }; text[n++] = (char)strtol(b, NULL, 16); hex += 2; }
        text[n] = 0;
        const char *p = text;
        int head = 1;
        for (int guard = 0; guard < 40 && *p; guard++) {
            subs_line_t out[SUBS_LINES];
            const char *next;
            const unsigned k = subs_page(p, head ? prefix : 0, SUBS_WIDTH, adv, out, &next);
            printf("%d,%d ", (int)(p - text), (int)(next - p));
            if (!k || next <= p) break;
            p = next;
            head = 0;
        }
        printf("\n");
    }
    return 0;
}

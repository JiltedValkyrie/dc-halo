/* F-LANG-JA (#418): subs_wrap / subs_page with 2-byte ja characters: a pair is never split, a line breaks between any two characters, every line fits the width
 * (a 16 px pair), and without a pair width (English and every other language) the byte code is unchanged. */
#include <stdio.h>
#include <string.h>
#include "subtitles.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "check failed line %d: %s\n", __LINE__, #c); return 2; } } while (0)

static unsigned adv(unsigned char c) { return c == ' ' ? 4u : 8u; }
static unsigned pair_adv(unsigned char a, unsigned char b) { (void)a; (void)b; return 16u; }

static int whole_pairs(const subs_line_t *l, unsigned n) {
    for (unsigned k = 0; k < n; k++) {
        unsigned i = 0;
        while (i < l[k].n) {
            const unsigned char c = (unsigned char)l[k].s[i];
            if (c >= 0x80) { if (i + 1 >= l[k].n || (unsigned char)l[k].s[i + 1] < 0x80) return 0; i += 2; } else i++;
        }
    }
    return 1;
}

int main(void) {
    char t[400];
    unsigned n = 0;
    subs_line_t out[SUBS_LINES];
    const char *next;
    for (int i = 0; i < 60; i++) { t[n++] = (char)(0x80 | (i >> 7)); t[n++] = (char)(0x80 | (i & 0x7F)); }
    t[n] = 0;
    subs_set_pair_advance(pair_adv);
    for (unsigned width = 20; width <= 400; width += 7) {   /* every width: the cut lands somewhere new */
        const unsigned lines = subs_wrap(t, 0, width, adv, out);
        CHECK(lines >= 1 && lines <= SUBS_LINES && whole_pairs(out, lines));
        for (unsigned k = 0; k < lines; k++) CHECK(out[k].w <= width && out[k].w == (out[k].n / 2) * 16u);   /* never over the box (a pair is 16 px) */
        const char *p = t;
        for (int guard = 0; guard < 80 && *p; guard++) {   /* the pages walk the whole text, none empty */
            const unsigned pn = subs_page(p, 0, width, adv, out, &next);
            CHECK(pn >= 1 && whole_pairs(out, pn) && next > p);
            p = next;
        }
        CHECK(!*p);
    }
    /* mixed: latin words and ja characters, a space is still a break, no split pair */
    {
        char m[64];
        unsigned k = 0;
        memcpy(m, "WARTHOG ", 8); k = 8;
        for (int i = 0; i < 8; i++) { m[k++] = (char)(0x80); m[k++] = (char)(0x80 | i); }
        memcpy(m + k, " OK", 4);
        const unsigned lines = subs_wrap(m, 0, 80, adv, out);
        CHECK(lines >= 1 && whole_pairs(out, lines));
    }
    /* kinsoku: ids 12..18 (、。！？」ー・) never start a line, id 19 (「) never ends one; every width */
    {
        char k[200];
        unsigned m = 0;
        for (int i = 0; i < 40; i++) {
            const int id = i % 7 == 6 ? 12 + (i / 7) % 7 : i % 11 == 10 ? 19 : 100 + i;
            k[m++] = (char)(0x80 | (id >> 7)); k[m++] = (char)(0x80 | (id & 0x7F));
        }
        k[m] = 0;
        for (unsigned width = 30; width <= 400; width += 3) {
            const unsigned lines = subs_wrap(k, 0, width, adv, out);
            for (unsigned i = 0; i < lines; i++) {
                const unsigned first = (((unsigned char)out[i].s[0] & 0x7Fu) << 7) | ((unsigned char)out[i].s[1] & 0x7Fu);
                const char *e = out[i].s + out[i].n - 2;
                const unsigned last = (((unsigned char)e[0] & 0x7Fu) << 7) | ((unsigned char)e[1] & 0x7Fu);
                CHECK(!(first >= 12 && first <= 18 && i > 0));   /* a line other than the first never starts with closing punctuation */
                CHECK(!(last == 19 && i + 1 < lines));            /* a line followed by another never ends with an opening mark */
            }
        }
    }
    /* sentence end: the page stops after id 13 (。) in its second line */
    {
        char z[300];
        unsigned m = 0;
        for (int i = 0; i < 60; i++) {
            const int id = i % 9 == 8 ? 13 : 100 + i;
            z[m++] = (char)(0x80 | (id >> 7)); z[m++] = (char)(0x80 | (id & 0x7F));
        }
        z[m] = 0;
        subs_line_t pg[SUBS_LINES];
        const char *nx;
        const unsigned pn = subs_page(z, 0, 130, adv, pg, &nx);   /* 8 chars of 16 px a line: the page holds 16 chars, a 。 ends the 2nd line's ninth */
        CHECK(pn == 2 && nx > z);
        const char *last_char = nx - 2;
        CHECK((((unsigned char)last_char[0] & 0x7Fu) << 7 | ((unsigned char)last_char[1] & 0x7Fu)) == 13u);   /* the next page starts right after a 。 */
    }
    /* English and the other languages: no pair width, the byte wrap as before (bytes >= 0x80 are one character each) */
    subs_set_pair_advance(NULL);
    {
        const char *e = "ab cd\x80\x81 ef";
        const unsigned lines = subs_wrap(e, 0, 1000, adv, out);
        CHECK(lines == 1 && out[0].n == strlen(e) && out[0].w == 72u);   /* ab 16 + gap 4 + cd and two high bytes 32 + gap 4 + ef 16 */
    }
    printf("ok\n");
    return 0;
}

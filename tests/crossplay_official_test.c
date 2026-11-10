/* Host driver for the disc pins file (XPPINS.CFG) parser, run by tests/test_crossplay_official.py.
 *   parse PATH: the file in an exact-size heap copy straight through crossplay_official_parse
 *               (under the address sanitizer a read past the end fails).
 *   load PATH:  the platform hook reads PATH as the disc would (absent = no file), then
 *               crossplay_official_load twice: the hook runs once.
 * Prints "count=N" and one "pin I INVITE NAME" line per pin; "count=0" when refused. */
#include "crossplay_official.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char *disc_path;
static unsigned hook_calls;
size_t crossplay_platform_pins(char *out, size_t cap) {
    hook_calls++;
    FILE *f = fopen(disc_path, "rb");
    if (!f) return 0;
    const size_t n = fread(out, 1, cap, f);
    fclose(f);
    return n;
}
static void show(const crossplay_official_set_t *set) {
    printf("count=%u\n", set->count);
    for (unsigned i = 0; i < set->count; i++) printf("pin %u %s %s\n", i, set->pins[i].invite, set->pins[i].name);
}
int main(int argc, char **argv) {
    if (argc != 3) return 2;
    if (!strcmp(argv[1], "parse")) {
        FILE *f = fopen(argv[2], "rb");
        if (!f) return 2;
        fseek(f, 0, SEEK_END);
        const long size = ftell(f);
        fseek(f, 0, SEEK_SET);
        char *text = malloc(size ? (size_t)size : 1u);
        if (!text || fread(text, 1, (size_t)size, f) != (size_t)size) return 2;
        fclose(f);
        crossplay_official_set_t set;
        memset(&set, 0x5a, sizeof set);
        const int r = crossplay_official_parse(text, (size_t)size, &set);
        free(text);
        if ((r == 0) != (set.count > 0)) { puts("FAIL result and count disagree"); return 1; }
        show(&set);
        return 0;
    }
    if (!strcmp(argv[1], "load")) {
        disc_path = argv[2];
        crossplay_official_load();
        crossplay_official_load();
        if (hook_calls != 1) { puts("FAIL read more than once"); return 1; }
        crossplay_official_set_t set = { .count = crossplay_official_count() };
        for (unsigned i = 0; i < set.count; i++) set.pins[i] = *crossplay_official_get(i);
        if (crossplay_official_get(set.count)) { puts("FAIL entry past count"); return 1; }
        if (crossplay_official_exists() != (set.count > 0)) { puts("FAIL exists"); return 1; }
        for (unsigned i = 0; i < set.count; i++) {
            char other[65];
            memcpy(other, set.pins[i].invite, sizeof other);
            memset(other + 32, other[32] == '0' ? '1' : '0', 32); /* same key hash, another token */
            if (crossplay_official_pin(other) != (int)i) { puts("FAIL pin by key hash"); return 1; }
            if (!crossplay_official_is(other)) { puts("FAIL every line is official"); return 1; }   /* owner 2026-11-10: was line 1 only */
        }
        if (crossplay_official_pin(NULL) != -1 || crossplay_official_is(NULL)) { puts("FAIL null"); return 1; }
        show(&set);
        return 0;
    }
    return 2;
}

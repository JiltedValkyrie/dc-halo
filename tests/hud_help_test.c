/* Host test for src/hud_help.c, hud_layout.c hud_ascii_unit and controls.c controls_device_text: the HUD "?" (FEATURE_GAPS F-HUD-QMARK).
 * argv[1]: a file of the real baked blobs (tests/test_hud_help.py): records { u8 kind (0 player_help_text ustr, 1 hud messages hmt), u8 map[7], u32 size, size bytes }.
 * Every string runs through every scheme's default map and the keyboard + mouse extra map: no '?' that the tag did not hold, no '%', no unknown token, no "the the". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "controls.h"
#include "hud_help.h"
#include "hud_layout.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int count_q(const uint16_t *t, int n) { int q = 0; for (int i = 0; i < n; i++) q += t[i] == '?'; return q; }

static void device(int scheme, int action, const char *want) {
    controls_map_t m;
    char got[40];
    controls_scheme_defaults(&m, scheme);
    controls_device_text(&m, action, got, sizeof(got));
    CHECK(!strcmp(got, want), "scheme %d action %d: '%s' want '%s'", scheme, action, got, want);
}

int main(int argc, char **argv) {
    char a[3];
    static const struct { unsigned u; const char *s; } units[] = {
        { 'A', "A" }, { 0x2018, "'" }, { 0x2019, "'" }, { 0x201c, "\"" }, { 0x201d, "\"" }, { 0x2013, "-" }, { 0x2014, "-" }, { 0x00a0, " " }, { 0x2026, "..." },
        { 0x00ab, "<" }, { 0x00bb, ">" }, { 0x4e00, "?" }, { 7, "?" }
    };
    for (unsigned i = 0; i < sizeof(units) / sizeof(units[0]); i++) {
        const int n = hud_ascii_unit(units[i].u, a);
        CHECK(n == (int)strlen(units[i].s) && !memcmp(a, units[i].s, (size_t)n), "unit %04x", units[i].u);
    }
    /* the device words (Scholar 2026-11-03) */
    device(SCHEME_CLASSIC, ACT_FORWARD, "the stick"); device(SCHEME_CLASSIC, ACT_LOOK_LEFT, "the D-pad");
    device(SCHEME_FACE_MOVE, ACT_FORWARD, "the face buttons"); device(SCHEME_FACE_MOVE, ACT_LOOK_LEFT, "the stick");
    device(SCHEME_DUAL_STICK, ACT_FORWARD, "the left stick"); device(SCHEME_DUAL_STICK, ACT_LOOK_LEFT, "the right stick");
    device(SCHEME_KEY_MOUSE, ACT_FORWARD, "the W A S D keys"); device(SCHEME_KEY_MOUSE, ACT_LOOK_LEFT, "the mouse");
    {   /* the article, a binding token and the Banshee line */
        controls_map_t m;
        controls_scheme_defaults(&m, SCHEME_DUAL_STICK);
        static const char src[] = "Use the %move, %primary-trigger. To fly the Banshee like a plane: Go to SETTINGS ... set INVERT FLIGHT CONTROL to \"Yes\".";
        uint16_t t[sizeof(src)];
        for (unsigned i = 0; i < sizeof(src) - 1; i++) t[i] = (uint8_t)src[i];
        char out[256], fire[40], want[256];
        controls_binding_text(&m, ACT_FIRE, fire, sizeof(fire));
        snprintf(want, sizeof(want), "Use the left stick, %s. Push the look control up to climb. SETTINGS > CONTROLS > INVERT LOOK Y swaps it.", fire);
        hud_help_expand(t, (int)sizeof(src) - 1, &m, out, sizeof(out));
        CHECK(!strcmp(out, want), "expand '%s'", out);
        CHECK(!hud_help_token("no-such", &m, fire, sizeof(fire)) && !strcmp(fire, "?"), "unknown token");
        hud_help_expand(t, (int)sizeof(src) - 1, &m, out, 12);
        CHECK(strlen(out) == 11, "cap");
    }
    if (argc < 2) { printf("hud_help_test: no blobs\n"); return 1; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 1;
    controls_map_t maps[CONTROLS_SCHEMES + 1];
    for (int s = 0; s < CONTROLS_SCHEMES; s++) controls_scheme_defaults(&maps[s], s);
    maps[CONTROLS_SCHEMES] = *controls_keyboard_mouse_extra_map();
    unsigned help_strings = 0, messages = 0, tokens = 0;
    uint8_t head[12];
    while (fread(head, 1, 12, f) == 12) {
        uint32_t size;
        memcpy(&size, head + 8, 4);
        uint8_t *b = malloc(size);
        if (!b || fread(b, 1, size, f) != size) return 1;
        const char *map = (const char *)head + 1;
        if (head[0] == 0) {
            const uint16_t *t;
            int n;
            for (int i = 0; hud_string_get(b, size, i, &t, &n); i++, help_strings++) {
                for (int j = 0; j < n; j++) {
                    if (t[j] != '%') continue;
                    char name[24], label[40];
                    int k = 0;
                    while (j + 1 < n && k < 23 && ((t[j + 1] >= 'a' && t[j + 1] <= 'z') || t[j + 1] == '-')) name[k++] = (char)t[++j];
                    name[k] = 0;
                    tokens++;
                    CHECK(hud_help_token(name, &maps[0], label, sizeof(label)), "%.7s help %d: token %%%s not in hud_help.c", map, i, name);
                }
                for (int s = 0; s <= CONTROLS_SCHEMES; s++) {
                    char out[1024];
                    hud_help_expand(t, n, &maps[s], out, sizeof(out));
                    int q = 0;
                    for (const char *p = out; *p; p++) q += *p == '?';
                    CHECK(q == count_q(t, n), "%.7s help %d map %d: '?' %d, the tag has %d: %s", map, i, s, q, count_q(t, n), out);
                    CHECK(!strchr(out, '%') && !strstr(out, "the the") && !strstr(out, "NOT SET") && !strstr(out, "INVERT FLIGHT"), "%.7s help %d map %d: %s", map, i, s, out);
                }
            }
        } else {
            char name[33];
            for (int i = 0; hud_message_name(b, size, i, name); i++, messages++) {
                hud_run_t runs[12];
                const int r = hud_message_find(b, size, name, runs, 12);
                for (int k = 0; k < r; k++)
                    for (int j = 0; runs[k].icon < 0 && j < runs[k].length; j++)
                        if (runs[k].text[j] != '?') CHECK(hud_ascii_unit(runs[k].text[j], a) && a[0] != '?', "%.7s message %s: unit %04x prints '?'", map, name, runs[k].text[j]);
            }
        }
        free(b);
    }
    fclose(f);
    CHECK(help_strings >= 28 && messages >= 88 && tokens >= 24, "coverage: %u help strings, %u messages, %u tokens", help_strings, messages, tokens);
    printf("hud_help_test: %u help strings, %u messages, %u tokens, %s\n", help_strings, messages, tokens, fails ? "FAILED" : "ok");
    return fails != 0;
}

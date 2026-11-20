/* Host test of the panel row's fit (user 2026-10-22: "text falling over on itself. Adjust by size to fit."): gallery_ui.h gallery_row_value_room, menu_widgets'
 * mw_text_fit (the same shrink-to-fit the menus use) with a fake monospace sink, gallery_anim.h gallery_clip_label. Every label and value the panel can show: the
 * value, drawn right aligned, never reaches the label and never leaves the row. argv[1..]: anims.pak files of built maps (optional): every clip name of every graph
 * is checked too. Built by tests/test_gallery.py with src/menu_widgets.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "anim.h"
#include "gallery.h"
#include "gallery_anim.h"
#include "gallery_bios.h"
#include "gallery_ui.h"
#include "menu_widgets.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

/* The HUD's large font at 78%: about 12 px a character at 100%, so 9.4 at 78% (the measured "UNDER COVER OF NIGHT" is 21 characters about 200 px in the shot). */
static int drawn_x, drawn_w, drawn_calls;
static void fake_rect(void *u, int x, int y, int w, int h, uint32_t argb) { (void)u; (void)x; (void)y; (void)w; (void)h; (void)argb; }
static void fake_text(void *u, mw_font_t f, int x, int baseline, const char *s, uint32_t argb, int scale) { (void)u; (void)f; (void)baseline; (void)s; (void)argb; (void)scale; drawn_x = x; drawn_calls++; }
static int fake_width(void *u, mw_font_t f, const char *s, int scale) { (void)u; (void)f; return (int)(strlen(s) * 12 * scale / 100); }
static const mw_sink_t sink = { 0, fake_rect, fake_text, fake_width, 0, NULL, NULL, NULL };

static void check_row(const char *label, const char *value) {
    const float w = 270.0f;   /* the panel's row width (level.c gallery_hud_draw: w = 270) */
    const int pct = 78;
    const float label_w = (float)fake_width(0, MW_FONT_ITEM, label, pct);
    const float room = gallery_row_value_room(w, label_w);
    drawn_calls = 0;
    const int width = mw_text_fit(&sink, MW_FONT_ITEM, (int)(w - GUI_VALUE_MARGIN), 10, value, 0xffffffffu, (int)room, pct, pct * 70 / 100, 1);
    CHECK(drawn_calls == 1, "%s: drawn once", label);
    CHECK(width <= (int)room || room <= 24.0f, "%s / '%s': %d px in a room of %.0f", label, value, width, (double)room);
    CHECK(drawn_x >= (int)(GUI_LABEL_MARGIN + label_w + GUI_VALUE_GAP - 1.0f) || room <= 24.0f, "%s / '%s': starts at %d over the label (ends at %.0f)", label, value, drawn_x,
          (double)(GUI_LABEL_MARGIN + label_w));
    CHECK(drawn_x + width <= (int)w, "%s / '%s': leaves the row", label, value);
    (void)drawn_w;
}

int main(int argc, char **argv) {
    /* the label's names of every panel row against the longest values that row takes */
    static const char *const labels[] = { "ANIMATION", "PLAY / PAUSE", "RESET", "STEP", "SPEED", "STICKS", "BACKDROP", "LIGHTS", "KEY LIGHT", "FLOOR", "SHADOW", "BUMP", "DETAIL", "AGE", "COLOUR", "MUSIC", "RESET CAMERA", "HELP", "MODELS" };
    for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); i++) {
        for (int b = 0; b < GALLERY_BACKS; b++) {
            char v[64];
            snprintf(v, sizeof(v), "< %s >", gallery_back_names[b]);
            check_row(labels[i], v);
        }
        check_row(labels[i], "< UNDER COVER OF NIGHT >");
        check_row(labels[i], "< A MUCH LONGER TRACK NAME THAN ANY ON THE DISC >");
        check_row(labels[i], "< KEY + FILL >");
        check_row(labels[i], "< AZ 321  EL 45 >");     /* MORE > KEY LIGHT, grabbed or not; BUMP, DETAIL */
        check_row(labels[i], "MOVING  AZ 321  EL 45");
        check_row(labels[i], "NO VRAM");
        check_row(labels[i], "< MEDIUM >");
        check_row(labels[i], "< FRAME 1234 >");
        check_row(labels[i], "NO ANIMATIONS FOR THIS MODEL");
        check_row(labels[i], "HOLO HALO CONTROL (HALO 2) SOLAR SYSTEM");
    }
    int rows = 0;
    for (size_t i = 0; i < sizeof(gallery_bios) / sizeof(gallery_bios[0]); i++) {   /* every catalog label (and the Halo 2 ones) as a row's value */
        check_row("ANIMATION", gallery_bios[i].label);
        rows++;
    }
    /* the clip names: raw ones lose %N and take the labels' case */
    char out[64];
    gallery_clip_label("stand unarmed idle%1", out, sizeof(out));
    CHECK(!strcmp(out, "STAND UNARMED IDLE"), "'%s'", out);
    gallery_clip_label("alert pistol idle%0", out, sizeof(out));
    CHECK(!strcmp(out, "ALERT PISTOL IDLE"), "'%s'", out);
    gallery_clip_label("G-driver enter", out, sizeof(out));
    CHECK(!strcmp(out, "G-DRIVER ENTER"), "'%s'", out);
    gallery_clip_label("move_front%12", out, sizeof(out));
    CHECK(!strcmp(out, "MOVE FRONT"), "'%s'", out);
    gallery_clip_label("100%", out, sizeof(out));
    CHECK(!strcmp(out, "100%"), "a percent that is not a suffix stays: '%s'", out);
    gallery_clip_label("a%", out, sizeof(out));
    CHECK(!strcmp(out, "A%"), "'%s'", out);
    gallery_clip_label("some long clip name that does not fit in the buffer at all!!", out, 16);
    CHECK(strlen(out) <= 15 && strlen(out) >= 12, "cap respected (%zu)", strlen(out));
    /* the clips of the built graphs, when given */
    int clips = 0;
    for (int a = 1; a < argc; a++) {
        FILE *f = fopen(argv[a], "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        const long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        uint8_t *d = malloc((size_t)n);
        if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(d); continue; }
        fclose(f);
        uint32_t count;
        memcpy(&count, d + 4, 4);
        for (uint32_t i = 0; i < count; i++) {
            uint32_t key, off, size;
            memcpy(&key, d + 8 + i * 12, 4); memcpy(&off, d + 12 + i * 12, 4); memcpy(&size, d + 16 + i * 12, 4);
            if (!(key & 0x80000000u) || (key & 0x7FFFFFFFu) >= 0x20000000u) continue;
            anim_set_t set;
            if (anim_set_init(&set, d + off, size)) continue;
            for (int c = 0; c < set.anim_count; c++) {
                char label[48];
                gallery_clip_label(gallery_clip_name(&set, c), label, sizeof(label));
                CHECK(!strchr(label, '%') || strlen(label) == 0 || label[strlen(label) - 1] != '%', "'%s' keeps a suffix", label);
                check_row("ANIMATION", label);
                clips++;
            }
        }
        free(d);
    }
    printf("gallery_row: %d labels, %d clip names checked\n", rows, clips);
    if (failures) { printf("gallery_row_test: %d failures\n", failures); return 1; }
    printf("gallery_row_test: ok\n");
    return 0;
}

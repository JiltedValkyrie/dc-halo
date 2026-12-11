#include <kos.h>
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "vmu.h"
#include "vmu_icon.h"
#include "gallery.h"   /* gallery_vmu_role */
#include "vmu_bio.h"
#include "dce_mem.h"
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
#include "vmu_leaderboard.h"
#endif
#include "vmu_font.h"   /* the 3x5 glyphs */
#include "vmu_cortana.h"   /* chibi Cortana: frames + the idle / action loop */

#define LCD_W 48
#define LCD_H 32
#define LCD_BYTES (LCD_W * LCD_H / 8)

#define VMU_DARK VMU_SCREEN_COUNT   /* an LCD past VMU_SLOTS in a level: blank */
#define LCD_MAX 8                    /* four ports, two LCDs each: what the notes below remember */

/* scale 1: 3x5; scale 3: 9x15 (the FPS digits). Clipped to the LCD. */
static void put_char(uint8_t *bmp, int x, int y, char ch, int scale) {
    const uint8_t *g = vmu_font_glyph(ch);
    if (!g) return;
    for (int row = 0; row < 5; row++)
        for (int col = 0; col < 3; col++) {
            if (!(g[row] & (4 >> col))) continue;
            for (int sy = 0; sy < scale; sy++)
                for (int sx = 0; sx < scale; sx++) vmu_lcd_pixel(bmp, x + col * scale + sx, y + row * scale + sy, 1);
        }
}

static void put_text(uint8_t *bmp, int x, int y, const char *s) { vmu_lcd_text(bmp, x, y, s, 1); }

static void put_centred(uint8_t *bmp, int y, const char *s) {
    int w = (int)strlen(s) * 4 - 1;
    put_text(bmp, (LCD_W - w) / 2, y, s);
}

static vmu_cortana_t cortana;   /* one Cortana: every VMU showing her shows the same frame */

static vmu_loadout_t loadout;               /* the newest sample (zero: no player yet, LOADOUT centred) */
static vmu_loadout_t loadout_shown[VMU_SLOTS];   /* what each LOADOUT LCD last showed */

#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
int vmu_match_active(void) __attribute__((weak));   /* MP ELF: a match runs (level.c) */
/* VMU 1's default is LEADERBOARD (user 11-05): outside a match, in the campaign and FIREFIGHT too, it shows LOADOUT rather than an empty board. */
static int vmu_shown(const int *screens, int i) {
    const int s = vmu_screen_effective(screens, i);
    return s == VMU_SCREEN_LEADERBOARD && !(vmu_match_active && vmu_match_active()) ? VMU_SCREEN_LOADOUT : s;
}
#else
#define vmu_shown vmu_screen_effective
#endif

static void render(int screen, const vmu_stats_t *st, int frame, uint8_t bmp[LCD_BYTES]) {   /* frame: the Cortana frame, read once by the caller */
    char line[16];
    dce_memset(bmp, 0, LCD_BYTES);
    switch (screen) {
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
        case VMU_SCREEN_LEADERBOARD:
            if (vmu_match_leaderboard) vmu_match_leaderboard(bmp, (uint32_t)timer_ms_gettime64());
            else vmu_leaderboard_render(bmp,NULL,0,0,0,0,0,0);
            break;
#endif
        case VMU_SCREEN_LOADOUT:
            vmu_loadout_render(&loadout, bmp);   /* vmu_loadout.h */
            break;
        case VMU_SCREEN_CORTANA:
            dce_memcpy(bmp, vmu_cortana_frames[frame], LCD_BYTES);
            break;
        case VMU_SCREEN_LOGO:
            dce_memcpy(bmp, vmu_icon_halo, LCD_BYTES);
            break;
        case VMU_SCREEN_FPS: {   /* title, -FPS-, then the number in 9x15 digits (3 px apart), all centred */
            unsigned fps = (unsigned)(st->fps + 0.5f);
            if (fps > 999) fps = 999;
            int n = snprintf(line, sizeof(line), "%u", fps);
            put_centred(bmp, 1, "HALO: DCE");
            put_centred(bmp, 8, "-FPS-");
            int x = (LCD_W - (n * 12 - 3)) / 2;
            for (int i = 0; i < n; i++) put_char(bmp, x + i * 12, 15, line[i], 3);
            break;
        }
        case VMU_SCREEN_GEOMETRY:
            put_text(bmp, 0, 1, "HALO: DCE");
            snprintf(line, sizeof(line), "TRIS:%u", (unsigned)st->tris);   put_text(bmp, 0, 7, line);
            snprintf(line, sizeof(line), "VERT:%u", (unsigned)st->verts);  put_text(bmp, 0, 13, line);
            snprintf(line, sizeof(line), "RAM:%u%%", st->ram);             put_text(bmp, 0, 19, line);
            snprintf(line, sizeof(line), "VRAM:%u%%", st->vram);           put_text(bmp, 0, 25, line);
            break;
        case VMU_SCREEN_POSITION: {
            float deg = shz_fmodf(SHZ_RAD_TO_DEG(st->yaw), 360.0f);
            if (deg < 0) deg += 360;
            if (deg >= 359.95f) deg = 0; /* one decimal must not display 360.0 */
            snprintf(line, sizeof(line), "X%.1f", (double)st->x);   put_text(bmp, 0, 1, line);
            snprintf(line, sizeof(line), "Y%.1f", (double)st->y);   put_text(bmp, 0, 9, line);
            snprintf(line, sizeof(line), "Z%.1f", (double)st->z);   put_text(bmp, 0, 17, line);
            snprintf(line, sizeof(line), "R%.1f", (double)deg);     put_text(bmp, 0, 25, line);
            break;
        }
        case VMU_SCREEN_FRAME:   /* the SIMPLE overlay's frame numbers: mean ms, worst ms, CPU and GPU busy %, peak tris */
            snprintf(line, sizeof(line), "MS:%.1f", (double)st->frame_ms);        put_text(bmp, 0, 1, line);
            snprintf(line, sizeof(line), "MAX:%u", st->worst_ms);                  put_text(bmp, 0, 7, line);
            snprintf(line, sizeof(line), "CPU:%u%%", st->cpu);                     put_text(bmp, 0, 13, line);
            snprintf(line, sizeof(line), "GPU:%u%%", st->gpu);                     put_text(bmp, 0, 19, line);
            snprintf(line, sizeof(line), "PEAK:%u", (unsigned)st->peak_tris);      put_text(bmp, 0, 25, line);
            break;
    }
}

static int showing_frame[LCD_MAX];   /* the Cortana frame an LCD last drew */
static int showing[LCD_MAX];   /* what each LCD last drew (VMU_SCREEN_*, VMU_DARK), -1 unknown */
static int showing_valid;
/* What VMU 1 and 2 show now, for vmu_text_restore (DREAMCAST MAGIC puts its own text up and gives the screen back on leaving; an LCD past them gets blank). */
#define LCD_KEPT VMU_SLOTS
static uint8_t kept[LCD_KEPT][LCD_BYTES] __attribute__((aligned(4)));
static uint8_t kept_valid[LCD_KEPT];
static void keep(int i, const uint8_t *bmp) {
    if (i < 0 || i >= LCD_KEPT) return;
    dce_memcpy(kept[i], bmp, LCD_BYTES);
    kept_valid[i] = 1;
}

void vmu_screens_show(const int *screens, const vmu_stats_t *stats) {
    static uint8_t bmp[LCD_BYTES] __attribute__((aligned(4)));   /* vmu_draw_lcd_rotated: byte 0 = top-left; 4-byte aligned */
    static const vmu_stats_t zero;
    maple_device_t *dev;
    if (!showing_valid) { dce_memset(showing, -1, sizeof(showing)); showing_valid = 1; }
    if (!stats) stats = &zero;
    int cortana_now = vmu_cortana_frame(&cortana, (uint32_t)timer_ms_gettime64());   /* one clock read for every LCD */
    for (int i = 0; (dev = maple_enum_type(i, MAPLE_FUNC_LCD)) != NULL; ++i) {
        int screen = i < VMU_SLOTS ? vmu_shown(screens, i) : VMU_DARK;
        int remembered = i < LCD_MAX;
        if ((screen == VMU_SCREEN_LOGO || screen == VMU_DARK) && remembered && showing[i] == screen) continue;   /* static: already there */
        if (screen == VMU_SCREEN_LOADOUT && remembered && showing[i] == screen && !memcmp(&loadout_shown[i], &loadout, sizeof(loadout))) continue;   /* unchanged */
        int frame = screen == VMU_SCREEN_CORTANA ? cortana_now : -1;
        if (frame >= 0 && remembered && showing[i] == VMU_SCREEN_CORTANA && showing_frame[i] == frame) continue;   /* the same picture: no maple write */
        render(screen, stats, frame, bmp);
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
        if (screen == VMU_SCREEN_LEADERBOARD && i < LCD_KEPT && kept_valid[i] &&
                showing[i] == screen && !memcmp(kept[i],bmp,LCD_BYTES)) continue;
#endif
        int written = vmu_draw_lcd_rotated(dev, bmp) == MAPLE_EOK;   /* a busy maple frame writes nothing: then it is not noted and the next call tries again */
        if (written) keep(i, bmp);
        if (written && screen == VMU_SCREEN_LOADOUT) loadout_shown[i] = loadout;
        if (remembered) vmu_lcd_note(written, &showing[i], &showing_frame[i], screen, frame);
    }
}

int vmu_screens_loadout(const int *screens) {
    for (int i = 0; i < VMU_SLOTS; i++) if (vmu_shown(screens, i) == VMU_SCREEN_LOADOUT) return 1;
    return 0;
}

void vmu_loadout_tick(const int *screens, const vmu_loadout_t *l) {
    static uint8_t bmp[LCD_BYTES] __attribute__((aligned(4)));
    maple_device_t *dev;
    loadout = *l;
    if (!showing_valid) return;   /* vmu_screens_show has not drawn yet: it draws this sample */
    for (int i = 0; i < VMU_SLOTS && (dev = maple_enum_type(i, MAPLE_FUNC_LCD)) != NULL; ++i) {
        if (vmu_shown(screens, i) != VMU_SCREEN_LOADOUT || (showing[i] == VMU_SCREEN_LOADOUT && !memcmp(&loadout_shown[i], &loadout, sizeof(loadout)))) continue;
        dce_memset(bmp, 0, LCD_BYTES);
        vmu_loadout_render(&loadout, bmp);
        int written = vmu_draw_lcd_rotated(dev, bmp) == MAPLE_EOK;   /* not written (maple busy): the next tick tries again */
        if (written) { keep(i, bmp); loadout_shown[i] = loadout; }
        vmu_lcd_note(written, &showing[i], &showing_frame[i], VMU_SCREEN_LOADOUT, -1);
    }
}

void vmu_logo_all(void) {
    static uint8_t logo[LCD_BYTES] __attribute__((aligned(4)));
    maple_device_t *dev;
    if (!showing_valid) { dce_memset(showing, -1, sizeof(showing)); showing_valid = 1; }
    for (int i = 0; (dev = maple_enum_type(i, MAPLE_FUNC_LCD)) != NULL; ++i) {
        if (i < LCD_MAX && showing[i] == VMU_SCREEN_LOGO) continue;   /* already up: no maple write */
        dce_memcpy(logo, vmu_icon_halo, LCD_BYTES);
        int written = vmu_draw_lcd_rotated(dev, logo) == MAPLE_EOK;
        if (written) keep(i, logo);
        if (i < LCD_MAX) vmu_lcd_note(written, &showing[i], &showing_frame[i], VMU_SCREEN_LOGO, -1);
    }
}

int vmu_screens_animated(const int *screens) {
    for (int i = 0; i < VMU_SLOTS; i++) if (vmu_screen_effective(screens, i) == VMU_SCREEN_CORTANA) return 1;
    return 0;
}

void vmu_screens_animate(const int *screens) {
    static uint8_t bmp[LCD_BYTES] __attribute__((aligned(4)));
    maple_device_t *dev;
    if (!showing_valid) return;   /* vmu_screens_show has not drawn yet */
    int frame = vmu_cortana_frame(&cortana, (uint32_t)timer_ms_gettime64());
    for (int i = 0; i < VMU_SLOTS && (dev = maple_enum_type(i, MAPLE_FUNC_LCD)) != NULL; ++i) {
        if (vmu_screen_effective(screens, i) != VMU_SCREEN_CORTANA || (showing[i] == VMU_SCREEN_CORTANA && showing_frame[i] == frame)) continue;
        dce_memcpy(bmp, vmu_cortana_frames[frame], LCD_BYTES);
        int written = vmu_draw_lcd_rotated(dev, bmp) == MAPLE_EOK;   /* not written (maple busy): retry on the next tick */
        if (written) keep(i, bmp);
        vmu_lcd_note(written, &showing[i], &showing_frame[i], VMU_SCREEN_CORTANA, frame);
    }
}

void vmu_screens_clear(void) {
    static uint8_t blank[LCD_BYTES] __attribute__((aligned(4)));
    maple_device_t *dev;
    for (int i = 0; (dev = maple_enum_type(i, MAPLE_FUNC_LCD)) != NULL; ++i) {
        vmu_draw_lcd_rotated(dev, blank);
        keep(i, blank);
    }
    dce_memset(showing, -1, sizeof(showing));
    showing_valid = 1;
}

void vmu_gallery_show(const char *const *lines, int count) {
    static uint8_t text[LCD_BYTES] __attribute__((aligned(4))), logo[LCD_BYTES] __attribute__((aligned(4)));
    dce_memset(text, 0, LCD_BYTES);
    const int top = (LCD_H - (count * 7 - 2)) / 2;
    for (int k = 0; k < count; k++) put_centred(text, top + k * 7, lines[k]);
    dce_memcpy(logo, vmu_icon_halo, LCD_BYTES);
    maple_device_t *dev;
    for (int i = 0; (dev = maple_enum_type(i, MAPLE_FUNC_LCD)) != NULL; ++i)   /* an absent VMU is simply not enumerated */
        vmu_draw_lcd_rotated(dev, gallery_vmu_role(i) == GALLERY_VMU_TEXT ? text : logo);   /* not kept: vmu_text_restore puts back what was there before */
    dce_memset(showing, -1,
        sizeof(showing));   /* the next vmu_screens_show redraws even the logo */
    showing_valid = 1;
}

/* DREAMCAST MAGIC's bio (vmu_bio.h): the wrapped text, its start, the line last written and when. The text VMU only (gallery_vmu_role). */
static vmu_bio_t bio;
static uint64_t bio_start_ms, bio_last_write_ms;
static int bio_shown = -1, bio_live;

static void bio_write(int offset) {
    static uint8_t bmp[LCD_BYTES] __attribute__((aligned(4)));
    dce_memset(bmp, 0, LCD_BYTES);
    for (int k = 0; k < VMU_BIO_ROWS && offset + k < bio.count; k++) put_text(bmp, 0, 2 + k * VMU_BIO_PITCH, bio.line[offset + k]);
    maple_device_t *dev;
    for (int i = 0; (dev = maple_enum_type(i, MAPLE_FUNC_LCD)) != NULL; ++i)
        if (gallery_vmu_role(i) == GALLERY_VMU_TEXT) vmu_draw_lcd_rotated(dev, bmp);
    bio_shown = offset;
}

static char bio_button[24];   /* the viewer's SWITCH WEAPON binding, the hint at the end of the bio (vmu_bio_wrap) */

void vmu_bio_set_button(const char *button) { snprintf(bio_button, sizeof(bio_button), "%s", button ? button : ""); }

void vmu_bio_set(const char *text, uint64_t now_ms) {
    if (!text) return;
    vmu_bio_wrap(&bio, text, bio_button);
    bio_start_ms = now_ms;
    bio_live = 1;
    bio_shown = -1;   /* the next tick writes the top of it */
}

/* Writes the LCD when the first visible line changed and at least 250 ms have passed since the last write (a quick walk down the picker is one write at the
 * end of it, not one per entry). A step is every 0.9 s, so the scroll itself is 1.1 writes a second at most. */
void vmu_bio_tick(uint64_t now_ms) {
    if (!bio_live) return;
    const int offset = vmu_bio_offset(bio.count, (uint32_t)(now_ms - bio_start_ms));
    if (offset == bio_shown || now_ms - bio_last_write_ms < 250u) return;
    bio_write(offset);
    bio_last_write_ms = now_ms;
}

void vmu_bio_stop(void) { bio_live = 0; bio_shown = -1; }

void vmu_text_restore(void) {
    static uint8_t blank[LCD_BYTES] __attribute__((aligned(4)));
    maple_device_t *dev;
    for (int i = 0; (dev = maple_enum_type(i, MAPLE_FUNC_LCD)) != NULL; ++i)
        vmu_draw_lcd_rotated(dev, i < LCD_KEPT && kept_valid[i] ? kept[i] : blank);
}

/* KOS kernel/arch/dreamcast/hardware/maple/vmu.c:184 vmu_set_buttons_enabled adds a GETCOND poll of each controller's front VMU (unit 1,
 * vmu.c:143-158); the state is the device status, vmu_state_t (include/dc/maple/vmu.h:563-588; MODE and SLEEP are not pollable, vmu.h:538). */
static uint8_t vmu_buttons_was;
static int vmu_buttons_prev_enabled = -1;
void vmu_buttons_begin(void) {
    vmu_buttons_prev_enabled = vmu_get_buttons_enabled();
    vmu_set_buttons_enabled(true);
    vmu_buttons_was = 0xFF;   /* a button already down on entry is not a press */
}
void vmu_buttons_end(void) {
    if (vmu_buttons_prev_enabled >= 0) vmu_set_buttons_enabled(vmu_buttons_prev_enabled != 0);
    vmu_buttons_prev_enabled = -1;
}
unsigned vmu_buttons_pressed(void) {
    uint8_t now = 0;
    maple_device_t *dev;
    for (int i = 0; (dev = maple_enum_type(i, MAPLE_FUNC_CLOCK)) != NULL; ++i) {
        if (dev->unit != 1) continue;   /* only the front VMU is polled */
        const vmu_state_t *st = (const vmu_state_t *)maple_dev_status(dev);
        if (st) now |= st->buttons.current.raw;
    }
    const unsigned pressed = now & (uint8_t)~vmu_buttons_was;
    vmu_buttons_was = now;
    return pressed;
}

/* DREAMCAST MAGIC: the front VMU scrolls a short bio of the model on show (2026-10-22: "for each model have the VMU text actually say / scroll a short bio
 * about each character and object"). Portable (host tested by tests/vmu_bio_test.c); vmu.c draws and writes.
 *
 * The LCD is 48 x 32: 12 characters a line (4 px a character), a line every 7 px, 4 lines visible. The bio is word wrapped at 12 characters (a longer word is cut at
 * 12), then a blank line and the hint "PUSH <the viewer's SWITCH WEAPON button> TO TOGGLE HUD" (earlier request: the hint stays; it names the real binding since 2026-10-24), and the whole text scrolls VERTICALLY: the first 4
 * lines hold for 2 s, then one line up every 0.9 s until the last line is at the bottom, which holds for 2 s, then it starts again from the top. The LCD is
 * written only when the first visible line changes: one write per step, at most 1.1 a second, never while a model loads (the viewer calls vmu_bio_tick from its
 * frame loop only). */
#ifndef DCE_VMU_BIO_H
#define DCE_VMU_BIO_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "dce_mem.h"

#define VMU_BIO_COLS 12
#define VMU_BIO_ROWS 4          /* lines visible */
#define VMU_BIO_PITCH 7         /* pixels from one line to the next */
#define VMU_BIO_LINES 48        /* the most lines a bio plus the hint may take */
#define VMU_BIO_HOLD_MS 2000u   /* the top and the end of the text hold this long */
#define VMU_BIO_STEP_MS 900u    /* one line up every this long */

typedef struct { char line[VMU_BIO_LINES][VMU_BIO_COLS + 1]; int count; } vmu_bio_t;

static inline int vmu_bio_push(vmu_bio_t *b, const char *s, size_t n) {
    if (b->count >= VMU_BIO_LINES) return 0;
    dce_memcpy(b->line[b->count], s, n);
    b->line[b->count][n] = 0;
    b->count++;
    return 1;
}

/* Word wraps text onto the end of b at VMU_BIO_COLS (a longer word is cut). Lines past VMU_BIO_LINES are dropped. */
static inline void vmu_bio_words(vmu_bio_t *b, const char *text) {
    char cur[VMU_BIO_COLS + 1];
    size_t len = 0;
    const char *p = text ? text : "";
    while (*p) {
        while (*p == ' ') p++;
        const char *w = p;
        while (*p && *p != ' ') p++;
        size_t n = (size_t)(p - w);
        if (!n) break;
        while (n > VMU_BIO_COLS) {   /* a word longer than a line: cut it */
            if (len) { vmu_bio_push(b, cur, len); len = 0; }
            vmu_bio_push(b, w, VMU_BIO_COLS);
            w += VMU_BIO_COLS;
            n -= VMU_BIO_COLS;
        }
        if (len && len + 1 + n > VMU_BIO_COLS) { vmu_bio_push(b, cur, len); len = 0; }
        if (len) cur[len++] = ' ';
        dce_memcpy(cur + len, w, n);
        len += n;
    }
    if (len) vmu_bio_push(b, cur, len);
}

/* The hint on its own: "PUSH <button> TO TOGGLE HUD" ("HOLD A TO TOGGLE HUD" for a hold) word wrapped (button: controls.h controls_hint_text of the viewer's SWITCH WEAPON, "Y" when NULL). -> the line count. */
static inline void vmu_bio_hint_text(char *text, size_t size, const char *button) {
    if (!button || !button[0]) button = "Y";
    if (!strncmp(button, "HOLD ", 5)) snprintf(text, size, "%s TO TOGGLE HUD", button);   /* HOLD A TO TOGGLE HUD */
    else snprintf(text, size, "PUSH %s TO TOGGLE HUD", button);
}

static inline int vmu_bio_hint(vmu_bio_t *b, const char *button) {
    char text[64];
    b->count = 0;
    vmu_bio_hint_text(text, sizeof(text), button);
    vmu_bio_words(b, text);
    return b->count;
}

/* Word wraps bio into b, then a blank line and the hint (vmu_bio_hint). Lines past VMU_BIO_LINES are dropped. -> the line count. */
static inline int vmu_bio_wrap(vmu_bio_t *b, const char *bio, const char *button) {
    b->count = 0;
    vmu_bio_words(b, bio);
    vmu_bio_push(b, "", 0);
    char text[64];
    vmu_bio_hint_text(text, sizeof(text), button);
    vmu_bio_words(b, text);
    return b->count;
}

/* The first visible line after t milliseconds from the start of a loop over `lines` lines. A text that fits stays at 0. The loop: HOLD at 0, one line per STEP up to
 * lines - ROWS, HOLD there, then 0 again. */
static inline int vmu_bio_offset(int lines, uint32_t t_ms) {
    if (lines <= VMU_BIO_ROWS) return 0;
    const uint32_t steps = (uint32_t)(lines - VMU_BIO_ROWS);
    const uint32_t loop = VMU_BIO_HOLD_MS + steps * VMU_BIO_STEP_MS + VMU_BIO_HOLD_MS;
    t_ms %= loop;
    if (t_ms < VMU_BIO_HOLD_MS) return 0;
    t_ms -= VMU_BIO_HOLD_MS;
    const uint32_t s = t_ms / VMU_BIO_STEP_MS;
    return (int)(s < steps ? s + 1 : steps);
}

#endif

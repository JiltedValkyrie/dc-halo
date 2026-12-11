/* The OUTPOST free reader (Halo: DCE DEPARTURE, not OpenCE): the opening's scroll (outpost_intro.h) reused for the diaries and the mission reports. Not the campaign credits: those keep their
 * own timed roll. Each mission unlocks a report of what happened once you beat it (oi_doc_t.unlock_bit); reading one to the end earns extra points the FIRST time only.
 * Behaviour (hers): the text auto-scrolls from the first line, on by default; the moment the player scrolls by hand (up / down arrows, the D-pad, the left or single stick, the right stick of a DUAL STICK pad) the auto-scroll
 * pauses; the pause / play button toggles it (the Dreamcast pad has no SELECT: A does it, Space on the keyboard); B, START or Esc closes the page.
 * Portable (no KOS), host tested by tests/outpost_intro_test.c. outpost_intro_play.c (Dreamcast) runs it. */
#ifndef DCE_OUTPOST_READER_H
#define DCE_OUTPOST_READER_H

#include <stdint.h>
#include "controls.h"
#include "outpost_intro.h"
#include "dce_mem.h"

#define OI_READ_SPEED 15.0f     /* px/s of the auto-scroll: a line (21.5 px) every 1.4 s; was 12 (a line every 1.8 s), 25 % faster at her request (the opening is slower on purpose: it is timed to the song) */
#define OI_READ_HOLD_S 7.0f     /* seconds the text rests at the top before the auto-scroll starts (tester report b8: it moved off before it could be read) */
#define OI_MANUAL_SPEED 150.0f /* px/s at full stick or a held arrow */
#define OI_STICK_DEAD_RAW 48    /* the menus' stick threshold, of 127 (menu.c MENU_STICK_DEAD): inside it the stick does nothing, past it the speed grows from 0 to OI_MANUAL_SPEED at full deflection */
/* The reader starts with the first line already inside the text band (its baseline just under the top fade). At y 0 the first line sits at the bottom edge, below the band's fade (baseline
 * 436, the band ends at CREDITS_TEXT_BOTTOM 396): the page showed the title and the stars only, for 3.3 s at OI_READ_SPEED (hardware boot report: an empty body). The timed opening and the
 * credits start the same way on purpose (the text rolls in from below with the song); a page she reads at her own pace does not. y never goes above OI_READ_START. */
#define OI_READ_START (OI_BAND_BOTTOM + 16.0f - (float)(CREDITS_TEXT_TOP + 24))
#define OI_READ_POINTS 25u     /* EARNED points for reading a document to the end the first time (a placeholder of the design, docs/archive/outpost/OUTPOST.md) */

typedef struct {
    float y;            /* how far the text has moved up (px): OI_READ_START the first line at the top of the band (where the reader begins), travel the last line gone off the top */
    float travel;       /* the document's whole travel */
    float read_end;     /* the scroll at which the last line has shown (outpost_doc_read_end): the end latches finished here */
    float hold;         /* seconds left of the rest at the top (OI_READ_HOLD_S); a hand scroll ends it */
    uint8_t auto_on;    /* the auto-scroll runs (default 1) */
    uint8_t finished;   /* the end was reached: once set, stays (the reward is asked once) */
    uint8_t closed;     /* the player closed the page */
} oi_reader_t;

typedef struct {
    float move;         /* -1 .. 1: up -1 (the text moves down), down +1 (the text moves up) */
    uint8_t toggle;     /* pause / play pressed (an edge) */
    uint8_t close;      /* B, START or Esc pressed (an edge) */
} oi_reader_in_t;

static inline void outpost_reader_init(oi_reader_t *r, const oi_doc_t *d) {
    dce_memset(r, 0, sizeof(*r));
    r->travel = outpost_doc_travel(d);
    r->read_end = outpost_doc_read_end(d);
    r->y = OI_READ_START;
    r->auto_on = 1;
    r->hold = OI_READ_HOLD_S;
}
/* One frame. Returns 1 while the page stays open. Manual scrolling pauses the auto-scroll (and never resumes it by itself: the button does); the text stops at both ends; the last line shown latches finished. */
static inline int outpost_reader_update(oi_reader_t *r, float dt, const oi_reader_in_t *in) {
    if (in->close) r->closed = 1;
    if (in->toggle) r->auto_on = (uint8_t)!r->auto_on;
    const float m = in->move > 1.0f ? 1.0f : in->move < -1.0f ? -1.0f : in->move;   /* the input has applied the dead zone (outpost_reader_input) */
    if (m != 0.0f) {
        r->auto_on = 0;
        r->hold = 0.0f;
        r->y += m * OI_MANUAL_SPEED * dt;
    } else if (r->auto_on) {
        if (r->hold > 0.0f) r->hold -= dt;   /* rest at the top first */
        else r->y += OI_READ_SPEED * dt;
    }
    if (r->y < OI_READ_START) r->y = OI_READ_START;
    if (r->y >= r->travel) r->y = r->travel;
    if (r->y >= r->read_end) r->finished = 1;   /* : READ once the last line has shown on screen (outpost_doc_read_end), not once it left the top */
    return !r->closed;
}

/* The first-read reward: `read_mask` is the saved bit per document; returns the points (OI_READ_POINTS) the first time this document is read to the end, 0 afterwards (and 0 for a document that is not
 * unlocked or out of range: documents 0..31 only). The caller adds the points to EARNED and saves the mask. */
static inline unsigned outpost_reader_reward(uint32_t *read_mask, unsigned doc, int finished) {
    if (!finished || doc >= 32u || doc >= outpost_doc_count || !read_mask || (*read_mask >> doc & 1u)) return 0u;
    *read_mask |= 1u << doc;
    return OI_READ_POINTS;
}

/* One stick axis (-128..127, up negative) as a scroll speed -1 .. 1: nothing inside the menus' dead zone, then linear to 1 at full deflection (no jump when it leaves the dead zone). */
static inline float oi_stick_axis(int d) {
    const int a = d < 0 ? -d : d;
    if (a <= OI_STICK_DEAD_RAW) return 0.0f;
    const float k = (float)(a - OI_STICK_DEAD_RAW) / (float)(127 - OI_STICK_DEAD_RAW);
    return (k > 1.0f ? 1.0f : k) * (d < 0 ? -1.0f : 1.0f);
}

/* The input mapping from the controls' own input (controls_dc_poll): the arrows (HID Up 0x52, Down 0x51) and the D-pad up / down, the stick's y (DC: up is negative) at the first stick and, on a pad
 * with a second stick (DUAL STICK), the right stick measured from where it rests (as menu_pad_input does; the one with the larger deflection wins); Space
 * (0x2c) or A toggles the auto-scroll; B, START (Esc is START in controls_dc.c) or Esc (0x29) closes. `prev` is last frame's input for the edges. */
static inline int oi_key_down(const controls_input_t *in, unsigned usage) { return (in->keys[usage >> 3] >> (usage & 7)) & 1; }
static inline void outpost_reader_input(const controls_input_t *cur, const controls_input_t *prev, oi_reader_in_t *out) {
    float m = oi_stick_axis(cur->ly);
    if (cur->second_stick) {
        const float r = oi_stick_axis(cur->ry - cur->ry_rest);
        if (r * r > m * m) m = r;
    }
    if (cur->pad >> PAD_DUP & 1u) m = -1.0f;
    if (cur->pad >> PAD_DDOWN & 1u) m = 1.0f;
    if (oi_key_down(cur, 0x52)) m = -1.0f;
    if (oi_key_down(cur, 0x51)) m = 1.0f;
    out->move = m > 1.0f ? 1.0f : m < -1.0f ? -1.0f : m;
    out->toggle = (uint8_t)(((cur->pad >> PAD_A & 1u) && !(prev->pad >> PAD_A & 1u)) || (oi_key_down(cur, 0x2c) && !oi_key_down(prev, 0x2c)));
    out->close = (uint8_t)(((cur->pad >> PAD_B & 1u) && !(prev->pad >> PAD_B & 1u)) || (cur->start && !prev->start) || (oi_key_down(cur, 0x29) && !oi_key_down(prev, 0x29)));
}

#endif

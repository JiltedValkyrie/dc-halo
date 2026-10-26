/* The OUTPOST free reader (Halo: DCE DEPARTURE, not OpenCE): the opening's scroll (outpost_intro.h) reused for the diaries and the mission reports. Not the campaign credits: those keep their
 * own timed roll. Each mission unlocks a report of what happened once you beat it (oi_doc_t.unlock_bit); reading one to the end earns extra points the FIRST time only.
 * Behaviour (hers): the text auto-scrolls from the first line, on by default; the moment the player scrolls by hand (up / down arrows, the D-pad, the left or single stick) the auto-scroll
 * pauses; the pause / play button toggles it (the Dreamcast pad has no SELECT: A does it, Space on the keyboard); B, START or Esc closes the page.
 * Portable (no KOS), host tested by tests/outpost_intro_test.c. outpost_intro_play.c (Dreamcast) runs it. */
#ifndef DCE_OUTPOST_READER_H
#define DCE_OUTPOST_READER_H

#include <stdint.h>
#include "controls.h"
#include "outpost_intro.h"

#define OI_READ_SPEED 12.0f     /* px/s of the auto-scroll: a line (21.5 px) every 1.8 s, a calm reading pace (the opening is slower on purpose: it is timed to the song) */
#define OI_MANUAL_SPEED 150.0f  /* px/s at full stick or a held arrow */
#define OI_STICK_DEAD 0.25f
/* The reader starts with the first line already inside the text band (its baseline just under the top fade). At y 0 the first line sits at the bottom edge, below the band's fade (baseline
 * 436, the band ends at CREDITS_TEXT_BOTTOM 396): the page showed the title and the stars only, for 3.3 s at OI_READ_SPEED (her boot report: an empty body). The timed opening and the
 * credits start the same way on purpose (the text rolls in from below with the song); a page she reads at her own pace does not. y never goes above OI_READ_START. */
#define OI_READ_START (OI_BAND_BOTTOM + 16.0f - (float)(CREDITS_TEXT_TOP + 24))
#define OI_READ_POINTS 25u     /* EARNED points for reading a document to the end the first time (a placeholder of the design, docs/plans/OUTPOST.md) */

typedef struct {
    float y;            /* how far the text has moved up (px): OI_READ_START the first line at the top of the band (where the reader begins), travel the last line gone off the top */
    float travel;       /* the document's whole travel */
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
    memset(r, 0, sizeof(*r));
    r->travel = outpost_doc_travel(d);
    r->y = OI_READ_START;
    r->auto_on = 1;
}
/* One frame. Returns 1 while the page stays open. Manual scrolling pauses the auto-scroll (and never resumes it by itself: the button does); the text stops at both ends; the end latches finished. */
static inline int outpost_reader_update(oi_reader_t *r, float dt, const oi_reader_in_t *in) {
    if (in->close) r->closed = 1;
    if (in->toggle) r->auto_on = (uint8_t)!r->auto_on;
    const float m = in->move > OI_STICK_DEAD ? in->move : in->move < -OI_STICK_DEAD ? in->move : 0.0f;
    if (m != 0.0f) {
        r->auto_on = 0;
        r->y += m * OI_MANUAL_SPEED * dt;
    } else if (r->auto_on) {
        r->y += OI_READ_SPEED * dt;
    }
    if (r->y < OI_READ_START) r->y = OI_READ_START;
    if (r->y >= r->travel) { r->y = r->travel; r->finished = 1; }
    return !r->closed;
}

/* The first-read reward: `read_mask` is the saved bit per document; returns the points (OI_READ_POINTS) the first time this document is read to the end, 0 afterwards (and 0 for a document that is not
 * unlocked or out of range: documents 0..31 only). The caller adds the points to EARNED and saves the mask. */
static inline unsigned outpost_reader_reward(uint32_t *read_mask, unsigned doc, int finished) {
    if (!finished || doc >= 32u || doc >= outpost_doc_count || !read_mask || (*read_mask >> doc & 1u)) return 0u;
    *read_mask |= 1u << doc;
    return OI_READ_POINTS;
}

/* The input mapping from the controls' own input (controls_dc_poll): the arrows (HID Up 0x52, Down 0x51) and the D-pad up / down, the stick's y (DC: up is negative) at the first stick; Space
 * (0x2c) or A toggles the auto-scroll; B, START (Esc is START in controls_dc.c) or Esc (0x29) closes. `prev` is last frame's input for the edges. */
static inline int oi_key_down(const controls_input_t *in, unsigned usage) { return (in->keys[usage >> 3] >> (usage & 7)) & 1; }
static inline void outpost_reader_input(const controls_input_t *cur, const controls_input_t *prev, oi_reader_in_t *out) {
    float m = (float)cur->ly / 128.0f;
    if (cur->pad >> PAD_DUP & 1u) m = -1.0f;
    if (cur->pad >> PAD_DDOWN & 1u) m = 1.0f;
    if (oi_key_down(cur, 0x52)) m = -1.0f;
    if (oi_key_down(cur, 0x51)) m = 1.0f;
    out->move = m > 1.0f ? 1.0f : m < -1.0f ? -1.0f : m;
    out->toggle = (uint8_t)(((cur->pad >> PAD_A & 1u) && !(prev->pad >> PAD_A & 1u)) || (oi_key_down(cur, 0x2c) && !oi_key_down(prev, 0x2c)));
    out->close = (uint8_t)(((cur->pad >> PAD_B & 1u) && !(prev->pad >> PAD_B & 1u)) || (cur->start && !prev->start) || (oi_key_down(cur, 0x29) && !oi_key_down(prev, 0x29)));
}

#endif

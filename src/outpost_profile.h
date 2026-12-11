/* OUTPOST, your Spartan (O4, docs/archive/outpost/OUTPOST.md section 3.3): the profile's picklists and the colour. Data and tiny pure functions (portable, host tested by tests/outpost_save_test.c).
 * Halo: DCE DEPARTURE, not OpenCE. The choices are original text for the 2554 story (strict canon: no named canon colony, Reach appears only as a survivor); the five backstory bytes feed the bots' chat tokens
 * {HOME} {JOB} {LOSS} (83, O8). The TAG replaces "Chief" in the chat and the CARNAGE REPORT in OUTPOST. Never the Master Chief: nothing here selects his model or name. */
#ifndef DCE_OUTPOST_PROFILE_H
#define DCE_OUTPOST_PROFILE_H

#include <stdint.h>
#include "outpost_save.h"
#include "outpost_callsigns.h"   /* oc_class: the banned, questionable and reserved callsigns (tools/assets/outpost_lists.py) */

#include "outpost_persona.h"   /* 83's texts: the chat lines read them ("from %s", "worked as %s", "lost %s") */
#include "dce_mem.h"
/* the 16 interests and the five backstory picks: the texts are outpost_persona.h's, so the PROFILE page and the lines say the same words */
#define opp_interest_names opx_interest_name
enum { OPP_HOMETOWN, OPP_JOB, OPP_SERVICE, OPP_WHY, OPP_LOSS, OPP_FIELDS };   /* ops_t.backstory[] index */
#define opp_field_names opx_backstory_title
#define opp_choices opx_backstory_option
static const char *const opp_field_notes[OPP_FIELDS] = {
    "Where you grew up. Your squad will ask.",
    "What you did before the program took adult volunteers.",
    "Any service before the Spartan programme.",
    "Why you put your name down.",
    "The thing the war cost you. Your squad will remember it."
};

/* The armour colour from the slider (0..255 = the hue circle), as 0xffRRGGBB: a strong, fairly bright colour so it reads on the armour. Integer only; 6 sectors of 43 (255 / 6 = 42.5). */
static inline uint32_t opp_colour_argb(unsigned colour) {
    const unsigned s = 190, v = 235;                   /* saturation and value out of 255 */
    const unsigned h = colour % 256u, sector = h * 6u / 256u, rem = (h * 6u) % 256u;
    const unsigned p = v * (255u - s) / 255u, q = v * (255u - s * rem / 256u) / 255u, t = v * (255u - s * (256u - rem) / 256u) / 255u;
    unsigned r, g, b;
    switch (sector) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
    return 0xff000000u | r << 16 | g << 8 | b;
}

/* The cell's next character, UP (dir +1) or DOWN (-1). The order is blank, A-Z, 0-9 and, in the 2nd and 3rd cell, a hyphen, then it wraps. The blank is 0 (the callsign
 * ends there), never a space; cell 0 has no blank and no hyphen, so its ring is A-Z, 0-9. */
static inline char opp_tag_step(char c, int dir, unsigned cell) {
    const int blank_ok = cell > 0, hyphen_ok = cell == 1 || cell == 2;
    /* Ring indices: blank 0, letters 1..26, digits 27..36, hyphen 37. */
    int k = 0;
    if (c >= 'A' && c <= 'Z') k = 1 + (c - 'A');
    else if (c >= '0' && c <= '9') k = 27 + (c - '0');
    else if (c == '-' && hyphen_ok) k = 37;
    if (!blank_ok && !k) return dir < 0 ? '9' : 'A';   /* no blank: A-Z and 0-9 are a ring, nothing sits between 9 and A */
    const int top = hyphen_ok ? 37 : 36, base = blank_ok ? 0 : 1, m = top - base + 1;
    k = (k - base + (dir < 0 ? m - 1 : 1)) % m + base;
    return k == 0 ? 0 : k <= 26 ? (char)('A' + k - 1) : k <= 36 ? (char)('0' + (k - 27)) : '-';
}
/* One UP / DOWN on cell pos of a TAG of len cells. The callsign is a prefix: a blank (0) ends it, so a cell after a blank does not change, and a blank clears the cells after it. */
static inline void opp_tag_edit(char *tag, unsigned len, unsigned pos, int dir) {
    if (pos >= len || (pos > 0 && !tag[pos - 1])) return;
    tag[pos] = opp_tag_step(tag[pos], dir, pos);
    if (!tag[pos]) {
        for (unsigned j = pos + 1; j < len; j++) tag[j] = 0;
    }
}

/* the callsign may be kept: not banned, not reserved (questionable is allowed: the opening says so) */
static inline int opp_callsign_ok(const ops_t *o) { return oc_allowed(o->tag); }

/* a small generator (xorshift32): *s is its state, never 0 once seeded */
static inline uint32_t opp_rand(uint32_t *s) {
    uint32_t x = *s ? *s : 0x9e3779b9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

/* RANDOMISE (a new profile only): every field gets a random choice. The callsign is four letters or digits, drawn again until it is clean (at most 64 draws; then it stays as it was). */
static inline void opp_randomise(ops_t *o, uint32_t *rnd) {
    o->gender = (opp_rand(rnd) & 1u) ? OPS_GENDER_FEMALE : OPS_GENDER_MALE;
    o->colour = (uint8_t)opp_rand(rnd);
    o->interests = 0;
    /* Keep draw order stable: repeat picks still consume a random draw. */
    while (ops_interest_count(o) < OPS_INTEREST_PICKS) {
        const unsigned bit = opp_rand(rnd) % OPS_INTEREST_BITS;
        if (!ops_interest_has(o, bit)) ops_interest_toggle(o, bit);
    }
    for (int i = 0; i < OPS_BACKSTORY; i++) o->backstory[i] = (uint8_t)(opp_rand(rnd) % OPS_BACKSTORY_CHOICES);
    o->flags = (uint8_t)((o->flags & ~OPS_F_ROMANCE) | ((opp_rand(rnd) & 1u) ? OPS_F_ROMANCE : 0u));
    char keep[OPS_TAG_LEN + 1];
    dce_memcpy(keep, o->tag, sizeof(keep));
    for (int draw = 0; draw < 64; draw++) {
        for (int i = 0; i < OPS_TAG_LEN; i++) {
            const uint32_t k = opp_rand(rnd) % 36u;
            o->tag[i] = (char)(k < 26u ? 'A' + k : '0' + (k - 26u));
        }
        o->tag[OPS_TAG_LEN] = 0;
        if (oc_class(o->tag) == OC_CLEAN) return;
    }
    dce_memcpy(o->tag, keep, sizeof(keep));
}

/* the CHARACTER ID a created profile gets (never 0: 0 is "not created"); r is a fresh random draw */
static inline uint16_t opp_char_id_from(uint32_t r) {
    const uint16_t id = (uint16_t)(r ^ (r >> 16));
    return id ? id : 1;
}

#endif

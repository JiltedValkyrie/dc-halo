/* The VMU LCD's 3x5 font (48 x 32 pixels, 4 px per character with the gap: 12 characters a line), portable so a host test can check which characters have a
 * glyph. 5 rows of 3 bits, MSB = the left pixel. A space has no glyph and draws nothing. The set: 0-9, A-Z, and . , - ' ! ? : ( ) / % (the DREAMCAST MAGIC bios use
 * A-Z 0-9 space . , - ' ! ? : ( ) /), and a lower case i for the old HALO: DCE screens. */
#ifndef DCE_VMU_FONT_H
#define DCE_VMU_FONT_H

#include <stddef.h>
#include <stdint.h>

static const struct { char c; uint8_t r[5]; } vmu_font[] = {
    {'0', {7,5,5,5,7}}, {'1', {2,6,2,2,7}}, {'2', {7,1,7,4,7}}, {'3', {7,1,7,1,7}}, {'4', {5,5,7,1,1}},
    {'5', {7,4,7,1,7}}, {'6', {7,4,7,5,7}}, {'7', {7,1,1,1,1}}, {'8', {7,5,7,5,7}}, {'9', {7,5,7,1,7}},
    {'A', {2,5,7,5,5}}, {'B', {6,5,6,5,6}}, {'C', {7,4,4,4,7}}, {'D', {6,5,5,5,6}}, {'E', {7,4,6,4,7}}, {'F', {7,4,6,4,4}},
    {'G', {7,4,5,5,7}}, {'H', {5,5,7,5,5}}, {'I', {7,2,2,2,7}}, {'J', {1,1,1,5,2}}, {'K', {5,5,6,5,5}}, {'L', {4,4,4,4,7}}, {'M', {5,7,7,5,5}},
    {'N', {5,7,7,7,5}}, {'O', {7,5,5,5,7}}, {'P', {7,5,7,4,4}}, {'Q', {2,5,5,7,3}}, {'R', {6,5,6,5,5}}, {'S', {7,4,7,1,7}}, {'T', {7,2,2,2,2}},
    {'U', {5,5,5,5,7}}, {'V', {5,5,5,5,2}}, {'W', {5,5,7,7,5}}, {'X', {5,5,2,5,5}}, {'Y', {5,5,2,2,2}}, {'Z', {7,1,2,4,7}},
    {'%', {5,1,2,4,5}}, {'.', {0,0,0,0,2}}, {'-', {0,0,7,0,0}}, {':', {0,2,0,2,0}}, {'i', {2,0,2,2,2}},
    {',', {0,0,0,2,4}}, {'\'', {2,2,0,0,0}}, {'!', {2,2,2,0,2}}, {'?', {7,1,2,0,2}}, {'(', {1,2,2,2,1}}, {')', {4,2,2,2,4}}, {'/', {1,1,2,4,4}},
};

/* The 5 rows of a character's glyph, NULL for a space or a character without one. */
static inline const uint8_t *vmu_font_glyph(char c) {
    for (size_t k = 0; k < sizeof(vmu_font) / sizeof(vmu_font[0]); k++)
        if (vmu_font[k].c == c) return vmu_font[k].r;
    return NULL;
}
/* 1 when the character can be drawn: a glyph, or a space. */
static inline int vmu_font_has(char c) { return c == ' ' || vmu_font_glyph(c) != NULL; }

#endif

/* F-SUBTITLES (her order 2026-11-13, issue #327): the line of the voice permutation that plays, drawn at the bottom of the screen. DEPARTURE: OpenCE
 * sound/sound_definitions.h:91 keeps a subtitle_data per sound permutation and nothing reads it (the Xbox game draws no subtitles); the text is the
 * map's baked DCSB blob (docs/archive/feature/SUBTITLE_BLOB.md, tools/assets/subtitle_blob.py), the look Gouache's (2026-11-13, EXECUTIVEACTIONS).
 * The core (the blob's checks, the lookup, the wrap) builds on the host too: tests/test_subtitles.py runs it on a made-up blob. */
#ifndef DCE_SUBTITLES_H
#define DCE_SUBTITLES_H

#include <stddef.h>
#include <stdint.h>

#define SUBS_NO_SPEAKER 255u
#define SUBS_MAX_PERMS 32u
#define SUBS_NBSP 0xA0u        /* the non-breaking space of Latin-1 and CP1251: a space the wrap never breaks on (a name, a number group), drawn as a space, no glyph */
#define SUBS_LINES 2u          /* at most two lines on screen (Gouache); a longer text shows as pages (subs_page) */
#define SUBS_WIDTH 400u        /* the block's width cap, 640x480 px: 66 % of the safe width, so x >= 120 clears the motion tracker */

typedef struct {               /* a checked blob: pointers into it */
    const uint8_t *speakers;   /* u16 pool offsets */
    const uint8_t *entries;    /* 8 B rows {u16 clip, u8 perm, u8 speaker, u16 text, u16 hold} sorted by (clip, perm) */
    const char *pool;
    uint16_t count, speaker_count;
    uint32_t pool_size;
    uint8_t high;              /* a text or a name has a byte >= 0x80: the language's subtitle font row is needed */
} subs_blob_t;

/* Every check SUBTITLE_BLOB.md asks of the reader: NULL when the blob is good (out filled), else what failed (one log line). */
const char *subs_check(const uint8_t *blob, size_t size, int language, subs_blob_t *out);
/* The line of (clip, perm): 1 with its text, its speaker's name (NULL none) and its hold (ms, 0 = the clip's length); 0 when the blob has none. */
int subs_find(const subs_blob_t *b, unsigned clip, unsigned perm, const char **text, const char **speaker, unsigned *hold_ms);

void subs_set_pair_advance(unsigned (*f)(unsigned char lead, unsigned char trail));   /* F-LANG-JA: NULL (default) = one byte a character; set = ja 2-byte characters, a break between any two */
typedef struct { const char *s; uint16_t n, w; } subs_line_t;   /* a wrapped line: n bytes of s, w px wide (the speaker's prefix included on line 0) */
/* Greedy word wrap of text at `width` px, LF a break, at most SUBS_LINES lines (the rest dropped); line 0 starts after `prefix_w` px (the speaker's name and
 * its two spaces). advance: a byte's pen advance in px. Returns the line count (0: empty text). */
unsigned subs_wrap(const char *text, unsigned prefix_w, unsigned width, unsigned (*advance)(unsigned char), subs_line_t out[SUBS_LINES]);
/* PAGES (#397 follow-up; Gouache 2026-11-15): a text longer than SUBS_LINES lines shows as pages, one after the other over the clip's length. One page from `text`: the wrap above,
 * then (the text going on) the page stops, in this order: at a sentence end in its second line; at one in its first line past SUBS_SENTENCE_PCT of the width (a one-line page);
 * after a comma, semicolon or colon in the second half of its second line; else it fills. A last page under half a line takes this page's second line (v3), a word ending in a digit
 * goes with the word after it, and a second line of one word takes the first line's last word. *next: the next page's first byte (at the NUL: this was the last). The speaker's prefix_w belongs to the first page only. */
#define SUBS_SENTENCE_PCT 60u   /* a sentence end in the first line ends the page (one line) only past this share of the width */
unsigned subs_page(const char *text, unsigned prefix_w, unsigned width, unsigned (*advance)(unsigned char), subs_line_t out[SUBS_LINES], const char **next);
/* The hold left (ms) at which a page of page_bytes turns, the text still to show from its start being rest_bytes and left_ms the time for it: the page takes its share
 * of the time by bytes. 0: the last page, it holds to the end. */
uint32_t subs_page_turn(uint32_t left_ms, size_t page_bytes, size_t rest_bytes);

#ifdef _arch_dreamcast
/* The level's blob (blob_path) and, when its text needs one, the language's font row (font_path, a DCFT pak of one row: the bytes >= 0x80) into memory,
 * only if the heap keeps ram_floor free after both and the VRAM keeps vram_reserve after the row. 0, or -1: no subtitles this level, one log line. */
int subtitles_open(const char *blob_path, const char *font_path, int language, size_t ram_floor, uint32_t vram_reserve);
void subtitles_close(void);              /* after render_drain: the row's VRAM goes */
int subtitles_ready(void);
size_t subtitles_ram(void);              /* bytes held (blob + row tables): the LOADRAM / HEAP rows' owner */
void subtitles_tick(uint32_t ms);        /* gameplay time only: the pause freezes a hold */
void subtitles_draw(int cutscene);       /* the translucent list, over the letterbox; cutscene: no speaker name */
#endif

#endif

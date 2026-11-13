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
#define SUBS_LINES 2u          /* at most two lines on screen (Gouache); a longer text keeps its first two */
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

typedef struct { const char *s; uint16_t n, w; } subs_line_t;   /* a wrapped line: n bytes of s, w px wide (the speaker's prefix included on line 0) */
/* Greedy word wrap of text at `width` px, LF a break, at most SUBS_LINES lines (the rest dropped); line 0 starts after `prefix_w` px (the speaker's name and
 * its two spaces). advance: a byte's pen advance in px. Returns the line count (0: empty text). */
unsigned subs_wrap(const char *text, unsigned prefix_w, unsigned width, unsigned (*advance)(unsigned char), subs_line_t out[SUBS_LINES]);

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

/* OUTPOST story pictures (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no OUTPOST layer; , docs/archive/outpost/OUTPOST_STORY_ART.md): the story scrolls get
 * pictures the way the credits roll does, a picture fills the screen and slowly pans or zooms while the story text scrolls over it.
 *   OPEN-1 .. OPEN-8  the opening (document 0): the timed opening scene and the opening read again from the CODEX, one picture per story section;
 *   C01 .. C27        contract n: its report (document n) in the reader, and its BRIEFING page in the menu;
 *   END-1 .. END-8    the ending THE LONG WATCH (document 29), one per section.
 * THE CONTRACTS (28) and THE DEEPER DEBRIS (30) have none (the doc). /cd/story_art.pak (tools/assets/story_art.py) holds only the pictures she has made; a
 * page whose picture is not in the pack (or a disc with no pack, or no video memory) is drawn exactly as before.
 * Each picture is her 16:9 painting squeezed into one 512 x 512 RGB565 VQ texture (67,584 bytes of video memory, no mipmaps); the pack's two windows per picture
 * (the screen's 4:3 shape in the painting's own pixels) undo the squeeze and give the doc's pan or zoom. The picture eases from its start window to its end window
 * over OSA_SWEEP_S and back, for as long as the page is open, and is drawn at OSA_DIM brightness under the page's own scrim so the text stays readable.
 * This header and outpost_story_art.c are portable (host tested by tests/outpost_story_art_test.c); outpost_story_art_dc.c reads the pack into video memory and
 * draws it (the reader and opening: outpost_intro_play.c; the briefing: scene.c through main.c). */
#ifndef DCE_OUTPOST_STORY_ART_H
#define DCE_OUTPOST_STORY_ART_H

#include <stddef.h>
#include <stdint.h>
#include "credits_art.h"
#include "outpost_intro.h"

#define OSA_PATH "/cd/story_art.pak"
#define OSA_MAX 48                                              /* rows a pack may hold (the doc has 43 pictures) */
#define OSA_HEADER_BYTES (16 + CREDITS_ART_ROW_BYTES * OSA_MAX)  /* the first read: the header and every row the pack can hold */
#define OSA_PICS 8                                              /* the most pictures one document has */
#define OSA_CODE 8                                              /* "OPEN-1" + NUL fits */
#define OSA_SWEEP_S 25.0f                                       /* one eased sweep from the start window to the end window (then back): her 20 .. 30 s */
#define OSA_FADE_S 1.5f                                         /* a picture fades in over this (and the next one over it) */
#define OSA_DIM 0.72f                                           /* the picture's brightness under the text (the page's scrim comes on top) */
#define OSA_BAND_MID 240.0f                                     /* the line at this height of the scroll picks the picture */
#define OSA_DOC_OPENING 0u
#define OSA_DOC_ENDING 29u                                      /* outpost_story.h OST_DOC_ENDING */

typedef struct {
    unsigned count;
    credits_art_row_t row[OSA_MAX];
} osa_pack_t;

/* Parses the head of a story pack ('DCSA' version 1: the credits pack's 40 byte rows, up to OSA_MAX): `head` holds the first head_bytes of a file of file_size
 * bytes. Every row must be a texture credits_art_bytes accepts, exactly its length, 32 byte aligned, inside the file, with two windows inside the texture of at
 * least a tenth of it. 0 = ok, -1 = refused (out unchanged). */
int osa_parse(const uint8_t *head, size_t head_bytes, size_t file_size, osa_pack_t *out);
/* the row of the picture named `code` ("C07"), -1 when the pack has none */
int osa_find(const osa_pack_t *p, const char *code);

/* "C07" for contract 7 (1..27); "" outside */
void osa_contract_code(unsigned n, char out[OSA_CODE]);
/* The pictures of a document in story order: 0 -> OPEN-1 .. OPEN-8, 1..27 -> Cnn, 29 -> END-1 .. END-8, any other -> none. Returns how many. */
unsigned osa_doc_codes(unsigned doc, char codes[OSA_PICS][OSA_CODE]);
/* The line of document `d` (id `doc`) where each of its pictures comes up: the heading of the picture's section (the doc names one per picture); the second
 * picture of a section at the section's middle. A heading the text no longer has falls back to an even share of the lines. Returns how many (as osa_doc_codes). */
unsigned osa_doc_anchors(const oi_doc_t *d, unsigned doc, unsigned anchor[OSA_PICS]);
/* The picture at scroll position `scroll` (outpost_doc_line_y's): the last one whose anchor line has reached OSA_BAND_MID; when that one is not in the pack
 * (bit k of `avail`), the nearest earlier one that is, else the first later one. -1 when avail is 0. */
int osa_pick(const unsigned anchor[OSA_PICS], unsigned count, uint32_t avail, float scroll);
/* The texture window t seconds after the picture came up: u0 v0 u1 v1 (0..1), eased from `start` to `end` (credits_art units) over OSA_SWEEP_S and back. */
void osa_window(const uint16_t start[4], const uint16_t end[4], float t, float uv[4]);

/* ---- Dreamcast (outpost_story_art_dc.c) ---- */
/* Which document the next reader page shows (main.c, before level_outpost_reader_doc: the reader is handed the document, not its id); osa_take_doc returns it once
 * (~0u: none, no picture) and forgets it. */
void osa_select_doc(unsigned doc);
unsigned osa_take_doc(void);
/* The reader and the opening: osa_page_open(doc, d, scroll) reads the pack's head and the picture at that scroll before the page's first frame (a missing pack, a document
 * without pictures or no video memory: 0, nothing drawn); osa_page_frame(d, scroll, dt) once a frame picks and pumps (one 16 KB chunk a frame for the picture
 * coming next); osa_page_draw(alpha) draws the pictures at the page's opacity (the sink's art hook, under the column); osa_page_close() frees the video memory,
 * the staging chunk and the file. Two 67.6 KB slots of video memory while the page is open, nothing after. */
int osa_page_open(unsigned doc, const oi_doc_t *d, float scroll);
void osa_page_frame(float scroll, float dt);
void osa_page_draw(float alpha);
void osa_page_close(void);
/* The BRIEFING page in the menu (main.c, scene.c): osa_menu_want(n) each frame with the contract on screen (0: none) loads Cnn into one slot of video memory (only
 * when the pool keeps OSA_MENU_SPARE free after it) and frees it when the page changes; osa_menu_draw draws it under the menu frame in scene_render;
 * osa_menu_release before the menu's video memory goes (scene_shutdown). */
#define OSA_MENU_SPARE (256u * 1024u)
/* Weak: the release multiplayer program links no story pictures (mk/mp.mk MP_OUTPOST_OBJS), so
   a caller tests the function before calling it. */
void osa_menu_want(unsigned contract) __attribute__((weak));
void osa_menu_draw(float x_off, float x_squeeze) __attribute__((weak));
void osa_menu_release(void) __attribute__((weak));

#endif

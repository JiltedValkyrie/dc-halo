/* The Japanese glyphs of the level's text (subtitles, HUD text). One owner for both: the
 * level's glyph file (DCJG, tools/assets/convert_subtitles.py ja_glyph_file: the glyphs of the
 * map's subtitles, HUD table and tag text, 16 px, 128 B each) stays in RAM while the level is
 * open; the 96 slots of glyph_pool (12,288 B of VRAM, the hard cap, allocated once at open, never
 * grown) hold the glyphs on screen. A slot is filled in RAM, twiddled, the first time its glyph
 * is drawn, and goes to VRAM by PVR DMA at the next frame start; the glyph draws from the frame
 * its copy has ended. The slots of the frame being built are never taken (the pool's line is the
 * frame: ja_glyphs_frame, once per frame), so a glyph already submitted this frame keeps its
 * texels. More than 96 distinct glyphs in one frame: the rest draw nothing (glyph_pool dropped).
 * The caller draws the quad: pvr_prim(header) then its vertices, any size (the 16 x 16 cell
 * scales). The glue is the Dreamcast build's; ja_pair_advance and ja_glyph_id are plain. */
#ifndef DCE_JA_GLYPHS_H
#define DCE_JA_GLYPHS_H

#include <stddef.h>
#include <stdint.h>

#define JG_CELL 16u
#define JG_BYTES 128u
#define JG_BASE_ROW 13   /* the baseline row inside the 16 x 16 cell (tools/assets/convert_fonts.py JG_BASE) */
typedef struct { uint16_t id; uint8_t adv; int8_t ox, oy; uint8_t w, h, pad; } jg_entry_t;   /* the DCJG row, 8 B; the bitmaps follow the rows, 128 B each, 16 x 16 at 4 bpp, packed 2 */

unsigned ja_glyph_id(unsigned char lead, unsigned char trail);   /* the glyph index of a two byte character: 0x80 | id >> 7, 0x80 | id & 0x7F */
int ja_is_pair(const char *p);                                    /* 1: p starts a ja character (both bytes >= 0x80) */

#ifdef _arch_dreamcast
/* Read the level's glyph file (path) and take the VRAM: NULL when ready, else why not (one log line by the caller). Keeps ram_floor free after the file and vram_reserve
 * after the pool. Already open: NULL. */
const char *ja_glyphs_open(const char *path, size_t ram_floor, uint32_t vram_reserve);
void ja_glyphs_close(void);          /* after render_drain: the pool's VRAM goes, the file's RAM too */
/* Once per frame, after pvr_scene_begin, before the first ja draw: the pool's line advances and
   the changed slots start their copy (no-op when closed). */
void ja_glyphs_frame(void);
int ja_glyphs_ready(void);
size_t ja_glyphs_ram(void);          /* bytes held (the file) */
unsigned ja_pair_advance(unsigned char lead, unsigned char trail);   /* the advance of a ja character at 16 px (16, 8 for a half width one) */
/* The glyph's row and its slot's pvr_poly_hdr_t; NULL: unknown, dropped or still copying. */
const jg_entry_t *ja_glyph_use(unsigned id, const void **header);
#else
#define ja_glyphs_frame() ((void)0)   /* host build: no pool, the frame hooks compile away */
#endif

#endif

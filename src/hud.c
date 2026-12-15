#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hud.h"
#include "lang.h"   /* D2: LH, the level tables (H, T, B) */
#include "hud_game.h"
#include "font.h"
#include "ja_glyphs.h"   /* F-LANG-JA: the level's ja glyph pool */
#include "dce_mem.h"
#include "twiddle4.h"
#include "vram_copy.h"
/* Glyph atlases rendered from Halo's own large and small UI fonts: 16x20 cells, 16 per row, ASCII 32..126. */
#define CELL_W 16
#define CELL_H 20
#define CELL_PAD 1       /* pen offset inside a cell so left-bearing ink is not clipped */
#define HUD_CELL_NTILDE 95   /* the cell after the last ASCII glyph (126 - 32 = 94): the one spare cell of the 16 x 6 atlas holds the n-tilde */
#define CELL_BASE 14     /* baseline row inside a cell */
#define ATLAS_W 256
#define ATLAS_H 128
#define SIZE_BOOST 1.5f  /* callers' scale 1 was a 24px BIOS cell; Halo's glyphs are ~13px tall */
#define ARGB4444_ALPHA_SHIFT 12   /* a font tile texel's alpha nibble: the palette index */
#define ATLAS_COPY_ALIGN 32u   /* the PVR DMA's source alignment */
#define ATLAS_BYTES (ATLAS_W*ATLAS_H/2)   /* H1 (Lead 2026-11-13): 4 bit palette texels, 16 KB an atlas (was ARGB4444, 64 KB): VRAM -96 KB for the two */
/* O3 (Lead 2026-11-13: VRAM +32 KB for the two, PT-BR and RU only; Gouache the look): the language atlas. 256 x 256, 16 x 21 cells (192), the baseline at
 * 17 (Halo's LARGE Latin-1 capitals reach 17 px above it, descenders 4): ASCII, then PT-BR Halo's Latin-1 0xA0-0xFF, RU Exo 2's Cyrillic (hud_fonts_ru.pak).
 * English keeps the 256 x 128 atlas, byte for byte. */
#define LANG_ATLAS_H 256
#define LANG_CELL_H 21
#define LANG_CELL_BASE 17
#define CELLS 192
#define HUD_NO_CELL 0xffu
#define HUD_LANG_VRAM_RESERVE (96u*1024u)   /* = level.c XFAR_VRAM_RESERVE: the level's lazy uploads keep their room */
#define HUD_LANG_RAM (64u*1024u)            /* the 32 KB build buffer and the RU letters pak (about 15 KB) on top of the 2,048 KB floor */
/* HUD_PAL_BANK: 4 bit bank 29, entries 464..479: free in a level (8 bit bank 0 and 3 the torch normal maps' palettes, level.c torch_c_list; sun ramp 8 bit bank 2) and in a scene (banks 31, 61, 63,
 * 8 bit 2, 3); the pause DOSSIER keeps bank 30 (its entry 0 is white, ours black: the old atlas's empty texel). Banks 16..31 are
 * 8 bit bank 1: no 8 bit palette may take bank 1 (sun_glow.h, menu_sink_hud.c keep the same rule) */
#define HUD_PAL_BANK 29
typedef struct {
    pvr_ptr_t atlas;
    pvr_poly_hdr_t header;
    uint8_t advance[CELLS];
    uint16_t atlas_h;
    uint8_t cell_h;
    uint8_t base;
    float v_per_row;   /* 1 / atlas_h: a power of two, so v comes out exact */
} text_atlas_t;
_Static_assert(!(ATLAS_H & (ATLAS_H - 1)) && !(LANG_ATLAS_H & (LANG_ATLAS_H - 1)),
               "v_per_row is exact only for a power-of-two atlas height");
_Static_assert(!(ATLAS_W & (ATLAS_W - 1)), "u is exact only for a power-of-two atlas width");
static text_atlas_t fonts[2];
static uint8_t cell_of[256];   /* a byte's cell; HUD_NO_CELL draws as '?' */
static uint8_t wide_of[32];    /* a byte whose glyph takes two cells side by side (RU: a Cyrillic letter wider than a cell), one bit a byte */
static uint8_t hud_lang;       /* LANG_EN: Halo's ASCII + n tilde; LANG_PT_BR / LANG_RU: the language atlas */
static float aspect=1;
static unsigned text_calls,text_chars;   /* MSGDIAG: hud_text / hud_small_text calls and glyph quads drawn since boot (hud_text_counts) */
static uint32_t pal_format=~0u;   /* the PVR_PALETTE_CFG format bank 29 was written in; ~0 none */
float hud_scale=1.0f,hud_scale_x=1.0f,hud_off=0.0f,hud_lift=0.0f;
void hud_set_aspect(float squeeze) { aspect=squeeze;hud_game_set_aspect(squeeze); }
float hud_get_aspect(void) { return aspect; }
/* The ARGB4444 texels the atlas held before H1 are 0x0000 (empty) or white with alpha n (n << 12 | 0x0fff): index n, entry n those exact values (tests/test_hud_pal4.py
 * decodes both fonts). The entry format is one PVR register shared with the sun ramp (ARGB8888, level.c) and the scenes (ARGB4444, scene.c), and HUD text draws in
 * both: every text call compares it and rewrites the 16 entries on a change. 8888 entry n is 4444 n << 12 | 0x0fff widened the way the PVR widens a 4444 texel. */
static void pal_sync(void) {
    uint32_t format=PVR_GET(PVR_PALETTE_CFG)&3u;
    if(format!=PVR_PAL_ARGB8888 && format!=PVR_PAL_ARGB4444) { pvr_set_pal_format(PVR_PAL_ARGB4444);format=PVR_PAL_ARGB4444; }   /* none set yet: as the DOSSIER */
    if(format==pal_format) return;
    pal_format=format;
    for(unsigned n=0;n<16;n++) pvr_set_pal_entry(HUD_PAL_BANK*16+n,!n?0u:format==PVR_PAL_ARGB8888?(n*17u)<<24|0x00ffffffu:n<<12|0x0fffu);
}
/* O3: the cells of hud_lang's atlas. ASCII 32..126 in cells 0..94 always; English then the n tilde (HUD_CELL_NTILDE, #49: the Pinata achievement's toast);
 * PT-BR Halo's Latin-1 0xA0-0xFF (its fonts hold all of it); RU the bytes hud_fonts_ru.pak holds (Cyrillic, IO io, the angle quotes, the em dash). */
static font_id_t glyph_font(int small,unsigned c) { return (hud_lang==LANG_RU || hud_lang==LANG_EL) && c>=0x80 ? (small?FONT_HUD_RU_SMALL:FONT_HUD_RU_LARGE) : small?FONT_SMALL:FONT_LARGE; }
static unsigned cell_span(unsigned c) { return 1u+(wide_of[c>>3]>>(c&7)&1u); }
static void hud_layout(void) {
    unsigned n=0;
    dce_memset(cell_of,HUD_NO_CELL,sizeof(cell_of));
    dce_memset(wide_of,0,sizeof(wide_of));
    for(unsigned c=32;c<127;c++) cell_of[c]=(uint8_t)n++;
    if(hud_lang==LANG_EN) { cell_of[0xF1]=HUD_CELL_NTILDE;return; }
    for(unsigned c=(hud_lang==LANG_RU || hud_lang==LANG_EL)?0x80:0xA0;c<256;c++) {
        const font_glyph_t *g=(hud_lang==LANG_RU || hud_lang==LANG_EL) ? font_glyph(FONT_HUD_RU_LARGE,(unsigned char)c,NULL,NULL) : NULL;
        if((hud_lang==LANG_RU || hud_lang==LANG_EL) && !g) continue;
        const unsigned span=g && CELL_PAD-g->origin_x+g->w>CELL_W ? 2u : 1u;   /* the LARGE ink from the cell's pen: past the cell, two cells */
        if(span==2 && n%16==15) n++;   /* both in one row */
        if(n+span>CELLS) break;
        cell_of[c]=(uint8_t)n;
        if(span==2) wide_of[c>>3]|=(uint8_t)(1u<<(c&7));
        n+=span;
    }
}
/* One glyph tile into the cleared, twiddled atlas (twiddle4.h): the alpha nibble of each
   ARGB4444 texel is its palette index (white, or 0x0000 empty). */
static void atlas_put_tile(uint8_t *pixels, const uint16_t *tile, unsigned tw, unsigned cell_h,
                           unsigned x0, unsigned y0, unsigned atlas_h) {
    for (unsigned row = 0; row < cell_h; row++) {
        for (unsigned col = 0; col < tw; col++) {
            const unsigned n = tile[row * tw + col] >> ARGB4444_ALPHA_SHIFT;
            if (n)
                twiddle4_put(pixels, x0 + col, y0 + row, atlas_h, n);
        }
    }
}
/* The atlas's texels copied by PVR DMA into a new VRAM block, and its header made.
   -1: no block, or the copy did not finish (the block is freed, out->atlas is NULL). */
static int atlas_upload(text_atlas_t *out, const uint8_t *pixels, unsigned bytes) {
    pvr_ptr_t atlas = pvr_mem_malloc(bytes);
    out->atlas = atlas;
    if (!atlas)
        return -1;
    const int copied = vram_copy(atlas, pixels, bytes);
    if (copied != VRAM_COPY_DONE) {
        printf("HUD: font atlas copy to VRAM failed (%d)\n", copied);
        pvr_mem_free(atlas);
        out->atlas = NULL;
        return -1;
    }
    pvr_poly_cxt_t ctx;
    const uint32_t format = PVR_TXRFMT_PAL4BPP | PVR_TXRFMT_4BPP_PAL(HUD_PAL_BANK)
                            | PVR_TXRFMT_TWIDDLED;
    pvr_poly_cxt_txr(&ctx, PVR_LIST_TR_POLY, format, ATLAS_W, out->atlas_h, atlas,
                     PVR_FILTER_BILINEAR);
    ctx.gen.culling = PVR_CULLING_NONE;
    ctx.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    ctx.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&out->header, &ctx);
    return 0;
}
static int make_atlas(text_atlas_t *out,int small) {
    if(!font_ready()) return -1;
    const unsigned atlas_h=hud_lang?LANG_ATLAS_H:ATLAS_H,cell_h=hud_lang?LANG_CELL_H:CELL_H,base=hud_lang?LANG_CELL_BASE:CELL_BASE,bytes=ATLAS_W*atlas_h/2;
    uint8_t *pixels = memalign(ATLAS_COPY_ALIGN, bytes);   /* twiddled texels (twiddle4.h) */
    if (!pixels)
        return -1;
    twiddle4_clear(pixels, bytes);
    out->atlas_h=(uint16_t)atlas_h;out->cell_h=(uint8_t)cell_h;out->base=(uint8_t)base;
    out->v_per_row = 1.0f / atlas_h;
    for(unsigned c=0;c<256;c++) {
        const unsigned cell=cell_of[c];
        if(cell==HUD_NO_CELL) continue;
        const font_id_t font=glyph_font(small,c);
        const unsigned tw=CELL_W*cell_span(c);
        uint16_t tile[2*CELL_W*LANG_CELL_H]={0};
        char text[2]={(char)c,0};
        font_draw(font,FONT_ARGB4444,tile,tw,tw,cell_h,CELL_PAD,base-font_ascent(font),0xffff,text);
        const font_glyph_t *g=font_glyph(font,(unsigned char)c,NULL,NULL);
        out->advance[cell]=g?g->advance:0;
        const unsigned x0=(cell%16)*CELL_W,y0=(cell/16)*cell_h;
        atlas_put_tile(pixels, tile, tw, cell_h, x0, y0, atlas_h);
    }
    const int made = atlas_upload(out, pixels, bytes);
    vram_free(pixels);
    return made;
}
/* O3: the language atlas pair; 1 made, 0 refused (one line; the caller makes the English pair: never half a font). Lead's conditions: the VRAM check before,
 * the 2,048 KB heap floor for the build buffer, the VRAM LEDGER row. */
static int hud_lang_atlases(int lang) {
    const char *why=NULL,*name=lang==LANG_RU?"RU":lang==LANG_EL?"EL":lang==LANG_FR?"FR":lang==LANG_IT?"IT":lang==LANG_DE?"DE":"PT-BR";
    const size_t bytes=ATLAS_W*LANG_ATLAS_H/2;
    if(pvr_mem_available()<2*bytes+HUD_LANG_VRAM_RESERVE) why="VRAM short";
    else if(lang_free_ram()<HUD_LANG_RAM+LANG_RAM_FLOOR) why="RAM short";
    else if(lang==LANG_RU && font_hud_ru_load("/cd/hud_fonts_ru.pak")) why="no hud_fonts_ru.pak";
    else if(lang==LANG_EL && font_hud_ru_load("/cd/hud_fonts_el.pak")) why="no hud_fonts_el.pak";
    if(!why) {
        hud_lang=(uint8_t)lang;
        hud_layout();
        for(int i=0;i<2 && !why;i++) if(make_atlas(&fonts[i],i)<0) why="atlas not made";
        font_hud_ru_free();
    }
    if(why) {
        for(int i=0;i<2;i++) { if(fonts[i].atlas) pvr_mem_free(fonts[i].atlas); fonts[i].atlas=NULL; }
        hud_lang=LANG_EN;
        printf("HUD: %s letters not made (%s, VRAM %lu KB free, RAM %lu KB free): English text this level\n",name,why,(unsigned long)(pvr_mem_available()/1024),(unsigned long)(lang_free_ram()/1024));
        return 0;
    }
    printf("VRAM LEDGER: hud language atlas %s %lu KB (English %lu KB), %lu KB free\n",name,(unsigned long)(2*bytes/1024),(unsigned long)(2*ATLAS_BYTES/1024),(unsigned long)(pvr_mem_available()/1024));
    return 1;
}
int hud_init(void) {
    const int lang=lang_get(),on=lang!=LANG_EN && lang!=LANG_JA && lang_included(lang) && hud_lang_atlases(lang);   /* F-LANG-JA: the English atlases (ASCII) and the ja pool: no extra atlas */
    if(!on) {
        hud_lang=LANG_EN;
        hud_layout();
        for (int i=0;i<2;i++) {
            if(make_atlas(&fonts[i],i)<0) {   /* MSGDIAG: level.c ignores this result, and with no atlas every hud_text / hud_small_text draws nothing */
                printf("HUD: font atlas %d NOT made (font %s, VRAM %lu KB free): no HUD text this level\n",i,font_ready()?"loaded":"NOT loaded",(unsigned long)(pvr_mem_available()/1024));
                hud_shutdown();return -1;
            }
        }
    }
    lang_hud_glyphs(on);   /* O3: the level's tables are read only when the atlas draws their letters (lang.c lang_level_open) */
    pal_sync();
    return 0;
}
#if SERIAL_VERBOSE
uintptr_t hud_font_atlas(int i, uint32_t *bytes) { *bytes=ATLAS_W*fonts[i].atlas_h/2;return (uintptr_t)fonts[i].atlas; }   /* #263 VRAM CHECK: an owner to test */
#endif
void hud_shutdown(void) {
    hud_game_release();
    for(int i=0;i<2;i++) { if(fonts[i].atlas) pvr_mem_free(fonts[i].atlas); fonts[i].atlas=NULL; }
    lang_hud_glyphs(0);
    pal_format=~0u;   /* the next hud_init writes the entries again */
}
/* O3 (Gouache 2026-11-13): RU 1 px between a Cyrillic letter and Halo's punctuation after it (Exo's right side meets Halo's colon); English and PT-BR never */
static int ru_gap(unsigned prev,unsigned c) { return hud_lang==LANG_RU && (prev>=0xC0 || prev==0xA8 || prev==0xB8) && (c==':' || c==';' || c=='!' || c=='?' || c==','); }
static unsigned cell_at(unsigned c) { return cell_of[c]!=HUD_NO_CELL ? cell_of[c] : cell_of['?']; }
/* #159: a hidden menu chevron (font.h FONT_GHOST_*) measures as '<' / '>' and draws nothing */
static unsigned ghost_char(unsigned c) { return c==(unsigned char)FONT_GHOST_LT?'<':c==(unsigned char)FONT_GHOST_GT?'>':c; }
/* F-LANG-JA (#418): a ja character is a 16 x 16 cell of the level's glyph pool (ja_glyphs.c), drawn at 1.0 k (the large font, k = scale * SIZE_BOOST) or 0.75 k (the small
 * font: 12 px at scale 1, the smallest a kanji reads); the same store-queue quad as an atlas cell, one pvr_prim of the slot's header before it. */
static float ja_unit(int small,float k) { return (small?0.75f:1.0f)*k; }
static void ja_quad(float x,float y,float unit,const jg_entry_t *e,const void *header,uint32_t color,float k) {
    pvr_prim(header,sizeof(pvr_poly_hdr_t));
    const float gx=x+e->ox*unit,gy=y+CELL_BASE*k-JG_BASE_ROW*unit;   /* the cell's baseline row on the English baseline */
    const float draw_x=320+(gx-320)*aspect,w=JG_CELL*unit*aspect*hud_scale_x,h=JG_CELL*unit*hud_scale;
    const float sx=draw_x*hud_scale_x+hud_off,sy=gy*hud_scale,sx2=sx+w,sy2=sy+h;
    pvr_vertex_t *d=pvr_dr_target();
    d->flags=PVR_CMD_VERTEX;d->x=sx;d->y=sy;d->z=2000.0f+hud_lift;d->u=0.0f;d->v=0.0f;d->argb=color;d->oargb=0;
    pvr_dr_commit(d);
    d=pvr_dr_target();
    d->flags=PVR_CMD_VERTEX;d->x=sx2;d->y=sy;d->z=2000.0f+hud_lift;d->u=1.0f;d->v=0.0f;d->argb=color;d->oargb=0;
    pvr_dr_commit(d);
    d=pvr_dr_target();
    d->flags=PVR_CMD_VERTEX;d->x=sx;d->y=sy2;d->z=2000.0f+hud_lift;d->u=0.0f;d->v=1.0f;d->argb=color;d->oargb=0;
    pvr_dr_commit(d);
    d=pvr_dr_target();
    d->flags=PVR_CMD_VERTEX_EOL;d->x=sx2;d->y=sy2;d->z=2000.0f+hud_lift;d->u=1.0f;d->v=1.0f;d->argb=color;d->oargb=0;
    pvr_dr_commit(d);
}
static void text_draw(int small,float x,float y,const char *text,float scale,unsigned max_columns,uint32_t color) {
    const text_atlas_t *font=&fonts[small];
    if(!font->atlas || !text || !max_columns) return;
    text=LH(text);   /* D2: the level's language (English: the hook is NULL, the text itself) */
    float k=scale*(small?1.0f:SIZE_BOOST),left=x; unsigned column=0,prev=0;
    pal_sync();   /* one register read; the 16 entries only after a format change */
    pvr_prim(&font->header,sizeof(font->header));
    text_calls++;
    int ja_header=0;   /* a ja glyph's slot header is the current one: the atlas header is sent again before the next ASCII letter */
    for(;*text && y<480;text++) {
        unsigned c=(unsigned char)*text;
        if(c=='\n' || column==max_columns) { x=left;y+=font_line_height(small?FONT_SMALL:FONT_LARGE)*k;column=0;if(c=='\n') continue; }
        if(ja_glyphs_ready() && ja_is_pair(text)) {   /* F-LANG-JA: one two byte character */
            const float unit=ja_unit(small,k);
            const void *header;
            const jg_entry_t *e=ja_glyph_use(ja_glyph_id((unsigned char)text[0],(unsigned char)text[1]),&header);
            if(e) { ja_quad(x,y,unit,e,header,color,k);ja_header=1; }
            x+=ja_pair_advance((unsigned char)text[0],(unsigned char)text[1])*unit;column++;text_chars++;text++;prev=0;
            continue;
        }
        if(ja_header) { pvr_prim(&font->header,sizeof(font->header));ja_header=0; }
        if(ghost_char(c)!=c) { x+=font->advance[ghost_char(c)-32]*k;column++;continue; }
        const unsigned cell=cell_at(c),cw=CELL_W*cell_span(c);   /* O3: the atlas's cell (English: ASCII c - 32, the n tilde 95, any other byte '?'), one cell wide but a wide RU letter */
        if(ru_gap(prev,c)) x+=k;
        prev=c;
        /* Sample inside glyph cell; bilinear filtering must not bleed neighbours. */
        float u=((cell%16)*CELL_W+.5f)/ATLAS_W;
        float vv=((cell/16)*font->cell_h+.5f)*font->v_per_row;
        float du=(cw-1)*(1.0f/ATLAS_W);
        float dv=(font->cell_h-1)*font->v_per_row;
        /* PVR sorts translucent geometry by reciprocal depth. Overlay rects use
         * z=1000, so labels must sort nearer or opaque letterbox bars hide them. */
        float draw_x=320+(x-CELL_PAD*k-320)*aspect;
        float w=cw*k*aspect,h=font->cell_h*k;
        float sx=draw_x*hud_scale_x+hud_off,sy=(y-(float)(font->base-CELL_BASE)*k)*hud_scale;w*=hud_scale_x;h*=hud_scale;   /* O3: the language cell's baseline sits where English's does */
        /* PERF #7 (Networking's report 2026-11-06): the four vertices straight into the store queues (pvr_dr_target / pvr_dr_commit, as hud_game.c quad_verts), not a pvr_prim of a zeroed
         * struct each. All eight words of every vertex are written, oargb 0 as the zeroed struct had it; the values are the ones the struct held at each call (tests/test_hud_text_dr.py compares the streams). */
        const float sx2=sx+w,sy2=sy+h,u2=u+du,v2=vv+dv;
        pvr_vertex_t *d=pvr_dr_target();
        d->flags=PVR_CMD_VERTEX;d->x=sx;d->y=sy;d->z=2000.0f+hud_lift;d->u=u;d->v=vv;d->argb=color;d->oargb=0;
        pvr_dr_commit(d);
        d=pvr_dr_target();
        d->flags=PVR_CMD_VERTEX;d->x=sx2;d->y=sy;d->z=2000.0f+hud_lift;d->u=u2;d->v=vv;d->argb=color;d->oargb=0;
        pvr_dr_commit(d);
        d=pvr_dr_target();
        d->flags=PVR_CMD_VERTEX;d->x=sx;d->y=sy2;d->z=2000.0f+hud_lift;d->u=u;d->v=v2;d->argb=color;d->oargb=0;
        pvr_dr_commit(d);
        d=pvr_dr_target();
        d->flags=PVR_CMD_VERTEX_EOL;d->x=sx2;d->y=sy2;d->z=2000.0f+hud_lift;d->u=u2;d->v=v2;d->argb=color;d->oargb=0;
        pvr_dr_commit(d);
        x+=font->advance[cell]*k;column++;text_chars++;
    }
}

void hud_text_counts(unsigned *calls,unsigned *chars) { *calls=text_calls;*chars=text_chars; }
int hud_large_glyph(unsigned c,hud_glyph_t *g) {
    const text_atlas_t *f=&fonts[0];
    if(!f->atlas || c<33 || c>126) return 0;
    const unsigned cell=cell_of[c];
    g->u0=((cell%16)*CELL_W+.5f)/ATLAS_W;
    g->v0=((cell/16)*f->cell_h+.5f)*f->v_per_row;
    g->u1=g->u0+(CELL_W-1)*(1.0f/ATLAS_W);
    g->v1=g->v0+(f->cell_h-1)*f->v_per_row;
    g->dx=-(float)CELL_PAD;g->dy=-(float)f->base;g->w=CELL_W;g->h=f->cell_h;
    return 1;
}
unsigned hud_large_advance(unsigned c) { return c>=32 && c<=126 ? fonts[0].advance[cell_of[c]] : 0; }
const void *hud_large_header(void) {
    if(!fonts[0].atlas) return NULL;
    pal_sync();
    return &fonts[0].header;
}
int hud_text_ready(void) { return fonts[0].atlas && fonts[1].atlas; }
void hud_text(float x,float y,const char *text,float scale,unsigned max_columns,uint32_t color) {
    text_draw(0,x,y,text,scale,max_columns,color);
}
void hud_small_text_scaled(float x,float y,const char *text,float scale,uint32_t color) {
    text_draw(1,x,y,text,scale,100,color);
}
void hud_small_text(float x,float y,const char *text,uint32_t color) {
    text_draw(1,x,y,text,1.0f,100,color);
}

float hud_text_width(const char *text,float scale) {
    const text_atlas_t *font=&fonts[0];
    float k=scale*SIZE_BOOST,w=0;
    if(!text || !font->atlas) return 0;
    text=LH(text);   /* the width of what text_draw draws */
    for(unsigned prev=0;*text;text++) {
        if(ja_glyphs_ready() && ja_is_pair(text)) { w+=ja_pair_advance((unsigned char)text[0],(unsigned char)text[1])*ja_unit(0,k);text++;prev=0;continue; }   /* F-LANG-JA */
        const unsigned c=ghost_char((unsigned char)*text);
        w+=(font->advance[cell_at(c)]+ru_gap(prev,c))*k;   /* O3: the language's cells; English as before (ASCII, any other byte '?') */
        prev=c;
    }
    return w;
}
/* The small font's width of a line at scale 1 (hud_small_text), in layout px: the perf overlay right aligns its numbers with it. */
float hud_small_text_width(const char *text) {
    const text_atlas_t *font=&fonts[1];
    float w=0;
    if(!text || !font->atlas) return 0;
    text=LH(text);
    for(unsigned prev=0;*text;text++) {
        if(ja_glyphs_ready() && ja_is_pair(text)) { w+=ja_pair_advance((unsigned char)text[0],(unsigned char)text[1])*ja_unit(1,1.0f);text++;prev=0;continue; }   /* F-LANG-JA */
        const unsigned c=ghost_char((unsigned char)*text);
        w+=font->advance[cell_at(c)]+ru_gap(prev,c);
        prev=c;
    }
    return w;
}
float hud_text_height(float scale) { return font_line_height(FONT_LARGE)*scale*SIZE_BOOST; }

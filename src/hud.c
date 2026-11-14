#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hud.h"
#include "lang.h"   /* D2: LH, the level tables (H, T, B) */
#include "hud_game.h"
#include "font.h"
/* Glyph atlases rendered from Halo's own large and small UI fonts: 16x20 cells, 16 per row, ASCII 32..126. */
#define CELL_W 16
#define CELL_H 20
#define CELL_PAD 1       /* pen offset inside a cell so left-bearing ink is not clipped */
#define HUD_CELL_NTILDE 95   /* the cell after the last ASCII glyph (126 - 32 = 94): the one spare cell of the 16 x 6 atlas holds the n-tilde */
#define CELL_BASE 14     /* baseline row inside a cell */
#define ATLAS_W 256
#define ATLAS_H 128
#define SIZE_BOOST 1.5f  /* callers' scale 1 was a 24px BIOS cell; Halo's glyphs are ~13px tall */
#define ATLAS_BYTES (ATLAS_W*ATLAS_H/2)   /* H1 (Lead 2026-11-13): 4 bit palette texels, 16 KB an atlas (was ARGB4444, 64 KB): VRAM -96 KB for the two */
/* HUD_PAL_BANK: 4 bit bank 29, entries 464..479: free in a level (a10 planet 8 bit bank 0, sun ramp 8 bit bank 2) and in a scene (banks 31, 61, 63,
 * 8 bit 2, 3); the pause DOSSIER keeps bank 30 (its entry 0 is white, ours black: the old atlas's empty texel). Banks 16..31 are
 * 8 bit bank 1: no 8 bit palette may take bank 1 (sun_glow.h, menu_sink_hud.c keep the same rule) */
#define HUD_PAL_BANK 29
typedef struct { pvr_ptr_t atlas; pvr_poly_hdr_t header; uint8_t advance[95]; } text_atlas_t;
static text_atlas_t fonts[2];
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
static int make_atlas(text_atlas_t *out,font_id_t font) {
    if(!font_ready()) return -1;
    uint8_t *pixels=memalign(32,ATLAS_BYTES);   /* linear, two texels a byte, the even x in the low nibble (pvr_txr_load_ex PVR_TXRLOAD_4BPP) */
    if(!pixels) return -1;
    memset(pixels,0,ATLAS_BYTES);
    for(unsigned k=32;k<128;k++) {   /* ASCII, then one more cell: n-tilde (HUD_CELL_NTILDE, #49: the Pinata achievement's toast) */
        const unsigned c=k==127?0xF1u:k,cell=k==127?HUD_CELL_NTILDE:k-32;
        uint16_t tile[CELL_W*CELL_H]={0};
        char text[2]={(char)c,0};
        font_draw(font,FONT_ARGB4444,tile,CELL_W,CELL_W,CELL_H,CELL_PAD,CELL_BASE-font_ascent(font),0xffff,text);
        const font_glyph_t *g=font_glyph(font,(unsigned char)c,NULL,NULL);
        out->advance[cell]=g?g->advance:0;
        const unsigned x0=(cell%16)*CELL_W,y0=(cell/16)*CELL_H;
        for(unsigned row=0;row<CELL_H;row++) for(unsigned col=0;col<CELL_W;col++) {
            const unsigned i=(y0+row)*ATLAS_W+x0+col,n=tile[row*CELL_W+col]>>12;   /* the alpha nibble is the index (white, or 0x0000 empty) */
            pixels[i>>1]|=(uint8_t)(i&1?n<<4:n);
        }
    }
    pvr_ptr_t atlas=out->atlas=pvr_mem_malloc(ATLAS_BYTES);
    if(atlas) {
        pvr_txr_load_ex(pixels,atlas,ATLAS_W,ATLAS_H,PVR_TXRLOAD_4BPP);   /* KOS twiddles the 4 bit texels (a palette texture must be twiddled) */
        pvr_poly_cxt_t ctx;
        pvr_poly_cxt_txr(&ctx,PVR_LIST_TR_POLY,PVR_TXRFMT_PAL4BPP|PVR_TXRFMT_4BPP_PAL(HUD_PAL_BANK)|PVR_TXRFMT_TWIDDLED,ATLAS_W,ATLAS_H,atlas,PVR_FILTER_BILINEAR);
        ctx.gen.culling=PVR_CULLING_NONE;
        ctx.depth.comparison=PVR_DEPTHCMP_ALWAYS;
        ctx.depth.write=PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&out->header,&ctx);
    }
    free(pixels);
    return atlas?0:-1;
}
int hud_init(void) {
    for (int i=0;i<2;i++) {
        if(make_atlas(&fonts[i],i?FONT_SMALL:FONT_LARGE)<0) {   /* MSGDIAG: level.c ignores this result, and with no atlas every hud_text / hud_small_text draws nothing */
            printf("HUD: font atlas %d NOT made (font %s, VRAM %lu KB free): no HUD text this level\n",i,font_ready()?"loaded":"NOT loaded",(unsigned long)(pvr_mem_available()/1024));
            hud_shutdown();return -1;
        }
    }
    pal_sync();
    return 0;
}
#if SERIAL_VERBOSE
uintptr_t hud_font_atlas(int i, uint32_t *bytes) { *bytes=ATLAS_BYTES;return (uintptr_t)fonts[i].atlas; }   /* #263 VRAM CHECK: an owner to test */
#endif
void hud_shutdown(void) {
    hud_game_release();
    for(int i=0;i<2;i++) { if(fonts[i].atlas) pvr_mem_free(fonts[i].atlas); fonts[i].atlas=NULL; }
    pal_format=~0u;   /* the next hud_init writes the entries again */
}
/* #159: a hidden menu chevron (font.h FONT_GHOST_*) measures as '<' / '>' and draws nothing */
static unsigned ghost_char(unsigned c) { return c==(unsigned char)FONT_GHOST_LT?'<':c==(unsigned char)FONT_GHOST_GT?'>':c; }
static void text_draw(int small,float x,float y,const char *text,float scale,unsigned max_columns,uint32_t color) {
    const text_atlas_t *font=&fonts[small];
    if(!font->atlas || !text || !max_columns) return;
    text=LH(text);   /* D2: the level's language (English: the hook is NULL, the text itself) */
    float k=scale*(small?1.0f:SIZE_BOOST),left=x; unsigned column=0;
    pal_sync();   /* one register read; the 16 entries only after a format change */
    pvr_prim(&font->header,sizeof(font->header));
    text_calls++;
    for(;*text && y<480;text++) {
        unsigned c=(unsigned char)*text;
        if(c=='\n' || column==max_columns) { x=left;y+=font_line_height(small?FONT_SMALL:FONT_LARGE)*k;column=0;if(c=='\n') continue; }
        if(ghost_char(c)!=c) { x+=font->advance[ghost_char(c)-32]*k;column++;continue; }
        unsigned cell;
        if(c==0xF1) cell=HUD_CELL_NTILDE;
        else { if(c<32 || c>126) c='?'; cell=c-32; }
        /* Sample inside glyph cell; bilinear filtering must not bleed neighbours. */
        float u=((cell%16)*CELL_W+.5f)/ATLAS_W,vv=((cell/16)*CELL_H+.5f)/ATLAS_H;
        float du=(CELL_W-1)/(float)ATLAS_W,dv=(CELL_H-1)/(float)ATLAS_H;
        /* PVR sorts translucent geometry by reciprocal depth. Overlay rects use
         * z=1000, so labels must sort nearer or opaque letterbox bars hide them. */
        float draw_x=320+(x-CELL_PAD*k-320)*aspect;
        float w=CELL_W*k*aspect,h=CELL_H*k;
        float sx=draw_x*hud_scale_x+hud_off,sy=y*hud_scale;w*=hud_scale_x;h*=hud_scale;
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
    if(!fonts[0].atlas || c<33 || c>126) return 0;
    const unsigned cell=c-32;
    g->u0=((cell%16)*CELL_W+.5f)/ATLAS_W;g->v0=((cell/16)*CELL_H+.5f)/ATLAS_H;
    g->u1=g->u0+(CELL_W-1)/(float)ATLAS_W;g->v1=g->v0+(CELL_H-1)/(float)ATLAS_H;
    g->dx=-(float)CELL_PAD;g->dy=-(float)CELL_BASE;g->w=CELL_W;g->h=CELL_H;
    return 1;
}
unsigned hud_large_advance(unsigned c) { return c>=32 && c<=126 ? fonts[0].advance[c-32] : 0; }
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
    for(;*text;text++) {
        unsigned c=ghost_char((unsigned char)*text);
        if(c<32 || c>126) c='?';
        w+=font->advance[c-32]*k;
    }
    return w;
}
/* The small font's width of a line at scale 1 (hud_small_text), in layout px: the perf overlay right aligns its numbers with it. */
float hud_small_text_width(const char *text) {
    const text_atlas_t *font=&fonts[1];
    float w=0;
    if(!text || !font->atlas) return 0;
    text=LH(text);
    for(;*text;text++) {
        unsigned c=ghost_char((unsigned char)*text);
        if(c<32 || c>126) c='?';
        w+=font->advance[c-32];
    }
    return w;
}
float hud_text_height(float scale) { return font_line_height(FONT_LARGE)*scale*SIZE_BOOST; }

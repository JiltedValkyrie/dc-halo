#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "loading.h"
#include "dce_mem.h"
#include "vram_copy.h"
#include "crash_screen.h"
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
#include "loading_service.h"
#else
#define loading_service(tick) do { if (tick) (tick)(); } while (0)
#endif
#include "assets.h"
#include "hud.h"
#include "font.h"
#include <sh4zam/shz_sh4zam.h>
#include "loading_fit.h"
#include "vmu.h"   /* F-VMU-LOADOUT: the Halo logo on every VMU while loading */
#include "map.h"            /* G7: the level's CE title */
#include "menu_widgets.h"   /* G7: the last menu page's theme (mw_wash_theme): its ink, header size and colours */
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */
static char current_stage[96], current_asset[128];
static char banner[96];   /* loading_set_banner: a note under the bar (the Alpha map warning, a dropped save) or a message's last line (B: BACK TO MENU) */
static void (*loading_tick)(void);
/* G7 (Gouache / Lead 2026-11-03): the screen's one line. title_level: the level being played (map_current's CE title, follows a map change); else title_text, NULL: LOADING */
static int title_level;
static const char *title_text;
void loading_title_level(void) { title_level=1; }
void loading_title(const char *text) { title_level=0; title_text=text; }
static const char *loading_title_now(void) {
    const map_info_t *mi=title_level ? map_info(map_current()) : NULL;
    return mi ? mi->title : title_text && title_text[0] ? title_text : "LOADING";
}
static uint16_t argb4444(uint32_t c) { return (uint16_t)((c>>28&15u)<<12|(c>>20&15u)<<8|(c>>12&15u)<<4|(c>>4&15u)); }

void loading_set_tick(void (*tick)(void)) { loading_tick=tick; asset_set_read_tick(tick); }   /* the tagindex read (assets.c) is one 200 KB read: it ticks too */

/* G7: a line of the sheet at its left x, top y, in its colour (ARGB4444) and size; too wide for max_w: squeezed to LOADING_MIN_PCT of pct, then the left end goes */
static void line(uint16_t *pixels, int rows, int x, unsigned y, const char *text, font_id_t font, uint16_t colour, int pct) {
    char clipped[97];
    if(!text) text="";
    size_t length=strlen(text);
    if(length>96) text+=length-96;
    snprintf(clipped,sizeof(clipped),"%s",text);
    if(font_ready()) {
        const char *shown=clipped;
        while(shown[1] && font_width_scaled(font,shown,pct*LOADING_MIN_PCT/100)>LOADING_SAFE_W) shown++;   /* too long even squeezed (a file path): the left end goes */
        pct=pct*loading_fit_pct(font_width_scaled(font,shown,pct))/100;
        font_draw_scaled(font,FONT_ARGB4444,pixels,512,512,rows,x,y,colour,shown,pct);   /* clipped to the sheet's own rows */
        return;
    }
    if(strlen(clipped)>42) dce_memmove(clipped,clipped+strlen(clipped)-42,43);
    if((int)y+24>rows) return;
    bfont_draw_str_ex(pixels+y*512+x,512,colour,0,16,false,clipped);
}

/* G7 (Gouache 2026-11-03): the screen is the last menu page's ink, flat: two untextured triangles, no texture, no RAM, no VRAM (the 2026-10-24 pulsing gradient's zero cost kept). */
static void backdrop_quad(float y,float h,float z,uint32_t top,uint32_t bottom) {
    pvr_vertex_t v={0};
    const float x0=shz_floorf(0*hud_scale_x+hud_off+0.5f),x1=shz_floorf(640*hud_scale_x+hud_off+0.5f),y0=shz_floorf(y*hud_scale+0.5f),y1=shz_floorf((y+h)*hud_scale+0.5f);
    v.flags=PVR_CMD_VERTEX;v.x=x0;v.y=y0;v.z=z;v.argb=top;pvr_prim(&v,sizeof(v));
    v.x=x1;pvr_prim(&v,sizeof(v));
    v.x=x0;v.y=y1;v.argb=bottom;pvr_prim(&v,sizeof(v));
    v.flags=PVR_CMD_VERTEX_EOL;v.x=x1;pvr_prim(&v,sizeof(v));
}

static void quad(float x,float y,float w,float h,float z,uint32_t color) {
    pvr_vertex_t v={0};
    /* Whole pixels: a fractional edge samples a texel row differently on each interlaced field of a real 480i display (the text and the bar shimmer). */
    x=shz_floorf(x*hud_scale_x+hud_off+0.5f);y=shz_floorf(y*hud_scale+0.5f);w=shz_floorf(w*hud_scale_x+0.5f);h=shz_floorf(h*hud_scale+0.5f);
    v.flags=PVR_CMD_VERTEX;v.x=x;v.y=y;v.z=z;v.argb=color;
    pvr_prim(&v,sizeof(v));
    v.x=x+w;v.u=1;pvr_prim(&v,sizeof(v));
    v.x=x;v.y=y+h;v.u=0;v.v=1;pvr_prim(&v,sizeof(v));
    v.flags=PVR_CMD_VERTEX_EOL;v.x=x+w;v.u=1;pvr_prim(&v,sizeof(v));
}

/* G7 geometry, menu pixels (menu_draw.c begin_tab): the title on the header line at the left margin (FEET FIRST 4 px in, base 59; DOSSIER base 60), the bar under it,
 * a message's lines under the bar. The sheet's top is LOADING_Y. */
#define MW_LIST_X 41
#define LOADING_Y 34   /* the title (31 px at 150 %) fits the 32 row sheet of the lowest VRAM step */
#define LOADING_HEAD_X(th) ((th)->rules ? 0 : 4)
#define LOADING_HEAD_BASE(th) ((th)->rules ? 60 : 59)
#define LOADING_BAR_Y 76
#define LOADING_NOTE_BASE 106

/* Overall bar: stage count + cumulative bytes, saturating toward full. */
static size_t overall_bytes;
static unsigned overall_steps;
static uint64_t last_call;

/* One loading session = calls less than 3 s apart. The screen's VRAM choice (text_rows) only ever steps DOWN inside a session: the pool shrinks as the level's
 * textures load, and a choice that flipped back and forth with the free VRAM was the jump the real console showed. */
static int text_rows=128;   /* text: texture rows 128 (4 lines), 64 (2 lines), 0 (none) */
static unsigned session_draws,session_skips,session_worst_ms;
#define LOADING_DRAW_MS 500   /* LOAD SPEED (F141): a loading screen at most this often (progress below) */
static unsigned long session_min_free_kb=~0ul;

static void session_end(void) {
    if(session_draws) printf("LOADING: %u screens (%u skipped, one per %u ms at most), worst %u ms, text %d rows, least VRAM free %lu KB\n",session_draws,session_skips,LOADING_DRAW_MS,
                             session_worst_ms,text_rows,session_min_free_kb==~0ul?0ul:session_min_free_kb);
    session_draws=session_skips=session_worst_ms=0;session_min_free_kb=~0ul;text_rows=128;
}

static float overall_fraction(size_t done,int known) {
    uint64_t now=timer_ms_gettime64();
    if(now-last_call>3000) { overall_bytes=0;overall_steps=0;session_end(); }
    last_call=now;
    float loaded=(float)overall_bytes+(float)overall_steps*65536.0f+(known?(float)done:0.0f);
    return loaded/(loaded+3.0f*1024*1024);
}

/* LOADTIME: time spent in progress() (the loading tick's stream refills and the screen), so the rows can tell disc time from screen time.
 * The split: tick (the stream refills), wait (pvr_wait_ready / pvr_wait_render_done, the vsync), draw (the rest of a drawn screen), drawn and skipped screens. */
static uint64_t screen_us, split_tick_us, split_wait_us, split_draw_us;
static unsigned split_drawn, split_skipped;
uint64_t loading_screen_us(void) { return screen_us; }
void loading_screen_split(loading_split_t *s) {
    s->tick_us=split_tick_us;s->wait_us=split_wait_us;s->draw_us=split_draw_us;s->drawn=split_drawn;s->skipped=split_skipped;
}

/* LOAD SPEED (F141, b15 a30_a -> a30_b: 41 of the 49 s were this screen, 1381 screens of two vsync-bound frames each): a screen at most every LOADING_DRAW_MS.
 * Every call still runs the tick (the streams) and the bar's bookkeeping; the next drawn screen shows the latest stage, asset and bar. loading_show_now draws at once:
 * a message nothing follows (the INSERT DISC prompt, a note read during a sleep). */
static uint64_t last_draw_ms;
static int force_draw, message;   /* message: this screen is loading_show_now's (its stage and asset lines show, G7) */
#if SERIAL_VERBOSE
static int crumb_on;   /* #436: the swap's step markers (level.c SWAP_CRUMB) are drawn on the hold screen; never in a release image */
void loading_set_crumb(int on) { crumb_on=on; }
#define CRUMB_ON crumb_on
#else
#define CRUMB_ON 0
#endif
static uint64_t wait_us_since(uint64_t t0) { const uint64_t us=timer_us_gettime64()-t0;split_wait_us+=us;return us; }

static void progress_draw(size_t done,size_t total,int known);

/* F121 (b14 a30: the later loading screens had no text: 'text sheet 128/64/32 rows did not fit (VRAM free 125/57/26 KB)' once the world textures filled the pool): the 32 row sheet
 * (the stage line, 32 KB of VRAM) is held from before the level's texture fill until just before its fit pass, so the screen keeps its text; nothing is held after the load. */
#define LOADING_HELD_ROWS 32
static pvr_ptr_t held_sheet;
void loading_hold_text_sheet(void) {
    if(!held_sheet) held_sheet=pvr_mem_malloc(512*LOADING_HELD_ROWS*2);
    if(!held_sheet) printf("LOADING: no VRAM to hold the text sheet (%lu KB free)\n",(unsigned long)(pvr_mem_available()/1024));
}
void loading_release_text_sheet(void) {
    if(!held_sheet) return;
    pvr_wait_ready();
    pvr_wait_render_done();   /* the last loading screen may still sample it (progress_draw waits the same way before its own free) */
    pvr_mem_free(held_sheet);
    held_sheet=NULL;
}
void loading_forget_text_sheet(void) { held_sheet=NULL; }
#if SERIAL_VERBOSE
uintptr_t loading_held_sheet(uint32_t *bytes) { *bytes=512*LOADING_HELD_ROWS*2;return (uintptr_t)held_sheet; }   /* #263 VRAM CHECK: an owner to test */
#endif
static void progress(size_t done,size_t total,int known) {
    const uint64_t t0=timer_us_gettime64();
    loading_service(loading_tick);
    const uint64_t t1=timer_us_gettime64();
    split_tick_us+=t1-t0;
    const uint64_t now_ms=t1/1000;
    if(force_draw || now_ms-last_draw_ms>=LOADING_DRAW_MS) {
        message=force_draw || CRUMB_ON;   /* #436: a crumb screen shows its stage and asset lines */
        force_draw=0;
        const uint64_t wait0=split_wait_us;
        progress_draw(done,total,known);
        last_draw_ms=timer_ms_gettime64();
        split_drawn++;
        split_draw_us+=timer_us_gettime64()-t1-(split_wait_us-wait0);
    } else {
        overall_fraction(done,known);   /* the session bookkeeping a drawn screen does (a 3 s gap ends a session) */
        split_skipped++;session_skips++;
    }
    screen_us+=timer_us_gettime64()-t0;
}

static int hold_fill_on;
static uint32_t hold_fill;
void loading_set_hold_fill(int on,uint32_t argb) {
    hold_fill_on=on;hold_fill=0xff000000u|((argb>>24) ? argb : 0u);
#if SERIAL_VERBOSE
    if(!on) crumb_on=0;
#endif
}

/* Says once on the serial line that the text sheet did not reach VRAM; that redraw shows
   the bar and backdrop without the text, and the next redraw tries again. */
static void text_copy_failed(int result) {
    static int said;
    if(said)
        return;
    said=1;
    printf("LOADING: text sheet did not copy to VRAM (%s)\n",
           result==VRAM_COPY_BUSY ? "PVR DMA busy" : "failed");
}

static void progress_draw(size_t done,size_t total,int known) {
    /* No persistent texture: level transitions destroy and recreate PVR. */
    uint64_t w0=timer_us_gettime64();
    pvr_wait_ready();
    wait_us_since(w0);
    if(hold_fill_on && !CRUMB_ON) {
        pvr_poly_cxt_t fill_ctx;
        pvr_poly_hdr_t fill_header;
        pvr_poly_cxt_col(&fill_ctx,PVR_LIST_OP_POLY);
        fill_ctx.gen.culling=PVR_CULLING_NONE;
        pvr_poly_compile(&fill_header,&fill_ctx);
        (void)overall_fraction(done,known);
        for(unsigned frame=0;frame<2;frame++) {
            pvr_wait_ready();
            pvr_scene_begin();
            pvr_list_begin(PVR_LIST_OP_POLY);
            pvr_prim(&fill_header,sizeof(fill_header));
            quad(0,0,768,480,3,hold_fill);
            pvr_list_finish();
            pvr_scene_finish();
        }
        pvr_wait_ready();
        pvr_wait_render_done();
        return;
    }
    const uint64_t t0=timer_ms_gettime64();
    const float fraction=overall_fraction(done,known);   /* before the choices below: it ends a session and resets them */
    const unsigned long free_kb=(unsigned long)(pvr_mem_available()/1024);
    if(free_kb<session_min_free_kb) session_min_free_kb=free_kb;
    /* The text sheet: the pool is what the level's textures leave, and a failed malloc used to drop the whole screen (the early return). A failure steps the choice down
     * for the rest of the session and says so on the serial line. */
    pvr_ptr_t texture=NULL;
    uint16_t *pixels=NULL;
    /* Both halves of the sheet must exist: the VRAM texture and the main RAM staging buffer the glyphs are drawn into (512 x rows x 2 B: 128 KB at 4 lines). A level that has
     * eaten the heap (a30_a failing on its render buffers with 11 KB free, 2026-10-25) left the staging memalign to fail and the text was blank with no line on the serial
     * log. A failure of either now steps the choice down 128 -> 64 -> 32 (the stage line only) -> 0 rows for the rest of the session and says so. */
    while(text_rows) {
        const size_t sheet=512*(unsigned)text_rows*2;
        texture=text_rows==LOADING_HELD_ROWS && held_sheet ? held_sheet : pvr_mem_malloc(sheet);   /* F121: the stage line always has its sheet while the level's textures fill the pool */
        if(texture) {
            pixels=memalign(32,sheet);
            if(pixels) break;
            if (texture != held_sheet)
                pvr_mem_free(texture);
            texture=NULL;
            printf("LOADING: text staging %d rows did not fit (RAM free %lu KB)\n",text_rows,(unsigned long)(mallinfo().fordblks/1024));
        } else
            printf("LOADING: text sheet %d rows did not fit (VRAM free %lu KB)\n",text_rows,free_kb);
        text_rows=text_rows>64?64:text_rows>32?32:0;
    }
    if(texture) {
        {
            dce_memset(pixels,0,512*(unsigned)text_rows*2);
            /* G7 (Gouache 2026-11-03): a menu page with nothing on it. The title at the header's size, left margin and line; the stage and asset stay on the serial log
             * (LOADRAM / LOADTIME rows), the screen shows them only for a message nothing follows (loading_show_now: INSERT DISC, a reload, the 768 note), at note size. */
            (void)total;(void)known;
            const mw_theme_t *th=mw_wash_theme;
            const int head_pct=th->header_pct,head_top=LOADING_HEAD_BASE(th)-LOADING_Y-font_ascent(FONT_INTERSTATE)*head_pct/100;
            /* A message on a short sheet (64 / 32 rows: VRAM ran low, the note lines do not fit): its first line takes the title's place (Parity review 11-03) */
            const int stage_as_title=message && text_rows<128 && current_stage[0];
            line(pixels,text_rows,LOADING_HEAD_X(th),head_top<0?0:(unsigned)head_top,stage_as_title?current_stage:loading_title_now(),FONT_INTERSTATE,argb4444(th->head),head_pct);
            const unsigned top=(unsigned)(LOADING_NOTE_BASE-LOADING_Y-font_ascent(FONT_SMALL));
            if(message && text_rows>=128) {
                line(pixels,text_rows,LOADING_HEAD_X(th),top,current_stage,FONT_SMALL,argb4444(th->body),100);
                const unsigned next=current_asset[0] ? top+40 : top+20;   /* no empty line between (the INSERT DISC prompt: its level is the title) */
                if(current_asset[0]) line(pixels,text_rows,LOADING_HEAD_X(th),top+20,current_asset,FONT_SMALL,argb4444(th->mute),100);
                if(banner[0]) line(pixels,text_rows,LOADING_HEAD_X(th),next,banner,FONT_SMALL,argb4444(th->mute),100);
            } else if(text_rows>=128 && banner[0]) {   /* a plain load keeps its notice under the bar (the Alpha map, a save from another build dropped; Parity review 11-03) */
                line(pixels,text_rows,LOADING_HEAD_X(th),top,banner,FONT_SMALL,argb4444(th->mute),100);
            }
            const int copied=vram_copy(texture,pixels,512*(unsigned)text_rows*2);
            free(pixels);
            if(copied!=VRAM_COPY_DONE) {
                text_copy_failed(copied);
                if (texture != held_sheet)
                    pvr_mem_free(texture);
                texture=NULL;
            }
        }
    }
    pvr_poly_cxt_t ctx;
    pvr_poly_hdr_t background,text,panel;
    pvr_poly_cxt_col(&ctx,PVR_LIST_OP_POLY);
    ctx.gen.culling=PVR_CULLING_NONE;
    pvr_poly_compile(&background,&ctx);
    pvr_poly_cxt_col(&ctx,PVR_LIST_TR_POLY);
    ctx.gen.culling=PVR_CULLING_NONE;
    ctx.depth.write=PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(&panel,&ctx);
    if(texture) {
        /* Filter NONE and a 1:1 quad (512 x rows at whole pixels, centred): the sheet was stretched 1.25 x with no filter, which doubles every fourth texel row and column, and on a
         * 480i display the doubled rows land on one field. */
        pvr_poly_cxt_txr(&ctx,PVR_LIST_TR_POLY,PVR_TXRFMT_ARGB4444|PVR_TXRFMT_NONTWIDDLED,
                        512,(unsigned)text_rows,texture,PVR_FILTER_NONE);
        ctx.gen.culling=PVR_CULLING_NONE;
        ctx.depth.write=PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&text,&ctx);
    }
    const mw_theme_t *th=mw_wash_theme;
    const float bar_w=(float)th->list_w,bar=shz_floorf(bar_w*fraction);
    const uint32_t ink=0xff000000u|((th->wash_rgb>>16&255u)*th->wash_peak/255u)<<16|((th->wash_rgb>>8&255u)*th->wash_peak/255u)<<8|(th->wash_rgb&255u)*th->wash_peak/255u;   /* the page's dim over black: no ring is resident in a load */
    /* Submit twice so the completed screen is flipped before blocking I/O. */
    for(unsigned frame=0;frame<2;frame++) {
        w0=timer_us_gettime64();
        pvr_wait_ready();
        wait_us_since(w0);
        pvr_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        pvr_prim(&background,sizeof(background));
        backdrop_quad(0,480,1,ink,ink);
        pvr_list_finish();
        pvr_list_begin(PVR_LIST_TR_POLY);
        pvr_prim(&panel,sizeof(panel));
        quad(MW_LIST_X,LOADING_BAR_Y,bar_w,2,4,th->hair);                 /* G7: a 2 px slate track, square ends, the list column's width */
        if(bar>0) quad(MW_LIST_X,LOADING_BAR_Y,bar,2,5,th->accent);      /* ... and the paper fill */
        if(texture) {
            pvr_prim(&text,sizeof(text));
            quad(MW_LIST_X,LOADING_Y,512,(float)text_rows,6,0xffffffff);
        }
        pvr_list_finish();
        pvr_scene_finish();
    }
    /* KOS pvr_wait_ready returns when the last scene has STARTED rendering (pvr_scene.c: ta_busy), not when it is done: the textures below were freed with the
     * render still sampling them, and the loader's next upload (a level texture lands in the freed pool) rewrote them under it, so the frame left on the display for the
     * next second of disc time could be a half-drawn one. Wait for the render itself (level.c render_drain does the same before any VRAM free). */
    w0=timer_us_gettime64();
    pvr_wait_ready();
    pvr_wait_render_done();
    wait_us_since(w0);
    if(texture && texture!=held_sheet) pvr_mem_free(texture);
    const unsigned ms=(unsigned)(timer_ms_gettime64()-t0);
    session_draws++;
    crash_loading_draw();
    if(ms>session_worst_ms) session_worst_ms=ms;
}

void loading_set_banner(const char *text) { snprintf(banner,sizeof(banner),"%s",text ? text : ""); }

const char *loading_last_stage(void) { return current_stage; }
const char *loading_last_asset(void) { return current_asset; }

static void (*stage_hook)(const char *stage, const char *asset);
void loading_set_stage_hook(void (*hook)(const char *stage, const char *asset)) { stage_hook = hook; }

#if SERIAL_VERBOSE
void alloc_owner_stage(const char *stage, const char *asset);   /* alloc_tag.c HEAPOWNER (PARITYTEST only): the big chunks taken from here on belong to this asset */
#endif
void loading_show(const char *stage,const char *asset) {
    vram_load_begin();   /* no PVR DMA copy runs, none is queued, while a load reads the disc */
#if SERIAL_VERBOSE
    alloc_owner_stage(stage ? stage : "Loading",asset ? asset : "");   /* every asset, not once per stage: a run of one stage's assets is many owners */
#endif
    if(stage_hook && strcmp(current_stage,stage ? stage : "Loading")) stage_hook(stage ? stage : "Loading",asset ? asset : "");   /* before current_stage changes: once per stage */
    if(strcmp(current_stage,stage ? stage : "Loading")) vmu_logo_all();   /* F-VMU-LOADOUT: once per stage, written only on an LCD not showing it yet */
    snprintf(current_stage,sizeof(current_stage),"%s",stage ? stage : "Loading");
    snprintf(current_asset,sizeof(current_asset),"%s",asset ? asset : "");
    overall_fraction(0,0);
    overall_steps++;
    progress(0,0,0);
}
void loading_show_now(const char *stage,const char *asset) {
    force_draw=1;
    loading_show(stage,asset);
}

int loading_read(FILE *file,long offset,void *data,size_t bytes) {
    if(fseek(file,offset,SEEK_SET)!=0) return 0;
    size_t done=0;
    progress(0,bytes,1);
    uint64_t shown=timer_ms_gettime64();
    while(done<bytes) {
#if DISC_UNBUFFERED
        /* chunks end on a disc sector boundary, so each fread after the first starts there (discio.h: no head re-read, the CD stream goes on) */
        size_t chunk=64*1024-(size_t)((offset+done)%2048);
        if(chunk>bytes-done) chunk=bytes-done;
#else
        size_t chunk=bytes-done;
        if(chunk>64*1024) chunk=64*1024;
#endif
        size_t got=fread((unsigned char *)data+done,1,chunk,file);
        done+=got;
        loading_service(loading_tick);   /* audio and MP networking after every 64 KB chunk, even when the screen redraw is throttled */
        uint64_t now=timer_ms_gettime64();
        if(now-shown>=200 || done==bytes || got!=chunk) {
            progress(done,bytes,1);
            shown=timer_ms_gettime64();
        }
        if(got!=chunk) return 0;
    }
    overall_bytes+=bytes;
    return 1;
}

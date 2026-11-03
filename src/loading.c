#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "loading.h"
#include "assets.h"
#include "hud.h"
#include "font.h"
#include <sh4zam/shz_sh4zam.h>
#include "loading_fit.h"
#include "vmu.h"   /* F-VMU-LOADOUT: the Halo logo on every VMU while loading */
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */
static char current_stage[96], current_asset[128];
static char banner[96];   /* loading_set_banner: a fourth line under the status, e.g. the Alpha map warning */
static void (*loading_tick)(void);

void loading_set_tick(void (*tick)(void)) { loading_tick=tick; asset_set_read_tick(tick); }   /* the tagindex read (assets.c) is one 200 KB read: it ticks too */

static void line(uint16_t *pixels, unsigned y, const char *text, font_id_t font) {
    char clipped[97];
    if(!text) text="";
    size_t length=strlen(text);
    if(length>96) text+=length-96;
    snprintf(clipped,sizeof(clipped),"%s",text);
    if(font_ready()) {
        const char *shown=clipped;
        while(shown[1] && font_width_scaled(font,shown,LOADING_MIN_PCT)>LOADING_SAFE_W) shown++;   /* too long even squeezed (a file path): the left end goes */
        const int pct=loading_fit_pct(font_width(font,shown));
        const int x=(LOADING_SHEET_W-font_width_scaled(font,shown,pct))/2;
        if(pct==100) font_draw(font,FONT_ARGB4444,pixels,512,512,128,x<0?0:x,y,0xffff,shown);
        else font_draw_scaled(font,FONT_ARGB4444,pixels,512,512,128,x<0?0:x,y,0xffff,shown,pct);
        return;
    }
    if(strlen(clipped)>42) memmove(clipped,clipped+strlen(clipped)-42,43);
    int x=(512-(int)strlen(clipped)*12)/2;
    if(x<0) x=0;
    bfont_draw_str_ex(pixels+y*512+x,512,0xffff,0,16,false,clipped);
}

/* The backdrop: a slowly pulsing vertical gradient, three colour bands that drift between three palettes (the Dreamcast Magic viewer's gradient look), made of two
 * untextured quads with a colour on each corner: no texture, no RAM, no VRAM, nothing to load or to fail on a full pool (user 2026-10-24: "remove the loading art ...
 * a pulsing background colour gradient ... zero RAM"). The colours are a function of the wall clock alone. */
typedef struct { float top[3], mid[3], bot[3]; } backdrop_palette_t;
static const backdrop_palette_t backdrop_palettes[3] = {
    { { 0.03f, 0.07f, 0.16f }, { 0.10f, 0.26f, 0.38f }, { 0.01f, 0.03f, 0.07f } },   /* deep blue (the old flat colour's family) */
    { { 0.02f, 0.10f, 0.12f }, { 0.08f, 0.34f, 0.36f }, { 0.01f, 0.04f, 0.05f } },   /* steel teal */
    { { 0.08f, 0.04f, 0.16f }, { 0.26f, 0.16f, 0.40f }, { 0.03f, 0.02f, 0.07f } },   /* purple dusk */
};
#define BACKDROP_SECONDS_PER_PALETTE 7.0f   /* a palette to the next in this long, smoothly */
#define BACKDROP_PULSE_SECONDS 3.5f         /* the brightness breathes at this period (+-12 %) */
static uint32_t backdrop_argb(const float c[3], float k) {
    unsigned v[3];
    for(int i=0;i<3;i++) { float x=c[i]*k; x=x<0.0f?0.0f:x>1.0f?1.0f:x; v[i]=(unsigned)(x*255.0f+0.5f); }
    return 0xff000000u|v[0]<<16|v[1]<<8|v[2];
}
static void backdrop_quad(float y,float h,float z,uint32_t top,uint32_t bottom) {
    pvr_vertex_t v={0};
    const float x0=floorf(0*hud_scale_x+hud_off+0.5f),x1=floorf(640*hud_scale_x+hud_off+0.5f),y0=floorf(y*hud_scale+0.5f),y1=floorf((y+h)*hud_scale+0.5f);
    v.flags=PVR_CMD_VERTEX;v.x=x0;v.y=y0;v.z=z;v.argb=top;pvr_prim(&v,sizeof(v));
    v.x=x1;pvr_prim(&v,sizeof(v));
    v.x=x0;v.y=y1;v.argb=bottom;pvr_prim(&v,sizeof(v));
    v.flags=PVR_CMD_VERTEX_EOL;v.x=x1;pvr_prim(&v,sizeof(v));
}
static void backdrop(uint32_t ms) {
    const float t=(float)(ms%(uint32_t)(3u*BACKDROP_SECONDS_PER_PALETTE*1000.0f))*0.001f;
    const unsigned a=(unsigned)(t/BACKDROP_SECONDS_PER_PALETTE)%3u,b=(a+1u)%3u;
    float f=t/BACKDROP_SECONDS_PER_PALETTE-(float)(unsigned)(t/BACKDROP_SECONDS_PER_PALETTE);
    f=f*f*(3.0f-2.0f*f);   /* smoothstep: the colours linger and then move */
    const float pulse=1.0f+0.12f*shz_sinf((float)(ms%(uint32_t)(BACKDROP_PULSE_SECONDS*1000.0f))*(2.0f*(float)M_PI/(BACKDROP_PULSE_SECONDS*1000.0f)));
    float top[3],mid[3],bot[3];
    for(int i=0;i<3;i++) {
        top[i]=backdrop_palettes[a].top[i]+(backdrop_palettes[b].top[i]-backdrop_palettes[a].top[i])*f;
        mid[i]=backdrop_palettes[a].mid[i]+(backdrop_palettes[b].mid[i]-backdrop_palettes[a].mid[i])*f;
        bot[i]=backdrop_palettes[a].bot[i]+(backdrop_palettes[b].bot[i]-backdrop_palettes[a].bot[i])*f;
    }
    const uint32_t ct=backdrop_argb(top,pulse),cm=backdrop_argb(mid,pulse),cb=backdrop_argb(bot,pulse);
    backdrop_quad(0,240,1,ct,cm);     /* the sky to the horizon */
    backdrop_quad(240,240,1,cm,cb);   /* the horizon to the floor */
}

static void quad(float x,float y,float w,float h,float z,uint32_t color) {
    pvr_vertex_t v={0};
    /* Whole pixels: a fractional edge samples a texel row differently on each interlaced field of a real 480i display (the text and the bar shimmer). */
    x=floorf(x*hud_scale_x+hud_off+0.5f);y=floorf(y*hud_scale+0.5f);w=floorf(w*hud_scale_x+0.5f);h=floorf(h*hud_scale+0.5f);
    v.flags=PVR_CMD_VERTEX;v.x=x;v.y=y;v.z=z;v.argb=color;
    pvr_prim(&v,sizeof(v));
    v.x=x+w;v.u=1;pvr_prim(&v,sizeof(v));
    v.x=x;v.y=y+h;v.u=0;v.v=1;pvr_prim(&v,sizeof(v));
    v.flags=PVR_CMD_VERTEX_EOL;v.x=x+w;v.u=1;pvr_prim(&v,sizeof(v));
}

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
static int force_draw;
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
static void progress(size_t done,size_t total,int known) {
    const uint64_t t0=timer_us_gettime64();
    if(loading_tick) loading_tick();
    const uint64_t t1=timer_us_gettime64();
    split_tick_us+=t1-t0;
    const uint64_t now_ms=t1/1000;
    if(force_draw || now_ms-last_draw_ms>=LOADING_DRAW_MS) {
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
void loading_set_hold_fill(int on,uint32_t argb) { hold_fill_on=on;hold_fill=0xff000000u|((argb>>24) ? argb : 0u); }

static void progress_draw(size_t done,size_t total,int known) {
    /* No persistent texture: level transitions destroy and recreate PVR. */
    uint64_t w0=timer_us_gettime64();
    pvr_wait_ready();
    wait_us_since(w0);
    if(hold_fill_on) {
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
            if(texture!=held_sheet) pvr_mem_free(texture);
            texture=NULL;
            printf("LOADING: text staging %d rows did not fit (RAM free %lu KB)\n",text_rows,(unsigned long)(mallinfo().fordblks/1024));
        } else
            printf("LOADING: text sheet %d rows did not fit (VRAM free %lu KB)\n",text_rows,free_kb);
        text_rows=text_rows>64?64:text_rows>32?32:0;
    }
    if(texture) {
        {
            memset(pixels,0,512*(unsigned)text_rows*2);
            line(pixels,0,current_stage,FONT_LARGE);
            char status[64];
            /* No per-file KB / percent line (her b19 ruling: it goes by too fast to read); the serial LOADTIME rows keep the numbers. */
            (void)total;
            if(known) status[0]=0;
            else if (strstr(current_stage,"Opening"))
                snprintf(status,sizeof(status),"Finding file on disc...");
            else if (strstr(current_stage,"Allocating"))
                snprintf(status,sizeof(status),"Reserving Dreamcast RAM...");
            else
                status[0]=0;
            if(text_rows<64) {   /* 32 rows: the stage line alone */
            } else if(text_rows>=128) {
                line(pixels,32,current_asset,FONT_SMALL);
                line(pixels,64,status,FONT_SMALL);
                if(banner[0]) line(pixels,96,banner,FONT_SMALL);
            } else {   /* 64 rows: the stage and the status */
                line(pixels,32,status,FONT_SMALL);
            }
            pvr_txr_load(pixels,texture,512*(unsigned)text_rows*2);
            free(pixels);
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
    const float bar=floorf(459.0f*fraction);
    const uint32_t now_ms=(uint32_t)timer_ms_gettime64();   /* the gradient follows the wall clock: the screen is redrawn between disc reads, at no fixed rate */
    /* Submit twice so the completed screen is flipped before blocking I/O. */
    for(unsigned frame=0;frame<2;frame++) {
        w0=timer_us_gettime64();
        pvr_wait_ready();
        wait_us_since(w0);
        pvr_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        pvr_prim(&background,sizeof(background));
        backdrop(now_ms);
        quad(89,404,459,12,3,0xff10283c);
        if(bar>0) quad(89,404,bar,12,4,0xff70c8e8);
        pvr_list_finish();
        pvr_list_begin(PVR_LIST_TR_POLY);
        pvr_prim(&panel,sizeof(panel));
        quad(0,172,640,136,4,0xa0000000);
        if(texture) {
            pvr_prim(&text,sizeof(text));
            quad(64,180,512,(float)text_rows,5,0xffffffff);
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
    if(ms>session_worst_ms) session_worst_ms=ms;
}

void loading_set_banner(const char *text) { snprintf(banner,sizeof(banner),"%s",text ? text : ""); }

const char *loading_last_stage(void) { return current_stage; }
const char *loading_last_asset(void) { return current_asset; }

static void (*stage_hook)(const char *stage, const char *asset);
void loading_set_stage_hook(void (*hook)(const char *stage, const char *asset)) { stage_hook = hook; }

void loading_show(const char *stage,const char *asset) {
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
        if(loading_tick) loading_tick();   /* the audio streams are fed after every chunk (64 KB, tens of ms of GD-ROM), not only when the screen is redrawn (every 200 ms): the cutscene stream (44100 Hz mono ADPCM, 22 KB/s) has 0.37 s between refills of its 8 KB half buffer */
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

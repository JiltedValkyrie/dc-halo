#include <kos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "loading.h"
#include "assets.h"
#include "hud.h"
#include "font.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/plans/DISC_LOAD_PLAN.md D1) */
static char current_stage[96], current_asset[128];
static char banner[96];   /* loading_set_banner: a fourth line under the status, e.g. the Alpha map warning */
/* CPU copy survives PVR resets; upload only while displaying a loading screen. */
static void *art_pixels;
static void *art_small;   /* art_pixels halved (256 x 256): the screen's second choice when the pool has no 512 KB to spare */
static int art_checked;
static void (*loading_tick)(void);

void loading_set_tick(void (*tick)(void)) { loading_tick=tick; asset_set_read_tick(tick); }   /* the tagindex read (assets.c) is one 200 KB read: it ticks too */

static void load_art(void) {
    if(art_checked) return;
    art_checked=1;
    FILE *f=fopen("/cd/loading.rgb565","rb");
    if(!f) return;
    art_pixels=memalign(32,512*512*2);
    if(art_pixels && fread(art_pixels,1,512*512*2,f)!=512*512*2) {
        free(art_pixels);art_pixels=NULL;
    }
    fclose(f);
    if(art_pixels && (art_small=memalign(32,256*256*2))) {   /* 2 x 2 box filter of RGB565 */
        const uint16_t *src=art_pixels;
        uint16_t *dst=art_small;
        for(unsigned y=0;y<256;y++) for(unsigned x=0;x<256;x++) {
            const unsigned a=src[(2*y)*512+2*x],b=src[(2*y)*512+2*x+1],c=src[(2*y+1)*512+2*x],d=src[(2*y+1)*512+2*x+1];
            const unsigned r=((a>>11)+(b>>11)+(c>>11)+(d>>11)+2)>>2,g=(((a>>5)&63)+((b>>5)&63)+((c>>5)&63)+((d>>5)&63)+2)>>2,bl=((a&31)+(b&31)+(c&31)+(d&31)+2)>>2;
            dst[y*256+x]=(uint16_t)(r<<11|g<<5|bl);
        }
    }
}

static void line(uint16_t *pixels, unsigned y, const char *text, font_id_t font) {
    char clipped[43];
    if(!text) text="";
    size_t length=strlen(text);
    if(length>42) text+=length-42;
    snprintf(clipped,sizeof(clipped),"%s",text);
    if(font_ready()) {
        int x=(512-font_width(font,clipped))/2;
        font_draw(font,FONT_ARGB4444,pixels,512,512,128,x<0?0:x,y,0xffff,clipped);
        return;
    }
    int x=(512-(int)strlen(clipped)*12)/2;
    if(x<0) x=0;
    bfont_draw_str_ex(pixels+y*512+x,512,0xffff,0,16,false,clipped);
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

/* One loading session = calls less than 3 s apart. The screen's VRAM choices (art_level, text_rows) only ever step DOWN inside a session: the pool shrinks as the level's
 * textures load, and a choice that flipped back and forth with the free VRAM (art, no art, art) was the jump the real console showed. */
static int art_level,text_rows=128;   /* art: 0 = 512 x 512, 1 = 256 x 256, 2 = flat colour; text: texture rows 128 (4 lines), 64 (2 lines), 0 (none) */
static unsigned session_draws,session_worst_ms;
static unsigned long session_min_free_kb=~0ul;

static void session_end(void) {
    if(session_draws) printf("LOADING: %u screens, worst %u ms, art %s, text %d rows, least VRAM free %lu KB\n",session_draws,session_worst_ms,
                             art_level==0?"512":art_level==1?"256":"flat",text_rows,session_min_free_kb==~0ul?0ul:session_min_free_kb);
    session_draws=session_worst_ms=0;session_min_free_kb=~0ul;art_level=0;text_rows=128;
}

static float overall_fraction(size_t done,int known) {
    uint64_t now=timer_ms_gettime64();
    if(now-last_call>3000) { overall_bytes=0;overall_steps=0;session_end(); }
    last_call=now;
    float loaded=(float)overall_bytes+(float)overall_steps*65536.0f+(known?(float)done:0.0f);
    return loaded/(loaded+3.0f*1024*1024);
}

/* LOADTIME: time spent in progress() (the loading tick's stream refills and the screen), so the rows can tell disc time from screen time. */
static uint64_t screen_us;
uint64_t loading_screen_us(void) { return screen_us; }

static void progress_draw(size_t done,size_t total,int known);
static void progress(size_t done,size_t total,int known) {
    const uint64_t t0=timer_us_gettime64();
    progress_draw(done,total,known);
    screen_us+=timer_us_gettime64()-t0;
}

static void progress_draw(size_t done,size_t total,int known) {
    if(loading_tick) loading_tick();
    /* No persistent texture: level transitions destroy and recreate PVR. */
    pvr_wait_ready();
    load_art();
    const uint64_t t0=timer_ms_gettime64();
    const float fraction=overall_fraction(done,known);   /* before the choices below: it ends a session and resets them */
    const unsigned long free_kb=(unsigned long)(pvr_mem_available()/1024);
    if(free_kb<session_min_free_kb) session_min_free_kb=free_kb;
    /* The text sheet first (the smaller), then the art: the pool is what the level's textures leave, and a failed malloc used to drop the whole screen (the early return) or the
     * art alone (flat colour) with nothing to say why. Each failure steps the choice down for the rest of the session and says so on the serial line. */
    pvr_ptr_t texture=NULL;
    while(text_rows && !(texture=pvr_mem_malloc(512*(unsigned)text_rows*2))) {
        printf("LOADING: text sheet %d rows did not fit (VRAM free %lu KB)\n",text_rows,free_kb);
        text_rows=text_rows>64?64:0;
    }
    pvr_ptr_t art=NULL;
    unsigned art_side=512;
    for(;art_level<2;art_level++) {
        art_side=art_level?256:512;
        const void *art_src=art_level?art_small:art_pixels;
        if(!art_src) continue;
        if((art=pvr_mem_malloc(art_side*art_side*2))) { pvr_txr_load(art_src,art,art_side*art_side*2);break; }
        printf("LOADING: art %u x %u did not fit (VRAM free %lu KB)\n",art_side,art_side,free_kb);
    }
    if(texture) {
        uint16_t *pixels=memalign(32,512*(unsigned)text_rows*2);
        if(!pixels) { pvr_mem_free(texture);texture=NULL; }
        else {
            memset(pixels,0,512*(unsigned)text_rows*2);
            line(pixels,0,current_stage,FONT_LARGE);
            char status[64];
            unsigned percent=total ? (unsigned)((uint64_t)done*100/total) : 0;
            if(known) snprintf(status,sizeof(status),"%u%%  (%lu KB / %lu KB)",percent,
                               (unsigned long)(done/1024),(unsigned long)(total/1024));
            else if (strstr(current_stage,"Opening"))
                snprintf(status,sizeof(status),"Finding file on disc...");
            else if (strstr(current_stage,"Allocating"))
                snprintf(status,sizeof(status),"Reserving Dreamcast RAM...");
            else
                status[0]=0;
            if(text_rows>=128) {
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
    pvr_poly_hdr_t background,text,art_header,panel;
    if(art) {
        pvr_poly_cxt_txr(&ctx,PVR_LIST_OP_POLY,PVR_TXRFMT_RGB565|PVR_TXRFMT_NONTWIDDLED,
                        art_side,art_side,art,PVR_FILTER_BILINEAR);
        ctx.gen.culling=PVR_CULLING_NONE;
        pvr_poly_compile(&art_header,&ctx);
    }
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
    /* Submit twice so the completed screen is flipped before blocking I/O. */
    for(unsigned frame=0;frame<2;frame++) {
        pvr_wait_ready();
        pvr_scene_begin();
        pvr_list_begin(PVR_LIST_OP_POLY);
        pvr_prim(&background,sizeof(background));
        quad(0,0,640,480,1,0xff081420);
        if(art) {
            pvr_prim(&art_header,sizeof(art_header));
            quad(0,0,640,480,2,0xffffffff);
            pvr_prim(&background,sizeof(background));
        }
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
    pvr_wait_ready();
    pvr_wait_render_done();
    if(texture) pvr_mem_free(texture);
    if(art) pvr_mem_free(art);
    const unsigned ms=(unsigned)(timer_ms_gettime64()-t0);
    session_draws++;
    if(ms>session_worst_ms) session_worst_ms=ms;
}

void loading_set_banner(const char *text) { snprintf(banner,sizeof(banner),"%s",text ? text : ""); }

const char *loading_last_stage(void) { return current_stage; }
const char *loading_last_asset(void) { return current_asset; }

void loading_show(const char *stage,const char *asset) {
    snprintf(current_stage,sizeof(current_stage),"%s",stage ? stage : "Loading");
    snprintf(current_asset,sizeof(current_asset),"%s",asset ? asset : "");
    overall_fraction(0,0);
    overall_steps++;
    progress(0,0,0);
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

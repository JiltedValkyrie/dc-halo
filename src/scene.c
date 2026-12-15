/* Original Xbox UI geometry/cameras; fixed-function PowerVR material adaptation. */
#include <kos.h>
#include <math.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "scene.h"
#include "menu_timing_probe.h"
#include "cam_observer.h"
#include "menu_widgets.h"
#include "sky_depth.h"
#include "matcap.h"
#include "outpost_story_art.h"   /* the BRIEFING page's story picture, under the frame */
#include "menu_banner.h"   /* F-MENU-BANNERS: the level banners of LEVEL SELECT, over the frame */
#include "menu_sink_frame.h"
#include "crt_filter.h"   /* #155 VIDEO FILTER: over the menus too */
#include "ja_glyphs.h"   /* F-LANG-JA: the pool's line per frame (ja_glyphs_frame) */
#include "dce_mem.h"
#include "vram_copy.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

typedef struct { float x,y,z,u,v; } vertex_t;
typedef struct { pvr_ptr_t data; uint32_t w,h,format; } texture_t;   /* format: 0 ARGB4444, 1 RGB565 (F-TITLE-SKY) */
typedef struct {
    uint32_t texture, blend, count, indices_count;
    uint32_t sky;   /* 0: the ring; k: the k-th sky_ui part (every vertex past SKY_RADIUS), drawn in the sky band (sky_depth.h) */
    vertex_t *vertices;
    uint16_t *indices;
    pvr_poly_hdr_t header;
} part_t;
typedef struct { float camera[7], duration, delay; } step_t;

static texture_t textures[16];
typedef struct { void *data; pvr_poly_hdr_t header; unsigned art_w, art_h; float u, v; } logo_t;   /* tools/extract-menu-graphics.py bake_logo */
static logo_t logo, logo_title;
static part_t parts[16];
static vertex_t *camera_vertices; /* shared scratch: largest part only */
static uint32_t camera_capacity;
static step_t steps[32];
static uint32_t texture_count, part_count, step_count;
static float current[7], start[7];
static uint64_t step_started;
static unsigned step_index;
static int loaded, timing_started;
static pvr_ptr_t ui_texture;
/* The RAM copy of the menu texture (1024 x 512 ARGB4444, the 481 rows drawn: 985,088 B;
 * docs/archive/campaign/RAM_DEGRADE_LADDER.md F1): memalign'd in scene_init, freed in
 * scene_shutdown, so no level carries it. It holds what video memory holds: a new frame's
 * changed rows are found against it and only they go to video memory. Zeroed once: the margin
 * the 640 x 480 frame never covers must reach the texture as transparent black. NULL when the
 * heap said no. */
#define UI_W 640u
#define UI_H 480u
#define UI_PITCH 1024u                          /* texels in a texture row */
#define UI_ROW_BYTES (UI_W * 2u)                /* one frame row: 40 blocks of 32 B */
#define UI_PITCH_BYTES (UI_PITCH * 2u)
#define UI_ROWS (UI_H + 1u)                     /* the frame's rows and the clear row under them */
#define UI_BYTES (UI_ROWS * UI_PITCH_BYTES)
#define UI_BLOCK_WORDS 8u                       /* 32 B compared at a time */
#define UI_PAGE_ROWS (UI_H / 2u)                /* a change this tall is a new page: a serial row */
#define UI_NOTES_MAX 32u                        /* page rows a menu visit prints at most */
static uint16_t *upload;
static unsigned ui_first;      /* the rows in the RAM copy not yet in video memory: first .. last */
static unsigned ui_last;
static uint32_t ui_small;      /* uploads under a page tall since the last page row */
static uint32_t ui_small_us;   /* the longest of them */
static uint32_t ui_notes;      /* page rows printed this menu visit */
static pvr_poly_hdr_t ui_header,glow_header;
static int glow_on,glow_x,glow_y,glow_w,glow_h;   /* scene_set_glow */
static int wash_mode;   /* scene_set_wash */
static int ui_uploaded,ui_hold;                    /* the frame texture holds the last upload; scene_hold_ui skips the next */

/* sky_ui's parts sit 6900 .. 27000 wu out, the ring within 40 of the camera. Their own 1/w (3.7e-5 .. 1.5e-4) straddles the PVR's background plane
 * (KOS zclip 0.0001): Flycast and the console drop what is under it, so the space sphere, galaxy and sun never showed, only the 6900 wu card.
 * They are drawn as level.c's space_emit draws the a10 sky (x10 shows it): z = inv x radius (clamped) x k x SKY_Z_UNIT, a later part in front,
 * the whole band under the ring and over SKY_ZCLIP_SAFE. */
#define SKY_RADIUS 1000.0f
#define SKY_SCALE 20400.0f   /* the space sphere's radius: its inv x SKY_SCALE is 1 */
static uint32_t sky_parts;

static int read_exact(FILE *f, void *data, size_t bytes) {
    return fread(data,1,bytes,f)==bytes;
}

/* Integer exponent check survives -ffast-math's finite-value assumption. */
static int finite_float(float value) {
    uint32_t bits;
    dce_memcpy(&bits,&value,sizeof(bits));
    return (bits & 0x7f800000u) != 0x7f800000u;
}

static int read_texture(FILE *f, texture_t *t, unsigned w, unsigned h) {
    if (w<8 || h<8 || w>1024 || h>1024 || (w&(w-1)) || (h&(h-1))) return 0;
    size_t size=w*h*2;
    void *pixels=memalign(32,size);
    if (!pixels) { printf("SCENE: no main RAM for the %ux%u texture (%lu KB)\n",w,h,(unsigned long)(size/1024)); return 0; }
    if (!read_exact(f,pixels,size)) { printf("SCENE: scene.bin ended inside a %ux%u texture\n",w,h); free(pixels); return 0; }
    t->data=pvr_mem_malloc(size);
    if (!t->data) printf("SCENE: no VRAM for the %ux%u texture (%lu KB; %lu KB pool free)\n",w,h,(unsigned long)(size/1024),(unsigned long)(pvr_mem_available()/1024));
    if (t->data) {
        t->w=w; t->h=h;
        if (vram_copy(t->data,pixels,(uint32_t)size)!=VRAM_COPY_DONE) {
            printf("SCENE: the %ux%u texture did not copy to VRAM\n",w,h);
            pvr_mem_free(t->data);
            t->data=NULL;
        }
    }
    vram_free(pixels);
    return t->data!=NULL;
}

static void make_header(pvr_poly_hdr_t *h, texture_t *t, int blend) {
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c,blend ? PVR_LIST_TR_POLY : PVR_LIST_OP_POLY,
        (t->format==1 ? PVR_TXRFMT_RGB565 : PVR_TXRFMT_ARGB4444)|PVR_TXRFMT_NONTWIDDLED,t->w,t->h,t->data,PVR_FILTER_BILINEAR);
    c.gen.culling=PVR_CULLING_NONE;
    if (blend) c.depth.write=PVR_DEPTHWRITE_DISABLE;
    if (blend==1) {
        c.blend.src=PVR_BLEND_ONE; c.blend.dst=PVR_BLEND_ONE;
    } else if (blend==2) {
        c.blend.src=PVR_BLEND_DESTCOLOR; c.blend.dst=PVR_BLEND_ZERO;
    } else if (blend==4) {   /* a lens flare reflection */
        c.blend.src=PVR_BLEND_SRCALPHA; c.blend.dst=PVR_BLEND_ONE;
        c.txr.env=PVR_TXRENV_MODULATEALPHA;
        c.txr.uv_clamp=PVR_UVCLAMP_UV;
    }
    pvr_poly_compile(h,&c);
}

/* F-RING-RELIEF: the title's star glint, when scene.bin carries it: 32x32 PAL4, 512 B VRAM, palette bank 31, additive at a world point, depth tested */
static pvr_ptr_t glint_data;
static pvr_poly_hdr_t glint_header;
static float glint_point[3];

/* Copies the star's texels into glint_data; on a failed copy frees it, so no glint shows. */
static int glint_copied(const uint8_t *star, uint32_t bytes) {
    if (vram_copy(glint_data,star,bytes)==VRAM_COPY_DONE)
        return 1;
    printf("SCENE: the star glint did not copy to VRAM\n");
    pvr_mem_free(glint_data);
    glint_data=NULL;
    return 0;
}

/* F-TITLE-SUN, when scene.bin carries it: sky_ui light 0's lens, render_sky.c:218-232, rasterizer_lights.c:928-1197, on the menu's heap (no level carries it). The 7 bitmaps are scene textures from `first`.
 * A row: mirror position, half size at unit depth, alpha, rgb | bitmap << 24; the exporter resolved reflection 0's brightness, the tints and the T^6 centre (last row, DEPARTURE: no such PVR combiner). */
#define FLARE_BITMAPS 7
#define FLARE_ROWS 14
#define FLARE_OCCLUSION (50.0f/1023.875f)   /* the tag's occlusion radius at the sky light's distance (render_sky.c:230) */
#define FLARE_Z 800.0f   /* over the ring, under the wash (900) */
typedef struct { float position,half,alpha; uint32_t rgb_bitmap; } flare_row_t;
typedef struct { pvr_poly_hdr_t header[FLARE_BITMAPS]; flare_row_t row[FLARE_ROWS]; float direction[3],shown; uint64_t last; } flare_t;
static flare_t *flare;

/* F-RING-SHEEN, when scene.bin carries it: the armour picture (matcap.h, 8 KB VRAM) additive on the hull, per vertex, on the menu's heap: no level carries it. Normals from the exporter. */
#define SHEEN_GAIN 0.22f
#define SHEEN_BLEND 5   /* triangle: between the hull (1) and its shadow (1.0001) */
typedef struct { pvr_poly_hdr_t header; pvr_ptr_t texture; const part_t *part; uint32_t *colour; shz_vec3_t normal[]; } sheen_t;
static sheen_t *sheen;

static void unload_scene(void) {
    free(flare);
    flare=NULL;
    if (sheen) pvr_mem_free(sheen->texture);
    free(sheen);
    sheen=NULL;
    if (glint_data) pvr_mem_free(glint_data);
    glint_data=NULL;
    for (unsigned i=0;i<16;++i) {
        if (textures[i].data) pvr_mem_free(textures[i].data);
        textures[i].data=NULL;
        free(parts[i].vertices); free(parts[i].indices);
        parts[i].vertices=NULL; parts[i].indices=NULL;
    }
    free(camera_vertices); camera_vertices=NULL; camera_capacity=0;
    part_count=texture_count=0;
    sky_parts=0;
    loaded=0;
}

/* A logo file: 'DCLG', canvas w h, art w h, format (0 ARGB4444, 1 PAL4, 2 PAL8), palette count, palette, texels. Banks of the 1024 entry palette: slot 0 PAL4 63 / PAL8 3, slot 1 PAL4 61 / PAL8 2. */
static void load_logo(const char *path, logo_t *l, int slot) {
    FILE *f=fopen(path,"rb");
    if (!f) return;
    uint16_t h[6], pal[256];
    char magic[4];
    void *pixels=NULL;
    size_t size=0;
    size_t dma_size=0;   /* size rounded up to whole 32-byte DMA units */
    if (!read_exact(f,magic,4) || memcmp(magic,"DCLG",4) || !read_exact(f,h,sizeof(h)) || h[4]>2 || h[5]>(h[4]==1 ? 16 : 256) || !h[0] || !h[1] || h[0]>1024 || h[1]>1024 || h[0]&(h[0]-1) || h[1]&(h[1]-1) || !h[2] || !h[3] || h[2]>h[0] || h[3]>h[1] || !read_exact(f,pal,h[5]*2u)) printf("SCENE: %s is not a logo\n",path);
    else {
        size=(size_t)h[0]*h[1]*(h[4]==0 ? 16u : h[4]==1 ? 4u : 8u)/8u;
        dma_size=sh4der_pvrx_dma_round((uint32_t)size);
        pixels=memalign(32,dma_size);
        if (pixels && !read_exact(f,pixels,size)) { free(pixels); pixels=NULL; }
        if (pixels && dma_size>size)
            dce_memset((uint8_t *)pixels+size,0,dma_size-size);
    }
    fclose(f);
    if (!pixels) return;
    l->data=pvr_mem_malloc(dma_size);
    if (!l->data) printf("SCENE: no VRAM for %s (%lu KB)\n",path,(unsigned long)(size/1024));
    else if (vram_copy(l->data,pixels,(uint32_t)dma_size)!=VRAM_COPY_DONE) {
        printf("SCENE: %s did not copy to VRAM\n",path);
        pvr_mem_free(l->data);
        l->data=NULL;
    } else {
        const int bank4=slot ? 61 : 63, bank8=slot ? 2 : 3;
        if (h[4]) {
            const int first=h[4]==1 ? bank4*16 : bank8*256;
            pvr_set_pal_format(PVR_PAL_ARGB4444);
            for (unsigned i=0; i<h[5]; i++) pvr_set_pal_entry(first+i,pal[i]);
        }
        pvr_poly_cxt_t c;
        pvr_poly_cxt_txr(&c,PVR_LIST_TR_POLY,h[4]==0 ? PVR_TXRFMT_ARGB4444|PVR_TXRFMT_NONTWIDDLED : h[4]==1 ? PVR_TXRFMT_PAL4BPP|PVR_TXRFMT_4BPP_PAL(bank4) : PVR_TXRFMT_PAL8BPP|PVR_TXRFMT_8BPP_PAL(bank8),h[0],h[1],l->data,PVR_FILTER_BILINEAR);
        c.gen.culling=PVR_CULLING_NONE;
        c.depth.write=PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&l->header,&c);
        l->art_w=h[2]; l->art_h=h[3];
        l->u=(float)h[2]/(float)h[0]; l->v=(float)h[3]/(float)h[1];
    }
    vram_free(pixels);
}

/* No flare on anything short: the title is whole without it. */
static void load_flare(FILE *f) {
    uint32_t first;
    flare=memalign(32,sizeof(*flare));
    if (!flare) return;
    dce_memset(flare,0,sizeof(*flare));
    int good=read_exact(f,&first,sizeof(first)) && first+FLARE_BITMAPS<=texture_count && read_exact(f,flare->direction,sizeof(flare->direction)) && read_exact(f,flare->row,sizeof(flare->row));
    for (int i=0; good && i<FLARE_ROWS; i++) good=(flare->row[i].rgb_bitmap>>24)<FLARE_BITMAPS;
    if (!good) { free(flare); flare=NULL; return; }
    for (int i=0; i<FLARE_BITMAPS; i++) make_header(&flare->header[i],&textures[first+i],4);
}

/* 0: the file stops being read, no sheen; the title is whole without it. */
static int load_sheen(FILE *f) {
    const size_t texture_bytes=MATCAP_SIDE*MATCAP_SIDE*2;
    uint32_t index;
    if (!read_exact(f,&index,sizeof(index)) || index>=part_count) return 0;
    const part_t *p=&parts[index];
    sheen=memalign(32,sizeof(*sheen)+p->count*(sizeof(shz_vec3_t)+sizeof(uint32_t)));
    uint16_t *texels=memalign(32,texture_bytes);
    pvr_ptr_t texture=sheen && texels ? pvr_mem_malloc(texture_bytes) : NULL;
    if (!texture || !read_exact(f,sheen->normal,p->count*sizeof(shz_vec3_t))) {
        if (texture) pvr_mem_free(texture);
        free(sheen); sheen=NULL;
        free(texels);
        printf("SCENE: no sheen\n");
        return 0;
    }
    matcap_texture(texels,MATCAP_SIDE);
    const int copied=vram_copy(texture,texels,(uint32_t)texture_bytes);
    vram_free(texels);
    if (copied!=VRAM_COPY_DONE) {
        pvr_mem_free(texture);
        free(sheen);
        sheen=NULL;
        printf("SCENE: no sheen, its texture did not copy to VRAM\n");
        return 0;
    }
    texture_t t={texture,MATCAP_SIDE,MATCAP_SIDE,1};
    make_header(&sheen->header,&t,1);
    sheen->texture=texture;
    sheen->part=p;
    sheen->colour=(uint32_t *)&sheen->normal[p->count];
    return 1;
}

/* the level banners: the frame sink asks for them while a page shows one; a set loads only with the scene (no scene, no banners) */
static int banner_load(int set) { return scene_ready() ? menu_banner_load(set) : 0; }
static void banner_free(void) { menu_banner_free(); menu_frame_banner_forget(); }
static int banner_has(int set, int id) { return menu_banner_header(set, id) != NULL; }
static const menu_frame_banners_t banner_owner = { banner_load, banner_free, banner_has };

int scene_init(void) {
    menu_frame_set_banners(&banner_owner);
    ui_texture=pvr_mem_malloc(UI_BYTES);
    if (!ui_texture) return -1;
    upload=memalign(32,UI_BYTES);
    if (!upload) {
        printf("SCENE: no main RAM for the %u KB menu upload buffer\n",(unsigned)(UI_BYTES/1024));
        pvr_mem_free(ui_texture);
        ui_texture=NULL;
        return -1;
    }
    shz_memset8(upload,0,UI_BYTES);
    texture_t ui={ui_texture,1024,512};
    make_header(&ui_header,&ui,3);
    ui_uploaded=0;
    ui_first=0;   /* video memory holds nothing yet: the first upload sends every row */
    ui_last=UI_H;
    ui_notes=0;
    {   /* the selected row's glow: a flat translucent quad under the frame (scene_set_glow) */
        pvr_poly_cxt_t c;
        pvr_poly_cxt_col(&c,PVR_LIST_TR_POLY);
        c.gen.culling=PVR_CULLING_NONE;
        c.depth.write=PVR_DEPTHWRITE_DISABLE;
        pvr_poly_compile(&glow_header,&c);
    }
    load_logo("/cd/logo.argb",&logo,0);
    load_logo("/cd/logo_title.argb",&logo_title,1);   /* the title page's own art, when the disc has it */
    FILE *f=fopen("/cd/scene.bin","rb");
    if (!f) return 0;
    uint32_t header[4];
    if (!read_exact(f,header,sizeof(header)) || memcmp(header,"DCS1",4) ||
        !header[1] || header[1]>16 || !header[2] || header[2]>16 ||
        !header[3] || header[3]>32) goto bad;
    texture_count=header[1]; part_count=header[2]; step_count=header[3];
    if (!read_exact(f,current,sizeof(current)) ||
        !read_exact(f,steps,step_count*sizeof(step_t))) goto bad;
    for (unsigned i=0;i<step_count;++i) {
        if (!finite_float(steps[i].duration) || !finite_float(steps[i].delay) ||
            steps[i].duration<=0 || steps[i].delay<=0) goto bad;
        for (int j=0;j<7;++j) if (!finite_float(steps[i].camera[j])) goto bad;
    }
    if (steps[0].delay>2.0f) steps[0].delay=2.0f;   /* Halo: DCE DEPARTURE: the ring_loop script sleeps 200 ticks, 6.67 s, on every step (extract-menu-graphics.py); step 0 at 2 s, every lap 4.67 s shorter */
    dce_memcpy(start,current,sizeof(start));
    for (unsigned i=0;i<texture_count;++i) {
        uint32_t dim[2];
        if (!read_exact(f,dim,sizeof(dim)) || dim[0]>>16>1 || !read_texture(f,&textures[i],dim[0]&0xffff,dim[1])) goto bad;
        textures[i].format=dim[0]>>16;
    }
    for (unsigned i=0;i<part_count;++i) {
        part_t *p=&parts[i];
        uint32_t values[4];
        if (!read_exact(f,values,sizeof(values))) goto bad;
        p->texture=values[0]; p->blend=values[1]; p->count=values[2]; p->indices_count=values[3];
        if (p->texture>=texture_count || p->blend>3 || !p->count || p->count>20000 ||
            p->indices_count>120000 || p->indices_count%3) goto bad;
        p->vertices=malloc(p->count*sizeof(vertex_t));
        if (p->count>camera_capacity) {
            vertex_t *scratch=realloc(camera_vertices,p->count*sizeof(vertex_t));
            if (!scratch) goto bad;
            camera_vertices=scratch; camera_capacity=p->count;
        }
        p->indices=malloc(p->indices_count*sizeof(uint16_t));
        if (!p->vertices || !p->indices || !read_exact(f,p->vertices,p->count*sizeof(vertex_t)) ||
            !read_exact(f,p->indices,p->indices_count*sizeof(uint16_t))) goto bad;
        for (unsigned j=0;j<p->indices_count;++j) if (p->indices[j]>=p->count) goto bad;
        p->sky=1;
        for (unsigned j=0;j<p->count && p->sky;++j) {
            const vertex_t *v=&p->vertices[j];
            if (shz_mag_sqr3f(v->x,v->y,v->z)<SKY_RADIUS*SKY_RADIUS) p->sky=0;
        }
        if (p->sky) p->sky=++sky_parts;
        make_header(&p->header,&textures[p->texture],p->blend);
    }
    {
        char magic[4];
        uint16_t pal[16];
        uint8_t star[512] __attribute__((aligned(32)));
        int tail=read_exact(f,magic,4);
        if (tail && !memcmp(magic,"DCFL",4)) { load_flare(f); tail=read_exact(f,magic,4); }
        if (tail && !memcmp(magic,"DCSH",4)) tail=load_sheen(f) && read_exact(f,magic,4);
        if (tail && !memcmp(magic,"DCGL",4) && read_exact(f,glint_point,sizeof(glint_point)) && read_exact(f,pal,sizeof(pal)) && read_exact(f,star,sizeof(star))
            && finite_float(glint_point[0]) && finite_float(glint_point[1])
            && finite_float(glint_point[2]) && (glint_data=pvr_mem_malloc(sizeof(star)))
            && glint_copied(star,sizeof(star))) {
            pvr_set_pal_format(PVR_PAL_ARGB4444);
            for (int i=0; i<16; i++) pvr_set_pal_entry(496+i,pal[i]);
            pvr_poly_cxt_t c;
            pvr_poly_cxt_txr(&c,PVR_LIST_TR_POLY,PVR_TXRFMT_PAL4BPP|PVR_TXRFMT_4BPP_PAL(31),32,32,glint_data,PVR_FILTER_BILINEAR);
            c.gen.culling=PVR_CULLING_NONE;
            c.depth.write=PVR_DEPTHWRITE_DISABLE;
            c.blend.src=PVR_BLEND_ONE;c.blend.dst=PVR_BLEND_ONE;
            pvr_poly_compile(&glint_header,&c);
        }
    }
    fclose(f);
    loaded=1;
    printf("SCENE: loaded, %lu KB VRAM free\n",(unsigned long)(pvr_mem_available()/1024));
    return 0;
bad:
    printf("SCENE: scene.bin not loaded, the static backdrop is used (%lu KB VRAM free)\n",(unsigned long)(pvr_mem_available()/1024));
    fclose(f);
    unload_scene();
    return 0;
}

void scene_shutdown(void) {
    /* Frees every PVR texture so a level can use the VRAM; scene_init() brings the menu back. */
    unload_scene();
    banner_free();   /* F-MENU-BANNERS: the level banners (video memory) and their request go before a level loads */
    /* OUTPOST's briefing picture (outpost_story_art.h) goes with the menu's video memory */
    if (osa_menu_release)
        osa_menu_release();
    if (logo.data) pvr_mem_free(logo.data);
    logo.data=NULL;
    if (logo_title.data) pvr_mem_free(logo_title.data);
    logo_title.data=NULL;
    if (ui_texture) pvr_mem_free(ui_texture);
    ui_texture=NULL;
    vram_free(upload);   /* F1: the 962 KB RAM copy goes with the menu */
    upload=NULL;
    ui_uploaded=0;
    ui_small=0;
    ui_small_us=0;
    timing_started=0; step_index=0;
}

int scene_ready(void) { return loaded; }
int scene_logo_ready(void) { return logo.data!=NULL; }

/* The ring_loop script's camera_set / sleep pairs through OpenCE's observer (src/cam_observer.h, camera/observer.c): each camera_set is a command the
 * camera eases to from where it is and how fast it moves, never from rest (the per-step smoothstep stalled at every keyframe). The transition is in
 * whole seconds (camera_scripting.c :283 camera_time = (short)ticks / 30). Angles are the point's, read with set_camera's convention as before. */
static cam_observer_t title_obs;
static uint64_t title_last;
/* F-TITLE-PITCH (2026-11-03, Gouache GOOD; DEPARTURE from the ring_loop framing): the camera looks up this many degrees on every frame of the path, after the observer
 * (its commands and easing unchanged). The ring drops out from under the logo, the sun crosses fully in frame (3.5 s a lap, was 1.5 s half cut at the edge). 0: the Xbox's. */
#ifndef TITLE_PITCH_DEG
#define TITLE_PITCH_DEG 7
#endif

static void title_command(const float p[7], float seconds) {
    cam_obs_params_t t;
    dce_memset(&t,0,sizeof(t));
    dce_memcpy(t.focus,p,12);t.fov=p[6];
    cam_obs_axes(p[3],p[4],p[5],t.forward,t.up);
    cam_observer_command(&title_obs,&t,shz_floorf(seconds),0);
}

static void update_camera(uint64_t now) {
    if (!timing_started) {
        step_started=now; timing_started=1; title_last=now; step_index=0;
        cam_observer_reset(&title_obs);
        title_command(start,0.0f);                       /* the uicam point: the first command jumps */
        title_command(steps[0].camera,steps[0].duration);
    }
    float elapsed=(now-step_started)*0.001f;
    step_t *step=&steps[step_index];
    while (elapsed>=step->delay) {   /* the sleep ran out: the next camera_set */
        step_started+=(uint64_t)(step->delay*1000);
        step_index=(step_index+1)%step_count;
        step=&steps[step_index];
        title_command(step->camera,step->duration);
        elapsed=(now-step_started)*0.001f;
    }
    cam_observer_update(&title_obs,(now-title_last)*0.001f);
    title_last=now;
    float f[3],u[3];
    cam_observer_result(&title_obs,current,f,u,&current[6]);
    cam_obs_angles(f,u,&current[3],&current[4],&current[5]);
#if TITLE_PITCH_DEG
    current[4]+=(float)TITLE_PITCH_DEG*(3.14159265f/180.0f);
#endif
}

static float right_axis[3],up_axis[3],forward_axis[3],focal;
static shz_mat3x4_t camera_matrix;
static float x_off=0;       /* scene_set_frame_offset */
static float x_squeeze=1;   /* video_xsq of the shape (0.75 on 16:9): wide content squeezed into the 4:3 frame (the TV stretches it back) */
static vertex_t camera_vertex(vertex_t v) {
    shz_vec3_t p=shz_xmtrx_transform_point3(shz_vec3_init(v.x,v.y,v.z));
    vertex_t out={p.x,p.y,p.z,v.u,v.v};
    return out;
}

static vertex_t intersection(vertex_t a,vertex_t b) {
    float t=(0.05f-a.z)*shz_invf(b.z-a.z);
    vertex_t v={shz_lerpf(a.x,b.x,t),shz_lerpf(a.y,b.y,t),0.05f,
                shz_lerpf(a.u,b.u,t),shz_lerpf(a.v,b.v,t)};
    return v;
}

static void triangle(vertex_t *v,int blend,uint32_t sky,const uint32_t *colour) {
    pvr_vertex_t out;
    out.argb=0xffffffff;out.oargb=0;
    for (int i=0;i<3;++i) {
        if (colour) out.argb=colour[i];
        float inv=shz_invf_fsrra(v[i].z); /* clipped to positive near depth */
        out.flags=i==2 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        out.x=x_off+320+v[i].x*inv*focal*x_squeeze;
        out.y=240-v[i].y*inv*focal;
        if (sky) {
            float k=inv*SKY_SCALE;
            out.z=(k<SKY_INV_MAX*1.6f ? k : SKY_INV_MAX*1.6f)*(float)sky*SKY_Z_UNIT;
        } else out.z=inv*(blend==2 ? 1.0001f : blend==SHEEN_BLEND ? 1.00005f : 1);
        out.u=v[i].u;out.v=v[i].v;
        pvr_prim(&out,sizeof(out));
    }
}

static void draw_part(part_t *p) {
    shz_xmtrx_load_3x4(&camera_matrix);
    for (unsigned i=0;i<p->count;++i) camera_vertices[i]=camera_vertex(p->vertices[i]);
    pvr_prim(&p->header,sizeof(p->header));
    for (unsigned i=0;i<p->indices_count;i+=3) {
        vertex_t input[3],clipped[4];
        for (int j=0;j<3;++j) input[j]=camera_vertices[p->indices[i+j]];
        int count=0;
        vertex_t last=input[2];
        for (int j=0;j<3;++j) {
            vertex_t cur=input[j];
            if ((cur.z>=0.05f)!=(last.z>=0.05f)) clipped[count++]=intersection(last,cur);
            if (cur.z>=0.05f) clipped[count++]=cur;
            last=cur;
        }
        if (count>=3) triangle(clipped,p->blend,p->sky,NULL);
        if (count==4) {
            vertex_t second[3]={clipped[0],clipped[2],clipped[3]};
            triangle(second,p->blend,p->sky,NULL);
        }
    }
}

static void quad(pvr_poly_hdr_t *header,float x,float y,float w,float h,float u,float v,float z,uint32_t argb) {
    if(w==0.0f || h==0.0f) return;   /* the RT audit: a quad with no width or height (a glint scaled or faded to 0) has no area, and a real PVR draws it as a line */
    pvr_vertex_t p={0};
    p.argb=argb;p.z=z;
    pvr_prim(header,sizeof(*header));
    p.flags=PVR_CMD_VERTEX;p.x=x;p.y=y;p.u=0;p.v=0;pvr_prim(&p,sizeof(p));
    p.x=x+w;p.u=u;pvr_prim(&p,sizeof(p));
    p.x=x;p.y=y+h;p.u=0;p.v=v;pvr_prim(&p,sizeof(p));
    p.flags=PVR_CMD_VERTEX_EOL;p.x=x+w;p.u=u;pvr_prim(&p,sizeof(p));
}

/* The hull's lit vertices: view space reflection into the armour picture, faded by facing. camera_vertices keeps the part's uv here. */
static void draw_sheen(void) {
    const part_t *h=sheen->part;
    shz_xmtrx_load_3x4(&camera_matrix);
    for (unsigned i=0;i<h->count;++i) {
        vertex_t *o=&camera_vertices[i];
        *o=camera_vertex(h->vertices[i]);
        const uint32_t g=(uint32_t)(matcap_sheen(shz_xmtrx_transform_vec3(sheen->normal[i]),shz_vec3_init(o->x,o->y,o->z),&o->u,&o->v)*SHEEN_GAIN*255.0f+0.5f);
        sheen->colour[i]=0xff000000u|g<<16|g<<8|g;
    }
    pvr_prim(&sheen->header,sizeof(sheen->header));
    for (unsigned i=0;i<h->indices_count;i+=3) {
        const uint16_t *t=&h->indices[i];
        vertex_t v[3]={camera_vertices[t[0]],camera_vertices[t[1]],camera_vertices[t[2]]};
        const uint32_t c[3]={sheen->colour[t[0]],sheen->colour[t[1]],sheen->colour[t[2]]};
        if (v[0].z<0.05f || v[1].z<0.05f || v[2].z<0.05f || !((c[0]|c[1]|c[2])&255)) continue;
        triangle(v,SHEEN_BLEND,0,c);
    }
}

static void draw_glint(void) {
    shz_vec3_t p=shz_vec3_dot3(shz_vec3_init(glint_point[0]-current[0],glint_point[1]-current[1],glint_point[2]-current[2]),
        shz_vec3_init(right_axis[0],right_axis[1],right_axis[2]),shz_vec3_init(up_axis[0],up_axis[1],up_axis[2]),shz_vec3_init(forward_axis[0],forward_axis[1],forward_axis[2]));
    if (p.z<0.05f) return;
    const float inv=shz_invf_fsrra(p.z),x=x_off+320+p.x*inv*focal*x_squeeze,y=240-p.y*inv*focal,w=16*x_squeeze;
    if (x<-w || x>640+w || y<-16 || y>496) return;
    quad(&glint_header,x-w,y-16,2*w,32,1,1,inv*1.002f,0xffffffff);   /* the anchor is on the hull, whose 1/z is the same: a hair in front */
}

/* The occlusion test counts the box's pixels that pass against the whole box, off screen ones never pass (rasterizer_xbox_widgets.c:944-987, rasterizer_lights.c:660-672): on this path the ring never covers
 * the box (host, every 0.1 s of a lap: within .012 of the clipped box), so the clipped box is the whole test, about 1.6 s a lap, top edge to right edge, peak .63. Up a quarter, down half a 30 Hz tick, none at once. */
static void draw_flare(uint64_t now) {
    const shz_vec3_t p=shz_vec3_dot3(shz_vec3_init(flare->direction[0],flare->direction[1],flare->direction[2]),
        shz_vec3_init(right_axis[0],right_axis[1],right_axis[2]),shz_vec3_init(up_axis[0],up_axis[1],up_axis[2]),shz_vec3_init(forward_axis[0],forward_axis[1],forward_axis[2]));
    const float ticks=(float)(now-flare->last)*0.03f;
    flare->last=now;
    float x=0,y=0,latest=0;
    if (p.z>0.0f) {
        const float inv=shz_invf(p.z),r=FLARE_OCCLUSION*focal;
        x=p.x*inv*focal; y=p.y*inv*focal;
        latest=shz_fmaxf(shz_fminf(x+r,320.0f)-shz_fmaxf(x-r,-320.0f),0.0f)*shz_fmaxf(shz_fminf(y+r,240.0f)-shz_fmaxf(y-r,-240.0f),0.0f)*shz_invf(4.0f*r*r);
    }
    if (!(latest>0.0f)) { flare->shown=0.0f; return; }
    flare->shown+=(latest-flare->shown)*ticks*shz_invf(ticks+(latest>flare->shown ? 3.0f : 1.0f));
    for (int i=0;i<FLARE_ROWS;i++) {
        const flare_row_t *row=&flare->row[i];
        const float m=1.0f-2.0f*row->position,h=row->half*focal,w=h*x_squeeze;
        quad(&flare->header[row->rgb_bitmap>>24],x_off+320+x*m*x_squeeze-w,240-y*m-h,2*w,2*h,1,1,FLARE_Z,((uint32_t)(row->alpha*flare->shown*255.0f+0.5f)<<24)|(row->rgb_bitmap&0xffffff));
    }
}

void scene_set_frame_offset(float x) { x_off=x; }
void scene_set_glow(int on,int x,int y,int w,int h) { glow_on=on;glow_x=x;glow_y=y;glow_w=w;glow_h=h; }
void scene_set_wash(int mode) { wash_mode=mode; }

/* corners top left, top right, bottom left, bottom right; z 900: over the ring and the briefing picture, under the glow (940) and the frame (1000) */
static void wash_quad(const float x[4],const float y[4],const uint32_t c[4]) {
    pvr_prim(&glow_header,sizeof(glow_header));
    pvr_vertex_t v={0};
    v.z=900.0f;
    for (int k=0;k<4;++k) {
        v.flags=k==3 ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
        v.x=x[k];v.y=y[k];v.argb=c[k];
        pvr_prim(&v,sizeof(v));
    }
}

/* to the screen's own edges (0..768: past the frame's squeezed sides in widescreen; the PVR clips it), the ramp's end squeezed with the frame */
static void draw_wash(float x_hold,float x_end,float band_x) {
    const uint32_t ink=mw_wash_theme->wash_rgb,edge=((uint32_t)mw_wash_theme->vignette<<24)|ink;
    if (wash_mode==MW_WASH_ALL) {
        const uint32_t c=(MW_WASH_FULL<<24)|ink,cs[4]={c,c,c,c};
        wash_quad((const float[4]){0,768,0,768},(const float[4]){0,0,480,480},cs);
    } else {
        const uint32_t c=((uint32_t)mw_wash_theme->wash_peak<<24)|ink,cs[4]={c,ink,c,ink};
        const uint32_t flat[4]={c,c,c,c};
        wash_quad((const float[4]){0,x_hold,0,x_hold},(const float[4]){0,0,480,480},flat);
        wash_quad((const float[4]){x_hold,x_end,x_hold,x_end},(const float[4]){0,0,480,480},cs);
        const uint32_t a=((uint32_t)mw_wash_theme->band_alpha<<24)|MW_BAND_RGB,as[4]={a,a,a,a};
        if (mw_wash_theme->band_alpha) wash_quad((const float[4]){band_x+150,band_x+210,band_x-150,band_x-90},(const float[4]){0,0,480,480},as);
    }
    const uint32_t top[4]={edge,edge,ink,ink},bottom[4]={ink,ink,edge,edge};
    wash_quad((const float[4]){0,768,0,768},(const float[4]){0,0,MW_VIGNETTE_H,MW_VIGNETTE_H},top);
    wash_quad((const float[4]){0,768,0,768},(const float[4]){480-MW_VIGNETTE_H,480-MW_VIGNETTE_H,480,480},bottom);
}
void scene_hold_ui(void) { ui_hold=1; }

/* 1 when a frame row and its RAM copy hold the same texels: both 32-byte aligned, compared
   32 B at a time. No SH4ZAM or KOSMOS Maths routine compares memory. */
static int ui_row_same(const uint16_t *a, const uint16_t *b) {
    const uint32_t *x = (const uint32_t *)a;
    const uint32_t *y = (const uint32_t *)b;
    for (unsigned i = 0; i < UI_ROW_BYTES / 4u; i += UI_BLOCK_WORDS) {
        uint32_t diff = 0;
        for (unsigned k = 0; k < UI_BLOCK_WORDS; k++)
            diff |= x[i + k] ^ y[i + k];
        if (diff)
            return 0;
    }
    return 1;
}

static void ui_row_changed(unsigned row) {
    if (row < ui_first)
        ui_first = row;
    if (row > ui_last)
        ui_last = row;
}

/* The new frame's changed rows into the RAM copy (the frame is a memalign(32) buffer). */
static void ui_stage(const uint16_t *ui) {
    const int aligned = ((uintptr_t)ui % 32u) == 0;
    for (unsigned y = 0; y < UI_H; y++) {
        uint16_t *to = upload + y * UI_PITCH;
        const uint16_t *from = ui + y * UI_W;
        if (!aligned) {
            shz_memcpy(to, from, UI_ROW_BYTES);
            ui_row_changed(y);
            continue;
        }
        if (ui_row_same(to, from))
            continue;
        shz_memcpy32(to, from, UI_ROW_BYTES);
        ui_row_changed(y);
    }
}

/* One serial row a page change (capped): its rows and time, and the small uploads before it
   (the title's pulse, a cursor move): how many and the longest. */
static void ui_note(unsigned rows, uint32_t us) {
    if (rows < UI_PAGE_ROWS) {
        ui_small++;
        if (us > ui_small_us)
            ui_small_us = us;
        return;
    }
    if (ui_notes >= UI_NOTES_MAX)
        return;
    ui_notes++;
    printf("SCENE: menu page, %u of %u rows to VRAM in %lu us; before it %lu small uploads, "
           "longest %lu us\n", rows, UI_ROWS, (unsigned long)us, (unsigned long)ui_small,
           (unsigned long)ui_small_us);
    ui_small = 0;
    ui_small_us = 0;
}

/* The changed rows go to video memory by PVR DMA, and the menu waits for the end: a menu
   frame, never a frame of play. A taken channel keeps them for the next frame. */
static void ui_send(uint64_t started) {
    if (ui_first > ui_last || !vram_channel_free())
        return;   /* nothing to send, or a copy still runs: the rows wait */
    const unsigned rows = ui_last - ui_first + 1u;
    const uint32_t offset = ui_first * UI_PITCH_BYTES;
    const int done = vram_copy_part(ui_texture, offset, (const uint8_t *)upload + offset,
                                      rows * UI_PITCH_BYTES);
    if (done == VRAM_COPY_BUSY)
        return;
    if (done != VRAM_COPY_DONE) {
        printf("SCENE: the menu picture did not copy to VRAM\n");
        return;   /* FAILED or STUCK: the rows stay, tried again next frame */
    }
    ui_first = UI_ROWS;
    ui_last = 0;
    ui_note(rows, (uint32_t)(timer_us_gettime64() - started));
}

void scene_render(const uint16_t *ui,int compact_logo,uint64_t now,float xsq) {
    MTP_SCENE_BEGIN();
    x_squeeze=xsq;
    pvr_wait_ready();
    MTP_SCENE_END(MTP_WAIT);
    const uint64_t ui_started = timer_us_gettime64();
    /* an unchanged frame (main.c's page cache) is not compared or uploaded again */
    if (upload && !(ui_hold && ui_uploaded)) {
        ui_stage(ui);
        ui_uploaded=1;
    }
    if (upload)
        ui_send(ui_started);
    ui_hold=0;
    MTP_SCENE_END(MTP_UPLOAD);
    if (loaded) {
        update_camera(now);
        shz_sincos_t ya=shz_sincosf(current[3]),pa=shz_sincosf(current[4]),ra=shz_sincosf(current[5]);
        float cy=ya.cos,sy=ya.sin,cp=pa.cos,sp=pa.sin;
        float cr=ra.cos,sr=ra.sin;
        float r[3]={sy,-cy,0},u[3]={-sp*cy,-sp*sy,cp};
        forward_axis[0]=cp*cy;forward_axis[1]=cp*sy;forward_axis[2]=sp;
        for (int k=0;k<3;++k) {right_axis[k]=r[k]*cr+u[k]*sr;up_axis[k]=u[k]*cr-r[k]*sr;}
        focal=320*shz_invf(shz_tanf(current[6]*0.5f));
        for (int k=0;k<3;++k) {
            camera_matrix.elem[k*3]=right_axis[k];
            camera_matrix.elem[k*3+1]=up_axis[k];
            camera_matrix.elem[k*3+2]=forward_axis[k];
        }
        shz_vec3_t eye=shz_vec3_init(current[0],current[1],current[2]);
        shz_vec3_t offset=shz_vec3_dot3(eye,
            shz_vec3_init(right_axis[0],right_axis[1],right_axis[2]),
            shz_vec3_init(up_axis[0],up_axis[1],up_axis[2]),
            shz_vec3_init(forward_axis[0],forward_axis[1],forward_axis[2]));
        camera_matrix.elem[9]=-offset.x; camera_matrix.elem[10]=-offset.y; camera_matrix.elem[11]=-offset.z;
    }
    pvr_set_zclip(SKY_ZCLIP_SAFE);   /* the background plane under the sky band; pvr_init resets it to 0.0001 */
    MTP_SCENE_END(MTP_PREPARE);
    vram_job_pump();
    pvr_scene_begin();
    ja_glyphs_frame();   /* F-LANG-JA: the glyph pool's line is this frame (the menu text after it) */
    pvr_list_begin(PVR_LIST_OP_POLY);
    if (loaded) for (unsigned i=0;i<part_count;++i) if (!parts[i].blend) draw_part(&parts[i]);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    if (loaded) for (unsigned i=0;i<part_count;++i) if (parts[i].blend) draw_part(&parts[i]);
    if (loaded && sheen) draw_sheen();
    if (loaded && flare) draw_flare(now);
    if (loaded && glint_data && !compact_logo) draw_glint();
    /* the 4:3 overlay keeps its proportions in widescreen: squeezed about the centre so the TV stretch restores it */
    #define SX(x) (x_off+320+((x)-320)*x_squeeze)
    /* OUTPOST BRIEFING: the contract's picture over the ring scene, under the logo,
       the glow and the frame (none on any other page) */
    if (osa_menu_draw)
        osa_menu_draw(x_off,x_squeeze);
    if (wash_mode!=MW_WASH_OFF) draw_wash(SX(mw_wash_theme->wash_hold_x),SX(mw_wash_theme->wash_end_x),SX(340));
    if (logo.data && compact_logo != 2) {   /* MAIN and the panel pages outside a game (menu_draw_logo_shown): bottom right, 288 wide; the title page: its own art, else this one, 576 wide and centred (F-TITLE-LOCKUP) */
        logo_t *l=!compact_logo && logo_title.data ? &logo_title : &logo;
        const float scale=compact_logo ? 288.0f/(float)l->art_w : (float)MW_TITLE_LOGO_W/(float)l->art_w;   /* UI-11: MAIN's logo bottom right, 288 wide (Gouache 2026-11-04): x 336..624, y 352 */
        quad(&l->header,SX(compact_logo ? 336 : MW_TITLE_LOGO_X),compact_logo ? 352 : MW_TITLE_LOGO_Y,(float)l->art_w*scale*x_squeeze,(float)l->art_h*scale,l->u,l->v,1100,0xffffffff);
    }
    if (glow_on) {   /* under the frame (z 1000), where the frame was cleared for it: the page's scrim colour, then the glow, and the row's text on top */
        const float gx=SX(glow_x),gw=glow_w*x_squeeze,gy=(float)glow_y,gh=(float)glow_h;
        const uint32_t colors[2]={MW_SCRIM,((uint32_t)mw_glow_alpha(now)<<24)|MW_ACCENT_RGB};
        for (int k=0;k<2;++k) {
            pvr_prim(&glow_header,sizeof(glow_header));
            pvr_vertex_t v={0};
            v.argb=colors[k];v.z=940.0f+10.0f*(float)k;
            v.flags=PVR_CMD_VERTEX;v.x=gx;v.y=gy;pvr_prim(&v,sizeof(v));
            v.x=gx+gw;pvr_prim(&v,sizeof(v));
            v.x=gx;v.y=gy+gh;pvr_prim(&v,sizeof(v));
            v.flags=PVR_CMD_VERTEX_EOL;v.x=gx+gw;pvr_prim(&v,sizeof(v));
        }
    }
    quad(&ui_header,SX(0),0,640*x_squeeze,480,640.0f/1024,480.0f/512,1000,0xffffffff);
    {   /* the page's level banner (menu_banner.h): over the frame (z 1050), in the rectangle the page left clear of text (menu_draw.c page_campaign) */
        int set,id,bx,by,bw,bh;
        pvr_poly_hdr_t *picture;
        if (menu_frame_banner(&set,&id,&bx,&by,&bw,&bh) && (picture=menu_banner_header(set,id))) quad(picture,SX(bx),(float)by,bw*x_squeeze,(float)bh,1,1,1050,0xffffffff);
    }
    #undef SX
    crt_filter_early(0.0f, 640.0f + 2.0f * x_off, 480.0f, (unsigned)vid_mode->width, (unsigned)vid_mode->height, 0);   /* #199 GRAMPA'S TV: the bleed (it reads the last frame) and the grain; no AA here */
    crt_filter_draw(0.0f, 640.0f + 2.0f * x_off, 480.0f);   /* #155: last, over the frame and the banner (main.c sets the mode; nothing at OFF) */
    pvr_list_finish();
    pvr_scene_finish();
    MTP_SCENE_END(MTP_SUBMIT);
}

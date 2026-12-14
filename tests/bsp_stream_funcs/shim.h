/* Host shim for tests/bsp_stream_test.c: the KOS / PVR pieces the BSP vertex path touches, and the stubs for the heavy level.c functions that
 * draw_chunk only reaches in modes the harness does not drive (glass / env / matcap passes, detail pool, lightmap layer, dynamic lights, ...).
 * test_bsp_stream.py parses this file with the same C splitter it uses for level.c: every name DEFINED here is "provided" and is never extracted
 * from level.c. Add a stub here when a new level.c helper pulls in too much (the extractor says which name it could not close).
 * pvr_dr_target / pvr_dr_commit / pvr_prim append the emitted TA words to bsp_stream[] (32 B each) so the driver can hash or dump them. */
#ifndef BSP_STREAM_SHIM_H
#define BSP_STREAM_SHIM_H
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include <ksma_xform.h>   /* level.c xform_positions runs ksma_xform_vertex32 (its software form on the host: the plain loop) */
#include "sh4der_guard.h"   /* level.c clip_emit: the zero-area guard of the fan (#439, SH4DER-PVR) */
#include "flashlight.h"
#include "detail_fade.h"
#include "texanim.h"
#include "planarfog.h"   /* planarfog_frame_t / planarfog_density / planarfog_colour (level.c pfog_frame + pfog_fill, the a10 fog) */
#include "env_reflect.h"   /* BSP_DETAIL_SPREAD / BSP_DETAIL_SPREAD_MAX (#460: detail_zextra rides the strip send and emit) */
#include "shadow_mesh.h"   /* sm_t: level.c's ws_walk_t (WORLD SERIES capture area) rides in the sliced part; the stream never draws a shadow */

#define DETAIL_PASS 1
#define PVR_CMD_VERTEX 0xe0000000u
#define PVR_CMD_VERTEX_EOL 0xf0000000u
/* 768x480 WIDE (d5c1e95): level.c video_apply sets these from the frame width; the shim owns them (never extracted) and the driver's set_view sets
 * them the way level.c does for a non-wide frame, so an OLD level.c without them and a NEW one with them draw the same frame. */
static float scr_off __attribute__((unused)) = 0.0f, scr_mid __attribute__((unused)) = 320.0f, view_half_w __attribute__((unused)) = 320.0f;
#define PVR_TA_CMD_TXRENABLE (1u << 3)      /* KOS BIT(3): the header is textured (prim_world picks the 64 B or the 32 B two-volume vertex by it) */
#define PVR_TA_CMD_MODIFIERMODE (1u << 6)   /* KOS BIT(6): two-volume modifier mode (prim_world, WORLD SERIES (HIGH)) */
#define PVR_TA_CMD_MODIFIER (1u << 7)       /* KOS BIT(7): the light shaft header */
#define PVR_TA_CMD_CLRFMT (3u << 4)         /* KOS GENMASK(5, 4): the colour format */
#define PVR_TA_CMD_SPECULAR (1u << 2)       /* KOS BIT(2) */
#define PVR_TA_CMD_UVFMT (1u << 0)          /* KOS BIT(0): 16-bit texture coordinates */
#define PVR_CLRFMT_INTENSITY 2u             /* KOS pvr_clrfmt: ARGB packed, 4 floats, intensity */
#define PVR_FOG_TABLE 0   /* KOS pvr_fog_type_t values: prim_world ORs PVR_FOG_VERTEX << 22 into mode2 for enemy ships */
#define PVR_FOG_VERTEX 1
#define PVR_FOG_DISABLE 2
#define PVR_BLEND_ZERO 0
#define PVR_BLEND_ONE 1
#define PVR_BLEND_DESTCOLOR 2
#define PVR_BLEND_SRCALPHA 4
#define PVR_BLEND_INVSRCALPHA 5

typedef struct { uint32_t flags; float x, y, z, u, v; uint32_t argb, oargb; } pvr_vertex_t;
typedef struct { uint32_t cmd, mode1, mode2, mode3; union { struct { uint32_t d1, d2, d3, d4; }; struct { uint32_t mode2_1, mode3_1; }; struct { float a, r, g, b; }; }; } pvr_poly_hdr_t;   /* KOS pvr_header.h: words 4-5 are the modifier inside set (prim_world, WORLD SERIES (HIGH)) */
_Static_assert(sizeof(pvr_vertex_t) == 32 && sizeof(pvr_poly_hdr_t) == 32, "TA words are 32 bytes");
typedef void *pvr_ptr_t;   /* the torch_c_slot_t struct (level.c, extracted with the file's statics) holds the VRAM pointers of its grey maps; never dereferenced here */

/* the emitted stream: a flat array of 32 byte units (vertices and headers, in submission order) */
extern uint8_t *bsp_stream;
extern size_t bsp_stream_len, bsp_stream_cap;
extern uint32_t bsp_stream_hash_a, bsp_stream_hash_b;
extern uint64_t bsp_stream_hash64;
void bsp_stream_push(const void *p, size_t n);

/* poisoned scratch ring: a field the code does not write shows as 0xA5A5A5A5 in the stream, so OLD and NEW must agree on every field */
static pvr_vertex_t bsp_dr_ring[8];
static unsigned bsp_dr_next;
/* KallistiOS's store queue address and KOSMOS Maths' senders that keep it in a register between ksma_sqsend_begin and _end (chunk_strips). Inside such a
 * run every other sender, a header included, would write the queue the run's copy does not know about: the shim aborts on one (the run's fences are
 * complete), and on a begin inside a run or an end or vertex outside one. Each vertex flips bit 5 either way, so the queues alternate as before. */
static uint32_t pvr_dr_addr = 0xe0000000u;
static int bsp_sq_open;
static inline pvr_vertex_t *pvr_dr_target(void) {
    if (bsp_sq_open) abort();
    pvr_dr_addr ^= 32u;
    pvr_vertex_t *v = &bsp_dr_ring[bsp_dr_next++ & 7u];
    memset(v, 0xA5, sizeof(*v));
    return v;
}
static inline void pvr_dr_commit(pvr_vertex_t *v) { bsp_stream_push(v, sizeof(*v)); }
static inline void pvr_prim(const void *p, size_t n) { if (bsp_sq_open) abort(); bsp_stream_push(p, n); }
static inline uint32_t ksma_sqsend_begin(void) { if (bsp_sq_open) abort(); bsp_sq_open = 1; return pvr_dr_addr; }
static inline void ksma_sqsend_end(uint32_t sq) { if (!bsp_sq_open) abort(); bsp_sq_open = 0; pvr_dr_addr = sq; }
static inline uint32_t ksma_sqsend_vtx_oargb(uint32_t sq, uint32_t flags, float x, float y, float z, float u, float v, uint32_t argb, uint32_t oargb) {
    if (!bsp_sq_open) abort();
    const pvr_vertex_t o = { flags, x, y, z, u, v, argb, oargb };
    bsp_stream_push(&o, sizeof(o));
    return sq ^ 32u;
}

#define __attribute_unused__ __attribute__((unused))

/* A STABLE qsort for the compared builds (merge sort). The engine's newlib qsort is not stable: build_chunk_order sorts by box distance and the eye
 * inside several boxes gives d = 0 ties, so when the own-box cull drops chunks from the list the survivors of a tie could come out in another order.
 * The order of equal keys does not change what the PVR draws (see PERF_NOTES) but it changes the emitted stream, so the harness fixes it. */
static void *bsp_sort_tmp;
static size_t bsp_sort_cap;
static void bsp_stable_qsort(void *base, size_t n, size_t sz, int (*cmp)(const void *, const void *)) {
    if (n < 2) return;
    if (n * sz > bsp_sort_cap) { bsp_sort_cap = n * sz; bsp_sort_tmp = realloc(bsp_sort_tmp, bsp_sort_cap); }
    unsigned char *a = base, *b = bsp_sort_tmp;
    for (size_t w = 1; w < n; w *= 2) {   /* bottom up: merge runs of w from a into b, then swap */
        for (size_t lo = 0; lo < n; lo += 2 * w) {
            size_t mid = lo + w < n ? lo + w : n, hi = lo + 2 * w < n ? lo + 2 * w : n, i = lo, j = mid, o = lo;
            while (i < mid && j < hi) {
                if (cmp(a + j * sz, a + i * sz) < 0) { memcpy(b + o * sz, a + j * sz, sz); j++; }
                else { memcpy(b + o * sz, a + i * sz, sz); i++; }
                o++;
            }
            while (i < mid) { memcpy(b + o * sz, a + i * sz, sz); i++; o++; }
            while (j < hi) { memcpy(b + o * sz, a + j * sz, sz); j++; o++; }
        }
        unsigned char *t = a; a = b; b = t;
    }
    if (a != (unsigned char *)base) memcpy(base, a, n * sz);
}
#define qsort bsp_stable_qsort

/* ---- stubs (names defined here are never extracted from level.c) ---- */
struct bsp_chunk_fwd;
static uint32_t h_floor_on;                       /* what flash_active() answers (the driver sets it per frame) */
static inline int flash_active(void) { return (int)h_floor_on; }
static inline int ambient_floor_active(void) { return (int)h_floor_on; }   /* F-AMBIENT-FLOOR: the driver still draws both, OLD and NEW alike */
/* heavy passes draw_chunk only reaches in modes the harness does not drive (glass reflection 3/4, wall matcap 2, world env 1) */
static void xform_glass_chunk(const void *c, const void *src, int sphere) { (void)c; (void)src; (void)sphere; abort(); }
static void xform_world_matcap_chunk(const void *c, const void *src, int medium) { (void)c; (void)src; (void)medium; abort(); }
static void xform_world_env_chunk(const void *c, const void *src) { (void)c; (void)src; abort(); }
static void detail_store(const void *c) { (void)c; }                       /* material_detail_texture is NULL in the harness: draw_chunk never calls it */
static void dyn_chunk(const void *c, const void *src) { (void)c; (void)src; }   /* dyn_lights_on is 0 */
static void head_simple_chunk(const void *c, const void *src) { (void)c; (void)src; }   /* #177: no Warthog lamp in this harness, head_simple_on is 0 */
/* Cortana's chest light (F-CORTANA-CHEST-LIGHT, 2d74392c): off in this harness, like the dynamic lights (she is not in the stream). The hooks draw_chunk / xform_chunk carry are no-ops here. */
#define CHEST_PREPARE(c) ((void)0)
#define CHEST_CHUNK(c, src) ((void)0)
#define CHEST_NEEDED 0
#define CHEST_RESET() ((void)0)
static int lm_take(const void *c) { (void)c; return 0; }                   /* no lightmap layer */
static void lm_layer_fill(const void *c) { (void)c; }                      /* lm_uv_mode is 0 */
static int screen_rect(const float (*q)[3], int n, float *r) { (void)q; (void)n; (void)r; return 0; }   /* portal_rects_on is 0: chunk_in_view never asks */
#include "bsp_spike.h"   /* BS_PARTS: level.c's VERBOSE BSP counters (bsd_part) */
static uint64_t timer_us_gettime64(void) { return 0; }   /* KOS timer: bsd_on is 0, the BSP view's timers are never read */

#define VIDEO_REFL_OFF 0
#define VIDEO_REFL_BASIC 1
#define VIDEO_REFL_MEDIUM 2
#define VIDEO_REFL_FULL 3
#endif

#ifndef MENU_DBG_TORCH_INT_OFF
#define MENU_DBG_TORCH_INT_OFF 33554432u   /* menu.h: the torch intensity debug bit; off in this test */
#endif
#define firefight_mode 0   /* level.c: FIREFIGHT off; the campaign BSPs draw here */
/* level.c keeps these in an #if with a macro in the other branch; the extractor takes both,
 * so the shim owns them (the campaign build's variables). */
static uint8_t shaft_run __attribute__((unused));
static uint8_t tint_run __attribute__((unused));
#ifndef MENU_DBG_LIFT_OFF
#define MENU_DBG_LIFT_OFF 2048u
#endif
#ifndef MENU_DBG_VIS_OFF
#define MENU_DBG_VIS_OFF 1024u   /* menu.h: the VIDEO TOOLS vis-off debug bit level.c tests when it picks the chunk visibility cell */
#endif

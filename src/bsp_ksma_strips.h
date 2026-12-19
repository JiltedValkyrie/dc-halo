/* The base pass of a Halo 2 arena's world through KOSMOS Maths: the strip walk
   (ksma_strips_send) and the cut triangles' fans (ksma_strips_fan_send), both straight into the
   store queues. The stream is chunk_strips' SM_BASE stream: the same tests, order and words,
   but a cut piece's x and y can be 1 ulp from emit's (the fan projects as the walk does, so a
   corner a strip and a piece share gets the same words). Multiplayer only; included by level.c
   after chunk_strips. A PARITYTEST image checks both against level.c's own rules on its first
   chunks after a map change, and swaps the walk on and off each CPERF window. */
#ifndef DCE_BSP_KSMA_STRIPS_H
#define DCE_BSP_KSMA_STRIPS_H

#include <ksma_strips.h>

#define KS_RESERVE 6u              /* chunk_strips stops when 6 list vertices are left */
_Static_assert(LIST_VERTEX_BUDGET - KS_RESERVE <= 32768, "the walk's budget is 16 bits");
#define KS_CHECK_CHUNKS 48u        /* chunks the PARITYTEST check compares after each load */
#define KS_CHECK_VERTS 512u        /* a checked chunk: at most 170 indices (3 x 170 <= 512) */
#define KS_CHECK_CLIPS 128u        /* the most cut triangles one checked chunk hands back */

static uint8_t ks_arena;           /* this frame's map is a Halo 2 arena */
static uint8_t ks_ab_off;          /* PARITYTEST: the walk left off for this CPERF window */
static unsigned ks_map = ~0u;      /* the map ks_arena was worked out for */

static int mp_hosted_arena(void);
#if SERIAL_VERBOSE
static void ks_check_reset(void);
#endif

/* Once a frame (render_world): is the walk on for this map. */
static void ks_frame(void) {
    const unsigned map = map_current();
    if (map != ks_map) {
        ks_map = map;
        ks_arena = (uint8_t)mp_hosted_arena();
        mesh_frame(ks_arena);
#if SERIAL_VERBOSE
        ks_check_reset();
#endif
    }
}

/* clip_emit's cut of one triangle (near plane, then the guard band), the polygon into poly.
   Returns its vertex count, 0 when nothing is left. A copy, so the campaign's clip_emit
   compiles as it did; fold the two together once this path is kept. */
static int ks_clip_poly(const float *p0, const float *p1, const float *p2,
                        float poly[8][XF_CLIP_STRIDE]) {
    const float *in[3] = { p0, p1, p2 };
    float tmp[8][XF_CLIP_STRIDE];
    int count = 0;
    const float *last = in[2];
    for (int j = 0; j < 3; j++) {
        const float *cur = in[j];
        const int last_in = last[2] >= near_z;
        const int cur_in = cur[2] >= near_z;
        if (last_in != cur_in) {
            const float t = (near_z - last[2]) * shz_invf(cur[2] - last[2]);
            for (int k = 0; k < clip_floats; k++)
                poly[count][k] = shz_lerpf(last[k], cur[k], t);
            poly[count][2] = near_z;
            count++;
        }
        if (cur_in)
            dce_memcpy(poly[count++], cur, (size_t)clip_floats * sizeof(float));
        last = cur;
    }
    if (count < 3)
        return 0;
    const float kx = GUARD * frustum_x;
    const float ky = GUARD * frustum_y;
    int inside = 1;
    for (int i = 0; i < count; i++) {
        const float z = poly[i][2];
        if (shz_fabsf(poly[i][0]) > kx * z || shz_fabsf(poly[i][1]) > ky * z)
            inside = 0;
    }
    if (inside)
        return count;
    count = clip_side(poly, count, tmp, 0, 1.0f, kx);
    if (count >= 3)
        count = clip_side(tmp, count, poly, 0, -1.0f, kx);
    if (count >= 3)
        count = clip_side(poly, count, tmp, 1, 1.0f, ky);
    if (count >= 3)
        count = clip_side(tmp, count, poly, 1, -1.0f, ky);
    return count >= 3 ? count : 0;
}

/* The walk takes a base pass only where emit's extras are off. */
static int ks_live(void) {
    if (!ks_arena || ks_ab_off || ta_mod2)
        return 0;
    return !(detail_imax > 0.0f) && !(detail_offset_n > 0.0f);
}

/* emit's offset colour for a cut piece, the same for every corner while ks_live holds. */
static uint32_t ks_piece_oargb(void) {
    if (bump_parameters)
        return bump_parameters;
    if (si_oargb)
        return si_oargb;
    return ship_fog_oargb;
}

/* emit's colour word for a corner of a cut piece. */
static uint32_t ks_piece_argb(const float *v) {
    if (clip_floats != XF_CLIP_STRIDE)
        return pack_color(v);
    return pack_rgb((uint32_t)(v[XF_STRIDE] + 0.5f) << 24, v[5], v[6], v[7]);
}

/* The walk's context for this chunk: chunk_strips' SM_BASE constants. */
static void ks_setup(ksma_strips_t *s, int cull, uint8_t reject) {
    s->xf = xf;
    s->codes = xf_out;
    s->argb = xf_argb;
    s->oargb = bump_parameters;
    s->sx = scr_sx;
    s->sy = scr_sy;
    s->cx = scr_cx;
    s->cy = scr_cy;
    s->zs = strip_z_scale;
    s->reject_mask = reject;
    s->clip_mask = OUT_NEAR | OUT_GUARD;
    s->cull = cull ? 1u : 0u;
}

/* The fans' context: the walk's projection with emit's depth scale and offset colour. */
static void ks_fan_setup(ksma_strips_t *f, const ksma_strips_t *s) {
    *f = *s;
    f->zs = emit_z_scale;
    f->oargb = ks_piece_oargb();
}

/* One cut piece: its fan's colours and the mask of triangles with area, as clip_emit tests
   them. Returns the kept triangles. */
static unsigned ks_piece(float poly[8][XF_CLIP_STRIDE], int n, uint32_t argb[8],
                         uint32_t *keep) {
    unsigned kept = 0;
    *keep = 0;
    for (int i = 0; i < n; i++)
        argb[i] = ks_piece_argb(poly[i]);
    for (int i = 1; i + 1 < n; i++) {
        if (!sh4der_tri_area_ok(poly[0], poly[i], poly[i + 1], near_z, SH4DER_GUARD_MIN_AREA2))
            continue;
        *keep |= 1u << (i - 1);
        kept++;
    }
    return kept;
}

/* emit's budget and counts for the kept triangles. */
static void ks_count_piece(unsigned kept) {
    for (unsigned k = 0; k < kept; k++)
        verts_left = verts_left > 3 ? verts_left - 3 : 0;
    frame_vertices += 3 * kept;
    frame_triangles += kept;
}

/* The corners of a handed-back triangle, with the alpha float when the chunk clips with it
   (clip_emit_alpha). Sets clip_floats; the caller puts it back to XF_STRIDE. */
static void ks_corners(const uint32_t tri[3], float rec[3][XF_CLIP_STRIDE],
                       const float *p[3]) {
    const int alpha = xf_clip_alpha && !detail_mode;
    for (int k = 0; k < 3; k++) {
        p[k] = &xf[tri[k] * XF_STRIDE];
        if (!alpha)
            continue;
        shz_memcpy4(rec[k], p[k], XF_STRIDE * sizeof(float));
        rec[k][XF_STRIDE] = (float)(xf_argb[tri[k]] >> 24);
        p[k] = rec[k];
    }
    clip_floats = alpha ? XF_CLIP_STRIDE : XF_STRIDE;
}

/* A handed-back triangle cut and sent as one fan at the store-queue address sq. */
static uint32_t ks_clip_send(const ksma_strips_t *f, uint32_t sq, const uint32_t tri[3]) {
    float rec[3][XF_CLIP_STRIDE];
    const float *p[3];
    float poly[8][XF_CLIP_STRIDE];
    uint32_t argb[8];
    uint32_t keep;
    prof_clip_emit++;
    ks_corners(tri, rec, p);
    const int n = ks_clip_poly(p[0], p[1], p[2], poly);
    const unsigned kept = ks_piece(poly, n, argb, &keep);
    clip_floats = XF_STRIDE;
    if (!kept)
        return sq;
    ks_count_piece(kept);
    return (uint32_t)ksma_strips_fan_send(f, sq, 1, &poly[0][0], XF_CLIP_STRIDE, (unsigned)n,
                                          argb, keep);
}

#if SERIAL_VERBOSE
static void __attribute__((noinline)) ks_check(const bsp_chunk *c, const uint16_t *idx,
                                              int cull, uint8_t reject);
#endif

/* chunk_strips_base for a Halo 2 arena: the walk, each cut triangle sent as a fan in the same
   store-queue run. */
static void chunk_strips_ks(const bsp_chunk *c, const uint16_t *idx, int cull, uint8_t reject) {
    ksma_strips_t s;
    ksma_strips_t f;
#if SERIAL_VERBOSE
    ks_check(c, idx, cull, reject);
#endif
    ks_setup(&s, cull, reject);
    ks_fan_setup(&f, &s);
    ksma_strips_begin(&s, idx, c->index_count, verts_left, KS_RESERVE);
    uint32_t sq = ksma_sqsend_begin();   /* the polygon header went before this call */
    while (ksma_strips_send(&s, &sq)) {
        verts_left = s.budget;
        sq = ks_clip_send(&f, sq, s.clipped);
        s.budget = verts_left;
    }
    ksma_sqsend_end(sq);
    verts_left = s.budget;
    frame_triangles += s.triangles;
    frame_vertices += s.triangles + 2 * s.strips;
}

#if SERIAL_VERBOSE
/* The PARITYTEST check: on the first KS_CHECK_CHUNKS chunks after a load, the walk's words in
   RAM against level.c's own strip rule (strip_send's arithmetic, back_facing), word for word,
   and each cut piece's fan against emit's arithmetic, x and y within 1 ulp. One row a load. */
typedef struct {
    unsigned chunks;
    unsigned words;
    unsigned differ;
    unsigned clips;
    unsigned clip_differ;
    unsigned fan_words;
    unsigned fan_differ;
    unsigned first_chunk;
    unsigned first_word;
    uint32_t got;
    uint32_t want;
    uint8_t said;
} ks_check_t;

static ks_check_t ks_chk;
static ksma_strips_vtx_t ks_got[KS_CHECK_VERTS] __attribute__((aligned(32)));
static ksma_strips_vtx_t ks_want[KS_CHECK_VERTS] __attribute__((aligned(32)));
static uint32_t ks_got_clip[KS_CHECK_CLIPS][3];
static uint32_t ks_want_clip[KS_CHECK_CLIPS][3];

/* A new map: the check runs again. */
static void ks_check_reset(void) {
    dce_memset(&ks_chk, 0, sizeof(ks_chk));
}

/* Vertex i as strip_send makes it (SM_BASE), into RAM. */
static ksma_strips_vtx_t *ks_ref_put(ksma_strips_vtx_t *o, const ksma_strips_vtx_t *cap,
                                     uint32_t i, uint32_t flags) {
    if (o >= cap)
        return o;
    const float *v = &xf[i * XF_STRIDE];
    const shz_alias_uint32_t *w = (const shz_alias_uint32_t *)v;
    const float inv = shz_invf_fsrra(v[2]);
    float px = v[0] * scr_sx;
    float py = v[1] * scr_sy;
    __asm__("" : "+f"(px), "+f"(py));
    o->flags = flags;
    o->x = scr_cx + px * inv;
    o->y = scr_cy - py * inv;
    o->z = inv * strip_z_scale;
    o->u = w[3];
    o->v = w[4];
    o->argb = xf_argb[i];
    o->oargb = bump_parameters;
    return o + 1;
}

/* The reference walk's state: the RAM stream, the held-back vertex, the cut list. */
typedef struct {
    ksma_strips_vtx_t *o;
    const ksma_strips_vtx_t *cap;
    int32_t pending;
    unsigned clips;
    uint32_t vl;
} ks_ref_t;

static void ks_ref_close(ks_ref_t *r) {
    if (r->pending < 0)
        return;
    r->o = ks_ref_put(r->o, r->cap, (uint32_t)r->pending, KSMA_STRIPS_VERTEX_EOL);
    r->pending = -1;
}

/* One triangle by strip_tri's rules; a cut one is listed, not sent. */
static void ks_ref_tri(ks_ref_t *r, uint32_t ia, uint32_t ib, uint32_t ic, int odd, int cull,
                       uint8_t reject) {
    const uint8_t oa = xf_out[ia];
    const uint8_t ob = xf_out[ib];
    const uint8_t oc = xf_out[ic];
    const float *a = &xf[ia * XF_STRIDE];
    const float *b = &xf[ib * XF_STRIDE];
    const float *cc = &xf[ic * XF_STRIDE];
    const int away = cull && (odd ? back_facing(b, a, cc) : back_facing(a, b, cc));
    if ((oa & ob & oc & reject) || away) {
        ks_ref_close(r);
        return;
    }
    if ((oa | ob | oc) & (OUT_NEAR | OUT_GUARD)) {
        ks_ref_close(r);
        if (r->clips < KS_CHECK_CLIPS) {
            ks_want_clip[r->clips][0] = odd ? ib : ia;
            ks_want_clip[r->clips][1] = odd ? ia : ib;
            ks_want_clip[r->clips][2] = ic;
        }
        r->clips++;
        return;
    }
    if (r->pending < 0) {
        r->o = ks_ref_put(r->o, r->cap, ia, KSMA_STRIPS_VERTEX);
        r->pending = (int32_t)ib;
        r->vl -= 2;
    }
    r->o = ks_ref_put(r->o, r->cap, (uint32_t)r->pending, KSMA_STRIPS_VERTEX);
    r->pending = (int32_t)ic;
    r->vl -= 1;
}

/* chunk_strips' loop over the chunk, into RAM. Returns the vertices written. */
static unsigned ks_ref_walk(const bsp_chunk *c, const uint16_t *idx, int cull, uint8_t reject,
                            unsigned *clips) {
    ks_ref_t r = { ks_want, ks_want + KS_CHECK_VERTS, -1, 0, verts_left };
    const uint16_t *p = idx;
    const uint16_t *const end = idx + c->index_count;
    while (p < end && r.vl > KS_RESERVE) {
        uint32_t n = *p++;
        const uint16_t *st = p;
        p += n;
        if (p > end)
            break;
        n = n >= 3 ? n - 2 : 0;
        for (uint32_t k = 0; k < n && r.vl > KS_RESERVE; k++)
            ks_ref_tri(&r, st[k], st[k + 1], st[k + 2], (int)(k & 1u), cull, reject);
        ks_ref_close(&r);
    }
    *clips = r.clips;
    return (unsigned)(r.o - ks_want);
}

/* The walk under test into RAM. Returns the vertices written. */
static unsigned ks_got_walk(const bsp_chunk *c, const uint16_t *idx, int cull, uint8_t reject,
                            unsigned *clips) {
    ksma_strips_t s;
    void *dst = ks_got;
    unsigned n = 0;
    ks_setup(&s, cull, reject);
    ksma_strips_begin(&s, idx, c->index_count, verts_left, KS_RESERVE);
    while (ksma_strips_capture(&s, &dst)) {
        if (n < KS_CHECK_CLIPS) {
            ks_got_clip[n][0] = s.clipped[0];
            ks_got_clip[n][1] = s.clipped[1];
            ks_got_clip[n][2] = s.clipped[2];
        }
        n++;
    }
    *clips = n;
    return (unsigned)((ksma_strips_vtx_t *)dst - ks_got);
}

/* Word k of two vertices; x and y (words 1 and 2) may be `ulp` apart. 1: they match. */
static int ks_word_ok(const ksma_strips_vtx_t *g, const ksma_strips_vtx_t *w, unsigned k,
                      unsigned ulp, uint32_t *gw, uint32_t *ww) {
    const shz_alias_uint32_t *a = (const shz_alias_uint32_t *)g;
    const shz_alias_uint32_t *b = (const shz_alias_uint32_t *)w;
    *gw = a[k];
    *ww = b[k];
    if (*gw == *ww)
        return 1;
    if (k != 1 && k != 2)
        return 0;
    const int32_t d = (int32_t)(*gw - *ww);
    return d >= -(int32_t)ulp && d <= (int32_t)ulp;
}

/* Compares n vertices; counts into words / differ, keeps the first mismatch. */
static void ks_compare(const ksma_strips_vtx_t *g, const ksma_strips_vtx_t *w, unsigned n,
                       unsigned ulp, unsigned *words, unsigned *differ) {
    for (unsigned i = 0; i < n; i++) {
        for (unsigned k = 0; k < 8; k++) {
            uint32_t gw;
            uint32_t ww;
            (*words)++;
            if (ks_word_ok(&g[i], &w[i], k, ulp, &gw, &ww))
                continue;
            (*differ)++;
            if (ks_chk.got || ks_chk.want)
                continue;
            ks_chk.first_chunk = ks_chk.chunks;
            ks_chk.first_word = i * 8 + k;
            ks_chk.got = gw;
            ks_chk.want = ww;
        }
    }
}

/* One cut piece as emit sends it, into RAM. Returns the vertices written. */
static unsigned ks_ref_fan(float poly[8][XF_CLIP_STRIDE], int n, const uint32_t argb[8],
                           uint32_t keep, uint32_t oargb, ksma_strips_vtx_t *o) {
    unsigned m = 0;
    for (int i = 1; i + 1 < n; i++) {
        if (!(keep >> (i - 1) & 1u))
            continue;
        const int corner[3] = { 0, i, i + 1 };
        for (int k = 0; k < 3; k++) {
            const float *v = poly[corner[k]];
            const shz_alias_uint32_t *w = (const shz_alias_uint32_t *)v;
            const float inv = shz_invf_fsrra(v[2]);
            o[m].flags = k == 2 ? KSMA_STRIPS_VERTEX_EOL : KSMA_STRIPS_VERTEX;
            o[m].x = scr_cx + v[0] * inv * scr_sx;
            o[m].y = scr_cy - v[1] * inv * scr_sy;
            o[m].z = inv * emit_z_scale;
            o[m].u = w[3];
            o[m].v = w[4];
            o[m].argb = argb[corner[k]];
            o[m].oargb = oargb;
            m++;
        }
    }
    return m;
}

/* Each listed cut triangle: the fan under test against emit's arithmetic, 1 ulp on x and y. */
static void ks_check_fans(const ksma_strips_t *s, unsigned clips) {
    ksma_strips_t f;
    ks_fan_setup(&f, s);
    for (unsigned t = 0; t < clips && t < KS_CHECK_CLIPS; t++) {
        float rec[3][XF_CLIP_STRIDE];
        const float *p[3];
        float poly[8][XF_CLIP_STRIDE];
        uint32_t argb[8];
        uint32_t keep;
        ks_corners(ks_got_clip[t], rec, p);
        const int n = ks_clip_poly(p[0], p[1], p[2], poly);
        const unsigned kept = ks_piece(poly, n, argb, &keep);
        const unsigned m = ks_ref_fan(poly, n, argb, keep, f.oargb, ks_want);
        clip_floats = XF_STRIDE;
        if (!kept)
            continue;
        ksma_strips_fan_send(&f, (uintptr_t)ks_got, 0, &poly[0][0], XF_CLIP_STRIDE,
                             (unsigned)n, argb, keep);
        ks_compare(ks_got, ks_want, m, 1, &ks_chk.fan_words, &ks_chk.fan_differ);
    }
}

/* The cut lists, triangle by triangle. */
static void ks_check_clips(unsigned got, unsigned want) {
    const unsigned n = got < want ? got : want;
    ks_chk.clips += n;
    ks_chk.clip_differ += got > want ? got - want : want - got;
    for (unsigned t = 0; t < n && t < KS_CHECK_CLIPS; t++) {
        const int same = ks_got_clip[t][0] == ks_want_clip[t][0] &&
                         ks_got_clip[t][1] == ks_want_clip[t][1] &&
                         ks_got_clip[t][2] == ks_want_clip[t][2];
        if (!same)
            ks_chk.clip_differ++;
    }
}

static void ks_check_row(void) {
    ks_chk.said = 1;
    printf("KSMA STRIPS CHECK: %u chunks, strip words %u (%u differ), cut triangles %u "
           "(%u differ), fan words %u (%u over 1 ulp)",
           ks_chk.chunks, ks_chk.words, ks_chk.differ, ks_chk.clips, ks_chk.clip_differ,
           ks_chk.fan_words, ks_chk.fan_differ);
    if (ks_chk.got || ks_chk.want)
        printf(", first at chunk %u word %u: 0x%08lx, want 0x%08lx", ks_chk.first_chunk,
               ks_chk.first_word, (unsigned long)ks_chk.got, (unsigned long)ks_chk.want);
    printf("\n");
}

static void __attribute__((noinline)) ks_check(const bsp_chunk *c, const uint16_t *idx,
                                              int cull, uint8_t reject) {
    if (ks_chk.said || 3u * c->index_count > KS_CHECK_VERTS)
        return;
    ksma_strips_t s;
    unsigned got_clips;
    unsigned want_clips;
    const unsigned want = ks_ref_walk(c, idx, cull, reject, &want_clips);
    const unsigned got = ks_got_walk(c, idx, cull, reject, &got_clips);
    const unsigned n = got < want ? got : want;
    ks_compare(ks_got, ks_want, n, 0, &ks_chk.words, &ks_chk.differ);
    ks_chk.differ += 8 * (got > want ? got - want : want - got);
    ks_check_clips(got_clips, want_clips);
    ks_setup(&s, cull, reject);
    ks_check_fans(&s, got_clips < want_clips ? got_clips : want_clips);
    if (++ks_chk.chunks >= KS_CHECK_CHUNKS)
        ks_check_row();
}

/* A CPERF window ended: the next one runs with the walk the other way. */
static void ks_ab_window(void) {
    if (!ks_arena)
        return;
    ks_ab_off ^= 1u;
    mesh_ab_window();
    printf("KSMA STRIPS: next CPERF window %s\n", ks_ab_off ? "OFF (chunk_strips)" : "ON");
}
#endif

#endif

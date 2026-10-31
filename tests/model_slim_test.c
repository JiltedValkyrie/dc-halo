/* src/model_slim.h on a synthetic Chief-shaped blob (a lod0 and a lod1 geometry, two tier geometries, a visor with two tessellated alternatives, env and tier sections), and, when
 * given a models.pak path and a model tag, on that real blob too (tests/test_model_slim.py runs every built map's Chief and hands). */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "model_slim.h"

#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static const uint8_t *g_blob;
static uint32_t g_size;
static int g_reads;
static int rd(const void *ctx, uint32_t off, void *dst, uint32_t n) {
    (void)ctx;
    g_reads++;
    if (off > g_size || n > g_size - off) return 0;
    memcpy(dst, g_blob + off, n);
    return 1;
}

/* parts: vertex counts / index counts. g0 = part 0 (visor base), g1 = part 1 (far), g2 = part 2, g3 = part 3 (tier cuts); parts 4, 5 = part 0's 4x and 16x alternatives. */
static const uint32_t VC[6] = { 40, 30, 90, 120, 12, 36 }, IC[6] = { 60, 45, 150, 210, 18, 60 };

static uint8_t *make_blob(uint32_t *size_out, int version) {
    const uint32_t off_nodes = 96, off_regions = 160, off_perms = 224, off_markers = 288, off_shaders = 320, off_geoms = 352, off_parts = 384, off_vertices = 640;
    uint32_t nv = 0, ni = 0, fv[6], fi[6];
    for (int k = 0; k < 6; k++) { fv[k] = nv; fi[k] = ni; nv += VC[k]; ni += IC[k]; }
    const uint32_t off_indices = off_vertices + nv * 24, detail = model_slim_align(off_indices + ni * 2);
    const uint32_t env_off = detail + 32, tier_off = env_off + 64, size = tier_off + 26;
    uint8_t *b = calloc(1, size);
    memcpy(b, "DCMD", 4);
    const uint16_t h[8] = { 1, 0, 1, 1, 1, 4, 6, (uint16_t)version };
    memcpy(b + 4, h, 16);
    memcpy(b + 20, &nv, 4);
    const uint32_t offs[9] = { off_nodes, off_regions, off_perms, off_markers, off_shaders, off_geoms, off_parts, off_vertices, off_indices };
    memcpy(b + 36, offs, sizeof(offs));
    const uint32_t env_count = 1, tier_count = ((3u | MODEL_TIER_LADDER) << 16) | 1u;
    memcpy(b + 72, &detail, 4);
    memcpy(b + 80, &env_off, 4); memcpy(b + 84, &env_count, 4);
    memcpy(b + 88, &tier_off, 4); memcpy(b + 92, &tier_count, 4);
    const int16_t perm_geom[2] = { 0, 1 };
    memcpy(b + off_perms + 32, perm_geom, 4);
    const uint16_t geoms[4][2] = { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 } };   /* first_part, part_count */
    for (int g = 0; g < 4; g++) memcpy(b + off_geoms + g * 8, geoms[g], 4);
    for (int k = 0; k < 6; k++) {
        uint8_t *r = b + off_parts + k * 40;
        const int16_t shader = 0;
        memcpy(r, &shader, 2);
        memcpy(r + 4, &fv[k], 4); memcpy(r + 8, &VC[k], 4); memcpy(r + 12, &fi[k], 4); memcpy(r + 16, &IC[k], 4);
    }
    const uint16_t alt[2] = { 5, 6 };   /* part 0's alternatives are parts 4 and 5 (index + 1) */
    memcpy(b + off_parts + 32, alt, 4);
    for (uint32_t i = 0; i < nv * 24; i++) b[off_vertices + i] = (uint8_t)(i * 7 + 3);
    for (uint32_t i = 0; i < ni; i++) { const uint16_t v = (uint16_t)(i * 5 + 1); memcpy(b + off_indices + i * 2, &v, 2); }
    for (uint32_t i = 0; i < 32; i++) b[detail + i] = (uint8_t)(0xA0 + i);   /* detail table */
    for (uint32_t i = 0; i < 64; i++) b[env_off + i] = (uint8_t)(0x40 + i);   /* env records */
    const float tail[5] = { 50.0f, 0.45f, 120.0f, 250.0f, 400.0f };
    memcpy(b + tier_off, tail, 20);
    const int16_t rows[3] = { 2, 3, 3 };   /* balanced, fidelity, xtreme geometry */
    memcpy(b + tier_off + 20, rows, 6);
    *size_out = size;
    return b;
}

static int geometry_ok(const uint8_t *src, const uint8_t *dst, const model_slim_t *p, int k) {
    uint32_t so[9], dof[9];
    memcpy(so, src + 36, sizeof(so)); memcpy(dof, dst + 36, sizeof(dof));
    const uint8_t *sr = src + so[6] + k * 40, *dr = dst + dof[6] + k * 40;
    const uint32_t sfv = model_slim_u32(sr, 4), svc = model_slim_u32(sr, 8), sfi = model_slim_u32(sr, 12), sic = model_slim_u32(sr, 16);
    const uint32_t dfv = model_slim_u32(dr, 4), dvc = model_slim_u32(dr, 8), dfi = model_slim_u32(dr, 12), dic = model_slim_u32(dr, 16);
    if (svc != dvc || sic != dic) return 0;
    if (dfv + dvc > p->kept_vertices || dfi + dic > p->kept_indices) return 0;
    return !memcmp(src + so[7] + sfv * 24, dst + dof[7] + dfv * 24, svc * 24) && !memcmp(src + so[8] + sfi * 2, dst + dof[8] + dfi * 2, sic * 2) && dof[8] == p->index_off;   /* through the header, as level.c draw_part reads it (m->off[8]) */
}

static int synthetic(void) {
    uint32_t size;
    uint8_t *blob = make_blob(&size, 2);
    g_blob = blob; g_size = size;
    model_slim_t p;
    CHECK(model_slim_plan(blob, size < MODEL_SLIM_HEAD ? size : MODEL_SLIM_HEAD, size, &p, 1) == 0);
    CHECK(p.geom_keep[0] && p.geom_keep[1] && !p.geom_keep[2] && !p.geom_keep[3]);
    CHECK(p.keep[0] && p.keep[1] && !p.keep[2] && !p.keep[3] && p.keep[4] && p.keep[5]);   /* the visor's alternatives follow their base part */
    CHECK(p.kept_vertices == VC[0] + VC[1] + VC[4] + VC[5]);
    CHECK(p.kept_indices == IC[0] + IC[1] + IC[4] + IC[5]);
    CHECK(p.new_size < size && (p.index_off & 31) == 0 && (p.tail_off & 31) == 0);
    uint8_t *out = malloc(p.new_size);
    g_reads = 0;
    CHECK(model_slim_build(&p, blob, size < MODEL_SLIM_HEAD ? size : MODEL_SLIM_HEAD, rd, NULL, out) == 0);
    CHECK(g_reads <= 5);   /* the kept parts 0, 1 are one run; 4, 5 follow part 3 in the file (a gap), so two vertex runs, two index runs, one tail */
    CHECK(model_slim_u32(out, 20) == p.kept_vertices);
    CHECK(model_slim_u32(out, 24) == p.kept_indices);
    for (int k = 0; k < 6; k++) {
        if (p.keep[k]) CHECK(geometry_ok(blob, out, &p, k));
        else { uint32_t so[9]; memcpy(so, out + 36, sizeof(so)); const uint8_t *r = out + so[6] + k * 40; CHECK(!model_slim_u32(r, 8) && !model_slim_u32(r, 16)); }
    }
    uint32_t so[9];
    memcpy(so, out + 36, sizeof(so));
    uint16_t pc;
    memcpy(&pc, out + so[5] + 2 * 8 + 2, 2); CHECK(pc == 0);   /* the dropped tier geometries have no parts */
    memcpy(&pc, out + so[5] + 3 * 8 + 2, 2); CHECK(pc == 0);
    memcpy(&pc, out + so[5] + 0 * 8 + 2, 2); CHECK(pc == 1);
    /* the tail moved byte for byte, its offsets with it; the tier rows all answer none */
    const uint32_t detail = model_slim_u32(out, 72), env_off = model_slim_u32(out, 80), tier_off = model_slim_u32(out, 88);
    CHECK(detail == p.tail_off && !memcmp(out + detail, blob + p.old_tail_off, 32));
    CHECK(!memcmp(out + env_off, blob + model_slim_u32(blob, 80), 64));
    model_tier_t t = model_tier_table(out, p.new_size, 1);
    CHECK(t.rows && t.words == 3 && t.far_pixels == 50.0f && t.ladder[2] == 400.0f);
    for (unsigned tier = 0; tier <= MODEL_TIER_XTREME; tier++) CHECK(model_tier_geom(&t, 0, tier, 0, 4) == 0);   /* every tier is lod0 */
    CHECK(tier_off + 26 <= p.new_size);
    model_tier_t whole = model_tier_table(blob, size, 1);
    CHECK(model_tier_geom(&whole, 0, MODEL_TIER_XTREME, 0, 4) == 3);   /* the whole blob still picks its super high cut */
    /* the gameplay Chief draws the plain visor only: its tessellated alternatives (parts 4 and 5) are not loaded either */
    model_slim_t q;
    CHECK(model_slim_plan(blob, size < MODEL_SLIM_HEAD ? size : MODEL_SLIM_HEAD, size, &q, 0) == 0);
    CHECK(q.keep[0] && q.keep[1] && !q.keep[2] && !q.keep[3] && !q.keep[4] && !q.keep[5]);
    CHECK(q.kept_vertices == VC[0] + VC[1] && q.new_size < p.new_size);
    uint8_t *out2 = malloc(q.new_size);
    CHECK(model_slim_build(&q, blob, size < MODEL_SLIM_HEAD ? size : MODEL_SLIM_HEAD, rd, NULL, out2) == 0);
    CHECK(geometry_ok(blob, out2, &q, 0) && geometry_ok(blob, out2, &q, 1));
    free(out2);
    /* where it applies: gameplay only (a baked cutscene and the viewer keep the whole blob) */
    CHECK(model_slim_wanted(0, 0, 1) && !model_slim_wanted(1, 0, 1) && !model_slim_wanted(0, 1, 1) && !model_slim_wanted(0, 0, 0));
    /* refused: another version, no tier geometry to drop, a short head */
    uint8_t *v3 = make_blob(&size, 3);
    CHECK(model_slim_plan(v3, MODEL_SLIM_HEAD < size ? MODEL_SLIM_HEAD : size, size, &p, 1) == -1);
    free(v3);
    CHECK(model_slim_plan(blob, 90, size, &p, 1) == -1);
    /* F85 review: the build rebases the env and tier offsets as `off - detail + tail`; one below the detail table would wrap into a garbage offset, so the plan refuses it */
    for (unsigned field = 80; field <= 88; field += 8) {   /* header @80 env_off, @88 tier_off */
        uint8_t *odd = malloc(size);
        memcpy(odd, blob, size);
        uint32_t below = 32;
        memcpy(odd + field, &below, 4);
        CHECK(model_slim_plan(odd, size < MODEL_SLIM_HEAD ? size : MODEL_SLIM_HEAD, size, &p, 1) == -1);
        free(odd);
    }
    free(out);
    free(blob);
    return 0;
}

static int real(const char *path, uint32_t tag, const char *label) {
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); return 1; }
    fseek(f, 0, SEEK_END);
    const long total = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *pak = malloc((size_t)total);
    CHECK(pak && fread(pak, 1, (size_t)total, f) == (size_t)total);
    fclose(f);
    CHECK(!memcmp(pak, "DCMP", 4));
    uint32_t count = model_slim_u32(pak, 4), off = 0, size = 0;
    for (uint32_t i = 0; i < count; i++)
        if (model_slim_u32(pak, 8 + i * 12) == tag) { off = model_slim_u32(pak, 12 + i * 12); size = model_slim_u32(pak, 16 + i * 12); }
    CHECK(size > 96);
    g_blob = pak + off; g_size = size;
    model_slim_t p;
    CHECK(model_slim_plan(g_blob, size < MODEL_SLIM_HEAD ? size : MODEL_SLIM_HEAD, size, &p, 0) == 0);
    uint8_t *out = malloc(p.new_size);
    CHECK(model_slim_build(&p, g_blob, size < MODEL_SLIM_HEAD ? size : MODEL_SLIM_HEAD, rd, NULL, out) == 0);
    uint32_t kept_tris = 0, kept_parts = 0;
    uint32_t so[9];
    memcpy(so, out + 36, sizeof(so));
    for (uint32_t k = 0; k < p.parts; k++) {
        if (p.keep[k]) { CHECK(geometry_ok(g_blob, out, &p, k)); kept_parts++; }
        kept_tris += model_slim_u32(out + so[6] + k * 40, 16) / 3;
    }
    uint16_t h[8];
    memcpy(h, out + 4, sizeof(h));
    model_tier_t t = model_tier_table(out, p.new_size, h[3]);
    for (unsigned tier = 0; t.rows && tier <= MODEL_TIER_XTREME; tier++) CHECK(model_tier_geom(&t, 0, tier, 0, h[5]) == 0);   /* every tier answers lod0 (geometry 0) */
    printf("%s tag %lu: %lu -> %lu bytes (%lu freed), kept %lu of %lu parts, %lu triangles drawn by the kept parts\n", label, (unsigned long)tag, (unsigned long)size, (unsigned long)p.new_size,
           (unsigned long)(size - p.new_size), (unsigned long)kept_parts, (unsigned long)p.parts, (unsigned long)kept_tris);
    free(out);
    free(pak);
    return 0;
}

int main(int argc, char **argv) {
    if (argc >= 4) return real(argv[1], (uint32_t)strtoul(argv[2], NULL, 10), argv[3]);
    if (synthetic()) return 1;
    printf("model slim ok\n");
    return 0;
}

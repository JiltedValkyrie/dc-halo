/* Host test for src/anim.c and src/fp_weapon.c (SH4ZAM's software back-end off the Dreamcast):
 *   gcc -std=gnu17 -Ithird_party/SH4DER-PVR/third_party/sh4zam/include -Isrc tests/anim_test.c src/anim.c src/fp_weapon.c third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm -o anim_test
 * synthetic_device() (device overlays, DCDV), synthetic_mouth() (the speech mouth overlay, DCMA), synthetic_damage() (DCDA reader, permutation walk, directions), synthetic_hold() and
 * synthetic_fire() (DCFA reader, the overlay timing rules) and synthetic_melee() (DCMC reader) need no assets; damage_real() and fire_real() need assets_build/a10/anims.pak,
 * the rest also models.pak.  Run from the repo root after python
 * tools/assets/build_a10.py; tests/test_anim_damage.py compiles and runs this (skipping the asset parts without a build).
 * Expected bounds come from tools/assets/preview_anim.py (marine) and from the same skinning in float in Python (the first-person
 * gun and hands over the pistol's graph); the damage numbers from tools/assets/convert_anims.py read_damage over the same antr. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#include "fp_weapon.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n);
    if (fread(b, 1, *n, f) != *n) { free(b); b = NULL; }
    fclose(f);
    return b;
}

static const uint8_t *pak_find(const uint8_t *pak, uint32_t key, uint32_t *size) {
    uint32_t n;
    memcpy(&n, pak + 4, 4);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t row[3];
        memcpy(row, pak + 8 + 12 * i, 12);
        if (row[0] == key) { *size = row[2]; return pak + row[1]; }
    }
    return NULL;
}

static const uint8_t *models_pak, *anims_pak;

typedef struct { const uint8_t *m; uint16_t nodes; uint32_t off[9], vcount; rig_t rig; const uint8_t *graph; anim_set_t set; } loaded_t;

static int load(loaded_t *l, uint32_t model_tag, uint32_t anims_key) {
    uint32_t msz, asz, gsz;
    l->m = pak_find(models_pak, model_tag, &msz);
    const uint8_t *map = pak_find(anims_pak, anims_key, &asz);
    if (!l->m || !map || memcmp(map, "DCAR", 4)) return -1;
    uint32_t antr;
    memcpy(&antr, map + 4, 4);
    l->graph = pak_find(anims_pak, 0x80000000u | antr, &gsz);
    memcpy(&l->nodes, l->m + 4, 2); memcpy(&l->vcount, l->m + 20, 4); memcpy(l->off, l->m + 36, sizeof(l->off));
    return (l->graph && !anim_set_init(&l->set, l->graph, gsz) && !rig_init(&l->rig, l->m + l->off[0], l->nodes, map + 12)) ? 0 : -1;
}

static void skinned_bounds(const loaded_t *l, const anim_mat_t *skin, float lo[3], float hi[3]) {
    for (int k = 0; k < 3; k++) { lo[k] = 1e9f; hi[k] = -1e9f; }
    for (uint32_t i = 0; i < l->vcount; i++) {
        const uint8_t *v = l->m + l->off[7] + 24 * i;
        float p[3], o[3];
        uint16_t w16;
        memcpy(p, v, 12); memcpy(&w16, v + 22, 2);
        unsigned n0 = v[20], n1 = v[21];
        float w = w16 / 32767.0f;
        if (n1 >= l->nodes) n1 = (unsigned)l->nodes - 1;
        for (int k = 0; k < 3; k++) {
            const float *a = skin[n0].elem, *b = skin[n1].elem;
            float a0 = a[k] * p[0] + a[3 + k] * p[1] + a[6 + k] * p[2] + a[9 + k];
            float a1 = b[k] * p[0] + b[3 + k] * p[1] + b[6 + k] * p[2] + b[9 + k];
            o[k] = a0 * w + a1 * (1 - w);
            if (o[k] < lo[k]) lo[k] = o[k];
            if (o[k] > hi[k]) hi[k] = o[k];
        }
    }
}

static void check_bounds(const char *what, const float lo[3], const float hi[3], const float elo[3], const float ehi[3]) {
    printf("%s: min %.3f %.3f %.3f max %.3f %.3f %.3f\n", what, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
    for (int k = 0; k < 3; k++)
        CHECK(fabsf(lo[k] - elo[k]) < 0.01f && fabsf(hi[k] - ehi[k]) < 0.01f, "%s differs from the reference on axis %d", what, k);
}

/* ---- device overlays on synthetic data (no assets): the position clip of a 2 node machine, 3 frames ----
 * node 0 rotates about z by 0, 60, 120 degrees, node 1 slides in x by 0, 0.5, 1 (OpenCE model_animations.c
 * overlay_animation_apply_continuous, devices.c device_preprocess_node_orientations). */
static void put16(uint8_t *b, size_t at, uint16_t v) { memcpy(b + at, &v, 2); }
static void put32(uint8_t *b, size_t at, uint32_t v) { memcpy(b + at, &v, 4); }

static float zrot(const float q[4]) { return 2.0f * atan2f(q[2], q[3]); }   /* angle about z of a z-axis quaternion */

static void synthetic_device(void) {
    static uint8_t blob[512] __attribute__((aligned(4)));
    memset(blob, 0, sizeof(blob));
    memcpy(blob, "DCN2", 4);
    put16(blob, 4, 2); put16(blob, 6, 1);
    for (int i = 0; i < 28; i++) put16(blob, 8 + 2 * i, 0xFFFF);
    put16(blob, 64, 0xFFFF); put16(blob, 66, 0);                 /* parents -1, 0 */
    const size_t table = 68, data = table + 48;
    memcpy(blob + table, "device position", 15);
    put16(blob, table + 32, 3); put16(blob, table + 34, 0); put16(blob, table + 36, 0xFFFF); put16(blob, table + 38, 1);   /* overlay */
    put32(blob, table + 40, (uint32_t)data);
    blob[data] = 1; blob[data + 1] = 2;                           /* node 0 rotation, node 1 translation */
    const float deg60 = 3.14159265f / 3.0f;
    for (int f = 0; f < 3; f++) {
        uint8_t *p = blob + data + 4 + 40 + 20 * f;              /* flags (4) + defaults (2 x 20) */
        float half = 0.5f * deg60 * f;
        int16_t q[4] = { 0, 0, (int16_t)lrintf(sinf(half) * 32767.0f), (int16_t)lrintf(cosf(half) * 32767.0f) };
        float t[3] = { 0.5f * f, 0, 0 };
        memcpy(p, q, 8); memcpy(p + 8, t, 12);
    }
    anim_set_t set;
    CHECK(anim_set_init(&set, blob, sizeof(blob)) == 0, "synthetic set");

    uint8_t nodes[88];                                            /* DCMD nodes: translation +8, rotation xyzw +20 */
    memset(nodes, 0, sizeof(nodes));
    float bind_t1[3] = { 0, 2, 0 }, ident[4] = { 0, 0, 0, 1 };
    memcpy(nodes + 8, (float[3]){ 0 }, 12); memcpy(nodes + 20, ident, 16);
    memcpy(nodes + 44 + 8, bind_t1, 12); memcpy(nodes + 44 + 20, ident, 16);
    anim_orient_t o[2], bind[2];
    anim_orient_bind(nodes, 2, bind);
    CHECK(bind[1].pos[1] == 2.0f && bind[0].rot[3] == 1.0f, "bind orientations");

    memcpy(o, bind, sizeof(o));
    anim_orient_overlay_continuous(&set, 0, 0.0f, 1.0f, o);
    CHECK(fabsf(o[0].rot[2]) < 1e-3f && fabsf(o[0].rot[3] - 1.0f) < 1e-3f && o[1].pos[0] == 0.0f && o[1].pos[1] == 2.0f,
          "frame 0 is the bind pose");
    memcpy(o, bind, sizeof(o));
    anim_orient_overlay_continuous(&set, 0, 2.0f, 1.0f, o);       /* N - 1: the full offset */
    CHECK(fabsf(zrot(o[0].rot) - 2.0f * deg60) < 2e-3f && fabsf(o[1].pos[0] - 1.0f) < 1e-5f && o[1].pos[1] == 2.0f,
          "last frame is the full offset (%.3f rad, x %.3f)", zrot(o[0].rot), o[1].pos[0]);
    memcpy(o, bind, sizeof(o));
    anim_orient_overlay_continuous(&set, 0, 0.5f, 1.0f, o);       /* midway between frames 0 and 1 */
    float qa[4] = { 0, 0, 0, 1 }, half = 0.5f * deg60, qb[4] = { 0, 0, sinf(half), cosf(half) };
    float mid[4], len = 0;
    for (int k = 0; k < 4; k++) { mid[k] = 0.5f * (qa[k] + qb[k]); len += mid[k] * mid[k]; }
    len = sqrtf(len);
    CHECK(fabsf(o[0].rot[2] - mid[2] / len) < 2e-3f && fabsf(o[0].rot[3] - mid[3] / len) < 2e-3f && fabsf(o[1].pos[0] - 0.25f) < 1e-5f,
          "midway frame (rot z %.4f, x %.4f)", o[0].rot[2], o[1].pos[0]);
    memcpy(o, bind, sizeof(o));
    anim_orient_overlay_continuous(&set, 0, 2.5f, 1.0f, o);       /* loops: the last frame blends back into frame 0 */
    CHECK(fabsf(o[1].pos[0] - 0.5f) < 1e-5f, "loop wrap blends the last frame into frame 0 (x %.4f)", o[1].pos[0]);
    memcpy(o, bind, sizeof(o));
    anim_orient_overlay_continuous(&set, 0, 3.0f, 1.0f, o);       /* frame >= N: last frame, fraction 1 -> frame 0 */
    CHECK(fabsf(o[1].pos[0]) < 1e-5f && fabsf(o[0].rot[2]) < 1e-3f, "frame N wraps to frame 0 (x %.4f)", o[1].pos[0]);
    memcpy(o, bind, sizeof(o));
    anim_orient_overlay_continuous(&set, 0, -1.0f, 1.0f, o);      /* out of range input leaves the pose alone */
    CHECK(o[1].pos[0] == 0.0f && o[0].rot[3] == 1.0f, "negative frame ignored");

    /* discrete == continuous on a whole frame; the overlay multiplies the bind rotation (overlay * bind) and adds the translation */
    anim_orient_t d[2];
    memcpy(o, bind, sizeof(o)); memcpy(d, bind, sizeof(d));
    float turned[4] = { 0, 0, sinf(3.14159265f / 4.0f), cosf(3.14159265f / 4.0f) };   /* bind: 90 degrees about z */
    memcpy(o[0].rot, turned, 16); memcpy(d[0].rot, turned, 16);
    anim_orient_overlay_continuous(&set, 0, 1.0f, 1.0f, o);
    anim_orient_overlay(&set, 0, 1, 1.0f, d);
    CHECK(fabsf(zrot(o[0].rot) - (3.14159265f / 2.0f + deg60)) < 3e-3f, "overlay composes with the bind rotation (%.3f)", zrot(o[0].rot));
    CHECK(fabsf(o[0].rot[2] - d[0].rot[2]) < 1e-3f && fabsf(o[1].pos[0] - d[1].pos[0]) < 1e-6f && fabsf(o[1].pos[0] - 0.5f) < 1e-5f,
          "discrete and continuous agree on a whole frame");
    memcpy(o, bind, sizeof(o));
    anim_orient_overlay_continuous(&set, 0, 2.0f, 0.5f, o);       /* power style scale 0.5: half the offset */
    CHECK(fabsf(o[1].pos[0] - 0.5f) < 1e-5f, "scale applies to the translation (%.4f)", o[1].pos[0]);

    /* DCDV */
    uint8_t dcdv[8] = { 'D', 'C', 'D', 'V', 0, 0, 0xFF, 0xFF };
    int16_t position = 9, power = 9;
    CHECK(anim_device_find(dcdv, sizeof(dcdv), &position, &power) == 0 && position == 0 && power == -1, "DCDV blob");
    dcdv[0] = 'X';
    CHECK(anim_device_find(dcdv, sizeof(dcdv), &position, &power) == -1 && anim_device_find(dcdv, 4, &position, &power) == -1, "bad DCDV rejected");
}

/* 9c P2: 'DCVS' kind 1 with the extension rows (convert_anims.py bake_riders): the seat row by label, case-insensitive, the armed class and its weapon types */
static void rput16(uint8_t *p, int v) { p[0] = (uint8_t)(v & 255); p[1] = (uint8_t)((v >> 8) & 255); }
static void synthetic_rider(void) {
    static uint8_t b[12 + 2 * 48 + 2 * 72];
    memset(b, 0, sizeof(b));
    memcpy(b, "DCVS", 4); rput16(b + 4, 1); rput16(b + 6, 1); rput16(b + 8, 2); rput16(b + 10, 72);
    memcpy(b + 12, "W-passenger", 11); rput16(b + 12 + 32, 50); rput16(b + 12 + 34, 51); rput16(b + 12 + 36, 53);
    memcpy(b + 60, "W-driver", 8); rput16(b + 60 + 32, 34); rput16(b + 60 + 34, 35); rput16(b + 60 + 36, 37);
    uint8_t *e = b + 12 + 2 * 48;
    rput16(e, 53); rput16(e + 2, 52); rput16(e + 4, 1); e[6] = 5;
    const float bounds[4] = { -1.5707963f, 1.5707963f, -0.3926991f, 0.5235988f };
    memcpy(e + 8, bounds, 16);
    memcpy(e + 24, "ar\0\0sg\0\0sr\0\0ne\0\0pr\0\0", 20);
    uint8_t *e2 = e + 72;
    rput16(e2, -1); rput16(e2 + 2, -1);
    anim_rider_t r;
    CHECK(anim_rider_find(b, sizeof(b), "w-PASSENGER", &r) == 0 && r.enter == 50 && r.exit == 51 && r.idle == 53, "the seat row by label, case-insensitive");
    CHECK(r.has_ext && r.armed && r.armed_idle == 53 && r.aim == 52 && r.type_count == 5 && fabsf(r.bounds[3] - 0.5235988f) < 1e-6f, "its extension row");
    CHECK(anim_rider_weapon_ok(&r, "ar", 4) && anim_rider_weapon_ok(&r, "AR", 2) && anim_rider_weapon_ok(&r, "pr\0\0", 4), "the assault rifle and plasma rifle labels can be used there");
    CHECK(!anim_rider_weapon_ok(&r, "hp", 4) && !anim_rider_weapon_ok(&r, "", 4) && !anim_rider_weapon_ok(&r, "a", 1), "the pistol, unarmed and a prefix cannot");
    CHECK(anim_rider_find(b, sizeof(b), "W-driver", &r) == 0 && r.idle == 37 && !r.armed && r.type_count == 0 && r.aim == -1, "the driver seat: unarmed only");
    CHECK(!anim_rider_weapon_ok(&r, "ar", 4), "a rifle is put away in it");
    CHECK(anim_rider_find(b, sizeof(b), "W-passenger2", &r) == -1 && anim_rider_find(b, sizeof(b), "W-pass", &r) == -1, "whole labels only");
    CHECK(anim_rider_find(b, sizeof(b) - 1, "W-driver", &r) == -1, "a short blob is refused");
    rput16(b + 10, 0);   /* a v1 blob (no extension rows): the old 48 B rows read as before */
    CHECK(anim_rider_find(b, 12 + 2 * 48, "W-passenger", &r) == 0 && r.idle == 53 && !r.has_ext && !r.armed && r.armed_idle == -1, "a v1 blob reads, unarmed");
    rput16(b + 10, 40);
    CHECK(anim_rider_find(b, sizeof(b), "W-passenger", &r) == -1, "an unknown extension size is refused");
    rput16(b + 6, 0);
    CHECK(anim_rider_find(b, sizeof(b), "W-passenger", &r) == -1, "kind 0 (a vehicle's own graph) is no rider blob");
}

/* ---- the speech mouth overlay on synthetic data (no assets): `stand talk`, ONE frame, jaw rotation + lip translation, the root unflagged.
 * OpenCE units.c:11471-11489 overlay_animation_apply_scaled(clip, 0, mouth_aperture); model_animations.c:1197-1295 applies the flagged nodes only,
 * rotation lerped from the identity by the scale (overlay * orientation), translation added times the scale.  tools/assets/convert_anims.py bake_mouth
 * writes the 'DCMA' row; src/anim.c anim_orient_overlay_mapped puts the graph's delta on a retargeted cinematic clip's model nodes. ---- */
static void synthetic_mouth(void) {
    static uint8_t blob[512] __attribute__((aligned(4)));
    memset(blob, 0, sizeof(blob));
    memcpy(blob, "DCN2", 4);
    put16(blob, 4, 3); put16(blob, 6, 1);
    for (int i = 0; i < 28; i++) put16(blob, 8 + 2 * i, 0xFFFF);
    put16(blob, 64, 0xFFFF); put16(blob, 66, 0); put16(blob, 68, 0);   /* graph nodes: root, jaw, lip (both under the root) */
    const size_t table = 72, data = table + 48;
    memcpy(blob + table, "stand talk", 10);
    put16(blob, table + 32, 1); put16(blob, table + 34, 0); put16(blob, table + 36, 0xFFFF); put16(blob, table + 38, 1);   /* 1 frame, overlay */
    put32(blob, table + 40, (uint32_t)data);
    blob[data + 1] = 1; blob[data + 2] = 2;                         /* jaw rotation, lip translation */
    const float angle = 0.2f;
    int16_t q[4] = { 0, 0, (int16_t)lrintf(sinf(0.5f * angle) * 32767.0f), (int16_t)lrintf(cosf(0.5f * angle) * 32767.0f) };
    float t[3] = { 0, -0.01f, 0 };
    memcpy(blob + data + 4 + 60, q, 8); memcpy(blob + data + 4 + 60 + 8, t, 12);   /* flags (4), defaults (3 x 20), frame 0 */
    anim_set_t set;
    CHECK(anim_set_init(&set, blob, sizeof(blob)) == 0 && anim_is_overlay(&set, 0), "synthetic mouth set");

    /* the graph's own nodes (a gameplay or a cutscene model drawn with its graph) */
    anim_orient_t o[3];
    for (int n = 0; n < 3; n++) { memset(&o[n], 0, sizeof(o[n])); o[n].rot[3] = 1.0f; }
    anim_orient_overlay(&set, 0, 0, 1.0f, o);
    CHECK(o[0].rot[3] == 1.0f && o[0].pos[1] == 0.0f, "the root is not flagged: untouched");
    CHECK(fabsf(zrot(o[1].rot) - angle) < 2e-3f && fabsf(o[2].pos[1] + 0.01f) < 1e-6f, "full aperture: jaw %.4f rad, lip %.4f", zrot(o[1].rot), o[2].pos[1]);

    /* model nodes in another order: model node n takes graph node map[n] (0xFF none) */
    const uint8_t map[3] = { 2, 0, 1 };                             /* model 0 = lip, 1 = root, 2 = jaw */
    anim_orient_t m[3];
    for (int n = 0; n < 3; n++) { memset(&m[n], 0, sizeof(m[n])); m[n].rot[3] = 1.0f; }
    anim_orient_overlay_mapped(&set, 0, 0, 1.0f, map, 3, m);
    CHECK(fabsf(zrot(m[2].rot) - angle) < 2e-3f && m[2].pos[1] == 0.0f, "mapped: the jaw delta lands on the jaw's model node (%.4f)", zrot(m[2].rot));
    CHECK(fabsf(m[0].pos[1] + 0.01f) < 1e-6f && m[0].rot[3] == 1.0f, "mapped: the lip delta lands on the lip's model node (%.4f)", m[0].pos[1]);
    CHECK(m[1].rot[3] == 1.0f && m[1].rot[2] == 0.0f && m[1].pos[1] == 0.0f, "mapped: the root's model node is untouched");

    for (int n = 0; n < 3; n++) { memset(&m[n], 0, sizeof(m[n])); m[n].rot[3] = 1.0f; }
    anim_orient_overlay_mapped(&set, 0, 0, 0.5f, map, 3, m);        /* half open: half the rotation (quaternion lerp from the identity), half the translation */
    CHECK(fabsf(zrot(m[2].rot) - 0.5f * angle) < 2e-3f && fabsf(m[0].pos[1] + 0.005f) < 1e-6f, "scale 0.5 (%.4f, %.4f)", zrot(m[2].rot), m[0].pos[1]);

    for (int n = 0; n < 3; n++) { memset(&m[n], 0, sizeof(m[n])); m[n].rot[3] = 1.0f; }
    anim_orient_overlay_mapped(&set, 0, 0, 0.0f, map, 3, m);        /* closed: nothing moves */
    CHECK(fabsf(zrot(m[2].rot)) < 1e-4f && m[0].pos[1] == 0.0f, "scale 0 leaves the pose alone");

    /* the overlay multiplies the node's own rotation (overlay * orientation): a jaw already turned 90 degrees about z keeps it and opens on top */
    for (int n = 0; n < 3; n++) { memset(&m[n], 0, sizeof(m[n])); m[n].rot[3] = 1.0f; }
    float turned[4] = { 0, 0, sinf(3.14159265f / 4.0f), cosf(3.14159265f / 4.0f) };
    memcpy(m[2].rot, turned, 16);
    anim_orient_overlay_mapped(&set, 0, 0, 1.0f, map, 3, m);
    CHECK(fabsf(zrot(m[2].rot) - (3.14159265f / 2.0f + angle)) < 3e-3f, "composes with the orientation (%.4f)", zrot(m[2].rot));

    /* a node with no graph node (0xFF) and bad calls change nothing */
    const uint8_t holes[3] = { 2, 0xFF, 1 };
    for (int n = 0; n < 3; n++) { memset(&m[n], 0, sizeof(m[n])); m[n].rot[3] = 1.0f; }
    anim_orient_overlay_mapped(&set, 0, 0, 1.0f, holes, 3, m);
    CHECK(m[1].rot[3] == 1.0f && m[1].pos[1] == 0.0f && fabsf(zrot(m[2].rot) - angle) < 2e-3f, "an unmapped model node is skipped");
    for (int n = 0; n < 3; n++) { memset(&m[n], 0, sizeof(m[n])); m[n].rot[3] = 1.0f; }
    anim_orient_overlay_mapped(&set, 0, 0, 1.0f, NULL, 3, m);
    anim_orient_overlay_mapped(&set, 0, 0, 1.0f, map, 0, m);
    anim_orient_overlay_mapped(&set, 0, 0, 1.0f, map, ANIM_MAX_NODES + 1, m);
    anim_orient_overlay_mapped(&set, 1, 0, 1.0f, map, 3, m);        /* no such clip */
    anim_orient_overlay_mapped(&set, 0, 1, 1.0f, map, 3, m);        /* no such frame */
    CHECK(fabsf(zrot(m[2].rot)) < 1e-4f && m[0].pos[1] == 0.0f, "bad arguments change nothing");
    put16(blob, table + 38, 0);                                     /* a base clip is not an overlay (overlay_animation_apply ignores it) */
    anim_orient_overlay_mapped(&set, 0, 0, 1.0f, map, 3, m);
    CHECK(fabsf(zrot(m[2].rot)) < 1e-4f && m[0].pos[1] == 0.0f, "a base clip is no overlay");

    /* DCMA */
    uint8_t dcma[8] = { 'D', 'C', 'M', 'A', 5, 0, 0, 0 };
    int16_t clip = 9;
    CHECK(anim_mouth_find(dcma, sizeof(dcma), &clip) == 0 && clip == 5, "DCMA blob");
    dcma[4] = 0xFF; dcma[5] = 0xFF;
    CHECK(anim_mouth_find(dcma, sizeof(dcma), &clip) == 0 && clip == -1, "DCMA: the graph has no mouth clip");
    dcma[0] = 'X';
    CHECK(anim_mouth_find(dcma, sizeof(dcma), &clip) == -1 && anim_mouth_find(dcma, 7, &clip) == -1 && anim_mouth_find(NULL, 8, &clip) == -1 &&
          anim_mouth_find("DCMA\0\0\0\0", 8, NULL) == -1, "bad DCMA rejected");
}

/* ---- unit damage animations on a synthetic DCDA (layout: convert_anims.py docstring) ---- */
static void putf(uint8_t *b, size_t at, float v) { memcpy(b + at, &v, 4); }

enum { SD_CLIPS = 8, SD_TABLE = 32, SD_CLIPS_OFF = SD_TABLE + 352, SD_VARIANTS = SD_CLIPS_OFF + 16 * SD_CLIPS, SD_INFO = SD_VARIANTS + 48,
       SD_SIZE = SD_INFO + 24 + 12 + 32 };

static void sd_clip(uint8_t *b, int i, float weight, int next, int main, int kind, int frames, uint32_t off) {
    uint8_t *c = b + SD_CLIPS_OFF + 16 * i;
    putf(c, 0, weight);
    put16(c, 4, (uint16_t)next); put16(c, 6, (uint16_t)main);
    c[8] = (uint8_t)kind; c[9] = 1; put16(c, 10, (uint16_t)frames); put32(c, 12, off);
}

static void sd_variant(uint8_t *b, int i, uint32_t tag, float soft, float hard, float death, int st, int ht, uint32_t flags) {
    uint8_t *v = b + SD_VARIANTS + 24 * i;
    put32(v, 0, tag); putf(v, 4, soft); putf(v, 8, hard); putf(v, 12, death);
    put16(v, 16, (uint16_t)st); put16(v, 18, (uint16_t)ht); put32(v, 20, flags);
}

static void sd_build(uint8_t *b) {
    memset(b, 0, SD_SIZE);
    memcpy(b, "DCDA", 4);
    put16(b, 4, 176); put16(b, 6, SD_CLIPS); put16(b, 8, 2); put16(b, 10, 1); put16(b, 12, 2); put16(b, 14, 0);
    put32(b, 16, SD_TABLE); put32(b, 20, SD_CLIPS_OFF); put32(b, 24, SD_VARIANTS); put32(b, 28, SD_INFO);
    for (int i = 0; i < 176; i++) put16(b, SD_TABLE + 2 * i, 0xFFFF);
    put16(b, SD_TABLE + 2 * 132, 0);     /* h-kill front gut -> the 0.5 / 1.0 pair */
    put16(b, SD_TABLE + 2 * 44, 2);      /* h-ping front gut -> a clip with dx dy */
    put16(b, SD_TABLE + 2 * 0, 3);       /* s-ping front gut -> the three clip chain */
    put16(b, SD_TABLE + 2 * 175, 5);
    put16(b, SD_TABLE + 2 * 100, 99);    /* outside the graph */
    sd_clip(b, 0, 0.5f, 1, 0, 0, 0, 0);
    sd_clip(b, 1, 1.0f, -1, 0, 0, 0, 0);
    sd_clip(b, 2, 1.0f, -1, 2, 1, 3, SD_INFO);
    sd_clip(b, 3, 0.25f, 4, 3, 0, 0, 0);
    sd_clip(b, 4, 0.75f, 5, 3, 2, 1, SD_INFO + 24);
    sd_clip(b, 5, 1.0f, -1, 3, 3, 2, SD_INFO + 36);
    sd_clip(b, 6, 0.1f, 7, 6, 0, 0, 0);   /* 6 -> 7 -> 6: a loop */
    sd_clip(b, 7, 0.1f, 6, 6, 0, 0, 0);
    sd_variant(b, 0, 10, 0.1f, 0.5f, 0.3f, 3, 9, ANIM_DAMAGE_RESISTS_PINGS | ANIM_DAMAGE_NO_DYING_AIRBORNE);
    sd_variant(b, 1, 20, 0.0f, 0.25f, 0.4f, 0, 6, 0);
    const float i2[6] = { 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f }, i4[3] = { 9, 8, 7 }, i5[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    memcpy(b + SD_INFO, i2, sizeof(i2)); memcpy(b + SD_INFO + 24, i4, sizeof(i4)); memcpy(b + SD_INFO + 36, i5, sizeof(i5));
}

/* OpenCE's classification straight from the source: acos of the clamped dot, negated when cross(damage, forward) < 0 */
static int ref_direction(double dx, double dy, double fx, double fy) {
    double la = sqrt(dx * dx + dy * dy), lf = sqrt(fx * fx + fy * fy);
    dx /= la; dy /= la; fx /= lf; fy /= lf;
    double dot = dx * fx + dy * fy;
    if (dot > 1) dot = 1;
    if (dot < -1) dot = -1;
    double angle = acos(dot);
    if (dx * fy - dy * fx < 0) angle = -angle;
    if (fabs(angle) < 0.7853981852531433) return ANIM_DAMAGE_BACK;
    if (fabs(angle) > 2.159845009446144) return ANIM_DAMAGE_FRONT;
    return angle > 0 ? ANIM_DAMAGE_LEFT : ANIM_DAMAGE_RIGHT;
}

static void synthetic_damage(void) {
    static uint8_t blob[SD_SIZE] __attribute__((aligned(4)));
    sd_build(blob);
    anim_damage_t d;
    CHECK(anim_damage_init(&d, blob, sizeof(blob), SD_CLIPS) == 0, "DCDA init");
    CHECK(anim_damage_init(&d, blob, sizeof(blob), -1) == 0 && anim_damage_init(&d, blob, sizeof(blob), SD_CLIPS) == 0, "DCDA init without a graph count");
    CHECK(anim_damage_init(&d, blob, sizeof(blob), SD_CLIPS + 1) == -1 && !d.blob, "a blob baked against another graph is refused");
    CHECK(anim_damage_head(&d, 3, 0, 0) == -1 && anim_damage_pick(&d, 0, 0.1f) == -1 && anim_damage_main(&d, 0) == -1, "a failed init leaves nothing usable");
    CHECK(anim_damage_init(&d, blob, sizeof(blob), SD_CLIPS) == 0, "DCDA init again");

    /* build_damage_animation_index: ((type * 4) + direction) * 11 + part */
    CHECK(anim_damage_index(0, 0, 0) == 0 && anim_damage_index(1, 0, 0) == 44 && anim_damage_index(3, 0, 0) == 132 &&
          anim_damage_index(2, 3, 10) == 131 && anim_damage_index(3, 3, 10) == 175, "damage index math");
    CHECK(anim_damage_index(4, 0, 0) == -1 && anim_damage_index(0, 4, 0) == -1 && anim_damage_index(0, 0, 11) == -1 &&
          anim_damage_index(-1, 0, 0) == -1 && anim_damage_index(0, 0, -1) == -1, "damage index out of range");
    CHECK(anim_damage_head(&d, ANIM_DAMAGE_HARD_KILL, ANIM_DAMAGE_FRONT, ANIM_PART_GUT) == 0 &&
          anim_damage_head(&d, ANIM_DAMAGE_HARD_PING, ANIM_DAMAGE_FRONT, ANIM_PART_GUT) == 2 &&
          anim_damage_head(&d, ANIM_DAMAGE_HARD_KILL, ANIM_DAMAGE_BACK, ANIM_PART_R_FOOT) == 5, "table lookup");
    CHECK(anim_damage_head(&d, ANIM_DAMAGE_SOFT_PING, ANIM_DAMAGE_LEFT, ANIM_PART_HEAD) == -1, "an empty entry is none");
    CHECK(anim_damage_head(&d, ANIM_DAMAGE_SOFT_KILL, ANIM_DAMAGE_LEFT, ANIM_PART_CHEST) == -1, "an entry that names a clip outside the graph is none");
    CHECK(anim_damage_head(&d, 9, 0, 0) == -1 && anim_damage_head(&d, 0, 0, 11) == -1, "head out of range");
    CHECK(anim_damage_head(NULL, 0, 0, 0) == -1, "head without a blob");

    /* animation_choose_random_permutation_internal: a >= 0, r <= weight[a] stops, else next */
    CHECK(anim_damage_pick(&d, 0, 0.0f) == 0 && anim_damage_pick(&d, 0, 0.25f) == 0 && anim_damage_pick(&d, 0, 0.5f) == 0, "pair: low r takes the head (r == weight stops)");
    CHECK(anim_damage_pick(&d, 0, 0.5001f) == 1 && anim_damage_pick(&d, 0, 0.9999999f) == 1, "pair: high r walks to the second");
    CHECK(anim_damage_pick(&d, 3, 0.2f) == 3 && anim_damage_pick(&d, 3, 0.25f) == 3 && anim_damage_pick(&d, 3, 0.5f) == 4 &&
          anim_damage_pick(&d, 3, 0.75f) == 4 && anim_damage_pick(&d, 3, 0.76f) == 5, "three way chain");
    CHECK(anim_damage_pick(&d, 2, 0.99f) == 2, "a single clip");
    CHECK(anim_damage_pick(&d, 6, 0.9f) == 6, "a looping chain is its first clip (the port's guard)");
    CHECK(anim_damage_pick(&d, 6, 0.05f) == 6 && anim_damage_pick(&d, 7, 0.05f) == 7, "a looping chain still stops on a low r");
    CHECK(anim_damage_pick(&d, -1, 0.5f) == -1 && anim_damage_pick(&d, SD_CLIPS, 0.5f) == -1 && anim_damage_pick(NULL, 0, 0.5f) == -1, "no head, no clip");
    CHECK(anim_damage_pick(&d, 0, NAN) == 1, "NaN walks the chain and ends on its last clip");
    int hits[2] = { 0, 0 };   /* the weights are cumulative: 0.5 / 1.0 is an even split */
    for (int i = 0; i < 1000; i++) hits[anim_damage_pick(&d, 0, i / 1000.0f)]++;
    CHECK(hits[0] == 501 && hits[1] == 499, "pair split %d / %d", hits[0], hits[1]);

    CHECK(anim_damage_weight(&d, 0) == 0.5f && anim_damage_weight(&d, 9) == 0.0f && anim_damage_next(&d, 0) == 1 && anim_damage_next(&d, 1) == -1 &&
          anim_damage_next(&d, -1) == -1 && anim_damage_main(&d, 4) == 3 && anim_damage_is_clip(&d, 4) && !anim_damage_is_clip(&d, 8), "clip accessors");
    CHECK(anim_damage_is_front_clip(&d, ANIM_DAMAGE_HARD_KILL, ANIM_PART_GUT, 1) == 1, "a permutation of the front entry's chain counts as front");
    CHECK(anim_damage_is_front_clip(&d, ANIM_DAMAGE_HARD_KILL, ANIM_PART_GUT, 2) == 0 && anim_damage_is_front_clip(&d, ANIM_DAMAGE_SOFT_PING, ANIM_PART_HEAD, 0) == 0,
          "a clip of another chain, or a type without a front entry, does not");
    CHECK(anim_damage_airborne_dead(&d) == 2 && anim_damage_landing_dead(&d) == 1 && anim_damage_airborne_dead(NULL) == -1, "seat clips");

    float v[4];
    CHECK(anim_damage_frame_info(&d, 2, 1, v) == ANIM_INFO_DX_DY && v[0] == 0.3f && v[1] == 0.4f && v[2] == 0 && v[3] == 0, "frame info dx dy");
    CHECK(anim_damage_frame_info(&d, 4, 0, v) == ANIM_INFO_DX_DY_DYAW && v[0] == 9 && v[1] == 8 && v[2] == 0 && v[3] == 7, "frame info dx dy dyaw");
    CHECK(anim_damage_frame_info(&d, 5, 1, v) == ANIM_INFO_DX_DY_DZ_DYAW && v[0] == 5 && v[1] == 6 && v[2] == 7 && v[3] == 8, "frame info dx dy dz dyaw");
    CHECK(anim_damage_frame_info(&d, 2, 3, v) == ANIM_INFO_NONE && v[0] == 0 && v[1] == 0, "a frame past the info is none");
    CHECK(anim_damage_frame_info(&d, 2, -1, v) == ANIM_INFO_NONE && anim_damage_frame_info(&d, 0, 0, v) == ANIM_INFO_NONE &&
          anim_damage_frame_info(&d, 77, 0, v) == ANIM_INFO_NONE, "no info for a frame, a clip without, a bad clip");

    anim_damage_thresholds_t t;
    CHECK(anim_damage_thresholds(&d, 20, &t) == 0 && t.biped_tag == 20 && t.hard_ping == 0.25f && t.hard_death == 0.4f && t.hard_ticks == 6 &&
          t.soft_ticks == 0 && t.flags == 0, "thresholds of a tag");
    CHECK(anim_damage_thresholds(&d, 10, &t) == 0 && t.soft_ping == 0.1f && t.hard_ping == 0.5f && t.soft_ticks == 3 &&
          t.flags == (ANIM_DAMAGE_RESISTS_PINGS | ANIM_DAMAGE_NO_DYING_AIRBORNE), "thresholds flags");
    CHECK(anim_damage_thresholds(&d, 999, &t) == 1 && t.biped_tag == 10, "an unknown tag gets row 0");
    CHECK(anim_damage_thresholds(&d, 10, NULL) == -1 && anim_damage_thresholds(NULL, 10, &t) == -1 && !anim_damage_thresholds_shared(&d), "thresholds errors / differ");

    /* malformed blobs never read past their size */
    static uint8_t bad[SD_SIZE] __attribute__((aligned(4)));
    anim_damage_t e;
    for (size_t cut = 0; cut < SD_INFO; cut += 1) {
        memcpy(bad, blob, SD_SIZE);
        CHECK(anim_damage_init(&e, bad, cut, SD_CLIPS) == -1, "truncated to %zu bytes was accepted", cut);
    }
    memcpy(bad, blob, SD_SIZE);
    CHECK(anim_damage_init(&e, bad, SD_INFO + 4, SD_CLIPS) == 0 && anim_damage_frame_info(&e, 2, 1, v) == ANIM_INFO_NONE &&
          anim_damage_frame_info(&e, 5, 0, v) == ANIM_INFO_NONE, "frame info beyond the blob is none");
    memcpy(bad, blob, SD_SIZE); bad[0] = 'X';
    CHECK(anim_damage_init(&e, bad, SD_SIZE, SD_CLIPS) == -1 && anim_damage_init(&e, NULL, SD_SIZE, -1) == -1, "bad magic / no blob");
    memcpy(bad, blob, SD_SIZE); put16(bad, 4, 177);
    CHECK(anim_damage_init(&e, bad, SD_SIZE, SD_CLIPS) == -1, "a 177 entry table");
    memcpy(bad, blob, SD_SIZE); put16(bad, 12, 0);
    CHECK(anim_damage_init(&e, bad, SD_SIZE, SD_CLIPS) == -1, "no threshold rows");
    memcpy(bad, blob, SD_SIZE); put16(bad, 8, SD_CLIPS);
    CHECK(anim_damage_init(&e, bad, SD_SIZE, SD_CLIPS) == -1, "a seat clip outside the graph");
    memcpy(bad, blob, SD_SIZE); put32(bad, 20, 0xFFFFFFF0u);
    CHECK(anim_damage_init(&e, bad, SD_SIZE, SD_CLIPS) == -1, "a huge clip offset (no overflow)");
    memcpy(bad, blob, SD_SIZE); put16(bad, 6, 60000);
    CHECK(anim_damage_init(&e, bad, SD_SIZE, -1) == -1, "a huge clip count");
    memcpy(bad, blob, SD_SIZE); put32(bad, SD_CLIPS_OFF + 16 * 2 + 12, 0xFFFFFFFFu);
    CHECK(anim_damage_init(&e, bad, SD_SIZE, SD_CLIPS) == 0 && anim_damage_frame_info(&e, 2, 0, v) == ANIM_INFO_NONE, "a forged info offset is none");
    memcpy(bad, blob, SD_SIZE); put16(bad, SD_CLIPS_OFF + 16 * 0 + 4, 999);
    CHECK(anim_damage_init(&e, bad, SD_SIZE, SD_CLIPS) == 0 && anim_damage_next(&e, 0) == -1 && anim_damage_pick(&e, 0, 0.9f) == 0, "a next outside the graph ends the chain");

    /* directions: the cones of units.c UNIT_DAMAGE_REAR_CONE_ANGLE / FRONT_CONE_ANGLE against OpenCE's own acos formula */
    const float fwd[2] = { 1, 0 };
    int valid = -1;
    float travel[2] = { 1, 0 };
    CHECK(anim_damage_direction(travel, fwd, &valid) == ANIM_DAMAGE_BACK && valid == 1, "damage travelling the way the unit faces hits it from behind");
    travel[0] = -1;
    CHECK(anim_damage_direction(travel, fwd, &valid) == ANIM_DAMAGE_FRONT, "damage travelling against the facing hits the front");
    travel[0] = 0; travel[1] = 1;   /* cross(damage, forward) = 0 * 0 - 1 * 1 < 0: angle -90 degrees */
    CHECK(anim_damage_direction(travel, fwd, NULL) == ANIM_DAMAGE_RIGHT, "cross < 0 is right");
    travel[1] = -1;
    CHECK(anim_damage_direction(travel, fwd, NULL) == ANIM_DAMAGE_LEFT, "cross > 0 is left");
    travel[0] = travel[1] = 0;
    CHECK(anim_damage_direction(travel, fwd, &valid) == ANIM_DAMAGE_BACK && valid == 0, "no damage direction: angle 0, back, not valid");
    const float zero[2] = { 0, 0 };
    travel[0] = 3;
    CHECK(anim_damage_direction(travel, zero, &valid) == ANIM_DAMAGE_BACK && valid == 0, "no forward: not valid");
    CHECK(anim_damage_direction_from_angle(0.0f) == ANIM_DAMAGE_BACK && anim_damage_direction_from_angle(-0.78f) == ANIM_DAMAGE_BACK &&
          anim_damage_direction_from_angle(0.79f) == ANIM_DAMAGE_LEFT && anim_damage_direction_from_angle(-0.79f) == ANIM_DAMAGE_RIGHT &&
          anim_damage_direction_from_angle(2.15f) == ANIM_DAMAGE_LEFT && anim_damage_direction_from_angle(-2.15f) == ANIM_DAMAGE_RIGHT &&
          anim_damage_direction_from_angle(2.17f) == ANIM_DAMAGE_FRONT && anim_damage_direction_from_angle(-3.1f) == ANIM_DAMAGE_FRONT, "cone angles");
    int wrong = 0, wrong_angle = 0, seen[4] = { 0 };
    const double rear = 0.7853981852531433, front = 2.159845009446144;
    for (int i = 0; i < 3600; i++) {
        double facing = 0.37, heading = (i + 0.5) * 6.283185307179586 / 3600.0 - 3.141592653589793;
        double delta = facing - heading;   /* signed_angle_between_vectors2d(damage, forward) */
        while (delta > 3.141592653589793) delta -= 6.283185307179586;
        while (delta < -3.141592653589793) delta += 6.283185307179586;
        if (fabs(fabs(delta) - rear) < 2e-3 || fabs(fabs(delta) - front) < 2e-3) continue;   /* float rounding at the cone edge */
        float dv[2] = { 7.0f * (float)cos(heading), 7.0f * (float)sin(heading) }, fv[2] = { (float)cos(facing), (float)sin(facing) };
        int want = ref_direction(dv[0], dv[1], fv[0], fv[1]);
        seen[want]++;
        if (anim_damage_direction(dv, fv, NULL) != want) wrong++;
        if (anim_damage_direction_from_angle(anim_damage_angle(dv, fv)) != want) wrong_angle++;
    }
    CHECK(wrong == 0 && wrong_angle == 0, "direction sweep: %d / %d disagree with the acos formula", wrong, wrong_angle);
    CHECK(seen[0] > 300 && seen[1] > 300 && seen[2] > 300 && seen[3] > 300, "the sweep covers every cone (%d %d %d %d)", seen[0], seen[1], seen[2], seen[3]);
    float a90[2] = { 0, -1 };
    CHECK(fabsf(anim_damage_angle(a90, fwd) - 1.5707964f) < 1e-3f && fabsf(anim_damage_angle(travel, zero)) == 0.0f, "signed angle");
}

/* ---- one-shots that ignore `next` and the dying hold (units.c:10398-10438) on a synthetic DCN2 ---- */
static void synthetic_hold(void) {
    static uint8_t blob[256] __attribute__((aligned(4)));
    memset(blob, 0, sizeof(blob));
    memcpy(blob, "DCN2", 4);
    put16(blob, 4, 1); put16(blob, 6, 3);
    for (int i = 0; i < 28; i++) put16(blob, 8 + 2 * i, 0xFFFF);
    put16(blob, 64, 0xFFFF);
    const size_t table = 68;   /* 64 + the parents rounded up to 4 */
    const uint16_t frames[3] = { 5, 5, 1 };
    const int16_t next[3] = { 1, -1, -1 };
    for (int i = 0; i < 3; i++) {
        memcpy(blob + table + 48 * i, "clip", 4);
        put16(blob, table + 48 * i + 32, frames[i]); put16(blob, table + 48 * i + 36, (uint16_t)next[i]);
    }
    anim_set_t set;
    CHECK(anim_set_init(&set, blob, sizeof(blob)) == 0, "hold set");
    animator_t a;
    anim_play(&a, 0, 0);
    for (int i = 0; i < 10; i++) anim_update(&set, &a, 1.0f / 30.0f);
    CHECK(a.anim == 1, "anim_update still follows next (the old behaviour is unchanged)");

    anim_play(&a, 0, 0);
    for (int i = 0; i < 3; i++) anim_update_oneshot(&set, &a, 1.0f / 30.0f);
    CHECK(a.anim == 0 && a.t > 2.9f && a.t < 3.1f && !a.done, "oneshot runs");
    for (int i = 0; i < 20; i++) anim_update_oneshot(&set, &a, 1.0f / 30.0f);
    CHECK(a.anim == 0 && a.t == 4.0f && a.done, "oneshot holds frame_count - 1 and never switches to next (t %.2f)", a.t);
    anim_update_oneshot(&set, &a, 1.0f / 30.0f);
    CHECK(a.anim == 0 && a.t == 4.0f && a.done, "oneshot stays held");

    anim_play(&a, 0, 0);
    int ticks = 0;
    while (!a.done && ticks < 100) { anim_update_dying(&set, &a, 1.0f / 30.0f); ticks++; }
    CHECK(a.anim == 0 && a.t == 3.0f && ticks == 3 && anim_dying_hold_frame(&set, 0) == 3, "dying clip rests on frame_count - 2 (t %.2f after %d ticks)", a.t, ticks);
    for (int i = 0; i < 10; i++) anim_update_dying(&set, &a, 1.0f / 30.0f);
    CHECK(a.t == 3.0f && a.done, "dying hold is stable");
    anim_play(&a, 2, 0);
    anim_update_dying(&set, &a, 1.0f / 30.0f);
    CHECK(a.t == 0.0f && a.done && anim_dying_hold_frame(&set, 2) == 0, "a one frame clip holds frame 0");
    anim_play(&a, 7, 0);
    anim_update_oneshot(&set, &a, 1.0f); anim_update_dying(&set, &a, 1.0f);
    CHECK(a.t == 0.0f && anim_dying_hold_frame(&set, 7) == -1 && anim_dying_hold_frame(&set, -1) == -1, "a clip outside the graph is left alone");
}

/* ---- the real a10 graphs (convert_anims.py read_damage over the same antr gives these numbers) ---- */
static const anim_set_t *real_set(uint32_t antr, anim_set_t *set) {
    uint32_t size;
    const uint8_t *g = pak_find(anims_pak, 0x80000000u | antr, &size);
    return g && anim_set_init(set, g, size) == 0 ? set : NULL;
}

static int real_damage(uint32_t antr, const anim_set_t *set, anim_damage_t *d) {
    uint32_t size;
    const uint8_t *b = pak_find(anims_pak, ANIM_DAMAGE_KEY | antr, &size);
    return b ? anim_damage_init(d, b, size, set->anim_count) : -2;
}

static void damage_real(void) {
    anim_set_t marine, elite, grunt, cyborg;
    anim_damage_t dm, de, dg, dc;
    CHECK(real_set(239, &marine) && real_set(2438, &elite) && real_set(2664, &grunt) && real_set(1393, &cyborg), "damage graphs present");
    CHECK(real_damage(239, &marine, &dm) == 0 && real_damage(2438, &elite, &de) == 0 && real_damage(2664, &grunt, &dg) == 0 &&
          real_damage(1393, &cyborg, &dc) == 0, "DCDA of marine, elite, grunt and cyborg");
    CHECK(real_damage(399, &marine, &dm) == -2, "a graph without a table has no DCDA (absent: the caller keeps its old behaviour)");
    CHECK(real_damage(239, &marine, &dm) == 0 && real_damage(239, &elite, &dg) == -1, "a DCDA is refused against a graph of another size");
    real_damage(239, &marine, &dm); real_damage(2664, &grunt, &dg);

    /* index 44 is h-ping front gut and 132 h-kill front gut in every biped graph that has them */
    CHECK(anim_damage_index(1, 0, 0) == 44 && anim_damage_index(3, 0, 0) == 132, "raw indices");
    const anim_set_t *sets[3] = { &marine, &elite, &cyborg };
    const anim_damage_t *ds[3] = { &dm, &de, &dc };
    for (int i = 0; i < 3; i++) {
        CHECK(anim_damage_head(ds[i], 3, 0, 0) == anim_find(sets[i], "h-kill front gut"), "graph %d: 132 is h-kill front gut", i);
        CHECK(i == 2 || anim_damage_head(ds[i], 1, 0, 0) == anim_find(sets[i], "h-ping front gut"), "graph %d: 44 is h-ping front gut", i);
    }
    CHECK(anim_damage_head(&dg, 1, 0, 0) == anim_find(&grunt, "h-ping front gut") && anim_damage_head(&dg, 3, 0, 0) == anim_find(&grunt, "h-kill front gut%0"), "grunt 44 / 132");

    /* the documented fallbacks of the data */
    CHECK(anim_damage_head(&dm, 1, ANIM_DAMAGE_BACK, ANIM_PART_HEAD) == anim_find(&marine, "h-ping back chest"), "marine h-ping back head is h-ping back chest");
    CHECK(anim_damage_head(&dm, 0, ANIM_DAMAGE_RIGHT, ANIM_PART_L_LEG) == anim_find(&marine, "s-ping front gut%0"), "marine soft pings are all front gut");
    CHECK(anim_damage_head(&de, 3, ANIM_DAMAGE_LEFT, ANIM_PART_GUT) == anim_find(&elite, "s-kill left gut") &&
          anim_damage_head(&de, 3, ANIM_DAMAGE_RIGHT, ANIM_PART_HEAD) == anim_find(&elite, "s-kill right gut"), "elite h-kill left / right are the s-kill clips");
    CHECK(anim_damage_head(&dg, 3, ANIM_DAMAGE_LEFT, ANIM_PART_GUT) == anim_find(&grunt, "s-kill left gut%0") &&
          anim_damage_head(&dg, 3, ANIM_DAMAGE_RIGHT, ANIM_PART_L_ARM) == anim_find(&grunt, "s-kill front gut%0"), "grunt h-kill left / right");
    CHECK(anim_damage_head(&dg, 0, ANIM_DAMAGE_FRONT, ANIM_PART_GUT) == -1 && anim_damage_head(&dg, 0, ANIM_DAMAGE_BACK, ANIM_PART_HEAD) == -1,
          "the grunt has no soft ping at all (none, not a fallback)");
    CHECK(anim_damage_head(&dc, 1, ANIM_DAMAGE_FRONT, ANIM_PART_GUT) == -1 && anim_damage_head(&dc, 2, ANIM_DAMAGE_FRONT, ANIM_PART_GUT) == anim_find(&cyborg, "s-kill front gut"),
          "the cyborg has no hard ping, and kills");

    /* permutation chains (OpenCE weights 0.5 / 1.0, the cyborg's 1/3 / 2/3 / 1) */
    int m0 = anim_find(&marine, "s-ping front gut%0"), m1 = anim_find(&marine, "s-ping front gut%1");
    CHECK(m0 == 107 && m1 == 108 && anim_damage_next(&dm, m0) == m1 && anim_damage_weight(&dm, m0) == 0.5f && anim_damage_weight(&dm, m1) == 1.0f, "marine s-ping 107 -> 108");
    CHECK(anim_damage_pick(&dm, m0, 0.3f) == m0 && anim_damage_pick(&dm, m0, 0.5f) == m0 && anim_damage_pick(&dm, m0, 0.6f) == m1, "marine s-ping pick");
    int e0 = anim_find(&elite, "s-ping back gut%0"), e1 = anim_find(&elite, "s-ping back gut%1");
    CHECK(e0 == 71 && e1 == 72 && anim_damage_next(&de, e0) == e1 && anim_damage_pick(&de, e0, 0.9f) == e1 && anim_damage_pick(&de, e0, 0.1f) == e0 &&
          anim_damage_head(&de, 0, ANIM_DAMAGE_BACK, ANIM_PART_GUT) == e0, "elite s-ping back 71 -> 72");
    int g0 = anim_find(&grunt, "s-kill front gut%0"), g1 = anim_find(&grunt, "s-kill front gut%1");
    CHECK(g0 == 49 && g1 == 50 && anim_damage_next(&dg, g0) == g1 && anim_damage_pick(&dg, g0, 0.9f) == g1 && anim_damage_pick(&dg, g0, 0.1f) == g0 &&
          anim_damage_head(&dg, 2, ANIM_DAMAGE_FRONT, ANIM_PART_GUT) == g0, "grunt s-kill front 49 -> 50");
    CHECK(anim_damage_main(&dg, g1) == g0 && anim_damage_is_front_clip(&dg, 2, ANIM_PART_GUT, g1) &&
          anim_damage_is_front_clip(&dg, 2, ANIM_PART_GUT, anim_damage_pick(&dg, anim_damage_head(&dg, 2, ANIM_DAMAGE_BACK, ANIM_PART_GUT), 0.7f)),
          "a grunt s-kill from behind plays the front chain and counts as front");
    CHECK(!anim_damage_is_front_clip(&dm, 3, ANIM_PART_GUT, anim_damage_head(&dm, 3, ANIM_DAMAGE_BACK, ANIM_PART_GUT)), "a marine h-kill from behind is its own clip");
    int c0 = anim_find(&cyborg, "s-ping front gut%0");
    CHECK(anim_damage_pick(&dc, c0, 0.3f) == c0 && anim_damage_pick(&dc, c0, 0.5f) == c0 + 1 && anim_damage_pick(&dc, c0, 0.9f) == c0 + 2 &&
          fabsf(anim_damage_weight(&dc, c0) - 1.0f / 3.0f) < 1e-3f && fabsf(anim_damage_weight(&dc, c0 + 1) - 2.0f / 3.0f) < 1e-3f, "cyborg s-ping three way chain");

    /* seat clips of the `stand` seat */
    CHECK(anim_damage_airborne_dead(&dm) == anim_find(&marine, "stand airborne-dead") && anim_damage_landing_dead(&dm) == anim_find(&marine, "stand landing-dead%2"),
          "marine seat death clips (landing-dead%%2: the data's own pick, the plain landing-dead is orphaned)");
    CHECK(anim_damage_landing_dead(&dg) == anim_find(&grunt, "stand landing-dead") && anim_damage_airborne_dead(&dc) == anim_find(&cyborg, "stand airborne-dead"), "grunt / cyborg seat death clips");

    /* frame info: the totals Python reads from the same antr */
    float v[4], dx = 0, dy = 0;
    int k = anim_find(&marine, "h-kill back gut"), frames = anim_frame_count(&marine, k);
    CHECK(frames == 40 && anim_damage_head(&dm, 3, ANIM_DAMAGE_BACK, ANIM_PART_GUT) == k && anim_damage_is_clip(&dm, k), "marine h-kill back gut");
    for (int f = 0; f < frames; f++) {
        CHECK(anim_damage_frame_info(&dm, k, f, v) == ANIM_INFO_DX_DY, "frame info type of frame %d", f);
        dx += v[0]; dy += v[1];
    }
    CHECK(fabsf(dx - 1.70398f) < 2e-4f && fabsf(dy) < 1e-5f, "marine h-kill back gut slides %.5f, %.5f", dx, dy);
    anim_damage_frame_info(&dm, k, 10, v);
    CHECK(fabsf(v[0] - 0.061145f) < 1e-5f && v[1] == 0.0f, "marine h-kill back gut frame 10");
    CHECK(anim_damage_frame_info(&dm, k, frames, v) == ANIM_INFO_NONE, "the frame after the last");
    k = anim_find(&elite, "h-ping back l-arm");
    CHECK(anim_damage_frame_info(&de, k, 10, v) == ANIM_INFO_DX_DY_DYAW && fabsf(v[0] - 0.035671f) < 1e-5f && fabsf(v[1] + 0.012951f) < 1e-5f &&
          v[2] == 0.0f && fabsf(v[3] + 0.099573f) < 1e-5f, "elite h-ping back l-arm has a yaw (%.6f)", v[3]);
    CHECK(anim_damage_frame_info(&dm, anim_find(&marine, "stand rifle idle"), 0, v) == ANIM_INFO_NONE && !anim_damage_is_clip(&dm, anim_find(&marine, "stand rifle idle")),
          "an idle clip is not a damage clip");

    /* thresholds (marine 419 marine_armored, elite 2414, grunt 2650, cyborg 1385 / 3103) */
    anim_damage_thresholds_t t;
    CHECK(anim_damage_thresholds(&dm, 419, &t) == 0 && t.soft_ping == 0.0f && t.hard_ping == 0.0f && t.hard_death == 0.4f && t.soft_ticks == 0 &&
          t.hard_ticks == 9 && t.flags == 0 && anim_damage_thresholds_shared(&dm), "marine thresholds");
    CHECK(anim_damage_thresholds(&dm, 207, &t) == 0 && t.hard_ticks == 9 && anim_damage_thresholds(&dm, 1384, &t) == 0 && t.hard_death == 0.4f &&
          anim_damage_thresholds(&dm, 5, &t) == 1 && t.biped_tag == 207, "crewman and unarmed marine share the marine graph; an unknown tag is the default");
    CHECK(anim_damage_thresholds(&de, 2414, &t) == 0 && t.hard_ping == 0.3f && t.hard_death == 0.3f && t.hard_ticks == 15, "elite thresholds");
    CHECK(anim_damage_thresholds(&dg, 2650, &t) == 0 && t.hard_ping == 0.25f && t.hard_death == 0.4f && t.hard_ticks == 6, "grunt thresholds");
    CHECK(anim_damage_thresholds(&dc, 3103, &t) == 0 && t.hard_death == 0.0f && t.hard_ping == 0.0f && t.soft_ticks == 9 && t.hard_ticks == 0, "cyborg thresholds (never a hard kill)");
}

/* ---- AI weapon overlays: the DCFA reader and OpenCE's overlay timing rules, synthetic (layout: convert_anims.py docstring) ---- */
static void sf_label(uint8_t *b, int i, const char *label, const int16_t clips[6]) {
    uint8_t *row = b + 8 + 28 * i;
    memset(row, 0, 28);
    memcpy(row, label, strlen(label));
    memcpy(row + 16, clips, 12);
}

static void sf_chain(uint8_t *b, int labels, int i, int clip, int next, float weight) {
    uint8_t *row = b + 8 + 28 * labels + 8 * i;
    int16_t c = (int16_t)clip, n = (int16_t)next;
    memcpy(row, &c, 2);
    memcpy(row + 2, &n, 2);
    memcpy(row + 4, &weight, 4);
}

/* the frames shown by a weapon overlay of a unit that stays in unit_state: start at frame 0 (shown), then one anim_overlay_tick per tick */
static int shown_until_cleared(int frame_count, int loop_frame, int unit_state, int limit, int shown[]) {
    int frame = 0, n = 0;
    shown[n++] = frame;
    for (int tick = 0; tick < limit; tick++) {
        int r = anim_overlay_tick(frame_count, loop_frame, unit_state, &frame);
        if (r == ANIM_OVERLAY_CLEARED) return n;
        shown[n++] = frame;
    }
    return -1;
}

/* ---- AI melee: the DCMC reader (layout: convert_anims.py docstring; tests/test_anim_melee.py bakes real blobs and tests/test_actor_death.py plays them) ---- */
static void sm_label(uint8_t *b, int i, const char *label, int attack) {
    uint8_t *row = b + 8 + 20 * i;
    int16_t a = (int16_t)attack;
    memset(row, 0, 20);
    memcpy(row, label, strlen(label));
    memcpy(row + 16, &a, 2);
}

/* chain row i of a blob with `labels` label rows: clip s16, next s16, weight f32, key frame u16, 2 spare */
static void sm_chain(uint8_t *b, int labels, int i, int clip, int next, float weight, int key) {
    uint8_t *row = b + 8 + 20 * labels + 12 * i;
    int16_t c = (int16_t)clip, n = (int16_t)next;
    memset(row, 0, 12);
    memcpy(row, &c, 2);
    memcpy(row + 2, &n, 2);
    memcpy(row + 4, &weight, 4);
    put16(row, 8, (uint16_t)key);
}

static void synthetic_melee(void) {
    static uint8_t blob[8 + 20 * 3 + 12 * 3] __attribute__((aligned(4)));
    memset(blob, 0, sizeof(blob));
    memcpy(blob, "DCMC", 4);
    put16(blob, 4, 3); put16(blob, 6, 3);
    sm_label(blob, 0, "pr", 95); sm_label(blob, 1, "fb", 121); sm_label(blob, 2, "", -1);
    sm_chain(blob, 3, 0, 95, -1, 1.0f, 20); sm_chain(blob, 3, 1, 121, 122, 0.5f, 15); sm_chain(blob, 3, 2, 122, -1, 1.0f, 13);   /* the sword: 121 -> 122 */
    int16_t clip = -7;
    CHECK(anim_melee_find(blob, sizeof(blob), "pr", 2, &clip) == 0 && clip == 95, "melee: pr");
    CHECK(anim_melee_find(blob, sizeof(blob), "FB", 2, &clip) == 0 && clip == 121, "melee: labels are case-insensitive (units.c:8192 _stricmp)");
    CHECK(anim_melee_find(blob, sizeof(blob), "fbXX", 2, &clip) == 0 && clip == 121, "melee: an unterminated label is cut at label_len");
    CHECK(anim_melee_find(blob, sizeof(blob), "", 0, &clip) == 0 && clip == -1 && anim_melee_find(blob, sizeof(blob), NULL, 0, &clip) == 0, "melee: the unarmed label has a row with no clip");
    CHECK(anim_melee_find(blob, sizeof(blob), "f", 1, &clip) == -1 && anim_melee_find(blob, sizeof(blob), "fbb", 3, &clip) == -1 &&
          anim_melee_find(blob, sizeof(blob), "ne", 2, &clip) == -1, "melee: an unknown label (a prefix or an extension is not it)");
    CHECK(anim_melee_find(blob, sizeof(blob), "0123456789abcdef", 16, &clip) == -1, "melee: a label of 16 characters can never match");
    uint8_t bad[sizeof(blob)];
    memcpy(bad, blob, sizeof(bad));
    bad[3] = 'X';
    CHECK(anim_melee_find(bad, sizeof(bad), "pr", 2, &clip) == -1, "melee: bad magic");
    CHECK(anim_melee_find(NULL, 0, "pr", 2, &clip) == -1 && anim_melee_find(blob, 7, "pr", 2, &clip) == -1 && anim_melee_find(blob, sizeof(blob), "pr", 2, NULL) == -1, "melee: no blob, no output");
    for (size_t n = 8; n < sizeof(blob); n += 7)
        CHECK(anim_melee_find(blob, n, "pr", 2, &clip) == -1, "melee: truncated to %zu bytes is refused", n);
    memcpy(bad, blob, sizeof(bad));
    put16(bad, 4, 0xFFFF);
    CHECK(anim_melee_find(bad, sizeof(bad), "pr", 2, &clip) == -1, "melee: a huge label count is refused without overflow");
    memcpy(bad, blob, sizeof(bad));
    put16(bad, 6, 0xFFFF);
    CHECK(anim_melee_find(bad, sizeof(bad), "pr", 2, &clip) == -1, "melee: a huge chain count is refused without overflow");
    CHECK(ANIM_MELEE_KEY == 0x30000000u && (ANIM_MELEE_KEY & 0xE0000000u) == ANIM_DEVICE_KEY, "melee: the key is the device prefix with bit 28 (the magic tells DCVS from DCMC)");
    /* the permutation chain: anim_melee_next reads the row of a clip */
    int16_t next = -7;
    CHECK(anim_melee_next(blob, sizeof(blob), 121, &next) == 0 && next == 122, "melee next: the sword head leads to its second permutation");
    CHECK(anim_melee_next(blob, sizeof(blob), 122, &next) == 0 && next == -1, "melee next: the second permutation ends the chain");
    CHECK(anim_melee_next(blob, sizeof(blob), 95, &next) == 0 && next == -1, "melee next: a clip with one permutation");
    next = -7;
    CHECK(anim_melee_next(blob, sizeof(blob), 96, &next) == -1 && next == -7, "melee next: an unlisted clip leaves the output alone");
    CHECK(anim_melee_next(blob, sizeof(blob), -1, &next) == -1 && anim_melee_next(blob, sizeof(blob), 32768, &next) == -1, "melee next: no clip, a clip past s16");
    CHECK(anim_melee_next(NULL, 0, 121, &next) == -1 && anim_melee_next(blob, 7, 121, &next) == -1 && anim_melee_next(blob, sizeof(blob), 121, NULL) == -1, "melee next: no blob, no output");
    memcpy(bad, blob, sizeof(bad));
    bad[1] = 'X';
    CHECK(anim_melee_next(bad, sizeof(bad), 121, &next) == -1, "melee next: bad magic");
    for (size_t n = 0; n < sizeof(blob); n++)
        CHECK(anim_melee_next(blob, n, 122, &next) == -1, "melee next: truncated to %zu bytes is refused", n);
    memcpy(bad, blob, sizeof(bad));
    put16(bad, 4, 0xFFFF);
    CHECK(anim_melee_next(bad, sizeof(bad), 121, &next) == -1, "melee next: a huge label count is refused without overflow");
    memcpy(bad, blob, sizeof(bad));
    put16(bad, 6, 0xFFFF);
    CHECK(anim_melee_next(bad, sizeof(bad), 121, &next) == -1, "melee next: a huge chain count is refused without overflow");
    puts("synthetic melee checked");
}

static void synthetic_fire(void) {
    static uint8_t blob[8 + 28 * 3 + 8 * 4] __attribute__((aligned(4)));
    const int16_t ar[6] = { 5, 7, -1, -1, 9, -1 }, none[6] = { -1, -1, -1, -1, -1, -1 }, sg[6] = { 12, -1, -1, -1, -1, 3 };
    memset(blob, 0, sizeof(blob));
    memcpy(blob, "DCFA", 4);
    put16(blob, 4, 3); put16(blob, 6, 4);
    sf_label(blob, 0, "ar", ar); sf_label(blob, 1, "", none); sf_label(blob, 2, "sg", sg);
    sf_chain(blob, 3, 0, 5, 6, 0.5f); sf_chain(blob, 3, 1, 6, -1, 1.0f); sf_chain(blob, 3, 2, 7, -1, 1.0f); sf_chain(blob, 3, 3, 9, 9, 0.25f);   /* 9 loops on itself */
    int16_t c[6];
    CHECK(anim_fire_find(blob, sizeof(blob), "ar", 2, c) == 0 && memcmp(c, ar, 12) == 0, "fire: ar clips");
    CHECK(anim_fire_find(blob, sizeof(blob), "AR", 2, c) == 0 && c[0] == 5, "fire: labels are case-insensitive (units.c:8192 _stricmp)");
    CHECK(anim_fire_find(blob, sizeof(blob), "arXX", 2, c) == 0 && c[1] == 7, "fire: an unterminated label is cut at label_len");
    CHECK(anim_fire_find(blob, sizeof(blob), "", 0, c) == 0 && memcmp(c, none, 12) == 0 && anim_fire_find(blob, sizeof(blob), NULL, 0, c) == 0, "fire: the unarmed label");
    CHECK(anim_fire_find(blob, sizeof(blob), "s", 1, c) == -1 && anim_fire_find(blob, sizeof(blob), "sgg", 3, c) == -1 &&
          anim_fire_find(blob, sizeof(blob), "ne", 2, c) == -1, "fire: an unknown label (a prefix or an extension is not it)");
    CHECK(anim_fire_find(blob, sizeof(blob), "0123456789abcdef", 16, c) == -1, "fire: a label of 16 characters can never match");
    CHECK(anim_fire_clip(c, 0) == -1, "fire: the none action has no clip");
    anim_fire_find(blob, sizeof(blob), "ar", 2, c);
    CHECK(anim_fire_clip(c, ANIM_OVERLAY_PRIMARY_RECOIL) == 5 && anim_fire_clip(c, ANIM_OVERLAY_SECONDARY_RECOIL) == 7 &&
          anim_fire_clip(c, ANIM_OVERLAY_PRIMARY_CHARGED) == -1 && anim_fire_clip(c, ANIM_OVERLAY_PRIMARY_CHAMBER) == 9 &&
          anim_fire_clip(c, ANIM_OVERLAY_SECONDARY_CHAMBER) == -1 && anim_fire_clip(c, ANIM_OVERLAY_ACTIONS) == -1 && anim_fire_clip(c, -1) == -1,
          "fire: clips are indexed by overlay_action - 1");
    CHECK(ANIM_OVERLAY_PRIMARY_RECOIL == 1 && ANIM_OVERLAY_SECONDARY_CHAMBER == 6 && ANIM_FIRE_CLIPS == ANIM_OVERLAY_ACTIONS - 1, "fire: overlay_action values (units.c:721)");

    /* bad blobs: magic, a count that does not fit, every truncation */
    uint8_t bad[sizeof(blob)];
    memcpy(bad, blob, sizeof(bad));
    bad[0] = 'X';
    CHECK(anim_fire_find(bad, sizeof(bad), "ar", 2, c) == -1 && anim_fire_pick(bad, sizeof(bad), 5, 0.1f) == -1, "fire: bad magic");
    CHECK(anim_fire_find(NULL, 0, "ar", 2, c) == -1 && anim_fire_find(blob, 7, "ar", 2, c) == -1, "fire: no blob");
    for (size_t n = 0; n < sizeof(blob); n++)
        CHECK(anim_fire_find(blob, n, "ar", 2, c) == -1 && anim_fire_pick(blob, n, 5, 0.1f) == -1, "fire: truncated to %zu bytes is refused", n);
    memcpy(bad, blob, sizeof(bad));
    put16(bad, 4, 0xFFFF);
    CHECK(anim_fire_find(bad, sizeof(bad), "ar", 2, c) == -1, "fire: a huge label count is refused without overflow");
    put16(bad, 4, 3); put16(bad, 6, 0xFFFF);
    CHECK(anim_fire_pick(bad, sizeof(bad), 5, 0.1f) == -1, "fire: a huge chain count is refused without overflow");

    /* permutation walk (model_animations.c:743: random <= runtime_normalized_weight, else next) */
    CHECK(anim_fire_pick(blob, sizeof(blob), 5, 0.0f) == 5 && anim_fire_pick(blob, sizeof(blob), 5, 0.5f) == 5 &&
          anim_fire_pick(blob, sizeof(blob), 5, 0.5001f) == 6 && anim_fire_pick(blob, sizeof(blob), 5, 1.0f) == 6, "fire: pick walks the chain 5 -> 6");
    CHECK(anim_fire_pick(blob, sizeof(blob), 7, 0.99f) == 7 && anim_fire_pick(blob, sizeof(blob), 7, 1.0f) == 7, "fire: a lone clip of weight 1 is always picked");
    CHECK(anim_fire_pick(blob, sizeof(blob), 40, 0.9f) == 40, "fire: a clip the table does not list stands alone");
    CHECK(anim_fire_pick(blob, sizeof(blob), 9, 0.1f) == 9 && anim_fire_pick(blob, sizeof(blob), 9, 0.9f) == 9, "fire: a chain that loops gives its head");
    CHECK(anim_fire_pick(blob, sizeof(blob), -1, 0.1f) == -1, "fire: no head, no clip");
    CHECK(anim_fire_pick(blob, sizeof(blob), 5, 2.0f) == 6 && anim_fire_pick(blob, sizeof(blob), 5, NAN) == 6, "fire: r past the last weight gives the last clip");

    /* the restart rule: units.c:3561 overlay_action >= current */
    int ok = 1;
    for (int cur = 0; cur < ANIM_OVERLAY_ACTIONS; cur++)
        for (int next = 0; next < ANIM_OVERLAY_ACTIONS; next++)
            ok &= anim_overlay_restarts(cur, next) == (next >= 1 && next >= cur);
    CHECK(ok, "overlay restart rule: a new action restarts at equal or higher priority");
    CHECK(anim_overlay_restarts(ANIM_OVERLAY_NONE, ANIM_OVERLAY_PRIMARY_RECOIL) && anim_overlay_restarts(ANIM_OVERLAY_PRIMARY_RECOIL, ANIM_OVERLAY_PRIMARY_RECOIL) &&
          anim_overlay_restarts(ANIM_OVERLAY_PRIMARY_RECOIL, ANIM_OVERLAY_SECONDARY_RECOIL) && !anim_overlay_restarts(ANIM_OVERLAY_SECONDARY_RECOIL, ANIM_OVERLAY_PRIMARY_RECOIL) &&
          !anim_overlay_restarts(ANIM_OVERLAY_PRIMARY_CHAMBER, ANIM_OVERLAY_PRIMARY_RECOIL) && !anim_overlay_restarts(0, 7) && !anim_overlay_restarts(0, -1),
          "overlay restart rule: examples (chamber outranks recoil, an action outside 1..6 never starts)");
    CHECK(anim_overlay_for_weapon_state(ANIM_WEAPON_PRIMARY_RECOIL) == ANIM_OVERLAY_PRIMARY_RECOIL && anim_overlay_for_weapon_state(ANIM_WEAPON_SECONDARY_RECOIL) == ANIM_OVERLAY_SECONDARY_RECOIL &&
          anim_overlay_for_weapon_state(ANIM_WEAPON_PRIMARY_CHAMBER) == ANIM_OVERLAY_PRIMARY_CHAMBER && anim_overlay_for_weapon_state(ANIM_WEAPON_SECONDARY_CHAMBER) == ANIM_OVERLAY_SECONDARY_CHAMBER &&
          anim_overlay_for_weapon_state(ANIM_WEAPON_PRIMARY_CHARGED) == ANIM_OVERLAY_PRIMARY_CHARGED && anim_overlay_for_weapon_state(ANIM_WEAPON_SECONDARY_CHARGED) == ANIM_OVERLAY_SECONDARY_CHARGED &&
          anim_overlay_for_weapon_state(ANIM_WEAPON_IDLE) == 0 && anim_overlay_for_weapon_state(ANIM_WEAPON_PRIMARY_RELOAD) == 0 && anim_overlay_for_weapon_state(ANIM_WEAPON_SECONDARY_RELOAD) == 0 &&
          anim_overlay_for_weapon_state(9) == 0 && anim_overlay_for_weapon_state(10) == 0 && anim_overlay_for_weapon_state(-1) == 0,
          "weapon state -> overlay action (units.c:3628)");

    /* the refuse-to-start states (units.c:3565-3578) and the loop rule (units.c:7992), over every unit state */
    static const int refused[] = { ANIM_UNIT_HARD_PING, ANIM_UNIT_DYING_AIRBORNE, ANIM_UNIT_DYING, ANIM_UNIT_ENTERING_SEAT, ANIM_UNIT_EXITING_SEAT,
                                   ANIM_UNIT_AI_IMPULSE, ANIM_UNIT_MELEE_ATTACK, ANIM_UNIT_MELEE_AIRBORNE, ANIM_UNIT_MELEE_CONTINUOUS, ANIM_UNIT_THROW_GRENADE,
                                   ANIM_UNIT_RESURRECT_FRONT, ANIM_UNIT_RESURRECT_BACK, ANIM_UNIT_LEAP_START, ANIM_UNIT_LEAP_MELEE };
    CHECK(ANIM_UNIT_TURN_RIGHT == 3 && ANIM_UNIT_MOVE_FRONT == 4 && ANIM_UNIT_HARD_PING == 23 && ANIM_UNIT_DYING == 25 && ANIM_UNIT_LEAP_START == 39 && ANIM_UNIT_LEAP_MELEE == 41 &&
          ANIM_UNIT_STATES == 44, "unit state values (units.h:149)");
    for (int s = -1; s <= ANIM_UNIT_STATES; s++) {
        int expect_refused = 0;
        for (size_t k = 0; k < sizeof(refused) / sizeof(refused[0]); k++) expect_refused |= refused[k] == s;
        CHECK(anim_overlay_may_start(s) == !expect_refused, "unit state %d: may start %d", s, anim_overlay_may_start(s));
        CHECK(anim_overlay_loops(s) == (s == ANIM_UNIT_TURN_RIGHT || s == ANIM_UNIT_MOVE_FRONT), "unit state %d: loops %d", s, anim_overlay_loops(s));
    }

    /* timing.  A clip of n frames: fire at frame 0, +1 per tick; the counter reaching n - 1 clears it, so frames 0 .. n - 2 are shown */
    int shown[64], n = shown_until_cleared(4, 0, ANIM_UNIT_IDLE, 40, shown);
    CHECK(n == 3 && shown[0] == 0 && shown[1] == 1 && shown[2] == 2, "overlay of 4 frames idle: shows 0 1 2, cleared at 3 (%d shown)", n);
    n = shown_until_cleared(15, 0, ANIM_UNIT_MOVE_BACK, 40, shown);
    CHECK(n == 14 && shown[13] == 13, "overlay of 15 frames while moving back: shows 0 .. 13 (%d shown)", n);
    n = shown_until_cleared(2, 0, ANIM_UNIT_IDLE, 10, shown);
    CHECK(n == 1 && shown[0] == 0, "overlay of 2 frames shows only frame 0");
    n = shown_until_cleared(1, 0, ANIM_UNIT_IDLE, 10, shown);
    CHECK(n == -1, "overlay of 1 frame restarts every tick and is never cleared (results 3, units.c:10525 only clears 2 and 4)");
    n = shown_until_cleared(4, 0, ANIM_UNIT_MOVE_FRONT, 40, shown);
    CHECK(n == -1, "overlay while moving forward is never cleared");
    int frame = 0, r, seq[12], i;
    for (i = 0; i < 12; i++) {   /* moving forward: 0 1 2 3 (kept at the last frame) then re-picked at frame 0 */
        r = anim_overlay_tick(4, 0, ANIM_UNIT_MOVE_FRONT, &frame);
        seq[i] = r == ANIM_OVERLAY_REPICK ? 100 + frame : frame;
    }
    CHECK(seq[0] == 1 && seq[1] == 2 && seq[2] == 3 && seq[3] == 100 && seq[4] == 1 && seq[7] == 100 && seq[11] == 100, "overlay loops while moving front: 1 2 3 repick 1 2 3 repick");
    frame = 0;
    for (i = 0; i < 3; i++) r = anim_overlay_tick(4, 0, ANIM_UNIT_TURN_RIGHT, &frame);
    CHECK(r == ANIM_OVERLAY_RUNNING && frame == 3, "turn right keeps the clip on its last frame");
    CHECK(anim_overlay_tick(4, 0, ANIM_UNIT_TURN_RIGHT, &frame) == ANIM_OVERLAY_REPICK && frame == 0, "turn right then restarts it");
    frame = 3;   /* the unit stops walking at the last frame: cleared on the next restart result?  no: result 3 does not clear (it re-picks) */
    CHECK(anim_overlay_tick(4, 0, ANIM_UNIT_IDLE, &frame) == ANIM_OVERLAY_REPICK && frame == 0, "past the end after a looping state: re-picked once, then it plays out");
    n = 0;
    frame = 0;
    while (anim_overlay_tick(4, 0, ANIM_UNIT_IDLE, &frame) != ANIM_OVERLAY_CLEARED && n++ < 20) {}
    CHECK(n == 2, "and clears 3 ticks after the restart (%d)", n);
    n = shown_until_cleared(10, 4, ANIM_UNIT_IDLE, 40, shown);
    CHECK(n == 10 && shown[9] == 9, "a clip with a loop frame reaches its end (LOOPED, result 4) and is cleared when the unit does not loop it (%d)", n);
    frame = 9;
    CHECK(anim_step(10, 4, &frame) == ANIM_STEP_LOOPED && frame == 4, "loop frame");
    frame = 8;
    CHECK(anim_step(10, 4, &frame) == ANIM_STEP_RUNNING && frame == 9, "no will-restart on a clip with a loop frame");
    frame = 8;
    CHECK(anim_step(10, 0, &frame) == ANIM_STEP_WILL_RESTART && frame == 9, "will restart on frame_count - 1");
    frame = 9;
    CHECK(anim_step(10, 0, &frame) == ANIM_STEP_RESTARTED && frame == 0, "restarted past the end");
    frame = 9;
    CHECK(anim_step(10, 99, &frame) == ANIM_STEP_LOOPED && frame == 9, "a loop frame past the end is clamped to the last frame (MIN(loop, count - 1))");
    frame = 5;
    CHECK(anim_step(0, 0, &frame) == ANIM_STEP_RESTARTED && frame == 0 && anim_overlay_tick(0, 0, ANIM_UNIT_IDLE, &frame) == ANIM_OVERLAY_CLEARED, "a clip without frames");

    /* soft ping overlay (units.c:10347-10357): same counter, result 2 only, no state gate, no loop exemption */
    frame = 0;
    for (n = 0; n < 40 && anim_soft_ping_tick(10, 0, &frame) != ANIM_OVERLAY_CLEARED; n++) {}
    CHECK(n == 8 && frame == 9, "soft ping of 10 frames: shown 0 .. 8, cleared when the counter hits 9 (tick %d, frame %d)", n + 1, frame);
    frame = 0;
    r = ANIM_OVERLAY_RUNNING;
    for (n = 0; n < 6 && r != ANIM_OVERLAY_CLEARED; n++) r = anim_soft_ping_tick(4, 0, &frame);
    CHECK(r == ANIM_OVERLAY_CLEARED && n == 3, "soft ping of 4 frames: 3 ticks");
    frame = 9;
    CHECK(anim_soft_ping_tick(10, 4, &frame) == ANIM_OVERLAY_RUNNING && frame == 4, "soft ping with a loop frame loops (only result 2 clears it)");
    frame = 0;
    CHECK(anim_soft_ping_tick(1, 0, &frame) == ANIM_OVERLAY_REPICK && frame == 0 && anim_soft_ping_tick(0, 0, &frame) == ANIM_OVERLAY_CLEARED, "soft ping of one frame restarts; none clears");
}

/* The anim_orient_overlay apply is overlay_animation_apply (model_animations.c:1101-1195): rotation = overlay * base, translation added,
 * a node the clip does not animate untouched, a non-overlay clip or a frame outside the clip ignored.  Decoded here straight from the DCN2
 * bytes, the Hamilton product in plain floats. */
static void qmul(const float a[4], const float b[4], float out[4]) {   /* xyzw */
    out[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    out[0] = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    out[1] = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    out[2] = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
}

static int overlay_apply_matches(const anim_set_t *set, int clip, int frame, const anim_orient_t base[], const char *what) {
    anim_orient_t got[ANIM_MAX_NODES], want[ANIM_MAX_NODES];
    memcpy(got, base, sizeof(*base) * set->node_count);
    memcpy(want, base, sizeof(*base) * set->node_count);
    anim_orient_overlay(set, clip, frame, 1.0f, got);
    const uint8_t *e = set->table + 48 * clip, *d;
    uint32_t off;
    uint16_t frames;
    memcpy(&off, e + 40, 4);
    memcpy(&frames, e + 32, 2);
    int nn = set->node_count, stride = 0, changed = 0, bad = 0;
    const uint8_t *flags = set->blob + off;
    for (int k = 0; k < nn; k++) stride += (flags[k] & 1 ? 8 : 0) + (flags[k] & 2 ? 12 : 0);
    d = flags + ((nn + 3) & ~3) + nn * 20 + (size_t)frame * stride;
    for (int k = 0; k < nn; k++) {
        if (flags[k] & 1) {
            int16_t q16[4];
            memcpy(q16, d, 8);
            d += 8;
            float q[4] = { q16[0] / 32767.0f, q16[1] / 32767.0f, q16[2] / 32767.0f, q16[3] / 32767.0f };
            qmul(q, base[k].rot, want[k].rot);
            changed++;
        }
        if (flags[k] & 2) {
            float t[3];
            memcpy(t, d, 12);
            d += 12;
            for (int a = 0; a < 3; a++) want[k].pos[a] += t[a];
            changed++;
        }
    }
    for (int k = 0; k < nn; k++) {
        float dot = 0.0f, dp = 0.0f;
        for (int a = 0; a < 4; a++) dot += got[k].rot[a] * want[k].rot[a];
        for (int a = 0; a < 3; a++) dp += fabsf(got[k].pos[a] - want[k].pos[a]);
        float wn = 0.0f;
        for (int a = 0; a < 4; a++) wn += want[k].rot[a] * want[k].rot[a];
        /* the rotation is the same up to sign (a quaternion and its negative are one rotation) and to the unit-length tolerance of the int16 data */
        if (fabsf(fabsf(dot) / (sqrtf(wn) > 0 ? sqrtf(wn) : 1.0f) - 1.0f) > 1e-3f || dp > 1e-5f) bad++;
    }
    CHECK(bad == 0 && changed > 0 && frame < frames, "%s: overlay apply at full weight differs from rotation = overlay * base on %d node(s) (%d animated parts)", what, bad, changed);
    return bad == 0;
}

static void fire_real(void) {
    anim_set_t marine, elite, grunt, cyborg;
    CHECK(real_set(239, &marine) && real_set(2438, &elite) && real_set(2664, &grunt) && real_set(1393, &cyborg), "fire graphs present");
    uint32_t size[4];
    const uint8_t *fm = pak_find(anims_pak, ANIM_FIRE_KEY | 239, &size[0]), *fe = pak_find(anims_pak, ANIM_FIRE_KEY | 2438, &size[1]),
                  *fg = pak_find(anims_pak, ANIM_FIRE_KEY | 2664, &size[2]), *fc = pak_find(anims_pak, ANIM_FIRE_KEY | 1393, &size[3]);
    CHECK(fm && fe && fg && fc, "DCFA of marine, elite, grunt and cyborg");
    CHECK(!pak_find(anims_pak, ANIM_FIRE_KEY | 413, &size[0]) && !pak_find(anims_pak, ANIM_FIRE_KEY | 399, &size[0]), "a graph without a fire overlay has no DCFA (captain, cortana)");
    if (!fm || !fe || !fg || !fc) return;
    int16_t c[6];
    /* the clips of the gap-trace dump (gap_traces.txt section 1), and the clips are named after what they are */
    CHECK(anim_fire_find(fm, size[0], "ar", 2, c) == 0 && c[0] == 139 && c[1] == 140 && c[2] == -1 && c[3] == -1 && c[4] == -1 && c[5] == -1, "marine ar fire-1 139, fire-2 140");
    CHECK(c[0] == anim_find(&marine, "stand rifle ar fire-1") && c[1] == anim_find(&marine, "stand rifle ar fire-2") &&
          anim_frame_count(&marine, c[0]) == 4 && anim_frame_count(&marine, c[1]) == 15 && anim_is_overlay(&marine, c[0]) && anim_is_overlay(&marine, c[1]), "marine ar clips: 4 and 15 frames, overlays");
    CHECK(anim_fire_find(fm, size[0], "sg", 2, c) == 0 && c[0] == 158 && c[0] == anim_find(&marine, "stand rifle sg fire-1") && anim_frame_count(&marine, 158) == 14, "marine sg 158");
    CHECK(anim_fire_find(fm, size[0], "hp", 2, c) == 0 && c[0] == 124 && c[0] == anim_find(&marine, "stand pistol hp fire-1") && anim_frame_count(&marine, 124) == 12, "marine hp 124");
    CHECK(anim_fire_find(fm, size[0], "ne", 2, c) == 0 && c[0] == 139, "marine needler shares the ar fire-1 clip");
    CHECK(anim_fire_find(fm, size[0], "", 0, c) == 0 && c[0] == -1 && anim_fire_find(fm, size[0], "sr", 2, c) == 0 && c[0] == -1, "marine unarmed and sniper have no fire clip");
    CHECK(anim_fire_find(fm, size[0], "AR", 2, c) == 0 && c[0] == 139 && anim_fire_find(fm, size[0], "zz", 2, c) == -1, "marine labels: case-insensitive, unknown refused");
    int16_t pr = -1, pp = -1, ne = -1;
    CHECK(anim_fire_find(fe, size[1], "pr", 2, c) == 0 && c[0] == 100 && anim_fire_find(fe, size[1], "pp", 2, c) == 0 && c[0] == 100 &&
          anim_fire_find(fe, size[1], "ne", 2, c) == 0 && c[0] == 100 && anim_frame_count(&elite, 100) == 6 && anim_is_overlay(&elite, 100), "elite pistol 100 (6 frames)");
    CHECK(anim_fire_find(fe, size[1], "pb", 2, c) == 0 && c[0] == -1 && anim_fire_find(fe, size[1], "fb", 2, c) == 0 && c[0] == -1 &&
          anim_fire_find(fe, size[1], "hp", 2, c) == 0 && c[0] == -1, "elite rifle, sword and hp have none");
    CHECK(anim_fire_find(fg, size[2], "pr", 2, c) == 0 && (pr = c[0]) == 82 && anim_fire_find(fg, size[2], "pp", 2, c) == 0 && (pp = c[0]) == 80 &&
          anim_fire_find(fg, size[2], "ne", 2, c) == 0 && (ne = c[0]) == 79, "grunt pr 82, pp 80, ne 79");
    CHECK(anim_frame_count(&grunt, pr) == 9 && anim_frame_count(&grunt, pp) == 9 && anim_frame_count(&grunt, ne) == 8 && anim_is_overlay(&grunt, pr) &&
          pr == anim_find(&grunt, "stand pistol pr fire-1") && ne == anim_find(&grunt, "stand pistol ne fire-1"), "grunt fire frames 9 9 8");
    CHECK(anim_fire_find(fc, size[3], "ar", 2, c) == 0 && c[0] == 163 && c[1] == 164 && anim_frame_count(&cyborg, 163) == 4, "cyborg ar 163 / 164");
    CHECK(anim_fire_find(fc, size[3], "hp", 2, c) == 0 && c[0] == 143 && anim_frame_count(&cyborg, 143) == 9 && anim_fire_find(fc, size[3], "rl", 2, c) == 0 && c[0] == 133 &&
          anim_frame_count(&cyborg, 133) == 25, "cyborg hp 143 (9), rl 133 (25)");
    CHECK(anim_fire_find(fc, size[3], "sg", 2, c) == 0 && c[0] == 178 && c[4] == 177 && c[0] == anim_find(&cyborg, "stand rifle sg fire-1") &&
          anim_fire_clip(c, ANIM_OVERLAY_PRIMARY_CHAMBER) == anim_find(&cyborg, "stand rifle sg chamber-1") && anim_frame_count(&cyborg, 177) == 12,
          "cyborg shotgun: fire-1 178, chamber-1 177 (slot 2 is the primary chamber overlay)");
    /* a lone chain picks its only clip at any r, and the walk agrees with the damage blob's own copy of weight and next */
    anim_damage_t dm;
    CHECK(real_damage(239, &marine, &dm) == 0, "marine DCDA");
    for (int k = 0; k < 4; k++) {
        static const int16_t heads[4] = { 139, 140, 158, 124 };
        int p = anim_fire_pick(fm, size[0], heads[k], 0.7f);
        CHECK(p == heads[k] && anim_fire_pick(fm, size[0], heads[k], 1.0f) == heads[k] && anim_damage_pick(&dm, heads[k], 0.7f) == p && anim_damage_weight(&dm, heads[k]) == 1.0f &&
              anim_damage_next(&dm, heads[k]) == -1, "marine fire clip %d: a lone clip of weight 1, equal to the DCDA walk", heads[k]);
    }

    /* the timing of the real clips: marine ar fire-1 (4 frames) shows 0 1 2; fire-2 (15) 0 .. 13; elite 100 (6) 0 .. 4 */
    int shown[64];
    CHECK(shown_until_cleared(anim_frame_count(&marine, 139), anim_loop_frame(&marine, 139), ANIM_UNIT_IDLE, 40, shown) == 3, "marine ar fire-1: 3 frames shown");
    CHECK(shown_until_cleared(anim_frame_count(&marine, 140), anim_loop_frame(&marine, 140), ANIM_UNIT_IDLE, 40, shown) == 14, "marine ar fire-2: 14 frames shown");
    CHECK(shown_until_cleared(anim_frame_count(&elite, 100), anim_loop_frame(&elite, 100), ANIM_UNIT_MOVE_LEFT, 40, shown) == 5, "elite pistol: 5 frames shown");
    CHECK(anim_loop_frame(&marine, 139) == 0 && anim_loop_frame(&marine, 140) == 0 && anim_loop_frame(&elite, 100) == 0 && anim_loop_frame(&cyborg, 133) == 0, "fire clips have no loop frame");

    /* soft ping overlay apply and end: marine s-ping front gut%0 (107, 10 frames, chain 107 -> 108) at full weight on the marine idle pose */
    anim_orient_t base[ANIM_MAX_NODES];
    int idle = anim_find(&marine, "stand rifle idle"), s0 = anim_find(&marine, "s-ping front gut%0");
    CHECK(idle >= 0 && s0 == 107 && anim_is_overlay(&marine, s0) && anim_is_overlay(&marine, 108) && anim_frame_count(&marine, 107) == 10 && anim_loop_frame(&marine, 107) == 0,
          "marine s-ping is an overlay of 10 frames without a loop frame");
    anim_orient_base(&marine, idle, 0.0f, base);
    for (int f = 0; f < 10; f++) overlay_apply_matches(&marine, s0, f, base, "marine s-ping 107");
    overlay_apply_matches(&marine, 108, 5, base, "marine s-ping 108");
    overlay_apply_matches(&marine, 139, 1, base, "marine ar fire-1 frame 1");
    overlay_apply_matches(&marine, 140, 14, base, "marine ar fire-2 last frame");
    anim_orient_t o[ANIM_MAX_NODES];
    memcpy(o, base, sizeof(base));
    anim_orient_overlay(&marine, s0, 10, 1.0f, o);       /* frame_index < frame_count is checked by overlay_animation_apply */
    anim_orient_overlay(&marine, s0, -1, 1.0f, o);
    anim_orient_overlay(&marine, idle, 0, 1.0f, o);      /* type == overlay is checked too */
    CHECK(memcmp(o, base, sizeof(base)) == 0, "a frame outside the clip or a non-overlay clip changes nothing");
    CHECK(anim_find_idle(&elite) >= 0 && anim_find_idle(&cyborg) >= 0, "idle clips for the overlay base pose");
    anim_orient_base(&elite, anim_find_idle(&elite), 0.0f, base);
    overlay_apply_matches(&elite, 100, 3, base, "elite pistol fire-1");
    anim_orient_base(&cyborg, anim_find_idle(&cyborg), 0.0f, base);
    overlay_apply_matches(&cyborg, 143, 4, base, "cyborg hp fire-1");
    CHECK(shown_until_cleared(anim_frame_count(&marine, 107), 0, ANIM_UNIT_IDLE, 40, shown) == 9, "full s-ping shows 9 of its 10 frames (see soft_ping below)");
    int frame = 0, ticks = 0;
    while (anim_soft_ping_tick(anim_frame_count(&marine, 107), anim_loop_frame(&marine, 107), &frame) != ANIM_OVERLAY_CLEARED && ticks++ < 40) {}
    CHECK(ticks + 1 == 9 && frame == 9, "marine soft ping 107 is cleared on tick 9 (the counter hits frame 9), after showing frames 0 .. 8");
}

/* F-PARITY-EVADE: the dive clip names are units.c:8578-8594's six slots in gameplay.h GP_DIVE_* order, found from the weapon class' idle; the clip is frame_count - 1 ticks, its pose is the frame whose motion just ran. */
static void synthetic_dive(void) {
    CHECK(strcmp(anim_dive_action(0), "dive-front") == 0 && strcmp(anim_dive_action(1), "dive-back") == 0 && strcmp(anim_dive_action(2), "dive-left") == 0 &&
          strcmp(anim_dive_action(3), "dive-right") == 0 && strcmp(anim_dive_action(4), "evade-left") == 0 && strcmp(anim_dive_action(5), "evade-right") == 0 && !anim_dive_action(6),
          "the dive clip names, in GP_DIVE order");
    CHECK(anim_dive_ticks(2) == 0 && anim_dive_ticks(3) == 2 && anim_dive_ticks(40) == 39, "a dive is frame_count - 1 ticks; a clip under 3 frames is none");
    CHECK(anim_dive_pose_frame(0, 40) == 0 && anim_dive_pose_frame(1, 40) == 0 && anim_dive_pose_frame(2, 40) == 1 && anim_dive_pose_frame(39, 40) == 38 && anim_dive_pose_frame(60, 40) == 38 &&
          anim_dive_pose_frame(5, 1) == 0, "the pose is the frame whose motion just ran, held at frame_count - 2");
}

int main(int argc, char **argv) {
    size_t mn, an;
    synthetic_device();
    synthetic_rider();
    synthetic_mouth();
    synthetic_damage();
    synthetic_hold();
    synthetic_fire();
    synthetic_melee();
    synthetic_dive();
    models_pak = slurp(argc > 1 ? argv[1] : "assets_build/a10/models.pak", &mn);
    anims_pak = slurp(argc > 2 ? argv[2] : "assets_build/a10/anims.pak", &an);
    if (anims_pak) {
        damage_real();
        puts("real assets: damage checked");
        fire_real();
        puts("real assets: fire checked");
    }
    if (!models_pak || !anims_pak) {
        printf(failures ? "FAILED (%d)\n" : "ok (no built assets: synthetic checks only)\n", failures);
        return failures != 0;
    }

    /* the marine (model 420) over its graph, 'alert rifle move-front%0' frame 8: the same numbers preview_anim.py gives */
    loaded_t marine;
    CHECK(load(&marine, 420, 420) == 0, "marine load");
    int idx = anim_find(&marine.set, "alert rifle move-front%0");
    CHECK(idx >= 0, "marine animation");
    int alert_idle = anim_find(&marine.set, "alert rifle idle%0");
    CHECK(anim_find_related(&marine.set, alert_idle, "move-front") == idx,
          "marine movement must keep the alert rifle family");
    int stand_idle = anim_find(&marine.set, "stand rifle idle");
    CHECK(anim_find_related(&marine.set, stand_idle, "ar fire-1") ==
          anim_find(&marine.set, "stand rifle ar fire-1"), "marine rifle fire type");
    CHECK(anim_find_related(&marine.set, stand_idle, "fire-1") == -1,
          "ambiguous weapon fire must not choose another weapon type");
    anim_orient_t o[ANIM_MAX_NODES];
    anim_mat_t world[ANIM_MAX_NODES], skin[ANIM_MAX_NODES], root;
    anim_mat_identity(&root);
    anim_orient_base(&marine.set, idx, 8.0f, o);
    anim_world(&marine.set, o, &root, world);
    rig_skin(&marine.rig, world, skin);
    float lo[3], hi[3];
    static const float mlo[3] = { -0.098f, -0.152f, 0.003f }, mhi[3] = { 0.182f, 0.146f, 0.640f };
    skinned_bounds(&marine, skin, lo, hi);
    check_bounds("marine", lo, hi, mlo, mhi);

    /* the first-person pistol (model 2144) and hands (3115) over the pistol's graph: 'first-person idle' frame 0 */
    loaded_t gun, hands;
    CHECK(load(&gun, 2144, 2144) == 0, "gun load");
    CHECK(load(&hands, 3115, 0x40000000u | 2144) == 0, "hands load");
    int idle = anim_slot(&gun.set, ANIM_SLOT_IDLE);
    CHECK(idle >= 0 && idle == anim_find(&gun.set, "first-person idle"), "idle slot");
    anim_orient_base(&gun.set, idle, 0.0f, o);
    anim_world(&gun.set, o, &root, world);
    static const float glo[3] = { 0.115f, -0.027f, -0.121f }, ghi[3] = { 0.203f, -0.009f, -0.030f };
    static const float hlo[3] = { -0.066f, -0.147f, -0.156f }, hhi[3] = { 0.195f, 0.106f, -0.052f };
    rig_skin(&gun.rig, world, skin);
    skinned_bounds(&gun, skin, lo, hi);
    check_bounds("gun", lo, hi, glo, ghi);
    rig_skin(&hands.rig, world, skin);
    skinned_bounds(&hands, skin, lo, hi);
    check_bounds("hands", lo, hi, hlo, hhi);

    /* the state machine: ready -> idle on its own, a shot and a reload both return to idle, the push back springs back */
    fp_weapon_t *fp = malloc(sizeof(*fp));
    fp_init(fp, &gun.set);
    fp_message(fp, FP_MSG_READY);
    CHECK(fp->state == FP_STATE_READY, "ready state");
    for (int i = 0; i < 90; i++) fp_update(fp, 1.0f / 30.0f, 0, 0, 0, 0, 0);
    CHECK(fp->state == FP_STATE_IDLE, "ready did not hand over to idle (state %d)", fp->state);
    fp_message(fp, FP_MSG_FIRE);
    CHECK(fp->state == FP_STATE_FIRE && fp->push_back_v > 0, "fire");
    float peak = 0;
    for (int i = 0; i < 60; i++) {
        fp_update(fp, 1.0f / 30.0f, 0, 0, 0, 0, 0);
        if (fp->push_back > peak) peak = fp->push_back;
    }
    CHECK(fp->state == FP_STATE_IDLE && peak > 0.05f && fp->push_back == 0.0f, "fire did not settle (state %d, peak %.2f, push back %.2f)", fp->state, peak, fp->push_back);
    fp_message(fp, FP_MSG_RELOAD_FULL);
    CHECK(fp->state == FP_STATE_RELOAD_FULL, "reload");
    for (int i = 0; i < 100; i++) fp_update(fp, 1.0f / 30.0f, 0, 0, 0, 0, 0);
    CHECK(fp->state == FP_STATE_IDLE, "reload did not return to idle");
    for (int i = 0; i < 30; i++) fp_update(fp, 1.0f / 30.0f, 1.0f, 0, 0, 0, 0);   /* walking forward */
    CHECK(fp->moving_anim >= 0 && fp->position[0] > 0.5f, "moving overlay / position spring (%.2f)", fp->position[0]);
    anim_mat_t fw[ANIM_MAX_NODES];
    fp_build(fp, 8, &root, fw);
    rig_skin(&gun.rig, fw, skin);
    skinned_bounds(&gun, skin, lo, hi);
    CHECK(hi[0] > 0.1f && hi[0] < 0.4f && lo[2] > -0.3f && hi[2] < 0.1f, "the swaying gun left the view: x max %.3f, z %.3f..%.3f", hi[0], lo[2], hi[2]);
    free(fp);

    printf(failures ? "FAILED (%d)\n" : "ok\n", failures);
    return failures != 0;
}

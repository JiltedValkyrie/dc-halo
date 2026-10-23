/* Host test of where every gallery.pak entry stands when the viewer opens it (user 2026-10-22: "Keyes Flood is not showing up in the right spot"): for each
 * row, its default clip (gallery_default_clip, the way level.c picks it), the skeleton at frame 0 of that clip through gallery_orient_anchored against the
 * bind pose, and the default camera (gallery_cam_reset) over the vertex box: the posed skeleton must stay within 0.6 of the model's size of the bind
 * one, and every corner of the box must be inside the viewport. argv[1]: a gallery.pak (build_gallery.py). Prints the table. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "anim.h"
#include "gallery.h"
#include "gallery_anim.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while (0)

static void node_box(const anim_mat_t *w, int n, float lo[3], float hi[3]) {
    for (int k = 0; k < 3; k++) { lo[k] = 1e20f; hi[k] = -1e20f; }
    for (int i = 0; i < n; i++)
        for (int k = 0; k < 3; k++) { const float v = w[i].elem[9 + k]; if (v < lo[k]) lo[k] = v; if (v > hi[k]) hi[k] = v; }
}

static int inside_viewport(const float lo[3], const float hi[3]) {
    gallery_cam_t cam;
    gallery_cam_reset(&cam, lo, hi);
    const shz_vec3_t eye = gallery_eye(&cam), fwd = gallery_forward(&cam), right = gallery_right(&cam), up = shz_vec3_cross(right, fwd);
    const float ht = gallery_half_tan_v(&cam), wt = ht * (4.0f / 3.0f);
    for (int i = 0; i < 8; i++) {
        const shz_vec3_t d = shz_vec3_sub(shz_vec3_init(i & 1 ? hi[0] : lo[0], i & 2 ? hi[1] : lo[1], i & 4 ? hi[2] : lo[2]), eye);
        const float z = shz_vec3_dot(d, fwd);
        if (z <= 0.0f) return 0;
        if (fabsf(shz_vec3_dot(d, right)) > wt * z * 1.001f || fabsf(shz_vec3_dot(d, up)) > ht * z * 1.001f) return 0;
    }
    return 1;
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("gallery_frame_test: no pak\n"); return 0; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { printf("gallery_frame_test: no pak\n"); return 0; }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc((size_t)n);
    if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) return 2;
    fclose(f);
    uint32_t rows;
    memcpy(&rows, d + 8, 4);
    int animated = 0;
    for (uint32_t r = 0; r < rows; r++) {
        const uint8_t *row = d + 64 + r * 64;
        uint16_t cat, flags;
        uint32_t model_tag, model_off, anim_off, anim_count;
        memcpy(&cat, row, 2); memcpy(&flags, row + 2, 2);
        memcpy(&model_tag, row + 4, 4); memcpy(&model_off, row + 8, 4); memcpy(&anim_off, row + 24, 4); memcpy(&anim_count, row + 28, 4);
        if (flags & 4) continue;   /* hidden */
        const uint8_t *blob = d + model_off;
        uint16_t h[8];
        uint32_t off[9], vcount;
        memcpy(h, blob + 4, 16); memcpy(off, blob + 36, 36); memcpy(&vcount, blob + 20, 4);
        float lo[3] = { 1e20f, 1e20f, 1e20f }, hi[3] = { -1e20f, -1e20f, -1e20f }, radius = 0.1f;
        for (uint32_t i = 0; i < vcount; i++) {
            float v[3];
            memcpy(v, blob + off[7] + i * 24, 12);
            const float r2 = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (r2 > radius) radius = r2;
            for (int k = 0; k < 3; k++) { if (v[k] < lo[k]) lo[k] = v[k]; if (v[k] > hi[k]) hi[k] = v[k]; }
        }
        const float size = fmaxf(hi[0] - lo[0], fmaxf(hi[1] - lo[1], hi[2] - lo[2]));
        /* the viewer centres the box on the origin, so the default camera frames it whatever its offset; the box is what the camera is built over */
        float clo[3], chi[3];
        for (int k = 0; k < 3; k++) { clo[k] = -0.5f * (hi[k] - lo[k]); chi[k] = 0.5f * (hi[k] - lo[k]); }
        CHECK(inside_viewport(clo, chi), "entry %u: the default camera does not frame its box", cat);
        char text[200] = "no animations";
        if (anim_count) {
            const uint8_t *rig = NULL, *graph = NULL;
            uint32_t graph_size = 0, antr = 0;
            for (uint32_t i = 0; i < anim_count; i++) {
                uint32_t key, o, s;
                memcpy(&key, d + anim_off + 8 + i * 12, 4); memcpy(&o, d + anim_off + 12 + i * 12, 4); memcpy(&s, d + anim_off + 16 + i * 12, 4);
                if (key == model_tag) { rig = d + o; memcpy(&antr, rig + 4, 4); }
            }
            for (uint32_t i = 0; rig && i < anim_count; i++) {
                uint32_t key, o, s;
                memcpy(&key, d + anim_off + 8 + i * 12, 4); memcpy(&o, d + anim_off + 12 + i * 12, 4); memcpy(&s, d + anim_off + 16 + i * 12, 4);
                if (key == (0x80000000u | antr)) { graph = d + o; graph_size = s; }
            }
            anim_set_t set;
            rig_t rg;
            uint16_t cnt = 0, list[2048];
            if (rig) memcpy(&cnt, rig + 8, 2);
            if (graph && !anim_set_init(&set, graph, graph_size) && cnt == h[0] && !rig_init(&rg, blob + off[0], h[0], rig + 12)) {
                const int clips = gallery_clip_list(&set, list);
                const int pos = gallery_default_clip(&set, list, clips, anim_find_idle(&set));
                if (pos) {
                    const int clip = list[pos - 1], nodes = h[0];
                    anim_mat_t bind[ANIM_MAX_NODES], world[ANIM_MAX_NODES], root;
                    for (int i = 0; i < nodes; i++) {
                        const uint8_t *nd = blob + off[0] + 44 * i;
                        int16_t parent; float t[3], q[4]; anim_mat_t local;
                        memcpy(&parent, nd, 2); memcpy(t, nd + 8, 12); memcpy(q, nd + 20, 16);
                        anim_mat_from(q, t, &local);
                        if (parent >= 0 && parent < i) anim_mat_mul(&bind[parent], &local, &bind[i]); else bind[i] = local;
                    }
                    anim_orient_t o[ANIM_MAX_NODES];
                    anim_mat_identity(&root);
                    float bind_root[3];
                    memcpy(bind_root, blob + off[0] + 8, 12);
                    gallery_orient_anchored(&set, clip, 0.0f, o, bind_root, 2.0f * radius);
                    anim_world(&set, o, &root, world);
                    float bl[3], bh[3], pl[3], ph[3];
                    node_box(bind, nodes, bl, bh);
                    node_box(world, nodes, pl, ph);
                    float shift[3];
                    for (int k = 0; k < 3; k++) shift[k] = 0.5f * ((pl[k] + ph[k]) - (bl[k] + bh[k]));
                    snprintf(text, sizeof(text), "'%s' shift (%.3f %.3f %.3f) of %.3f", gallery_clip_name(&set, clip), (double)shift[0], (double)shift[1], (double)shift[2], (double)size);
                    for (int k = 0; k < 3; k++)
                        CHECK(fabsf(shift[k]) <= 0.6f * size, "entry %u: the posed skeleton is %.3f off the bind pose on axis %d (model %.3f)", cat, (double)shift[k], k, (double)size);
                    animated++;
                } else snprintf(text, sizeof(text), "no fitting clip: the bind pose");
            }
        }
        printf("entry %2u: box centre (%.3f %.3f %.3f) size %.3f; %s\n", cat, (double)(0.5f * (lo[0] + hi[0])), (double)(0.5f * (lo[1] + hi[1])), (double)(0.5f * (lo[2] + hi[2])), (double)size, text);
    }
    printf("gallery_frame: %u rows, %d posed by a default clip\n", rows, animated);
    if (failures) { printf("gallery_frame_test: %d failures\n", failures); return 1; }
    printf("gallery_frame_test: ok\n");
    return 0;
}

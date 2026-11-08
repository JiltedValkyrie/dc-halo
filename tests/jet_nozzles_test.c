/* Host harness for jet_glow_part_nozzles (src/jet_glow.c) on a real DCMD model blob (tests/test_jet_nozzles.py feeds it the baked models.pak entries).
 * The glue is level.c jet_nozzles_of's: geom 0's parts whose shader has a fade source (A or B), the thruster marker of that source ('hover thrusters' for
 * A, 'jet thrusters' for B) at bind pose (level.c model_node_bind: the default transforms down the parent chain, anim_mat_from / anim_mat_mul), then the
 * per-pod nozzles. Usage: jet_nozzles_test <blob> <shader>:<fade>[,<shader>:<fade>...]
 * Prints one "part <p> fade <f> ret <n>" line a fade part, then one "nozzle <node> <fade> ox oy oz ax ay az length radius box" line a nozzle
 * (box = the longest side of that pod's vertex box). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "anim.h"
#include "jet_glow.h"

static uint8_t *blob;
static uint16_t nodes, markers, geoms;
static uint32_t off[9];

static void node_bind(unsigned node, anim_mat_t *out) {
    unsigned chain[ANIM_MAX_NODES], n = 0;
    for (int k = (int)node; k >= 0 && n < ANIM_MAX_NODES && k < nodes; ) {
        chain[n++] = (unsigned)k;
        int16_t parent;
        memcpy(&parent, blob + off[0] + 44 * k, 2);
        k = parent >= 0 && parent < k ? parent : -1;
    }
    anim_mat_identity(out);
    while (n--) {
        const uint8_t *nd = blob + off[0] + 44 * chain[n];
        float q[4], t[3];
        anim_mat_t local, next;
        memcpy(t, nd + 8, 12); memcpy(q, nd + 20, 16);
        anim_mat_from(q, t, &local);
        anim_mat_mul(out, &local, &next);
        *out = next;
    }
}

static unsigned marks_of(const char *name, float (*out)[3], unsigned room) {
    unsigned n = 0;
    for (unsigned i = 0; i < markers && n < room; i++) {
        const uint8_t *r = blob + off[3] + i * 68;
        if (r[34] == 0xFF || strncasecmp((const char *)r, name, 32)) continue;
        int16_t nd;
        memcpy(&nd, r + 32, 2);
        if (nd < 0 || nd >= nodes) continue;
        float q[4], t[3];
        anim_mat_t bind, local, w;
        memcpy(q, r + 36, 16); memcpy(t, r + 52, 12);
        node_bind((unsigned)nd, &bind);
        anim_mat_from(q, t, &local);
        anim_mat_mul(&bind, &local, &w);
        memcpy(out[n++], &w.elem[9], 12);
    }
    return n;
}

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    blob = malloc((size_t)size);
    if (!blob || fread(blob, 1, (size_t)size, f) != (size_t)size) return 2;
    fclose(f);
    memcpy(&nodes, blob + 4, 2); memcpy(&markers, blob + 6, 2); memcpy(&geoms, blob + 14, 2);
    memcpy(off, blob + 36, sizeof off);
    int fade_of[256];
    for (int i = 0; i < 256; i++) fade_of[i] = 0;
    for (char *tok = strtok(argv[2], ","); tok; tok = strtok(NULL, ",")) {
        int sh, fs;
        if (sscanf(tok, "%d:%d", &sh, &fs) == 2 && sh >= 0 && sh < 256) fade_of[sh] = fs;
    }
    uint16_t first, count;
    memcpy(&first, blob + off[5], 2); memcpy(&count, blob + off[5] + 2, 2);   /* geom 0 */
    for (unsigned p = first; p < (unsigned)first + count; p++) {
        const uint8_t *part = blob + off[6] + p * 40;
        int16_t shader;
        uint32_t fv, vc;
        memcpy(&shader, part, 2); memcpy(&fv, part + 4, 4); memcpy(&vc, part + 8, 4);
        if (shader < 0 || shader >= 256 || !fade_of[shader]) continue;
        const int fs = fade_of[shader];
        float marks[16][3];
        const unsigned mn = fs == 1 ? marks_of("hover thrusters", marks, 16) : fs == 2 ? marks_of("jet thrusters", marks, 16) : 0;
        jet_nozzle_t nz[8];
        const int ret = jet_glow_part_nozzles(blob + off[7] + fv * 24, vc, marks, mn, (uint8_t)fs, nz, 8);
        printf("part %u fade %d ret %d\n", p, fs, ret);
        for (int k = 0; k < ret; k++) {
            float lo[3] = { 1e20f, 1e20f, 1e20f }, hi[3] = { -1e20f, -1e20f, -1e20f };
            for (uint32_t i = 0; i < vc; i++) {
                const uint8_t *v = blob + off[7] + (fv + i) * 24;
                if (v[20] != nz[k].node) continue;
                float q[3];
                memcpy(q, v, 12);
                for (int c = 0; c < 3; c++) { if (q[c] < lo[c]) lo[c] = q[c]; if (q[c] > hi[c]) hi[c] = q[c]; }
            }
            float box = 0.0f;
            for (int c = 0; c < 3; c++) if (hi[c] - lo[c] > box) box = hi[c] - lo[c];
            printf("nozzle %u %u %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f %.4f\n", nz[k].node, nz[k].fade_src, nz[k].origin[0], nz[k].origin[1], nz[k].origin[2],
                   nz[k].axis[0], nz[k].axis[1], nz[k].axis[2], nz[k].length, nz[k].radius, box);
        }
    }
    free(blob);
    return 0;
}

/* The Halo 2 Chief's gallery entry through the runtime's own animation path (tests/test_h2_chief.py writes the files):
 *   h2_chief_test model.dcmd graph.dcn2 rig.dcar out.bin
 * For every base clip the viewer lists (gallery_clip_list), in order: anim_orient_base at frame 0 -> anim_world from the identity root -> rig_init /
 * rig_skin, then every DCMD vertex blended by its two bones (n0's share w / 32767). Writes the clip count, the clip names (32 B each) and the skinned
 * positions (float x3 per vertex per clip) to out.bin; the Python side compares them with the poses it was built from. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "anim.h"
#include "gallery_anim.h"

static uint8_t *slurp(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open %s\n", path); exit(2); }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc((size_t)n);
    if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) { fprintf(stderr, "cannot read %s\n", path); exit(2); }
    fclose(f);
    *size = (size_t)n;
    return b;
}

static void apply(const anim_mat_t *m, const float p[3], float out[3]) {
    const float *e = m->elem;   /* column major: x, y, z axes, then the position */
    for (int k = 0; k < 3; k++)
        out[k] = e[k] * p[0] + e[3 + k] * p[1] + e[6 + k] * p[2] + e[9 + k];
}

int main(int argc, char **argv) {
    if (argc != 5) { fprintf(stderr, "usage: h2_chief_test model graph rig out\n"); return 2; }
    size_t msize, gsize, rsize;
    uint8_t *model = slurp(argv[1], &msize), *graph = slurp(argv[2], &gsize), *rigrow = slurp(argv[3], &rsize);
    if (msize < 96 || memcmp(model, "DCMD", 4) || memcmp(rigrow, "DCAR", 4)) { fprintf(stderr, "bad model or rig\n"); return 1; }
    uint16_t node_count, map_count;
    uint32_t vcount, offs[9];
    memcpy(&node_count, model + 4, 2);
    memcpy(&vcount, model + 20, 4);
    memcpy(offs, model + 36, sizeof(offs));
    memcpy(&map_count, rigrow + 8, 2);
    if (map_count != node_count) { fprintf(stderr, "rig maps %u nodes, model has %u\n", map_count, node_count); return 1; }
    anim_set_t set;
    if (anim_set_init(&set, graph, gsize)) { fprintf(stderr, "graph rejected\n"); return 1; }
    if (set.node_count != node_count) { fprintf(stderr, "graph has %d nodes, model %u\n", set.node_count, node_count); return 1; }
    rig_t rig;
    if (rig_init(&rig, model + offs[0], node_count, rigrow + 12)) { fprintf(stderr, "rig rejected\n"); return 1; }
    uint16_t clips[64];
    int count = gallery_clip_list(&set, clips);
    FILE *out = fopen(argv[4], "wb");
    if (!out) return 2;
    int32_t c32 = count;
    fwrite(&c32, 4, 1, out);
    for (int i = 0; i < count; i++) {
        char name[32] = {0};
        strncpy(name, gallery_clip_name(&set, clips[i]), 31);
        fwrite(name, 1, 32, out);
    }
    anim_mat_t identity, world[ANIM_MAX_NODES], skin[ANIM_MAX_NODES];
    anim_mat_identity(&identity);
    anim_orient_t o[ANIM_MAX_NODES];
    for (int i = 0; i < count; i++) {
        anim_orient_base(&set, clips[i], 0.0f, o);
        anim_world(&set, o, &identity, world);
        rig_skin(&rig, world, skin);
        for (uint32_t v = 0; v < vcount; v++) {
            const uint8_t *row = model + offs[7] + 24 * v;   /* convert_models.VOUT: p f32 x3, n i8 x3, pad, uv i16 x2, n0, n1, w u16 */
            float p[3], a[3], b[3], q[3];
            uint16_t w;
            memcpy(p, row, 12);
            memcpy(&w, row + 22, 2);
            apply(&skin[row[20]], p, a);
            apply(&skin[row[21]], p, b);
            float s = w / 32767.0f;
            for (int k = 0; k < 3; k++) q[k] = s * a[k] + (1.0f - s) * b[k];
            fwrite(q, 4, 3, out);
        }
    }
    fclose(out);
    printf("h2_chief_test: ok, %d clips, %u vertices\n", count, vcount);
    return 0;
}

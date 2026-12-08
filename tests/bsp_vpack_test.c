/* F-BSP-VPACK (#138): src/bsp_vpack.h bsp_unpack on a packed DCBS v8 file, every chunk, written out as the float vertices (n x 32 B), so
 * tests/test_bsp_vpack.py can compare them with tools/assets/pack_bsp.unpack_file byte for byte.
 *   bsp_vpack_test <packed.dcb> <out.bin>   (built by test_bsp_vpack.py: gcc -std=gnu17 -O2 -ffast-math -Wall -Wextra -Werror -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bsp_vpack.h"

typedef struct { uint16_t cluster, material; uint32_t first_index, index_count, first_vertex, vertex_count; float lo[3], hi[3]; uint32_t pad; } chunk_t;   /* level.c bsp_chunk */

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 3;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc((size_t)n);
    if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) return 4;
    fclose(f);
    uint32_t version, counts[7], offs[7], row_off, row_n, vbytes;
    memcpy(&version, d + 4, 4); memcpy(counts, d + 8, sizeof(counts)); memcpy(offs, d + 64, sizeof(offs));
    memcpy(&row_off, d + 136, 4); memcpy(&row_n, d + 140, 4); memcpy(&vbytes, d + 144, 4);
    if (memcmp(d, "DCBS", 4) || version != BSP_VPACK_VERSION || vbytes != BSP_VPACK_BYTES || row_n != counts[2]) return 5;
    const chunk_t *ch = (const chunk_t *)(d + offs[2]);
    const bsp_vpack_t *vp = (const bsp_vpack_t *)(d + offs[3]);
    const bsp_cpack_t *rows = (const bsp_cpack_t *)(d + row_off);
    bsp_vertex *out = calloc(counts[3] ? counts[3] : 1, sizeof(bsp_vertex));
    if (!out) return 6;
    for (uint32_t i = 0; i < counts[2]; i++)
        bsp_unpack(out + ch[i].first_vertex, vp + ch[i].first_vertex, ch[i].vertex_count, &rows[i], ch[i].lo);
    FILE *o = fopen(argv[2], "wb");
    if (!o || fwrite(out, sizeof(bsp_vertex), counts[3], o) != counts[3]) return 7;
    fclose(o);
    printf("bsp_vpack_test OK %u vertices\n", (unsigned)counts[3]);
    return 0;
}

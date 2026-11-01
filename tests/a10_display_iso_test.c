/* a10 command display (tag 1704) vs the a30 torpedo bridge (tag 1924): the texanim values both draws share (texanim_object / texanim_eval, objfunc.c). argv[1] the display's texanim
 * section (header, object functions, records), argv[2] the bridge's. For device positions and tick counts the display's outgoing values and its record's transform are printed as
 * raw float bits, once with nothing drawn before it and once right after the bridge was evaluated at every position (the bridge row in the same draw list): the two prints must
 * match bit for bit (no state the bridge leaves behind reaches the display). Prints "iso: ok" or the failing line, then one "D pos tick ..." line per sample for the golden. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "objfunc.h"
#include "texanim.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static uint8_t disp[8192], brid[8192];

static size_t slurp(const char *path, uint8_t *dst, size_t cap) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(dst, 1, cap, f);
    fclose(f);
    return n;
}

typedef struct { float v[4]; texanim_xf_t xf; } sample_t;

/* what level.c texanim_object + texanim_part do for a placement whose device sits at `position` (power 1), time = ticks / 30 */
static void sample(const uint8_t *blob, float position, uint32_t ticks, sample_t *out) {
    texanim_model_hdr_t h;
    memcpy(&h, blob, sizeof(h));
    objfunc_def_t defs[OBJFUNC_MAX];
    const uint32_t fns = h.fn_count > OBJFUNC_MAX ? OBJFUNC_MAX : h.fn_count;
    for (uint32_t i = 0; i < fns; i++) objfunc_def_read(blob + TEXANIM_MODEL_HEADER_BYTES + i * OBJFUNC_RECORD_BYTES, &defs[i]);
    objfunc_device_t din;
    memset(&din, 0, sizeof(din));
    din.power = 1.0f;
    din.position = position;
    din.delay_max = 1.0f;
    for (int i = 0; i < 4; i++) if (h.in_kind[i] == TEXANIM_IN_DEVICE) h.in_rest[i] = objfunc_device_input(h.in_mode[i], &din);
    texanim_object_values(&h, defs, 0, ticks, NULL, 0.0f, out->v);
    texanim_rec_t rec;
    texanim_read(blob + TEXANIM_MODEL_HEADER_BYTES + fns * OBJFUNC_RECORD_BYTES, &rec);
    texanim_eval(&rec, out->v, (float)ticks * (1.0f / 30.0f), &out->xf);
}

static void bits(const float *f, int n, char *s) {
    for (int i = 0; i < n; i++) { uint32_t u; memcpy(&u, f + i, 4); s += sprintf(s, "%08x", u); }
}

int main(int argc, char **argv) {
    if (argc < 3 || !slurp(argv[1], disp, sizeof(disp)) || !slurp(argv[2], brid, sizeof(brid))) return 2;
    static const float pos[] = { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f };
    static const uint32_t ticks[] = { 0, 1, 30, 77, 300, 1799 };
    texanim_model_hdr_t hd;
    memcpy(&hd, disp, sizeof(hd));
    CHECK(hd.in_kind[0] == TEXANIM_IN_DEVICE && hd.in_mode[0] == OBJFUNC_DEVICE_POSITION && hd.rec_count == 1);
    for (unsigned p = 0; p < sizeof(pos) / sizeof(pos[0]); p++)
        for (unsigned t = 0; t < sizeof(ticks) / sizeof(ticks[0]); t++) {
            sample_t alone, after;
            sample(disp, pos[p], ticks[t], &alone);
            for (unsigned q = 0; q < sizeof(pos) / sizeof(pos[0]); q++) { sample_t b; sample(brid, pos[q], ticks[(t + q) % 6], &b); }   /* the bridge row drawn first */
            sample(disp, pos[p], ticks[t], &after);
            char a[256], b[256];
            bits(alone.v, 4, a); bits(&alone.xf.u[0], 7, a + strlen(a));
            bits(after.v, 4, b); bits(&after.xf.u[0], 7, b + strlen(b));
            CHECK(!strcmp(a, b));
            printf("D %.2f %u %s\n", (double)pos[p], (unsigned)ticks[t], a);
        }
    printf(fails ? "iso: FAILED\n" : "iso: ok\n");
    return fails ? 1 : 0;
}

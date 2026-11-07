/* The a30 torpedo bridge deck's fade (BRIDGE.md): the texanim section the converter wrote for model 1924 (argv[1]: header, object function records, texanim
 * records) evaluated with the device input the runtime (level.c texanim_object) feeds: in_mode of each TEXANIM_IN_DEVICE input through objfunc_device_input
 * at a machine position. OpenCE: devices.c:297-298 device_export_function_values, the `bridge power` function (position, clip and normalize [0.5, 1]) and
 * rasterizer_xbox_transparent_geometry.c:2739-2747 (the fade source scales the output).
 * Prints "device gain: ok" or the failing line. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "objfunc.h"
#include "texanim.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static float gain_at(const uint8_t *blob, const texanim_model_hdr_t *h, float position) {
    objfunc_def_t defs[OBJFUNC_MAX];
    const uint32_t fns = h->fn_count > OBJFUNC_MAX ? OBJFUNC_MAX : h->fn_count;
    for (uint32_t i = 0; i < fns; i++) objfunc_def_read(blob + TEXANIM_MODEL_HEADER_BYTES + i * OBJFUNC_RECORD_BYTES, &defs[i]);
    objfunc_device_t din;
    memset(&din, 0, sizeof(din));
    din.power = 1.0f;
    din.position = position;
    texanim_model_hdr_t live = *h;
    for (int i = 0; i < 4; i++) if (live.in_kind[i] == TEXANIM_IN_DEVICE) live.in_rest[i] = objfunc_device_input(live.in_mode[i], &din);
    float out[4];
    texanim_object_values(&live, defs, 0, 0, NULL, 0.0f, out);
    texanim_rec_t rec;
    texanim_read(blob + TEXANIM_MODEL_HEADER_BYTES + fns * OBJFUNC_RECORD_BYTES, &rec);
    texanim_xf_t t;
    texanim_eval(&rec, out, 0.0f, &t);
    return t.gain;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 3;
    static uint8_t blob[8192];
    size_t n = fread(blob, 1, sizeof(blob), f);
    fclose(f);
    CHECK(n > TEXANIM_MODEL_HEADER_BYTES);
    texanim_model_hdr_t h;
    memcpy(&h, blob, sizeof(h));
    CHECK(h.in_kind[0] == TEXANIM_IN_DEVICE && h.in_mode[0] == OBJFUNC_DEVICE_POSITION);   /* a in = position */
    CHECK(h.rec_count == 1);
    CHECK(fabsf(gain_at(blob, &h, 0.0f)) < 1e-6f);
    CHECK(fabsf(gain_at(blob, &h, 0.5f)) < 1e-6f);
    CHECK(fabsf(gain_at(blob, &h, 0.75f) - 0.5f) < 1e-4f);
    CHECK(fabsf(gain_at(blob, &h, 1.0f) - 1.0f) < 1e-6f);
    /* no live device (a cutscene without cinema_devices): the rest value, so the deck stays dark as before */
    texanim_model_hdr_t rest = h;
    objfunc_def_t defs[OBJFUNC_MAX];
    for (uint32_t i = 0; i < h.fn_count && i < OBJFUNC_MAX; i++) objfunc_def_read(blob + TEXANIM_MODEL_HEADER_BYTES + i * OBJFUNC_RECORD_BYTES, &defs[i]);
    float out[4];
    texanim_object_values(&rest, defs, 0, 0, NULL, 0.0f, out);
    CHECK(fabsf(out[0]) < 1e-6f);
    printf(fails ? "device gain: FAILED\n" : "device gain: ok\n");
    return fails ? 1 : 0;
}

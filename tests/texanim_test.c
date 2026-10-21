/* Host driver for src/texanim.h (tests/test_texanim.py). argv[1]: a file of 80 byte records (tools/assets/texanim.py pack_record), argv[2]
 * optional: a DCMD-style model section (32 B header, function records, records) for the O command. Commands on stdin, one result line each:
 *   P type t                       -> objfunc_periodic(type, t)
 *   E rec t none                   -> texanim_eval(record rec, NULL values): u0 u1 u2 v0 v1 v2 gain
 *   E rec t a b c d                -> the same with the object values a..d
 *   A rec t u v                    -> texanim_apply of that transform (NULL values) to (u, v): u' v'
 *   O index ticks mouth [a b c d]  -> texanim_object_values over the model section (vehicle values when given): out0..out3
 * Built-in checks run first and print FAIL lines; the last line is "ok". */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "texanim.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static texanim_rec_t blank(void) {
    texanim_rec_t r;
    memset(&r, 0, sizeof(r));
    for (int a = 0; a < 3; a++) { r.period[a] = 1.0f; r.scale[a] = 0.0f; }
    r.map_scale[0] = r.map_scale[1] = 1.0f;
    return r;
}

static void builtin(void) {
    texanim_xf_t t;
    /* a static record: the identity */
    texanim_rec_t r = blank();
    texanim_eval(&r, NULL, 12.5f, &t);
    CHECK(fabsf(t.u[0] - 1) < 1e-6f && fabsf(t.u[1]) < 1e-6f && fabsf(t.u[2]) < 1e-6f && fabsf(t.v[0]) < 1e-6f && fabsf(t.v[1] - 1) < 1e-6f &&
          fabsf(t.v[2]) < 1e-6f && t.gain == 1.0f, "identity");
    /* map rotation 90 about (0.5, 0.5): the centre stays, (1, 0.5) goes to (0.5, 1) (shaders.c:675-693) */
    r.map_rotation = 90.0f;
    r.center[0] = r.center[1] = 0.5f;
    texanim_eval(&r, NULL, 0.0f, &t);
    float u = 0.5f, v = 0.5f;
    texanim_apply(&t, &u, &v);
    CHECK(fabsf(u - 0.5f) < 1e-3f && fabsf(v - 0.5f) < 1e-3f, "centre %f %f", u, v);
    u = 1.0f; v = 0.5f;
    texanim_apply(&t, &u, &v);
    CHECK(fabsf(u - 0.5f) < 1e-3f && fabsf(v - 1.0f) < 1e-3f, "rotate %f %f", u, v);
    /* a u slide: OpenCE's table runs 0.7 cycles per unit of (phase + t) / period (periodic_functions.c: index = t x 25.6, x = index x 28 / 1024) */
    r = blank();
    r.func[0] = OBJFUNC_WAVE_SLIDE;
    r.period[0] = 2.0f;
    r.scale[0] = 1.0f;
    texanim_eval(&r, NULL, 0.5f, &t);
    CHECK(fabsf(t.u[2] - 0.175f) < 0.006f, "slide %f", t.u[2]);
    /* period 0 reads as 1 */
    r.period[0] = 0.0f;
    texanim_eval(&r, NULL, 0.5f, &t);
    CHECK(fabsf(t.u[2] - 0.35f) < 0.006f, "period 0 %f", t.u[2]);
    /* a source: the object's value scales the axis; no render animation (NULL) reads 1 */
    r = blank();
    r.func[1] = OBJFUNC_WAVE_ONE;
    r.src[1] = 1;
    r.scale[1] = -0.06f;
    float vals[4] = { 0.5f, 0, 0, 0 };
    texanim_eval(&r, vals, 3.0f, &t);
    CHECK(fabsf(t.v[2] + 0.03f) < 1e-6f, "source %f", t.v[2]);
    texanim_eval(&r, NULL, 3.0f, &t);
    CHECK(fabsf(t.v[2] + 0.06f) < 1e-6f, "no animation %f", t.v[2]);
    /* the fade source: gain = the object's value, 1 without one */
    r.fade_src = 2;
    vals[1] = 0.25f;
    texanim_eval(&r, vals, 0.0f, &t);
    CHECK(t.gain == 0.25f, "gain %f", t.gain);
    texanim_eval(&r, NULL, 0.0f, &t);
    CHECK(t.gain == 1.0f, "gain none %f", t.gain);
    /* object values: a vehicle's state wins, else the chain over the rest inputs (function one x a in) and the mouth */
    texanim_model_hdr_t h;
    memset(&h, 0, sizeof(h));
    h.fn_count = 1;
    h.in_rest[0] = 0.75f;
    objfunc_def_t f;
    memset(&f, 0, sizeof(f));
    f.wave = OBJFUNC_WAVE_ONE; f.scale_function_by = 1; f.upper = 1.0f; f.turn_off = -1; f.inverse_period = 1.0f;
    float out[4], veh[4] = { 0.1f, 0.2f, 0.3f, 0.4f };
    texanim_object_values(&h, &f, 0, 0, NULL, 0.0f, out);
    CHECK(fabsf(out[0] - 0.75f) < 1e-6f && out[1] == 0.0f, "rest %f", out[0]);
    texanim_object_values(&h, &f, 0, 0, veh, 0.0f, out);
    CHECK(out[2] == 0.3f, "vehicle %f", out[2]);
    h.in_kind[0] = TEXANIM_IN_MOUTH;
    texanim_object_values(&h, &f, 0, 0, NULL, 0.4f, out);
    CHECK(fabsf(out[0] - 0.4f) < 1e-6f, "mouth %f", out[0]);
}

static uint8_t *slurp(const char *path, long *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n ? (size_t)*n : 1);
    if (b && fread(b, 1, (size_t)*n, f) != (size_t)*n) { free(b); b = NULL; }
    fclose(f);
    return b;
}

int main(int argc, char **argv) {
    builtin();
    long n = 0, mn = 0;
    uint8_t *recs = argc > 1 ? slurp(argv[1], &n) : NULL;
    uint8_t *model = argc > 2 ? slurp(argv[2], &mn) : NULL;
    const long count = recs ? n / TEXANIM_RECORD_BYTES : 0;
    char line[256];
    while (fgets(line, sizeof(line), stdin)) {
        int type, rec;
        float t, a[4];
        unsigned index, ticks;
        texanim_xf_t x;
        texanim_rec_t r;
        if (sscanf(line, "P %d %f", &type, &t) == 2) {
            printf("%.9g\n", objfunc_periodic(type, t));
        } else if (sscanf(line, "E %d %f %f %f %f %f", &rec, &t, &a[0], &a[1], &a[2], &a[3]) == 6 && rec < count) {
            texanim_read(recs + rec * TEXANIM_RECORD_BYTES, &r);
            texanim_eval(&r, a, t, &x);
            printf("%.9g %.9g %.9g %.9g %.9g %.9g %.9g\n", x.u[0], x.u[1], x.u[2], x.v[0], x.v[1], x.v[2], x.gain);
        } else if (sscanf(line, "E %d %f none", &rec, &t) == 2 && rec < count) {
            texanim_read(recs + rec * TEXANIM_RECORD_BYTES, &r);
            texanim_eval(&r, NULL, t, &x);
            printf("%.9g %.9g %.9g %.9g %.9g %.9g %.9g\n", x.u[0], x.u[1], x.u[2], x.v[0], x.v[1], x.v[2], x.gain);
        } else if (sscanf(line, "A %d %f %f %f", &rec, &t, &a[0], &a[1]) == 4 && rec < count) {
            texanim_read(recs + rec * TEXANIM_RECORD_BYTES, &r);
            texanim_eval(&r, NULL, t, &x);
            texanim_apply(&x, &a[0], &a[1]);
            printf("%.9g %.9g\n", a[0], a[1]);
        } else if (line[0] == 'O' && model && mn >= TEXANIM_MODEL_HEADER_BYTES) {
            float mouth, v[4];
            const int got = sscanf(line, "O %u %u %f %f %f %f %f", &index, &ticks, &mouth, &v[0], &v[1], &v[2], &v[3]);
            texanim_model_hdr_t h;
            memcpy(&h, model, sizeof(h));
            objfunc_def_t defs[OBJFUNC_MAX];
            int fn = h.fn_count > OBJFUNC_MAX ? OBJFUNC_MAX : h.fn_count;
            for (int i = 0; i < fn; i++) objfunc_def_read(model + TEXANIM_MODEL_HEADER_BYTES + i * OBJFUNC_RECORD_BYTES, &defs[i]);
            h.fn_count = (uint8_t)fn;
            float out[4];
            texanim_object_values(&h, defs, index, ticks, got == 7 ? v : NULL, got >= 3 ? mouth : 0.0f, out);
            printf("%.9g %.9g %.9g %.9g\n", out[0], out[1], out[2], out[3]);
        } else {
            printf("?\n");
        }
    }
    free(recs);
    free(model);
    printf("%s\n", fails ? "failed" : "ok");
    return fails ? 1 : 0;
}

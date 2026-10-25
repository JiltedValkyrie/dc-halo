/* Host test for 9c TREADS: the Scorpion's treads scroll (OpenCE units/vehicles.c:1887-1898 update_human_tank_physics, :716-722 the tread position exports,
 * shaders/shaders.c:563-697 shader_texture_animation_evaluate), on the REAL built assets_build/<map> (vehicles.bin, models.pak).
 *   treads_test <assets_build/b40>   (tests/test_treads.py; vehicle.c is included, objfunc.c linked)
 * 1. The solver: driving straight both treads run by the speed, turning left the right tread runs faster (left = speed - turn, right = turn + speed), both stay in
 *    [0, wheel circumference).
 * 2. The shader: the Scorpion model's DCMD v3 texanim section (the tread_left / tread_right records, u source A / B out, scale -1) with the tread kinds
 *    (texanim.py rest_incoming: a / b in = left / right tread position; an older bake has TEXANIM_IN_VEHICLE there and the test sets the kinds the new bake writes)
 *    evaluates A out = left tread position, B out = right, and the records' u offset = -position: the texture slides one repeat per tread circumference. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/vehicle.c"
#include "texanim.h"

static int failures, checks;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n + 16);
    if (b && fread(b, 1, *n, f) != *n) { free(b); b = NULL; }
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

static int w_trace(void *ctx, const float a[3], const float b[3], float radius, vehicle_hit_t *out) {   /* a flat floor at z = 0 */
    (void)ctx;
    const float s0 = a[2] - radius, s1 = b[2] - radius;
    if (s0 < 0.0f || s1 >= 0.0f) { out->fraction = 1.0f; return 0; }
    out->fraction = s0 / (s0 - s1);
    out->normal[0] = out->normal[1] = 0.0f; out->normal[2] = 1.0f; out->material = VEHICLE_MATERIAL_NONE;
    return 1;
}
static const vehicle_world_t world = { w_trace, NULL };
static vehicle_defs_t defs;
static vehicles_t vs;
static vehicle_control_t ctl[VEHICLE_MAX];

static float wrap_delta(float now, float before, float circ) {   /* the tread's run over a step, through the wrap */
    float d = now - before;
    if (d < -0.5f * circ) d += circ;
    if (d > 0.5f * circ) d -= circ;
    return d;
}

static int solver(int *tank_type) {
    for (unsigned t = 0; t < defs.type_count; t++) if (defs.types[t].vehicle_type == DCVH_VEHICLE_HUMAN_TANK) *tank_type = (int)t;
    if (*tank_type < 0) return 0;
    const dcvh_type_t *t = &defs.types[*tank_type];
    const float circ = t->wheel_circumference;
    CHECK(circ > 0.0f, "the Scorpion has a wheel circumference (%.3f)", circ);
    int placement = -1;
    for (unsigned i = 0; i < defs.placement_count; i++) if (defs.placements[i].type == (unsigned)*tank_type) placement = (int)i;
    vehicles_init(&vs);
    float pos[3] = { 0, 0, 0 }, rot[3] = { 0, 0, 0 };
    const int vi = vehicle_create(&vs, &defs, &world, placement, pos, rot, 0);
    CHECK(vi >= 0, "created");
    if (vi < 0) return 0;
    vehicle_t *v = &vs.v[vi];
    CHECK(v->tread[0] == 0.0f && v->tread[1] == 0.0f, "a new tank's treads start at 0");
    for (int i = 0; i < 120; i++) vehicles_update(&vs, &defs, &world, ctl, NULL);
    v->driver = 0;
    ctl[vi].throttle_i = 1.0f; ctl[vi].facing[0] = v->forward[0]; ctl[vi].facing[1] = v->forward[1]; ctl[vi].facing[2] = 0.0f;
    for (int i = 0; i < 90; i++) vehicles_update(&vs, &defs, &world, ctl, NULL);
    /* one more tick: each tread runs by its own speed, the same both sides while driving straight */
    float before[2] = { v->tread[0], v->tread[1] };
    vehicles_update(&vs, &defs, &world, ctl, NULL);
    float straight, run[2] = { wrap_delta(v->tread[0], before[0], circ), wrap_delta(v->tread[1], before[1], circ) };
    CHECK(fabsf(run[0] - (v->speed - v->turn)) < 1e-4f && fabsf(run[1] - (v->turn + v->speed)) < 1e-4f, "straight: the treads run speed -+ turn (%.5f %.5f, speed %.5f turn %.5f)",
          run[0], run[1], v->speed, v->turn);
    CHECK(run[0] > 0.0f && fabsf(run[0] - run[1]) < 1e-4f, "straight: both forward, equal (%.5f %.5f)", run[0], run[1]);
    straight = run[0];
    /* turn left: the turn is a tread speed difference, the right tread runs faster */
    ctl[vi].facing[0] = -v->forward[1]; ctl[vi].facing[1] = v->forward[0];
    for (int i = 0; i < 20; i++) vehicles_update(&vs, &defs, &world, ctl, NULL);
    before[0] = v->tread[0]; before[1] = v->tread[1];
    vehicles_update(&vs, &defs, &world, ctl, NULL);
    run[0] = wrap_delta(v->tread[0], before[0], circ); run[1] = wrap_delta(v->tread[1], before[1], circ);
    CHECK(v->turn > 0.0f && run[1] > run[0] + 1e-4f && fabsf(run[1] - run[0] - 2.0f * v->turn) < 1e-4f, "left turn: the right tread runs faster by 2 x turn (%.5f %.5f, turn %.5f)",
          run[0], run[1], v->turn);
    for (int i = 0; i < 300; i++) vehicles_update(&vs, &defs, &world, ctl, NULL);
    CHECK(v->tread[0] >= 0.0f && v->tread[0] < circ && v->tread[1] >= 0.0f && v->tread[1] < circ, "the treads stay in [0, circumference) (%.4f %.4f of %.4f)", v->tread[0],
          v->tread[1], circ);
    printf("tread circumference %.3f wu; straight %.4f wu a tick each side; left turn %.4f / %.4f\n", circ, straight, run[0], run[1]);
    /* a Warthog's never move */
    for (unsigned t2 = 0; t2 < defs.type_count; t2++) {
        if (defs.types[t2].vehicle_type != DCVH_VEHICLE_HUMAN_JEEP) continue;
        for (unsigned i = 0; i < defs.placement_count; i++) {
            if (defs.placements[i].type != t2) continue;
            vehicles_init(&vs);
            const int hi = vehicle_create(&vs, &defs, &world, (int)i, pos, rot, 0);
            if (hi < 0) break;
            vehicle_t *h = &vs.v[hi];
            h->driver = 0;
            memset(ctl, 0, sizeof(ctl));
            ctl[hi].throttle_i = 1.0f; ctl[hi].facing[0] = h->forward[0]; ctl[hi].facing[1] = h->forward[1];
            for (int k = 0; k < 60; k++) vehicles_update(&vs, &defs, &world, ctl, NULL);
            CHECK(h->tread[0] == 0.0f && h->tread[1] == 0.0f, "the Warthog has no treads");
            break;
        }
        break;
    }
    return 1;
}

static void shader(const uint8_t *mp, int tank_type) {
    uint32_t size;
    const uint8_t *m = pak_find(mp, defs.types[tank_type].model_tag, &size);
    CHECK(m && size >= 128, "the Scorpion model");
    if (!m) return;
    uint16_t version;
    memcpy(&version, m + 18, 2);
    uint32_t off = 0, count = 0;
    if (version >= 3) { memcpy(&off, m + 96, 4); memcpy(&count, m + 100, 4); }
    CHECK(version >= 3 && off && count >= 2 && off + TEXANIM_MODEL_HEADER_BYTES <= size, "a DCMD v3 texanim section (version %u, %u records)", version, count);
    if (version < 3 || !off) return;
    texanim_model_hdr_t h;
    memcpy(&h, m + off, sizeof(h));
    printf("Scorpion texanim header: %u functions, kinds %u %u %u %u%s\n", h.fn_count, h.in_kind[0], h.in_kind[1], h.in_kind[2], h.in_kind[3],
           h.in_kind[0] == TEXANIM_IN_TREAD_LEFT ? " (the tread bake)" : " (an older bake: the test sets the tread kinds)");
    if (h.in_kind[0] == TEXANIM_IN_VEHICLE) h.in_kind[0] = TEXANIM_IN_TREAD_LEFT;   /* texanim.py rest_incoming: a in = left tread position */
    if (h.in_kind[1] == TEXANIM_IN_VEHICLE) h.in_kind[1] = TEXANIM_IN_TREAD_RIGHT;
    CHECK(h.in_kind[0] == TEXANIM_IN_TREAD_LEFT && h.in_kind[1] == TEXANIM_IN_TREAD_RIGHT && texanim_has_tread(&h), "a / b in are the tread positions");
    static objfunc_def_t fns[OBJFUNC_MAX];
    const unsigned fn = h.fn_count > OBJFUNC_MAX ? OBJFUNC_MAX : h.fn_count;
    for (unsigned i = 0; i < fn; i++) objfunc_def_read(m + off + TEXANIM_MODEL_HEADER_BYTES + i * OBJFUNC_RECORD_BYTES, &fns[i]);
    const uint8_t *recs = m + off + TEXANIM_MODEL_HEADER_BYTES + h.fn_count * OBJFUNC_RECORD_BYTES;
    int left = -1, right = -1;
    texanim_rec_t r[8];
    for (unsigned i = 0; i < count && i < 8; i++) {
        texanim_read(recs + i * TEXANIM_RECORD_BYTES, &r[i]);
        if (r[i].src[0] == 1) left = (int)i;
        if (r[i].src[0] == 2) right = (int)i;
    }
    CHECK(left >= 0 && right >= 0, "the tread_left (u by A out) and tread_right (u by B out) records");
    if (left < 0 || right < 0) return;
    const float vehicle_out[4] = { 0.9f, 0.9f, 0.9f, 0.9f };   /* a vehicle sound state that knows nothing of the treads: the tread chain wins */
    for (int k = 0; k <= 4; k++) {
        const float tread[2] = { 0.2f * (float)k, 0.95f - 0.2f * (float)k };
        float out[4];
        texanim_object_values_tread(&h, fns, 0, 0, vehicle_out, 0.0f, tread, out);
        CHECK(fabsf(out[0] - tread[0]) < 1e-5f && fabsf(out[1] - tread[1]) < 1e-5f, "A / B out are the tread positions (%.3f %.3f for %.3f %.3f)", out[0], out[1], tread[0],
              tread[1]);
        texanim_xf_t xl, xr;
        texanim_eval(&r[left], out, 12.0f, &xl);
        texanim_eval(&r[right], out, 12.0f, &xr);
        CHECK(fabsf(xl.u[2] + tread[0]) < 1e-4f,
              "the left tread's u offset is -position (%.4f for %.3f)", xl.u[2], tread[0]);
        CHECK(fabsf(xr.u[2] + tread[1]) < 1e-4f, "the right tread's u offset is -position (%.4f for %.3f)", xr.u[2], tread[1]);
    }
    float out[4];
    texanim_object_values_tread(&h, fns, 0, 0, vehicle_out, 0.0f, NULL, out);   /* no tread state (not a vehicle placement): as before, the sound state's values */
    CHECK(out[0] == 0.9f, "without tread state the old rule holds");
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: treads_test <assets_build/map>\n"); return 2; }
    char path[512];
    size_t vsz, msz;
    snprintf(path, sizeof(path), "%s/vehicles.bin", argv[1]);
    uint8_t *vb = slurp(path, &vsz);
    snprintf(path, sizeof(path), "%s/models.pak", argv[1]);
    uint8_t *mp = slurp(path, &msz);
    if (!vb || !mp || vehicles_load(&defs, vb, vsz) != VEHICLE_LOAD_OK) { printf("no assets\n"); return 2; }
    int tank = -1;
    CHECK(solver(&tank), "the b40 Scorpion");
    if (tank >= 0) shader(mp, tank);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}

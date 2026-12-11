#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "dmgtarget.h"
#include "finite_f32.h"
#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen reads the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

typedef struct { uint32_t name; float pos[3], radius, max_body, vitality; uint8_t damageable; } target_t;
static target_t targets[DMGT_MAX];
static int target_count;

int dmgt_load(const char *path) {
    target_count = 0;
    if (!path) return -1;
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    uint8_t head[12];
    if (fread(head, 1, 12, f) != 12 || memcmp(head, "DCDT", 4)) { fclose(f); return -1; }
    uint32_t version, count;
    dce_memcpy(&version, head + 4, 4); dce_memcpy(&count, head + 8, 4);
    if (version != 1 || count > DMGT_MAX) { fclose(f); return -1; }
    for (uint32_t i = 0; i < count; i++) {
        uint8_t row[32];
        if (fread(row, 1, 32, f) != 32) { fclose(f); target_count = 0; return -1; }
        target_t *t = &targets[i];
        uint32_t flags;
        dce_memcpy(&t->name, row, 4); dce_memcpy(t->pos, row + 4, 12); dce_memcpy(&t->radius, row + 16, 4); dce_memcpy(&t->max_body, row + 20, 4); dce_memcpy(&flags, row + 24, 4);
        /* finite_f32 first: under -ffinite-math-only `!(x >= 0)` compiles to `0 > x`, which a NaN passes (sh-elf-gcc 15.2, tests/test_finite_f32.py) */
        if (!finite_f32(t->radius) || !(t->radius > 0.0f) || !finite_f32(t->max_body) || t->max_body < 0.0f || !finite_f32(t->pos[0]) || !finite_f32(t->pos[1]) || !finite_f32(t->pos[2])) { fclose(f); target_count = 0; return -1; }
        t->vitality = 1.0f; t->damageable = (flags & 1u) ? 0 : 1;
    }
    fclose(f);
    target_count = (int)count;
    return 0;
}

int dmgt_count(void) { return target_count; }

static int alive(const target_t *t) { return t->damageable && t->max_body > 0.0f && t->vitality > 0.0f; }

int dmgt_ray(const float from[3], const float dir[3], float max_dist, float radius, float *dist, float normal[3]) {
    int best = -1;
    float best_d = max_dist;
    for (int i = 0; i < target_count; i++) {
        const target_t *t = &targets[i];
        if (!alive(t)) continue;
        const float r = t->radius + shz_fmaxf(radius, 0.0f);
        const shz_vec3_t o = shz_vec3_sub(shz_vec3_init(from[0], from[1], from[2]), shz_vec3_init(t->pos[0], t->pos[1], t->pos[2]));
        const float b = shz_vec3_dot(o, shz_vec3_init(dir[0], dir[1], dir[2]));
        const float c = shz_vec3_magnitude_sqr(o) - r * r;
        float d;
        if (c <= 0.0f) d = 0.0f;                        /* the ray starts inside */
        else {
            if (b >= 0.0f) continue;                    /* moving away */
            const float disc = b * b - c;
            if (disc < 0.0f) continue;
            d = -b - sqrtf(disc);
        }
        if (d > best_d) continue;
        best = i; best_d = d;
    }
    if (best < 0) return -1;
    const target_t *t = &targets[best];
    const shz_vec3_t p = shz_vec3_sub(shz_vec3_add(shz_vec3_init(from[0], from[1], from[2]), shz_vec3_scale(shz_vec3_init(dir[0], dir[1], dir[2]), best_d)), shz_vec3_init(t->pos[0], t->pos[1], t->pos[2]));
    const float px = p.x, py = p.y, pz = p.z;
    const float len = sqrtf(shz_vec3_magnitude_sqr(p));   /* fsqrt kept (exact): the hit normal and its distance */
    if (len > 1.0e-5f) { normal[0] = shz_divf(px, len); normal[1] = shz_divf(py, len); normal[2] = shz_divf(pz, len); }
    else { normal[0] = -dir[0]; normal[1] = -dir[1]; normal[2] = -dir[2]; }
    *dist = best_d;
    return best;
}

float dmgt_distance(int index, const float point[3]) {
    if (index < 0 || index >= target_count || !alive(&targets[index])) return -1.0f;
    const target_t *t = &targets[index];
    const float dx = point[0] - t->pos[0], dy = point[1] - t->pos[1], dz = point[2] - t->pos[2];
    const float d = sqrtf(shz_mag_sqr3f(dx, dy, dz)) - t->radius;   /* fsqrt kept (exact) as at :66 */
    return shz_fmaxf(d, 0.0f);
}

float dmgt_max_body(int index) { return index >= 0 && index < target_count ? targets[index].max_body : 0.0f; }

int dmgt_damage(int index, float fraction) {
    if (index < 0 || index >= target_count || !alive(&targets[index]) || !(fraction > 0.0f)) return 0;
    target_t *t = &targets[index];
    t->vitality -= fraction;
    if (t->vitality <= 0.0f) { t->vitality = 0.0f; return 1; }
    return 0;
}

static target_t *find(uint32_t name) {
    for (int i = 0; i < target_count; i++) if (targets[i].name == name) return &targets[i];
    return NULL;
}

int dmgt_has(uint32_t name) { return find(name) != NULL; }

int dmgt_health_milli(uint32_t name) {
    const target_t *t = find(name);
    if (!t) return -1;
    if (t->vitality <= 0.0f) return 0;
    return t->vitality >= 1.0f ? 1000 : (int)(t->vitality * 1000.0f);
}

void dmgt_set_damageable(uint32_t name, int on) {
    target_t *t = find(name);
    if (t) t->damageable = on ? 1 : 0;
}

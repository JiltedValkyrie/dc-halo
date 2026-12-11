/* Atmospheric fog (src/atmofog.h for the OpenCE trace and the PVR table mapping). */
#include "atmofog.h"

#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

int atmofog_select(int sky_index, unsigned sky_count, const atmofog_params_t *outdoor, const atmofog_params_t *indoor, atmofog_params_t *out) {
    dce_memset(out, 0, sizeof(*out));
    if (!sky_count)
        return 0;   /* no sky reference at all: scenario.c leaves the fog unset */
    if (sky_index >= 0 && (unsigned)sky_index < sky_count)
        *out = outdoor[sky_index];
    else
        *out = indoor[0];   /* an indoor cluster: the indoor fog of the scenario's sky 0 (scenario.c:1490-1506) */
    return 1;
}

static void step(float *current, float desired, float maximum) {   /* real_math.h interpolate_scalar */
    *current += shz_clampf(desired - *current, -maximum, maximum);
}

void atmofog_update(atmofog_state_t *s, const atmofog_params_t *target, const float camera[3]) {
    shz_vec3_t d = shz_vec3_sub(shz_vec3_init(camera[0], camera[1], camera[2]), shz_vec3_init(s->camera[0], s->camera[1], s->camera[2]));
    float distance = shz_vec3_magnitude(d);   /* zero-safe for a camera that did not move: shz_sqrtf inside (tests/test_zero_vector.py) */
    if (distance < ATMOFOG_INTERPOLATE_DISTANCE && s->valid && target->opaque != 0.0f && s->cur.opaque != 0.0f) {
        step(&s->cur.start, target->start, distance);
        step(&s->cur.opaque, target->opaque, distance);
        float slow = distance * 0.05f;
        step(&s->cur.max_density, target->max_density, slow);
        for (int k = 0; k < 3; k++)
            step(&s->cur.color[k], target->color[k], slow);
    } else {
        s->cur = *target;
        s->valid = 1;
    }
    dce_memcpy(s->camera, camera, sizeof(s->camera));
}

int atmofog_resolve(const atmofog_params_t *p, float *density, float *start, float *maximum) {
    if (p->opaque == 0.0f)
        return 0;   /* maximum distance 0: no atmospheric fog (rasterizer_xbox.c:889) */
    float m = p->start + 0.0001f;
    if (m < p->opaque)
        m = p->opaque;
    *density = p->max_density <= 0.0f ? 1.0f : shz_clampf(p->max_density, 0.0f, 1.0f);
    *start = p->start;
    *maximum = m;
    return 1;
}

float atmofog_density_at(const atmofog_params_t *p, float depth) {
    float density, start, maximum;
    if (!atmofog_resolve(p, &density, &start, &maximum))
        return 0.0f;
    return shz_saturatef(shz_divf(depth - start, maximum - start)) * density;
}

float atmofog_entry_depth(unsigned i, float far_depth) {
    float s = (float)(1u << (i >> 4)) * (float)((i & 15u) + 16u) * (1.0f / 16.0f);
    return shz_divf(far_depth, s);
}

static float clip_ramp(float clip, float depth) {
    if (clip <= 0.0f)
        return 0.0f;
    return shz_saturatef(shz_divf(depth - clip * (ATMOFOG_CLIP_OPAQUE - ATMOFOG_CLIP_FADE), clip * ATMOFOG_CLIP_FADE));
}

float atmofog_density_clipped(const atmofog_params_t *p, float clip, float depth) {
    float f = atmofog_density_at(p, depth);
    return f + (1.0f - f) * clip_ramp(clip, depth);
}

float atmofog_void_scale(const atmofog_params_t *p, float clip) {
    if (clip <= 0.0f)
        return 1.0f;
    return shz_saturatef(atmofog_density_at(p, clip * ATMOFOG_CLIP_OPAQUE));
}

int atmofog_table_clipped(const atmofog_params_t *p, float clip, float table[ATMOFOG_TABLE], float *far_depth) {
    float density, start, maximum;
    if (!atmofog_resolve(p, &density, &start, &maximum)) {
        if (clip <= 0.0f)
            return 0;
        density = 0.0f; start = 0.0f; maximum = clip;   /* no OpenCE fog here: the clip ramp alone (fog colour from p) hides the cut */
    }
    float far = clip > maximum ? clip : maximum;
    *far_depth = far;
    for (unsigned i = 0; i < ATMOFOG_TABLE; i++) {
        float z = atmofog_entry_depth(i, far);
        float f = shz_saturatef(shz_divf(z - start, maximum - start)) * density;
        table[i] = f + (1.0f - f) * clip_ramp(clip, z);
    }
    return 1;
}

int atmofog_table(const atmofog_params_t *p, float table[ATMOFOG_TABLE], float *far_depth) {
    return atmofog_table_clipped(p, 0.0f, table, far_depth);
}

/* Object shadows (src/shadow.h for the OpenCE trace and the Dreamcast adaptation). */
#include <string.h>

#include "shadow.h"

#include <sh4zam/shz_sh4zam.h>

float shadow_intensity(float diameter_px, const float shadow_color[3], float camo) {
    float darkness = 1.0f - (shz_dot6f(shadow_color[0], shadow_color[1], shadow_color[2], 0.299f, 0.587f, 0.114f));
    if (!(diameter_px > SHADOW_MIN_PIXELS) || !(darkness > SHADOW_MIN_DARKNESS))
        return 0.0f;
    float size = shz_saturatef((diameter_px - SHADOW_MIN_PIXELS) * 0.06666667f);
    float dark = shz_saturatef((darkness - SHADOW_MIN_DARKNESS) * 9.0909081f);
    return size * dark * (1.0f - shz_saturatef(camo));
}

uint32_t shadow_argb(const float shadow_color[3], float intensity) {
    uint32_t argb = 0xff000000u;
    float k = shz_saturatef(intensity);
    for (int c = 0; c < 3; c++) {
        float v = (1.0f - shz_saturatef(shadow_color[c])) * k;
        argb |= (uint32_t)(v * 255.0f + 0.5f) << (16 - 8 * c);
    }
    return argb;
}

void shadow_disc_texture(uint16_t *out, unsigned side) {
    float half = 0.5f * (float)side, inv_half = shz_invf(half);
    for (unsigned y = 0; y < side; y++)
        for (unsigned x = 0; x < side; x++) {
            float dx = ((float)x + 0.5f - half) * inv_half, dy = ((float)y + 0.5f - half) * inv_half;
            float r = shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)));
            float v = 1.0f - shz_smoothstepf_safe(r, 0.2f, 1.0f);   /* a soft round blob feathered over most of its radius (the user's ruling 2026-10-21); a blurred silhouette (rasterizer_shadow_convolve) stands in */
            unsigned g6 = (unsigned)(v * 63.0f + 0.5f), rb = (unsigned)(v * 31.0f + 0.5f);
            out[y * side + x] = (uint16_t)(rb << 11 | g6 << 5 | rb);
        }
}

void shadow_box_texture(uint16_t *out, unsigned side) {
    float half = 0.5f * (float)side, inv_half = shz_invf(half);
    for (unsigned y = 0; y < side; y++)
        for (unsigned x = 0; x < side; x++) {
            float dx = ((float)x + 0.5f - half) * inv_half, dy = ((float)y + 0.5f - half) * inv_half;
            float d2 = dx * dx, e2 = dy * dy;
            float r = shz_sqrtf(shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(d2, e2))));   /* the superellipse norm (|dx|^4 + |dy|^4)^(1/4): a box with round corners */
            float v = 1.0f - shz_smoothstepf_safe(r, SHADOW_BOX_CORE, 1.0f);
            unsigned g6 = (unsigned)(v * 63.0f + 0.5f), rb = (unsigned)(v * 31.0f + 0.5f);
            out[y * side + x] = (uint16_t)(rb << 11 | g6 << 5 | rb);
        }
}

void shadow_ray(const shadow_caster_t *c, float end[3]) {
    for (int k = 0; k < 3; k++)
        end[k] = c->centre[k] + c->dir[k] * SHADOW_REACH * c->radius;
}

float shadow_quad(const shadow_caster_t *c, const float point[3], const float normal[3], float fraction, float quad[4][3]) {
    shz_vec3_t s = shz_vec3_init(c->dir[0], c->dir[1], c->dir[2]), n = shz_vec3_init(normal[0], normal[1], normal[2]);
    float facing = -shz_vec3_dot(s, n);   /* the normal faces the caster, the shadow vector travels into the surface */
    if (!(facing > SHADOW_MIN_FACING))
        return 0.0f;
    float along = fraction * SHADOW_REACH * c->radius;   /* distance from the centre to the hit, along the shadow vector */
    float fade = shz_saturatef((SHADOW_REACH * c->radius - along) / ((SHADOW_REACH - SHADOW_FULL) * c->radius));
    if (fade <= 0.0f)
        return 0.0f;
    shz_vec3_t p = shz_vec3_add(shz_vec3_init(point[0], point[1], point[2]), shz_vec3_scale(n, SHADOW_LIFT));
    shz_vec3_t ax = shz_vec3_init(c->axis_x[0], c->axis_x[1], c->axis_x[2]), ay = shz_vec3_init(c->axis_y[0], c->axis_y[1], c->axis_y[2]);
    shz_vec3_t centre = shz_vec3_init(c->centre[0], c->centre[1], c->centre[2]);
    float inv = shz_invf(facing);
    for (int k = 0; k < 4; k++) {   /* TL, TR, BL, BR: the footprint corner, then along s onto the lifted plane */
        float sx = (k & 1) ? 1.0f : -1.0f, sy = (k & 2) ? -1.0f : 1.0f;
        shz_vec3_t q = shz_vec3_add(centre, shz_vec3_add(shz_vec3_scale(ax, sx), shz_vec3_scale(ay, sy)));
        float t = shz_vec3_dot(shz_vec3_sub(q, p), n) * inv;   /* (q - p) . n / -(s . n) */
        shz_vec3_t r = shz_vec3_add(q, shz_vec3_scale(s, t));
        quad[k][0] = r.x; quad[k][1] = r.y; quad[k][2] = r.z;
    }
    return fade;
}

void shadow_foot_texture(uint16_t *out, unsigned side) {
    /* In units of the cone's half width (u) with the texture's along axis 2 half widths long (the shortest cone is 3 radii, the usual 4-6): the foot a round
     * blob of 0.6 at v = SHADOW_FOOT_APEX, the cone widening to the full width 1.2 half widths past it, the shade fading from the foot to a third at the far end. */
    const float inv = shz_invf((float)side), foot_y = 2.0f * SHADOW_FOOT_APEX;
    for (unsigned y = 0; y < side; y++)
        for (unsigned x = 0; x < side; x++) {
            const float u = ((float)x + 0.5f) * inv * 2.0f - 1.0f, along = ((float)y + 0.5f) * inv * 2.0f;
            const float d = along - foot_y;
            float v;
            if (d <= 0.0f) {   /* behind the foot: the round heel */
                const float r = shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(u, d)));
                v = 1.0f - shz_smoothstepf_safe(r, 0.25f, 0.6f);
            } else {   /* the cone */
                const float half = 0.6f + 0.4f * shz_saturatef(d * 0.8333333f);
                const float edge = 1.0f - shz_smoothstepf_safe(shz_fabsf(u), 0.45f * half, half);
                const float tail = 1.0f - 0.67f * shz_smoothstepf_safe(d, 0.0f, 2.0f - foot_y);
                const float end = 1.0f - shz_smoothstepf_safe(along, 1.75f, 2.0f);
                v = edge * tail * end;
            }
            const unsigned g6 = (unsigned)(v * 63.0f + 0.5f), rb = (unsigned)(v * 31.0f + 0.5f);
            out[y * side + x] = (uint16_t)(rb << 11 | g6 << 5 | rb);
        }
}

float shadow_foot_quad(const shadow_foot_t *f, const float axis_hint[3], const float point[3], const float normal[3], float quad[4][3]) {
    const shz_vec3_t n = shz_vec3_normalize_safe(shz_vec3_init(normal[0], normal[1], normal[2]));
    if (!(n.z > SHADOW_MIN_FACING) || !(f->radius > 0.0f)) return 0.0f;   /* a wall or a ceiling under the foot */
    const shz_vec3_t p = shz_vec3_init(point[0], point[1], point[2]), foot = shz_vec3_init(f->foot[0], f->foot[1], f->foot[2]);
    const float height = shz_vec3_dot(shz_vec3_sub(foot, p), n);
    const float fade = shz_saturatef(1.0f - height * (1.0f / SHADOW_FOOT_LIFT));
    if (fade <= 0.0f || height < -SHADOW_FOOT_LIFT) return 0.0f;   /* off the floor, or the plane lies above the foot (another storey) */
    const shz_vec3_t base = shz_vec3_add(shz_vec3_sub(foot, shz_vec3_scale(n, height)), shz_vec3_scale(n, SHADOW_LIFT));
    shz_vec3_t away = shz_vec3_init(f->away[0], f->away[1], f->away[2]);
    const float down = -shz_vec3_dot(away, n);                                  /* the light's travel along the floor's normal (into it) */
    shz_vec3_t flat = shz_vec3_sub(away, shz_vec3_scale(n, shz_vec3_dot(away, n)));   /* ... and across it */
    const float across = shz_vec3_magnitude(flat);   /* zero-safe straight down: shz_sqrtf inside (tests/test_zero_vector.py) */
    float slope = down > 1e-4f ? across / down : SHADOW_FOOT_MAX_SLOPE;
    if (slope > SHADOW_FOOT_MAX_SLOPE) slope = SHADOW_FOOT_MAX_SLOPE;
    if (across > 1e-4f) flat = shz_vec3_scale(flat, shz_invf(across));
    else {   /* the light straight overhead: the caster's own axis, flattened */
        const shz_vec3_t h = shz_vec3_init(axis_hint[0], axis_hint[1], axis_hint[2]);
        flat = shz_vec3_normalize_safe(shz_vec3_sub(h, shz_vec3_scale(n, shz_vec3_dot(h, n))));
        slope = 0.0f;
    }
    const shz_vec3_t side = shz_vec3_cross(n, flat);
    const float len = f->radius * (SHADOW_FOOT_MIN_LEN + SHADOW_FOOT_GAIN * slope);
    for (int k = 0; k < 4; k++) {   /* TL, TR (v 0: the tip, at the heel), BL, BR (v 1: the far end, away from the light) */
        const float sx = (k & 1) ? 1.0f : -1.0f, along = (k & 2) ? len : 0.0f;
        const shz_vec3_t q = shz_vec3_add(base, shz_vec3_add(shz_vec3_scale(side, sx * f->radius), shz_vec3_scale(flat, along)));
        quad[k][0] = q.x; quad[k][1] = q.y; quad[k][2] = q.z;
    }
    return fade;
}

/* A bit test: under -ffast-math a float compare against NaN folds away (the library does the same). */
static int finite_bits(float x) {
    union { float f; uint32_t u; } v;
    v.f = x;
    return (v.u & 0x7f800000u) != 0x7f800000u;
}

float shadow_foot_layer_weight(float distance, float reach) {
    if (!finite_bits(distance) || !finite_bits(reach)) return 0.0f;
    if (!(reach > 0.0f)) return SHADOW_FOOT_LAYER_FAR;
    return SHADOW_FOOT_LAYER_GAIN * shz_saturatef(1.0f - distance * distance * shz_invf(reach * reach));
}

int shadow_foot_layer_distinct(const float away_a[3], const float away_b[3]) {
    const shz_vec2_t a = shz_vec2_init(away_a[0], away_a[1]), b = shz_vec2_init(away_b[0], away_b[1]);   /* across the floor (z up) */
    const float la = shz_vec2_magnitude_sqr(a), lb = shz_vec2_magnitude_sqr(b), eps = 1e-8f;
    if (la <= eps || lb <= eps) return (la <= eps) != (lb <= eps);   /* overhead against a side light differ; two overheads do not */
    return shz_vec2_dot(a, b) * shz_invf(shz_sqrtf(la * lb)) < SHADOW_FOOT_LAYER_COS;
}

float shadow_foot_layer_range_fade(float dist, float zoom) {
    const float z = zoom > 1.0f ? zoom : 1.0f, end = SHADOW_FOOT_LAYER_RANGE * z;
    if (!(dist < end)) return 0.0f;
    return 1.0f - shz_smoothstepf_safe(dist, end - SHADOW_FOOT_LAYER_FADE * z, end);
}

int shadow_volume_in_range(float dist2, int was_inside) {
    const float r = SHADOW_VOLUME_RANGE * (was_inside ? SHADOW_VOLUME_HYSTERESIS : 1.0f);
    return dist2 < r * r;
}

float shadow_soft_strength(float dist2) {
    if (!(dist2 < SHADOW_SOFT_END * SHADOW_SOFT_END)) return 0.0f;
    if (dist2 <= SHADOW_SOFT_FULL * SHADOW_SOFT_FULL) return 1.0f;
    return 1.0f - shz_smoothstepf_safe(shz_sqrtf(dist2), SHADOW_SOFT_FULL, SHADOW_SOFT_END);
}

float shadow_range_of(int cls) {
    return cls == SHADOW_CLASS_VEHICLE ? SHADOW_VEHICLE_RANGE : SHADOW_VOLUME_RANGE;
}

int shadow_volume_in_range_class(int cls, float dist2, int was_inside) {
    const float r = shadow_range_of(cls) * (was_inside ? SHADOW_VOLUME_HYSTERESIS : 1.0f);
    return dist2 < r * r;
}

int shadow_character_class(const shadow_actor_t *a) {
    if (a->cortana || a->corpse || a->override == 2) return SHADOW_CLASS_NONE;   /* a hologram and a body never; "force off" */
    if (a->override == 1) return SHADOW_CLASS_HERO;
    if (a->chief || a->keyes || a->johnson) return SHADOW_CLASS_HERO;
    if (a->crew != SHADOW_CREW_NONE) {
        if (!a->speaking) return a->hostile ? SHADOW_CLASS_NONE : SHADOW_CLASS_OTHER;   /* the panic and sitting crew: no hero; an engineer extra is an enemy */
        if (a->crew == SHADOW_CREW_PILOT && a->lifepod_scene) return SHADOW_CLASS_NONE;   /* the lifepod scene is too heavy: its pilot is explicitly out */
        return SHADOW_CLASS_HERO;   /* speaking crew: a hero, the engineer too (a hero beats the enemy rule) */
    }
    return a->hostile ? SHADOW_CLASS_NONE : SHADOW_CLASS_OTHER;
}

int shadow_actor_in_range(const shadow_actor_t *a, int cls, float dist2, int was_inside) {
    if (a->chief && a->cutscene && !a->seated) return 1;
    return shadow_volume_in_range_class(a->seated ? SHADOW_CLASS_VEHICLE : cls, dist2, was_inside);
}

int shadow_slot_pick(const uint8_t *prio, const float *dist2, unsigned count, unsigned cap, uint8_t cprio, float cdist2) {
    if (count < cap) return (int)count;
    if (!count) return -1;
    unsigned worst = 0;
    for (unsigned i = 1; i < count; i++)
        if (prio[i] > prio[worst] || (prio[i] == prio[worst] && dist2[i] > dist2[worst])) worst = i;
    if (cprio < prio[worst] || (cprio == prio[worst] && cdist2 < dist2[worst])) return (int)worst;
    return -1;
}

float shadow_calibur_scale(float intensity) {
    const float k = shz_saturatef(intensity);
    return 1.0f - (1.0f - SHADOW_CALIBUR_KEEP) * k;
}

unsigned shadow_pick_feet(const float *node_c, const float *node_r, unsigned nodes, float lo_z, float hi_z, uint8_t out[2]) {
    out[0] = out[1] = SHADOW_NO_FOOT;
    const float top = lo_z + SHADOW_FOOT_ZONE * (hi_z - lo_z);
    if (nodes > SHADOW_NO_FOOT) nodes = SHADOW_NO_FOOT;
    for (unsigned side = 0; side < 2; side++) {
        float best = top;
        for (unsigned n = 0; n < nodes; n++) {
            if (!(node_r[n] > 0.0f) || !(node_c[n * 3 + 2] < best)) continue;
            if (side && (out[0] == SHADOW_NO_FOOT || !(node_c[n * 3 + 1] * node_c[out[0] * 3 + 1] < 0.0f))) continue;   /* the other foot: across the middle */
            best = node_c[n * 3 + 2];
            out[side] = (uint8_t)n;
        }
    }
    return (out[0] != SHADOW_NO_FOOT) + (out[1] != SHADOW_NO_FOOT);
}

float shadow_fairy_range_fade(float dist, float zoom) {
    const float z = zoom > 1.0f ? zoom : 1.0f, end = SHADOW_FAIRY_RANGE * z;
    if (!(dist < end)) return 0.0f;
    return 1.0f - shz_smoothstepf_safe(dist, end - SHADOW_FAIRY_FADE * z, end);
}

int shadow_fairy_choice(int mode, unsigned rank, int has_feet) {
    if (mode <= 0) return SHADOW_CHOICE_BLOB;
    if (rank >= SHADOW_FAIRY_CASTERS) return mode == 1 ? SHADOW_CHOICE_SKIP : SHADOW_CHOICE_BLOB;
    return has_feet ? SHADOW_CHOICE_CONES : SHADOW_CHOICE_BLOB;
}

unsigned shadow_queue_add(shadow_queue_t *q, unsigned count, unsigned char_cap, unsigned vehicle_cap, uint32_t placement, float dist2, float diameter, int vehicle) {
    const int veh = vehicle != 0;
    unsigned cap = veh ? vehicle_cap : char_cap;
    if (cap > (veh ? SHADOW_VEHICLES : SHADOW_QUEUE)) cap = veh ? SHADOW_VEHICLES : SHADOW_QUEUE;
    if (!cap) return count;
    unsigned same = 0, far = count;
    for (unsigned i = 0; i < count; i++)
        if ((q[i].vehicle != 0) == veh) { same++; far = i; }   /* far: the last of its kind = the farthest, the queue is nearest first */
    if (same >= cap) {   /* this kind is full: the new one replaces the farthest of the kind when it is nearer */
        if (!(q[far].dist2 > dist2)) return count;
        memmove(&q[far], &q[far + 1], (count - far - 1) * sizeof(q[0]));
        count--;
    }
    unsigned at = count;
    while (at > 0 && q[at - 1].dist2 > dist2) at--;
    memmove(&q[at + 1], &q[at], (count - at) * sizeof(q[0]));
    q[at] = (shadow_queue_t){ (uint16_t)placement, dist2, diameter, 0, (uint8_t)veh };
    return count + 1;
}

int shadow_is_vehicle_placement(int vehicle_slot, int kind) {
    return vehicle_slot != 0 || kind == SHADOW_KIND_VEHICLE;
}

int shadow_is_caster(int distant, int machine, int actor, int vehicle_slot, int kind, int corpse, int seated, int character) {
    return !distant && !machine && (actor >= 0 || shadow_is_vehicle_placement(vehicle_slot, kind) || corpse || seated || character);
}

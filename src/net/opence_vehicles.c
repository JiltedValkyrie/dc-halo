/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* See opence_vehicles.h. */
#include "opence_vehicles.h"
#include <sh4zam/shz_sh4zam.h>
#include <string.h>
#include "../dce_mem.h"

int opence_vehicle_pick(unsigned count, uint32_t vehi_tag, const float pos[3], opence_vehicle_place_fn place, void *context) {
    int best = -1;
    float best_d2 = 0.0f;
    if (!place || !pos) return -1;
    for (unsigned i = 0; i < count && i < 64u; i++) {
        opence_vehicle_place_t at;
        if (!place(context, i, &at) || at.vehi_tag != vehi_tag) continue;
        const float d2 = shz_vec3_distance_sqr(shz_vec3_deref(at.pos), shz_vec3_deref(pos));
        if (best < 0 || d2 < best_d2) { best = (int)i; best_d2 = d2; }
    }
    return best;
}

int opence_vehicle_riding(const opence_world_t *w, const opence_unit_state_t *u, const opence_world_object_t **object, int *seat) {
    if (!w || !u || !object || !seat) return -1;
    *object = NULL; *seat = -1;
    if (!(u->flags & OPENCE_UNIT_ALIVE) || !(u->parts & OPENCE_UNIT_RIDING) || u->vehicle_id == -1) return 0;
    const opence_world_object_t *b = opence_world_find(w, u->vehicle_id);
    if (!b || b->dropped || b->kind != OPENCE_WORLD_VEHICLE || u->seat < 0) return -1;
    *object = b; *seat = u->seat;
    return 1;
}

/* network_objects.c:254-266 distributed object flags: at rest bit 1, dead bit 2 */
#define VEH_STATE_AT_REST 2u
#define VEH_STATE_DEAD 4u

static int axes_ok(const float f[3], const float u[3]) {
    const shz_vec3_t fv = shz_vec3_deref(f), uv = shz_vec3_deref(u);
    const float ff = shz_vec3_magnitude_sqr(fv), uu = shz_vec3_magnitude_sqr(uv), dot = shz_vec3_dot(fv, uv);
    /* both about unit length and about square (16-bit parts: 1/32767 each) */
    return ff > 0.5f && ff < 1.5f && uu > 0.5f && uu < 1.5f && dot > -0.2f && dot < 0.2f;
}

int opence_vehicle_pose_of_state(const opence_object_state_t *s, opence_vehicle_pose_t *out) {
    opence_vehicle_pose_t p;
    if (!s || !out) return 0;
    dce_memset(&p, 0, sizeof p);
    for (unsigned k = 0; k < 3; k++) {
        p.com[k] = s->position[k];
        p.forward[k] = (float)s->forward[k] / 32767.0f;
        p.up[k] = (float)s->up[k] / 32767.0f;
        p.vel[k] = (float)s->velocity[k] / 1024.0f;
    }
    if (!axes_ok(p.forward, p.up)) return 0;
    p.at_rest = (s->flags & VEH_STATE_AT_REST) != 0;
    p.dead = (s->flags & VEH_STATE_DEAD) != 0;
    *out = p;
    return 1;
}

int opence_vehicle_pose_of_change(const opence_object_change_t *c, opence_vehicle_pose_t *out) {
    opence_vehicle_pose_t p;
    if (!c || !out) return 0;
    dce_memset(&p, 0, sizeof p);
    dce_memcpy(p.com, c->position, 12); dce_memcpy(p.forward, c->forward, 12); dce_memcpy(p.up, c->up, 12); dce_memcpy(p.vel, c->velocity, 12);
    if (!axes_ok(p.forward, p.up)) return 0;
    /* A create's velocity is a float the decoder only checks for finite; the eased track adds it every tick (mp_nv_smooth), so a huge one
     * would carry the vehicle (and its riders' camera) to infinity. Held to the object state's own range (int16 / 1024). */
    for (unsigned k = 0; k < 3; k++)
        if (!(p.vel[k] >= -OPENCE_VEHICLE_VEL_MAX && p.vel[k] <= OPENCE_VEHICLE_VEL_MAX)) return 0;
    p.at_rest = (c->flags & VEH_STATE_AT_REST) != 0;
    p.dead = (c->flags & VEH_STATE_DEAD) != 0;
    *out = p;
    return 1;
}

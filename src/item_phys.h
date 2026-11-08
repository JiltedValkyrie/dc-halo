/* Item physics (OpenCE items/items.c item_update :574-790): a dropped or placed item falls until it rests on a floor. Pure rule, no KOS: level.c runs it once a 30 Hz tick for every
 * pickup not at rest and tests/item_phys_test.c on the host.
 *
 * Per tick, an item not at rest: velocity.z -= global_gravity (physics.c:287, 0.0035651792 wu per tick squared); the line from its position to position + velocity is traced.
 * A hit: the new position is the hit point + 0.05 x the plane normal (point_from_line3d). If the plane faces up (n.z > 0.7071) and the closing speed -dot(n, v) is under 0.05
 * the item rests: position = the hit point, velocity 0, at rest. Otherwise it bounces: v += n x (-1.4 x dot(n, v)) from the hit point. No hit: position + velocity.
 * Dreamcast differences: no angular velocity or alignment to the surface normal (the pickups have no orientation state), no impact sound or material effect, no rest on a
 * moving object (OpenCE's _item_on_object_bit), and every bounce takes the structure rule (OpenCE caps an object hit's reflection at 1.5; the port's trace does not name the
 * object). A placed item starts not at rest and drops to its floor on the first ticks (OpenCE placed items are objects created with the same update). */
#ifndef ITEM_PHYS_H
#define ITEM_PHYS_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

#define ITEM_GRAVITY 0.0035651792f      /* physics.c:287 global_gravity, wu per tick squared */
#define ITEM_REST_NZ 0.7071f            /* items.c: collision.plane.n.k > 0.7071 */
#define ITEM_REST_SPEED 0.05f           /* items.c: -dot(n, v) < 0.05 */
#define ITEM_LIFT 0.05f                 /* items.c: point_from_line3d(..., n, 0.05) */
#define ITEM_BOUNCE 1.4f                /* items.c: reflection = -1.4 x dot(n, v) */
#define ITEM_MAX_FALL_TICKS 300u        /* port guard: an item still falling after 10 s (no floor under it) stops where it is */

typedef struct { float vel[3]; uint16_t ticks; uint8_t at_rest, pad; } item_phys_t;

/* Traces a to b: 1 and the hit (fraction 0..1 along a..b, the plane normal facing a) when something is in the way, else 0. */
typedef int (*item_trace_fn)(void *ctx, const float a[3], const float b[3], float *fraction, float normal[3]);

static inline void item_phys_start(item_phys_t *s, const float vel[3]) {
    s->vel[0] = vel ? vel[0] : 0.0f; s->vel[1] = vel ? vel[1] : 0.0f; s->vel[2] = vel ? vel[2] : 0.0f;
    s->ticks = 0; s->at_rest = 0;
}

/* One pool slot (level.c pickups_physics_frame, F-PICKUP-STALE-PHYS): an empty slot forgets its id, so the same id dropped again (a revert or a reload: an actor's drop is
 * 0x10000 + its id) starts a new fall instead of keeping the old drop's rest. OpenCE keeps the rest state per object (items.c item_update), a slot is no object. 1: (re)started. */
static inline int item_phys_slot(item_phys_t *s, uint32_t *slot_id, int occupied, uint32_t id, const float vel[3]) {
    if (!occupied) { *slot_id = 0; return 0; }
    if (*slot_id == id) return 0;
    *slot_id = id;
    item_phys_start(s, vel);
    return 1;
}

/* One tick. Returns 1 when the position moved. */
static inline int item_phys_tick(item_phys_t *s, float pos[3], item_trace_fn trace, void *ctx) {
    if (s->at_rest) return 0;
    if (++s->ticks > ITEM_MAX_FALL_TICKS) { s->at_rest = 1; s->vel[0] = s->vel[1] = s->vel[2] = 0.0f; return 0; }
    float v[3] = { s->vel[0], s->vel[1], s->vel[2] - ITEM_GRAVITY };
    const float to[3] = { pos[0] + v[0], pos[1] + v[1], pos[2] + v[2] };
    float f = 1.0f, n[3] = { 0.0f, 0.0f, 1.0f };
    if (!trace(ctx, pos, to, &f, n)) {
        pos[0] = to[0]; pos[1] = to[1]; pos[2] = to[2];
        s->vel[0] = v[0]; s->vel[1] = v[1]; s->vel[2] = v[2];
        return 1;
    }
    const float hit[3] = { pos[0] + v[0] * f, pos[1] + v[1] * f, pos[2] + v[2] * f };
    const float closing = -(shz_dot6f(n[0], n[1], n[2], v[0], v[1], v[2]));
    if (n[2] > ITEM_REST_NZ && closing < ITEM_REST_SPEED) {
        pos[0] = hit[0]; pos[1] = hit[1]; pos[2] = hit[2];
        s->vel[0] = s->vel[1] = s->vel[2] = 0.0f;
        s->at_rest = 1;
        return 1;
    }
    const float r = ITEM_BOUNCE * closing;   /* -1.4 x dot(n, v) */
    for (int k = 0; k < 3; k++) { s->vel[k] = v[k] + n[k] * r; pos[k] = hit[k] + n[k] * ITEM_LIFT; }   /* the bounce leaves from just off the surface (items.c pushes out of an embedded point) */
    return 1;
}

#endif

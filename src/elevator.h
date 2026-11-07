#ifndef ELEVATOR_H
#define ELEVATOR_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

/* The elevator rule: a machine with an elevator node carries the bipeds standing on it.
 *
 * OpenCE (units/bipeds.c :3003-3030 biped_update_physics, :4000-4010 biped_update_moving; devices/device_machines.c :304-345 machine_update): a biped whose collision this tick
 * touched a machine of an elevator definition (`never appears locked` + an elevator node) remembers it (biped.elevator_object_index) for 60 ticks after the last contact
 * (biped.elevator_ticks, so a jump or a fall off the platform keeps the ride); each tick the machine moves its elevator node, and every biped inside its bounding sphere that
 * remembers it is translated by the node's displacement (object_translate), whatever its own velocity: the biped never falls behind a platform that outruns gravity.
 *
 * Dreamcast: the same two halves, as plain data. The elevator machines are the platforms whose tag has _machine_is_elevator_bit (convert_campaign.py machine_row exports the tag's machine
 * flags in campaign_door_t.tag_flags bits 8..15, devices.c sets device_t.elevator); the node's displacement is the displacement of the platform box's centre between two poses (the
 * elevator node index is not exported: the box that moved most), and "touched this tick" is the body's feet standing on or inside the box's world bounds (level.c lift_contact). */

#define ELEVATOR_STICKY_TICKS 60   /* bipeds.c :4008 elevator_ticks = 60 */

typedef struct { int16_t device; int16_t ticks; } elevator_rider_t;   /* device -1: no elevator remembered */

static inline void elevator_clear(elevator_rider_t *r) { r->device = -1; r->ticks = 0; }

/* bipeds.c :4000-4010: touched -> remember the machine and restart the 60 ticks; not touched -> count them down, forget at 0. */
static inline void elevator_update(elevator_rider_t *r, int touched_device) {
    if (touched_device < 0) {
        if (r->ticks <= 0) r->device = -1;
        else --r->ticks;
    } else {
        r->device = (int16_t)touched_device;
        r->ticks = ELEVATOR_STICKY_TICKS;
    }
}

/* device_machines.c :333-340: a biped that remembers this machine is moved with it. */
static inline int elevator_carries(const elevator_rider_t *r, int device) { return device >= 0 && r->device == device; }

/* Feet (bottom of the lower sphere) on or inside the platform box's world bounds, xy widened by the body radius: the touch. */
static inline int elevator_touching(const float feet_bottom[3], float radius, const float world_lo[3], const float world_hi[3]) {
    return feet_bottom[0] >= world_lo[0] - radius && feet_bottom[0] <= world_hi[0] + radius &&
           feet_bottom[1] >= world_lo[1] - radius && feet_bottom[1] <= world_hi[1] + radius &&
           feet_bottom[2] >= world_lo[2] - 0.2f && feet_bottom[2] <= world_hi[2] + 0.35f;
}

/* THE d40 ENGINE PISTONS ONLY (F-LIFT-TOP-ONLY, #36; her rule 2026-11-06, then her order: "dozens of lifts, a few piston shafts: make the pistons a special case"; level.c lift_top_only). The six pistons
 * that retract to uncover the reactor cores have a box as tall as their travel, so the touch above took every unit beside, above or inside them. Halo: DCE DEPARTURE for those six (stricter than OpenCE
 * bipeds.c :3003-3030 / :4000-4010, which remember any collision contact with the machine): carried only while STANDING on the top, the sole (the ground under the body) within ELEVATOR_TOP_BELOW under
 * and ELEVATOR_TOP_ABOVE over the box's TOP, the centre over the top's footprint (xy widened by the body radius). Every other lift keeps elevator_touching. Leftover: a side or ceiling contact with a
 * piston that OpenCE might carry no longer carries.
 * The band under the top (Junior's lift table on d40: the piston head's own floor is 0.25 under the padded box top; Senior's d40e scan: the walkway 0.06-0.24 under the top within the radius
 * ring past the head): ELEVATOR_PISTON_BELOW with the centre over the head's own floor, ELEVATOR_TOP_BELOW over the rest of the padded box and the ring the body radius adds, so the head
 * carries and the walkway beside it never. The head floor (Lead's ruling, Senior's strip scan: ~550 walkway points 0.05-0.30 under the top inside the padded box, outside the head, on every piston):
 * ELEVATOR_PISTON_HEAD_X / _Y each side of the box's centre (the padded box is 0.325 wider each side in x, ~0.19 longer each end in y). */
#define ELEVATOR_TOP_BELOW 0.05f
#define ELEVATOR_PISTON_BELOW 0.30f
#define ELEVATOR_TOP_ABOVE 0.35f
#define ELEVATOR_PISTON_HEAD_X 0.5f
#define ELEVATOR_PISTON_HEAD_Y 4.7f
static inline int elevator_over(const float feet_bottom[3], float radius, const float world_lo[3], const float world_hi[3]) {   /* over the top's footprint */
    return feet_bottom[0] >= world_lo[0] - radius && feet_bottom[0] <= world_hi[0] + radius &&
           feet_bottom[1] >= world_lo[1] - radius && feet_bottom[1] <= world_hi[1] + radius;
}
static inline int elevator_over_head(const float feet_bottom[3], const float world_lo[3], const float world_hi[3]) {   /* over the head floor (never past the box) */
    const float hx = shz_fminf((world_hi[0] - world_lo[0]) * 0.5f, ELEVATOR_PISTON_HEAD_X), hy = shz_fminf((world_hi[1] - world_lo[1]) * 0.5f, ELEVATOR_PISTON_HEAD_Y);
    return shz_fabsf(feet_bottom[0] - (world_lo[0] + world_hi[0]) * 0.5f) <= hx && shz_fabsf(feet_bottom[1] - (world_lo[1] + world_hi[1]) * 0.5f) <= hy;
}
/* how far under the top a piston rider's sole may be: ELEVATOR_PISTON_BELOW over the head floor, ELEVATOR_TOP_BELOW over the rest of the box and the radius ring; -1 not over it */
static inline float elevator_top_band(const float feet_bottom[3], float radius, const float world_lo[3], const float world_hi[3]) {
    if (elevator_over_head(feet_bottom, world_lo, world_hi)) return ELEVATOR_PISTON_BELOW;
    return elevator_over(feet_bottom, radius, world_lo, world_hi) ? ELEVATOR_TOP_BELOW : -1.0f;
}
static inline int elevator_top_touching(const float feet_bottom[3], float radius, const float world_lo[3], const float world_hi[3]) {
    const float below = elevator_top_band(feet_bottom, radius, world_lo, world_hi);
    return below >= 0.0f && feet_bottom[2] >= world_hi[2] - below && feet_bottom[2] <= world_hi[2] + ELEVATOR_TOP_ABOVE;
}
/* A remembered piston rider (the 60 tick memory: a jump keeps the ride, bipeds.c :4008) is carried only while still over the top's footprint and its sole not below the band: above is allowed, below or beside never. */
static inline int elevator_still_riding(const float feet_bottom[3], float radius, const float world_lo[3], const float world_hi[3]) {
    const float below = elevator_top_band(feet_bottom, radius, world_lo, world_hi);
    return below >= 0.0f && feet_bottom[2] >= world_hi[2] - below;
}

#endif

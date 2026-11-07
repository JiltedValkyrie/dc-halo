#ifndef ELEVATOR_H
#define ELEVATOR_H

#include <stdint.h>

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

/* STANDING ON the platform (her rule 2026-11-06, d40 The Maw: the six engine pistons that retract to uncover the reactor cores pulled the player along from above and from below). The box is as tall
 * as the piston's travel, so a bounds test took every unit beside, above or inside it. Halo: DCE DEPARTURE (stricter than OpenCE bipeds.c :3003-3030, which remembers any collision contact with the
 * machine): the SOLE of the foot (feet_bottom z, the ground under the body) within ELEVATOR_TOP_BELOW under and ELEVATOR_TOP_ABOVE over the box's TOP, the centre over the top's footprint (xy widened by the
 * body radius for a foot on the edge). Never the underside, never the sides or the lower part of a tall box. Leftover: a side or ceiling contact that OpenCE might carry no longer carries.
 * TOP_BELOW_IN (F-LIFT-TOP-ONLY, her c10 death 2026-11-06): the box top is the bounds top, a rim can stand over the floor; c10 lift_a's floor is 0.20 under it, so 0.05 never saw her standing. The deeper band holds
 * only with the centre INSIDE the box's own footprint: the ring the body radius adds keeps 0.05 (d40 piston heads: the walkway floor 0.10 under the top within 0.2 of the box end, host scan of d40e). */
#define ELEVATOR_TOP_BELOW 0.05f
#define ELEVATOR_TOP_BELOW_IN 0.25f
#define ELEVATOR_TOP_ABOVE 0.35f
static inline int elevator_over(const float feet_bottom[3], float radius, const float world_lo[3], const float world_hi[3]) {   /* over the top's footprint */
    return feet_bottom[0] >= world_lo[0] - radius && feet_bottom[0] <= world_hi[0] + radius &&
           feet_bottom[1] >= world_lo[1] - radius && feet_bottom[1] <= world_hi[1] + radius;
}
/* how far under the top a sole may be: TOP_BELOW_IN over the box itself, TOP_BELOW in the radius ring; -1 not over it */
static inline float elevator_below(const float feet_bottom[3], float radius, const float world_lo[3], const float world_hi[3]) {
    if (elevator_over(feet_bottom, 0.0f, world_lo, world_hi)) return ELEVATOR_TOP_BELOW_IN;
    return elevator_over(feet_bottom, radius, world_lo, world_hi) ? ELEVATOR_TOP_BELOW : -1.0f;
}
static inline int elevator_touching(const float feet_bottom[3], float radius, const float world_lo[3], const float world_hi[3]) {
    const float below = elevator_below(feet_bottom, radius, world_lo, world_hi);
    return below >= 0.0f && feet_bottom[2] >= world_hi[2] - below && feet_bottom[2] <= world_hi[2] + ELEVATOR_TOP_ABOVE;
}
/* A remembered rider (the 60 tick memory: a jump or a fall off the platform keeps the ride, bipeds.c :4008) is carried only while it is still over the top's footprint and its sole is not below the top:
 * above is allowed (the jump), below the top or beside the box never. */
static inline int elevator_still_riding(const float feet_bottom[3], float radius, const float world_lo[3], const float world_hi[3]) {
    const float below = elevator_below(feet_bottom, radius, world_lo, world_hi);
    return below >= 0.0f && feet_bottom[2] >= world_hi[2] - below;
}

#endif

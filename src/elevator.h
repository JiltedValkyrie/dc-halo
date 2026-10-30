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
 * Dreamcast: the same two halves, as plain data. The "elevator machines" are the machines whose tag name says lift or elevator (the ones convert_campaign.py gives a collider; the
 * tags' machine flags and elevator node index are not exported), the node's displacement is the displacement of the platform box's centre between two poses, and "touched this
 * tick" is the body's feet standing on or inside the box's world bounds (level.c lift_contact). */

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

#endif

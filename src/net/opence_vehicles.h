/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Native crossplay vehicles (XP_VEHICLES=1, default off; plan: docs/archive/multiplayer/XP_VEHICLES_20261110.md).
 * Pure and portable: no level state, no KOS. The level asks two things of it:
 * - which of the map's vehicles.bin placements a host's vehicle object is: OpenCE makes the map's vehicles at load at the
 *   same datum index on every machine (network_objects.c:6-21) and the host's create "finds them already there"; this
 *   client builds them from the create fact instead, so it picks the free placement of that vehicle tag nearest to the
 *   host's position (a respawned vehicle comes back at its placement, object_types.c object_types_place_all);
 * - what a player's unit state asks of a seat: the RIDING part names the vehicle object and the seat, and the client
 *   compares it with its own and sets it (network_distributed.c:2670-2690 -> network_objects.c:3273 network_objects_set_seat). */
#ifndef DCE_OPENCE_VEHICLES_H
#define DCE_OPENCE_VEHICLES_H
#include <stdint.h>
#include "opence_world.h"

#ifndef DCE_XP_VEHICLES
#define DCE_XP_VEHICLES 0
#endif

/* one vehicles.bin placement, as the picker needs it: the vehicle tag of its palette type and where it stands */
typedef struct { uint32_t vehi_tag; float pos[3]; } opence_vehicle_place_t;

#define OPENCE_VEHICLE_PICK_RADIUS 6.0f   /* wu: a host vehicle farther than this from every free placement of its tag is still taken by the nearest
                                           * (a create fact for a vehicle already driven away: a client that joins late), never refused */
/* Placement i as the picker sees it: 1 and *out filled when it is usable and free (no vehicle on it yet), 0 to skip it. The level reads
 * vehicles.bin through it, so no copy of the placements is made (the game-thread stack held a 64-entry table, 1 KB, before). */
typedef int (*opence_vehicle_place_fn)(void *context, unsigned i, opence_vehicle_place_t *out);
/* The placement for a host vehicle of tag vehi_tag at pos: the nearest usable, free one of that tag among placements 0..count-1, -1 when none
 * is. Placements past 64 are never taken. */
int opence_vehicle_pick(unsigned count, uint32_t vehi_tag, const float pos[3], opence_vehicle_place_fn place, void *context);

/* The seat a unit state asks for. Returns:
 *  1  riding: *object = the world binding of the vehicle (built, kind VEHICLE), *seat = the host's seat;
 *  0  on foot (no RIDING part, or the host's NONE vehicle);
 * -1  riding a vehicle this client has no built copy of (dropped, unknown, another kind) or a bad seat: keep what it has (the host's next state
 *     says again; native network_objects_set_seat returns without a change in the same cases, network_objects.c:3326-3336). */
int opence_vehicle_riding(const opence_world_t *w, const opence_unit_state_t *u, const opence_world_object_t **object, int *seat);

/* The seat step of one unit, as the DC-to-DC guest's (mp_net_vehicles.h mp_nv_seat_step): here = its seat in this vehicle (-1 none),
 * want = the host's (-1 none). A seat change is a leave, then an enter on a later state. */
enum { OPENCE_VEHICLE_KEEP = 0, OPENCE_VEHICLE_ENTER, OPENCE_VEHICLE_LEAVE };
static inline int opence_vehicle_seat_step(int here, int want, int in_other_vehicle, int dead) {
    if (here >= 0 && here != want) return OPENCE_VEHICLE_LEAVE;
    if (want >= 0 && here < 0 && !in_other_vehicle && !dead) return OPENCE_VEHICLE_ENTER;
    return OPENCE_VEHICLE_KEEP;
}

/* Leaving a seat (owner 2026-11-10: "I fell out of the world when the car flipped"): the seat's pose is no place to stand (a flipped Warthog's seat is
 * under the ground). The own unit holds still until the host's next placed unit state, takes that position whole, then walks again; a host that
 * sends none within OPENCE_VEHICLE_EXIT_TICKS lets it go (the ordinary prediction correction takes over). */
#define OPENCE_VEHICLE_EXIT_TICKS 60u
typedef struct { uint8_t pending; uint32_t since; } opence_vehicle_exit_t;
static inline void opence_vehicle_exit_begin(opence_vehicle_exit_t *e, uint32_t tick) { e->pending = 1; e->since = tick; }
/* 1: hold the unit still this tick */
static inline int opence_vehicle_exit_hold(opence_vehicle_exit_t *e, uint32_t tick) {
    if (e->pending && tick - e->since > OPENCE_VEHICLE_EXIT_TICKS) e->pending = 0;
    return e->pending;
}
/* A unit state arrived: 1 when its position must be taken whole (pending and placed); clears pending */
static inline int opence_vehicle_exit_take(opence_vehicle_exit_t *e, int placed) {
    if (!e->pending || !placed) return 0;
    e->pending = 0;
    return 1;
}

/* A host object state's pose for a vehicle (kind 6 / rebuilt kind 100): OpenCE object.position is the centre of mass (vehicle.h vehicle_t.com),
 * axes /32767, velocity /1024 wu a tick (opence_distributed.h). 0 for a degenerate frame (kept as it was). */
typedef struct { float com[3], forward[3], up[3], vel[3]; uint8_t at_rest, dead; } opence_vehicle_pose_t;
/* The level's XPVEH serial rows (a create, a delete, a seat left) are host-driven: a host that makes and deletes vehicles in a loop would
 * print a row per fact. OPENCE_VEHICLE_LOG_ROWS rows a match, then one row saying the rest are not shown. 1: print the row, 2: print the
 * "not shown" row instead, 0: print nothing. */
#define OPENCE_VEHICLE_LOG_ROWS 48u
typedef struct { uint16_t rows; } opence_vehicle_log_t;
static inline int opence_vehicle_log(opence_vehicle_log_t *l) {
    if (l->rows > OPENCE_VEHICLE_LOG_ROWS) return 0;
    return ++l->rows <= OPENCE_VEHICLE_LOG_ROWS ? 1 : 2;
}
#define OPENCE_VEHICLE_VEL_MAX 32.0f   /* wu a tick: an object state's velocity range (int16 / 1024); a create past it is refused */
int opence_vehicle_pose_of_state(const opence_object_state_t *s, opence_vehicle_pose_t *out);
int opence_vehicle_pose_of_change(const opence_object_change_t *c, opence_vehicle_pose_t *out);
#endif

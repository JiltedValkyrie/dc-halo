/* The world state of a campaign save that is neither the script nor the player (docs/archive/feature/SAVEGAME.md): the devices and device groups that differ from the scenario's start, and the
 * vehicle table (vehicles spec F11, work item H). Pure and host tested (tests/save_world_test.c, tests/checkpoint_route_test.c); src/level.c save_build / save_apply call these and
 * hold the data. savegame.c knows only the plain rows (save_device_t, save_group_t, save_vehicle_t).
 *
 * OpenCE: saved games/game_state.c game_state_save_to_persistent_storage writes the whole game state image, objects and device groups included; a revert of it restores every vehicle bit
 * for bit (objects/objects.c object_header_data is a game state data array). The port cannot keep an image on a VMU (30 blocks), so it keeps the part that decides play. */
#ifndef HALO_SAVE_WORLD_H
#define HALO_SAVE_WORLD_H

#include "devices.h"
#include "savegame.h"
#include "vehicle.h"

/* now: the device state to keep; scenario: the freshly loaded scenario state (devices_load_scenario). The rows that differ from the scenario are written (position, power, machine flags;
 * a group's value and changed-once flags), s->device_count / s->group_count set. */
void save_world_capture_devices(save_t *s, const devices_t *now, const devices_t *scenario);
/* d is a freshly loaded scenario (devices_load_scenario); the saved differences are put over it. Rows past the group or device tables are ignored. */
void save_world_apply_devices(devices_t *d, const save_t *s);

/* The created vehicles of the table, the player's seat (kind 1) and the marines walking to a seat (s->board). spawn_of_slot[k] is the campaign spawn id of the unit in actor slot k, -1 for none (a rider that only knows its actor slot is saved by spawn id, the
 * slots do not survive a load). Sets s->vehicle_count and s->board_count. */
void save_world_capture_vehicles(save_t *s, const vehicles_t *vs, const int32_t *spawn_of_slot, unsigned slots);
/* Rebuilds the table from the rows: every row whose placement still has the saved type, riders reserved by spawn id (vehicle_ride_bind binds them once the units are resident), the player in his seat, the boarding walks, cargo
 * links kept only when both ends came back. Returns the number of vehicles restored. */
int save_world_apply_vehicles(vehicles_t *vs, const save_t *s, const vehicle_defs_t *defs);
/* The slot and seat the table holds the player in (1), or 0: a Continue seats him there (level.c save_apply sets checkpoint.vehicle_seat_slot / vehicle_seat). */
int save_world_player_seat(const vehicles_t *vs, int *slot, int *seat);

#endif

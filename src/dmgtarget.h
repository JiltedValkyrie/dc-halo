/* Damageable invisible scenery bipeds: d40's enc5_1 "invisible damage detector" (levels\d40\devices\invisible_collision_object, 8 of them, one or two per oven manifold).
 * OpenCE: a scenario biped with a collision model of 125 body vitality and no shield; weapons and blasts damage it like any object (objects/damage.c), the script reads
 * unit_get_health (units/unit_scripting_commands.c:171) and destroys the manifold at health <= 0.1; object_cannot_take_damage / object_can_take_damage switch it
 * (hs_library_external.c). The port keeps no unit for it: it is a sphere of the biped's bounding sphere (radius 0.6 wu at its origin) with a body vitality, offered to the combat
 * world beside the vehicles (level.c vehicle_combat_ops: ids VEHICLE_MAX ..).
 *
 * campaign/targets.bin (tools/assets/convert_campaign.py DAMAGE_TARGETS), little endian:
 *   'DCDT', u32 version 1, u32 count; count x 32 { u32 object name; f32 pos[3]; f32 radius; f32 max_body_vitality; u32 flags; u32 spare }  (flags bit 0: starts unable to take damage)
 * The state (vitality, can-take-damage) is not in a checkpoint: a reverted or reloaded level starts the targets whole (dmgt_load). */
#ifndef HALO_DMGTARGET_H
#define HALO_DMGTARGET_H
#include <stdint.h>

#define DMGT_MAX 16

int dmgt_load(const char *path);                     /* 0 ok (count targets), -1 missing or bad (no targets) */
int dmgt_count(void);
/* The nearest target on from + dir * [0, max_dist] (dir unit), grown by radius: its index, the distance and the surface normal; -1 none. */
int dmgt_ray(const float from[3], const float dir[3], float max_dist, float radius, float *dist, float normal[3]);
float dmgt_distance(int index, const float point[3]);  /* the distance from the point to the sphere surface (0 inside); -1 when the target cannot take damage or is gone */
float dmgt_max_body(int index);                      /* the collision model's maximum body vitality; 0: never hurt */
/* Body loss as a fraction of the maximum (the vehicle ops' damage()): 1 when it depleted the body. 0 when the target cannot take damage. */
int dmgt_damage(int index, float fraction);
/* unit_get_health: -1 when no target has this object name, 0 once depleted, else the body vitality 0..1 in thousandths (1000 whole). */
int dmgt_health_milli(uint32_t name);
void dmgt_set_damageable(uint32_t name, int on);     /* object_can_take_damage (1) / object_cannot_take_damage (0) */
int dmgt_has(uint32_t name);
#endif

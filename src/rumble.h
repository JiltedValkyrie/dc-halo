/* OpenCE player_rumble.c impulse timing adapted to one Dreamcast Jump Pack motor. */
#ifndef HALO_RUMBLE_H
#define HALO_RUMBLE_H

#include <stdint.h>

void rumble_init(void);
void rumble_impulse(float low_scale, float low_duration, short low_transition,
                    float high_scale, float high_duration, short high_transition);
/* Source is an actor-variant tag index, or GP_DAMAGE_SOURCE_FRAG_GRENADE. */
void rumble_player_damage(uint32_t source, float effect_scale);
void rumble_scripted_values(float low_motor, float high_motor);
void rumble_scripted_start(float maximum_intensity, float attack_time);
void rumble_scripted_stop(float duration);
float rumble_scripted_scale(void);   /* the ramped 0..1 intensity of the scripted player effect: scales the rumble and the camera shake alike */
void rumble_update(float dt);
void rumble_clear(void);
void rumble_shutdown(void);

#endif

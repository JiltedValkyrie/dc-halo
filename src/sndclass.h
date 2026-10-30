/* Sound class gains (hs sound_class_set_gain). OpenCE sound/sound_classes.c: 51 classes (sound_class_names[]), each with a gain and a desired gain; sound_class_set_gain(name, gain, ticks)
 * sets the desired gain (pinned 0..1) of EVERY class whose name contains `name` (strstr, so "vehicle" is vehicle_collision and vehicle_engine, "" every class) and the number of ticks
 * to reach it; sound_classes_update (30 Hz) moves the gain linearly: gain += ticks_elapsed / ticks_left * (desired - gain). game_engine.c:4863 uses it for the countdown ducking.
 * The port multiplies the gain into EVERY sound sfx.c plays (one shots in sfx_play_entry, loops in sfx_loop_update, by entries[].flags >> 8 = the class index), once. */
#ifndef HALO_SNDCLASS_H
#define HALO_SNDCLASS_H
#define SNDCLASS_COUNT 51
#define SNDCLASS_VEHICLE_ENGINE 23   /* sound_class_names[23] */

void sndclass_reset(void);                                    /* every gain 1 (a new map / a revert) */
void sndclass_set_gain(const char *name, float gain, int ticks);
void sndclass_update(unsigned ticks);                         /* sound_classes_update(ticks): the interpolation */
void sndclass_frame(float dt);                                /* once per rendered frame (level.c ambient_frame): real seconds -> 30 Hz steps -> sndclass_update */
void sndclass_save(float out[SNDCLASS_COUNT]);                /* the desired gains: a baked scene saves them at its start ... */
void sndclass_restore(const float in[SNDCLASS_COUNT], int ticks);   /* ... and gives them back over `ticks` at its end (the campaign script's own mutes survive the scene) */
/* sound_classes_update(ticks): the interpolation */
float sndclass_gain(unsigned cls);                            /* the class's gain now (1 for an index out of range) */
const char *sndclass_name(unsigned cls);                      /* OpenCE's name, "" for an unused slot or out of range */
#endif

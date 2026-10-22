#ifndef DCE_SPATIAL_H
#define DCE_SPATIAL_H

/* The law OpenCE plays a spatialized mono sound with, from the camera: DirectSound 3D inverse distance, rolloff 1, the maximum distance FLT_MAX
 * (sound/sound_manager.c update_channel_for_impulse_sound :2361-2363; port/linux/src/dsound_sdl.c distance_attenuation :330-340, spatialize :345-399).
 * fade = minimum / d beyond the minimum distance (1 inside). pan 0..255 (128 centre) = the side component over the horizontal one in the listener frame,
 * shrunk inside the minimum distance and by 0.75, as AICA pan (equal power in OpenCE: the centre is 3 dB down there, not here). Returns the distance
 * from the eye to the point (the caller's maximum distance test, sound_manager.c source_audible :3263-3314). forward and right are the listener's unit axes. */
float spatial_gains(const float eye[3], const float forward[3], const float right[3], const float point[3], float minimum, float *fade, int *pan);

#endif

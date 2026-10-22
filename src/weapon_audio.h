#ifndef HALO_WEAPON_AUDIO_H
#define HALO_WEAPON_AUDIO_H
/* One resident player charge voice. No CD reads during gameplay. */
void weapon_audio_load(void);
void weapon_audio_silence(void);
void weapon_audio_update(int charging, int began, unsigned start_sound, float dt);
#endif

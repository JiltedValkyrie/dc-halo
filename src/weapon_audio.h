#ifndef HALO_WEAPON_AUDIO_H
#define HALO_WEAPON_AUDIO_H
/* One resident player weapon loop voice (charge, or PC flamethrower fire/pilot). No CD reads. */
void weapon_audio_load(void);
void weapon_audio_silence(void);
void weapon_audio_update(int charging, int began, unsigned start_sound, float dt);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
void weapon_audio_flame_update(int holding, int firing, int pilot_on, unsigned light_sound, float dt);
#endif
#endif

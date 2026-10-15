#ifndef DCE_AUDIO_H
#define DCE_AUDIO_H
#include "menu.h"
void audio_init(void);
void audio_shutdown(void);   /* stops the music and the sound stream so another user of the AICA stream (the opening cutscene) can run; audio_init() again afterwards */
void audio_update(const menu_t *menu, menu_sound_t event);
void audio_poll(void);
int audio_music_ready(void);
#endif

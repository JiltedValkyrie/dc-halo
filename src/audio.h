#ifndef DCE_AUDIO_H
#define DCE_AUDIO_H
#include "menu.h"
void audio_init(void);
void audio_update(const menu_t *menu, menu_sound_t event);
int audio_music_ready(void);
#endif

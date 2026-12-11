#include "weapon_audio.h"
#include "sfx.h"
#include <stdint.h>
#include "dce_mem.h"

static int loop_channel = -1, start_channel = -1;
static uint32_t loop_entry = UINT32_MAX;
static float start_left;

void weapon_audio_silence(void) {
    if (start_channel >= 0 && start_left > 0) sfx_stop(start_channel);
    sfx_loop_kill(loop_channel);
    loop_channel = start_channel = -1;
    start_left = 0;
}

void weapon_audio_load(void) {
    weapon_audio_silence();
    loop_entry = UINT32_MAX;
    sfx_block_t b;
    if (sfx_block_find("wpncharge", &b) >= 0 && b.loop && b.count == 1 &&
        sfx_preload_block(b.first, b.count) == 1) loop_entry = b.first;
}

/* OpenCE objects.c attachments_new -> game_looping_sound_new -> sound_manager.c
 * update_channel_for_looping_sound: start, then loop until primary charged falls to zero.
 * One mono AICA voice replaces the positional attachment for the player's held weapon. */
void weapon_audio_update(int charging, int began, unsigned start_sound, float dt) {
    /* Expire our one-shot handle before any stop: the AICA round robin may reuse it. */
    if (start_left > 0) {
        start_left -= dt;
        if (start_left <= 0) { start_left = 0; start_channel = -1; }
    }
    if (!charging) { weapon_audio_silence(); return; }
    if (began) {
        weapon_audio_silence();
        start_channel = sfx_play(start_sound, 200, 128);
        if (start_channel >= 0) start_left = sfx_duration_ms(start_sound) * 0.001f;
    }
    if (start_left <= 0 && loop_channel < 0 && loop_entry != UINT32_MAX)
        loop_channel = sfx_loop_start(loop_entry, 200, 128);
}

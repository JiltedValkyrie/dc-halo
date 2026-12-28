#include "weapon_audio.h"
#include "sfx.h"
#include <stdint.h>
#include "dce_mem.h"

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
enum { WPN_LOOP_NONE, WPN_LOOP_CHARGE, WPN_LOOP_FLAME, WPN_LOOP_PILOT };

static int loop_channel = -1, fading_channel = -1, start_channel = -1;
static int loop_kind = WPN_LOOP_NONE, start_kind = WPN_LOOP_NONE, flame_was_pilot = 0;
static uint32_t loop_entry = UINT32_MAX;
static uint32_t flame_entry = UINT32_MAX, pilot_entry = UINT32_MAX;
static float start_left, flame_fade_t;

static void stop_start_clip(void) {
    if (start_channel >= 0 && start_left > 0.0f) sfx_stop(start_channel);
    start_channel = -1;
    start_kind = WPN_LOOP_NONE;
    start_left = 0.0f;
}

static void tick_start_clip(int owner, float dt) {
    if (start_kind == owner && start_left > 0.0f) {
        start_left -= dt;
        if (start_left <= 0.0f) {
            start_left = 0.0f;
            start_channel = -1;
            start_kind = WPN_LOOP_NONE;
        }
    }
}

static void kill_fading(void) {
    if (fading_channel >= 0) sfx_loop_kill(fading_channel);
    fading_channel = -1;
    flame_fade_t = 0.0f;
}

static void kill_active_loop(void) {
    if (loop_channel >= 0) sfx_loop_kill(loop_channel);
    loop_channel = -1;
    loop_kind = WPN_LOOP_NONE;
}

void weapon_audio_silence(void) {
    stop_start_clip();
    kill_fading();
    kill_active_loop();
    flame_was_pilot = 0;
}

static uint32_t preload_loop_block(const char *name) {
    sfx_block_t b;
    if (sfx_block_find(name, &b) >= 0 && b.loop && b.count == 1 &&
        sfx_preload_block(b.first, b.count) == 1) return b.first;
    return UINT32_MAX;
}

void weapon_audio_load(void) {
    weapon_audio_silence();
    loop_entry = preload_loop_block("wpncharge");
    flame_entry = preload_loop_block("wpnflame");
    pilot_entry = preload_loop_block("wpnpilot");
}

/* OpenCE objects.c attachments_new -> game_looping_sound_new -> sound_manager.c
 * update_channel_for_looping_sound: start, then loop until primary charged falls to zero.
 * One mono AICA voice replaces the positional attachment for the player's held weapon. */
void weapon_audio_update(int charging, int began, unsigned start_sound, float dt) {
    /* Expire our one-shot handle before any stop: the AICA round robin may reuse it. */
    tick_start_clip(WPN_LOOP_CHARGE, dt);
    if (!charging) {
        if (loop_kind == WPN_LOOP_CHARGE) {
            if (start_kind == WPN_LOOP_CHARGE) stop_start_clip();
            kill_active_loop();
        }
        return;
    }
    if (began) {
        weapon_audio_silence();
        start_channel = sfx_play(start_sound, 200, 128);
        if (start_channel >= 0) {
            start_left = sfx_duration_ms(start_sound) * 0.001f;
            start_kind = WPN_LOOP_CHARGE;
        }
        loop_kind = WPN_LOOP_CHARGE;
    } else if (loop_kind != WPN_LOOP_CHARGE) {
        kill_fading();
        kill_active_loop();
        loop_kind = WPN_LOOP_CHARGE;
    }
    if (start_left <= 0.0f && loop_channel < 0 && loop_entry != UINT32_MAX) {
        kill_fading();
        loop_channel = sfx_loop_start(loop_entry, 200, 128);
        loop_kind = WPN_LOOP_CHARGE;
    }
}

/* Halo CE Retail PC Flamethrower lsnd attachments (fire_ft gain 0.5 + light_ft start/idle),
 * sharing the single weapon_audio loop slot so SFX_MAX_LOOPS (10) is never exceeded. */
void weapon_audio_flame_update(int holding, int firing, int pilot_on,
                               unsigned light_sound, float dt) {
    tick_start_clip(WPN_LOOP_PILOT, dt);
    if (flame_fade_t > 0.0f) {
        flame_fade_t -= dt;
        if (flame_fade_t <= 0.0f) { flame_fade_t = 0.0f; fading_channel = -1; }
    }
    if (!holding) {
        if (loop_kind == WPN_LOOP_FLAME || loop_kind == WPN_LOOP_PILOT) kill_active_loop();
        if (fading_channel >= 0) kill_fading();
        if (start_kind == WPN_LOOP_PILOT) stop_start_clip();
        flame_was_pilot = 0;
        return;
    }
    if (firing) {
        kill_fading();
        if (loop_kind != WPN_LOOP_FLAME) {
            kill_active_loop();
            stop_start_clip();
            if (flame_entry != UINT32_MAX) {
                loop_channel = sfx_loop_start(flame_entry, 128, 128);
                if (loop_channel >= 0) loop_kind = WPN_LOOP_FLAME;
            }
        }
        flame_was_pilot = 1;
        return;
    }
    if (pilot_on) {
        if (!flame_was_pilot) {
            flame_was_pilot = 1;
            if (light_sound != UINT32_MAX) {
                stop_start_clip();
                start_channel = sfx_play(light_sound, 200, 128);
                if (start_channel >= 0) {
                    start_left = sfx_duration_ms(light_sound) * 0.001f;
                    start_kind = WPN_LOOP_PILOT;
                }
            }
        }
        if (loop_kind == WPN_LOOP_FLAME) {
            sfx_loop_stop(loop_channel);   /* 0.1 s fade-out matching fire_ft track flags */
            fading_channel = loop_channel;
            loop_channel = -1;
            loop_kind = WPN_LOOP_NONE;
            flame_fade_t = 0.12f;
        }
        if (loop_kind == WPN_LOOP_NONE && flame_fade_t <= 0.0f && start_left <= 0.0f &&
            pilot_entry != UINT32_MAX) {
            loop_channel = sfx_loop_start(pilot_entry, 220, 128);
            if (loop_channel >= 0) loop_kind = WPN_LOOP_PILOT;
        }
        return;
    }
    /* Holding flamethrower with no pilot (empty, reloading, or overheated). */
    if (loop_kind == WPN_LOOP_FLAME) {
        sfx_loop_stop(loop_channel);
        fading_channel = loop_channel;
        loop_channel = -1;
        loop_kind = WPN_LOOP_NONE;
        flame_fade_t = 0.12f;
    } else if (loop_kind == WPN_LOOP_PILOT) {
        kill_active_loop();
    }
    if (start_kind == WPN_LOOP_PILOT) stop_start_clip();
    flame_was_pilot = 0;
}
#else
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
#endif

/* HUD warning sounds: the unit HUD's flag word and the per-flag player (OpenCE hud_unit.c:399 hud_play_unit_sounds, hud_sounds.c:55
 * hud_play_sound). Portable (no KOS): hud_game.c wires the callbacks to sfx.c. Behaviour and departures: docs/archive/feature/HUD.md. */
#ifndef HALO_HUD_SOUND_H
#define HALO_HUD_SOUND_H

#include <stdint.h>

/* a10's ui\\hud\\cyborg unhi sounds block: flag bit -> snd! tag. 1 shield recharging, 2 shield damage (impulse), 4 shield low,
 * 8 shield empty, 16 health low. Bit numbers below are indexes into the arrays (flag value = 1 << bit). */
#define HUD_SOUND_COUNT 5
#define HUD_SOUND_IMPULSE 1   /* bit of shield_hit: a snd! impulse; the other four are lsnd loops */
extern const uint32_t hud_sound_default_tags[HUD_SOUND_COUNT];   /* a10's */
extern uint32_t hud_sound_tags[HUD_SOUND_COUNT];   /* a10's by default; set per map from map.bin (hud_sound_set_tags) */
void hud_sound_set_tags(const uint32_t tags[HUD_SOUND_COUNT]);

/* Dreamcast mix volumes (0..255): NOT tag data, see docs/archive/feature/HUD.md. */
#define HUD_SND_VOL_HIT 200
#define HUD_SND_VOL_LOOP 180
#define HUD_SND_VOL_HEART 220

typedef struct {
    int visible;                    /* a living unit with a HUD (hud.c:1433) */
    int dead;
    int hide_all, hide_shield, hide_health;   /* script hide bits: show_hud false, scripted_hud_show_shield / health false */
    int shield_charging;            /* _object_shield_charging_bit */
    float shield, health;           /* vitality */
    float last_shield;              /* hud_state_t.last_shield, after hud_unit_update: the held memory; -1 none */
} hud_sound_in_t;

/* The flag word (1 << bit). hud_unit.c:435-468, the five flags a10's block uses. */
uint32_t hud_sound_flags(const hud_sound_in_t *in);

typedef struct {
    void *user;
    int (*play)(void *user, uint32_t tag, int volume);   /* starts a clip, returns its channel or -1 */
    void (*stop)(void *user, int chan);
    uint32_t (*duration_ms)(void *user, uint32_t tag);
} hud_sound_io_t;

typedef struct {
    uint32_t flags_last;            /* hud_state->sound_flags: the bits whose sound has been started */
    int next_tick[HUD_SOUND_COUNT]; /* a loop's next re-trigger tick (= the tick its current clip ends) */
    int chan[HUD_SOUND_COUNT];      /* the channel of its current clip, -1 none */
    int tick;                       /* last tick passed to hud_sound_update */
} hud_sound_t;

void hud_sound_reset(hud_sound_t *s);   /* no sound known: does not stop anything (hud_sound_stop_loops first) */
/* hud_play_sound: start sounds for newly set flags, re-trigger loops each clip length, stop a loop when its flag clears. */
void hud_sound_update(hud_sound_t *s, const hud_sound_io_t *io, uint32_t flags, int ticks);
/* Stops every loop clip that should still be playing (level exit, reset, pause to menu). Impulses are left to finish, as OpenCE. */
void hud_sound_stop_loops(hud_sound_t *s, const hud_sound_io_t *io);

#endif

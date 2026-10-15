/* In-game HUD: OpenCE HUD tags (hud_layout.c) drawn as PVR quads from the bitmaps.pak HUD sheets.
 * Behaviour source and every departure: docs/HUD.md. */
#ifndef HALO_HUD_GAME_H
#define HALO_HUD_GAME_H

#include <stdint.h>
#include "hud_sound.h"

enum { HUD_UNIT_VALID = 1, HUD_UNIT_ENEMY = 2, HUD_UNIT_FIRING = 4 };

/* Script flags (OpenCE hud_scripted_globals->show_hud, scripted_hud_show_crosshair/health/shield/motion_sensor and the blink flags). */
enum { HUD_PIECE_CROSSHAIR = 1, HUD_PIECE_HEALTH = 2, HUD_PIECE_SHIELD = 4, HUD_PIECE_MOTION = 8, HUD_PIECE_ALL = 16 };

#include "controls.h"
typedef struct {
    const controls_map_t *controls;   /* the current scheme's bindings: help text names the player's own buttons */
    uint8_t hide, blink;         /* HUD_PIECE_* bits: hidden pieces, blinking pieces (HUD_PIECE_ALL in hide is show_hud false) */
    int visible;                 /* a living unit with a HUD (campaign, not dead); script show_hud false arrives as HUD_PIECE_ALL in `hide` */
    int ticks;                   /* game time, 30 Hz (OpenCE game_time_get) */
    /* current weapon (weapon_t) */
    int weapon_kind;             /* WPN_PISTOL / WPN_RIFLE; -1 none */
    int mag, mag_capacity, reserve, reloading, can_fire;
    int trigger_held, throw_held, throw_pending;
    /* unit */
    float shield, health;        /* vitality 0..1 */
    int dead;
    int shield_charging;         /* the shield is recharging (hurt delay over, below full): hud_unit.c's shield_recharging sound flag */
    int grenades;
    int light_on;                /* flashlight power reached 1 (hud_unit.c:879; level.c flashlight_meter) */
    /* aiming */
    float autoaim_level;         /* 1.0: target locked (crosshair state aim) */
    float target_distance, target_height;   /* metres, valid while locked */
    int zoom_level;              /* -1 not zoomed */
    /* motion sensor */
    int motion_sensor;           /* draw the tracker panel */
    float eye[3], right[3], forward[3], up[3], yaw;
    int unit_count;
    const float (*unit_pos)[3];  /* actor positions (feet) and heights are folded in by the caller: the body centre */
    const uint8_t *unit_flags;   /* HUD_UNIT_* per actor */
} hud_frame_t;

/* Scale applied to x about the screen centre (video widescreen squeeze, as level.c rect()). */
void hud_game_set_aspect(float squeeze);
/* Video option HUD MARGIN, 0..3: 0, 12, 24 or 36 pixels from the left and right edges and 0, 9, 18 or 27 from the top and bottom
 * (a 4:3 TV overscans; OpenCE places the HUD at its tag offsets from the very edge). */
void hud_game_set_margin(int level);
/* Loads the HUD tags and sprite tables from /cd/a10 on first use. Returns 0 when ready. */
int hud_game_ready(void);
void hud_game_release(void);
/* Updates the OpenCE HUD state and queues its quads. Call inside the translucent list. */
void hud_game_frame(const hud_frame_t *frame);
/* The sound tags hud_game_frame plays (preload them before the first frame): ui\hud\cyborg unhi sounds block. */
#define hud_game_sound_tags hud_sound_tags   /* five tags by flag bit, hud_sound.c */
/* Stops the looping warning sounds (pause to menu, level exit); hud_game_reset and hud_game_release do this too. */
void hud_game_silence(void);
/* Next frame starts a fresh weapon/crosshair state (level start, respawn). */
void hud_game_reset(void);

/* Help message of the level's hmt tag (script hud_show_help_text), by name; NULL clears. */
void hud_game_help(const char *name);
/* hud item message text, formatted with the quantity when it takes a %d (hud_add_item_message). index: hud_item_messages string. */
void hud_game_item(int string_index, int quantity, int ticks);
/* A hit on the player from `source` (the damage arrows). */
void hud_game_hit(int ticks, const float source[3], const float eye[3], const float right[3], const float forward[3], const float up[3]);
/* scripted_hud_messages_clear: the log and the help text go (checkpoints do this before their own message). */
void hud_game_clear(void);
/* Objective line (port addition: OpenCE's a10 hudg gives the objective message no up time, so OpenCE draws none). */
void hud_game_objective(const char *text);

#endif

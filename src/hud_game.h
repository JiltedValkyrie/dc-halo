/* In-game HUD: OpenCE HUD tags (hud_layout.c) drawn as PVR quads from the bitmaps.pak HUD sheets.
 * Behaviour source and every departure: docs/archive/feature/HUD.md. */
#ifndef HALO_HUD_GAME_H
#define HALO_HUD_GAME_H

#include <stdint.h>
#include "hud_sound.h"
#include "hud_layout.h"

#define HUD_MAX_NAV 4   /* MAXIMUM_NUMBER_OF_NAV_POINTS */

enum { HUD_UNIT_VALID = 1, HUD_UNIT_ENEMY = 2, HUD_UNIT_FIRING = 4, HUD_UNIT_SELF = 8 };   /* SELF: the player's own unit (motion_sensor.c blip_type_get, the orange blip) */
#define HUD_UNIT_SIZE_SHIFT 4   /* bits 4-5 of a unit flag: the unit tag's `motion sensor blip size` (0 medium, 1 small, 2 large: motion_sensor.c :128-130) */
#define HUD_SENSOR_UNITS 80   /* actors (32) + vehicles (36) + the player: motion_sensor.c :387 scans every unit */

/* Script flags (OpenCE hud_scripted_globals->show_hud, scripted_hud_show_crosshair/health/shield/motion_sensor and the blink flags). */
enum { HUD_PIECE_CROSSHAIR = 1, HUD_PIECE_HEALTH = 2, HUD_PIECE_SHIELD = 4, HUD_PIECE_MOTION = 8, HUD_PIECE_ALL = 16 };

#include "controls.h"
typedef struct {
    const controls_map_t *controls;   /* the current scheme's bindings: help text names the player's own buttons */
    int keyboard_mouse;             /* fixed UI accept/back labels follow the selected scheme */
    uint8_t hide, blink;         /* HUD_PIECE_* bits: hidden pieces, blinking pieces (HUD_PIECE_ALL in hide is show_hud false) */
    int visible;                 /* a living unit with a HUD (campaign, not dead); script show_hud false arrives as HUD_PIECE_ALL in `hide` */
    int ticks;                   /* game time, 30 Hz (OpenCE game_time_get) */
    /* current weapon (weapon_t) */
    int weapon_kind;             /* WPN_PISTOL / WPN_RIFLE; -1 none */
    int mag, mag_capacity, reserve, reloading, can_fire;
    float heat, age;
    int overheated;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    /* dual wield: the gun in the left hand and its counter (off_active 0: none) */
    int off_active;
    int off_kind;
    int off_mag;
    int off_mag_capacity;
    int off_reserve;
    int off_overheated;
    float off_heat;
    float off_age;
    int back_kind;               /* the carried gun in neither hand (backpack icon), -1 none */
    int team_game;               /* a team match: the Halo 2 HUD's game engine bits */
#endif
    int trigger_held, throw_held, throw_pending;
    /* unit */
    float shield, health;        /* vitality 0..1 */
    int dead;
    int shield_charging;         /* the shield is recharging (hurt delay over, below full): hud_unit.c's shield_recharging sound flag */
    int grenades, grenades_total;   /* the selected type's count; the count of every type (hud_weapon.c threw_with_no_grenade tests all of them) */
    int veh_weapon;   /* the weapon record + 1 of the vehicle gun the player works from a gunner seat (hud_weapon.c :1913-2090: the HUD is the vehicle weapon's), 0 none; mag / heat / overheated describe it */
    int seat_no_crosshair;   /* hud_weapon.c :2010-2090 hud_render_weapon_interface: seated with no weapon in hand, a unit that carries weapons gets no default crosshair (seat_disallows_hud) */
    int grenade_hidden;   /* hud_weapon.c:584 render_grenade_hud: weapon_prevents_grenade_throwing (no weapon, flag bit 6, reloading) or a vehicle seat */
    int grenade_type;   /* the selected grenade type (matg grenades index): its hud interface shows the count */
    int light_on;                /* flashlight power reached 1 (hud_unit.c:893; level.c flashlight_meter) */
    float light_battery;         /* #276 integrated_light_battery 0..1 (hud_unit.c:898); 1 with AUTO FLASHLIGHT (no battery) */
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
    /* nav points (hud_nav_points.c): active points with the world position, z offset applied, and the line-of-sight result */
    int nav_count;
    hud_nav_point_t nav[HUD_MAX_NAV];
    float focal;                 /* HUD pixels: 320 / tan(half horizontal fov), unsqueezed */
} hud_frame_t;

/* Scale applied to x about the screen centre (video widescreen squeeze, as level.c rect()). */
void hud_game_set_aspect(float squeeze);
/* Video option HUD MARGIN, 0..3: 0, 12, 24 or 36 pixels from the left and right edges and 0, 9, 18 or 27 from the top and bottom
 * (a 4:3 TV overscans; OpenCE places the HUD at its tag offsets from the very edge). */
void hud_game_set_margin(int level);
/* Loads the HUD tags and sprite tables from /cd/a10 on first use. Returns 0 when ready. */
int hud_game_ready(void);
void hud_game_release(void);
/* Calls fn(bitmap tag, bitmap data index) for every texture a HUD sprite draw can need (meters need none); nothing until ready. */
void hud_game_each_texture(void (*fn)(uint32_t tag, unsigned data_index, void *user), void *user);
/* Updates the OpenCE HUD state and queues its quads. Call inside the translucent list. */
void hud_game_frame(const hud_frame_t *frame);
/* The scripted HUD timer over the frame (interface.c:392 interface_draw_fullscreen_overlays -> hud_render_timer: drawn whether the HUD is shown or not); the level calls it only
 * while campaign_hud_timer_frame says the timer is shown (a10 .. b40 never set one). */
void hud_game_timer(int ticks, int flash, int time_up, int corner, int x, int y, int reference, int now);
/* Diagnosis: microseconds per hud_game_frame section and in the meter pips, and the pips drawn, since the last call (then zeroed). */
enum { HUD_PROF_UPDATE, HUD_PROF_WEAPON, HUD_PROF_UNIT, HUD_PROF_SENSOR, HUD_PROF_NAV, HUD_PROF_MESSAGES, HUD_PROF_SCREEN, HUD_PROF_PIPS, HUD_PROF_SLOTS };
void hud_game_profile(uint32_t us[HUD_PROF_SLOTS], uint32_t *pips);
/* The sound tags hud_game_frame plays (preload them before the first frame): ui\hud\cyborg unhi sounds block. */
#define hud_game_sound_tags hud_sound_tags   /* five tags by flag bit, hud_sound.c */
/* Stops the looping warning sounds (pause to menu, level exit); hud_game_reset and hud_game_release do this too. */
void hud_game_silence(void);
/* The shield (0..1) while the Jump Pack heartbeat should run (the shield-low alarm up to a full shield, F-RUMBLE-HEARTBEAT), -1 when not; set by hud_game_frame. */
float hud_game_shield_beat(void);
/* Next frame starts a fresh weapon/crosshair state (level start, respawn). */
void hud_game_reset(void);

/* Help message of the level's hmt tag (script hud_show_help_text), by name; NULL clears. */
void hud_game_help(const char *name);
/* The swap prompt ("Hold X to swap for <weapon>", hud message swap_weapon): the items string of the weapon, -1 to clear. Call each frame. */
void hud_game_swap_prompt(int string_index);
void hud_game_skull_prompt(const char *name, int drop);   /* #33: the skull the action button picks up (drop 0) or drops (1) as an action prompt, NULL none; name is the skull's player name */
/* The vehicle prompts (vehicles spec P-B4): kind 1 "Press <action> to <seat text> the <vehicle>." (hud message enter_vehicle; arg0 = the seat's
 * hud text message index, arg1 = the vehicle's, strings of the globals' alternate icon text), kind 2 exit_vehicle (arg0 = the vehicle's), kind 3 a control's
 * custom_device (arg0 = its custom name, a string of the scenario's custom_object_names), kind 4 touch_device (arg0 = the control tag's hud text message index), 0 clears. Call each frame;
 * it replaces the swap prompt and the help text while it is up. */
void hud_game_vehicle_prompt(int kind, int arg0, int arg1);
/* hud item message text, formatted with the quantity when it takes a %d (hud_add_item_message). index: hud_item_messages string. */
void hud_game_item(int string_index, int quantity, int ticks);
/* A hit on the player from `source` (the damage arrows). */
void hud_game_hit(int ticks, const float source[3], const float eye[3], const float right[3], const float forward[3], const float up[3]);
/* scripted_hud_messages_clear: the log and the help text go (checkpoints do this before their own message). */
void hud_game_clear(void);
/* hud_set_help_text / hud_set_objective_text pass an index into the level's hmt messages: show that message as the help text (-1
 * clears), or copy its plain text (icons dropped, the leading marker removed) for the pause screen. 0 when there is no such message. */
void hud_game_help_message(int index);
/* enable_hud_help_flash: the help text takes the messaging colour's flash (hud_messaging.c:643); `now` is the game tick of the call */
void hud_game_help_flash(int on, int now);
/* hud_autosave (hud.c:869): clears the messages, and when a checkpoint begins plays its sound; prints "Checkpoint..." (begin) or
 * "Checkpoint... done" (end) from the hudg checkpoint string indices. */
void hud_game_autosave(int begin, int now);
/* F-SAVING-LINE (#9, Cortana's spec; DEPARTURE: OpenCE hud.c:869 has no second line): "SAVING" on the line under the message log, from the checkpoint's
 * begin (1) until the VMU write returned (0; -1 drops it at once), at least HUD_SAVING_MIN_TICKS, then the message fade. hud_game_clear clears it; hud_game_autosave does not. */
#define HUD_SAVING_MIN_TICKS 30   /* 1.0 s at the 30 Hz game tick */
#define HUD_SAVING_DIM 0.6f       /* the line's alpha against the message item's (Gouache 11-07: dim) */
void hud_game_saving(int begin, int now);
/* the ticks the line stays up before its fade, from its start: the write's own time, at least the minimum (done < 0: still writing) */
static inline int hud_game_saving_up(int start, int done) {
    const int held = done < 0 ? 0 : done - start;
    return held > HUD_SAVING_MIN_TICKS ? held : HUD_SAVING_MIN_TICKS;
}
/* Screen effects drawn over everything the HUD draws, shown even when the HUD is hidden: the cinematic letterbox (kind CAMP_SCREEN_LETTERBOX, arg on / off),
 * a chapter title (CAMP_SCREEN_TITLE, arg the help text string index) and the screen fade (CAMP_SCREEN_FADE_IN / _OUT, arg ticks, rgb the colour). */
void hud_game_screen(int kind, int arg, uint32_t rgb, int now);
void hud_game_scene_title(int now);   /* a baked scene's chapter title (started by hud_game_screen kind 2), drawn by the scene overlay */
void hud_game_remind_prompt(int string_index);   /* hud.c :610-690 remind_to_switch_weapons: the held weapon is depleted, this items string names the one to switch to (-1 none) */
void hud_game_title(int string, uint32_t value, const float layout[6], int now);   /* start a chapter title in its own layout (NULL: the standard one): left, top, right justified, fade in, fade out, 0xrrggbb */
void hud_game_screen_reset(void);
/* MSGFIRST (real-hardware report 2026-10-23: no tutorial / checkpoint / objective text on a console). The message layer is the last thing the translucent list gets, so it is the
 * first thing a full TA vertex buffer or a full tile bin drops on the real PVR (an emulator does not run out). HUD_MESSAGES_FIRST 1: level.c calls hud_game_messages_first() at
 * the head of the translucent list, the messages are drawn there from the state the last frame left (a frame old: 33 ms), and hud_game_frame skips its own draw of them for
 * that frame. The picture is the same (the PVR sorts translucent polygons by depth, the text is the nearest, z 2000). 0 = the messages are drawn last as before. */
#define HUD_MESSAGES_FIRST 1
void hud_game_messages_first(void);
/* #81 (OUTPOST / FIREFIGHT): a menu over the running game (the terminal, START's overlay) is the top layer. The HUD's text is z 2000 and the menus' panels z 1000, so the HUD lines drew
 * in front of the panels: on, hud_game draws no messages (level.c also hides the rest of the HUD pieces and the FIREFIGHT plate). Off by default; level.c sets it each frame. */
void hud_game_cover(int on);
/* The text of the level's player help screen (display_scenario_help, ui_widget.c:4789) string `index`, with the Xbox control names
 * replaced by what the current scheme binds. 0 when there is no such string. */
int hud_game_help_screen_text(int index, char *out, int cap);
int hud_game_message_text(int index, char *out, int cap);
/* MSGDIAG: the message layer's state for the VERBOSE row and the serial line (queued / shown / dropped counts, the last message, the HUD's glyphs), and the
 * check of the TA vertex buffer (vtx_used / vtx_total bytes of the last frame; verts_left the TR list budget the world left). Call once a frame after hud_game_frame. */
void hud_game_diag(unsigned vtx_used, unsigned vtx_total, unsigned verts_left, int now);
void hud_game_diag_row(char *out, int cap);

#endif

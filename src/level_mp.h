/* MULTIPLAYER entry points (MP ELF only, disc 3; docs/archive/multiplayer/MP_PORT_PLAN.md S5b; tracker F15). Included only under
 * `#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER`: level.h stays as it is, so the campaign's translation units see the same lines. */
#ifndef DCE_LEVEL_MP_H
#define DCE_LEVEL_MP_H

#include <stdint.h>
#include "level.h"

/* One match on map MAP_MP_FIRST + mp_index (map_mp.h): Slayer (teams 0) or Team Slayer (1), the human on `team` (0 red, 1 blue; the menu's TEAM row), `bots` bots (0..7) of skill MP_SKILL_*
 * (mp_bot.h), score_to_win > 0 the menu's SCORE row (0: the variant's), human_female 1: the human wears the female Spartan (F-MP-HUMAN-GENDER; main.c: the OUTPOST profile's gender once
 * the profile is finished, else 0). 0 the match ran (ended or quit), -1 it did not start (campaign_error says why). */
int level_mp_quit(void);   /* F15.e: the last match was left with B on its report (quit: the main menu), not A (pick game: the MULTIPLAYER page) */
int level_multiplayer(const controls_t *controls, const video_t *video, unsigned mp_index, int type, int team, unsigned bots, int skill, int32_t score_to_win, int human_female, int human_armour);   /* human_armour: CUSTOMISE row 0..17, -1 none (get_unique_random_color) */

/* Consume the current host-authorized LOAD once, using its agreed map/rules.
 * Online startup never falls back to the offline entry point above. The HOST
 * menu remains disabled while remote-player simulation is being connected. */
int level_multiplayer_online(const controls_t *controls, const video_t *video, int human_female, int human_armour);

/* hud_game.c: the hud globals' motion sensor range (wu) and velocity sensitivity (squared wu a tick) for the bots' radar (interface/hud_definitions.h:111). 0: no globals loaded. */
int hud_game_motion_sensor(float *range, float *velocity_sensitivity);

/* hud_game.c S6 HUD: hud_print_message, a line of the message log (the kill feed); hud_set_state_text, the state line under no action prompt (NULL: none). */
void hud_game_print(const char *text);
void hud_game_mp_state(const char *text);
/* hud_game.c F15.mode9: the hudg waypoint arrow named `name` (a goal's nav icon), its index for hud_nav_point_t; -1 none. */
int hud_game_nav_arrow(const char *name);
/* hud_game.c F15.names: the HUD's text colour, whole (an ally's name over the head); 0 no globals. */
uint32_t hud_game_text_argb(void);
/* Optional Halo CE PC map query (defined in level.c, 0 when not on a PC map). */
int level_map_is_pc(void);

#endif

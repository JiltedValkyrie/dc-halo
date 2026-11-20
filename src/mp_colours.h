/* MULTIPLAYER team colours (F15.c, Lead ruling 2026-11-03 "Option B"): the change colour of each match player's Spartan. MP ELF only (level.c
 * mp_level_colours, cc_colour_prepare). Pure: no globals.
 *
 * OpenCE game/game_engine.c:7319-7346 game_engine_player_get_change_color: a team game gives team 0 global_real_rgb_red (1, 0, 0) and team 1
 * global_real_rgb_blue (0, 0, 1) (cseries/cseries.c:171-215); free for all the player's profile primary colour, "saved games/player_profile.c":199
 * profile_color_table through player_profile_get_rgb_color (:328-343, the index clamped to 0..17).
 * The human: a profile with no colour (primary_color_index NONE, interface/player_ui.c:245) gets get_unique_random_color (networking/
 * network_server_manager.c:2691, :4138-4175): up to 10 tries a "good" colour (rows 0..2, NUMBER_OF_GOOD_RANDOM_COLORS, player_profile.c:131), then any of
 * rows 0..16 (NUMBER_OF_RANDOM_COLORS), up to 64 tries, until no other player has it. The port has no profile colour: the human always takes that path.
 * The bots (DEPARTURE: OpenCE has none): a fixed row per persona, Scholar's list (docs/archive/multiplayer/MP_SPARTAN_COLOURS.md, MP_BOT_NAMES.md order). */
#ifndef DCE_MP_COLOURS_H
#define DCE_MP_COLOURS_H

#include <stdint.h>

#define MP_PROFILE_COLOURS 18           /* NUMBER_OF_AVAILABLE_PRIMARY_COLORS */
#define MP_GOOD_RANDOM_COLOURS 3        /* player_profile.c:131 */
#define MP_RANDOM_COLOURS 17            /* :132 */
#define MP_GOOD_COLOUR_TRIES 10         /* network_server_manager.c:510 MAXIMUM_GOOD_COLOR_ATTEMPTS */
#define MP_UNIQUE_COLOUR_TRIES 64       /* :510 MAXIMUM_UNIQUE_COLOR_ATTEMPTS */

/* player_profile.c:199-219 */
static const uint32_t mp_profile_colours[MP_PROFILE_COLOURS] = {
    0x00FFFFFFu, 0x00000000u, 0x00FE0000u, 0x000201E3u, 0x00707E71u, 0x00FFFF01u, 0x0000FF01u, 0x00FF56B9u, 0x00AB10F4u,
    0x0001FFFFu, 0x006493EDu, 0x00FF7F00u, 0x001ECC91u, 0x00006401u, 0x00603814u, 0x00C69C6Cu, 0x009D0B0Eu, 0x00F5999Eu,
};
enum { MP_COLOUR_WHITE = 0, MP_COLOUR_BLACK = 1, MP_COLOUR_RED = 2, MP_COLOUR_YELLOW = 5, MP_COLOUR_PINK = 7, MP_COLOUR_PURPLE = 8,
       MP_COLOUR_ORANGE = 11, MP_COLOUR_SAGE = 13, MP_COLOUR_MAROON = 16 };
/* persona row (mp_hud.h mp_hud_bot_names, persona Zealot .. Grunt: Gad8008, AceReddick, Baronmind, Knuckles, Amy, Belladonna, Valkyrie, Hazuki, Sandbagger, Tails, Kitten, Razorwind, Sonic, Asmonbald) -> profile row;
 * rows 8..14 Gouache's (#169 S0, 2026-11-09): blue, green, teal, grey, black, tan, red. Each row its own colour: a match draws 7, never a repeat.
 * Her order 2026-11-17 (#426): Knuckles red, Tails yellow, Sonic blue, Amy pink (as was). The three colours they take from Asmonbald (red), Belladonna (yellow) and Hazuki (blue)
 * went to the personas that gave theirs up (Asmonbald orange, Belladonna teal, Hazuki tan): a swap, so no colour repeats. Look only: a team game ignores this row (mp_change_colour). */
static const uint8_t mp_bot_colour_rows[14] = { MP_COLOUR_MAROON, MP_COLOUR_WHITE, MP_COLOUR_SAGE, MP_COLOUR_RED, MP_COLOUR_PINK, 12, MP_COLOUR_PURPLE,
                                                15, 6, MP_COLOUR_YELLOW, 4, MP_COLOUR_BLACK, 3, MP_COLOUR_ORANGE };

static inline unsigned mp_bot_colour_row(unsigned persona) { return persona < 14u ? mp_bot_colour_rows[persona] : MP_COLOUR_WHITE; }

/* get_unique_random_color against `used` (bit r: row r taken). rnd(user) in [0, 1): seed_random_range(0, n) as floor(rnd * n). */
static inline unsigned mp_unique_colour(uint32_t used, float (*rnd)(void *), void *user) {
    unsigned row = 0;
    for (unsigned tries = 0; tries < MP_UNIQUE_COLOUR_TRIES; tries++) {
        const unsigned n = tries < MP_GOOD_COLOUR_TRIES ? MP_GOOD_RANDOM_COLOURS : MP_RANDOM_COLOURS;
        row = (unsigned)(rnd(user) * (float)n);
        if (row >= n) row = n - 1u;
        if (!(used >> row & 1u)) break;
    }
    return row;
}

/* game_engine_player_get_change_color: rgb 0..1 of player with `team` in a team game, else of profile `row` (clamped as :334-336). */
static inline void mp_change_colour(int teams, int team, unsigned row, float rgb[3]) {
    if (teams) {
        rgb[0] = team == 0 ? 1.0f : 0.0f; rgb[1] = 0.0f; rgb[2] = team == 0 ? 0.0f : 1.0f;
        return;
    }
    const uint32_t c = mp_profile_colours[row < MP_PROFILE_COLOURS ? row : MP_PROFILE_COLOURS - 1u];
    rgb[0] = (float)((c >> 16) & 0xFFu) / 255.0f;
    rgb[1] = (float)((c >> 8) & 0xFFu) / 255.0f;
    rgb[2] = (float)(c & 0xFFu) / 255.0f;
}

/* The team hues of a team game's cards (the lobby's roster, the CARNAGE REPORT's and the scoreboard's rows; SPEC 2026-11-20): OpenCE game_engine.c:2267-2276
 * team_colors, red (0.6, 0.3, 0.3) and blue (0.3, 0.3, 0.6); the heading and the edge a quarter lighter (+0.25 a channel). The wash is the team hue at alpha
 * MP_TEAM_WASH_ALPHA at its left end and 0 at its right (one gradient quad). */
#define MP_TEAM_RED 0xff994d4du
#define MP_TEAM_BLUE 0xff4d4d99u
#define MP_TEAM_HEAD_RED 0xffd98c8cu
#define MP_TEAM_HEAD_BLUE 0xff8c8cd9u
#define MP_TEAM_WASH_ALPHA 150u
#define MP_TEAM_FFA_EDGE 0xff5e6a74u   /* a free for all card's edge: MW_FAINT (94, 106, 116) */

#endif

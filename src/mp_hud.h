/* MULTIPLAYER HUD text and sounds (docs/archive/multiplayer/MP_PORT_PLAN.md S6 HUD; tracker F15): the kill feed, the state line, the score line and the
 * multiplayer sound queue, as OpenCE words them. Pure and portable (no KOS): host tested by tests/mp_hud_test.c (tests/test_mp_engine.py). MP ELF only: the
 * campaign build never includes it. The caller owns every state (the queue lives in the match's heap block).
 *
 * Source (OPENCE_SOURCE):
 *   - the words: ui\multiplayer_game_text on the disc holds only the shell's 36 strings; OpenCE serves indices 36..183 from its own table
 *     (text/text_group.c fallback_multiplayer_game_text_strings, FIRST_FALLBACK_MULTIPLAYER_GAME_TEXT_STRING 36). The 36..101 the HUD reads are kept here as
 *     they are there (tests/test_mp_engine.py compares them when OPENCE_SOURCE is set).
 *   - the kill messages: game/game_engine.c:5224-5327 game_engine_player_killed (which message to whom: mp_player_killed), :8356 internal_rasterize_score
 *     (the words and their arguments; Slayer's rasterize_score flag, game/game_engine_slayer.c slayer_test_flag, turns the killer's messages into the
 *     *_with_score ones, the score get_player_score(killer, TRUE)), the kill sounds played there.
 *   - the state line: game/game_engine.c:9404 game_engine_get_state_message (respawn timer / waiting for space; "Hold BACK for score" the first 15 s),
 *     drawn by interface/hud.c:597 as the state text.
 *   - the score line: game/game_engine.c game_engine_generate_title_string (the scoreboard's title: "In 1st place with 3", "Red leads Blue 12 to 9", the
 *     outcome once the game is over), slayer's format_player_score / format_team_name (slayer_get_score_string, slayer_get_team_score_string: "%d").
 *   - the place: populate_statistic_buffer + sort_statistic_buffer_ranking (game/game_engine.c:1510-1592, :3127; adjust_score_for_ranking :8755),
 *     get_place_string (36 + place), game_engine_did_player_win_default :6995.
 *   - the sounds: game/game_engine_multiplayer_sounds.c (the matg multiplayer_information[0].sounds index enum, sound_is_queueable, the queue).
 *
 * DEPARTURES (tracker F15):
 *   - names: OpenCE prints each player's profile name. The human is MP_HUD_HUMAN_NAME, the bots 7 of Scholar's 14 drawn a match (mp_hud_bot_names, mp_hud_bot_draw;
 *     docs/archive/multiplayer/MP_BOT_NAMES.md).
 *   - "Hold BACK for score" (string 100): the Dreamcast pad has no BACK and v1 has no scoreboard; the first 15 s show the score line (the scoreboard's title)
 *     in its place. The game-over outcome shows on the same line (OpenCE opens the scoreboard by itself then: post_rasterize_in_game, postgame_delay).
 *   - assists: mp_engine.h mp_record_assists (game_statistics.c:205-222), the ranking's last tie break.
 *   - the time left of a time limit (the title's secondary string): the menu offers no time limit (game_variant_options_default: none), so it is never shown. */
#ifndef MP_HUD_H
#define MP_HUD_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "lang.h"   /* LH: the table's words (H, read with the match: level.c lang_level_open) */
#include "mp_engine.h"
#include "dce_mem.h"

/* ---- the words (text/text_group.c fallback_multiplayer_game_text_strings, indices 36..101) ---- */

#define MP_HUD_TEXT_FIRST 36
#define MP_HUD_TEXT_LAST 178
/* LANG DEV BEGIN: a name, never a table row */
#define MP_HUD_HUMAN_NAME "Spartan"   /* Scholar's pick (MP_BOT_NAMES.md; OpenCE: the profile name) while the player has set no name */
/* LANG DEV END */
/* #41 (b1 report: VALKYRIE showed as SPARTAN): the human is the CUSTOMISE NAME (menu_t mp_name, as OpenCE prints the profile name), kept in the game (g->human);
 * the level sets it after each match start, NULL or empty = MP_HUD_HUMAN_NAME. */
static inline void mp_hud_set_human_name(mp_game_t *g, const char *name) {
    size_t n = 0;
    if (name) while (n < MP_HUMAN_NAME_CHARS && name[n]) { g->human[n] = name[n]; n++; }
    g->human[n] = 0;
}

enum {
    MP_STR_PLACE_1ST = 36,                                                   /* get_place_string: 36 + place, 0..15 */
    MP_STR_DRAW = 55, MP_STR_TEAM_LOST, MP_STR_YOU_LOST, MP_STR_TEAM_WON, MP_STR_YOU_WON,
    MP_STR_RED_LEADS = 60, MP_STR_BLUE_LEADS, MP_STR_TEAMS_TIED, MP_STR_TIED_FOR_PLACE, MP_STR_IN_PLACE,
    MP_STR_KILLED_BY_UNKNOWN = 0x4B, MP_STR_KILLED_BY_PLAYER = 0x4E, MP_STR_KILLED_BY_FRIENDLY = 0x4F, MP_STR_KILLED_BY_SELF = 0x51,
    MP_STR_KILLED_FRIENDLY = 0x52, MP_STR_MULTI = 0x53, MP_STR_TRIPLE = 0x54, MP_STR_DOUBLE = 0x55, MP_STR_TEN = 0x56, MP_STR_FIVE = 0x57,
    MP_STR_KILLED_ENEMY = 0x58, MP_STR_MULTI_SCORE = 0x59, MP_STR_TRIPLE_SCORE = 0x5A, MP_STR_DOUBLE_SCORE = 0x5B, MP_STR_TEN_SCORE = 0x5C,
    MP_STR_FIVE_SCORE = 0x5D, MP_STR_KILLED_ENEMY_SCORE = 0x5E,
    MP_STR_REJOIN = 0x61, MP_STR_WAITING_FOR_SPACE = 0x62, MP_STR_HOLD_BACK = 0x64, MP_STR_TELEPORTER_BLOCKED = 0x65
};

static const char *const mp_hud_strings[MP_HUD_TEXT_LAST - MP_HUD_TEXT_FIRST + 1] = {
    /* 36 */ "1st",
    /* 37 */ "2nd",
    /* 38 */ "3rd",
    /* 39 */ "4th",
    /* 40 */ "5th",
    /* 41 */ "6th",
    /* 42 */ "7th",
    /* 43 */ "8th",
    /* 44 */ "9th",
    /* 45 */ "10th",
    /* 46 */ "11th",
    /* 47 */ "12th",
    /* 48 */ "13th",
    /* 49 */ "14th",
    /* 50 */ "15th",
    /* 51 */ "16th",
    /* 52 */ "(no lives)",
    /* 53 */ "(1 life)",
    /* 54 */ "(%d lives)",
    /* 55 */ "Game ends in a draw",
    /* 56 */ "Your team lost",
    /* 57 */ "You lost",
    /* 58 */ "Your team won",
    /* 59 */ "You won",
    /* 60 */ "Red leads Blue %s to %s %s",
    /* 61 */ "Blue leads Red %s to %s %s",
    /* 62 */ "Teams tied at %s %s",
    /* 63 */ "Tied for %s place with %s %s",
    /* 64 */ "In %s place with %s %s",
    /* 65 */ "\tRed Team\t%s",
    /* 66 */ "\tBlue Team\t%s",
    /* 67 */ "Place",
    /* 68 */ "Name",
    /* 69 */ "Kills",
    /* 70 */ "Assists",
    /* 71 */ "Deaths",
    /* 72 */ "\t%b-button =quit    %a-button =pick game",
    /* 73 */ "\t%b-button =quit",
    /* 74 */ "Welcome %s",
    /* 75 */ "%s died",
    /* 76 */ "%s was killed by the guardians",
    /* 77 */ "%s was killed by a vehicle",
    /* 78 */ "%s was killed by %s",
    /* 79 */ "%s was betrayed by %s",
    /* 80 */ "%s quit",
    /* 81 */ "%s committed suicide",
    /* 82 */ "You betrayed %s",
    /* 83 */ "Killtacular!",
    /* 84 */ "Triple Kill!",
    /* 85 */ "Double Kill!",
    /* 86 */ "Running Riot!",
    /* 87 */ "You are on a killing spree!",
    /* 88 */ "You killed %s",
    /* 89 */ "Killtacular! (%d)",
    /* 90 */ "Triple Kill! (%d)",
    /* 91 */ "Double Kill! (%d)",
    /* 92 */ "Running Riot! (%d)",
    /* 93 */ "You are on a killing spree! (%d)",
    /* 94 */ "You killed %s (%d)",
    /* 95 */ "You are the odd man out",
    /* 96 */ "You are out of lives",
    /* 97 */ "Rejoin in %d",
    /* 98 */ "Waiting for space to clear",
    /* 99 */ "You quit out of the game",
    /* 100 */ "Hold BACK for score",
    /* 101 */ "Teleporter is blocked",
    /* 102 */ "first place",
    /* 103 */ "second place",
    /* 104 */ "third place",
    /* 105 */ "fourth place",
    /* 106 */ "fifth place",
    /* 107 */ "sixth place",
    /* 108 */ "seventh place",
    /* 109 */ "eighth place",
    /* 110 */ "9th place",
    /* 111 */ "10th place",
    /* 112 */ "11th place",
    /* 113 */ "12th place",
    /* 114 */ "13th place",
    /* 115 */ "14th place",
    /* 116 */ "15th place",
    /* 117 */ "16th place",
    /* 118 */ "tied for first place",
    /* 119 */ "tied for second place",
    /* 120 */ "tied for third place",
    /* 121 */ "tied for fourth place",
    /* 122 */ "tied for fifth place",
    /* 123 */ "tied for sixth place",
    /* 124 */ "tied for seventh place",
    /* 125 */ "tied for eighth place",
    /* 126 */ "tied for 9th place",
    /* 127 */ "tied for 10th place",
    /* 128 */ "tied for 11th place",
    /* 129 */ "tied for 12th place",
    /* 130 */ "tied for 13th place",
    /* 131 */ "tied for 14th place",
    /* 132 */ "tied for 15th place",
    /* 133 */ "tied for 16th place",
    /* 134 */ "even",
    /* 135 */ "winning",
    /* 136 */ "losing",
    /* 137 */ "tied",
    /* 138 */ "Dead",
    /* 139 */ "Quit",
    /* 140 */ "Red Team %d Blue Team %d",
    /* 141 */ "You scored %d to %d.",
    /* 142 */ "Enemy scored %d to %d.",
    /* 143 */ "Your ally scored %d to %d.",
    /* 144 */ "You returned the flag.",
    /* 145 */ "The enemy has your flag.",
    /* 146 */ "The enemy returned the flag.",
    /* 147 */ "Your ally has the flag.",
    /* 148 */ "Your ally returned the flag.",
    /* 149 */ "Your flag was returned.",
    /* 150 */ "The enemy's flag was returned.",
    /* 151 */ "Time expired.",
    /* 152 */ "You are on offense.",
    /* 153 */ "You are on defense.",
    /* 154 */ "Score",
    /* 155 */ "%s (%d seconds)",
    /* 156 */ "Ally %s in on the hill (%d seconds)",
    /* 157 */ "Enemy %s in on the hill (%d seconds)",
    /* 158 */ "Time",
    /* 159 */ "You are it!",
    /* 160 */ "Ally is it!",
    /* 161 */ "%s is it.",
    /* 162 */ "You have the ball.",
    /* 163 */ "An ally has the ball.",
    /* 164 */ "%s has the ball.",
    /* 165 */ "Ally %s has the ball (%d seconds)",
    /* 166 */ "Enemy %s has the ball (%d seconds)",
    /* 167 */ "You scored a flag!",
    /* 168 */ "Ally %s scored a flag!",
    /* 169 */ "Enemy %s scored a flag!",
    /* 170 */ "You completed lap %d in %.2f seconds.",
    /* 171 */ "Ally %s completed a lap %d.",
    /* 172 */ "Enemy %s completed a lap.",
    /* 173 */ "new best lap time %.2f.",
    /* 174 */ "%s 1 flag",
    /* 175 */ "%s %d flags",
    /* 176 */ "%s all laps complete",
    /* 177 */ "%s lap %d of %d",
    /* 178 */ "Flags",
};

/* unicode_string_list_get_string over the fallback table: NULL past it (OpenCE: "<missing string>"). */
static inline const char *mp_hud_text(int index) {   /* LH: the word in the language in use, a template too (mp_hud_format keeps its conversions) and an argument (place, team) */
    return index >= MP_HUD_TEXT_FIRST && index <= MP_HUD_TEXT_LAST ? LH(mp_hud_strings[index - MP_HUD_TEXT_FIRST]) : NULL;
}

/* The place word for place 0..MP_MAX_PLAYERS-1: OpenCE's strings to 16th, then 17th..32nd. */
static inline const char *mp_hud_place(int place) {
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
    static const char *const late[16] = {
        "17th", "18th", "19th", "20th", "21st", "22nd", "23rd", "24th",
        "25th", "26th", "27th", "28th", "29th", "30th", "31st", "32nd",
    };
    if (place > 15 && place < 32)
        return late[place - 16];
#endif
    return mp_hud_text(MP_STR_PLACE_1ST + (place > 15 ? 15 : place));
}

/* usnprintf(ustring_format_checked(format, types), ...): each %s / %d takes the next argument (s: text, d: number); a missing argument prints nothing.
 * Trailing spaces are cut (the title's empty secondary string leaves one). Returns the length. */
typedef struct { const char *s; int32_t d; } mp_hud_arg_t;
static inline int mp_hud_format(char *out, int cap, const char *format, const mp_hud_arg_t *args, int n) {
    int k = 0, a = 0;
    if (cap <= 0) return 0;
    out[0] = 0;
    if (!format) return 0;
    for (const char *p = format; *p && k < cap - 1; p++) {
        if (p[0] == '%' && p[1] == '.' && p[2] == '2' && p[3] == 'f') {   /* "%.2f": the argument in hundredths */
            if (a < n) {
                const int w = snprintf(out + k, (size_t)(cap - k), "%ld.%02ld", (long)(args[a].d / 100), (long)(args[a].d % 100));
                k += w < 0 ? 0 : w;
                if (k > cap - 1) k = cap - 1;
            }
            a++; p += 3;
            continue;
        }
        if (p[0] == '%' && (p[1] == 's' || p[1] == 'd')) {
            if (a < n) {
                const int w = p[1] == 's' ? snprintf(out + k, (size_t)(cap - k), "%s", args[a].s ? args[a].s : "") : snprintf(out + k, (size_t)(cap - k), "%ld", (long)args[a].d);
                k += w < 0 ? 0 : w;
                if (k > cap - 1) k = cap - 1;
            }
            a++; p++;
            continue;
        }
        out[k++] = *p;
    }
    while (k > 0 && out[k - 1] == ' ') k--;
    out[k] = 0;
    return k;
}

/* A player's name (DEPARTURE: OpenCE prints the profile name; Scholar's pick, docs/archive/multiplayer/MP_BOT_NAMES.md). The bots take the rows of
 * mp_hud_bot_names: free for all, bot p row p; Team Slayer, the bots on red the odd rows (1, 3, 5, 7) and those on blue the even ones (2, 4, 6), in slot order,
 * so each side mixes Covenant and UNSC names. A side with more bots than its rows (7 bots, the human on red: 4 blue bots) takes the first row nobody has. */
#define MP_BOT_NAME_ROWS 14   /* = MP_PERSONA_COUNT (mp_bot.h): name row = persona row */
/* LANG DEV BEGIN: the bot names, never translated (no table rows) */
static const char *const mp_hud_bot_names[MP_BOT_NAME_ROWS] = { "Gad8008", "AceReddick", "Baronmind", "Knuckles", "Amy", "Belladonna", "Valkyrie",
                                                                "Hazuki", "Sandbagger", "Tails", "Kitten", "Razorwind", "Sonic", "Asmonbald" };   /* her names (2026-11-09, handles and characters), by persona row:
    * Zealot, Ultra, Ranger, Bravo, Echo, Kilo, Tango, Foxtrot, Major, Yankee, Delta, Razorwind, Hog, Grunt. 10 characters at most (the human callsign takes 12, NET_NAME_LEN):
    * the scoreboard name column is 108 px, Belladonna 74 px in the SMALL font, 73 in Saira 14 */
/* LANG DEV END */
/* #169 S0 (Lead option B 2026-11-09): the match's seven name rows, drawn without repeat from the 14 by the match seed (online: WELCOME's seed, so every console
 * draws the same; no wire field). DEPARTURE (OpenCE has no bots). */
static inline void mp_hud_bot_draw(mp_game_t *g, uint32_t seed) {
    uint8_t all[MP_BOT_NAME_ROWS];
    for (unsigned i = 0; i < MP_BOT_NAME_ROWS; i++) all[i] = (uint8_t)i;
    uint32_t x = seed ? seed : 0x9e3779b9u;
    /* Fisher-Yates over the bots a console seats */
    for (unsigned k = 0; k < MP_BOT_NAME_ROWS && k < MP_LOCAL_PLAYERS - 1; k++) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        const unsigned j = k + x % (MP_BOT_NAME_ROWS - k);
        const uint8_t t = all[k]; all[k] = all[j]; all[j] = t;
        g->bot_row[k] = (uint8_t)(all[k] + 1u);
    }
    /* more bots than names (bench): a name repeats */
    for (unsigned k = MP_BOT_NAME_ROWS; k < MP_LOCAL_PLAYERS - 1; k++)
        g->bot_row[k] = g->bot_row[k - MP_BOT_NAME_ROWS];
}
static inline unsigned mp_hud_bot_row(const mp_game_t *g, unsigned row) {   /* the drawn row of name row `row` (0..6) */
    row = row < MP_LOCAL_PLAYERS - 1u ? row : 0u;
    return g->bot_row[row] ? g->bot_row[row] - 1u : row;
}
static __attribute__((noinline, unused)) const char *mp_hud_name(const mp_game_t *g, int player) {   /* one copy: ten callers inlined it, +1.2 KB with the #169 draw */
    if (player == 0) return g->name[0] ? g->name[0] : g->human[0] ? g->human : MP_HUD_HUMAN_NAME;
    if (player < 0 || player >= g->count || player >= MP_MAX_PLAYERS) return "";
    if (g->name[player]) return g->name[player];
    if (!g->v.teams) return mp_hud_bot_names[mp_hud_bot_row(g, (unsigned)player - 1u)];
    unsigned used = 0;
    int row = 0;
    for (int p = 1; p <= player; p++) {
        int r = (g->p[p].team & 1) ? 1 : 0;   /* 0-based row: red 0, 2, 4, 6 (rows 1, 3, 5, 7), blue 1, 3, 5 */
        while (r < MP_LOCAL_PLAYERS - 1 && (used >> r & 1u)) r += 2;
        if (r >= MP_LOCAL_PLAYERS - 1) { r = 0; while (used >> r & 1u) r++; }
        used |= 1u << r;
        row = r;
    }
    return mp_hud_bot_names[mp_hud_bot_row(g, (unsigned)row)];
}

/* A network slot's name: a human's own from the ticket, a bot the row of its wire slot, so a bot reads the same on every console. A wire name left empty: never a blank label. */
static inline const char *mp_hud_wire_name(const mp_game_t *g, unsigned wire, unsigned humans, const char *human) {
    if (wire < humans) return human && human[0] ? human : MP_HUD_HUMAN_NAME;
    return mp_hud_bot_names[mp_hud_bot_row(g, wire - 1u)];
}

/* ---- the sounds (game/game_engine_multiplayer_sounds.c) ---- */

enum {   /* enum multiplayer_information_sound: the matg multiplayer_information[0].sounds index */
    MP_SOUND_GAME_OVER = 1, MP_SOUND_DOUBLE_KILL = 14, MP_SOUND_TRIPLE_KILL, MP_SOUND_KILLTACULAR, MP_SOUND_RUNNING_RIOT, MP_SOUND_KILLING_SPREE,
    MP_SOUND_SLAYER = 21, MP_SOUND_TELEPORTER_ACTIVATE = 27, MP_SOUND_COUNTDOWN_FOR_RESPAWN = 29, MP_SOUND_PLAYER_RESPAWN = 31, MP_SOUND_TEAM_SLAYER = 35, MP_SOUND_TING = 43,
    MP_SOUND_COUNT = 44                                                   /* NUMBER_OF_MULTIPLAYER_INFORMATION_SOUNDS */
};
#define MP_SOUND_QUEUE_MAX 5                                              /* MAXIMUM_QUEUED_MULTIPLAYER_SOUNDS */
#define MP_SOUND_QUEUE_INITIAL_DELAY (2 * MP_TICKS_PER_SECOND)           /* MULTIPLAYER_SOUND_QUEUE_INITIAL_DELAY_TICKS */

/* sound_is_queueable (its table has _multiplayer_sound_ting entries: 0..25 yes, 26..31 no, 32..41 yes, 42 no; ting past it is played at once here). */
static inline int mp_sound_queueable(int sound) {
    return sound >= 0 && sound < MP_SOUND_TING && !(sound >= 26 && sound <= 31) && sound != 42;
}

typedef struct { int32_t sound, delay; } mp_queued_sound_t;
typedef struct { int32_t count; mp_queued_sound_t q[MP_SOUND_QUEUE_MAX]; } mp_sound_queue_t;

/* game_engine_intialize_queued_sounds: one empty entry 2 s long, so the first queued sound waits for the match to settle. */
static inline void mp_sound_queue_init(mp_sound_queue_t *s) {
    dce_memset(s, 0, sizeof(*s));
    s->count = 1;
    s->q[0].sound = MP_NONE;
    s->q[0].delay = MP_SOUND_QUEUE_INITIAL_DELAY;
}

/* game_engine_play_multiplayer_sound. length_ticks: get_sound_length_in_ticks (longest permutation ms x 30 / 1000; 0 no sound). Returns the sound to start
 * now, MP_NONE none (a queueable one waits its turn; a full queue drops it, push_queued_sound). */
static inline int mp_sound_queue_play(mp_sound_queue_t *s, int sound, int32_t length_ticks) {
    if (sound < 0 || sound >= MP_SOUND_COUNT) return MP_NONE;
    if (!mp_sound_queueable(sound)) return sound;
    if (s->count < MP_SOUND_QUEUE_MAX) {
        s->q[s->count].sound = sound;
        s->q[s->count].delay = length_ticks + 5;
        s->count++;
    }
    return s->count == 1 ? sound : MP_NONE;
}

/* game_engine_update_multiplayer_sound, once a game tick: the head's time runs out, the next one starts. Returns the sound to start now, MP_NONE none. */
static inline int mp_sound_queue_update(mp_sound_queue_t *s) {
    if (!s->count || --s->q[0].delay != 0) return MP_NONE;
    for (int i = 1; i < s->count; i++) s->q[i - 1] = s->q[i];
    return --s->count ? s->q[0].sound : MP_NONE;
}

/* ---- the kill feed (game_engine_player_killed -> multiplayer_message -> hud_print_message) ---- */

/* The words and the sound of one kill message as a player of a Slayer game reads it (internal_rasterize_score with rasterize_score on). *sound: the
 * multiplayer sound it plays (MP_NONE none). Returns the string index, MP_NONE for none. */
static inline int mp_hud_kill_string(int msg, int *sound) {
    int str = MP_NONE, snd = MP_NONE;
    switch (msg) {
    case MP_MSG_KILLED_BY_PLAYER:   str = MP_STR_KILLED_BY_PLAYER; break;
    case MP_MSG_KILLED_BY_FRIENDLY: str = MP_STR_KILLED_BY_FRIENDLY; break;
    case MP_MSG_KILLED_BY_SELF:     str = MP_STR_KILLED_BY_SELF; break;
    case MP_MSG_KILLED_BY_UNKNOWN:  str = MP_STR_KILLED_BY_UNKNOWN; break;
    case MP_MSG_KILLED_FRIENDLY:    str = MP_STR_KILLED_FRIENDLY; break;
    case MP_MSG_KILLED_ENEMY:       str = MP_STR_KILLED_ENEMY_SCORE; break;
    case MP_MSG_DOUBLE_KILL:        str = MP_STR_DOUBLE_SCORE; snd = MP_SOUND_DOUBLE_KILL; break;
    case MP_MSG_TRIPLE_KILL:        str = MP_STR_TRIPLE_SCORE; snd = MP_SOUND_TRIPLE_KILL; break;
    case MP_MSG_MULTI_KILL:         str = MP_STR_MULTI_SCORE; snd = MP_SOUND_KILLTACULAR; break;
    case MP_MSG_FIVE_IN_ROW:        str = MP_STR_FIVE_SCORE; snd = MP_SOUND_KILLING_SPREE; break;
    case MP_MSG_TEN_IN_ROW:         str = MP_STR_TEN_SCORE; snd = MP_SOUND_RUNNING_RIOT; break;
    default: break;
    }
    if (sound) *sound = snd;
    return str;
}

/* game_engine_test_flag(_game_engine_test_flag_rasterize_score) (game/game_engine.c:8587): Slayer always (game_engine_slayer.c slayer_test_flag),
 * Oddball only with the terminator ball (game_engine_oddball.c oddball_test_flag, terminator_scoring_rules); every other type has no test_flag: FALSE,
 * the plain words. #99: KotH printed the *_with_score form with its hill time in ticks ("You killed Ultra (3444)"). */
static inline int mp_hud_rasterize_score(const mp_game_t *g) {
    return g->v.mode == MP_MODE_SLAYER || (g->v.mode == MP_MODE_ODDBALL && g->v.ball_type == 2);   /* _oddball_terminator (game_engine_oddball.c:149) */
}

/* One kill message for player `reader` (the dead one for KILLED_BY_*, the credited killer for the others); `other`: the killer (to the dead) or the dead
 * (to the killer). The score is get_player_score(reader, TRUE): the team's in Team Slayer. Returns the length (0: no message). */
static inline int mp_hud_kill_text(char *out, int cap, const mp_game_t *g, int msg, int reader, int other, int *sound) {
    int str = mp_hud_kill_string(msg, sound);
    if (str >= MP_STR_MULTI_SCORE && str <= MP_STR_KILLED_ENEMY_SCORE && !mp_hud_rasterize_score(g)) str -= MP_STR_MULTI_SCORE - MP_STR_MULTI;   /* the plain one, 6 before */
    if (cap > 0) out[0] = 0;
    if (str == MP_NONE || reader < 0 || reader >= g->count) return 0;
    const char *rn = mp_hud_name(g, reader);
    const char *on = other >= 0 && other < g->count ? mp_hud_name(g, other) : "";
    const int32_t score = mp_score(g, reader, 1);
    mp_hud_arg_t a[2];
    int n = 0;
    switch (str) {
    case MP_STR_KILLED_BY_PLAYER: case MP_STR_KILLED_BY_FRIENDLY: a[0].s = rn; a[1].s = on; n = 2; break;   /* "ss": the dead's own name, the killer's */
    case MP_STR_KILLED_BY_SELF: case MP_STR_KILLED_BY_UNKNOWN: a[0].s = rn; n = 1; break;                  /* "s": the dead's name */
    case MP_STR_KILLED_FRIENDLY: case MP_STR_KILLED_ENEMY: a[0].s = on; n = 1; break;                        /* "s": the team mate's name */
    case MP_STR_KILLED_ENEMY_SCORE: a[0].s = on; a[1].s = NULL; a[1].d = score; n = 2; break;               /* "sd" */
    default: a[0].s = NULL; a[0].d = score; n = 1; break;                                                     /* "d" */
    }
    return mp_hud_format(out, cap, mp_hud_text(str), a, n);
}

/* ---- the place (populate_statistic_buffer with _postgame_statistic_ranking) ---- */

/* sort_statistic_buffer_ranking of players a and b: < 0 a ranks first, > 0 b, 0 tied. custom = adjust_score_for_ranking(individual score) (no lives
 * limit, nobody quits: the score clamped at -1000), then more kills, fewer deaths, more assists. */
static inline int mp_rank_compare(const mp_game_t *g, int a, int b) {
    const int32_t sa = g->p[a].score < -1000 ? -1000 : g->p[a].score, sb = g->p[b].score < -1000 ? -1000 : g->p[b].score;
    if (sa != sb) return sa > sb ? -1 : 1;
    if (g->p[a].kills != g->p[b].kills) return g->p[a].kills > g->p[b].kills ? -1 : 1;
    if (g->p[a].deaths != g->p[b].deaths) return g->p[a].deaths > g->p[b].deaths ? 1 : -1;
    if (g->p[a].assists != g->p[b].assists) return g->p[a].assists > g->p[b].assists ? -1 : 1;   /* game_engine.c:3185-3211: assists last */
    return 0;
}

/* game_engine_get_player_place: the player's place (0 first: the players ranked before it) and whether it shares it (the place's bit 31). */
static inline int mp_rank_place(const mp_game_t *g, int i, int *tied) {
    int place = 0, tie = 0;
    for (int j = 0; j < g->count; j++) {
        if (j == i || !g->p[j].in_game) continue;
        const int c = mp_rank_compare(g, j, i);
        if (c < 0) place++;
        else if (c == 0) tie = 1;
    }
    if (tied) *tied = tie;
    return place;
}

/* game_engine_did_player_win_default: 1 won, 0 lost, MP_NONE a draw. Team game: the team with more (multiple_teams_alive: TRUE with one player in the game,
 * and both teams have players in every port match with bots; a lone team, never made by mp_teams_fill, wins); free for all: first place, a draw when shared. */
static inline int mp_hud_did_player_win(const mp_game_t *g, int i) {
    if (g->v.teams) {
        int has[2] = { 0, 0 };
        for (int j = 0; j < g->count; j++) if (g->p[j].in_game) has[g->p[j].team & 1] = 1;
        int win;
        if (g->count <= 1 || (has[0] && has[1])) win = g->team_score[0] == g->team_score[1] ? MP_NONE : g->team_score[0] > g->team_score[1] ? 0 : 1;
        else win = has[0] ? 0 : 1;
        return win == MP_NONE ? MP_NONE : g->p[i].team == win;
    }
    int tied;
    const int place = mp_rank_place(g, i, &tied);
    return place == 0 ? (tied ? MP_NONE : 1) : 0;
}

/* ---- the score line (game_engine_generate_title_string) ---- */

/* A score as the line prints it: the time types (King, Oddball normal / magic) as m:ss (the score is in ticks), Race's individual score as its laps (laps * 33 +
 * the flags of the lap), the rest as the number. team: the value is a team's. */
static inline void mp_hud_score_text(const mp_game_t *g, int32_t value, int team, char out[12]) {
    if (g->v.mode == MP_MODE_KING || (g->v.mode == MP_MODE_ODDBALL && g->v.ball_type != 2)) { mp_time_string(value, out); return; }
    if (g->v.mode == MP_MODE_RACE && !team) value /= 33;
    snprintf(out, 12, "%ld", (long)value);
}

static inline int mp_hud_score_line(char *out, int cap, const mp_game_t *g, int i) {
    char a[12], b[12];
    mp_hud_arg_t arg[3];
    if (cap > 0) out[0] = 0;
    if (i < 0 || i >= g->count) return 0;
    if (g->over) {   /* postgame_delay: the outcome */
        const int won = mp_hud_did_player_win(g, i);
        const int str = won == MP_NONE ? MP_STR_DRAW : won ? (g->v.teams ? MP_STR_TEAM_WON : MP_STR_YOU_WON) : (g->v.teams ? MP_STR_TEAM_LOST : MP_STR_YOU_LOST);
        return mp_hud_format(out, cap, mp_hud_text(str), NULL, 0);
    }
    if (g->v.teams) {   /* format_team_name: the team's score */
        const int32_t t0 = g->team_score[0], t1 = g->team_score[1];
        mp_hud_score_text(g, t0, 1, a);
        mp_hud_score_text(g, t1, 1, b);
        if (t0 > t1) { arg[0].s = a; arg[1].s = b; arg[2].s = ""; return mp_hud_format(out, cap, mp_hud_text(MP_STR_RED_LEADS), arg, 3); }
        if (t0 < t1) { arg[0].s = b; arg[1].s = a; arg[2].s = ""; return mp_hud_format(out, cap, mp_hud_text(MP_STR_BLUE_LEADS), arg, 3); }
        arg[0].s = b; arg[1].s = ""; return mp_hud_format(out, cap, mp_hud_text(MP_STR_TEAMS_TIED), arg, 2);
    }
    int tied;
    const int place = mp_rank_place(g, i, &tied);
    mp_hud_score_text(g, g->p[i].score, 0, b);   /* format_player_score: the individual score */
    arg[0].s = mp_hud_place(place);
    arg[1].s = b; arg[2].s = "";
    return mp_hud_format(out, cap, mp_hud_text(tied ? MP_STR_TIED_FOR_PLACE : MP_STR_IN_PLACE), arg, 3);
}

/* ---- the state line (game_engine_get_state_message; the score line where OpenCE says "Hold BACK for score", the header) ---- */

/* The player's state text this tick; 0 none. alive: the player has a unit (OpenCE unit_index != NONE). */
static inline int mp_hud_state_line(char *out, int cap, const mp_game_t *g, int i, int alive) {
    if (cap > 0) out[0] = 0;
    if (i < 0 || i >= g->count) return 0;
    if (g->over) return mp_hud_score_line(out, cap, g, i);
    if (!alive) {
        const int32_t t = g->p[i].respawn_timer;
        if (t > 0) { mp_hud_arg_t a = { NULL, t / MP_TICKS_PER_SECOND }; return mp_hud_format(out, cap, mp_hud_text(MP_STR_REJOIN), &a, 1); }
        return mp_hud_format(out, cap, mp_hud_text(MP_STR_WAITING_FOR_SPACE), NULL, 0);
    }
    if (g->tick < 15 * MP_TICKS_PER_SECOND || g->v.mode != MP_MODE_SLAYER) return mp_hud_score_line(out, cap, g, i);   /* the objective types keep their score up (their clock or count is the game) */
    return 0;
}

#endif

/* The credits after the last campaign map. OpenCE main.c:1934 main_roll_credits (past the last level, main_won_map_private) loads the main menu and plays the
 * Bink movie bink/credits.bik (attract_mode.c:222 game_end_credits_start, skippable), then the main menu is back. DREAMCAST ADAPTATION (the user's ruling
 * 2026-10-22: no full-motion video, disc space): the movie is recreated in engine with the HUD font: the port's own credits first, then the movie's text roll
 * over a drawn background (letterbox, the left rule, the ring emblem, the streak), the starfield with the blue star, a white flash and the Bungie logo, timed
 * as the movie (measured from its frames: text 2.55 s .. 151 s, stars 157 s, flash 165 s, logo 167 s, end 175 s). Its music is the movie's own audio track
 * (<map>/audio/credits.dcm, DCM1 PCM like the title music), silent when the file is missing. With /cd/credits_art.pak (credits_art.h) the background is the picture
 * carousel and the text a menu style column (credits_draw.h); without it the drawn background above. docs/archive/campaign/CAMPAIGN_RUNTIME.md "Credits". */
#ifndef DCE_CREDITS_H
#define DCE_CREDITS_H
#include <stdint.h>
#include <stddef.h>

enum { CREDITS_BLANK, CREDITS_HEADER, CREDITS_NAME };
typedef struct { uint8_t kind; const char *text; } credits_line_t;
extern const credits_line_t credits_lines[];   /* src/credits_text.c */
extern const unsigned credits_line_count;

/* the movie's timeline, seconds */
#define CREDITS_TEXT_IN 2.55f    /* the first line enters at the bottom of the picture */
#define CREDITS_TEXT_OUT 151.0f  /* the last line leaves at the top */
#define CREDITS_STARS_IN 157.0f
#define CREDITS_FLASH_IN 165.0f
#define CREDITS_LOGO_IN 167.0f
#define CREDITS_FADE_IN 173.0f
#define CREDITS_END 175.0f
/* the movie's picture: a 640 x 360 band between black bars, text at x 79, 21.5 px a line */
#define CREDITS_TOP 60.0f
#define CREDITS_BOTTOM 420.0f
#define CREDITS_X 79.0f
#define CREDITS_PITCH 21.5f

typedef struct { float background, stars, flash, logo; int done; } credits_frame_t;

/* The scroll speed (px a second) that carries every line from CREDITS_TEXT_IN to CREDITS_TEXT_OUT (the movie's 37.5 for its own lines; a little faster with
 * the port's lines added, so the music stays in step with the stars and the logo). */
float credits_speed(void);
/* The screen y of line `index` at time t (seconds since the roll began). */
float credits_line_y(unsigned index, float t);
/* The layer opacities at time t (0..1 each), done once t reaches CREDITS_END. */
void credits_frame(float t, credits_frame_t *out);
/* Runs the whole roll (Dreamcast only): draws with hud_text and untextured polygons (no texture is loaded but the HUD font hud_init made), streams
 * `audio_path` when it exists at `volume` (0..255); a press of START, A, B, X, Y or a trigger on any pad skips it (bink_playback.c:998). */
void credits_roll(const char *audio_path, int volume);
/* The roll's main RAM buffers (the 128 KB music buffer, the carousel's 64 KB chunk) are taken when the roll starts and freed when it ends; this frees them if a roll was cut
 * short, and returns the bytes (0 when nothing is held, which is the normal case). Called by release_menu_buffers (level.c). Dreamcast only. */
size_t credits_release_buffers(void);
#endif

# The credits roll after d40

What OpenCE does past the last level, what the port shows instead, and a checklist for the boot. Written by hand (the roll is no compiled
scene). Status: CONFIRMED the port does what OpenCE does; DEPARTURE done differently, reason given; MISSING not done.

## The OpenCE flow

| step | OpenCE | port | status | note |
| --- | --- | --- | --- | --- |
| 1 | `main/main.c:1934 main_roll_credits`: `error(_error_silent, "congratulations, you won the game!")` | - | CONFIRMED | a silent log line: nothing on screen |
| 2 | `main_menu_load()` (main.c:1938): the main menu is loaded under the movie | `level.c level_campaign` returns to `main.c`, which rebuilds the title after the roll | CONFIRMED | the title is what follows, as in OpenCE |
| 3 | `interface/attract_mode.c:222 game_end_credits_start`: `ui_stop_main_menu_music()`, `sound_stop_all()` | `level.c campaign_credits`: `dialogue_stop`, `dialogue_music_kill`, `dialogue_shutdown` | CONFIRMED | every campaign sound stream stops before the roll |
| 4 | `bink_playback_start(attract_mode_get_localized_movie_path(_bink_outro_movie), 0x2e)`: `<credits video folder><language>.bik` (attract_mode.c:149) | `credits_roll` (src/credits_play.c) | DEPARTURE | 2026-10-22: no full-motion video on the Dreamcast disc (space); the movie is recreated in engine (below) |
| 5 | flags 0x2e (`bink/bink_playback.h`): button_click_stops_movie, prevent_events_to_ui, dont_render_ui, return_to_main_menu_when_finished; not full screen, not looping | the roll owns the screen and the input until it ends | CONFIRMED | |
| 6 | `bink_playback.c:998 bink_query_analog_controller_buttons`: a press of START, BACK or any analog button (A B X Y black white, both triggers) on any gamepad stops the movie | a press of START, A, B, X, Y or a trigger (past half) on any pad | CONFIRMED | the Dreamcast pad has no BACK, black or white button |
| 7 | `bink_playback.c:1005`: the movie stops on its last frame; `:463` returns to the main menu | `credits_frame` done at 175 s, then the title | CONFIRMED | |

## The movie and the port, by time

OpenCE's source says nothing about what the movie shows: it is a Bink file. The times below are measured from the frames of the maintainer's
`bink/credits.bik` (640 x 480, 2:55, a frame every 8 s stitched and read by eye; the scroll speed from two frames 8 s apart).

| time | the movie | the port | status | note |
| --- | --- | --- | --- | --- |
| 0 .. 1.5 s | fade in from black to the dark blue background art | the same fade, to a drawn background (src/credits_play.c draw_background) | DEPARTURE | the art is drawn with untextured polygons (ring emblem outlines, the streak, the left rule) instead of the movie's pictures: no FMV, no new VRAM |
| 0 .. 175 s | black bars above y 60 and below y 420 (a 640 x 360 picture) | the same bars | CONFIRMED | |
| 2.55 s | the first line enters at the bottom of the picture | the first line enters at the bottom | CONFIRMED | timing measured |
| 2.55 .. 151 s | Halo's credits scroll up at 37.5 px/s, white headings, blue names, x 79, 21.5 px a line, in the HUD's Interstate face | the same text in the same order and spelling ("Addtional Voices:" typo kept), the resident HUD font, at 40.9 px/s | DEPARTURE | the port's own 24 lines (the maintainer's list) come first, so the scroll is faster to end at the same 151 s, keeping the music in step; the movie's closing "Bink Video (c)1997-2001 by RAD Game Tools" line is left out (no Bink video plays) |
| 151 s | the last line leaves the top; the art fades out (149 .. 153 s) | the same | CONFIRMED | |
| 157 .. 165 s | a starfield, a blue star growing slowly | a fixed field of 160 drawn stars and a blue glow that grows | DEPARTURE | drawn approximation of the movie's picture |
| 165 .. 167 s | a white flash | a white full-screen fade in and out | CONFIRMED | |
| 167 .. 173 s | the Bungie logo on a pale background | "BUNGIE" in the HUD font with an arc and a blue dot on a pale gradient | DEPARTURE | drawn approximation of the logo picture |
| 173 .. 175 s | fade to black | the same | CONFIRMED | |
| 0 .. 175 s | the movie's sound track | the same track, decoded from `credits.bik` (`tools/assets/export_credits_audio.py`), 22.05 kHz stereo 16-bit PCM streamed from the disc (`/credits.dcm` in the root of both discs, built in `d40/audio/` and staged by `build_map.stage_credits`, 15.4 MB) | DEPARTURE | resampled to 22.05 kHz (the port's stream rate); silent if the file is missing |

## Acceptance checklist (compare on the boot, from the moment d40 is won)

- [ ] after x70 ends: no THANK YOU screen; the roll starts on black, the art fades in within 1.5 s, the music starts at once
- [ ] 0:02.6 "Dreamcast Port" enters at the bottom, "Jilted Valkyrie (X@JiltedValkyrie)" under it
- [ ] about 0:16 "Special Thank You" ... "Coffee" pass; three blank lines; "Project Lead / Jason Jones"
- [ ] text between the bars only (nothing over the black bars), white headings, blue names, no clipped line
- [ ] 2:31 the last line ("B. Wallace - Milo, Castle Argh") leaves the top
- [ ] 2:37 stars and the blue star; 2:45 white flash; 2:47 BUNGIE logo; 2:55 the title screen with its music
- [ ] a press of START, A, B, X, Y or a trigger at any time goes to the title at once; a button held from the end of d40 does not

#ifndef DISC_PROMPT_H
#define DISC_PROMPT_H
/* The map's folder is on the inserted disc -> 1 at once. Else the full-screen INSERT DISC N prompt (src/disc_swap.h) until it is, 1; B -> 0 (nothing was loaded
 * or changed). Call with the PVR running (loading_show) and no /cd file open. DISC_SWAP_PROMPT 0: always 1 (the old failure on a wrong disc). */
int disc_prompt_ensure(unsigned map);
/* #461: 1 when /cd reads (4 B of /cd/devmode.bin); else rows (errno, drive status), iso_reset and again, up to 12 times 500 ms apart. why: the row's caller. */
int disc_fs_heal(const char *why);
/* 1 while a prompt's drive look runs: it holds the drive, so nothing else may read /cd. */
int disc_look_busy(void);
/* 1: every map's /cd/<id>/map.bin is on the inserted disc (the emulator / GDemu single image): disc_prompt_ensure never prompts and the menus drop their
 * disc numbers (menu.single_image). Probed once (the first call; main.c at boot prints the "Disc swap:" row), then cached. 0 on a release CD-R. */
int disc_single_image(void);
/* The halves this image holds (src/disc_swap.h DISC_IMAGE_CAMPAIGN | DISC_IMAGE_MP): a single image's marker bits, else DISC_IMAGE_ALL (a release disc, or
 * an image made before the marker: nothing is known missing). F15.content: the menu's "... is not on this image" note and the CREDITS row read it. */
unsigned disc_image_halves(void);
/* F15.exec: the INSERT DISC N prompt for one file (path on /cd) instead of a map folder: 1 when it is there (at once, or after the swap), 0 on B. Always asks
 * (the caller decided a release disc with disc_hop_route); title is the screen's title (MULTIPLAYER, CAMPAIGN). */
int disc_prompt_file(const char *path, unsigned disc, const char *title);
#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
/* DISC GATE (GD-ROM images only: Makefile DISC_GATE=1 from PLAY_MODE gdrom; every other image compiles none of it). disc_gate_run: path NULL -> map's folder (the single-image
 * rule as disc_prompt_ensure), else that file on disc `disc`. Present -> 1 at once, nothing shown; else ui->show(disc) once per prompt and ui->frame() once a frame (draws the
 * menu with the pop-up; nonzero: B, cancelled -> 0) until the file reads. One "DISC GATE:" row when it prompted. disc_gate_ready: no wait, no prompt: the drive is ready and
 * path stats (a lobby tick that must not read an open drive). */
typedef struct { void *user; void (*show)(void *user, unsigned disc); int (*frame)(void *user); } disc_gate_ui_t;
int disc_gate_run(const char *path, unsigned disc, unsigned map, const disc_gate_ui_t *ui);
int disc_gate_ready(const char *path);
#endif
#endif

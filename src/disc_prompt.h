#ifndef DISC_PROMPT_H
#define DISC_PROMPT_H
/* The map's folder is on the inserted disc -> 1 at once. Else the full-screen INSERT DISC N prompt (src/disc_swap.h) until it is, 1; B -> 0 (nothing was loaded
 * or changed). Call with the PVR running (loading_show) and no /cd file open. DISC_SWAP_PROMPT 0: always 1 (the old failure on a wrong disc). */
int disc_prompt_ensure(unsigned map);
/* #461: 1 when /cd reads (4 B of /cd/devmode.bin); else rows (errno, drive status), iso_reset and again, up to 12 times 500 ms apart. why: the row's caller. */
int disc_fs_heal(const char *why);
/* 1: every map's /cd/<id>/map.bin is on the inserted disc (the emulator / GDemu single image): disc_prompt_ensure never prompts and the menus drop their
 * disc numbers (menu.single_image). Probed once (the first call; main.c at boot prints the "Disc swap:" row), then cached. 0 on a release CD-R. */
int disc_single_image(void);
/* The halves this image holds (src/disc_swap.h DISC_IMAGE_CAMPAIGN | DISC_IMAGE_MP): a single image's marker bits, else DISC_IMAGE_ALL (a release disc, or
 * an image made before the marker: nothing is known missing). F15.content: the menu's "... is not on this image" note and the CREDITS row read it. */
unsigned disc_image_halves(void);
/* F15.exec: the INSERT DISC N prompt for one file (path on /cd) instead of a map folder: 1 when it is there (at once, or after the swap), 0 on B. Always asks
 * (the caller decided a release disc with disc_hop_route); title is the screen's title (MULTIPLAYER, CAMPAIGN). */
int disc_prompt_file(const char *path, unsigned disc, const char *title);
#endif

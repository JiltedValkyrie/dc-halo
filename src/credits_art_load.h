#ifndef DCE_CREDITS_ART_LOAD_H
#define DCE_CREDITS_ART_LOAD_H
#include <kos.h>
#include "credits_art.h"
#include "credits_draw.h"

/* The carousel's pictures on the Dreamcast (Dreamcast only: PVR memory, the disc). Two slots of video memory hold the picture on the screen and the next
 * one; the next is read in 64 KB chunks, one chunk every CREDITS_ART_CHUNK_GAP ms while the current one shows, so a read never queues behind the music
 * stream's refills for long (a VQ picture is two chunks, a raw 565 one eight). The roll never waits for a picture: one that is not resident is not drawn.
 * Timing is logged to the serial line: every picture's chunks, total and worst chunk read, and a summary when the roll ends. */
#define CREDITS_ART_CHUNK (64 * 1024)   /* also the size of the staging chunk in main RAM: taken when the roll starts (credits_art_open), freed when it ends (credits_art_close) */
#define CREDITS_ART_CHUNK_GAP 120   /* ms between the chunks of a picture that is not on the screen yet */

/* Opens /cd/credits_art.pak (or `path`), validates it and takes two video memory slots. Fills `motion` (CREDITS_ART_MAX entries) and returns the picture count,
 * 0 when the pack is missing, damaged or video memory is short (the roll then keeps its drawn background). */
unsigned credits_art_open(const char *path, credits_motion_t motion[CREDITS_ART_MAX]);
/* Reads a picture completely now (the roll's first two, before the music starts). 0 = resident. */
int credits_art_load_now(unsigned index);
/* Once a frame: `current` is the picture on the screen. Reads one chunk of the next picture when its time has come (or of `current` if it is missing). */
void credits_art_pump(unsigned current);
/* The polygon header of a resident picture, or NULL when it is not (yet) resident. */
const pvr_poly_hdr_t *credits_art_header(unsigned index);
/* Frees the slots, the file and the staging chunk, and logs the summary. */
void credits_art_close(void);
/* The same, returning the main RAM bytes of the staging chunk it freed (0 when the roll holds nothing): for release_menu_buffers (level.c). */
size_t credits_art_release(void);

#endif

/* The disc swap state machine (docs/archive/campaign/MAPS.md "Two discs"): a map whose folder is not on the inserted disc asks for the right one and waits.
 * Portable (no KOS), host tested by tests/disc_swap_test.c (tests/test_disc_swap.py); src/disc_prompt.c wires it to the GD-ROM, the loading screen
 * and the pad.
 *
 * The decision is the PRESENCE of the map's folder, never a disc id: the single dev image (all ten maps on one disc) is never asked, and a random
 * CD, the other game disc or an unreadable disc all simply "do not have the folder". KOS needs nothing from us to read the new disc: fs_iso9660.c's
 * vblank handler (:1093-1113) clears percd_done when the drive reports OPEN / NO_DISC, and the next open or stat runs init_percd (:332-345:
 * iso_reset_locked, cdrom_reinit). iso_reset (:1082) forces the same, so `reset_fs` calls it before each check: it also covers an emulator that
 * changes the image without ever reporting the open lid. It breaks every open /cd handle (iso_break_all): the caller holds none across the prompt. */
#ifndef DISC_SWAP_H
#define DISC_SWAP_H

#include <stdint.h>

#define DISC_SWAP_RECHECK_MS 3000u   /* with the lid never seen open, look again this often (a disc swapped under an emulator) */

typedef enum { DISC_LID_OPEN, DISC_LID_BUSY, DISC_LID_READY } disc_lid_t;   /* open or no disc / spinning up or reading / ready */
typedef enum { DISC_SWAP_OK, DISC_SWAP_CANCELLED } disc_swap_result_t;

typedef struct {
    void *user;
    int (*present)(void *user, unsigned map);               /* the map's folder is readable on the inserted disc */
    void (*reset_fs)(void *user);                           /* make the file system read the disc again (iso_reset) */
    disc_lid_t (*lid)(void *user);
    int (*cancel)(void *user);                              /* B pressed (level, not edge) */
    void (*show)(void *user, unsigned map, int wrong_disc); /* draw INSERT DISC N; wrong_disc: a disc was put in and it is not that one */
    void (*wait)(void *user);                               /* one frame (the caller advances time) */
    uint32_t (*now_ms)(void *user);
} disc_swap_io_t;

/* The map's folder is on the disc -> DISC_SWAP_OK at once, nothing shown. Else the prompt: show, then wait for the lid to open and close (or, with the lid
 * never seen open, for DISC_SWAP_RECHECK_MS), look again, and repeat until the folder is there (OK) or B is pressed (CANCELLED). A wrong disc keeps
 * prompting: show(wrong_disc = 1). *prompts counts the shows (tests). */
disc_swap_result_t disc_swap_run(const disc_swap_io_t *io, unsigned map, unsigned *prompts);

/* The SINGLE-IMAGE RULE (her ruling 2026-10-26: "on the GDemu build it shouldn't ask for a disc and just load it"): every map 0..count-1 present on the
 * inserted disc -> 1. The emulator / GDemu image holds all ten; a release CD-R holds five, so it can never pass (each disc keeps its prompt). One present()
 * per map, stops at the first missing one. */
int disc_swap_all_present(const disc_swap_io_t *io, unsigned count);

/* The prompt with the rule: single_image -> DISC_SWAP_OK at once, nothing shown and nothing checked (a map file missing from a complete image is then the
 * caller's load error, never a prompt that cannot end); else disc_swap_run exactly. */
disc_swap_result_t disc_swap_ensure(const disc_swap_io_t *io, unsigned map, int single_image, unsigned *prompts);

#endif

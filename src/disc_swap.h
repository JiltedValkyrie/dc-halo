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

/* The SINGLE-IMAGE RULE (2026-10-26: "on the GDemu build it shouldn't ask for a disc and just load it"): every map 0..count-1 present on the
 * inserted disc -> 1. The emulator / GDemu image holds all ten; a release CD-R holds five, so it can never pass (each disc keeps its prompt). One present()
 * per map, stops at the first missing one. */
int disc_swap_all_present(const disc_swap_io_t *io, unsigned count);

/* The prompt with the rule: single_image -> DISC_SWAP_OK at once, nothing shown and nothing checked (a map file missing from a complete image is then the
 * caller's load error, never a prompt that cannot end); else disc_swap_run exactly. */
disc_swap_result_t disc_swap_ensure(const disc_swap_io_t *io, unsigned map, int single_image, unsigned *prompts);

/* The IMAGE MARKER (F15.content, Lead 2026-11-03, docs/archive/multiplayer/MP_PORT_PLAN.md sec 14.5 S1): /cd/image.bin, 16 bytes, written by the stager
 * (tools/stage_discs.py image_marker): "DCEIMG", version 1, flags (bit 0: single image), content bits (DISC_IMAGE_CAMPAIGN: the campaign, OUTPOST and
 * FIREFIGHT maps; DISC_IMAGE_MP: the MULTIPLAYER maps), 7 zero bytes. A single image of one half (the MULTIPLAYER-only build has no campaign map) is a
 * single image all the same; a release disc says single 0. An image without the file (every image made before it) keeps the presence rule. */
#define DISC_IMAGE_MARKER_BYTES 16u
#define DISC_IMAGE_CAMPAIGN 1u
#define DISC_IMAGE_MP 2u
#define DISC_IMAGE_ALL (DISC_IMAGE_CAMPAIGN | DISC_IMAGE_MP)   /* no marker or a release disc: no half is known missing, no warning */
typedef struct { uint8_t ok, single, content; } disc_image_t;
/* The n bytes read from the marker -> *out (ok 0 on a short, foreign or newer-version file: the caller keeps the old rule). */
void disc_image_parse(const uint8_t *bytes, unsigned n, disc_image_t *out);
/* The single-image decision: the marker's flag when it was read, else all_present() (the old rule, called only then). */
int disc_image_single(const disc_image_t *marker, int (*all_present)(void *user), void *user);
/* The halves the image holds: the marker's bits on a single image, else DISC_IMAGE_ALL (a release disc's other half is a disc swap away). */
unsigned disc_image_content(const disc_image_t *marker);

/* F15.exec (docs/archive/multiplayer/MP_PORT_PLAN.md sec 12.1, 14.4): the way to the other half's binary (MP.BIN on disc 3, HALO.BIN on disc 1). A single image
 * that holds the half: GO, no prompt (GDemu / emulator). A single image without it: NOT_HERE ("... is not on this image"). A release disc: PROMPT (INSERT DISC N
 * until the file is there, B back). want: DISC_IMAGE_MP or DISC_IMAGE_CAMPAIGN; content: disc_image_content. */
typedef enum { DISC_HOP_GO, DISC_HOP_PROMPT, DISC_HOP_NOT_HERE } disc_hop_t;
disc_hop_t disc_hop_route(int single_image, unsigned content, unsigned want);


/* One look at the drive with a time limit. KOS's disc reads can wait on the drive with no
 * limit, so the look runs on another thread while the caller keeps drawing frames; a look
 * that has not answered in time counts as "not this disc". */
#define DISC_LOOK_LIMIT_MS 4000u
typedef enum {
    DISC_LOOK_FOUND,
    DISC_LOOK_MISSING,
    DISC_LOOK_LATE
} disc_look_result_t;
typedef struct {
    void *user;
    int (*start)(void *user);                  /* begin a look; 0 while the last one still runs */
    int (*answered)(void *user, int *found);   /* 1 once the look is done, its result in *found */
    void (*frame)(void *user);                 /* one drawn frame */
    uint32_t (*now_ms)(void *user);
} disc_look_io_t;
/* Starts a look and draws frames until it answers or limit_ms passes (LATE). LATE at once
 * when the last look still runs. */
disc_look_result_t disc_look_run(const disc_look_io_t *io, uint32_t limit_ms);
/* Draws frames until no look runs (before anything else reads the disc). */
void disc_look_drain(const disc_look_io_t *io);
#endif

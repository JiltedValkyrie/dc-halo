/* INSERT DISC N: the Dreamcast side of the disc swap (src/disc_swap.h; docs/archive/campaign/MAPS.md "Two discs"). OpenCE has no disc swap (the Xbox game is one DVD): a
 * Dreamcast adaptation, the user's requirement: all ten maps are selectable on both discs, and starting a map that is on the other disc asks for it.
 *
 * The prompt is the loading screen (loading_show: the same art and font as every other wait, see loading.c) with the map's title as its title (G7), the line "INSERT DISC N",
 * and the hint line. The menu scene and the title music are NOT kept alive: the music is read from /cd/music.dat, which the swap breaks
 * (iso_break_all closes every open /cd handle), and main.c shuts both down before a level starts anyway; the cancel path (B) brings them back as it does
 * after any campaign. By the time this runs no /cd handle is open: the menu music is shut down, the previous level's paks, sfx groups and dialogue
 * streams are closed by level_view's cleanup, the credits and videos close their own. DREAMCAST MAGIC does not come here (its gallery.pak is on both discs).
 *
 * The single image (emulator / GDemu: all ten maps on one disc) never prompts, by rule and not only by presence: disc_single_image below.
 *
 * DISC_SWAP_PROMPT 0 restores the old behaviour (a map on the other disc fails with "<title> is on disc N"). */
#include <kos.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "disc_swap.h"
#include "disc_prompt.h"
#include "loading.h"
#include "map.h"
#include "menu.h"
#include "controls_dc.h"
#include "vmu.h"   /* F-VMU-LOADOUT: the Halo logo on every VMU at INSERT DISC */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#include "map_mp.h"   /* MULTIPLAYER: a match map is its netgame file in its folder (MP ELF only) */
#endif
#include "discio_route.h"   /* #461 probe: its fopen / fread go through the disc reader; LAST include (the probe below saves and restores disc_stats) */

#ifndef DISC_SWAP_PROMPT
#define DISC_SWAP_PROMPT 1
#endif

/* F15.exec: the same prompt for one root file of a release disc (MP.BIN on disc 3, HALO.BIN on disc 1) instead of a map folder: user = the request (NULL a map). */
typedef struct { const char *path, *title; unsigned disc; } file_ask_t;

/* The map folder is there when its map.bin can be stat'ed (every staged map has one; map_data_load reads it first); a file request: the file. */
static int present(void *user, unsigned map) {
    struct stat st;
    if (user) return stat(((const file_ask_t *)user)->path, &st) == 0;
    const map_info_t *mi = map_info(map);
    if (!mi) return 0;
    char path[48];
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    const map_mp_t *mm = map_mp(map);   /* MIDSHIP lives in hangemhigh's folder (map.c): its own file, not the host's map.bin */
    if (mm) snprintf(path, sizeof(path), "/cd/%s/%s", mm->folder, mm->netgame);
    else
#endif
    snprintf(path, sizeof(path), "/cd/%s/map.bin", mi->id);
    return stat(path, &st) == 0;
}

static void reset_fs(void *user) { (void)user; iso_reset(); }

static disc_lid_t lid(void *user) {
    (void)user;
    int status = 0, type = 0;
    if (cdrom_get_status(&status, &type) < 0) return DISC_LID_BUSY;   /* a command is running */
    if (status == CD_STATUS_OPEN || status == CD_STATUS_NO_DISC) return DISC_LID_OPEN;
    if (status == CD_STATUS_BUSY) return DISC_LID_BUSY;
    return DISC_LID_READY;
}

static int b_was_down;   /* B counts on its press, not while it is still held from the menu / the death screen that led here */
static int cancel(void *user) {
    (void)user;
    int have = 0;
    const int down = (controls_dc_menu_input(&have) & INPUT_BACK) != 0;
    const int pressed = down && !b_was_down;
    b_was_down = down;
    return pressed;
}

static void prompt_draw(const char *title, unsigned disc, int wrong) {   /* the map's prompt and F15.exec's file prompt */
    char stage[24];
    (void)wrong;   /* her rule 2026-12-04: the prompt never tells the player the disc in the drive is wrong; it asks again, same words */
    snprintf(stage, sizeof(stage), "INSERT DISC %u", disc);
    loading_set_banner("B: BACK TO MENU");
    loading_title(title);   /* G7 (Gouache 11-03): the screen's title is the level asked for, its name not repeated under it */
    loading_show_now(stage, "");   /* drawn at once: the prompt waits for the player, no load call redraws it */
}
static void show(void *user, unsigned map, int wrong) {
    const file_ask_t *a = user;
    if (a) { prompt_draw(a->title, a->disc, wrong); return; }
    const map_info_t *mi = map_info(map);
    prompt_draw(mi ? mi->title : NULL, mi ? (unsigned)mi->disc : 1u, wrong);
}

static void wait_frame(void *user) { (void)user; thd_sleep(33); }
static uint32_t now_ms(void *user) { (void)user; return (uint32_t)timer_ms_gettime64(); }

/* The SINGLE-IMAGE RULE: decided once, at the first call (main.c at boot, before any level), and kept: a single image is never swapped for a release disc
 * mid-session. The image marker /cd/image.bin (src/disc_swap.h, F15.content S1) says it when the stager wrote one: a single image of one half (the
 * MULTIPLAYER-only image holds no campaign map) is still a single image. Without the file (every older image) the presence rule decides as before:
 * all ten maps (disc_swap_all_present). No compile flag: one binary, one rule. */
static int single_image = -1;
static disc_image_t image_marker;
static int all_present(void *user) {
    (void)user;
    const disc_swap_io_t io = { NULL, present, reset_fs, lid, cancel, show, wait_frame, now_ms };
    return disc_swap_all_present(&io, MAP_COUNT);
}
int disc_single_image(void) {
    if (single_image < 0) {
        uint8_t b[DISC_IMAGE_MARKER_BYTES];
        int n = 0;
        const file_t f = fs_open("/cd/image.bin", O_RDONLY);
        if (f != FILEHND_INVALID) { n = (int)fs_read(f, b, sizeof(b)); fs_close(f); }
        disc_image_parse(b, n > 0 ? (unsigned)n : 0u, &image_marker);
        single_image = disc_image_single(&image_marker, all_present, NULL);
        if (image_marker.ok) printf("Disc swap: image marker: single %d, content %u\n", single_image, (unsigned)image_marker.content);
        else if (single_image) printf("Disc swap: SINGLE IMAGE: all %u maps present, disc prompts off\n", (unsigned)MAP_COUNT);
        else printf("Disc swap: release disc: not every map is on this disc, INSERT DISC prompts on\n");
    }
    return single_image;
}

unsigned disc_image_halves(void) {
    (void)disc_single_image();
    return disc_image_content(&image_marker);
}

/* The prompt of a map (ask NULL) or of one file (ask: always asks, the caller decided a release disc). */
static int prompt_run(file_ask_t *ask, unsigned map) {
    const disc_swap_io_t io = { ask, present, reset_fs, lid, cancel, show, wait_frame, now_ms };
    vmu_logo_all();   /* F-VMU-LOADOUT: a load follows; written only on an LCD not showing it yet */
    unsigned shown = 0;
    b_was_down = 1;   /* until B has been seen up once */
    const disc_swap_result_t r = disc_swap_ensure(&io, map, ask ? 0 : disc_single_image(), &shown);   /* single image: OK at once, a missing file is the load's error */
    if (shown) {
        loading_set_banner(NULL);
        if (!ask)   /* the file prompt's row is exec_hop's EXEC HOP (found) or none (B): gate 3 bytes */
            printf("Disc swap: map %u (disc %u) %s after %u prompt(s)\n", map, (unsigned)(map_info(map) ? map_info(map)->disc : 0),
                    r == DISC_SWAP_OK ? "found" : "cancelled", shown);
    }
    return r == DISC_SWAP_OK;
}

int disc_prompt_file(const char *path, unsigned disc, const char *title) {
    file_ask_t ask = { path, title, disc };
    return prompt_run(&ask, 0);
}

/* #461 (her b17 boot 2026-11-21, real hardware, GDEMU): after SAVE AND QUIT every /cd open failed (music.dat, dossier_fonts.pak, campaign/b40.dccp), RAM and VRAM were
 * fine (10 MB free), and a later fs_open of /cd/MP.BIN worked. KOS fs_iso9660.c iso_open answers ENODEV when init_percd fails and ENOENT when the root it holds is stale;
 * percd_done goes false on its own when the vblank handler sees the drive report OPEN / NO_DISC (iso_vblank) and a failed init_percd leaves the filesystem unread until
 * the next iso_reset. Nothing in the port reset it after a quit (the b15 boot did the same quit three times without the failure, so the trigger is the drive's state, not
 * the port's code). DCE adaptation: read 4 B of a file every image carries (/cd/devmode.bin) and, if it does not read, say why (errno, drive status) and iso_reset again, up to
 * DISC_HEAL_TRIES times 500 ms apart. 1: /cd reads. Healthy case: one open + one read that pulls one 2 KB sector through the KOS block cache (not free: ESTIMATE under 1 ms on a
 * real drive, unmeasured), no row. Like disc_prompt_ensure it wants NO /cd file open: iso_reset breaks every open /cd fd and aborts the CD stream, so it runs only where nothing is
 * (main.c after a level that is NOT left resident: the title audio starts after it; level.c before a level start: the menu music and the previous level are shut down). */
#define DISC_HEAL_TRIES 12   /* x 500 ms: her b17 failures lasted seconds (music, fonts, package, a few seconds apart), so the window is 6 s in the worst case, only on the failure path */
int disc_fs_heal(const char *why) {
    for (int t = 0; t < DISC_HEAL_TRIES; t++) {
        errno = 0;
        const disc_stats_t probe_saved = disc_stats;   /* the probe is not a load read: its opens and reads go back out of the counters */
        FILE *f = fopen("/cd/devmode.bin", "rb");
        const int open_errno = errno;   /* only meaningful when the open failed */
        size_t n = 0;
        if (f) {
            uint8_t b[4];
            n = fread(b, 1, sizeof(b), f);
            fclose(f);
            disc_stats = probe_saved;
            if (n == sizeof(b)) {
                if (t) printf("DISC HEAL (%s): /cd reads again after %d reset(s)\n", why, t);
                return 1;
            }
        }
        int status = -1, type = 0;
        const int rc = cdrom_get_status(&status, &type);
        printf("DISC HEAL (%s): /cd/devmode.bin %s (%s %d, drive rc %d status %d type %d), iso_reset, try %d\n", why, f ? "read short" : "did not open", f ? "got B" : "errno", f ? (int)n : open_errno, rc, status, type, t + 1);
        iso_reset();
        thd_sleep(500);
    }
    printf("DISC HEAL (%s): /cd still does not read after %d tries\n", why, DISC_HEAL_TRIES);
    return 0;
}

int disc_prompt_ensure(unsigned map) {
    if (!DISC_SWAP_PROMPT) return 1;   /* the caller's own check fails the load as before */
    return prompt_run(NULL, map);
}

#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
/* DISC GATE (GD-ROM images only, PLAY_MODE gdrom: Makefile DISC_GATE): the same swap state machine with the caller's pop-up instead of the loading screen, run while the
 * menu still draws (main.c disc_gate_menu). The pop-up's words are one generic sentence (menu_disc_popup); a second disc that is not the one is shown the same words. */
typedef struct { file_ask_t ask; const disc_gate_ui_t *ui; int cancelled; } gate_t;
static int gate_present(void *u, unsigned map) { gate_t *g = u; return present(g->ask.path ? &g->ask : NULL, map); }
static void gate_show(void *u, unsigned map, int wrong) {
    gate_t *g = u;
    const map_info_t *mi = g->ask.path ? NULL : map_info(map);
    (void)wrong;
    g->ui->show(g->ui->user, g->ask.path ? g->ask.disc : mi ? (unsigned)mi->disc : 1u);
}
static void gate_wait(void *u) { gate_t *g = u; if (g->ui->frame(g->ui->user)) g->cancelled = 1; }
static int gate_cancel(void *u) { return ((gate_t *)u)->cancelled; }
int disc_gate_run(const char *path, unsigned disc, unsigned map, const disc_gate_ui_t *ui) {
    gate_t g = { { path, NULL, disc }, ui, 0 };
    const disc_swap_io_t io = { &g, gate_present, reset_fs, lid, gate_cancel, gate_show, gate_wait, now_ms };
    unsigned shown = 0;
    const disc_swap_result_t r = path ? disc_swap_run(&io, 0, &shown) : disc_swap_ensure(&io, map, disc_single_image(), &shown);
    if (shown) printf("DISC GATE: %s (disc %u) %s after %u prompt(s)\n", path ? path : "map", path ? disc : (unsigned)(map_info(map) ? map_info(map)->disc : 0),
                      r == DISC_SWAP_OK ? "found" : "cancelled", shown);
    return r == DISC_SWAP_OK;
}
int disc_gate_ready(const char *path) {
    struct stat st;
    return lid(NULL) == DISC_LID_READY && stat(path, &st) == 0;
}
#endif

/* INSERT DISC N: the Dreamcast side of the disc swap (src/disc_swap.h; docs/archive/campaign/MAPS.md "Two discs"). OpenCE has no disc swap (the Xbox game is one DVD): a
 * Dreamcast adaptation, port requirement: all ten maps are selectable on both discs, and starting a map that is on the other disc asks for it.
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
#include "level.h"
#include "loading.h"
#include "map.h"
#include "menu.h"
#include "controls_dc.h"
#include "vmu.h"   /* F-VMU-LOADOUT: the Halo logo on every VMU at INSERT DISC */
#include "dce_mem.h"
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#include "map_mp.h"   /* MULTIPLAYER: a match map is its netgame file in its folder (MP ELF only) */
#endif
#include "discio_route.h"   /* #461 probe: its fopen / fread go through the disc reader; LAST include (the probe below saves and restores disc_stats) */

#ifndef DISC_SWAP_PROMPT
#define DISC_SWAP_PROMPT 1
#endif

/* F15.exec: the same prompt for one root file of a release disc (MP.BIN on disc 3, HALO.BIN on disc 1) instead of a map folder: user = the request (NULL a map). */
typedef struct { const char *path, *title; unsigned disc; } file_ask_t;

#define ASK_PATH_BYTES 48
#define DECIMAL_DIGITS_MAX 10u

/* Appends `text` at `at`, cut to fit `cap` with its end byte; returns the new end. */
static unsigned text_put(char *dst, unsigned at, unsigned cap, const char *text) {
    while (*text && at + 1u < cap) {
        dst[at] = *text;
        at++;
        text++;
    }
    dst[at] = '\0';
    return at;
}

/* Appends `value` in decimal, as text_put. */
static unsigned text_put_unsigned(char *dst, unsigned at, unsigned cap, unsigned value) {
    char digits[DECIMAL_DIGITS_MAX + 1u];
    unsigned n = DECIMAL_DIGITS_MAX;
    digits[n] = '\0';
    do {
        n--;
        digits[n] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value);
    return text_put(dst, at, cap, digits + n);
}

/* The file that says a request is on the inserted disc: a map's map.bin (every staged map has
 * one; map_data_load reads it first), or the requested file. 0: an unknown map. */
static int ask_path(const file_ask_t *ask, unsigned map, char *path) {
    if (ask) {
        text_put(path, 0, ASK_PATH_BYTES, ask->path);
        return 1;
    }
    const map_info_t *mi = map_info(map);
    if (!mi)
        return 0;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    const map_mp_t *mm = map_mp(map);   /* MIDSHIP lives in hangemhigh's folder: its own file */
    if (mm) {
        unsigned at = text_put(path, 0, ASK_PATH_BYTES, "/cd/");
        at = text_put(path, at, ASK_PATH_BYTES, mm->folder);
        at = text_put(path, at, ASK_PATH_BYTES, "/");
        text_put(path, at, ASK_PATH_BYTES, mm->netgame);
        return 1;
    }
#endif
    unsigned at = text_put(path, 0, ASK_PATH_BYTES, "/cd/");
    at = text_put(path, at, ASK_PATH_BYTES, mi->id);
    text_put(path, at, ASK_PATH_BYTES, "/map.bin");
    return 1;
}

/* The request is on the disc: a stat on this thread (the boot's single-image probe). */
static int present(void *user, unsigned map) {
    char path[ASK_PATH_BYTES];
    struct stat st;
    if (!ask_path(user, map, path))
        return 0;
    return stat(path, &st) == 0;
}

/* The drive look of a prompt: iso_reset (when asked) and the stat run on their own thread, so a
 * drive that never answers cannot stop the frames (disc_swap.h disc_look_run). A look still
 * running holds the drive: lid() then answers BUSY without asking it. */
#define LOOK_STACK_BYTES (8u * 1024u)
#define LOOK_LATE_ROWS 8u
static char look_file[ASK_PATH_BYTES];
static volatile int look_running;
static volatile int look_found;
static int look_reset_next;   /* reset_fs asked: the next look runs iso_reset first */
static int look_reset;

/* The readers stop once a prompt, on the look thread before its first reset (level.c): a
 * join stuck on the drive then makes the look late, never the frames. */
static volatile int readers_stopped;   /* written on the look thread, read after the drain */
static volatile int readers_had_tex;
static void readers_quiet(void) {
    if (readers_stopped)
        return;
    readers_stopped = 1;
    readers_had_tex = level_disc_readers_stop();
}

/* After a prompt, once no look runs: on B the texture reader starts again; on a found disc
 * the load that follows starts it. */
static void readers_back(disc_swap_result_t r) {
    if (readers_stopped && readers_had_tex && r != DISC_SWAP_OK)
        level_disc_readers_resume();
    readers_stopped = 0;
    readers_had_tex = 0;
}

static void *look_main(void *arg) {
    struct stat st;
    (void)arg;
    if (look_reset) {
        readers_quiet();
        iso_reset();
    }
    look_found = stat(look_file, &st) == 0;
    look_running = 0;
    return NULL;
}

typedef struct {
    const char *path;
    void (*frame)(void *user);
    void *frame_user;
} look_ask_t;

static int look_start(void *user) {
    const look_ask_t *a = user;
    if (look_running)
        return 0;
    text_put(look_file, 0, sizeof(look_file), a->path);
    look_reset = look_reset_next;
    look_reset_next = 0;
    look_running = 1;
    const kthread_attr_t attr = {
        .create_detached = true,
        .stack_size = LOOK_STACK_BYTES,
        .prio = PRIO_DEFAULT,
        .label = "disc-look",
    };
    if (!thd_create_ex(&attr, look_main, NULL))
        look_main(NULL);   /* no thread: look here, as before */
    return 1;
}
static int look_answered(void *user, int *found) {
    (void)user;
    if (look_running)
        return 0;
    *found = look_found;
    return 1;
}
static void look_frame(void *user) {
    const look_ask_t *a = user;
    a->frame(a->frame_user);
}
static uint32_t now_ms(void *user) { (void)user; return (uint32_t)timer_ms_gettime64(); }

static disc_look_io_t look_io(look_ask_t *a) {
    const disc_look_io_t io = { a, look_start, look_answered, look_frame, now_ms };
    return io;
}

static void look_late_row(const char *path) {
    static unsigned rows;
    if (rows >= LOOK_LATE_ROWS)
        return;
    rows++;
    printf("DISC SWAP: %s did not answer in %u ms, not this disc\n", path, DISC_LOOK_LIMIT_MS);
}

/* The request is on the disc, asked by a look with a time limit; frames go on meanwhile. */
static int look_present(const char *path, void (*frame)(void *), void *frame_user) {
    look_ask_t a = { path, frame, frame_user };
    const disc_look_io_t io = look_io(&a);
    const disc_look_result_t r = disc_look_run(&io, DISC_LOOK_LIMIT_MS);
    if (r == DISC_LOOK_LATE)
        look_late_row(path);
    return r == DISC_LOOK_FOUND;
}

/* Frames until no look holds the drive: whatever runs next may read the disc. */
static void look_drain(void (*frame)(void *), void *frame_user) {
    look_ask_t a = { NULL, frame, frame_user };
    const disc_look_io_t io = look_io(&a);
    disc_look_drain(&io);
}

static void reset_fs(void *user) { (void)user; iso_reset(); }
static void look_reset_fs(void *user) { (void)user; look_reset_next = 1; }

static disc_lid_t lid(void *user) {
    (void)user;
    if (look_running)
        return DISC_LID_BUSY;   /* a look holds the drive */
    int status = 0, type = 0;
    if (cdrom_get_status(&status, &type) < 0) return DISC_LID_BUSY;   /* a command is running */
    if (status == CD_STATUS_OPEN || status == CD_STATUS_NO_DISC) return DISC_LID_OPEN;
    if (status == CD_STATUS_BUSY) return DISC_LID_BUSY;
    return DISC_LID_READY;
}

static int b_was_down;   /* B counts on its press, not while it is still held from the menu / the death screen that led here */
static int b_pressed;   /* a press seen in any prompt frame, kept until the prompt ends */
static void b_read(void) {
    int have = 0;
    const int down = (controls_dc_menu_input(&have) & INPUT_BACK) != 0;
    if (down && !b_was_down)
        b_pressed = 1;
    b_was_down = down;
}
static int cancel(void *user) {
    (void)user;
    b_read();
    return b_pressed;
}

static char prompt_stage[24];   /* the prompt on screen ("" none): each frame draws it again */
static void prompt_draw(const char *title, unsigned disc, int wrong) {   /* the map's prompt and F15.exec's file prompt */
    (void)wrong;   /* 2026-12-04: the prompt never tells the player the disc in the drive is wrong; it asks again, same words */
    const unsigned at = text_put(prompt_stage, 0, sizeof(prompt_stage), "INSERT DISC ");
    text_put_unsigned(prompt_stage, at, sizeof(prompt_stage), disc);
    loading_set_banner("B: BACK TO MENU");
    loading_title(title);   /* G7 (Gouache 11-03): the screen's title is the level asked for, its name not repeated under it */
    loading_show_now(prompt_stage, "");   /* drawn at once */
}
static void show(void *user, unsigned map, int wrong) {
    const file_ask_t *a = user;
    if (a) { prompt_draw(a->title, a->disc, wrong); return; }
    const map_info_t *mi = map_info(map);
    prompt_draw(mi ? mi->title : NULL, mi ? (unsigned)mi->disc : 1u, wrong);
}

/* One frame of the prompt: drawn again, so page flips go on (the hang watchdog stays quiet). */
static void wait_frame(void *user) {
    (void)user;
    if (prompt_stage[0]) {
        loading_show_now(prompt_stage, "");
        b_read();   /* during a drive look too */
    }
    thd_sleep(33);
}
static int prompt_present(void *user, unsigned map) {
    char path[ASK_PATH_BYTES];
    if (!ask_path(user, map, path))
        return 0;
    return look_present(path, wait_frame, NULL);
}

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
    const disc_swap_io_t io = {
        ask, prompt_present, look_reset_fs, lid, cancel, show, wait_frame, now_ms
    };
    vmu_logo_all();   /* F-VMU-LOADOUT: a load follows; written only on an LCD not showing it yet */
    unsigned shown = 0;
    b_was_down = 1;   /* until B has been seen up once */
    b_pressed = 0;
    const disc_swap_result_t r = disc_swap_ensure(&io, map, ask ? 0 : disc_single_image(), &shown);   /* single image: OK at once, a missing file is the load's error */
    look_drain(wait_frame, NULL);   /* B during a look: the prompt stays until the drive is free */
    readers_back(r);
    prompt_stage[0] = 0;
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

/* #461 (b17 boot 2026-11-21, real hardware, GDEMU): after SAVE AND QUIT every /cd open failed (music.dat, dossier_fonts.pak, campaign/b40.dccp), RAM and VRAM were
 * fine (10 MB free), and a later fs_open of /cd/MP.BIN worked. KOS fs_iso9660.c iso_open answers ENODEV when init_percd fails and ENOENT when the root it holds is stale;
 * percd_done goes false on its own when the vblank handler sees the drive report OPEN / NO_DISC (iso_vblank) and a failed init_percd leaves the filesystem unread until
 * the next iso_reset. Nothing in the port reset it after a quit (the b15 boot did the same quit three times without the failure, so the trigger is the drive's state, not
 * the port's code). DCE adaptation: read 4 B of a file every image carries (/cd/devmode.bin) and, if it does not read, say why (errno, drive status) and iso_reset again, up to
 * DISC_HEAL_TRIES times 500 ms apart. 1: /cd reads. Healthy case: one open + one read that pulls one 2 KB sector through the KOS block cache (not free: ESTIMATE under 1 ms on a
 * real drive, unmeasured), no row. Like disc_prompt_ensure it wants NO /cd file open: iso_reset breaks every open /cd fd and aborts the CD stream, so it runs only where nothing is
 * (main.c after a level that is NOT left resident: the title audio starts after it; level.c before a level start: the menu music and the previous level are shut down). */
#define DISC_HEAL_TRIES 12   /* x 500 ms: b17 failures lasted seconds (music, fonts, package, a few seconds apart), so the window is 6 s in the worst case, only on the failure path */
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

int disc_look_busy(void) { return look_running; }

int disc_prompt_ensure(unsigned map) {
    if (!DISC_SWAP_PROMPT) return 1;   /* the caller's own check fails the load as before */
    return prompt_run(NULL, map);
}

#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
/* DISC GATE (GD-ROM images only, PLAY_MODE gdrom: Makefile DISC_GATE): the same swap state machine with the caller's pop-up instead of the loading screen, run while the
 * menu still draws (main.c disc_gate_menu). The pop-up's words are one generic sentence (menu_disc_popup); a second disc that is not the one is shown the same words. */
typedef struct {
    file_ask_t ask;
    const disc_gate_ui_t *ui;
    int cancelled;
    int shown;   /* the pop-up is up: a look's frames draw the menu, else they only wait */
} gate_t;
static void gate_wait(void *u);
static void gate_look_frame(void *u) {
    const gate_t *g = u;
    if (g->shown)
        gate_wait(u);
    else
        thd_sleep(33);
}
static int gate_present(void *u, unsigned map) {
    gate_t *g = u;
    char path[ASK_PATH_BYTES];
    if (!ask_path(g->ask.path ? &g->ask : NULL, map, path))
        return 0;
    return look_present(path, gate_look_frame, g);
}
static void gate_show(void *u, unsigned map, int wrong) {
    gate_t *g = u;
    const map_info_t *mi = g->ask.path ? NULL : map_info(map);
    (void)wrong;
    g->shown = 1;
    g->ui->show(g->ui->user, g->ask.path ? g->ask.disc : mi ? (unsigned)mi->disc : 1u);
}
static void gate_wait(void *u) { gate_t *g = u; if (g->ui->frame(g->ui->user)) g->cancelled = 1; }
static int gate_cancel(void *u) { return ((gate_t *)u)->cancelled; }
int disc_gate_run(const char *path, unsigned disc, unsigned map, const disc_gate_ui_t *ui) {
    gate_t g = { { path, NULL, disc }, ui, 0, 0 };
    const disc_swap_io_t io = {
        &g, gate_present, look_reset_fs, lid, gate_cancel, gate_show, gate_wait, now_ms
    };
    unsigned shown = 0;
    const disc_swap_result_t r = path ? disc_swap_run(&io, 0, &shown) : disc_swap_ensure(&io, map, disc_single_image(), &shown);
    look_drain(gate_look_frame, &g);   /* B during a look: the menu draws until the drive is free */
    readers_back(r);
    if (shown) printf("DISC GATE: %s (disc %u) %s after %u prompt(s)\n", path ? path : "map", path ? disc : (unsigned)(map_info(map) ? map_info(map)->disc : 0),
                      r == DISC_SWAP_OK ? "found" : "cancelled", shown);
    return r == DISC_SWAP_OK;
}
int disc_gate_ready(const char *path) {
    struct stat st;
    return lid(NULL) == DISC_LID_READY && stat(path, &st) == 0;
}
#endif

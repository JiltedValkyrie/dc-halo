/* F15.exec: the hop between the campaign ELF and the MULTIPLAYER ELF (exec_hop.h). KOS kernel/arch/dreamcast/kernel/exec.c arch_exec: IRQs off, the
 * buffer written back, arch_shutdown (sound, maple, G1 / cdrom hooks, PVR, timers, file systems), then a trampoline on the kernel stack copies length / 4 words
 * to 0x8C010000 and jumps there; the new binary starts KOS from zero. So the image must be the plain copy (tools/mp_exec_image.py: loaded at 0x8C010000,
 * length a multiple of 32), never the scrambled 1ST_READ.BIN. Nothing carries across: the settings come back from the VMU (HALOCFG) as on any boot.
 * RAM: one heap block of the image's size (MP.BIN about 2.1 MB) between the read and the jump, nothing resident; VRAM / AICA 0. */
#include <kos.h>
#include <arch/exec.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include "exec_hop.h"
#include "disc_prompt.h"
#include "disc_swap.h"
#include "loading.h"
#include "dce_mem.h"

/* One direction per ELF (gate 3: campaign text <= +1 KB, MP_PORT_PLAN.md sec 12.1): the campaign ELF only goes to MULTIPLAYER, the MP ELF only back. */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#define HOP_PATH "/cd/HALO.BIN"
#define HOP_TITLE "CAMPAIGN"
#define HOP_DISC 1u
#define HOP_HALF DISC_IMAGE_CAMPAIGN
#else
#define HOP_PATH "/cd/MP.BIN"
#define HOP_TITLE "MULTIPLAYER"
#define HOP_DISC 3u
#define HOP_HALF DISC_IMAGE_MP
#endif

/* PARITYTEST switch (MP_PORT_PLAN.md sec 12, Parity condition 3; Makefile / mk/mp.mk: SERIAL_VERBOSE): the single image of both takes the release disc's route
 * through disc_prompt_file, which finds the file at once: no INSERT DISC screen, no B, no lid wait (those need a real two-disc pair). Release images: 0. */
#ifndef MP_EXEC_FORCE_SWAP
#define MP_EXEC_FORCE_SWAP 0
#endif

#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
/* DISC GATE (GD-ROM images only): the hop's file and disc for main.c's pop-up, asked before the menu is shut down; 1 when a release disc must be asked for it. */
int exec_hop_gate(const char **path, unsigned *disc) {
    disc_hop_t route = disc_hop_route(disc_single_image(), disc_image_halves(), HOP_HALF);
    if (MP_EXEC_FORCE_SWAP && route == DISC_HOP_GO) route = DISC_HOP_PROMPT;
    *path = HOP_PATH; *disc = HOP_DISC;
    return route == DISC_HOP_PROMPT;
}
#endif

const char *exec_hop(int main_id) {
    disc_hop_t route = disc_hop_route(disc_single_image(), disc_image_halves(), HOP_HALF);
    if (MP_EXEC_FORCE_SWAP && route == DISC_HOP_GO) route = DISC_HOP_PROMPT;
    if (route == DISC_HOP_PROMPT && !disc_prompt_file(HOP_PATH, HOP_DISC, HOP_TITLE)) return NULL;   /* B: back to the menu, nothing read */
    const file_t f = route == DISC_HOP_NOT_HERE ? FILEHND_INVALID : fs_open(HOP_PATH, O_RDONLY);
    if (f == FILEHND_INVALID)   /* the marker says so, or an image made before F15.exec; after the prompt found it: a read error */
        return route == DISC_HOP_PROMPT ? HOP_TITLE " could not be read. Check the disc and try again." : HOP_TITLE " is not on this disc.";
    const ssize_t total = fs_total(f);
    const size_t size = total > 0 ? (size_t)total : 0u;   /* an error is no size: "could not be read" below */
    loading_title(HOP_TITLE);
    loading_show_now("", "");   /* the read takes a second or two: the loading screen, not the frozen menu */
    printf("EXEC HOP: " HOP_PATH " %lu B\n", (unsigned long)size);   /* gate 1 (largest >= image + 128 KB, MP_PORT_PLAN.md sec 12.1) reads the HEAPFRAG menu buffers row just above: release_menu_buffers ran in main.c's shutdown */
    /* arch_exec copies length / 4 words: the stager pads to 32 (mp_exec_image.check_image); a wrong size reads nothing */
    const int size_ok = size && !(size % 32u);
    void *buf = size_ok ? memalign(32, size) : NULL;
    size_t got = 0;
    while (buf && got < size) {   /* iso9660 reads are synchronous: nothing in flight on the drive at the jump */
        const ssize_t n = fs_read(f, (uint8_t *)buf + got, size - got);
        if (n <= 0) break;
        got += (size_t)n;
    }
    fs_close(f);
    if (!buf || got != size) {
        const char *why = (buf || !size_ok) ? HOP_TITLE " could not be read. Check the disc and try again." : "Not enough memory to start " HOP_TITLE ". Reset and try again.";
        free(buf);
        return why;
    }
    printf("EXEC HOP: " HOP_PATH " read, jump\n");
    hop_rec_store((volatile uint32_t *)HOP_REC_ADDR, main_id);   /* the landing page (exec_hop.h), after the read: a failed hop leaves none */
    fflush(stdout);
    arch_exec(buf, (uint32_t)size);   /* does not return */
}

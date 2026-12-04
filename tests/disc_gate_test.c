/* tests/disc_gate_test: the DISC GATE's decisions (src/disc_prompt.c disc_gate_run drives src/disc_swap.c with the menu pop-up as show and one menu frame as wait):
 * the disc already in -> OK, nothing shown; another disc -> the pop-up, the lid opened and closed with the right disc -> OK; a wrong disc in between -> the same pop-up again
 * (the gate draws the same words, never "wrong"); B -> CANCELLED (no start, no join). The file route (path) and the map route with the single-image rule (never asks). */
#include <stdio.h>
#include "disc_swap.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "disc_gate_test failed at line %d: %s\n", __LINE__, #c); return 2; } } while (0)

typedef struct {
    int present_after;     /* the frame from which the right disc reads (-1 never) */
    int lid_open_at, lid_close_at, b_at;
    int frame, shows, resets;
} fake_t;

static int present(void *u, unsigned map) { fake_t *f = u; (void)map; return f->present_after >= 0 && f->frame >= f->present_after; }
static void reset_fs(void *u) { ((fake_t *)u)->resets++; }
static disc_lid_t lid(void *u) { fake_t *f = u; return f->frame >= f->lid_open_at && f->frame < f->lid_close_at ? DISC_LID_OPEN : DISC_LID_READY; }
static int cancel(void *u) { fake_t *f = u; return f->b_at >= 0 && f->frame >= f->b_at; }
static void show(void *u, unsigned map, int wrong) { (void)map; (void)wrong; ((fake_t *)u)->shows++; }   /* the gate ignores `wrong`: one sentence */
static void wait_frame(void *u) { ((fake_t *)u)->frame++; }
static uint32_t now_ms(void *u) { return (uint32_t)((fake_t *)u)->frame * 16u; }

static disc_swap_result_t run(fake_t *f, int single, unsigned *shown) {
    const disc_swap_io_t io = { f, present, reset_fs, lid, cancel, show, wait_frame, now_ms };
    return disc_swap_ensure(&io, 0, single, shown);
}

int main(void) {
    unsigned shown;
    {   /* the disc is in: GO, no pop-up, no reset (no iso_reset breaks the title music) */
        fake_t f = { 0, 1000, 1000, -1, 0, 0, 0 };
        CHECK(run(&f, 0, &shown) == DISC_SWAP_OK && shown == 0 && f.shows == 0 && f.resets == 0);
    }
    {   /* another disc: the pop-up; open at 10, the right disc closed at 20: found */
        fake_t f = { 20, 10, 20, -1, 0, 0, 0 };
        CHECK(run(&f, 0, &shown) == DISC_SWAP_OK && shown == 1 && f.resets >= 1);
    }
    {   /* B while waiting: CANCELLED, nothing starts */
        fake_t f = { -1, 1000, 1000, 30, 0, 0, 0 };
        CHECK(run(&f, 0, &shown) == DISC_SWAP_CANCELLED && shown == 1);
    }
    {   /* a wrong disc first (open 5..10, still not there), then the right one (open 40..50): the pop-up is shown again, then found */
        fake_t f = { 50, 5, 10, -1, 0, 0, 0 };
        const disc_swap_io_t io = { &f, present, reset_fs, lid, cancel, show, wait_frame, now_ms };
        disc_swap_result_t r = DISC_SWAP_CANCELLED;
        unsigned n = 0;
        /* second lid cycle: move the window once the first closed */
        r = disc_swap_run(&io, 0, &n);
        CHECK(r == DISC_SWAP_OK && n >= 2);   /* the 3 s recheck path finds it at frame 50+ after the first wrong disc */
    }
    {   /* the single image (emulator / GDemu) never asks, even with the map missing */
        fake_t f = { -1, 1000, 1000, -1, 0, 0, 0 };
        CHECK(run(&f, 1, &shown) == DISC_SWAP_OK && shown == 0 && f.shows == 0);
    }
    {   /* F15.exec route: a release disc asks; a single image with the half goes at once; one without it says so */
        CHECK(disc_hop_route(0, DISC_IMAGE_ALL, DISC_IMAGE_MP) == DISC_HOP_PROMPT);
        CHECK(disc_hop_route(1, DISC_IMAGE_ALL, DISC_IMAGE_MP) == DISC_HOP_GO);
        CHECK(disc_hop_route(1, DISC_IMAGE_CAMPAIGN, DISC_IMAGE_MP) == DISC_HOP_NOT_HERE);
    }
    printf("disc_gate ok\n");
    return 0;
}

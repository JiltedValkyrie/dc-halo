/* src/disc_swap.c on the host (tests/test_disc_swap.py runs it): the INSERT DISC N state machine against a scripted drive. */
#include "disc_swap.h"

#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef struct {
    unsigned tick;
    /* the script: the lid at a tick, the disc in the drive at a tick, B at a tick */
    unsigned open_from, open_to;      /* lid open in [from, to) */
    unsigned busy_to;                 /* after closing: busy until this tick */
    unsigned swap_at;                 /* the disc in the drive becomes `disc_after` at this tick (0: never) */
    int disc_before, disc_after;      /* 0 none / unreadable, 1 or 2 */
    unsigned cancel_at;               /* B down at this tick (0: never) */
    int map_disc;                     /* the disc the map is on */
    /* what the machine did */
    unsigned present_calls, resets, shows, wrong_shows, present_while_open, present_while_busy;
} drive_t;

static int disc_now(const drive_t *d) { return d->swap_at && d->tick >= d->swap_at ? d->disc_after : d->disc_before; }
static int present(void *u, unsigned map) {
    drive_t *d = u;
    (void)map;
    d->present_calls++;
    if (d->tick >= d->open_from && d->tick < d->open_to) d->present_while_open++;
    if (d->tick >= d->open_to && d->tick < d->busy_to) d->present_while_busy++;
    return disc_now(d) == d->map_disc;
}
static void reset_fs(void *u) { ((drive_t *)u)->resets++; }
static disc_lid_t lid(void *u) {
    drive_t *d = u;
    if (d->tick >= d->open_from && d->tick < d->open_to) return DISC_LID_OPEN;
    if (d->tick >= d->open_to && d->tick < d->busy_to) return DISC_LID_BUSY;
    return DISC_LID_READY;
}
static int cancel(void *u) { drive_t *d = u; return d->cancel_at && d->tick >= d->cancel_at; }
static void show(void *u, unsigned map, int wrong) { drive_t *d = u; (void)map; d->shows++; if (wrong) d->wrong_shows++; }
static void wait(void *u) { ((drive_t *)u)->tick++; }
static uint32_t now(void *u) { return ((drive_t *)u)->tick * 33u; }

static disc_swap_io_t io(drive_t *d) {
    disc_swap_io_t i = { d, present, reset_fs, lid, cancel, show, wait, now };
    return i;
}

/* a disc as a set of maps (bit n: map n's folder is there), for the single-image rule */
typedef struct { unsigned mask, calls; } set_t;
static int set_present(void *u, unsigned map) { set_t *s = u; s->calls++; return (s->mask >> map) & 1u; }
static disc_swap_io_t set_io(set_t *s) {
    disc_swap_io_t i = { s, set_present, reset_fs, lid, cancel, show, wait, now };   /* only present is called */
    return i;
}

static int set_all_present(void *u) { const disc_swap_io_t i = set_io(u); return disc_swap_all_present(&i, 10); }

/* A drive look on another thread, scripted: it answers `answer_after` frames after its start
 * (0: never), `found` as its result. Time is the frame count x 33 ms. */
typedef struct {
    unsigned frames;
    unsigned starts;
    unsigned answer_at;
    unsigned answer_after;
    int running;
    int found;
} look_t;
static int look_start(void *u) {
    look_t *l = u;
    if (l->running)
        return 0;
    l->running = 1;
    l->starts++;
    l->answer_at = l->answer_after ? l->frames + l->answer_after : 0u;
    return 1;
}
static int look_answered(void *u, int *found) {
    look_t *l = u;
    if (l->running && l->answer_at && l->frames >= l->answer_at)
        l->running = 0;
    if (l->running)
        return 0;
    *found = l->found;
    return 1;
}
static void look_frame(void *u) { ((look_t *)u)->frames++; }
static uint32_t look_now(void *u) { return ((look_t *)u)->frames * 33u; }
static disc_look_io_t look_io(look_t *l) {
    disc_look_io_t i = { l, look_start, look_answered, look_frame, look_now };
    return i;
}

int main(void) {
    unsigned prompts;
    {   /* the dev image / the right disc: nothing is shown, nothing reset */
        drive_t d = { .disc_before = 1, .map_disc = 1 };
        const disc_swap_io_t i = io(&d);
        CHECK(disc_swap_run(&i, 0, &prompts) == DISC_SWAP_OK && prompts == 0 && d.shows == 0 && d.resets == 0 && d.present_calls == 1, "present: no prompt");
    }
    {   /* disc 1 in, a map of disc 2: open the lid, put disc 2 in, close it */
        drive_t d = { .disc_before = 1, .map_disc = 2, .open_from = 30, .open_to = 130, .busy_to = 170, .swap_at = 100, .disc_after = 2 };
        const disc_swap_io_t i = io(&d);
        CHECK(disc_swap_run(&i, 5, &prompts) == DISC_SWAP_OK && prompts == 1 && d.shows == 1 && d.wrong_shows == 0, "swap to the right disc: one prompt");
        CHECK(d.present_while_open == 0 && d.present_calls == 2, "no look while the lid is open (%u calls, %u open)", d.present_calls, d.present_while_open);
        CHECK(d.present_while_busy == 0 && d.resets == 1 && d.tick >= 170, "no look while spinning up; the file system reset once (tick %u)", d.tick);
    }
    {   /* the wrong disc is put back (the other disc, or a random CD): it says so and keeps asking, then the right one goes in */
        drive_t d = { .disc_before = 1, .map_disc = 2, .open_from = 20, .open_to = 40, .busy_to = 60, .swap_at = 25, .disc_after = 1 };
        const disc_swap_io_t i = io(&d);
        d.cancel_at = 0;
        /* a second swap is not scriptable in one struct: run to the wrong-disc show with B, then check */
        d.cancel_at = 400;
        CHECK(disc_swap_run(&i, 5, &prompts) == DISC_SWAP_CANCELLED && d.wrong_shows == 1 && prompts == 2, "wrong disc put back: NOT DISC N shown once, B cancels (%u shows, %u wrong)", d.shows, d.wrong_shows);
    }
    {   /* a CD that is not a game disc (nothing readable) */
        drive_t d = { .disc_before = 1, .map_disc = 2, .open_from = 20, .open_to = 40, .busy_to = 60, .swap_at = 25, .disc_after = 0, .cancel_at = 500 };
        const disc_swap_io_t i = io(&d);
        CHECK(disc_swap_run(&i, 5, &prompts) == DISC_SWAP_CANCELLED && d.wrong_shows == 1, "an unreadable disc keeps prompting");
    }
    {   /* B before anything: back to the menu, nothing was changed */
        drive_t d = { .disc_before = 1, .map_disc = 2, .cancel_at = 10 };
        const disc_swap_io_t i = io(&d);
        CHECK(disc_swap_run(&i, 5, &prompts) == DISC_SWAP_CANCELLED && prompts == 1 && d.resets == 0, "B cancels");
    }
    {   /* the lid is already open (no disc): wait for it to close, then look */
        drive_t d = { .disc_before = 0, .map_disc = 1, .open_from = 0, .open_to = 80, .busy_to = 110, .swap_at = 50, .disc_after = 1 };
        const disc_swap_io_t i = io(&d);
        CHECK(disc_swap_run(&i, 0, &prompts) == DISC_SWAP_OK && d.present_while_open == 1 && d.present_calls == 2 && d.resets == 1, "open lid at the start: the first look is the one before the prompt, then no look until it closes");
    }
    {   /* an emulator that swaps the image without ever reporting the lid: found by the periodic look, no wrong-disc text meanwhile */
        drive_t d = { .disc_before = 1, .map_disc = 2, .swap_at = 200, .disc_after = 2 };
        const disc_swap_io_t i = io(&d);
        CHECK(disc_swap_run(&i, 5, &prompts) == DISC_SWAP_OK && prompts == 1 && d.wrong_shows == 0, "swap with no lid event");
        CHECK(d.tick >= 200 && d.tick <= 200 + DISC_SWAP_RECHECK_MS / 33u + 2u, "found within the recheck period (tick %u)", d.tick);
        CHECK(d.resets >= 1 && d.resets <= 4, "a look every DISC_SWAP_RECHECK_MS, not every frame (%u resets)", d.resets);
    }
    {   /* SINGLE-IMAGE RULE truth table (disc_swap_all_present): a fake presence per map (bit = map on the disc) */
        static const struct { unsigned mask; int want; const char *what; } rows[] = {
            { 0x3FFu, 1, "all ten (emulator / GDemu image)" },
            { 0x01Fu, 0, "disc 1 (a10..b40)" },
            { 0x3E0u, 0, "disc 2 (c10..d40)" },
            { 0x1FFu, 0, "the last map missing" },
            { 0x3FEu, 0, "the first map missing" },
            { 0x000u, 0, "no game disc" },
        };
        for (unsigned k = 0; k < sizeof(rows) / sizeof(rows[0]); k++) {
            set_t s = { rows[k].mask, 0 };
            const disc_swap_io_t i = set_io(&s);
            CHECK(disc_swap_all_present(&i, 10) == rows[k].want, "all_present %s", rows[k].what);
        }
        set_t s = { 0x3FFu, 0 };
        const disc_swap_io_t i = set_io(&s);
        CHECK(disc_swap_all_present(&i, 0) == 0, "no maps is not a single image");
    }
    {   /* single image: OK at once, nothing shown or checked, even for a map whose file is missing (the caller's load reports it) */
        drive_t d = { .disc_before = 1, .map_disc = 2, .cancel_at = 10 };
        const disc_swap_io_t i = io(&d);
        prompts = 99;
        CHECK(disc_swap_ensure(&i, 5, 1, &prompts) == DISC_SWAP_OK && prompts == 0 && d.shows == 0 && d.present_calls == 0 && d.resets == 0, "single image: never prompts");
    }
    {   /* release disc (single 0): exactly disc_swap_run: the map on the other disc prompts, B cancels */
        drive_t d = { .disc_before = 1, .map_disc = 2, .cancel_at = 10 };
        const disc_swap_io_t i = io(&d);
        CHECK(disc_swap_ensure(&i, 5, 0, &prompts) == DISC_SWAP_CANCELLED && prompts == 1 && d.shows == 1, "release disc: the prompt as before");
        drive_t e = { .disc_before = 1, .map_disc = 1 };
        const disc_swap_io_t j = io(&e);
        CHECK(disc_swap_ensure(&j, 0, 0, &prompts) == DISC_SWAP_OK && prompts == 0 && e.shows == 0, "release disc, map present: no prompt");
    }
    {   /* F15.content image marker (tools/stage_discs.py image_marker writes these bytes; tests/test_disc_swap.py checks the Python side against them) */
        static const uint8_t mp_single[16] = { 'D', 'C', 'E', 'I', 'M', 'G', 1, 1, DISC_IMAGE_MP };
        static const uint8_t camp_single[16] = { 'D', 'C', 'E', 'I', 'M', 'G', 1, 1, DISC_IMAGE_CAMPAIGN };
        static const uint8_t release[16] = { 'D', 'C', 'E', 'I', 'M', 'G', 1, 0, DISC_IMAGE_ALL };
        static const uint8_t newer[16] = { 'D', 'C', 'E', 'I', 'M', 'G', 2, 1, DISC_IMAGE_MP };
        static const uint8_t no_half[16] = { 'D', 'C', 'E', 'I', 'M', 'G', 1, 1, 0 };
        static const uint8_t odd_bit[16] = { 'D', 'C', 'E', 'I', 'M', 'G', 1, 1, 4 };
        static const uint8_t foreign[16] = { 'H', 'A', 'L', 'O', 0 };
        disc_image_t mk;
        set_t none = { 0x000u, 0 }, all = { 0x3FFu, 0 };
        disc_image_parse(mp_single, 16, &mk);
        CHECK(mk.ok && mk.single && mk.content == DISC_IMAGE_MP, "MP-only single image parses");
        CHECK(disc_image_single(&mk, NULL, NULL) == 1, "the MP-only image is a single image with no campaign map");
        CHECK(disc_image_content(&mk) == DISC_IMAGE_MP, "its halves: MP only");
        disc_image_parse(camp_single, 16, &mk);
        CHECK(disc_image_single(&mk, NULL, NULL) == 1 && disc_image_content(&mk) == DISC_IMAGE_CAMPAIGN, "campaign-only single image");
        disc_image_parse(release, 16, &mk);
        CHECK(mk.ok && disc_image_single(&mk, NULL, NULL) == 0 && disc_image_content(&mk) == DISC_IMAGE_ALL, "release disc: prompts on, no half missing");
        const uint8_t *bad[] = { newer, no_half, odd_bit, foreign };
        for (unsigned k = 0; k < 4; k++) {
            disc_image_parse(bad[k], 16, &mk);
            CHECK(!mk.ok && disc_image_content(&mk) == DISC_IMAGE_ALL, "bad marker %u is ignored", k);
        }
        disc_image_parse(mp_single, 15, &mk);
        CHECK(!mk.ok, "a short file is ignored");
        disc_image_parse(NULL, 0, &mk);
        CHECK(!mk.ok, "no file: no marker");
        CHECK(disc_image_content(&mk) == DISC_IMAGE_ALL, "no marker: nothing is known missing (every older image)");
        CHECK(disc_image_single(&mk, set_all_present, &none) == 0 && none.calls == 1, "no marker: the old rule, a release disc");
        CHECK(disc_image_single(&mk, set_all_present, &all) == 1 && all.calls == 10, "no marker: the old rule, all ten maps");
        all.calls = 0;
        disc_image_parse(mp_single, 16, &mk);
        CHECK(disc_image_single(&mk, set_all_present, &all) == 1 && all.calls == 0, "a marker: the presence probe is not run");
    }
    {   /* F15.exec: the hop to the other half's binary */
        CHECK(disc_hop_route(1, DISC_IMAGE_ALL, DISC_IMAGE_MP) == DISC_HOP_GO, "single image of both halves: MULTIPLAYER at once, no prompt");
        CHECK(disc_hop_route(1, DISC_IMAGE_ALL, DISC_IMAGE_CAMPAIGN) == DISC_HOP_GO, "... and the way back");
        CHECK(disc_hop_route(1, DISC_IMAGE_CAMPAIGN, DISC_IMAGE_MP) == DISC_HOP_NOT_HERE, "campaign-only single image: MULTIPLAYER is not on it");
        CHECK(disc_hop_route(1, DISC_IMAGE_MP, DISC_IMAGE_CAMPAIGN) == DISC_HOP_NOT_HERE, "MP-only single image: CAMPAIGN is not on it");
        CHECK(disc_hop_route(1, DISC_IMAGE_MP, DISC_IMAGE_MP) == DISC_HOP_GO, "its own half: no prompt");
        CHECK(disc_hop_route(0, DISC_IMAGE_ALL, DISC_IMAGE_MP) == DISC_HOP_PROMPT, "release disc: INSERT DISC 3");
        CHECK(disc_hop_route(0, DISC_IMAGE_ALL, DISC_IMAGE_CAMPAIGN) == DISC_HOP_PROMPT, "release disc 3: INSERT DISC 1");
    }
    {   /* a drive look with a time limit */
        look_t l = { .answer_after = 3, .found = 1 };
        const disc_look_io_t i = look_io(&l);
        CHECK(disc_look_run(&i, DISC_LOOK_LIMIT_MS) == DISC_LOOK_FOUND && l.frames == 3,
              "a quick look: found, frames drawn while it ran (%u)", l.frames);
        l = (look_t){ .answer_after = 2, .found = 0 };
        CHECK(disc_look_run(&i, DISC_LOOK_LIMIT_MS) == DISC_LOOK_MISSING, "a quick look: missing");
        l = (look_t){ .answer_after = 0 };
        const unsigned limit_frames = (DISC_LOOK_LIMIT_MS + 32u) / 33u;
        CHECK(disc_look_run(&i, DISC_LOOK_LIMIT_MS) == DISC_LOOK_LATE && l.frames == limit_frames,
              "a stuck look: late after the limit, a frame drawn each wait (%u)", l.frames);
        CHECK(disc_look_run(&i, DISC_LOOK_LIMIT_MS) == DISC_LOOK_LATE && l.starts == 1,
              "the stuck look still runs: no second look, late at once");
        l.answer_at = l.frames + 5u;
        l.found = 1;
        disc_look_drain(&i);
        CHECK(!l.running && l.frames == limit_frames + 5u, "drain: frames until the look returns");
        l.answer_after = 1;
        CHECK(disc_look_run(&i, DISC_LOOK_LIMIT_MS) == DISC_LOOK_FOUND && l.starts == 2,
              "after it returned, a new look starts");
        const unsigned before = l.frames;
        disc_look_drain(&i);
        CHECK(l.frames == before, "drain with no look running draws nothing");
    }
    printf(failures ? "FAILED %d\n" : "disc_swap ok\n", failures);
    return failures != 0;
}

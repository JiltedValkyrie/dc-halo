/* Host test of src/ambient.c on top of the real src/sfx.c (hardware seam faked, as in tests/sfx_test.c) and a bank + sfx index that
 * tests/test_ambient.py writes with tools/assets/ambient_bank.py and tools/assets/sfx_areas.py.
 *   gcc -std=gnu11 -Wall -Wextra -Werror -I src -I third_party/SH4DER-PVR/third_party/sh4zam/include tests/ambient_test.c -lm -o out/ambient_test.exe
 * Run: ambient_test <fixture dir>   (a relative name: sfx.c keeps 64 byte path buffers)
 * Fixture (see tests/test_ambient.py): area bspA with 4 clusters, bspB with 2; loop clips tags 101..106 (A B C D E F), detail tag 900. */
#undef NDEBUG
#include <assert.h>
#include <malloc.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define memalign(a, n) malloc(n)
#define SFX_HW_EXTERNAL 1

typedef uint32_t sfxhnd_t;
#define SFXHND_INVALID 0

enum { E_LOAD = 1, E_UNLOAD, E_STOP, E_STOPALL, E_CHFREE, E_UPDATE, E_LOOPPLAY, E_PLAY, E_CHALLOC };
typedef struct { int type, a, b, c; } ev_t;
static ev_t ev[65536];
static int nev;
static void note(int type, int a, int b, int c) {
    assert(nev < 65536);
    ev[nev++] = (ev_t){type, a, b, c};
}
static int count_ev(int type) {
    int n = 0;
    for (int i = 0; i < nev; i++) n += ev[i].type == type;
    return n;
}

static struct { uint8_t first; size_t size; uint32_t rate; int live; } hn[512];
static uint32_t next_handle = 1;
static int next_chan = 40;
static int chan_vol[128], chan_pan[128];

static sfxhnd_t hw_load(const void *adpcm, size_t padded, uint32_t rate) {
    uint32_t h = next_handle++;
    hn[h].first = ((const uint8_t *)adpcm)[0];
    hn[h].size = padded;
    hn[h].rate = rate;
    hn[h].live = 1;
    note(E_LOAD, (int)h, (int)padded, 0);
    return h;
}
static void hw_unload(sfxhnd_t h) { assert(hn[h].live); hn[h].live = 0; note(E_UNLOAD, (int)h, 0, 0); }
static int hw_play(sfxhnd_t h, int vol, int pan) { assert(hn[h].live); note(E_PLAY, (int)h, vol, pan); return 3; }
static void hw_stop(int chan) { note(E_STOP, chan, 0, 0); }
static void hw_stop_all(void) { note(E_STOPALL, 0, 0, 0); }
static int hw_chn_alloc(void) { note(E_CHALLOC, next_chan, 0, 0); return next_chan++; }
static void hw_chn_free(int chan) { note(E_CHFREE, chan, 0, 0); }
static uint32_t hw_reserved_bytes(void) { return 0; }
static float hw_duck(void) { return 1.0f; }
static int hw_loop_play(int chan, sfxhnd_t h, int vol, int pan, uint32_t rate, uint32_t loopend) {
    (void)rate; (void)loopend;
    assert(hn[h].live);
    chan_vol[chan] = vol; chan_pan[chan] = pan;
    note(E_LOOPPLAY, chan, (int)h, vol);
    return chan;
}
static void hw_chan_update(int chan, int vol, int pan) { chan_vol[chan] = vol; chan_pan[chan] = pan; note(E_UPDATE, chan, vol, pan); }

static char root[64];
const char *map_root(void) { return root; }
int loading_read(FILE *file, long offset, void *data, size_t bytes) {
    if (fseek(file, offset, SEEK_SET)) return 0;
    return fread(data, 1, bytes, file) == bytes;
}
void loading_show(const char *a, const char *b) { (void)a; (void)b; }

static int ticks;
#define SFX_HW_HAS_NOW 1
static uint64_t hw_now_ms(void) { return (uint64_t)ticks * 33u; }   /* the class limit needs the clock: one frame is 33 ms */
#include "../src/sndclass.c"   /* sfx.c scales every sound by its class gain (hs sound_class_set_gain) */
#include "../src/sfx.c"
#include "../src/ambient.c"

static char dir[64];
static char bank_path[96];

static int fixture_cluster(const float p[3]) {
    if (p[0] == 10 && p[1] == 0) return 0;
    if (p[0] == 30 && p[1] == 0) return 1;
    if (p[0] == 5 && p[1] == 5) return 0;
    if (p[0] == 0 && p[1] == 10) return 2;
    if (p[0] == 0 && p[1] == -20) return 3;
    return -1;
}

static ambient_view_t view = {{0, 0, 0}, {1, 0, 0}, 0, 0, 0, 0
#if OCEAN_GALLERY
    , 0   /* sea_gain 0 = unset (full), as before the field existed (F-OCEAN-GALLERY) */
#endif
};
static void run(int n) {
    for (int i = 0; i < n; i++) { ambient_update(1.0f / 30.0f, &view); ticks++; }
}

/* the channel a clip tag (101..106 loops) was started on by the most recent E_LOOPPLAY of it, -1 none */
static int chan_of(int tag) {
    for (int i = nev - 1; i >= 0; i--)
        if (ev[i].type == E_LOOPPLAY && hn[ev[i].b].first == (uint8_t)tag) return ev[i].a;
    return -1;
}
static int chan_live(int chan) {   /* started and not freed since */
    for (int i = nev - 1; i >= 0; i--) {
        if (ev[i].type == E_CHFREE && ev[i].a == chan) return 0;
        if (ev[i].type == E_CHALLOC && ev[i].a == chan) return 1;
    }
    return 0;
}
static int near_vol(int chan, int want, int tol) {
    if (chan < 0 || abs(chan_vol[chan] - want) > tol) {
        printf("chan %d vol %d, want %d +- %d\n", chan, chan >= 0 ? chan_vol[chan] : -1, want, tol);
        return 0;
    }
    return 1;
}
static int detail_plays(void) {
    int n = 0;
    for (int i = 0; i < nev; i++) n += ev[i].type == E_PLAY && hn[ev[i].a].first == (uint8_t)(900 & 255);
    return n;
}

/* OpenCE structure_bsp_definitions.c :210-268 written out as the pair order of the strict upper triangle */
static void test_pas_formula(void) {
    enum { N = 9 };
    uint8_t table[N * (N - 1) / 2];
    for (unsigned i = 0; i < sizeof(table); i++) table[i] = (uint8_t)(i * 7 + 3);
    amb_bsp_t fake;
    memset(&fake, 0, sizeof(fake));
    fake.cluster_count = N;
    fake.pas_len = sizeof(table);
    amb_bspr = &fake;
    amb_pas = table;
    unsigned idx = 0;
    for (int r = 0; r < N; r++)
        for (int c = r + 1; c < N; c++, idx++) {
            assert(pas_distance(r, c) == table[idx]);
            assert(pas_distance(c, r) == table[idx]);
        }
    assert(idx == sizeof(table));
    for (int c = 0; c < N; c++) assert(pas_distance(c, c) == 0);
    assert(pas_distance(-1, 2) == 255 && pas_distance(2, N) == 255);
    assert(pas_audible(0) && pas_audible(126) && !pas_audible(127) && !pas_audible(255) && pas_audible(0x85));   /* bit 7 is masked off */
    amb_pas = NULL;
    assert(pas_distance(1, 2) == 255 && pas_distance(3, 3) == 0);
    amb_bspr = NULL;
}

static void test_init_failures(void) {
    assert(ambient_init("bspA", "nowhere/ambient.bin", fixture_cluster) == -1);
    assert(ambient_init("bspA", NULL, fixture_cluster) == -1);
    assert(ambient_init("nosuchbsp", bank_path, fixture_cluster) == -1);
    char bad[96];
    snprintf(bad, sizeof(bad), "%s/sfx/ambient_trunc.bin", dir);
    assert(ambient_init("bspA", bad, fixture_cluster) == -1);
    snprintf(bad, sizeof(bad), "%s/sfx/ambient_magic.bin", dir);
    assert(ambient_init("bspA", bad, fixture_cluster) == -1);
    snprintf(bad, sizeof(bad), "%s/sfx/ambient_align.bin", dir);
    assert(ambient_init("bspA", bad, fixture_cluster) == -1);
    assert(ambient_loop_count() == 0);
    ambient_update(0.1f, &view);   /* a no-op, not a crash */
    ambient_set_paused(1);
    ambient_shutdown();
    ambient_shutdown();
}

int main(int argc, char **argv) {
    if (argc < 2) { printf("usage: ambient_test <fixture dir>\n"); return 2; }
    snprintf(dir, sizeof(dir), "%s", argv[1]);
    snprintf(root, sizeof(root), "%s", dir);
    snprintf(bank_path, sizeof(bank_path), "%s/sfx/ambient.bin", dir);
    test_pas_formula();

    assert(sfx_init() == 0);
    assert(sfx_enter_area("bspA") == 0);
    test_init_failures();

    /* ---- init: the BSP's two blocks are read and uploaded, the scenery gets its clusters ---- */
    int loads = count_ev(E_LOAD);
    assert(ambient_init("bspA", bank_path, fixture_cluster) == 0);
    assert(count_ev(E_LOAD) - loads == 7);                 /* 6 loop clips + the detail clip */
    assert(amb_bspr->ssce_count == 5 && amb_bspr->cluster_count == 4);
    assert(amb_row_cluster[0] == 0 && amb_row_cluster[1] == 1 && amb_row_cluster[2] == 0 && amb_row_cluster[3] == 2 && amb_row_cluster[4] == 3);
    assert(ambient_bed_lsnd() == -1 && ambient_loop_count() == 0);

    /* ---- start: camera in cluster 0 under palette 0 (lsnd 0: loops A fade in over 1 s, B at once) ---- */
    view.cluster = 0; view.bg_palette = 0; view.sound_env = 0;
    run(1);
    assert(ambient_bed_lsnd() == 0);
    int a = chan_of(101), b = chan_of(102), d = chan_of(104), e = chan_of(105);
    assert(a >= 0 && b >= 0 && d >= 0 && e >= 0 && chan_of(106) < 0 && chan_of(103) < 0);
    assert(sfx_loop_count() == 4 && ambient_loop_count() == 4);
    run(44);
    assert(near_vol(a, 127, 8));                            /* 0.5 after the 1 s fade in */
    assert(near_vol(b, 64, 4));                             /* 0.25, no fade-in flag */
    assert(near_vol(d, 26, 4));                             /* loop D: gain 1 x min/d = 1/10 */
    assert(near_vol(e, 58, 4));                             /* loop E: 0.8 x 2/7.07 */
    assert(chan_pan[d] > 200 && chan_pan[e] > 150 && chan_pan[e] < chan_pan[d]);   /* both to the right, D nearer the axis */
    assert(chan_pan[a] == 128 && chan_pan[b] == 128);       /* the bed is unpanned */
    /* inside the minimum distance (loop D: 1.0) the pan shrinks by d / min (dsound_sdl.c spatialize), 0.5 away it is half of the full 0.75 */
    view.cam[0] = 9.5f;
    run(2);
    assert(chan_pan[d] >= 170 && chan_pan[d] <= 180);
    view.cam[0] = 0.0f;
    run(2);
    assert(chan_pan[d] > 200);
    /* only the nearest two scenery loops sound: p1 is out of range, p3 and p4 sit in clusters the PAS rules out */
    assert(chan_of(106) < 0);

    /* ---- the detail of lsnd 0: first one period (1..2 s) after the bed started, then every period + the clip length ---- */
    run(30 * 8);
    assert(detail_plays() >= 2 && detail_plays() <= 10);
    int first = -1;
    for (int i = 0; i < nev; i++) if (ev[i].type == E_PLAY && hn[ev[i].a].first == (uint8_t)(900 & 255)) { first = i; break; }
    assert(first >= 0 && ev[first].b >= 90 && ev[first].b <= 104 && ev[first].c == 128);   /* 0.4 x 255, centred */

    /* ---- palette 1 (lsnd 1): A stays on its voice and rises to 0.8, B fades out over 0.5 s and is released, C starts at once ---- */
    int a_before = chan_of(101);
    view.cluster = 1; view.bg_palette = 1;
    run(1);
    assert(ambient_bed_lsnd() == 1 && chan_of(103) >= 0);
    run(40);
    assert(chan_of(101) == a_before);                       /* the same voice: no second copy at another phase */
    assert(near_vol(a_before, 204, 8));
    assert(!chan_live(b) && near_vol(chan_of(103), 77, 4)); /* B released, C = 0.3 */

    /* ---- hysteresis: F (p3) is 1.07 times as loud as the sounding D here: D keeps its voice; at 2.4 times F takes it over ---- */
    view.cam[1] = 4;
    run(10);
    assert(chan_of(106) < 0 && chan_live(chan_of(104)));
    view.cam[1] = 7;
    run(5);
    assert(chan_of(106) >= 0);
    view.cam[1] = 0;
    run(70);   /* F out of the picks again (the farther one: 0.06 against D's 0.1) */

    /* ---- no palette: every bed voice fades out and is freed, the scenery stays ---- */
    view.bg_palette = -1;
    run(1);
    assert(ambient_bed_lsnd() == -1);
    run(60);
    assert(!chan_live(a_before) && !chan_live(chan_of(103)));
    assert(ambient_loop_count() == 2 && sfx_loop_count() == 2);

    /* ---- the sound environment gate (scenario.c :1311-1337) and the camera outside every cluster ---- */
    view.bg_palette = 0; view.sound_env = -1;
    run(3);
    assert(ambient_bed_lsnd() == -1);
    view.sound_env = 0;
    run(1);
    assert(ambient_bed_lsnd() == 0);
    view.cluster = -1;
    run(1);
    assert(ambient_bed_lsnd() == -1);
    view.cluster = 0;
    run(120);
    assert(ambient_bed_lsnd() == 0);
    int a2 = chan_of(101);
    assert(near_vol(a2, 127, 8));

    /* ---- ducking under dialogue: 0.7, down 0.03 per tick, up 0.007 per tick (sound_manager.c :3429-3445) ---- */
    view.dialogue = 1;
    run(5);
    assert(fabsf(amb_duck - 0.85f) < 0.02f);
    run(20);
    assert(fabsf(amb_duck - 0.7f) < 0.001f);
    assert(near_vol(a2, 89, 6));
    view.dialogue = 0;
    run(20);
    assert(fabsf(amb_duck - 0.84f) < 0.01f);
    run(60);
    assert(amb_duck == 1.0f && near_vol(a2, 127, 8));

    /* ---- pause: silent at once with the phase kept (no stop), a short ramp back ---- */
    int plays = count_ev(E_LOOPPLAY), stops = count_ev(E_CHFREE);
    ambient_set_paused(1);
    for (unsigned i = 0; i < SFX_MAX_LOOPS; i++) if (loops[i].active) assert(chan_vol[loops[i].chan] == 0);
    int quiet = nev;
    run(10);
    assert(nev == quiet);                                   /* paused: nothing is sent */
    ambient_set_paused(0);
    run(2);
    assert(chan_vol[a2] > 0 && chan_vol[a2] < 127);         /* ramping */
    run(12);
    assert(near_vol(a2, 127, 8));
    assert(count_ev(E_LOOPPLAY) == plays && count_ev(E_CHFREE) == stops);

    /* ---- pause while a loop is already stopping (a ramp sfx_loop_update owns): it must not hang at its volume over the menu ---- */
    {
        amb_voice_t *stopping = NULL;
        for (int i = 0; i < AMBIENT_BED_VOICES; i++)
            if (amb_bed[i].chan >= 0 && amb_bed[i].loop != amb_bed[0].loop && !stopping) stopping = &amb_bed[i];
        if (!stopping) for (int i = 0; i < AMBIENT_SSCE_VOICES; i++) if (amb_sc[i].chan >= 0 && !stopping) stopping = &amb_sc[i];
        assert(stopping);
        int chan = stopping->chan;
        assert(chan_vol[chan] > 60);
        voice_stop(stopping);                                   /* the ramp: 64 volume steps per update, released at 0 */
        assert(chan_live(chan));
        ambient_set_paused(1);
        for (unsigned i = 0; i < SFX_MAX_LOOPS; i++) if (loops[i].active) assert(chan_vol[loops[i].chan] == 0);
        assert(!chan_live(chan));                               /* ramped out and freed inside the pause */
        ambient_set_paused(0);
        run(40);
    }

    /* ---- the camera moves next to p3 (cluster 2): F takes the quieter fading voice's slot; D and E are out of the PAS and fade out ---- */
    view.cam[0] = 0; view.cam[1] = 9; view.cluster = 2;
    run(1);
    int f = chan_of(106);
    assert(f >= 0);
    int e_chan = chan_of(105);
    run(20);
    assert(chan_live(e_chan) && chan_vol[e_chan] < 58);   /* E: still fading out (2 s), quieter */
    run(60);
    assert(!chan_live(e_chan) && !chan_live(chan_of(104)));
    assert(near_vol(f, 153, 6));                           /* 0.6 x min/d with d = 1 inside the minimum distance */
    assert(ambient_loop_count() == 3);                     /* bed A and B (the cluster keeps palette 0) + F */
    view.cam[1] = 0; view.cluster = 0;
    run(100);

    /* ---- the details of a scenery are timed only while its cluster is serviced: a return starts a fresh period ---- */
    view.bg_palette = -1;
    run(60);
    view.cam[1] = -5; view.cluster = 3;
    run(45);
    int n1 = detail_plays();
    assert(n1 >= 1);
    view.cam[1] = 0; view.cluster = 0;
    run(60);
    assert(detail_plays() == n1);
    view.cam[1] = -5; view.cluster = 3;
    run(10);   /* 0.33 s: the new 0.5 s period has not run out */
    assert(detail_plays() == n1);
    run(30);
    assert(detail_plays() > n1);
    view.bg_palette = 0; view.cam[1] = 0; view.cluster = 0;
    run(40);

    /* ---- shutdown: every loop stopped at once, every channel freed, a second call and an update are harmless ---- */
    ambient_shutdown();
    sfx_loop_update(); sfx_loop_update();   /* loops stopped with a ramp before are released by the next updates */
    assert(ambient_loop_count() == 0 && sfx_loop_count() == 0);
    assert(count_ev(E_CHALLOC) == count_ev(E_CHFREE));
    int after = nev;
    ambient_update(0.5f, &view);
    ambient_set_paused(1);
    ambient_shutdown();
    assert(nev == after);

    /* ---- a BSP whose blocks are not part of the area: loads, but nothing sounds ---- */
    assert(sfx_enter_area("bspB") == 0);
    assert(ambient_init("bspB", bank_path, fixture_cluster) == 0);
    view.cluster = 0; view.bg_palette = 0; view.sound_env = 0;
    run(40);
    assert(ambient_loop_count() == 0 && sfx_loop_count() == 0);
    ambient_shutdown();

    /* ---- init again on bspA after an earlier session (state reset) ---- */
    assert(sfx_enter_area("bspA") == 0);
    assert(ambient_init("bspA", bank_path, fixture_cluster) == 0);
    assert(ambient_bed_lsnd() == -1 && ambient_loop_count() == 0);
    ambient_update(0.1f, &view);    /* 3 ticks */
    ambient_update(0.5f, &view);    /* a long frame counts for 4 ticks at most: loop A (1 s fade in) is at 7/30 of its gain */
    assert(ambient_bed_lsnd() == 0 && ambient_loop_count() > 0);
    assert(chan_vol[chan_of(101)] > 5 && chan_vol[chan_of(101)] < 45);
    ambient_shutdown();
    sfx_shutdown();
    assert(count_ev(E_CHALLOC) == count_ev(E_CHFREE));

    /* ---- gameplay order (AUDIO_TIERS.md): deferred, ambient_init reads the beds only; the details follow ambient_preload_details ---- */
    assert(sfx_init() == 0);
    assert(sfx_enter_area("bspA") == 0);
    loads = count_ev(E_LOAD);
    ambient_defer_details(1);
    assert(ambient_init("bspA", bank_path, fixture_cluster) == 0);
    ambient_defer_details(0);
    assert(count_ev(E_LOAD) - loads == 6);                 /* the 6 loop clips (ambl) */
    assert(ambient_preload_details() == 1);                /* the detail block (ambd) */
    assert(count_ev(E_LOAD) - loads == 7);
    assert(ambient_preload_details() == 0);                /* resident: nothing more */
    ambient_shutdown();
    assert(ambient_preload_details() == 0);                /* no bank: no-op */
    sfx_shutdown();
    printf("ambient_test: ok\n");
    return 0;
}

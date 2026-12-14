/* Host test of src/sfx.c: budget, index versions 1/2, group cap, block preload (one sequential read), per-tag no-repeat pick,
 * looping voices (quantised updates, packet cap, ramped stop, teardown before eviction and before shutdown).
 * The hardware seam (hw_*) is faked: the test defines SFX_HW_EXTERNAL and includes sfx.c, so it also sees its statics.
 *   gcc -std=gnu11 -Wall -Wextra -Werror -I src tests/sfx_test.c -o out/sfx_test.exe
 * Run from the folder tests/test_sfx.py fills: sfx_test <v2 dir> <v1 dir> <wide dir> <bad dir> (relative names: sfx.c keeps
 * 64 byte path buffers). tests/test_sfx.py builds the fixtures with tools/assets/sfx_areas.py. */
#undef NDEBUG
#include <assert.h>
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static size_t alloc_limit = (size_t)-1;   /* test_alloc_hole: the biggest read buffer the heap can give (a fragmented heap) */
static void *test_memalign(size_t n) { return n > alloc_limit ? NULL : malloc(n); }
#define memalign(a, n) test_memalign(n)
#define SFX_HW_EXTERNAL 1
#define SFX_HW_HAS_FREQ 1
#define SFX_HW_HAS_NOW 1
#define SFX_LOOP_PACKETS_PER_TICK 2

typedef uint32_t sfxhnd_t;
#define SFXHND_INVALID 0

enum { E_LOAD = 1, E_UNLOAD, E_STOP, E_STOPALL, E_CHFREE, E_UPDATE, E_LOOPPLAY, E_PLAY, E_CHALLOC, E_FREQ };
typedef struct { int type, a, b, c; } ev_t;
static ev_t ev[8192];
static int nev;
static void note(int type, int a, int b, int c) {
    assert(nev < 8192);
    ev[nev++] = (ev_t){type, a, b, c};
}
static int count_ev(int type) {
    int n = 0;
    for (int i = 0; i < nev; i++) n += ev[i].type == type;
    return n;
}
static int find_ev(int type, int a) {   /* index of the first event, -1 none */
    for (int i = 0; i < nev; i++) if (ev[i].type == type && ev[i].a == a) return i;
    return -1;
}

static struct { uint8_t first, last; size_t size; uint32_t rate; int live; } hn[512];
static uint32_t next_handle = 1;
static uint32_t reserved;
static int next_chan = 50, chan_exhausted, play_chan = 3, last_vol, last_pan, last_loopend, last_freq;
static uint32_t last_play_handle;

static sfxhnd_t hw_load(const void *adpcm, size_t padded, uint32_t rate) {
    uint32_t h = next_handle++;
    hn[h].first = ((const uint8_t *)adpcm)[0];
    hn[h].last = ((const uint8_t *)adpcm)[padded - 1];
    hn[h].size = padded;
    hn[h].rate = rate;
    hn[h].live = 1;
    note(E_LOAD, (int)h, (int)padded, 0);
    return h;
}
static void hw_unload(sfxhnd_t h) { assert(hn[h].live); hn[h].live = 0; note(E_UNLOAD, (int)h, 0, 0); }
static int hw_play(sfxhnd_t h, int vol, int pan) {
    assert(hn[h].live);
    last_play_handle = h; last_vol = vol; last_pan = pan;
    note(E_PLAY, (int)h, vol, pan);
    return play_chan;
}
static void hw_stop(int chan) { note(E_STOP, chan, 0, 0); }
static void hw_stop_all(void) { note(E_STOPALL, 0, 0, 0); }
static int hw_chn_alloc(void) {
    if (chan_exhausted) return -1;
    note(E_CHALLOC, next_chan, 0, 0);
    return next_chan++;
}
static void hw_chn_free(int chan) { note(E_CHFREE, chan, 0, 0); }
static uint32_t hw_reserved_bytes(void) { return reserved; }
static int hw_loop_play(int chan, sfxhnd_t h, int vol, int pan, uint32_t rate, uint32_t loopend) {
    assert(hn[h].live);
    last_vol = vol; last_pan = pan; last_loopend = (int)loopend; last_freq = (int)rate;
    note(E_LOOPPLAY, chan, (int)h, vol);
    return chan;
}
static void hw_chan_update(int chan, int vol, int pan) { note(E_UPDATE, chan, vol, pan); }
static void hw_chan_freq(int chan, int hz) { note(E_FREQ, chan, hz, 0); }
static uint64_t fake_ms;
static uint64_t hw_now_ms(void) { return fake_ms; }
static float hw_duck(void) { return 1.0f; }

static int reads;
static long last_read_offset;
static size_t last_read_bytes;
static char root[64];
const char *map_root(void) { return root; }
int loading_read(FILE *file, long offset, void *data, size_t bytes) {
    ++reads;
    last_read_offset = offset;
    last_read_bytes = bytes;
    if (fseek(file, offset, SEEK_SET)) return 0;
    return fread(data, 1, bytes, file) == bytes;
}
void loading_show(const char *a, const char *b) { (void)a; (void)b; }
static uint32_t block_read_max = 128u << 10;   /* sfx.c's own bound, lowered below to split the fixture's small block */
#define SFX_BLOCK_READ_MAX block_read_max

#include "../src/sndclass.c"   /* sfx.c scales every sound by its class gain (hs sound_class_set_gain) */
#include "../src/sfx.c"

static void use(const char *dir) {
    snprintf(root, sizeof(root), "%s", dir);
}
static uint32_t entry_of(uint32_t tag, uint32_t perm) {
    const tag_row *t = find_tag(tag);
    assert(t && perm < t->count);
    return t->first + perm;
}
static uint8_t fill_of(uint32_t tag, uint32_t perm) { return (uint8_t)(tag + perm); }   /* tests/test_sfx.py fixture pattern */

static void test_budget(void) {
    reserved = 0;
    assert(sfx_budget_bytes() == 1792u * 1024u);          /* Alpha map: no dialogue streams */
    reserved = 64 * 1024;
    assert(sfx_budget_bytes() == 1728u * 1024u);          /* campaign map: two 16 KB x 2 streams */
    reserved = 4u * 1024 * 1024;
    assert(sfx_budget_bytes() == 0);                      /* never wraps */
    reserved = 0;
}

static void test_blocks_and_mask(const char *dir) {
    use(dir);
    assert(sfx_init() == 0);
    assert(index_version == 4 && group_count == 5 && block_count == 3);
    sfx_block_t steps, amb, voice;
    assert(sfx_block_find("steps", &steps) == 0 && sfx_block_find("amb", &amb) == 1 && sfx_block_find("voice", &voice) == 2);
    assert(sfx_block_find("nope", NULL) == -1);
    assert(steps.count == 5 && steps.area_mask == 0xffffffffu && !steps.loop);
    assert(amb.count == 2 && amb.loop && amb.area_mask == 1u);        /* area "a" is index 0 */
    assert(voice.area_mask == 2u);
    assert(entries[steps.first].group == group_count - 1);             /* the play group is last */
    assert(sfx_enter_area("a") == 0);
    assert(sfx_block_in_area(0) && sfx_block_in_area(1) && !sfx_block_in_area(2));
    assert(sfx_enter_area("b") == 0);
    assert(sfx_block_in_area(0) && !sfx_block_in_area(1) && sfx_block_in_area(2));
    assert(sfx_enter_area("missing") == -1 && !sfx_block_in_area(1) && sfx_block_in_area(0));
    assert(sfx_enter_area("a") == 0);

    /* one sequential read for the whole block, entries uploaded from RAM in file order, tails zeroed */
    reads = 0; nev = 0;
    assert(sfx_preload_block(steps.first, steps.count) == 5);
    assert(reads == 1);
    assert(last_read_offset == (long)entries[steps.first].offset);
    assert(last_read_bytes == entries[steps.first + 4].offset + entries[steps.first + 4].size - entries[steps.first].offset);
    assert(count_ev(E_LOAD) == 5);
    uint32_t bytes = 0;
    for (uint32_t i = 0; i < steps.count; i++) {
        const sfx_entry *e = &entries[steps.first + i];
        assert(slots[steps.first + i].handle && slots[steps.first + i].pinned);
        sfxhnd_t h = slots[steps.first + i].handle;
        assert(hn[h].first == fill_of(e->tag, e->perm));
        assert(hn[h].size == ((e->size + 31u) & ~31u));
        assert(hn[h].last == (e->size == hn[h].size ? fill_of(e->tag, e->perm) : 0));   /* the pad past the data is zero */
        if (i) assert(slots[steps.first + i].handle > slots[steps.first + i - 1].handle);   /* file order */
        bytes += e->size;
    }
    assert(sfx_resident_bytes() == bytes);
    reads = 0;
    assert(sfx_preload_block(steps.first, steps.count) == 5 && reads == 0);   /* already resident: no read */
    assert(sfx_preload_block(steps.first, 0) == -1);
    assert(sfx_preload_block(entry_count, 1) == -1);
    assert(sfx_preload_block(steps.first, entry_count) == -1);

    /* per-tag no-repeat mask (OpenCE try_to_reset_permutations): the first three plays are all different; after a reset the
     * previous pick counts as played, so every play differs from the one before and every window of three from the last
     * reset holds all three permutations */
    int played[300];
    uint32_t h100[3], prev = 0;
    for (int p = 0; p < 3; p++) h100[p] = slots[entry_of(100, (uint32_t)p)].handle;
    for (int k = 0; k < 300; k++) {
        fake_ms += 1000;   /* the class limit: each play finds the earlier ones ended */
        assert(sfx_play(100, 200, 128) == play_chan);
        assert(last_play_handle != prev);
        prev = last_play_handle;
        played[k] = -1;
        for (int p = 0; p < 3; p++) if (h100[p] == last_play_handle) played[k] = p;
        assert(played[k] >= 0);
        if (k == 2) assert(played[0] != played[1] && played[1] != played[2] && played[0] != played[2]);
        if (k >= 4 && k % 2 == 0) assert(played[k - 2] != played[k - 1] && played[k - 1] != played[k] && played[k - 2] != played[k]);
    }
    uint32_t h101a = slots[entry_of(101, 0)].handle, h101b = slots[entry_of(101, 1)].handle;
    prev = 0;
    for (int k = 0; k < 40; k++) {                    /* two permutations alternate strictly */
        fake_ms += 1000;
        assert(sfx_play(101, 100, 128) == play_chan);
        assert(last_play_handle == h101a || last_play_handle == h101b);
        assert(last_play_handle != prev);
        prev = last_play_handle;
    }
    assert(sfx_play(5, 100, 128) == -1);              /* not resident */
    assert(sfx_play(77777, 100, 128) == -1);          /* unknown tag */
    sfx_play(100, 999, -5);
    assert(last_vol == 255 && last_pan == 0);         /* clamped */
    sfx_play(100, -3, 400);
    assert(last_vol == 0 && last_pan == 255);

    /* the per-entry path still reads once per permutation; unplayable (stereo) entries never load */
    reads = 0;
    assert(sfx_preload(5) == 3 && reads == 3);
    assert(sfx_preload(9) == -1);
    assert(sfx_preload(11) == 1);

    /* FIREFIGHT's capped preload (Halo: DCE DEPARTURE): the first N playable permutations only; a play picks among the resident ones; a later full preload adds the rest */
    sfx_shutdown();
    assert(sfx_init() == 0);
    reads = 0;
    assert(sfx_preload_n(5, 2) == 2 && reads == 2);
    assert(sfx_preload_n(5, 2) == 2 && reads == 2);   /* already resident: no new read */
    assert(sfx_play(5, 100, 128) == play_chan);
    assert(sfx_preload_n(5, 0) == -1);                /* a cap of none loads none (and leaves the two resident ones alone) */
    assert(sfx_preload(5) == 3 && reads == 3);        /* the full preload adds the third */

    /* a block that does not fit loads nothing at all */
    sfx_shutdown();
    assert(sfx_init() == 0);
    reserved = SFX_AICA_POOL_BYTES - SFX_MARGIN_BYTES - 300;   /* budget 300 bytes; the steps block is 314 */
    reads = 0; nev = 0;
    assert(sfx_block_find("steps", &steps) == 0);
    assert(sfx_preload_block(steps.first, steps.count) == -1);
    assert(sfx_resident_bytes() == 0 && count_ev(E_LOAD) == 0 && reads == 0);
    reserved = 0;
    sfx_shutdown();

    /* a heap with no hole for the whole run (a30_a after a baked scene): the read cap halves down to the longest clip, the block still loads, in more reads
     * and never with a larger buffer; a heap with no hole even for one clip loads nothing and says so */
    assert(sfx_init() == 0);
    assert(sfx_block_find("steps", &steps) == 0);
    uint32_t longest = 0, span = entries[steps.first + 4].offset + entries[steps.first + 4].size - entries[steps.first].offset;
    for (uint32_t i = 0; i < steps.count; i++) if (entries[steps.first + i].size > longest) longest = entries[steps.first + i].size;
    assert(span > 2 * longest);
    alloc_limit = span - 32;   /* the whole run does not fit */
    reads = 0;
    assert(sfx_preload_block(steps.first, steps.count) == 5);
    assert(reads >= 2 && reads <= 5 && count_ev(E_LOAD) >= 5);
    sfx_shutdown();
    assert(sfx_init() == 0);
    alloc_limit = longest - 32;   /* not even the longest clip */
    reads = 0;
    assert(sfx_preload_block(steps.first, steps.count) == -1 && reads == 0 && sfx_resident_bytes() == 0);
    alloc_limit = (size_t)-1;
    sfx_shutdown();
}

static void test_loops(const char *dir) {
    use(dir);
    assert(sfx_init() == 0 && sfx_enter_area("a") == 0);
    sfx_block_t amb, steps;
    assert(sfx_block_find("amb", &amb) == 1 && sfx_block_find("steps", &steps) == 0);
    assert(sfx_loop_start(amb.first, 100, 128) == -1);        /* not resident */
    assert(sfx_preload_block(amb.first, amb.count) == 2);
    assert(sfx_preload_block(steps.first, steps.count) == 5);
    assert(sfx_loop_start(steps.first, 100, 128) == -1);      /* resident but not a loop entry */
    assert(count_ev(E_CHALLOC) == 0);

    nev = 0;
    uint32_t le = entry_of(200, 0);
    assert(entries[le].flags & SFX_ENTRY_LOOP);
    int c0 = sfx_loop_start(le, 101, 130);
    assert(c0 >= 50 && sfx_loop_count() == 1);
    assert(last_loopend == (int)entries[le].samples && last_freq == (int)entries[le].rate);
    assert(ev[find_ev(E_LOOPPLAY, c0)].c == 100);              /* start volume quantised to steps of 4 */
    /* #363 (src/level.c script_loop_update): a resident loop entry is found by its clip's tag; the loop on a channel is recognised until it fades out */
    assert(sfx_loop_entry_of(200) == le && sfx_loop_entry_of(7) == UINT32_MAX && sfx_loop_entry_of(99999) == UINT32_MAX);   /* 7: a one-shot, not in a loop block */
    assert(sfx_loop_playing(c0, le) && !sfx_loop_playing(c0, le + 1) && !sfx_loop_playing(c0 + 99, le) && !sfx_loop_playing(-1, le));

    sfx_loop_set(c0, 100, 128);
    assert(sfx_loop_update() == 0);                            /* same quantised volume and pan: no packet */
    sfx_loop_set(c0, 101, 131);
    assert(sfx_loop_update() == 0);                            /* still the same quantised volume (steps of 4) and pan (steps of 8) */
    sfx_loop_set(c0, 140, 200);
    nev = 0;
    assert(sfx_loop_update() == 1 && count_ev(E_UPDATE) == 1);
    assert(ev[0].a == c0 && ev[0].b == 140 && ev[0].c == 200);
    assert(sfx_loop_update() == 0);
    sfx_loop_set(c0 + 99, 5, 5);                               /* unknown channel: ignored */

    /* the packet cap spreads a burst over several ticks and starves nobody */
    int c[4];
    c[0] = c0;
    for (int i = 1; i < 4; i++) c[i] = sfx_loop_start(entry_of(i & 1 ? 201 : 200, 0), 0, 128);
    assert(sfx_loop_count() == 4);
    for (int i = 0; i < 4; i++) { assert(c[i] >= 0); sfx_loop_set(c[i], 40 + 40 * i, 128); }
    nev = 0;
    assert(sfx_loop_update() == 2);
    assert(sfx_loop_update() == 2);
    assert(sfx_loop_update() == 0);
    for (int i = 0; i < 4; i++) assert(find_ev(E_UPDATE, c[i]) >= 0);

    /* stop: ramp to 0, then key off and free, then the channel is reusable */
    for (int i = 1; i < 4; i++) sfx_loop_kill(c[i]);
    assert(sfx_loop_count() == 1);
    sfx_loop_set(c[0], 200, 128);
    assert(sfx_loop_update() == 1);
    nev = 0;
    sfx_loop_stop(c[0]);
    sfx_loop_set(c[0], 255, 128);                              /* a stopping loop ignores new targets */
    assert(!sfx_loop_playing(c[0], le));                      /* #363: fading out */
    int guard = 0, last = 1000;
    while (sfx_loop_count() && guard++ < 20) {
        int before = nev;
        sfx_loop_update();
        for (int i = before; i < nev; i++)
            if (ev[i].type == E_UPDATE) { assert(ev[i].b < last); last = ev[i].b; }
    }
    assert(sfx_loop_count() == 0 && last == 0);
    assert(guard == 5);                                        /* 200 -> 136 -> 72 -> 8 -> 0, then key off */
    assert(find_ev(E_STOP, c[0]) > find_ev(E_UPDATE, c[0]) && find_ev(E_CHFREE, c[0]) > find_ev(E_STOP, c[0]));

    /* no channel left: the start fails cleanly and leaves no loop behind */
    chan_exhausted = 1;
    assert(sfx_loop_start(le, 100, 128) == -1 && sfx_loop_count() == 0);
    chan_exhausted = 0;
    int all[SFX_MAX_LOOPS + 1];
    for (int i = 0; i < SFX_MAX_LOOPS; i++) assert((all[i] = sfx_loop_start(le, 50, 128)) >= 0);
    assert(sfx_loop_start(le, 50, 128) == -1);                 /* out of loop slots */
    for (int i = 0; i < SFX_MAX_LOOPS; i++) sfx_loop_kill(all[i]);
    assert(sfx_loop_count() == 0);


    /* an eviction of the clip a loop plays stops the loop first */
    sfx_enter_area("a");                                        /* unpin everything */
    sfxhnd_t loop_clip = slots[le].handle;
    assert(loop_clip);
    int lc = sfx_loop_start(le, 90, 128);
    assert(lc >= 0);
    assert(sfx_preload(11) == 1);                               /* pinned */
    uint32_t seven = entries[entry_of(7, 0)].size;
    reserved = SFX_AICA_POOL_BYTES - SFX_MARGIN_BYTES - (64 + seven);   /* room for the pinned clip and tag 7 only */
    nev = 0;
    assert(sfx_preload(7) == 1);
    assert(!hn[loop_clip].live && sfx_loop_count() == 0);
    int stop_at = find_ev(E_STOP, lc), unload_at = find_ev(E_UNLOAD, (int)loop_clip);
    assert(stop_at >= 0 && unload_at > stop_at && find_ev(E_CHFREE, lc) > stop_at);
    reserved = 0;

    /* shutdown: loops first (key off + free), then stop_all, then the unloads */
    sfx_enter_area("a");
    assert(sfx_preload_block(amb.first, amb.count) == 2);
    int l1 = sfx_loop_start(le, 90, 128), l2 = sfx_loop_start(entry_of(201, 0), 90, 128);
    assert(l1 >= 0 && l2 >= 0 && sfx_loop_count() == 2);
    nev = 0;
    sfx_shutdown();
    assert(sfx_loop_count() == 0);
    int all_at = -1, first_unload = -1;
    for (int i = 0; i < nev; i++) {
        if (ev[i].type == E_STOPALL && all_at < 0) all_at = i;
        if (ev[i].type == E_UNLOAD && first_unload < 0) first_unload = i;
    }
    assert(find_ev(E_CHFREE, l1) >= 0 && find_ev(E_CHFREE, l2) >= 0);
    assert(find_ev(E_CHFREE, l1) < all_at && find_ev(E_CHFREE, l2) < all_at && all_at < first_unload);
    assert(find_ev(E_STOP, l1) < find_ev(E_CHFREE, l1) && find_ev(E_STOP, l2) < find_ev(E_CHFREE, l2));
    for (uint32_t h = 1; h < next_handle; h++) assert(!hn[h].live);   /* nothing leaked */
}

/* sfx_loop_set_pitch: a ratio of the clip's baked rate in 1/256, quantised to 4/256, clamped to a quarter..4x, one extra packet only when it moved */
static void test_pitch(const char *dir) {
    use(dir);
    assert(sfx_init() == 0 && sfx_enter_area("a") == 0);
    sfx_block_t amb;
    assert(sfx_block_find("amb", &amb) == 1 && sfx_preload_block(amb.first, amb.count) == 2);
    uint32_t le = entry_of(200, 0), rate = entries[le].rate;
    int c = sfx_loop_start(le, 100, 128);
    assert(c >= 0);
    nev = 0;
    sfx_loop_set_pitch(c, SFX_PITCH_ONE);
    assert(sfx_loop_update() == 0 && count_ev(E_FREQ) == 0);          /* a loop starts at the clip's own rate */
    sfx_loop_set_pitch(c, 512);
    assert(sfx_loop_update() == 1 && count_ev(E_FREQ) == 1 && count_ev(E_UPDATE) == 0);
    assert(ev[find_ev(E_FREQ, c)].b == (int)(2 * rate));              /* twice the baked rate, in Hz */
    sfx_loop_set_pitch(c, 513);                                       /* inside the same quantum (4/256) */
    assert(sfx_loop_update() == 0);
    sfx_loop_set_pitch(c, 100000);
    nev = 0;
    assert(sfx_loop_update() == 1 && ev[0].type == E_FREQ && ev[0].b == (int)(4 * rate));   /* clamped to four times */
    sfx_loop_set_pitch(c, -5);
    nev = 0;
    assert(sfx_loop_update() == 1 && ev[0].type == E_FREQ && ev[0].b == (int)(rate / 4));    /* and to a quarter */
    sfx_loop_set_pitch(c, 300);                                       /* 300 -> 300 (+2 & ~3 = 300) */
    sfx_loop_set(c, 200, 40);
    nev = 0;
    assert(sfx_loop_update() == 2 && ev[0].type == E_UPDATE && ev[1].type == E_FREQ);   /* volume/pan packet, then the frequency packet */
    assert(ev[1].b == (int)((uint64_t)rate * 300 / 256));
    /* the packet cap counts the frequency packets: two loops that each need two packets take two ticks, nobody starves */
    int d = sfx_loop_start(le, 100, 128);
    assert(d >= 0 && c != d);
    sfx_loop_set(c, 20, 128); sfx_loop_set_pitch(c, 512);
    sfx_loop_set(d, 20, 128); sfx_loop_set_pitch(d, 512);
    nev = 0;
    assert(sfx_loop_update() == 2);
    assert(sfx_loop_update() == 2);
    assert(sfx_loop_update() == 0);
    assert(count_ev(E_UPDATE) == 2 && count_ev(E_FREQ) == 2);
    /* a stopping loop ignores pitch, like volume */
    sfx_loop_stop(d);
    sfx_loop_set_pitch(d, 900);
    nev = 0;
    for (int i = 0; i < 8; i++) sfx_loop_update();
    assert(count_ev(E_FREQ) == 0 && find_ev(E_CHFREE, d) >= 0);
    sfx_loop_set_pitch(d, 900);                                       /* a freed channel: ignored */
    sfx_loop_kill(c);
    sfx_shutdown();
}

/* Version 4 pitch rows (OpenCE sound_scale_random_value; the one-permutation departure): a one-shot gets one frequency packet right behind its
 * start, inside the row's range; the departure row only while one permutation of the sound is resident; a tag with no row plays as baked. */
static void test_play_pitch(const char *dir) {
    use(dir);
    assert(sfx_init() == 0 && pitch_count == 2);
    for (uint32_t i = 0; i < entry_count; i++) ((sfx_entry *)entries)[i].flags |= 255u << 8;   /* no instance limit: this test counts packets */
    const uint32_t rate5 = entries[entry_of(5, 0)].rate, rate11 = entries[entry_of(11, 0)].rate;
    assert(sfx_preload_n(5, 1) >= 0 && sfx_preload(11) >= 0);
    int lo5 = 1 << 30, hi5 = 0, lo11 = 1 << 30, hi11 = 0;
    for (int k = 0; k < 200; k++) {
        fake_ms += 5000;
        nev = 0;
        int c = sfx_play(5, 100, 128);
        assert(c >= 0 && count_ev(E_FREQ) <= 1);                       /* none when the draw is exactly 1000 */
        int hz = count_ev(E_FREQ) ? ev[find_ev(E_FREQ, c)].b : (int)rate5;
        if (hz < lo5) lo5 = hz;
        if (hz > hi5) hi5 = hz;
        nev = 0;
        c = sfx_play(11, 100, 128);
        assert(c >= 0 && count_ev(E_FREQ) <= 1);
        hz = count_ev(E_FREQ) ? ev[find_ev(E_FREQ, c)].b : (int)rate11;
        if (hz < lo11) lo11 = hz;
        if (hz > hi11) hi11 = hz;
    }
    assert(lo5 >= (int)(rate5 * 960u / 1000u) && hi5 <= (int)(rate5 * 1040u / 1000u) && hi5 > lo5);
    assert(lo11 >= (int)(rate11 * 800u / 1000u) && hi11 <= (int)(rate11 * 1200u / 1000u) && hi11 - lo11 > (int)(rate11 / 4));
    assert(sfx_preload(5) == 3);                                       /* every permutation resident: the departure is off */
    nev = 0;
    for (int k = 0; k < 20; k++) { fake_ms += 5000; sfx_play(5, 100, 128); }
    assert(count_ev(E_FREQ) == 0);
    sfx_shutdown();
}

/* The voice demand diagnostics (audio_diag.h): one-shots on KOS's round robin over the channels no stream or loop holds; a play past that cuts a sound off. */
static void test_diag(const char *dir) {
    use(dir);
    assert(sfx_init() == 0);
    assert(sfx_preload(5) == 3 && sfx_duration_ms(5) > 0 && sfx_duration_ms(5) < 1000);
    fake_ms = 5000;
    for (uint32_t i = 0; i < entry_count; i++) ((sfx_entry *)entries)[i].flags |= 255u << 8;   /* a class past the table: no instance limit, this test counts voices */
    for (int k = 0; k < 70; k++) sfx_play(5, 100, 128);
    assert(sdiag.plays_total == 70 && sdiag.peak_voices == 65 && sdiag.steals == 6);   /* 64 channels, none held: the 65th play on cuts one off */
    char row[160];
    assert(sfx_diag_line(row, sizeof(row)) > 0 && strstr(row, "SFX 70 plays") && strstr(row, "voices pk 65 of 64 free") && strstr(row, "steals 6"));
    fake_ms = 7000;                                                                      /* every clip has ended */
    sfx_play(5, 100, 128);
    assert(sdiag.plays_total == 71 && sdiag.peak_voices == 65 && sdiag.steals == 6);
    reserved = 64 * 1024;                                                                /* the four dialogue streams hold four channels */
    assert(sfx_diag_line(row, sizeof(row)) > 0 && strstr(row, "of 60 free"));
    reserved = 0;
    sfx_shutdown();
}

/* RAM clips (the Halo 2 sword): in main RAM, copied into the AICA while wanted. */
#define RAM_MAGIC 0x43575344u
#define RAM_TAG0 0x4D570001u

static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* A file of three clips of 100, 70 and 40 bytes; `magic` and `offset0` let a test spoil it. */
static size_t ram_file(uint8_t *out, uint32_t magic, uint32_t offset0) {
    static const uint32_t sizes[3] = {100, 70, 40};
    static const uint32_t offsets[3] = {64, 192, 288};
    memset(out, 0, 512);
    put32(out, magic);
    put32(out + 4, 3);
    for (uint32_t i = 0; i < 3; i++) {
        uint8_t *row = out + 8 + 16 * i;
        put32(row, RAM_TAG0 + i);
        put32(row + 4, 11025);
        put32(row + 8, sizes[i]);
        put32(row + 12, i ? offsets[i] : offset0);
        out[offsets[i]] = (uint8_t)(0xA1 + i);
        out[offsets[i] + sizes[i] - 1] = (uint8_t)(0xB1 + i);
    }
    return 512;
}

static void write_ram_file(const char *dir, const uint8_t *bytes, size_t n) {
    char path[128];
    snprintf(path, sizeof(path), "%s/sfx/ramclips.bin", dir);
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(bytes, 1, n, f) == n);
    fclose(f);
}

static void test_ram_clips(const char *dir) {
    uint8_t file[512];
    use(dir);
    assert(sfx_init() == 0);
    reserved = 64 * 1024;
    assert(sfx_ram_open("missing.bin") == 0);
    write_ram_file(dir, file, ram_file(file, RAM_MAGIC ^ 1u, 64));   /* a wrong magic */
    assert(sfx_ram_open("ramclips.bin") == 0 && !sfx_ram_has(RAM_TAG0));
    write_ram_file(dir, file, ram_file(file, RAM_MAGIC, 65));        /* off the 32 byte grid */
    assert(sfx_ram_open("ramclips.bin") == 0);
    write_ram_file(dir, file, ram_file(file, RAM_MAGIC, 64));
    assert(sfx_ram_open("ramclips.bin") == 3);
    assert(sfx_ram_has(RAM_TAG0) && sfx_ram_has(RAM_TAG0 + 2));
    assert(!sfx_ram_has(5) && !sfx_ram_loaded());

    const uint32_t clip = RAM_TAG0, ce_sound = 5;
    assert(sfx_preload(ce_sound) == 3);
    const uint32_t before = sfx_resident_bytes();
    nev = 0;
    assert(sfx_play(clip, 200, 128) == -1 && count_ev(E_PLAY) == 0);   /* not copied yet: silent */
    assert(sfx_play_or(clip, ce_sound, 200, 128) == 2);                /* the Halo CE sound plays */
    assert(count_ev(E_PLAY) == 1);
    assert(sfx_play_or(SFX_NO_TAG, SFX_NO_TAG, 200, 128) == 0 && count_ev(E_PLAY) == 1);

    nev = 0;
    assert(sfx_ram_load() == 1 && sfx_ram_loaded() && count_ev(E_LOAD) == 3);
    assert(sfx_resident_bytes() == before + 210);
    assert(sfx_ram_load() == 1 && count_ev(E_LOAD) == 3);   /* loaded once */
    nev = 0;
    assert(sfx_play_or(clip, ce_sound, 200, 128) == 1 && count_ev(E_PLAY) == 1);   /* its own */
    assert(find_ev(E_PLAY, (int)last_play_handle) >= 0 && hn[last_play_handle].first == 0xA1);

    nev = 0;
    sfx_ram_unload();
    assert(!sfx_ram_loaded() && count_ev(E_UNLOAD) == 3 && sfx_resident_bytes() == before);
    assert(sfx_play_or(clip, ce_sound, 200, 128) == 2);   /* back to the Halo CE sound */

    const uint32_t held = resident;   /* nothing to give way and the budget nearly full */
    resident = sfx_budget_bytes() - 100;
    nev = 0;
    assert(sfx_ram_load() == 0 && !sfx_ram_loaded() && count_ev(E_LOAD) == 0);
    assert(sfx_play_or(clip, ce_sound, 200, 128) == 2);
    resident = held;
    reserved = 0;
    sfx_shutdown();
    assert(!sfx_ram_has(clip));
}

static void test_block_runs(const char *dir) {
    use(dir);
    /* reads bounded by SFX_BLOCK_READ_MAX (c10's 401 KB footsteps block vs the mover's 320 KB transient reserve): clip ends
     * 64 / 114 / 192 / 288 / 328 at 32 byte aligned offsets; 160 -> runs [0,114) [128,288) [288,328); 48 -> one clip a run */
    static const struct { uint32_t max; int reads; } runs[] = {{160, 3}, {48, 5}};
    for (unsigned r = 0; r < sizeof(runs) / sizeof(runs[0]); r++) {
        sfx_block_t steps;
        assert(sfx_init() == 0 && sfx_block_find("steps", &steps) == 0);
        block_read_max = runs[r].max;
        reads = 0; nev = 0;
        assert(sfx_preload_block(steps.first, steps.count) == 5 && reads == runs[r].reads && count_ev(E_LOAD) == 5);
        assert(last_read_offset == (long)entries[steps.first + 4].offset && last_read_bytes == entries[steps.first + 4].size);
        for (uint32_t i = 0; i < steps.count; i++) {
            const sfx_entry *e = &entries[steps.first + i];
            sfxhnd_t h = slots[steps.first + i].handle;
            assert(h && slots[steps.first + i].pinned && hn[h].first == fill_of(e->tag, e->perm));
            assert(hn[h].last == (e->size == hn[h].size ? fill_of(e->tag, e->perm) : 0));
            if (i) assert(h > slots[steps.first + i - 1].handle);
        }
        block_read_max = 128u << 10;
        sfx_shutdown();
    }
}

static void test_versions(const char *v1, const char *wide, const char *bad, const char *bad2, const char *bad3) {
    use(v1);
    assert(sfx_init() == 0 && index_version == 1 && block_count == 0);   /* an older index still loads */
    assert(sfx_block_find("steps", NULL) == -1 && sfx_block_count() == 0);
    reads = 0;
    assert(sfx_preload(5) == 3 && reads == 3);
    assert(sfx_play(5, 100, 128) == play_chan);
    sfx_shutdown();

    use(wide);                                                  /* 24 groups: the new cap */
    assert(sfx_init() == 0 && group_count == SFX_MAX_GROUPS);
    sfx_block_t w;
    assert(sfx_block_find("w", &w) == 0);
    assert(entries[w.first].group == SFX_MAX_GROUPS - 1);
    reads = 0;
    assert(sfx_preload_block(w.first, w.count) == 2 && reads == 1);
    assert(sfx_play(900, 100, 128) == play_chan);
    sfx_shutdown();

    use(bad);                                                   /* version 2 without its block count */
    assert(sfx_init() == -1 && entry_count == 0);
    use(bad2);                                                  /* 25 groups */
    assert(sfx_init() == -1 && entry_count == 0);
    use(bad3);                                                  /* an entry count whose table size wraps a 32 bit size_t */
    assert(sfx_init() == -1 && entry_count == 0 && !blob);
    use("no_such_dir");
    assert(sfx_init() == -1);
}

int main(int argc, char **argv) {
    assert(argc == 7);
    test_budget();
    test_blocks_and_mask(argv[1]);
    test_loops(argv[1]);
    test_pitch(argv[1]);
    test_play_pitch(argv[1]);
    test_diag(argv[1]);
    test_ram_clips(argv[1]);
    test_block_runs(argv[1]);
    test_versions(argv[2], argv[3], argv[4], argv[5], argv[6]);
    puts("sfx_test: ok");
    return 0;
}

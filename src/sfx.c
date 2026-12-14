#include "discio.h"
#include "asset_open.h"
#include "map.h"
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "audio_diag.h"
#include "sfx.h"
#include "sndclass.h"   /* hs sound_class_set_gain: a class gain scales every sound of the class (entries[].flags >> 8 is OpenCE's sound_class_names index) */
#include "dialogue.h"
#include "loading.h"
#include "io_prof.h"   /* the IO tab: sfx opens and loads are timed */
#include "ram32.h"
#include "serial_tier.h"
#include "dce_mem.h"
/* DEBUG MEMORY LOG / LOG ON SCREEN (level.c, dev images): the SFX block lines also go to sfx_log_hook while it is set. */
void (*sfx_log_hook)(const char *line);
int sfx_log_verbose = SERIAL_VERBOSE;   /* F-SERIAL-TIER: level.c video_apply_options keeps it the level's serial_verbose */
static void sfx_log_send(const char *sl_) { if (sfx_log_verbose || !serial_row_verbose(sl_)) fputs(sl_, stdout); }
#define SFX_LOG(...) do { char sl_[256]; if (snprintf(sl_, sizeof(sl_), __VA_ARGS__) >= (int)sizeof(sl_)) sl_[sizeof(sl_) - 2] = '\n'; sfx_log_send(sl_); \
                             if (sfx_log_hook) sfx_log_hook(sl_); } while (0)   /* a cut line keeps its end of line */
#include "heap_probe.h"

/* Every audio load failure prints ONE serial line (lead's order 2026-10-29 after the silent b40 scene): what failed, why, the free RAM, the largest
 * block one malloc can take and the AICA room left. A clip that fails at an area boundary prints at most SFX_FAIL_LINES lines per area, then a count. */
#define SFX_FAIL_LINES 8
static unsigned sfx_fail_lines, sfx_fail_quiet;
static int heap_fits(size_t bytes, void *user) { (void)user; void *p = malloc(bytes); free(p); return p != NULL; }
static uint32_t sfx_budget_free(void);
static void sfx_fail(const char *what, const char *reason) {
    if (sfx_fail_lines >= SFX_FAIL_LINES) { sfx_fail_quiet++; return; }
    sfx_fail_lines++;
    unsigned long free_kb = 0;
#ifndef SFX_HW_EXTERNAL
    free_kb = (unsigned long)(mallinfo().fordblks / 1024);
#endif
    SFX_LOG("AUDIO: %s failed: %s (free RAM %lu KB, largest %lu KB, AICA %lu KB)\n", what, reason, free_kb,
            (unsigned long)(heap_probe_largest(64 * 1024, 16u * 1024 * 1024, heap_fits, NULL) / 1024), (unsigned long)(sfx_budget_free() / 1024));
}

/* Hardware seam. The Dreamcast build drives KallistiOS' sfx manager and the AICA driver; the host test (tests/sfx_test.c)
 * defines SFX_HW_EXTERNAL and supplies sfxhnd_t, SFXHND_INVALID and the hw_* functions below before including this file.
 * KOS references (<KallistiOS>/kernel/arch/dreamcast):
 *   snd_sfxmgr.c snd_sfx_play_ex (explicit chn, loop, loopstart, loopend, freq; length clamped to 65534), snd_sfx_chn_alloc,
 *   snd_sfx_chn_free, snd_sfx_stop (snd_sfx_stop_all skips chn_alloc'd channels); aica_comm.h AICA_CH_CMD_UPDATE with
 *   AICA_CH_UPDATE_SET_VOL / _SET_PAN, handled in sound/arm/main.c; snd_sh4_to_aica queues the packet. */
#ifndef SFX_HW_EXTERNAL
#include <kos.h>
#include <dc/sound/sfxmgr.h>
#include <dc/sound/sound.h>
#include <dc/sound/aica_comm.h>


static sfxhnd_t hw_load(const void *adpcm, size_t padded, uint32_t rate) {
    return snd_sfx_load_raw_buf((char *)adpcm, padded, rate, 4, 1);   /* mono AICA ADPCM */
}
static void hw_unload(sfxhnd_t h) { snd_sfx_unload(h); }
static int hw_play(sfxhnd_t h, int vol, int pan) { return snd_sfx_play(h, vol, pan); }
static void hw_stop(int chan) { snd_sfx_stop(chan); }
static void hw_stop_all(void) { snd_sfx_stop_all(); }
static int hw_chn_alloc(void) { return snd_sfx_chn_alloc(); }
static void hw_chn_free(int chan) { snd_sfx_chn_free(chan); }
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
static int hw_play_on(int chan, sfxhnd_t h, int vol, int pan) {   /* #206: a one-shot on a channel this file owns (freq 0: the clip's own rate, as snd_sfx_play) */
    sfx_play_data_t d;
    dce_memset(&d, 0, sizeof(d));
    d.chn = chan; d.idx = h; d.vol = vol; d.pan = pan;
    return snd_sfx_play_ex(&d);
}
#endif
static uint32_t hw_reserved_bytes(void) { return dialogue_aica_reserved_bytes(); }
static uint64_t hw_now_ms(void) { return timer_ms_gettime64(); }
static float hw_duck(void) { return dialogue_duck_factor(); }   /* sound_manager.c refresh_sounds :3429-3445: every non-dialogue class is ducked while a dialogue class plays */
/* Looping voice on an allocated channel. loopend is the exact sample count (AICA loop registers are 16 bit). */
static int hw_loop_play(int chan, sfxhnd_t h, int vol, int pan, uint32_t rate, uint32_t loopend) {
    sfx_play_data_t d;
    dce_memset(&d, 0, sizeof(d));
    d.chn = chan; d.idx = h; d.vol = vol; d.pan = pan; d.loop = 1;
    d.freq = (int)rate; d.loopstart = 0; d.loopend = loopend;
    return snd_sfx_play_ex(&d);
}
/* One AICA_CH_CMD_UPDATE packet carrying volume and pan (the same packet snd_sfx_stop builds, with the update bits). */
static void hw_chan_update(int chan, int vol, int pan) {
    AICA_CMDSTR_CHANNEL(tmp, cmd, ch);
    dce_memset(tmp, 0, sizeof(tmp));
    cmd->cmd = AICA_CMD_CHAN;
    cmd->timestamp = 0;
    cmd->size = AICA_CMDSTR_CHANNEL_SIZE;
    cmd->cmd_id = (uint32_t)chan;
    ch->cmd = AICA_CH_CMD_UPDATE | AICA_CH_UPDATE_SET_VOL | AICA_CH_UPDATE_SET_PAN;
    ch->vol = (uint32_t)vol;
    ch->pan = (uint32_t)pan;
    snd_sh4_to_aica(tmp, cmd->size);
}
/* One AICA_CH_CMD_UPDATE packet carrying the playback frequency in Hz (arm/main.c: AICA_CH_UPDATE_SET_FREQ -> aica_freq). */
static void hw_chan_freq(int chan, int hz) {
    AICA_CMDSTR_CHANNEL(tmp, cmd, ch);
    dce_memset(tmp, 0, sizeof(tmp));
    cmd->cmd = AICA_CMD_CHAN;
    cmd->timestamp = 0;
    cmd->size = AICA_CMDSTR_CHANNEL_SIZE;
    cmd->cmd_id = (uint32_t)chan;
    ch->cmd = AICA_CH_CMD_UPDATE | AICA_CH_UPDATE_SET_FREQ;
    ch->freq = (uint32_t)hz;
    snd_sh4_to_aica(tmp, cmd->size);
}
#else
#ifndef SFX_HW_HAS_FREQ
static void hw_chan_freq(int chan, int hz) { (void)chan; (void)hz; }   /* a host test that does not model pitch */
#endif
#ifndef SFX_HW_HAS_NOW
static uint64_t hw_now_ms(void) { return 0; }   /* a host test that does not model time: the voice demand rows stay empty */
#endif
#endif

#define FLAG_UNPLAYABLE 1u   /* index flags: SFX_ENTRY_UNPLAYABLE / SFX_ENTRY_LOOP in sfx.h */
#define BLOCK_NAME_BYTES 16
/* Block preload reads at most this many bytes at once (a clip larger than it is read alone): the one malloc'd read buffer
 * comes out of the heap the actor mover reserves (actor_mover.h AMOVE_RAM_TRANSIENT 320 KB), and c10 / c40 / d40's
 * footsteps blocks span 342-401 KB. Port adaptation: OpenCE streams sounds from the cache, it has no block. */
#ifndef SFX_BLOCK_READ_MAX   /* tests/sfx_test.c lowers it */
/* 128 KB on a stock 16 MB console, 512 KB when KOS found the 32 MB RAM mod (src/ram32.h; HW_MEMSIZE is KOS's run-time size). */
#ifdef SFX_HW_EXTERNAL
#define SFX_RAM_BYTES (16u << 20)   /* host tests: a stock console */
#else
#define SFX_RAM_BYTES ((uint32_t)HW_MEMSIZE)
#endif
static uint32_t sfx_block_read_max(void) { return ram32_sfx_block_read_max(SFX_RAM_BYTES); }
#define SFX_BLOCK_READ_MAX sfx_block_read_max()
#endif
#define ALL_AREAS 0xffffffffu

typedef struct {
    uint32_t tag, offset, size, samples;
    uint16_t rate;
    uint8_t channels, group;
    uint16_t perm, flags;
} sfx_entry;
typedef struct { uint32_t tag, first, count; } tag_row;
typedef struct { char name[16]; uint32_t first, count; } area_row;
typedef struct { char name[BLOCK_NAME_BYTES]; uint32_t first, count, area_mask, flags; } block_row;
typedef struct { sfxhnd_t handle; uint32_t used; uint8_t pinned; } slot_t;
typedef struct {
    uint32_t mask, last_plus1;   /* per-tag no-repeat state: played permutations, last pick + 1 */
} tagstate_t;
/* The live instances of class-limited sounds (the class limit, sound_manager.c :2252-2312): one small pool for all tags, not a ring per tag (12 B each, 1.1 KB in all). */
#define LIVE_MAX 96
typedef struct { uint32_t start_ms, end_ms; uint16_t tag; int16_t chan; } live_t;
static live_t live_pool[LIVE_MAX];
typedef struct { int chan; uint32_t entry; int vol, pan, tvol, tpan, pitch, tpitch; uint8_t active, stopping; } loop_t;

static uint8_t *blob;
static uint32_t group_count, entry_count, area_count, tag_count, preload_count, block_count, index_version;
static const uint8_t *gain_rows;   /* version 3: gain_count x {entry u32, gain x1000 u16, pad u16}, ascending by entry (tools/assets/sfx_areas.py write_index) */
static uint32_t gain_count;
/* version 4: pitch_count x {tag u32, lo x1000 u16, hi x1000 u16, flags u16, pad u16}, ascending by tag. OpenCE sound_manager.c :2512-2517
 * sound_scale_random_value: every impulse plays at random(random_pitch_bounds) x the zero pitch modifier (scale 0). flags bit 0
 * (SFX_PITCH_ONE_PERM): a DEPARTURE row (2026-10-31, docs/archive/audio/AUDIO_TIERS.md): a material response or impact that keeps
 * fewer permutations than OpenCE (AICA RAM) varies by pitch instead, only while a single permutation of it is resident. */
static const uint8_t *pitch_rows;
static uint32_t pitch_count;
static const char (*group_names)[24];
static const sfx_entry *entries;
static const tag_row *tags;
static const area_row *areas;
static const block_row *blocks;
static slot_t *slots;
static tagstate_t *tagstate;
/* loading_read under the sfx context: the IO tab charges the disc reads inside it to SFX, not to the loaders. */
static int sfx_loading_read(FILE *file, long offset, void *data, size_t bytes) {
    const unsigned old = io_ctx_set(IOS_SFX);
    const int ok = loading_read(file, offset, data, bytes);
    io_ctx_set(old);
    return ok;
}
static FILE *group_file[SFX_MAX_GROUPS];
static loop_t loops[SFX_MAX_LOOPS];
static uint32_t loop_rr;
static int current_area = -1;
static uint32_t resident, tick, rng = 12345;

/* Real hardware diagnostics (audio_diag.h, docs/archive/audio/AUDIO.md "Real hardware: stream margins"). KOS plays a one-shot on the next channel of a round robin over the 64 AICA
 * channels that snd_sfx_chn_alloc has not taken (the four dialogue streams, every loop) without asking whether that channel is still sounding: the one it takes
 * is cut off. voices = sounds whose clip has not ended (the clip's own duration from its start); free = the channels left to the round robin; steals = plays
 * that found no more voices than free. A cut sound is a click, and it is the music and dialogue the listener has left. */
#define SFX_DIAG_VOICES 64
static struct {
    adiag_rate_t plays, packets;
    uint64_t end_ms[SFX_DIAG_VOICES];
    uint32_t peak_voices, steals, plays_total;
} sdiag;

static unsigned diag_free_channels(void);
static void diag_note_play(uint32_t id);

static uint32_t next_random(void) {
    rng = rng * 1664525u + 1013904223u;
    return rng >> 8;
}

/* Runtime budget: what the AICA RAM pool leaves after the driver (0x30000 = 192 KB of 2 MB), the dialogue streams that
 * dialogue_init reserved (0 on Alpha maps, which never start it) and a safety margin. Replaces the fixed 1800 KB, which was
 * above what the pool holds once the streams are in (docs/archive/audio/AUDIO.md, Sound core). */
static uint32_t aica_pool = SFX_AICA_POOL_BYTES;   /* R2: SFX_AICA_POOL_RECLAIMED_BYTES once sfx_aica_reclaim moved the KOS pool base */
uint32_t sfx_budget_bytes(void) {
    uint32_t reserved = hw_reserved_bytes() + SFX_MARGIN_BYTES;
    return reserved >= aica_pool ? 0 : aica_pool - reserved;
}
#ifndef SFX_HW_EXTERNAL
/* R2: snd_init loads the ARM driver and builds the pool at AICA_RAM_START (snd_iface.c); snd_mem_init(base) rebuilds it lower
 * (snd_mem.c: shutdown, one free block from base). Only legal before the first snd_mem_malloc: a block allocated before would be
 * dropped from the pool, so the reclaim refuses when the pool is not whole. Later snd_init calls (snd_stream_init_ex) are no-ops. */
uint32_t sfx_aica_reclaim(void) {
    snd_init();
    const uint32_t whole = snd_mem_available(), gain = SFX_AICA_KOS_BASE - SFX_AICA_RECLAIM_BASE;
    if (whole >= 2048u * 1024u - SFX_AICA_KOS_BASE && snd_mem_init(SFX_AICA_RECLAIM_BASE) == 0 && snd_mem_available() == whole + gain)
        aica_pool = SFX_AICA_POOL_RECLAIMED_BYTES;   /* a dev box (8 MB) keeps the retail figure */
    else if (snd_mem_available() < whole)
        snd_mem_init(SFX_AICA_KOS_BASE);   /* a failed rebuild gets KOS' own pool back */
    printf("AICA pool %lu KB (base 0x%lx%s)\n",(unsigned long)(aica_pool / 1024), (unsigned long)(aica_pool == SFX_AICA_POOL_RECLAIMED_BYTES ? SFX_AICA_RECLAIM_BASE : SFX_AICA_KOS_BASE),
           aica_pool == SFX_AICA_POOL_RECLAIMED_BYTES ? ", reserve reclaimed" : ", KOS default: reclaim refused");
    return aica_pool;
}
#endif
static uint32_t sfx_budget_free(void) { uint32_t b = sfx_budget_bytes(); return b > resident ? b - resident : 0; }

/* `out` = the map's sfx folder path of `file`; one format for every sfx file name. */
static void sfx_file_path(char *out, size_t size, const char *file) {
    snprintf(out, size, "%s/sfx/%s", map_root(), file);
}

int sfx_init(void) {
    sfx_shutdown();
    dce_memset(&sdiag, 0, sizeof(sdiag));
    char index_path[64];
    sfx_file_path(index_path, sizeof(index_path), "sfx_index.bin");
    sfx_fail_lines = sfx_fail_quiet = 0;
    const uint64_t io_t = IO_T0();
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    /* F-MP-DISC-TAIL: the index is read once and closed, so no stream here needs stdio. Rat Race's file ends 4 B short of a sector; buffered, a refill on a 32 B
     * aligned stdio buffer ended a KOS stream on its under-32 B tail and never came back (a guest's load, Flycast, heap layout decides). disc_fopen is unbuffered,
     * so disc_fread's tail guard sees the read. */
    FILE *f = disc_fopen(index_path, "rb");
#else
    FILE *f = sh4der_asset_fopen(index_path, "rb");
#endif
    io_open_done(IOS_SFX, io_t);
    if (!f) {
        sfx_fail(index_path, "file open");
        return -1;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 28 || n > 1024 * 1024) {
        fclose(f);
        sfx_fail(index_path, "bad size");
        return -1;
    }
    blob = malloc((size_t)n);
    uint32_t h[7];
    if (!blob || !sfx_loading_read(f, 0, blob, (size_t)n)) {
        fclose(f);
        sfx_shutdown();
        sfx_fail(index_path, blob ? "read" : "malloc");
        return -1;
    }
    fclose(f);
    dce_memcpy(h, blob, sizeof(h));
    /* Version 1: groups, entries, tags, areas, preload. Version 2 appends u32 block_count and the block rows
     * (tools/assets/sfx_areas.py write_index). Both load. */
    if (memcmp(blob, "DCSX", 4) || h[1] < 1 || h[1] > 4 || h[2] > SFX_MAX_GROUPS) {
        sfx_shutdown();
        sfx_fail(index_path, "not DCSX v1..v4 or too many groups (version mismatch)");
        return -1;
    }
    /* The row counts are file data: add the tables up in 64 bits so a corrupt count cannot wrap size_t (32 bit on the SH4) and pass the
     * exact size test below with tables that run past the blob. */
    uint64_t tables = 28 + (uint64_t)h[2] * 24 + (uint64_t)h[3] * sizeof(sfx_entry) + (uint64_t)h[5] * sizeof(tag_row) +
                      (uint64_t)h[4] * sizeof(area_row) + (uint64_t)h[6] * 4;
    if (tables > (uint64_t)n) {
        sfx_shutdown();
        sfx_fail(index_path, "tables run past the file");
        return -1;
    }
    index_version = h[1];
    group_count = h[2]; entry_count = h[3]; area_count = h[4]; tag_count = h[5]; preload_count = h[6];
    size_t off = 28;
    group_names = (const char (*)[24])(blob + off);   off += group_count * 24;
    entries = (const sfx_entry *)(blob + off);        off += entry_count * sizeof(sfx_entry);
    tags = (const tag_row *)(blob + off);             off += tag_count * sizeof(tag_row);
    areas = (const area_row *)(blob + off);           off += area_count * sizeof(area_row);
    off += preload_count * 4;
    gain_rows = NULL; gain_count = 0;
    pitch_rows = NULL; pitch_count = 0;
    if (index_version >= 2) {
        uint32_t nb;
        if (off + 4 > (size_t)n) { sfx_shutdown(); sfx_fail(index_path, "no block count"); return -1; }
        dce_memcpy(&nb, blob + off, 4);
        off += 4;
        if (nb > ((size_t)n - off) / sizeof(block_row)) { sfx_shutdown(); sfx_fail(index_path, "block rows run past the file"); return -1; }
        block_count = nb;
        blocks = (const block_row *)(blob + off);
        off += nb * sizeof(block_row);
        for (uint32_t b = 0; b < block_count; b++)
            if (blocks[b].first > entry_count || blocks[b].count > entry_count - blocks[b].first) {
                sfx_shutdown();
                sfx_fail(index_path, "block outside the entries");
                return -1;
            }
    }
    if (index_version >= 3) {   /* the gain table: u32 count, then count x 8 bytes */
        uint32_t ng;
        if (off + 4 > (size_t)n) { sfx_shutdown(); sfx_fail(index_path, "no gain count"); return -1; }
        dce_memcpy(&ng, blob + off, 4);
        off += 4;
        if (ng > ((size_t)n - off) / 8) { sfx_shutdown(); sfx_fail(index_path, "gain rows run past the file"); return -1; }
        gain_rows = blob + off;
        gain_count = ng;
        off += (size_t)ng * 8;
    }
    if (index_version >= 4) {   /* the pitch table: u32 count, then count x 12 bytes */
        uint32_t np;
        if (off + 4 > (size_t)n) { sfx_shutdown(); sfx_fail(index_path, "no pitch count"); return -1; }
        dce_memcpy(&np, blob + off, 4);
        off += 4;
        if (np > ((size_t)n - off) / 12) { sfx_shutdown(); sfx_fail(index_path, "pitch rows run past the file"); return -1; }
        pitch_rows = blob + off;
        pitch_count = np;
        off += (size_t)np * 12;
    }
    if (off != (size_t)n) {
        sfx_shutdown();
        sfx_fail(index_path, "size does not match the tables (version mismatch)");
        return -1;
    }
    slots = calloc(entry_count ? entry_count : 1, sizeof(slot_t));
    dce_memset(live_pool, 0, sizeof live_pool);
    tagstate = calloc(tag_count ? tag_count : 1, sizeof(tagstate_t));
    if (!slots || !tagstate) { sfx_shutdown(); sfx_fail(index_path, "malloc of the slot tables"); return -1; }
    return 0;
}

/* ---- Looping voices (below) borrow a resident clip's sample RAM; they must stop before that clip is unloaded. ---- */
static void loop_release(loop_t *l) {
    if (!l->active)
        return;
    hw_stop(l->chan);
    hw_chn_free(l->chan);
    dce_memset(l, 0, sizeof(*l));
}

static void evict(uint32_t id) {
    for (unsigned i = 0; i < SFX_MAX_LOOPS; i++)
        if (loops[i].active && loops[i].entry == id)
            loop_release(&loops[i]);
    hw_unload(slots[id].handle);
    resident -= entries[id].size;
    dce_memset(&slots[id], 0, sizeof(slots[id]));
}

static FILE *group_stream(unsigned group) {
    if (group >= SFX_MAX_GROUPS || group >= group_count)
        return NULL;
    if (!group_file[group]) {
        char path[64];
        snprintf(path, sizeof(path), "%s/sfx/sfx_%s.bin", map_root(), group_names[group]);
        const uint64_t io_t = IO_T0();
        group_file[group] = sh4der_asset_fopen(path, "rb");
        io_open_done(IOS_SFX, io_t);
    }
    return group_file[group];
}

/* P0 (b12 a30a: v_grunt 111 KB refused with about 195 KB under the budget): the bytes nothing can evict, named on the refusal row so the next boot shows whether pins or the budget refuse. */
static uint32_t pinned_bytes(void) {
    uint32_t sum = 0;
    for (uint32_t i = 0; i < entry_count; i++) if (slots[i].handle && slots[i].pinned) sum += entries[i].size;
    return sum;
}

/* Evict unpinned clips, least recently used first, until `bytes` more fit the runtime budget. 0 when they cannot. */
static uint32_t preload_headroom;   /* AICA_LAZY_HEADROOM while the ambience preloads (sfx_set_preload_headroom): the preloads leave this much for the lazy gameplay clips */
void sfx_set_preload_headroom(uint32_t bytes) { preload_headroom = bytes; }
static int make_room(uint32_t bytes, uint32_t headroom) {
    uint32_t budget = sfx_budget_bytes();
    budget = budget > headroom ? budget - headroom : 0;
    while (resident + bytes > budget) {
        uint32_t victim = entry_count, oldest = ~0u;
        for (uint32_t i = 0; i < entry_count; i++)
            if (slots[i].handle && !slots[i].pinned && slots[i].used < oldest) {
                oldest = slots[i].used;
                victim = i;
            }
        if (victim == entry_count)
            return 0;   /* everything resident is pinned */
        evict(victim);
    }
    return 1;
}

/* Load only at an explicit area boundary, never from the gameplay play path (sfx_ram_load is the
 * one exception: a short copy in the frame that first needs the clips). */
static sfxhnd_t ensure_loaded(uint32_t id) {
    const sfx_entry *e = &entries[id];
    if (e->flags & FLAG_UNPLAYABLE)
        return SFXHND_INVALID;
    slot_t *s = &slots[id];
    s->used = ++tick;
    if (s->handle)
        return s->handle;
    char what[48];
    snprintf(what, sizeof(what), "sfx clip %u (tag %u)", (unsigned)id, (unsigned)e->tag);
    if (!make_room(e->size, preload_headroom)) {   /* AICA tiers: a preload of a later tier leaves the headroom too (it was blocks only) */
        sfx_fail(what, "no AICA room");
        return SFXHND_INVALID;
    }
    FILE *f = group_stream(e->group);
    size_t padded = (e->size + 31) & ~31u;
    void *buf = f ? memalign(32, padded) : NULL;
    if (!buf) {
        sfx_fail(what, f ? "malloc" : "group pak open");
        return SFXHND_INVALID;
    }
    dce_memset(buf, 0, padded);
    sfxhnd_t h = SFXHND_INVALID;
    if (sfx_loading_read(f, (long)e->offset, buf, e->size))
        h = hw_load(buf, padded, e->rate);
    free(buf);
    if (h == SFXHND_INVALID) {
        sfx_fail(what, "read or AICA upload");
        return SFXHND_INVALID;
    }
    s->handle = h;
    resident += e->size;
    return h;
}

int sfx_enter_area(const char *bsp_name) {
    if (!slots || !bsp_name)
        return -1;
    for (uint32_t i = 0; i < entry_count; i++)
        slots[i].pinned = 0;
    if (sfx_fail_quiet) SFX_LOG("AUDIO: %u more sfx load failures in the last area (lines capped)\n", sfx_fail_quiet);
    sfx_fail_lines = sfx_fail_quiet = 0;
    current_area = -1;
    for (uint32_t a = 0; a < area_count; a++) {
        if (strncmp(areas[a].name, bsp_name, sizeof(areas[a].name)))
            continue;
        /* Only explicitly selected clips load at this area boundary. */
        current_area = (int)a;
        return 0;
    }
    sfx_fail(bsp_name, "BSP is not an area of sfx_index.bin (no ambience, no area sounds)");
    return -1;
}

static const tag_row *find_tag(uint32_t tag) {
    uint32_t lo = 0, hi = tag_count;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (tags[mid].tag < tag) lo = mid + 1; else hi = mid;
    }
    return (lo < tag_count && tags[lo].tag == tag) ? &tags[lo] : NULL;
}

int sfx_preload_n(uint32_t tag_index, uint32_t max_permutations) {
    if (!slots) return -1;
    const tag_row *t = find_tag(tag_index);
    if (!t || !t->count) return -1;
    int loaded = 0;
    for (uint32_t i = 0; i < t->count && (uint32_t)loaded < max_permutations; i++) {
        uint32_t id = t->first + i;
        if (id >= entry_count || entries[id].tag != tag_index) continue;
        if (ensure_loaded(id) != SFXHND_INVALID) {
            slots[id].pinned = 1;
            loaded++;
        }
    }
    return loaded ? loaded : -1;
}

int sfx_preload(uint32_t tag_index) {
    return sfx_preload_n(tag_index, ~0u);
}

#if DCE_MULTIPLAYER
const char *sfx_preload_why_not(uint32_t tag_index) {
    if (!slots) return "no sound index loaded";
    const tag_row *t = find_tag(tag_index);
    if (!t || !t->count) return "no sfx index row for the tag";
    unsigned playable = 0;
    for (uint32_t i = 0; i < t->count && t->first + i < entry_count; i++) playable += !(entries[t->first + i].flags & FLAG_UNPLAYABLE);
    return playable ? "no AICA room or the read failed (see the AUDIO line)" : "every clip is unplayable (stereo or over 65534 samples: the AICA plays mono)";
}
#endif

/* The clips of a block still to load, first..first+count-1, starting at *at: the run that one read brings in (consecutive
 * clips while the run spans at most cap, at least one clip). Returns 0 when none is left. */
static int block_run(uint32_t first, uint32_t count, uint32_t cap, uint32_t *at, uint32_t *run_start, uint32_t *run_end) {
    uint32_t i = *at, start = 0, end = 0;
    for (; i < count; i++) {
        const sfx_entry *e = &entries[first + i];
        if (!(e->flags & FLAG_UNPLAYABLE) && !slots[first + i].handle)
            break;
    }
    if (i == count)
        return *at = count, 0;
    start = entries[first + i].offset;
    end = start + entries[first + i].size;
    for (++i; i < count; i++) {
        const sfx_entry *e = &entries[first + i];
        if ((e->flags & FLAG_UNPLAYABLE) || slots[first + i].handle)
            continue;
        if (e->offset + e->size - start > cap)
            break;
        end = e->offset + e->size;
    }
    *at = i;
    *run_start = start;
    *run_end = end;
    return 1;
}

/* The name of the block starting at entry `first` for the log ("?" when no block does). */
static const char *block_label(uint32_t first) {
    static char label[BLOCK_NAME_BYTES + 1];
    for (uint32_t b = 0; b < block_count; b++)
        if (blocks[b].first == first) {
            dce_memcpy(label, blocks[b].name, BLOCK_NAME_BYTES);
            label[BLOCK_NAME_BYTES] = 0;
            return label;
        }
    snprintf(label, sizeof(label), "entry %u", (unsigned)first);
    return label;
}

/* Block preload: the entries first..first+count-1 sit back to back in one group's pak (tools/assets/sfx_areas.py add_block),
 * so a few sequential reads (runs of at most SFX_BLOCK_READ_MAX) bring in the whole range and each clip is then uploaded
 * from RAM. The clips are pinned. All or nothing on the budget: the block either fits (after evicting unpinned clips) or
 * nothing loads. Returns the number of playable resident clips in the block, -1 when it cannot load. */
int sfx_preload_block(uint32_t first, uint32_t count) {
    if (!slots || !count || first > entry_count || count > entry_count - first)
        return -1;
    const uint8_t group = entries[first].group;
    uint32_t need = 0, last_end = 0;
    for (uint32_t i = 0; i < count; i++) {
        const sfx_entry *e = &entries[first + i];
        if (e->group != group || (i && e->offset < last_end) || (e->offset & 31)) {
            SFX_LOG("SFX block %s NOT loaded: clips are not one contiguous aligned range of one pak\n", block_label(first));
            return -1;   /* not one contiguous, 32 byte aligned range of one pak */
        }
        last_end = e->offset + e->size;
        if (!(e->flags & FLAG_UNPLAYABLE) && !slots[first + i].handle)
            need += e->size;
    }
    for (uint32_t i = 0; i < count; i++)
        if (slots[first + i].handle)
            slots[first + i].pinned = 1;   /* protect clips already resident before making room for the rest */
    if (need) {
        if (!make_room(need, preload_headroom)) {
            SFX_LOG("SFX block %s (%u clips) NOT loaded: no AICA room for %u KB (resident %u KB, budget %u KB, pinned %u KB)\n", block_label(first), (unsigned)count, (unsigned)(need >> 10),
                    (unsigned)(resident >> 10), (unsigned)(sfx_budget_bytes() >> 10), (unsigned)(pinned_bytes() >> 10));
            return -1;
        }
        FILE *f = group_stream(group);
        /* One buffer for every run, as large as the longest run. When the heap has no such hole (a30_a after a baked scene: the free bytes are there, the contiguous
         * block is not) the run cap halves, down to the longest single clip, and the block loads in more reads. The buffer is never larger than before: the
         * fallback adds no resident bytes. */
        uint32_t at = 0, run_start, run_end, largest = 0, cap = SFX_BLOCK_READ_MAX, single = 0;
        for (uint32_t i = 0; i < count; i++)
            if (entries[first + i].size > single) single = entries[first + i].size;
        uint8_t *buf = NULL;
        size_t padded_largest = 0;
        size_t failed = 0;   /* the buffer size memalign already refused: a smaller cap that gives the same longest run is not asked again */
        for (;;) {
            at = 0; largest = 0;
            while (block_run(first, count, cap, &at, &run_start, &run_end))
                if (run_end - run_start > largest)
                    largest = run_end - run_start;
            padded_largest = (largest + 31) & ~(size_t)31;
            if (padded_largest != failed) {
                buf = f ? memalign(32, padded_largest) : NULL;
                if (buf || !f) break;
                failed = padded_largest;
            }
            if (cap <= single) break;
            const uint32_t next = cap / 2 > single ? cap / 2 : single;
            SFX_LOG("SFX block %s: no %u KB hole for the read buffer, trying runs of %u KB\n", block_label(first), (unsigned)(failed >> 10), (unsigned)(next >> 10));
            cap = next;
        }
        if (!buf) {
            SFX_LOG("SFX block %s (%u clips) NOT loaded: %s (%u KB buffer)\n", block_label(first), (unsigned)count, f ? "no RAM" : "pak not open", (unsigned)(padded_largest >> 10));
            return -1;
        }
        at = 0;
        while (block_run(first, count, cap, &at, &run_start, &run_end)) {
            dce_memset(buf, 0, padded_largest);
            if (!sfx_loading_read(f, (long)run_start, buf, run_end - run_start)) {
                free(buf);
                SFX_LOG("SFX block %s NOT loaded: read failed at %u\n", block_label(first), (unsigned)run_start);
                return -1;
            }
            for (uint32_t i = 0; i < at; i++) {
                const sfx_entry *e = &entries[first + i];
                slot_t *s = &slots[first + i];
                if ((e->flags & FLAG_UNPLAYABLE) || s->handle || e->offset < run_start || e->offset + e->size > run_end)
                    continue;
                size_t padded = (e->size + 31) & ~31u;
                uint8_t *clip = buf + (e->offset - run_start);
                dce_memset(clip + e->size, 0, padded - e->size);   /* the gap up to the next 32 byte boundary belongs to nobody */
                sfxhnd_t h = hw_load(clip, padded, e->rate);
                if (h == SFXHND_INVALID)
                    continue;
                s->handle = h;
                resident += e->size;
            }
        }
        free(buf);
    }
    int loaded = 0;
    for (uint32_t i = 0; i < count; i++)
        if (slots[first + i].handle) {
            slots[first + i].pinned = 1;
            slots[first + i].used = ++tick;
            loaded++;
        }
    if (!loaded) SFX_LOG("SFX block %s: 0 of %u clips uploaded (AICA alloc)\n", block_label(first), (unsigned)count);
    return loaded ? loaded : -1;
}

uint32_t sfx_block_count(void) { return block_count; }

static void block_out(uint32_t b, sfx_block_t *out) {
    dce_memset(out, 0, sizeof(*out));
    dce_memcpy(out->name, blocks[b].name, BLOCK_NAME_BYTES);
    out->first = blocks[b].first;
    out->count = blocks[b].count;
    out->area_mask = blocks[b].area_mask;
    out->loop = (blocks[b].flags & 1) != 0;
}

uint32_t sfx_block_need_bytes(uint32_t first, uint32_t count) {
    if (!slots || first > entry_count || count > entry_count - first) return 0;
    uint32_t need = 0;
    for (uint32_t i = 0; i < count; i++)
        if (!(entries[first + i].flags & FLAG_UNPLAYABLE) && !slots[first + i].handle) need += entries[first + i].size;
    return need;
}

int sfx_block_get(uint32_t b, sfx_block_t *out) {
    if (!slots || b >= block_count || !out)
        return -1;
    block_out(b, out);
    return 0;
}

int sfx_block_find(const char *name, sfx_block_t *out) {
    if (!slots || !name)
        return -1;
    for (uint32_t b = 0; b < block_count; b++)
        if (!strncmp(blocks[b].name, name, BLOCK_NAME_BYTES)) {
            if (out)
                block_out(b, out);
            return (int)b;
        }
    return -1;
}

int sfx_block_in_area(uint32_t b) {
    if (!slots || b >= block_count)
        return 0;
    if (blocks[b].area_mask == ALL_AREAS)
        return 1;
    return current_area >= 0 && current_area < 32 && (blocks[b].area_mask >> current_area & 1u);
}

/* The permutation's gain x 1000 (1000 when the table lists none): a binary search of the version 3 rows. */
static int entry_gain_x1000(uint32_t id) {
    uint32_t lo = 0, hi = gain_count;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        uint32_t entry;
        uint16_t q;
        dce_memcpy(&entry, gain_rows + (size_t)mid * 8, 4);
        if (entry == id) { dce_memcpy(&q, gain_rows + (size_t)mid * 8 + 4, 2); return q; }
        if (entry < id) lo = mid + 1; else hi = mid;
    }
    return 1000;
}

/* sound_classes.c: per sound class (the index of the class enum, carried in the entry's flags bits 8-15) the most instances of one definition that may play at once, and the milliseconds
 * an instance must have played before a newer one of the same definition takes its place (preemption_time). A class not listed (or 0) has no limit. */
static const uint8_t class_max[51] = { 6,4,0,0,4,4,4,4,4,4,4,0,0,4,4,4,0,0,4,4,0,0,4,4,0,0,4,4,4,4,4,0,4,4,4,4,0,0,0,4,0,0,0,0,4,4,4,4,0,0,4 };
static const uint16_t class_gap_ms[51] = { 100,200,0,0,0,500,500,60,500,500,500,0,0,100,100,1000,0,0,200,100,0,0,400,100,0,0,100,100,100,100,100,0,100,100,100,100,0,0,0,100,0,0,0,0,100,100,100,100,0,0,100 };

/* 1: the entry may start now; the oldest instance old enough is replaced when the definition is at its limit, else 0 (sound_manager.c sound_find_like_channel :2291-2328). */
static int class_admit(uint32_t id, uint64_t now) {
    const unsigned cls = entries[id].flags >> 8;
    if (cls >= 51 || !class_max[cls]) return 1;
    const tag_row *t = find_tag(entries[id].tag);
    if (!t) return 1;
    const uint16_t ti = (uint16_t)(t - tags);
    unsigned live = 0;
    int oldest = -1;
    for (int i = 0; i < LIVE_MAX; i++) {
        if (live_pool[i].tag != ti || live_pool[i].end_ms <= now) continue;
        live++;
        if (oldest < 0 || live_pool[i].start_ms < live_pool[oldest].start_ms) oldest = i;
    }
    if (live >= class_max[cls]) {
        if (now - live_pool[oldest].start_ms < class_gap_ms[cls]) return 0;
        if (live_pool[oldest].chan >= 0) hw_stop(live_pool[oldest].chan);
        live_pool[oldest].end_ms = 0;
    }
    return 1;
}

static void class_note(uint32_t id, uint64_t now, int chan) {
    const unsigned cls = entries[id].flags >> 8;
    if (cls >= 51 || !class_max[cls]) return;
    const tag_row *t = find_tag(entries[id].tag);
    if (!t) return;
    int slot = 0;
    for (int i = 0; i < LIVE_MAX; i++) {   /* a free record, else the oldest */
        if (live_pool[i].end_ms <= now) { slot = i; break; }
        if (live_pool[i].start_ms < live_pool[slot].start_ms) slot = i;
    }
    live_pool[slot].tag = (uint16_t)(t - tags);
    live_pool[slot].start_ms = (uint32_t)now;
    live_pool[slot].end_ms = (uint32_t)now + (entries[id].rate ? (uint32_t)((uint64_t)entries[id].samples * 1000u / entries[id].rate) : 0u) + 20u;
    live_pool[slot].chan = (int16_t)chan;
}

/* The play's pitch x 1000 (1000: as baked): a binary search of the version 4 rows by tag, then a random point of [lo, hi]. */
static int perm_ready(const tag_row *t, uint32_t tag_index, uint32_t i);
static int entry_pitch_x1000(uint32_t id) {
    const uint32_t tag = entries[id].tag;
    uint32_t lo = 0, hi = pitch_count;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2, row;
        dce_memcpy(&row, pitch_rows + (size_t)mid * 12, 4);
        if (row < tag) lo = mid + 1; else hi = mid;
    }
    uint32_t row = ~0u;
    if (lo < pitch_count) dce_memcpy(&row, pitch_rows + (size_t)lo * 12, 4);
    if (row != tag) return 1000;
    uint16_t p[3];
    dce_memcpy(p, pitch_rows + (size_t)lo * 12 + 4, 6);
    if (p[2] & SFX_PITCH_ONE_PERM) {   /* the departure: only while one permutation of the sound is resident */
        const tag_row *t = find_tag(tag);
        unsigned ready = 0;
        for (uint32_t i = 0; t && i < t->count && ready < 2; i++) ready += perm_ready(t, tag, i) != 0;
        if (ready != 1) return 1000;
    }
    return p[1] > p[0] ? (int)p[0] + (int)(next_random() % (uint32_t)(p[1] - p[0] + 1)) : (int)p[0];
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* #206 (b6 PARITYTEST log: 'line 8 cut at 2087 of 2269 ms on channel 49 by entry 389 (class 4)'): the announcer line played on the one-shot round robin, and
 * KOS gives the next play the next channel whether it still sounds or not, so any sound cut it. OpenCE never lets a lower class take a sounding channel
 * (sound/sound_manager.c:2153-2177 sound_preempts_sound: the higher class priority keeps it; :2179 sound_find_best_channel). ADAPT: the announcer owns one AICA
 * channel (snd_sfx_chn_alloc, as the loops), taken at its first line and given back at sfx_silence / sfx_shutdown, so the round robin never hands it out;
 * a new line on it ends the one before (the announcer queue plays one at a time). Mono lines only (F15.ann bakes them mono; a stereo clip also takes chn + 1). */
static int voice_chan = -1, play_on = -1;
static void voice_release(void) {
    if (voice_chan < 0) return;
    hw_stop(voice_chan);
    hw_chn_free(voice_chan);
    voice_chan = -1;
}
#endif

#if SERIAL_VERBOSE
static struct { int chan, what, rows; uint64_t start, end; } watch = { -1, 0, 0, 0, 0 };   /* #206: the announcer line on its round robin channel */
void sfx_watch_channel(int chan, uint32_t ms, int what) {
    const uint64_t now = hw_now_ms();
    watch.chan = chan; watch.what = what; watch.start = now; watch.end = now + ms;
}
static void watch_take(int chan, uint32_t id, uint64_t now) {   /* a one-shot started on the watched channel while the line still plays: the line is cut (16 rows a boot) */
    if (chan < 0 || chan != watch.chan) return;
    if (now < watch.end && watch.rows < 16) {
        watch.rows++;
        SFX_LOG("SFX #206: line %d cut at %lu of %lu ms on channel %d by entry %lu (class %u), %u channels free to the round robin\n", watch.what, (unsigned long)(now - watch.start),
                (unsigned long)(watch.end - watch.start), chan, (unsigned long)id, (unsigned)(entries[id].flags >> 8), diag_free_channels());
    }
    watch.chan = -1;
}
#define WATCH_TAKE(chan, id, now) watch_take(chan, id, now)
#else
#define WATCH_TAKE(chan, id, now) ((void)0)
#endif

int sfx_play_entry(uint32_t id, int volume, int pan) {
    if (!slots || id >= entry_count || !slots[id].handle)
        return -1;
    const uint64_t now_ms = hw_now_ms();
    if (!class_admit(id, now_ms)) return -1;   /* the class's instance limit: the sound is dropped as OpenCE drops it */
    slots[id].used = ++tick;
    volume = (volume * entry_gain_x1000(id) + 500) / 1000;   /* OpenCE sound_manager.c :2332-2392: the permutation's gain x the snd!'s gain modifier */
    volume = (int)((float)volume * sndclass_gain(entries[id].flags >> 8) + 0.5f);   /* sound_classes.c: the class gain (1 unless a script set it) */
    {   const unsigned dcls = entries[id].flags >> 8;   /* the dialogue classes (19 unit dialog, 44 / 46 / 47 scripted dialog) are not ducked */
        if (dcls != 19 && dcls != 44 && dcls != 46 && dcls != 47) volume = (int)((float)volume * hw_duck() + 0.5f); }
    if (volume < 0) volume = 0; else if (volume > 255) volume = 255;
    if (pan < 0) pan = 0; else if (pan > 255) pan = 255;
    diag_note_play(id);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    const int chan = play_on >= 0 ? hw_play_on(play_on, slots[id].handle, volume, pan) : hw_play(slots[id].handle, volume, pan);
#else
    const int chan = hw_play(slots[id].handle, volume, pan);
#endif
    WATCH_TAKE(chan, id, now_ms);
    if (chan >= 0) {
        const int q = (entries[id].flags & SFX_ENTRY_LOOP) ? 1000 : entry_pitch_x1000(id);   /* loops take their pitch from sfx_loop_set_pitch */
        if (q != 1000) hw_chan_freq(chan, (int)((uint64_t)entries[id].rate * (uint32_t)q / 1000u));   /* one AICA update right behind the start */
        class_note(id, now_ms, chan);
    }
    return chan;
}

/* Per-tag no-repeat selection, the walk of OpenCE source/sound/sound_definitions.c sound_definition_next_permutation (:227-348)
 * with try_to_reset_permutations (:161): start at a random permutation, step forward to the first one not in the played mask,
 * set its bit. When every permutation was played the mask resets to just the previous pick's bit (only when the tag has more
 * than one), so the same permutation never plays twice in a row and all of them play before any repeats. Differences: only
 * resident permutations take part (the others cannot play), skip_fraction is not applied, the random source is this file's
 * LCG, and permutation k of a tag owns bit k&31 (OpenCE: bit k, 32 permutations at most). */
static int perm_ready(const tag_row *t, uint32_t tag_index, uint32_t i) {
    uint32_t id = t->first + i;
    return id < entry_count && entries[id].tag == tag_index && slots[id].handle;
}

static uint32_t pick_permutation(const tag_row *t, uint32_t tag_index) {
    tagstate_t *st = &tagstate[t - tags];
    uint32_t ready = 0, free_count = 0;
    for (uint32_t i = 0; i < t->count; i++)
        if (perm_ready(t, tag_index, i)) {
            ready++;
            free_count += !(st->mask >> (i & 31) & 1u);
        }
    if (!ready)
        return ~0u;
    if (!free_count)
        st->mask = (ready > 1 && st->last_plus1) ? 1u << ((st->last_plus1 - 1) & 31) : 0;
    uint32_t start = next_random() % t->count, pick = ~0u;
    for (uint32_t k = 0; k < t->count && pick == ~0u; k++) {
        uint32_t i = (start + k) % t->count;
        if (perm_ready(t, tag_index, i) && !(st->mask >> (i & 31) & 1u))
            pick = i;
    }
    for (uint32_t k = 0; k < t->count && pick == ~0u; k++)   /* bit aliasing of a tag with more than 32 permutations */
        if (perm_ready(t, tag_index, (start + k) % t->count))
            pick = (start + k) % t->count;
    st->mask |= 1u << (pick & 31);
    st->last_plus1 = pick + 1;
    return t->first + pick;
}

#if !DCE_MULTIPLAYER
/* ---- RAM clips: sounds kept in main RAM, copied into the AICA only while the game needs them ----
 * Used by the Halo 2 sword. sfx_ram_open reads <map>/sfx/<name> once. sfx_ram_load copies the
 * clips into sample RAM when the AICA budget has room (make_room evicts unpinned clips as for any
 * load); sfx_ram_unload gives the room back. A clip that is not in the AICA does not play:
 * sfx_play returns -1 and the caller plays its fallback (sfx_play_or).
 * File: u32 magic SFX_RAM_MAGIC, u32 clip count (SFX_RAM_CLIPS at most), then per clip u32 tag,
 * rate, size and offset (a multiple of 32 from the file start). Each clip is padded to 32 B. */
#define SFX_RAM_MAGIC 0x43575344u   /* "DSWC" */
#define SFX_RAM_CLIPS 4u
#define SFX_RAM_ROW_BYTES 16u
#define SFX_RAM_LOG_ROWS 6u
typedef struct {
    uint32_t tag;
    uint32_t rate;
    uint32_t size;
    uint32_t offset;
    sfxhnd_t handle;
} ram_clip_t;
static uint8_t *ram_blob;
static ram_clip_t ram_clips[SFX_RAM_CLIPS];
static uint32_t ram_count;
static uint32_t ram_aica_bytes;
static uint32_t ram_log_rows;

static uint32_t ram_le32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint32_t ram_padded(uint32_t size) { return (size + 31u) & ~31u; }

/* Reads the rows of a file image; the number of clips, 0 when the image is not a valid file. */
static uint32_t ram_parse(const uint8_t *image, size_t bytes) {
    if (bytes < 8u || ram_le32(image) != SFX_RAM_MAGIC)
        return 0;
    const uint32_t count = ram_le32(image + 4);
    if (!count || count > SFX_RAM_CLIPS || bytes < 8u + count * SFX_RAM_ROW_BYTES)
        return 0;
    ram_clip_t rows[SFX_RAM_CLIPS];
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *r = image + 8u + i * SFX_RAM_ROW_BYTES;
        rows[i].tag = ram_le32(r);
        rows[i].rate = ram_le32(r + 4);
        rows[i].size = ram_le32(r + 8);
        rows[i].offset = ram_le32(r + 12);
        rows[i].handle = SFXHND_INVALID;
        const uint64_t end = (uint64_t)rows[i].offset + ram_padded(rows[i].size);
        if (!rows[i].size || (rows[i].offset & 31u) || end > bytes)
            return 0;
    }
    dce_memcpy(ram_clips, rows, sizeof(rows[0]) * count);
    return count;
}

static const ram_clip_t *ram_find(uint32_t tag) {
    for (uint32_t i = 0; i < ram_count; i++)
        if (ram_clips[i].tag == tag)
            return &ram_clips[i];
    return NULL;
}

static uint32_t ram_total_bytes(void) {
    uint32_t sum = 0;
    for (uint32_t i = 0; i < ram_count; i++)
        sum += ram_clips[i].size;
    return sum;
}

int sfx_ram_open(const char *name) {
    if (ram_blob || !name)
        return 0;
    char path[64];
    sfx_file_path(path, sizeof(path), name);
    FILE *f = sh4der_asset_fopen(path, "rb");
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    const long bytes = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *image = bytes > 0 ? memalign(32, ((size_t)bytes + 31u) & ~(size_t)31u) : NULL;
    const int read_ok = image && fread(image, 1, (size_t)bytes, f) == (size_t)bytes;
    fclose(f);
    const uint32_t count = read_ok ? ram_parse(image, (size_t)bytes) : 0;
    if (!count) {
        free(image);
        return 0;
    }
    ram_blob = image;
    ram_count = count;
    return (int)count;
}

int sfx_ram_has(uint32_t tag) { return ram_find(tag) != NULL; }

int sfx_ram_loaded(void) { return ram_count && ram_clips[0].handle != SFXHND_INVALID; }

static void ram_log(const char *what, uint32_t ms) {
    if (ram_log_rows >= SFX_RAM_LOG_ROWS)
        return;
    ram_log_rows++;
    SFX_LOG("SFX ram clips %s: %u clips, %u B in the AICA, %u ms (AICA free %u KB)\n", what,
            (unsigned)ram_count, (unsigned)ram_aica_bytes, (unsigned)ms,
            (unsigned)(sfx_budget_free() / 1024));
}

int sfx_ram_load(void) {
    if (!ram_count || !slots)
        return 0;
    if (sfx_ram_loaded())
        return 1;
    if (!make_room(ram_total_bytes(), 0)) {
        ram_log("refused, no room", 0);
        return 0;
    }
    const uint64_t start = hw_now_ms();
    uint32_t done = 0;
    for (; done < ram_count; done++) {
        ram_clip_t *c = &ram_clips[done];
        c->handle = hw_load(ram_blob + c->offset, ram_padded(c->size), c->rate);
        if (c->handle == SFXHND_INVALID)
            break;
        resident += c->size;
        ram_aica_bytes += c->size;
    }
    if (done < ram_count) {
        sfx_ram_unload();
        ram_log("refused, load failed", 0);
        return 0;
    }
    ram_log("loaded", (uint32_t)(hw_now_ms() - start));
    return 1;
}

/* A channel still playing a clip is not stopped: the caller keeps the clips loaded a while after
 * the last use, longer than the longest clip. */
void sfx_ram_unload(void) {
    for (uint32_t i = 0; i < ram_count; i++) {
        if (ram_clips[i].handle == SFXHND_INVALID)
            continue;
        hw_unload(ram_clips[i].handle);
        ram_clips[i].handle = SFXHND_INVALID;
        resident -= ram_clips[i].size;
    }
    if (ram_aica_bytes) {
        ram_log("unloaded", 0);
        ram_aica_bytes = 0;
    }
}

static void ram_close(void) {
    sfx_ram_unload();
    free(ram_blob);
    ram_blob = NULL;
    ram_count = ram_log_rows = 0;
}

static int ram_clamp_byte(int v) {
    if (v < 0)
        return 0;
    if (v > 255)
        return 255;
    return v;
}

static int ram_play(const ram_clip_t *c, int volume, int pan) {
    if (c->handle == SFXHND_INVALID)
        return -1;
    volume = ram_clamp_byte((int)((float)volume * hw_duck() + 0.5f));
    return hw_play(c->handle, volume, ram_clamp_byte(pan));
}

int sfx_play_or(uint32_t tag_index, uint32_t fallback_tag, int volume, int pan) {
    if (tag_index != SFX_NO_TAG && sfx_play(tag_index, volume, pan) >= 0)
        return 1;
    if (fallback_tag == SFX_NO_TAG)
        return 0;
    return sfx_play(fallback_tag, volume, pan) >= 0 ? 2 : 0;
}
#endif

int sfx_play(uint32_t tag_index, int volume, int pan) {
    if (!slots) return -1;
#if !DCE_MULTIPLAYER
    const ram_clip_t *ram = ram_count ? ram_find(tag_index) : NULL;
    if (ram)
        return ram_play(ram, volume, pan);
#endif
    const tag_row *t = find_tag(tag_index);
    if (!t || !t->count)
        return -1;
    uint32_t id = pick_permutation(t, tag_index);
    return id == ~0u ? -1 : sfx_play_entry(id, volume, pan);
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* #427 (b5 play: the announcer cut by another sound): the channel was taken at the FIRST line, which can come after the vehicle loops and the one-shots have used every
 * AICA channel (a full map such as Sidewinder), so the line fell back to the round robin and any sound cut it. The match takes it before them (level.c, once the MP sounds are
 * resident); a line that still finds none is logged once. OpenCE rule: the higher class keeps its channel (sound_manager.c:2153-2177 sound_preempts_sound). */
void sfx_voice_reserve(void) {
    if (!slots || voice_chan >= 0) return;
    voice_chan = hw_chn_alloc();
    SFX_LOG("SFX #427: announcer channel %d reserved at match start\n", voice_chan);
}
int sfx_play_voice(uint32_t tag_index, int volume, int pan) {
    if (!slots) return -1;
    if (voice_chan < 0) voice_chan = hw_chn_alloc();
    if (voice_chan < 0) {   /* no channel left to own: the round robin, as before (a serial row once: the line can be cut) */
        static int said;
        if (!said) { said = 1; SFX_LOG("SFX #427: no channel for the announcer: the line is on the round robin and can be cut\n"); }
        return sfx_play(tag_index, volume, pan);
    }
    play_on = voice_chan;
    const int chan = sfx_play(tag_index, volume, pan);
    play_on = -1;
    return chan;
}
#endif

void sfx_stop(int chan) {
    if (chan >= 0)
        hw_stop(chan);
}

/* ---- Looping voices -------------------------------------------------------------------------------------------------
 * A loop owns an AICA channel taken with snd_sfx_chn_alloc, so the one-shot round robin (find_free_channel) never hands it
 * out and snd_sfx_stop_all never touches it. Volume and pan are targets: sfx_loop_update, called once per 30 Hz tick,
 * quantises them (volume steps of 4, pan steps of 8) and sends one AICA_CH_CMD_UPDATE packet per changed loop, at most
 * SFX_LOOP_PACKETS_PER_TICK per call, so a slow fade costs about 64 packets per fade instead of one per tick. A stop ramps
 * the volume to 0 first and keys the channel off on the next update, so the loop ends without a click. */
static loop_t *loop_find(int chan) {
    for (unsigned i = 0; i < SFX_MAX_LOOPS; i++)
        if (loops[i].active && loops[i].chan == chan)
            return &loops[i];
    return NULL;
}

static int quant_vol(int v) {
    if (v <= 0) return 0;
    v = (v + 2) & ~3;
    return v > 255 ? 255 : v;
}

static int quant_pan(int p) {
    if (p <= 0) return 0;
    p = (p + 4) & ~7;
    return p > 255 ? 255 : p;
}

/* Pitch is a ratio of the clip's own rate in 1/256 steps (256 = as baked). Quantised to 4/256 (about 27 cents) so a glide costs a packet
 * every few ticks, not every tick; clamped to the range the AICA frequency register and a 16 bit rate field hold (a quarter to four times). */
static int quant_pitch(int q) {
    if (q < SFX_PITCH_MIN) q = SFX_PITCH_MIN;
    else if (q > SFX_PITCH_MAX) q = SFX_PITCH_MAX;
    return (q + 2) & ~3;
}

int sfx_loop_start(uint32_t entry, int volume, int pan) {
    if (!slots || entry >= entry_count || !slots[entry].handle || !(entries[entry].flags & SFX_ENTRY_LOOP))
        return -1;
    loop_t *l = NULL;
    for (unsigned i = 0; i < SFX_MAX_LOOPS && !l; i++)
        if (!loops[i].active)
            l = &loops[i];
    if (!l)
        return -1;
    int chan = hw_chn_alloc();
    if (chan < 0)
        return -1;
    uint32_t end = entries[entry].samples > 65534 ? 65534 : entries[entry].samples;   /* AICA loop registers are 16 bit */
    int vol = quant_vol(volume), p = quant_pan(pan);
    if (hw_loop_play(chan, slots[entry].handle, vol, p, entries[entry].rate, end) < 0) {
        hw_chn_free(chan);
        return -1;
    }
    dce_memset(l, 0, sizeof(*l));
    l->active = 1; l->chan = chan; l->entry = entry;
    l->vol = l->tvol = vol;
    l->pan = l->tpan = p;
    l->pitch = l->tpitch = SFX_PITCH_ONE;
    slots[entry].used = ++tick;
    return chan;
}

void sfx_loop_set(int chan, int volume, int pan) {
    loop_t *l = loop_find(chan);
    if (l && !l->stopping) {
        l->tvol = volume;
        l->tpan = pan;
    }
}

void sfx_loop_set_pitch(int chan, int pitch256) {
    loop_t *l = loop_find(chan);
    if (l && !l->stopping)
        l->tpitch = pitch256;
}

void sfx_loop_stop(int chan) {
    loop_t *l = loop_find(chan);
    if (l)
        l->stopping = 1;
}

uint32_t sfx_loop_entry_of(uint32_t tag) {
    if (!slots) return UINT32_MAX;
    for (uint32_t b = 0; b < block_count; b++) {
        if (!(blocks[b].flags & 1)) continue;
        for (uint32_t i = blocks[b].first; i < blocks[b].first + blocks[b].count && i < entry_count; i++)
            if (entries[i].tag == tag && (entries[i].flags & SFX_ENTRY_LOOP) && slots[i].handle) return i;
    }
    return UINT32_MAX;
}

int sfx_loop_playing(int chan, uint32_t entry) {
    const loop_t *l = loop_find(chan);
    return l && l->entry == entry && !l->stopping;
}

void sfx_loop_kill(int chan) {
    loop_t *l = loop_find(chan);
    if (l)
        loop_release(l);
}

uint32_t sfx_loop_count(void) {
    uint32_t n = 0;
    for (unsigned i = 0; i < SFX_MAX_LOOPS; i++)
        n += loops[i].active;
    return n;
}

int sfx_loop_update(void) {
    int packets = 0;
    unsigned first = loop_rr++ % SFX_MAX_LOOPS;   /* rotate the start so a full packet budget starves nobody */
    for (unsigned k = 0; k < SFX_MAX_LOOPS; k++) {
        loop_t *l = &loops[(first + k) % SFX_MAX_LOOPS];
        if (!l->active || packets >= SFX_LOOP_PACKETS_PER_TICK)
            continue;
        if (l->stopping) {
            if (l->vol > 0) {
                int v = l->vol > SFX_LOOP_RAMP_STEP ? l->vol - SFX_LOOP_RAMP_STEP : 0;
                hw_chan_update(l->chan, v, l->pan);
                l->vol = v;
            } else
                loop_release(l);   /* key off + free the channel */
            packets++;
            continue;
        }
        int v = quant_vol((int)((float)l->tvol * sndclass_gain(entries[l->entry].flags >> 8) + 0.5f)), p = quant_pan(l->tpan), f = quant_pitch(l->tpitch);   // the loop's class gain (sound_classes.c)
        if (v != l->vol || p != l->pan) {
            hw_chan_update(l->chan, v, p);
            l->vol = v;
            l->pan = p;
            packets++;
        }
        if (f != l->pitch && packets < SFX_LOOP_PACKETS_PER_TICK) {   /* a second packet only for a loop whose pitch moved */
            hw_chan_freq(l->chan, (int)((uint64_t)entries[l->entry].rate * (uint32_t)f / SFX_PITCH_ONE));
            l->pitch = f;
            packets++;
        }
    }
    if (packets) adiag_rate_add(&sdiag.packets, hw_now_ms(), (uint32_t)packets);
    return packets;
}

static unsigned diag_free_channels(void) {
    unsigned taken = (hw_reserved_bytes() ? 4u : 0u) + sfx_loop_count();   /* the four dialogue streams hold a channel each from dialogue_init on */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    taken += voice_chan >= 0;   /* #206: the announcer's */
#endif
    return taken >= 64u ? 0u : 64u - taken;
}

static void diag_note_play(uint32_t id) {
    const uint64_t now = hw_now_ms();
    const uint32_t ms = entries[id].rate ? (uint32_t)((uint64_t)entries[id].samples * 1000u / entries[id].rate) : 0;
    unsigned voices = 1, slot = 0;   /* this sound counts */
    for (unsigned i = 0; i < SFX_DIAG_VOICES; i++) {
        voices += sdiag.end_ms[i] > now;
        if (sdiag.end_ms[i] < sdiag.end_ms[slot]) slot = i;
    }
    if (voices > sdiag.peak_voices) sdiag.peak_voices = voices;
    if (voices > diag_free_channels()) sdiag.steals++;
    sdiag.end_ms[slot] = now + ms;
    sdiag.plays_total++;
    adiag_rate_add(&sdiag.plays, now, 1);
}

/* The VERBOSE row of the sound effects (level.c verbose_build). */
size_t sfx_diag_line(char *out, size_t size) {
    if (!out || !size) return 0;
    int n = snprintf(out, size, "SFX %u plays %u/s (pk %u)  voices pk %u of %u free  steals %u  loops %u  pkts %u/s (pk %u)", (unsigned)sdiag.plays_total,
                     (unsigned)sdiag.plays.last, (unsigned)sdiag.plays.peak, (unsigned)sdiag.peak_voices, diag_free_channels(), (unsigned)sdiag.steals,
                     (unsigned)sfx_loop_count(), (unsigned)sdiag.packets.last, (unsigned)sdiag.packets.peak);
    if (n < 0) { out[0] = 0; return 0; }
    return (size_t)n < size ? (size_t)n : size - 1;
}

uint32_t sfx_duration_ms(uint32_t tag_index) {
    const tag_row *t = slots ? find_tag(tag_index) : NULL;
    if (!t || !t->count || t->first >= entry_count || !entries[t->first].rate)
        return 0;
    return (uint32_t)((uint64_t)entries[t->first].samples * 1000u / entries[t->first].rate);
}

#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* QUEUE 3.8: the announcer queue's entry length is the LONGEST permutation (OpenCE game_engine_multiplayer_sounds.c get_sound_length_in_ticks: sound_definition_get()->longest_permutation_length),
 * not the first one's. Every packed permutation of the tag counts, resident or not (the index holds them all; the length is a property of the tag, not of what the AICA kept). */
uint32_t sfx_duration_longest_ms(uint32_t tag_index) {
    const tag_row *t = slots ? find_tag(tag_index) : NULL;
    uint32_t best = 0;
    if (!t) return 0;
    for (uint32_t i = 0; i < t->count && t->first + i < entry_count; i++) {
        const sfx_entry *e = &entries[t->first + i];
        if (e->tag != tag_index || !e->rate) continue;
        const uint32_t ms = (uint32_t)((uint64_t)e->samples * 1000u / e->rate);
        if (ms > best) best = ms;
    }
    return best;
}
#endif

uint32_t sfx_first_bytes(uint32_t tag_index) {
    const tag_row *t = slots ? find_tag(tag_index) : NULL;
    return t && t->count && t->first < entry_count ? entries[t->first].size : 0u;
}

uint32_t sfx_entry_count(void) { return entry_count; }
uint32_t sfx_resident_bytes(void) { return resident; }

/* A resident retry (level.c level_resident_revert): every voice stops, the clips stay in sample RAM with their pins. */
void sfx_silence(void) {
    printf("SFX silence (caller %p)\n", __builtin_return_address(0));   /* a30 report (almost no music): who stops every voice */
    for (unsigned i = 0; i < SFX_MAX_LOOPS; i++)
        loop_release(&loops[i]);
    loop_rr = 0;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    voice_release();   /* snd_sfx_stop_all skips an allocated channel */
#endif
    if (slots)
        hw_stop_all();
    dce_memset(live_pool, 0, sizeof live_pool);   /* every channel is gone: no live instance may count against a class limit */
}

void sfx_shutdown(void) {
    /* Loops first: they hold chn_alloc channels that snd_sfx_stop_all skips, and they play out of the sample RAM evict()
     * unloads. Then everything else, then the clips. */
    for (unsigned i = 0; i < SFX_MAX_LOOPS; i++)
        loop_release(&loops[i]);
    loop_rr = 0;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
    voice_release();   /* #206: the announcer's channel back before its clips go */
#endif
    if (slots)
        hw_stop_all();   /* nothing may keep playing out of sample RAM that evict() is about to unload */
    for (uint32_t i = 0; i < entry_count; i++)
        if (slots && slots[i].handle)
            evict(i);
    for (unsigned g = 0; g < SFX_MAX_GROUPS; g++)
        if (group_file[g]) {
            fclose(group_file[g]);
            group_file[g] = NULL;
        }
#if !DCE_MULTIPLAYER
    ram_close();
#endif
    free(blob); free(slots); free(tagstate);
    blob = NULL; slots = NULL; tagstate = NULL;
    group_names = NULL; entries = NULL; tags = NULL; areas = NULL; blocks = NULL;
    group_count = entry_count = area_count = tag_count = preload_count = block_count = index_version = 0;
    gain_rows = NULL; gain_count = 0;
    pitch_rows = NULL; pitch_count = 0;
    current_area = -1;
    resident = tick = 0;
}

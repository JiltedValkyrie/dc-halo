/* Sound effects: selected clips loaded at area boundaries into AICA RAM.
 * Index and paks come from tools/assets/sfx_areas.py (/cd/<map>/sfx/). Sounds are named by their tag index.
 * docs/archive/audio/AUDIO.md, "Sound core". */
#ifndef HALO_SFX_H
#define HALO_SFX_H

#include <stddef.h>
#include <stdint.h>

/* AICA sound RAM is 2048 KB; the KOS driver image takes the first 192 KB (AICA_RAM_START 0x30000). The runtime budget is
 * the pool minus the dialogue streams dialogue_init reserved (dialogue_aica_reserved_bytes: 64 KB on a campaign map (four mono streams use all of it), 0 on an
 * Alpha map) minus a margin for the allocator. tools/assets/sfx_areas.py computes the same numbers. */
#define SFX_AICA_POOL_BYTES (1856 * 1024)
/* R2 (AICA reclaim): KOS keeps 0x21004-0x2FFFF "reserved for future expansion"; its ARM driver uses 0x0-0x21003 only (program, stack 0xb000,
 * queues 0x10000-0x1FFFF, 64 channel records at 0x20000, clock at 0x21000). sfx_aica_reclaim rebuilds the KOS pool from SFX_AICA_RECLAIM_BASE
 * before the first snd_mem_malloc; the budget then counts SFX_AICA_POOL_RECLAIMED_BYTES. A refused reclaim keeps SFX_AICA_POOL_BYTES. */
#define SFX_AICA_KOS_BASE 0x30000u       /* KOS AICA_RAM_START (sound/arm/aica_cmd_iface.h, not exported to the SH-4 headers) */
#define SFX_AICA_RECLAIM_BASE 0x21100u
#define SFX_AICA_POOL_RECLAIMED_BYTES (2048u * 1024u - SFX_AICA_RECLAIM_BASE)   /* 1961728 B = 1915.75 KB, +60 KB */
#define SFX_MARGIN_BYTES (64 * 1024)
#define SFX_MAX_GROUPS 24                /* paks one index may name (was 16; b40 and c40 already used 15) */

/* Index entry flags. */
#define SFX_ENTRY_UNPLAYABLE 1u          /* stereo, or over 65534 samples (the AICA loop counter): never loaded */
#define SFX_ENTRY_LOOP 2u                /* a looping clip: sfx_loop_start only */
#define SFX_PITCH_ONE_PERM 1u            /* version 4 pitch row flag: vary only while one permutation of the sound is resident (src/sfx.c entry_pitch_x1000) */
/* flags bits 8-15: the snd! sound class (sound_classes.c index): the per-definition instance limit and preemption time of src/sfx.c class_admit (0: none) */

#define SFX_MAX_LOOPS 10                 /* ambient 6, vehicles 2, held weapon charge 1, scripted sfx loop 1 (#363, src/level.c script_loop_update) */
#ifndef SFX_LOOP_PACKETS_PER_TICK
#define SFX_LOOP_PACKETS_PER_TICK 8      /* AICA update packets sfx_loop_update may send per call */
#endif
#define SFX_LOOP_RAMP_STEP 64            /* volume removed per update while a stopping loop fades out */
#define SFX_PITCH_ONE 256                /* sfx_loop_set_pitch: the clip's own rate */
#define SFX_PITCH_MIN 64                 /* a quarter */
#define SFX_PITCH_MAX 1024               /* four times */

int sfx_init(void);                          /* 0 on success. Reads index version 1 and 2 */
uint32_t sfx_budget_bytes(void);             /* pool - dialogue_aica_reserved_bytes() - margin: 1788 KB campaign, 1852 KB Alpha after R2 (1728 / 1792 unreclaimed) */
uint32_t sfx_aica_reclaim(void);   /* R2: call once at boot, before any sound loads; returns the pool in bytes (prints "AICA pool N KB") */
int sfx_enter_area(const char *bsp_name);    /* selects area, unpins everything, no bulk preload; returns 0, -1 on error */
int sfx_preload(uint32_t tag_index);          /* load and pin one needed sound's playable permutations before gameplay */
#if DCE_MULTIPLAYER
const char *sfx_preload_why_not(uint32_t tag_index);   /* why sfx_preload(tag) gave -1, in a few words (it fails without a log for an index miss or an unplayable clip); MP ELF only (the campaign ELF's size is gated) */
#endif
/* Halo: DCE DEPARTURE (FIREFIGHT only, src/level.c): the first max_permutations playable permutations of the tag only. sfx_play then picks among the resident ones (pick_permutation),
 * so the sound is the same sound with fewer variations; the campaign keeps sfx_preload (every permutation). */
int sfx_preload_n(uint32_t tag_index, uint32_t max_permutations);
/* RAM clips (the Halo 2 sword): kept in main RAM, copied into the AICA only while needed.
 * Campaign only: the multiplayer program has none of this code. */
#if !DCE_MULTIPLAYER
int sfx_ram_open(const char *name);   /* reads <map>/sfx/<name>; the clip count, 0 none */
int sfx_ram_has(uint32_t tag);        /* 1 when `tag` is one of the clips, in the AICA or not */
int sfx_ram_load(void);               /* copy them in if the budget has room: 1 loaded, 0 refused */
void sfx_ram_unload(void);            /* gives the AICA room back; the RAM copies stay */
int sfx_ram_loaded(void);             /* 1 while the clips are in the AICA */
#define SFX_NO_TAG 0xFFFFFFFFu   /* no sound: sfx_play_or skips a tag with this value */
/* Plays `tag_index`; when it is SFX_NO_TAG or not loaded plays `fallback_tag` instead.
 * 1 the sound played, 2 the fallback played, 0 neither. */
int sfx_play_or(uint32_t tag_index, uint32_t fallback_tag, int volume, int pan);
#else
#define SFX_NO_TAG 0xFFFFFFFFu
int sfx_play(uint32_t tag_index, int volume, int pan);
static inline int sfx_ram_has(uint32_t tag) { (void)tag; return 0; }
static inline int sfx_play_or(uint32_t tag_index, uint32_t fallback_tag, int volume, int pan) {
    (void)fallback_tag;
    return sfx_play(tag_index, volume, pan) >= 0;
}
#endif
int sfx_play(uint32_t tag_index, int volume, int pan);    /* resident permutation only; never reads CD. volume and pan 0..255 (clamped),
                                                              pan 128 centre. A tag with several permutations never repeats the previous
                                                              one back to back and plays all of them before any twice. Returns the AICA
                                                              channel, -1 none */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
void sfx_voice_reserve(void);   /* #427: the announcer's AICA channel, taken at match start before the loops and one-shots can use every channel */
int sfx_play_voice(uint32_t tag_index, int volume, int pan);   /* #206: sfx_play on the announcer's own AICA channel (taken at the first line), never stolen by the round robin */
#endif
void sfx_stop(int chan);                                  /* stops a channel sfx_play returned; chan < 0 ignored. Callers stop only clips still running: the channel is reused */
int sfx_play_entry(uint32_t entry, int volume, int pan);  /* resident entry only (debug) */
uint32_t sfx_duration_ms(uint32_t tag_index);             /* length of the tag's first permutation, 0 if unknown */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
uint32_t sfx_duration_longest_ms(uint32_t tag_index);     /* QUEUE 3.8: length of the tag's LONGEST packed permutation (OpenCE longest_permutation_length), 0 if unknown */
#endif
void sfx_watch_channel(int chan, uint32_t ms, int what);  /* #206 probe (SERIAL_VERBOSE only, defined only there): one serial row when a one-shot takes `chan` within `ms` of now (the line `what` is cut) */
uint32_t sfx_first_bytes(uint32_t tag_index);             /* encoded bytes of the tag's first permutation, 0 if unknown (a refused preload's row names them) */
uint32_t sfx_entry_count(void);
uint32_t sfx_resident_bytes(void);
extern int sfx_log_verbose;   /* F-SERIAL-TIER: 0 QUIET: only the rows serial_tier.h keeps */
extern void (*sfx_log_hook)(const char *line);   /* DEBUG (level.c, dev images): the SFX block lines, NULL off */
void sfx_shutdown(void);                     /* stops loops first, then every channel, then unloads the clips */
void sfx_silence(void);                      /* stops loops first, then every channel; the clips, pins and tables stay (a resident retry reloads the same BSP) */

/* Blocks (index version 2): a run of entries stored back to back in one pak, read in one go. Footsteps, ambient loops and
 * vocals live in the "play" group as named blocks. */
typedef struct {
    char name[17];            /* NUL terminated */
    uint32_t first, count;    /* entry ids */
    uint32_t area_mask;       /* bit i = the block belongs to area i (index order of sfx_enter_area names); all ones = every area */
    uint8_t loop;             /* the block holds loop entries */
} sfx_block_t;

uint32_t sfx_block_count(void);
int sfx_block_get(uint32_t index, sfx_block_t *out);       /* 0, -1 out of range */
int sfx_block_find(const char *name, sfx_block_t *out);    /* block index or -1; out may be NULL */
int sfx_block_in_area(uint32_t index);                     /* 1 when the area chosen by sfx_enter_area includes the block */
/* ONE sequential read of the entries first..first+count-1 (contiguous in one pak), then every playable clip is uploaded from
 * RAM and pinned until the next sfx_enter_area. Fails whole (nothing loaded, -1) when the block exceeds sfx_budget_bytes() after
 * evicting unpinned clips. Returns the number of resident playable clips of the block. Never call during gameplay. */
int sfx_preload_block(uint32_t first, uint32_t count);
/* P0 (b12: shield hits, melee hits, device and HUD sounds failed lazily, AICA 1769047 of 1769472 B): while non zero, sfx_preload_block fills the budget only up to budget - bytes. Gameplay ambience sets AICA_LAZY_HEADROOM around ambient_init. */
void sfx_set_preload_headroom(uint32_t bytes);
/* The AICA bytes sfx_preload_block(first, count) would add now: its playable entries not yet resident (0 out of range). */
uint32_t sfx_block_need_bytes(uint32_t first, uint32_t count);

/* Looping voices. The entry must be resident and carry SFX_ENTRY_LOOP (mono, at most 65534 samples). A loop takes an AICA
 * channel with snd_sfx_chn_alloc: it is outside the one-shot round robin and survives snd_sfx_stop_all, so every loop must be
 * stopped (sfx_shutdown does it, and an eviction of its clip does too). The returned value is the channel; pass it back. */
int sfx_loop_start(uint32_t entry, int volume, int pan);   /* channel, -1 on failure (not resident, no loop slot, no free channel) */
void sfx_loop_set(int chan, int volume, int pan);          /* new targets; sent by sfx_loop_update. Ignored for a stopping loop */
void sfx_loop_set_pitch(int chan, int pitch256);          /* target playback rate as a ratio of the clip's baked rate in 1/256 (256 = unchanged); sent by sfx_loop_update, quantised, clamped to a quarter..4x */
void sfx_loop_stop(int chan);                              /* ramps to 0 over a few updates, then keys off and frees the channel */
void sfx_loop_kill(int chan);                              /* immediate key off (scene change, pause teardown) */
uint32_t sfx_loop_count(void);                             /* live loops, including ones still fading out */
/* #363: the resident loop entry (a loop block of the play group) whose clip is snd! `tag`, UINT32_MAX none; 1 when the loop on `chan` still plays `entry` (not fading out) */
uint32_t sfx_loop_entry_of(uint32_t tag);
int sfx_loop_playing(int chan, uint32_t entry);
/* One VERBOSE row (audio_diag.h): plays per second, voices at once against the channels left to KOS's round robin (a play past that cuts a sound off), loop
 * packets per second. Real hardware diagnosis. Returns the length. */
size_t sfx_diag_line(char *out, size_t size);
int sfx_loop_update(void);                                 /* once per 30 Hz tick; at most SFX_LOOP_PACKETS_PER_TICK packets; returns packets sent */

#endif

/* Ambient sound: the background sound of the camera's cluster, sound scenery loops and their detail sounds.
 * Data: sfx/ambient.bin 'DCAB' (tools/assets/ambient_bank.py), clips: the sfx index's "play" blocks (loops ambl<n>, details ambd<n>).
 * OpenCE: game_sound.c game_sound_update :820-927, sound_manager.c :2601-3262; docs/archive/audio/AUDIO.md, "Ambient". */
#ifndef HALO_AMBIENT_H
#define HALO_AMBIENT_H

#include <stdint.h>

#define AMBIENT_BED_VOICES 4     /* background sound tracks sounding at once (a cross fade of two palettes shares loops) */
#define AMBIENT_SSCE_VOICES 2    /* sound scenery loops sounding at once: the nearest by gain */

#ifndef OCEAN_GALLERY
#define OCEAN_GALLERY 1   /* mk passes it (default 1, src/ocean_water.h); ambient.o and level.o see the same value */
#endif

typedef struct {
    float cam[3];       /* listener position, Halo world units */
    float right[3];     /* listener right vector */
    int cluster;        /* the camera's cluster in this BSP, -1 outside */
    int bg_palette;     /* that cluster's background sound palette index (DCBS cluster bg_sound), -1 none */
    int sound_env;      /* that cluster's sound environment index (DCBS cluster sound_env), -1 none */
    int dialogue;       /* a dialogue line is playing: the other sounds duck */
#if OCEAN_GALLERY
    float sea_gain;     /* F-OCEAN-GALLERY: the beds' loudness by the distance to the shore (level.c og_sea_gain), 0 = unset (full) */
#endif
} ambient_view_t;

typedef int (*ambient_cluster_fn)(const float p[3]);   /* cluster of a world position, -1 outside every cluster */

/* Reads the bank file, preloads the BSP's play blocks (sfx_preload_block, after sfx_enter_area), finds each sound scenery's cluster.
 * 0 on success, -1 when there is no bank or no entry for the BSP (silence; every other call is then a no-op). */
int ambient_init(const char *bsp_name, const char *bank_path, ambient_cluster_fn cluster_of);
/* Gameplay load order (docs/archive/audio/AUDIO_TIERS.md): with on, ambient_init preloads the beds (ambl) only; ambient_preload_details
 * then preloads the details (ambd) after the variety tier. Returns the detail blocks loaded. */
void ambient_defer_details(int on);
unsigned ambient_preload_details(void);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* Multiplayer, last of the match sounds: the sound scenery emitter blocks (ambs), in the bank's
 * priority order, each only while 64 KB of sound memory stays free after it (the check ignores
 * the preload headroom). Prints one row when the BSP has emitter blocks. Returns the blocks
 * loaded. */
unsigned ambient_preload_emitters(void);
#endif
/* Once per frame. Runs the 30 Hz logic for the time that has passed (at most 4 ticks) and sends the loop updates. */
void ambient_update(float dt, const ambient_view_t *view);
/* Pause: every loop to silence at once (they keep their phase), back with a short ramp on resume. */
void ambient_set_paused(int paused);
/* Stops every loop at once and frees the bank. Call before sfx_shutdown. Safe without init and twice. */
void ambient_shutdown(void);

uint32_t ambient_loop_count(void);     /* loops sounding, including ones fading out */
int ambient_bed_lsnd(void);            /* bank lsnd index of the bed, -1 none (debug, tests) */

#endif

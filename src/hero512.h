/* The Chief's and Cortana's 512 px base maps, cutscenes only. Portable (no KOS), host tested by tests/hero512_test.c; level.c hero512_* holds the textures.
 *
 * User rulings 2026-10-22: "512 VQ is allowed for CHIEF and Cortana EXCEPTION for their base textures in cutscenes ONLY"; "512x512 when camera within 1 wu, with
 * mips for VRAM allowance beyond", "if VRAM allows"; "Performance yeah keep it low"; "Balanced+ can receive the 512vq". It reverses the 2026-10-20 ruling "no
 * 512x512 anything" (texcap.h TEXCAP_MAX_SIDE) for those two maps and nothing else.
 *
 * OpenCE: rasterizer_xbox.c rasterizer_set_texture binds a shader's base map at its authored size and the model pass samples it with the mip chain, so this moves
 * toward OpenCE. DREAMCAST ADAPTATION: the pool is ~1.8 MB at 640x480, so the 512 map is a SECOND bitmaps.pak entry (HERO512_DATA_INDEX of the same tag, its own VQ
 * codebook; convert_bitmaps.py hero512_entry, apply_preferred_models.py for Cortana's H2 map), ~89 KB with its mip chain against 24 KB for the Chief's 256 map and
 * 7.5 KB for Cortana's 128 map. The gameplay entries are byte for byte what they were: the 512 entry is selected only by level.c hero512_pick in a cutscene
 * (cinema_mode or cinematic_on) and not in the Performance preset (the texture cap, texcap.h, stays on there), and it is resident only while the character is
 * near. Its data waits in RAM (loaded while the cutscene loads) so going near or far is one ~89 KB copy, never a disc read in the middle of a scene.
 * Everything else, every other texture and every gameplay path, never reaches this code. */
#ifndef DCE_HERO512_H
#define DCE_HERO512_H

#include <stddef.h>
#include <stdint.h>

#define HERO512_DATA_INDEX 0xB0   /* bitmaps.pak data index of the derived entry (convert_bitmaps.py HERO512_DATA_INDEX; 0x80+ composites, 0x90 ripple, 0xA0 self-illum, 0xF0 sheen) */
#define HERO512_SIDE 512
#define HERO512_NEAR 1.0f         /* wu from the camera to the character's SURFACE (distance to its centre minus its bounding radius): the 512 map goes resident */
#define HERO512_FAR 1.5f          /* ... and leaves once the surface stays beyond this for HERO512_FAR_FRAMES frames in a row (the hysteresis) */
#define HERO512_FAR_FRAMES 20
#define HERO512_RESERVE_CINEMA (32u * 1024u)    /* VRAM that must stay free after the upload in a baked cutscene: it loads no weapon */
#define HERO512_RESERVE_LEVEL (192u * 1024u)    /* in an in-level cutscene: the slack weapons picked up later need (level.c FIT_SLACK) */

typedef struct { uint8_t resident, far_frames; } hero512_t;

/* The 512 maps exist only in a cutscene, and not in the Performance preset. */
static inline int hero512_scope(int performance, int in_cutscene) { return in_cutscene && !performance; }

/* One frame's decision for one map. d: the nearest surface distance of any placement that drew it this frame, negative when none did. free_vram: the pool's free
 * bytes now; bytes: the map's size; reserve: HERO512_RESERVE_*. Returns whether the map should be resident after this frame; the caller uploads or frees on a
 * change. Near and room for it: resident. Resident stays through HERO512_NEAR..HERO512_FAR and leaves after HERO512_FAR_FRAMES frames beyond (or unseen). */
static inline int hero512_step(hero512_t *s, float d, size_t free_vram, size_t bytes, size_t reserve) {
    const int seen = d >= 0.0f;
    if (s->resident) {
        if (seen && d <= HERO512_FAR) s->far_frames = 0;
        else if (s->far_frames < 255) s->far_frames++;
        if (s->far_frames >= HERO512_FAR_FRAMES) s->resident = 0;
    } else if (seen && d <= HERO512_NEAR && free_vram >= bytes + reserve) {
        s->resident = 1;
        s->far_frames = 0;
    }
    return s->resident;
}

#endif

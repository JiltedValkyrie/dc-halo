#ifndef SFX_USE_H
#define SFX_USE_H
/* sfx/sfxuse.bin (tools/assets/sfx_use.py, DCSU v1): the material response and melee hit sounds the map cannot request, so the campaign preload leaves
 * them out of the AICA. Two sorted lists of sound tag indices:
 *   response  a projectile material response sound (default / potential / detonation) no kept (projectile, material) row of this map names
 *   melee     a melee hit sound (weapon_melee_hit_sound) no material this map can present names
 * The preload skips a tag ONLY in the loop of its own family; a sound another family loads (fire, reload, detonation, grenade, HUD ...) still loads
 * there. No file, a bad file or more tags than the table holds = skip nothing (the campaign as before). FIREFIGHT / OUTPOST do not load the file.
 * Header only: no Makefile entry. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SFX_USE_MAX 128u   /* per list; a map has about 25 response and 13 melee sounds at most */

typedef struct { uint32_t response[SFX_USE_MAX], melee[SFX_USE_MAX]; uint32_t response_count, melee_count; } sfx_use_t;

static inline void sfx_use_clear(sfx_use_t *u) { u->response_count = u->melee_count = 0; }

/* 0: loaded (the lists are set); -1: no file or not usable (nothing is skipped) */
static inline int sfx_use_load(sfx_use_t *u, const char *path) {
    sfx_use_clear(u);
    FILE *f = path ? fopen(path, "rb") : NULL;
    if (!f) return -1;
    uint32_t head[4];
    int ok = fread(head, 4, 4, f) == 4 && !memcmp(head, "DCSU", 4) && head[1] == 1u && head[2] <= SFX_USE_MAX && head[3] <= SFX_USE_MAX;
    if (ok) ok = fread(u->response, 4, head[2], f) == head[2] && fread(u->melee, 4, head[3], f) == head[3];
    fclose(f);
    if (!ok) { sfx_use_clear(u); return -1; }
    u->response_count = head[2]; u->melee_count = head[3];
    return 0;
}

static inline int sfx_use_in(const uint32_t *list, uint32_t count, uint32_t tag) {
    for (uint32_t i = 0; i < count; i++) if (list[i] == tag) return 1;
    return 0;
}
static inline int sfx_use_skips_response(const sfx_use_t *u, uint32_t tag) { return sfx_use_in(u->response, u->response_count, tag); }
static inline int sfx_use_skips_melee(const sfx_use_t *u, uint32_t tag) { return sfx_use_in(u->melee, u->melee_count, tag); }

#endif

/* FIREFIGHT's loot and held weapons as flat sprites (Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only). OpenCE draws a pickup and a held weapon as the item's
 * own model (source/items/items.c item_new: an item is an object with its own model; units.c:7675 unit_ready_desired_weapon / objects.c:4126 object_attach_to_marker: the weapon on the hand marker); the Dreamcast port drew them as impostor cards, or as the mesh when no atlas was
 * resident (draw_weapon_mesh), and in her playtests (build 513) the ring and the drops were heavy and nobody was seen holding a gun. A sprite is ONE untextured
 * quad (plus a lighter one over it) with the weapon's own length and height, in a colour by kind, standing in the hand along the weapon's own axis or lying
 * on the floor along a yaw: 8 vertices, no atlas, no VRAM, no mesh. The numbers and the colours in one place, host tested (tests/ff_sprites_test.c). */
#ifndef DCE_FF_SPRITES_H
#define DCE_FF_SPRITES_H

#include <stdint.h>
#include "gameplay.h"
#include "weapon.h"

#define FFS_REACH 60.0f          /* wu from the camera: farther loot is not drawn (the beacon is the far marker) */
#define FFS_LIST 64              /* loot entries a frame: the ring (FF_RING_ITEMS) and the drops (GP_MAX_PICKUPS) share the list, nearest first by pool order */
#define FFS_MIN_PX 1.0f          /* the least half width on the screen, in output pixels */
#define FFS_GROW 1.35f           /* a weapon or box lying on the floor is drawn this much bigger than its model, so a 30 cm box is found */
#define FFS_TOP_WIDTH 0.45f      /* the lighter top streak is this share of the body's width */
#define FFS_TOP_LIGHT 1.55f      /* ... and this much brighter */
#define FFS_VERTS 120            /* a sprite is drawn while more than this many vertices are left in the frame's list (8 a sprite) */

/* the body colour of a weapon by its kind (WPN_*): the human guns dark steel, the plasma weapons blue, the needler pink (the colour of its crystals) */
static inline uint32_t ffs_weapon_rgb(unsigned wk) {
    if (wk == WPN_PLASMA_PISTOL || wk == WPN_PLASMA_RIFLE) return 0xff3a8cd0u;
    if (wk == WPN_NEEDLER) return 0xffc060b8u;
    return 0xff687078u;
}
/* the body colour of any pickup by its GP_PICKUP_* kind: a weapon by its kind, a health kit white, a shield blue, a frag grenade green, a plasma grenade blue, an ammo box olive */
static inline uint32_t ffs_rgb(unsigned kind) {
    if (kind == GP_PICKUP_HEALTH) return 0xfff0f0f0u;
    if (kind == GP_PICKUP_SHIELD) return 0xff50a0ffu;
    if (kind >= GP_PICKUP_GRENADE && kind < GP_PICKUP_WEAPON) return kind == GP_PICKUP_GRENADE ? 0xff3c7a3cu : 0xff48a0f0u;
    if (kind >= GP_PICKUP_WEAPON && kind < GP_PICKUP_AMMO) return ffs_weapon_rgb(kind - GP_PICKUP_WEAPON);
    if (kind == GP_PICKUP_SUPPLY) return 0xff8a6a3cu;   /* a SUPPLY crate (src/ff_loot.h): crate brown */
    return 0xff6c7c3cu;
}
/* the length of a pickup's sprite in wu when its model is not at hand (a model of the pak gives its own bounds): a weapon about its model's length, a box or a grenade short */
static inline float ffs_default_len(unsigned kind) {
    static const float gun[WPN_CE_TYPES] = { 0.22f, 0.55f, 0.22f, 0.40f, 0.80f, 0.60f, 0.80f, 0.35f };   /* WPN_ order */
    if (kind >= GP_PICKUP_WEAPON && kind < GP_PICKUP_AMMO) return (kind - GP_PICKUP_WEAPON) < WPN_CE_TYPES ? gun[kind - GP_PICKUP_WEAPON] : 0.40f;
    if (kind >= GP_PICKUP_GRENADE && kind < GP_PICKUP_WEAPON) return 0.10f;
    if (kind == GP_PICKUP_SUPPLY) return 0.30f;   /* a crate, a little bigger than an ammo box */
    return 0.22f;   /* health, shield, ammo */
}
/* half the sprite's height from its length: a gun is about a quarter as tall as it is long, never thinner than 2.5 cm */
static inline float ffs_half_from_len(float len) {
    const float h = len * 0.125f;
    return h < 0.025f ? 0.025f : h;
}
/* the lighter colour of the top streak: each channel x FFS_TOP_LIGHT, clamped, alpha kept */
static inline uint32_t ffs_top_rgb(uint32_t argb) {
    uint32_t out = argb & 0xff000000u;
    for (int s = 0; s <= 16; s += 8) {
        float c = (float)(argb >> s & 255u) * FFS_TOP_LIGHT;
        out |= (uint32_t)(c > 255.0f ? 255.0f : c) << s;
    }
    return out;
}
/* an RGB with its channels scaled by s (0..1), alpha kept (the scene's brightness, as the cards') */
static inline uint32_t ffs_scale(uint32_t argb, float s) {
    if (s < 0.0f) s = 0.0f;
    if (s > 1.0f) s = 1.0f;
    return (argb & 0xff000000u) | (uint32_t)((float)(argb >> 16 & 255u) * s) << 16 | (uint32_t)((float)(argb >> 8 & 255u) * s) << 8 | (uint32_t)((float)(argb & 255u) * s);
}

#endif

#include <stdlib.h>
#include <string.h>
#include "aim_tags.h"
#include "assets.h"
#include "weapon.h"
#include "map.h"
#include <stdio.h>
#include "dce_mem.h"

static aim_weapon_t weapons[WPN_TYPES];
static unsigned weapons_loaded;   /* bit per WPN_* kind */
#define AIM_TAGS_VEHICLE_WEAPONS 16
static aim_weapon_t vehicle_weapons[AIM_TAGS_VEHICLE_WEAPONS];   /* the vehicle weapon records WPN_TYPES.. (b40 has 6) */
static uint32_t vehicle_loaded;   /* bit per record past WPN_TYPES */
static aim_control_t control;
static int state;   /* 0 untried, 1 ready, 2 failed */

static uint32_t find_tag(const char cls[4], const char *name) {
    for (uint32_t i = 0; i < asset_tag_count(); i++) {
        const char *c = asset_tag_class(i), *n = asset_tag_name(i);
        if (c && n && !memcmp(c, cls, 4) && !strcmp(n, name)) return i;
    }
    return UINT32_MAX;
}

static int load_index(const asset_pak *pak, uint32_t index, int (*parse)(const uint8_t *, uint32_t, void *), void *out) {
    const asset_entry *e = index == UINT32_MAX ? NULL : asset_pak_find(pak, index);
    uint8_t *blob = e ? asset_pak_load(pak, e) : NULL;
    int ok = blob && parse(blob, e->size, out);
    free(blob);
    return ok;
}

static int load_one(const asset_pak *pak, const char *cls, const char *name, int (*parse)(const uint8_t *, uint32_t, void *), void *out) {
    return load_index(pak, find_tag(cls, name), parse, out);
}

static int parse_weapon(const uint8_t *b, uint32_t size, void *out) { return aim_weapon_from_tag(b, size, out); }
static int parse_control(const uint8_t *b, uint32_t size, void *out) { return aim_control_from_tag(b, size, out); }

int aim_tags_load(void) {
    if (state) return state == 1 ? 0 : -1;
    state = 2;
    char path[64];
    snprintf(path, sizeof(path), "%s/tagindex.bin", map_root());
    if (!asset_tag_count() && asset_tagindex_open(path) < 0) return -1;
    asset_pak pak;
    snprintf(path, sizeof(path), "%s/tags.pak", map_root());
    if (asset_pak_open(&pak, path) < 0) return -1;
    /* every weapon of weapons.bin by its tag index; the pistol and rifle are required, the others only when present */
    weapons_loaded = 0;
    for (unsigned k = 0; k < WPN_TYPES; k++) {
        uint32_t tag = weapon_def(k)->tag;
        if (tag != WPN_NONE && load_index(&pak, tag, parse_weapon, &weapons[k])) weapons_loaded |= 1u << k;
#if WPN_TYPES > WPN_CE_TYPES
        /* A Halo 2 kind has no tag blob in tags.pak: its zoom comes from its weapons.bin record (the Halo 2 tag's levels and
         * magnification, mp_h2_weapons.py). No aim assist: the Halo 2 numbers are not ported (DEPARTURE, #572). */
        else if (k >= WPN_CE_TYPES && weapon_def(k)->zoom_levels) {
            const wpn_def_t *d = weapon_def(k);
            dce_memset(&weapons[k], 0, sizeof(weapons[k]));
            weapons[k].zoom_levels = d->zoom_levels;
            weapons[k].zoom_min = d->zoom_mag_lo;
            weapons[k].zoom_max = d->zoom_mag_hi;
            weapons[k].only_zoomed = 1;
            weapons_loaded |= 1u << k;
        }
        /* #583: a Halo 2 kind that lunges (the energy sword) has its own aim assist from its weapons.bin lunge row: the lunge test and the lock reticle read it */
        else if (k >= WPN_CE_TYPES && weapon_h2_lunge(k)) {
            const wpn_h2_lunge_t *l = weapon_h2_lunge(k);
            dce_memset(&weapons[k], 0, sizeof(weapons[k]));
            weapons[k].autoaim_angle = l->autoaim_angle;
            weapons[k].autoaim_distance = l->autoaim_range;
            weapons[k].magnetism_angle = l->magnetism_angle;
            weapons[k].magnetism_distance = l->magnetism_range;
            weapons_loaded |= 1u << k;
        }
#endif
    }
    vehicle_loaded = 0;   /* the vehicle guns (a map without vehicles has none: the getter returns NULL, the shot is not bent, as a weapon without aim assist) */
    for (unsigned k = 0; k < wpn_vehicle_weapon_count() && k < AIM_TAGS_VEHICLE_WEAPONS; k++) {
        const wpn_def_t *d = weapon_def_any(WPN_TYPES + k);
        if (d && d->tag != WPN_NONE && load_index(&pak, d->tag, parse_weapon, &vehicle_weapons[k])) vehicle_loaded |= 1u << k;
    }
    int ok = (weapons_loaded & 3u) == 3u && load_one(&pak, "gtam", "globals\\globals", parse_control, &control);
    asset_pak_close(&pak);
    if (ok) state = 1;
    return ok ? 0 : -1;
}

const aim_weapon_t *aim_tags_weapon(unsigned kind) {
    if (state != 1) return NULL;
    if (kind >= WPN_TYPES) return kind - WPN_TYPES < AIM_TAGS_VEHICLE_WEAPONS && (vehicle_loaded >> (kind - WPN_TYPES) & 1u) ? &vehicle_weapons[kind - WPN_TYPES] : NULL;
    return (weapons_loaded >> kind & 1u) ? &weapons[kind] : NULL;
}
const aim_control_t *aim_tags_control(void) { return state == 1 ? &control : NULL; }
void aim_tags_reset(void) { state = 0; weapons_loaded = 0; vehicle_loaded = 0; }

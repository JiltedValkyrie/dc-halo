#include <stdlib.h>
#include <string.h>
#include "aim_tags.h"
#include "assets.h"
#include "weapon.h"

static aim_weapon_t weapons[WPN_TYPES];
static aim_control_t control;
static int state;   /* 0 untried, 1 ready, 2 failed */

static uint32_t find_tag(const char cls[4], const char *name) {
    for (uint32_t i = 0; i < asset_tag_count(); i++) {
        const char *c = asset_tag_class(i), *n = asset_tag_name(i);
        if (c && n && !memcmp(c, cls, 4) && !strcmp(n, name)) return i;
    }
    return UINT32_MAX;
}

static int load_one(const asset_pak *pak, const char *cls, const char *name, int (*parse)(const uint8_t *, uint32_t, void *), void *out) {
    uint32_t index = find_tag(cls, name);
    const asset_entry *e = index == UINT32_MAX ? NULL : asset_pak_find(pak, index);
    uint8_t *blob = e ? asset_pak_load(pak, e) : NULL;
    int ok = blob && parse(blob, e->size, out);
    free(blob);
    return ok;
}

static int parse_weapon(const uint8_t *b, uint32_t size, void *out) { return aim_weapon_from_tag(b, size, out); }
static int parse_control(const uint8_t *b, uint32_t size, void *out) { return aim_control_from_tag(b, size, out); }

int aim_tags_load(void) {
    if (state) return state == 1 ? 0 : -1;
    state = 2;
    if (!asset_tag_count() && asset_tagindex_open("/cd/a10/tagindex.bin") < 0) return -1;
    asset_pak pak;
    if (asset_pak_open(&pak, "/cd/a10/tags.pak") < 0) return -1;
    int ok = load_one(&pak, "paew", "weapons\\pistol\\pistol", parse_weapon, &weapons[WPN_PISTOL]) &&
             load_one(&pak, "paew", "weapons\\assault rifle\\assault rifle", parse_weapon, &weapons[WPN_RIFLE]) &&
             load_one(&pak, "gtam", "globals\\globals", parse_control, &control);
    asset_pak_close(&pak);
    if (ok) state = 1;
    return ok ? 0 : -1;
}

const aim_weapon_t *aim_tags_weapon(unsigned kind) { return state == 1 && kind < WPN_TYPES ? &weapons[kind] : NULL; }
const aim_control_t *aim_tags_control(void) { return state == 1 ? &control : NULL; }

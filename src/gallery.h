/* DREAMCAST MAGIC: the extras model viewer (docs/plans/DREAMCAST_MAGIC.md). Portable (no KOS, no SH4ZAM), host tested by tests/gallery_test.c;
 * level.c level_gallery draws it.
 *
 * DEPARTURE, not OpenCE: OpenCE has no model viewer. The user asked for one (2026-10-22); the lead approved it as an EXTRAS mode reached from the
 * main menu. It never runs during a game and writes nothing to a save or the settings. The models go through the game's own path (load_slot,
 * build_ctx, draw_regions, draw_detail, the reflection pass), so what it shows is what the game draws.
 *
 * Slice 1 shows what the built map paks hold: models_f.pak's top tier (Halo's high cut for the non-hero characters, Xtreme for the Chief and the
 * vehicles), base maps at their baked size (256 px for almost every map). Halo's super high meshes and the 512 px maps come with the gallery's own
 * pak (piece G1). Each entry names the maps whose models.pak holds it (map.h order, bit = map index), from the census of assets_build on
 * 2026-10-22; tests/test_gallery.py checks the masks against a built tree. */
#ifndef DCE_GALLERY_H
#define DCE_GALLERY_H

#include <stddef.h>
#include <stdint.h>

#include "menu.h"   /* GALLERY_MODE, the kill switch */

enum { GALLERY_TAB_HEROES, GALLERY_TAB_HUMANS, GALLERY_TAB_ENEMY, GALLERY_TAB_VEHICLES, GALLERY_TAB_WEAPONS, GALLERY_TAB_PROPS, GALLERY_TABS };
enum { GALLERY_SUB_COVENANT, GALLERY_SUB_FLOOD, GALLERY_SUB_FORERUNNER, GALLERY_SUBS };   /* the ENEMY tab's sub-tabs (user 2026-10-22) */
static const char *const gallery_tab_names[GALLERY_TABS] = { "HEROES", "HUMANS", "ENEMY", "VEHICLES", "WEAPONS", "PROPS" };
static const char *const gallery_sub_names[GALLERY_SUBS] = { "COVENANT", "FLOOD", "FORERUNNER" };

typedef struct {
    uint8_t tab, sub;          /* GALLERY_TAB_*, GALLERY_SUB_* (ENEMY only, 0 elsewhere) */
    const char *label;         /* the picker's name */
    const char *tag, *alt;     /* the model tag; alt: the same model under another tag (Cortana's Halo 2 package is built onto both of hers), or NULL */
    uint16_t maps, alt_maps;   /* the maps whose models.pak holds tag / alt */
} gallery_entry_t;

/* Cortana is only ever the Halo 2 model in Halo: DCE (user ruling 2026-10-22): both of her tags carry that package (apply_preferred_models.py). */
static const gallery_entry_t gallery_catalog[] = {
    { GALLERY_TAB_HEROES, 0, "MASTER CHIEF", "characters\\cyborg\\cyborg", NULL, 0x3ffu, 0x000u },
    { GALLERY_TAB_HEROES, 0, "CORTANA", "characters\\cortana\\cortana", "characters\\cortana\\halo_enhanced\\halo_enhanced", 0x201u, 0x090u },
    { GALLERY_TAB_HEROES, 0, "CAPTAIN KEYES", "characters\\captain\\captain", NULL, 0x225u, 0x000u },
    { GALLERY_TAB_HEROES, 0, "SERGEANT JOHNSON", "cinematics\\johnson\\johnson", NULL, 0x200u, 0x000u },
    { GALLERY_TAB_HEROES, 0, "343 GUILTY SPARK", "characters\\monitor\\monitor", NULL, 0x2e0u, 0x000u },
    { GALLERY_TAB_HEROES, 0, "HALO", "scenery\\halo\\halo", NULL, 0x001u, 0x000u },
    { GALLERY_TAB_HUMANS, 0, "MARINE", "characters\\marine\\marine", NULL, 0x026u, 0x000u },
    { GALLERY_TAB_HUMANS, 0, "MARINE, ARMORED", "characters\\marine_armored\\marine_armored", NULL, 0x03fu, 0x000u },
    { GALLERY_TAB_HUMANS, 0, "CREWMAN", "characters\\crewman\\crewman", NULL, 0x003u, 0x000u },
    { GALLERY_TAB_HUMANS, 0, "PILOT", "characters\\pilot\\pilot", NULL, 0x003u, 0x000u },
    { GALLERY_TAB_HUMANS, 0, "KEYES, IN UNIFORM", "characters\\captain_ingame\\captain_ingame", NULL, 0x004u, 0x000u },
    { GALLERY_TAB_HUMANS, 0, "KEYES, FATIGUES", "characters\\captain_ingame\\fatigues\\fatigues", NULL, 0x020u, 0x000u },
    { GALLERY_TAB_ENEMY, 0, "ELITE", "characters\\elite\\elite", NULL, 0x19fu, 0x000u },
    { GALLERY_TAB_ENEMY, 0, "ELITE, SPEC OPS", "characters\\elite\\elite_special\\elite_special", NULL, 0x39cu, 0x000u },
    { GALLERY_TAB_ENEMY, 0, "GRUNT", "characters\\grunt\\grunt", NULL, 0x3bfu, 0x000u },
    { GALLERY_TAB_ENEMY, 0, "JACKAL", "characters\\jackal\\jackal", NULL, 0x1beu, 0x000u },
    { GALLERY_TAB_ENEMY, 0, "HUNTER", "characters\\hunter\\hunter", NULL, 0x39cu, 0x000u },
    { GALLERY_TAB_ENEMY, 0, "ENGINEER", "characters\\engineer\\engineer", NULL, 0x008u, 0x000u },
    { GALLERY_TAB_ENEMY, 1, "INFECTION FORM", "characters\\flood_infection\\flood_infection", NULL, 0x3e0u, 0x000u },
    { GALLERY_TAB_ENEMY, 1, "CARRIER FORM", "characters\\floodcarrier\\floodcarrier", NULL, 0x3c0u, 0x000u },
    { GALLERY_TAB_ENEMY, 1, "COMBAT FORM, HUMAN", "characters\\floodcombat_human\\floodcombat_human", NULL, 0x3e0u, 0x000u },
    { GALLERY_TAB_ENEMY, 1, "COMBAT FORM, ELITE", "characters\\floodcombat elite\\floodcombat elite", NULL, 0x3e0u, 0x000u },
    { GALLERY_TAB_ENEMY, 1, "KEYES, FLOOD", "characters\\flood_captain\\flood_captain", NULL, 0x100u, 0x000u },
    { GALLERY_TAB_ENEMY, 2, "SENTINEL", "characters\\sentinel\\sentinel", NULL, 0x2e0u, 0x000u },
    { GALLERY_TAB_VEHICLES, 0, "WARTHOG", "vehicles\\warthog\\warthog", NULL, 0x29bu, 0x000u },
    { GALLERY_TAB_VEHICLES, 0, "SCORPION", "vehicles\\scorpion\\scorpion", NULL, 0x011u, 0x000u },
    { GALLERY_TAB_VEHICLES, 0, "PELICAN", "vehicles\\pelican\\pelican", NULL, 0x23fu, 0x000u },
    { GALLERY_TAB_VEHICLES, 0, "LONGSWORD", "vehicles\\fighterbomber\\fighterbomber", NULL, 0x201u, 0x000u },
    { GALLERY_TAB_VEHICLES, 0, "LIFEPOD", "vehicles\\lifepod\\lifepod", NULL, 0x00bu, 0x000u },
    { GALLERY_TAB_VEHICLES, 0, "BANSHEE", "vehicles\\banshee\\banshee", NULL, 0x39au, 0x000u },
    { GALLERY_TAB_VEHICLES, 0, "GHOST", "vehicles\\ghost\\ghost", NULL, 0x198u, 0x000u },
    { GALLERY_TAB_VEHICLES, 0, "WRAITH", "vehicles\\wraith\\wraith", NULL, 0x194u, 0x000u },
    { GALLERY_TAB_VEHICLES, 0, "SPIRIT DROPSHIP", "vehicles\\c_dropship\\c_dropship", NULL, 0x39eu, 0x000u },
    { GALLERY_TAB_VEHICLES, 0, "SHADE TURRET", "vehicles\\c gun turret\\c gun turret", NULL, 0x3b4u, 0x000u },
    { GALLERY_TAB_WEAPONS, 0, "ASSAULT RIFLE", "weapons\\assault rifle\\assault rifle", NULL, 0x3ffu, 0x000u },
    { GALLERY_TAB_WEAPONS, 0, "PISTOL", "weapons\\pistol\\pistol", NULL, 0x3ffu, 0x000u },
    { GALLERY_TAB_WEAPONS, 0, "SNIPER RIFLE", "weapons\\sniper rifle\\sniper rifle", NULL, 0x196u, 0x000u },
    { GALLERY_TAB_WEAPONS, 0, "ROCKET LAUNCHER", "weapons\\rocket launcher\\rocket launcher", NULL, 0x3f8u, 0x000u },
    { GALLERY_TAB_WEAPONS, 0, "SHOTGUN", "weapons\\shotgun\\shotgun", NULL, 0x3e0u, 0x000u },
    { GALLERY_TAB_WEAPONS, 0, "FLAMETHROWER", "weapons\\flamethrower\\flamethrower", NULL, 0x140u, 0x000u },
    { GALLERY_TAB_WEAPONS, 0, "NEEDLER", "weapons\\needler\\needler", NULL, 0x3feu, 0x000u },
    { GALLERY_TAB_WEAPONS, 0, "PLASMA PISTOL", "weapons\\plasma pistol\\plasma pistol", NULL, 0x3ffu, 0x000u },
    { GALLERY_TAB_WEAPONS, 0, "PLASMA RIFLE", "weapons\\plasma rifle\\plasma rifle", NULL, 0x3ffu, 0x000u },
    { GALLERY_TAB_WEAPONS, 0, "FUEL ROD GUN", "weapons\\fuel rod gun\\fuel rod gun", NULL, 0x380u, 0x000u },
    { GALLERY_TAB_WEAPONS, 0, "ENERGY SWORD", "weapons\\energy sword\\energy sword", NULL, 0x09cu, 0x000u },
    { GALLERY_TAB_WEAPONS, 0, "FRAG GRENADE", "weapons\\frag grenade\\frag grenade", NULL, 0x3ffu, 0x000u },
    { GALLERY_TAB_WEAPONS, 0, "PLASMA GRENADE", "weapons\\plasma grenade\\plasma grenade", NULL, 0x3ffu, 0x000u },
    { GALLERY_TAB_PROPS, 0, "LIFEPOD, ENTRY", "scenery\\vehicles\\lifepod_atmosphere_entry\\lifepod_atmosphere_entry", NULL, 0x001u, 0x000u },
    { GALLERY_TAB_PROPS, 0, "LIFEPOD, CRASHED", "scenery\\vehicles\\lifepod_crashed\\lifepod_crashed", NULL, 0x002u, 0x000u },
    { GALLERY_TAB_PROPS, 0, "PELICAN, CRASHED", "scenery\\vehicles\\pelican_crashed\\pelican_crashed", NULL, 0x028u, 0x000u },
    { GALLERY_TAB_PROPS, 0, "SPIRIT, CRASHED", "scenery\\vehicles\\c_dropship_crashed\\c_dropship_crashed", NULL, 0x020u, 0x000u },
    { GALLERY_TAB_PROPS, 0, "BANSHEE, CRASHED", "scenery\\debris\\banshee_crashed\\banshee_crashed", NULL, 0x100u, 0x000u },
    { GALLERY_TAB_PROPS, 0, "LIFEPOD LAUNCHER", "levels\\a10\\devices\\lifepod device\\lifepod device", NULL, 0x001u, 0x000u },
    { GALLERY_TAB_PROPS, 0, "TORPEDO BRIDGE", "levels\\a30\\devices\\torpedo_bridge\\torpedo_bridge", NULL, 0x002u, 0x000u },
    { GALLERY_TAB_PROPS, 0, "HOLO HALO RING", "levels\\b40\\devices\\holo halo ring\\holo halo ring", NULL, 0x090u, 0x000u },
    { GALLERY_TAB_PROPS, 0, "HOLO HALO CONTROL", "levels\\b40\\devices\\holo halo control\\holo halo control", NULL, 0x090u, 0x000u },
    { GALLERY_TAB_PROPS, 0, "HOLO SOLAR SYSTEM", "levels\\b40\\devices\\holo halo solar system\\holo halo solar system", NULL, 0x090u, 0x000u },
    { GALLERY_TAB_PROPS, 0, "CORTANA CHIP", "scenery\\cortana_chip\\cortana_chip", NULL, 0x291u, 0x000u },
};
#define GALLERY_ENTRIES (sizeof(gallery_catalog) / sizeof(gallery_catalog[0]))
#define GALLERY_TAB_MAX 16   /* the most entries one tab (or ENEMY sub-tab) has, with room */

/* The entries of one tab (and sub-tab), in catalog order: writes up to cap indices, returns the count. */
static inline unsigned gallery_tab_entries(unsigned tab, unsigned sub, uint16_t *out, unsigned cap) {
    unsigned n = 0;
    for (unsigned i = 0; i < GALLERY_ENTRIES; i++)
        if (gallery_catalog[i].tab == tab && (tab != GALLERY_TAB_ENEMY || gallery_catalog[i].sub == sub) && n < cap) out[n++] = (uint16_t)i;
    return n;
}

/* The map to load entry e from, given the maps on this disc (bit = map index) and the map already open (-1: none): the open one when it holds
 * the model (no reload), else the first that does (a10 first: its space backdrop). *alt = 1 when it is the alt tag there. -1: not on this disc. */
static inline int gallery_pick_map(const gallery_entry_t *e, uint16_t on_disc, int open, int *alt) {
    const uint16_t main = e->maps & on_disc, other = e->alt_maps & on_disc;
    if (open >= 0 && (main >> open & 1u)) { *alt = 0; return open; }
    if (open >= 0 && (other >> open & 1u)) { *alt = 1; return open; }
    for (int m = 0; m < 16; m++) {
        if (main >> m & 1u) { *alt = 0; return m; }
        if (other >> m & 1u) { *alt = 1; return m; }
    }
    return -1;
}

/* ---- the camera: orbit (look actions), pan (move actions), zoom (fire / zoom actions) ---- */
#define GALLERY_ORBIT_RATE 2.2f      /* radians a second at full stick */
#define GALLERY_PITCH_MAX 1.45f      /* radians: never over the pole */
#define GALLERY_ZOOM_RATE 1.1f       /* the distance shrinks or grows by this fraction a second while the trigger is held (LT / RT are digital) */
#define GALLERY_ZOOM_NEAR 0.3f       /* nearest: this fraction of the bounding radius from the centre (close enough to read a base map) */
#define GALLERY_ZOOM_FAR 6.0f        /* farthest: radii */
#define GALLERY_PAN_RATE 0.8f        /* the screen's half height a second at full stick */
#define GALLERY_PAN_KEEP 0.8f        /* the model's centre never leaves the middle 80% of the screen */
#define GALLERY_NEAR_MIN 0.08f       /* wu: the nearest the zoom goes whatever the model's size */

typedef struct {
    float yaw, pitch;      /* the view direction (level.c set_camera's yaw / pitch) */
    float dist;            /* eye to the orbit target, wu */
    float pan_x, pan_y;    /* the target's offset from the model's centre along the view's right / up axes, wu */
    float radius;          /* the model's bounding radius */
} gallery_cam_t;

static inline float gallery_clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static inline float gallery_dist_min(const gallery_cam_t *c) {
    const float d = c->radius * GALLERY_ZOOM_NEAR;
    return d > GALLERY_NEAR_MIN ? d : GALLERY_NEAR_MIN;
}
static inline float gallery_dist_max(const gallery_cam_t *c) {
    const float d = c->radius * GALLERY_ZOOM_FAR;
    return d > gallery_dist_min(c) ? d : gallery_dist_min(c);
}

/* The opening view: from the model's front left, a little above, the whole model in the frame. half_tan: tan of the smaller half field of
 * view (the vertical one, 240 / focal). */
static inline void gallery_cam_reset(gallery_cam_t *c, float radius, float half_tan) {
    c->radius = radius > 0.01f ? radius : 0.01f;
    c->yaw = 3.14159265f + 0.6f;   /* looking back along -x at the model's front (+x) */
    c->pitch = -0.25f;
    c->dist = gallery_clampf(c->radius * 1.15f / (half_tan > 0.05f ? half_tan : 0.05f), gallery_dist_min(c), gallery_dist_max(c));
    c->pan_x = c->pan_y = 0.0f;
}

/* The pan limit: the centre is seen at -pan / dist of the view (x / z), kept inside GALLERY_PAN_KEEP of the frustum's half extents fx, fy
 * (level.c frustum_x / frustum_y: x / z and y / z at the screen edge). */
static inline void gallery_pan_clamp(gallery_cam_t *c, float fx, float fy) {
    const float lx = GALLERY_PAN_KEEP * fx * c->dist, ly = GALLERY_PAN_KEEP * fy * c->dist;
    c->pan_x = gallery_clampf(c->pan_x, -lx, lx);
    c->pan_y = gallery_clampf(c->pan_y, -ly, ly);
}

/* One frame. look_x / look_y: right / up, -1..1 (the caller applies INVERT LOOK Y); move_x / move_y: strafe right / forward, -1..1;
 * zoom: +1 in, -1 out, 0 none. */
static inline void gallery_cam_step(gallery_cam_t *c, float look_x, float look_y, float move_x, float move_y, int zoom, float dt, float fx, float fy) {
    if (dt > 0.1f) dt = 0.1f;
    c->yaw -= look_x * GALLERY_ORBIT_RATE * dt;
    c->pitch = gallery_clampf(c->pitch + look_y * GALLERY_ORBIT_RATE * dt, -GALLERY_PITCH_MAX, GALLERY_PITCH_MAX);
    if (zoom > 0) c->dist *= 1.0f - GALLERY_ZOOM_RATE * dt;
    else if (zoom < 0) c->dist *= 1.0f + GALLERY_ZOOM_RATE * dt;
    c->dist = gallery_clampf(c->dist, gallery_dist_min(c), gallery_dist_max(c));
    c->pan_x += move_x * GALLERY_PAN_RATE * fy * c->dist * dt;   /* the screen's half height in wu at the target is fy * dist */
    c->pan_y += move_y * GALLERY_PAN_RATE * fy * c->dist * dt;
    gallery_pan_clamp(c, fx, fy);
}

/* ---- the mip bias (the PVR's TSP D-adjust, KOS pvr.h PVR_TA_PM2_MIPBIAS bits 11:8, in quarters: 4 = 1.00 = PVR_MIPBIAS_NORMAL) ----
 * It moves the hardware's per pixel mip choice; it does not pick a level. Chosen by the distance from the eye to the model's nearest surface (its
 * centre's distance minus its bounding radius, 0 inside it). Up close the top level is magnified and a bias changes nothing, so it stays normal;
 * farther out the baked maps minify and a quarter level sharper keeps their detail; it stops at 0.75 so an orbit does not shimmer. Gallery only:
 * every gameplay header keeps PVR_MIPBIAS_NORMAL. */
typedef struct { float below; uint8_t bias; } gallery_bias_row_t;
static const gallery_bias_row_t gallery_bias_table[] = {
    { 1.0f, 4 },      /* nearest surface under 1 wu: 1.00 (normal) */
    { 4.0f, 3 },      /* 1 to 4 wu: 0.75 */
    { 1e30f, 3 },     /* beyond: 0.75 */
};
#define GALLERY_BIAS_NORMAL 4u
static inline unsigned gallery_mip_bias(float nearest_surface) {
    for (size_t i = 0; i < sizeof(gallery_bias_table) / sizeof(gallery_bias_table[0]); i++)
        if (nearest_surface < gallery_bias_table[i].below) return gallery_bias_table[i].bias;
    return GALLERY_BIAS_NORMAL;
}
/* A TSP word (pvr_poly_hdr_t.mode2) with its D-adjust set to bias. */
static inline uint32_t gallery_mode2_bias(uint32_t mode2, unsigned bias) { return (mode2 & ~(0xFu << 8)) | ((uint32_t)(bias & 0xFu) << 8); }

/* ---- backdrops (D-pad left / right) ---- */
enum { GALLERY_BACK_GREY, GALLERY_BACK_SPACE, GALLERY_BACK_SKY, GALLERY_BACKS };
static const char *const gallery_back_names[GALLERY_BACKS] = { "GREY", "PILLAR OF AUTUMN SPACE", "MAP SKY" };
/* The next usable backdrop from cur in direction dir (+1 / -1); usable: bit per GALLERY_BACK_*. Grey is always usable. */
static inline int gallery_back_step(int cur, int dir, unsigned usable) {
    usable |= 1u << GALLERY_BACK_GREY;
    for (int k = 1; k <= GALLERY_BACKS; k++) {
        const int b = ((cur + dir * k) % GALLERY_BACKS + GALLERY_BACKS) % GALLERY_BACKS;
        if (usable >> b & 1u) return b;
    }
    return GALLERY_BACK_GREY;
}

#endif

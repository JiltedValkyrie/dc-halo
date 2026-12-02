/* DREAMCAST MAGIC: the extras model viewer (docs/plans/DREAMCAST_MAGIC.md). Portable (no KOS; SH4ZAM for the math), host tested by tests/gallery_test.c;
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
#include <math.h>
#include <stdint.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>
#include "atan2_refined.h"
#include "menu.h"   /* GALLERY_MODE, the kill switch */
#include "model_tier.h"   /* MODEL_TIER_*: MORE > DETAIL picks a tier of the Halo 2 Chief's DCMD */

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
    { GALLERY_TAB_PROPS, 0, "HOLO CONTROL", "levels\\b30\\devices\\interior tech objects\\holo control\\holo control", NULL, 0x0fau, 0x000u },
    { GALLERY_TAB_PROPS, 0, "HOLO DISPLAY SQUARE", "levels\\b30\\devices\\interior tech objects\\holo display square\\holo display square", NULL, 0x068u, 0x000u },
    { GALLERY_TAB_PROPS, 0, "HOLO DISPLAY TALL", "levels\\b30\\devices\\interior tech objects\\holo display tall\\holo display tall", NULL, 0x068u, 0x000u },
    { GALLERY_TAB_PROPS, 0, "HOLO DISPLAY WIDE", "levels\\b30\\devices\\interior tech objects\\holo display wide\\holo display wide", NULL, 0x068u, 0x000u },
    { GALLERY_TAB_PROPS, 0, "TELEPORT RING", "cinematics\\effects\\teleportation\\teleportation", NULL, 0x1e0u, 0x000u },   /* a fade-when-parallel volume (VOLUMES on the JETS tab) */
    { GALLERY_TAB_PROPS, 0, "FOGLIGHT", "levels\\b40\\devices\\b40_foglight\\b40_foglight", NULL, 0x0b0u, 0x000u },   /* ... and a light volume */
    { GALLERY_TAB_PROPS, 0, "CORTANA CHIP", "scenery\\cortana_chip\\cortana_chip", NULL, 0x291u, 0x000u },
    /* The user's easter egg (docs/plans/DREAMCAST_MAGIC.md "The Halo 2 Master Chief"): the LAST row of the HEROES list with a BLANK label until the first A on it, built
     * from her Halo 2 disc by build_gallery.py (no map of the Halo CE disc holds him: maps 0, loaded from gallery.pak by his catalog index). */
    { GALLERY_TAB_HEROES, 0, "MASTER CHIEF (HALO 2)", "characters\\masterchief_h2\\masterchief_h2", NULL, 0x000u, 0x000u },
    /* The OUTPOST female marines (her ask 2026-10-25: "add our female marines ... put them under Humans"): the bot bodies of tools/assets/outpost_bodies.py
     * (her Halo 2 disc, like the Halo 2 Chief: maps 0, loaded from gallery.pak by catalog index), on the Chief's graph. Last in the catalog so no index moves. */
    { GALLERY_TAB_HUMANS, 0, "FEMALE MARINE, LAURA", "outpost\\bodies\\marine_f_3", NULL, 0x000u, 0x000u },
    { GALLERY_TAB_HUMANS, 0, "FEMALE MARINE, LORRAINE", "outpost\\bodies\\marine_f_4", NULL, 0x000u, 0x000u },
    { GALLERY_TAB_HUMANS, 0, "FEMALE MARINE, MICHELLE", "outpost\\bodies\\marine_f_5", NULL, 0x000u, 0x000u },
    /* The OUTPOST female Spartans (her ask 2026-10-25: "the female Spartans are missing"): the SPARTAN F body and the female player's MARK VI (outpost_bodies.h OB_SPARTAN_F,
     * OB_SPARTAN_F_MARK_VI), pak only like the marines, on the Chief's graph. Appended last again so no catalog index moves. */
    { GALLERY_TAB_HUMANS, 0, "FEMALE SPARTAN", "outpost\\bodies\\spartan_f_6", NULL, 0x000u, 0x000u },
    { GALLERY_TAB_HUMANS, 0, "FEMALE SPARTAN, MARK VI", "outpost\\bodies\\mark_vi_f_7", NULL, 0x000u, 0x000u },
};
#define GALLERY_ENTRIES (sizeof(gallery_catalog) / sizeof(gallery_catalog[0]))
#define GALLERY_EGG_TAG "characters\\masterchief_h2\\masterchief_h2"
/* The easter egg row: its label is blank (and its value empty) until it is revealed; revealed = the first A on it, kept in RAM until she leaves DREAMCAST MAGIC. */
static inline int gallery_entry_is_egg(unsigned index) { return index < GALLERY_ENTRIES && !strcmp(gallery_catalog[index].tag, GALLERY_EGG_TAG); }
/* An entry no Halo CE map holds (maps 0): built into gallery.pak from her Halo 2 disc (the egg, the OUTPOST female marines). */
static inline int gallery_entry_pak_only(unsigned index) { return gallery_entry_is_egg(index) || (index < GALLERY_ENTRIES && !strncmp(gallery_catalog[index].tag, "outpost\\bodies\\", 15)); }
/* The clip an entry starts on, by name, when its graph has it (her ask 2026-10-25): the female marines "stand rifle move-front", Cortana none (her idle by the
 * default rule), the pilot's own "idle"; NULL: gallery_default_clip's rule (the stand idle). The Spartans and Chiefs start on their idle instead
 * (gallery_entry_spartan, her ask 2026-10-27). build_gallery.py gives the Halo CE Chief the gameplay graph, the Halo 2 Chief his play body on that graph, the
 * female marines and Spartans on that graph too, the pilot's own graph (the cutscene clips of the pilot's tag: idle, aye_aye_sir, heads_up, hell_if_I_know). */
static inline const char *gallery_entry_clip(unsigned index) {
    static const struct { const char *tag, *clip; } want[] = {
        { "characters\\pilot\\pilot", "idle" },
        { "outpost\\bodies\\marine_f_3", "stand rifle move-front" }, { "outpost\\bodies\\marine_f_4", "stand rifle move-front" },
        { "outpost\\bodies\\marine_f_5", "stand rifle move-front" },
    };
    if (index >= GALLERY_ENTRIES) return NULL;
    for (size_t i = 0; i < sizeof(want) / sizeof(want[0]); i++) if (!strcmp(gallery_catalog[index].tag, want[i].tag)) return want[i].clip;
    return NULL;
}

/* A Spartan or Chief entry (her ask 2026-10-27: "every Spartan / Chief entry opens in its IDLE default pose"): the Halo CE Chief, the Halo 2 Chief, the OUTPOST
 * Spartan bodies (spartan_*, mark_vi_*), anything with "chief" or "spartan" in its tag. It starts on its stand idle, looped: GALLERY_SPARTAN_IDLE_ARMED when the
 * entry holds a weapon (gallery_entry_held: the Chief's assault rifle), else GALLERY_SPARTAN_IDLE_UNARMED; the other one when its graph lacks it, then the
 * default rule (level.c gallery_load_entry). */
#define GALLERY_SPARTAN_IDLE_ARMED "stand rifle idle"
#define GALLERY_SPARTAN_IDLE_UNARMED "stand unarmed idle"
static inline int gallery_entry_spartan(unsigned index) {
    if (index >= GALLERY_ENTRIES) return 0;
    const char *t = gallery_catalog[index].tag;
    return !strcmp(t, "characters\\cyborg\\cyborg") || strstr(t, "chief") || strstr(t, "spartan") || strstr(t, "mark_vi");
}

/* The clips an entry's ANIMATION list leaves out (the n-th label as the panel shows it, NULL after the last): Cortana's run and two turn clips (her asks 2026-10-25: the run, move-front, is the
 * flopping clip; she keeps her idle alone, which is also her start clip by gallery_default_clip). */
static inline const char *gallery_entry_hidden_clip(unsigned index, unsigned n) {
    static const char *const cortana[] = { "STAND UNARMED MOVE-FRONT", "STAND UNARMED TURN-LEFT", "STAND UNARMED TURN-RIGHT" };
    if (index >= GALLERY_ENTRIES || strcmp(gallery_catalog[index].tag, "characters\\cortana\\cortana")) return NULL;
    return n < sizeof(cortana) / sizeof(cortana[0]) ? cortana[n] : NULL;
}
/* Trimmed clip lists (her asks 2026-10-27: "get rid of all the animations for Chief and them... just idle, run, sidestep for now. The rest are ridiculous.", then the
 * same for every character: clips that go into the ground (prone, death, knocked down) or climb in and out of things look bad in the viewer). Every character entry
 * (a "characters\" tag or an OUTPOST body; not vehicles, weapons, props) lists, in its ANIMATION row and the generic montages, only its stand idles, run (move-front,
 * move-back) and sidestep (move-left, move-right): the label starts "STAND " (or is the pilot's plain "IDLE") and ends in one of those words. Names checked in every
 * character graph of the maps (e.g. "stand pistol move-left"); a graph with no run or sidestep keeps the idle and the movement it has. Cortana keeps her full list. */
static inline int gallery_entry_trimmed(unsigned index) {
    if (index >= GALLERY_ENTRIES) return 0;
    const char *t = gallery_catalog[index].tag;
    if (!strcmp(t, "characters\\cortana\\cortana")) return 0;
    return !strncmp(t, "characters\\", 11) || !strncmp(t, "outpost\\bodies\\", 15);
}
static inline int gallery_entry_clip_kept(unsigned index, const char *label) {
    static const char *const ends[] = { " IDLE", " MOVE-FRONT", " MOVE-BACK", " MOVE-LEFT", " MOVE-RIGHT" };
    if (!gallery_entry_trimmed(index)) return 1;
    if (!strcmp(label, "IDLE")) return 1;
    const size_t n = strlen(label);
    const char *t = gallery_catalog[index].tag;   /* the floaters (343 Guilty Spark, the Sentinel) have no STAND clips: their idles and hovers kept, else they sat in the bind pose, in the floor */
    const int floater = !strcmp(t, "characters\\monitor\\monitor") || !strcmp(t, "characters\\sentinel\\sentinel");
    if (!floater && strncmp(label, "STAND ", 6)) return 0;
    for (size_t k = 0; k < sizeof(ends) / sizeof(ends[0]); k++) {
        const size_t e = strlen(ends[k]);
        if (n >= e && !strcmp(label + n - e, ends[k])) return 1;
    }
    return 0;
}
/* The held weapon of an entry (her ask 2026-10-26: "Master Chief gets an assault rifle", "the Elite gets his energy sword"; no other entry holds one): the weapon's
 * tag, and the hand marker it sits at on the model (the class hand of objects.c:4126: the Chief's "right hand"; the Elite's sword "right hand elite", node 21,
 * docs/IMPOSTORS.md). NULL: none. The viewer loads the weapon (its gallery.pak row, else the map's models.pak) and draws it at that marker (level.c gallery_held_pass).
 * EVERY Elite entry holds the sword (her gallery boot 2026-10-26: "the energy sword never appears in the Elite Spec Ops hand": the table named the plain Elite's tag
 * only). Both Elite models carry "right hand elite" on node 21 (gallery.pak rows of catalog 12 and 13, read 2026-10-26); Minor / Major / Ultra are the plain Elite's
 * COLOUR variants, not entries. The flood COMBAT FORM, ELITE is no Elite unit (no sword in Halo) and holds nothing. */
typedef struct { const char *weapon, *marker; } gallery_held_t;
static inline const gallery_held_t *gallery_entry_held(unsigned index) {
    static const struct { const char *tag; gallery_held_t held; } table[] = {
        { "characters\\cyborg\\cyborg", { "weapons\\assault rifle\\assault rifle", "right hand" } },
        { "characters\\elite\\elite", { "weapons\\energy sword\\energy sword", "right hand elite" } },
        { "characters\\elite\\elite_special\\elite_special", { "weapons\\energy sword\\energy sword", "right hand elite" } },
    };
    if (index >= GALLERY_ENTRIES) return NULL;
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) if (!strcmp(gallery_catalog[index].tag, table[i].tag)) return &table[i].held;
    return NULL;
}
/* The catalog index of the entry with this tag, -1 none. */
static inline int gallery_index_of(const char *tag) {
    for (unsigned i = 0; i < GALLERY_ENTRIES; i++) if (!strcmp(gallery_catalog[i].tag, tag)) return (int)i;
    return -1;
}
/* The maps an entry's model and its held weapon share: maps, cut to the weapon's maps when the entry holds one (the Elite's maps 0x19f, the sword's 0x09c; Spec Ops 0x39c -> 0x09c). */
static inline uint16_t gallery_held_maps(unsigned index, uint16_t maps) {
    const gallery_held_t *h = gallery_entry_held(index);
    const int w = h ? gallery_index_of(h->weapon) : -1;
    return w >= 0 ? (uint16_t)(maps & gallery_catalog[w].maps) : maps;
}
static inline const char *gallery_entry_label(unsigned index, int revealed) { return gallery_entry_is_egg(index) && !revealed ? "" : gallery_catalog[index].label; }
#define GALLERY_TAB_MAX 24   /* the most entries one tab (or ENEMY sub-tab) has, with room */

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

/* ---- the camera (user 2026-10-22: "let user get up extreme close", "zoom into other parts too") ----
 * The eye orbits a PIVOT: look actions turn the view about it, move actions slide it in the view plane (clamped to the model's box plus a margin,
 * so the model never leaves the screen for good), FOCUS (a ray from the screen centre into the model) or RESET (the model's centre) glide it to a
 * new point in GALLERY_GLIDE seconds with the eye held still. Zoom dollies the eye toward the pivot at a speed proportional to the surface under
 * the reticle, stops GALLERY_SURFACE_MIN from it (never into the mesh), then keeps zooming by narrowing the field of view to GALLERY_FOV_NARROW;
 * zooming out widens it back first. Everything is in the model's frame: its bounding box centre is the origin. SH4ZAM for the vector math. */
#define GALLERY_ORBIT_RATE 2.2f      /* radians a second at full stick */
#define GALLERY_PITCH_MAX 1.45f      /* radians: never over the pole */
#define GALLERY_ZOOM_RATE 1.2f       /* per second: the dolly moves this fraction of the surface distance, the FOV narrows by this fraction */
#define GALLERY_SURFACE_MIN 0.015f   /* wu: the dolly stops this far from the surface under the reticle (about 5 cm) */
#define GALLERY_DIST_MIN 0.015f      /* wu: and never nearer the pivot than this */
#define GALLERY_DIST_FAR 6.0f        /* radii: farthest */
#define GALLERY_FOV_WIDE 1.2217305f  /* 70 degrees horizontal: the game's on-foot field (level.c BASE_HALF_FOV x 2) */
#define GALLERY_FOV_NARROW 0.0872665f   /* 5 degrees */
#define GALLERY_PAN_RATE 0.8f        /* the screen's half height a second at full stick */
#define GALLERY_PIVOT_MARGIN 0.1f    /* the pivot stays inside the model's box grown by this fraction of its radius */
#define GALLERY_GLIDE 0.25f          /* seconds: a focus or a reset */
#define GALLERY_NEAR_FRACTION 0.5f   /* the near plane: this fraction of the nearest surface ... */
#define GALLERY_NEAR_MIN 0.002f      /* ... never under 0.002 wu (about 6 mm): 1/w = 500, far inside the PVR's float depth */
#define GALLERY_NEAR_MAX 0.0625f     /* ... never over the game's near plane (level.c NEAR_Z_WORLD) */

typedef struct {
    float yaw, pitch;       /* the view direction (level.c set_camera's yaw / pitch) */
    float dist;             /* eye to the pivot, wu */
    float pivot[3];         /* the orbit point */
    float fov;              /* the horizontal field of view, radians */
    float radius;           /* the model's bounding radius about its centre */
    float lo[3], hi[3];     /* the model's box about its centre */
    float glide_from[3], glide_to[3], glide_t;   /* a pivot glide in progress while glide_t < GALLERY_GLIDE */
    float eye[3];           /* held still during a glide */
} gallery_cam_t;

static inline shz_vec3_t gallery_forward(const gallery_cam_t *c) {
    const shz_sincos_t y = shz_sincosf(c->yaw), p = shz_sincosf(c->pitch);
    return shz_vec3_init(p.cos * y.cos, p.cos * y.sin, p.sin);
}
static inline shz_vec3_t gallery_right(const gallery_cam_t *c) {
    const shz_sincos_t y = shz_sincosf(c->yaw);
    return shz_vec3_init(y.sin, -y.cos, 0.0f);
}
static inline shz_vec3_t gallery_up(const gallery_cam_t *c) {
    const shz_sincos_t y = shz_sincosf(c->yaw), p = shz_sincosf(c->pitch);
    return shz_vec3_init(-p.sin * y.cos, -p.sin * y.sin, p.cos);
}
/* The eye: pivot - forward x dist. */
static inline shz_vec3_t gallery_eye(const gallery_cam_t *c) {
    return shz_vec3_sub(shz_vec3_init(c->pivot[0], c->pivot[1], c->pivot[2]), shz_vec3_scale(gallery_forward(c), c->dist));
}
/* tan of the half fields of view: horizontal (x / z at the screen edge) and vertical (4:3). */
static inline float gallery_half_tan(const gallery_cam_t *c) { return shz_tanf(c->fov * 0.5f); }
static inline float gallery_half_tan_v(const gallery_cam_t *c) { return gallery_half_tan(c) * 0.75f; }

static inline float gallery_dist_max(const gallery_cam_t *c) { return c->radius * GALLERY_DIST_FAR > 1.0f ? c->radius * GALLERY_DIST_FAR : 1.0f; }

static inline void gallery_pivot_clamp(gallery_cam_t *c) {
    const float m = c->radius * GALLERY_PIVOT_MARGIN;
    for (int k = 0; k < 3; k++) c->pivot[k] = shz_clampf(c->pivot[k], c->lo[k] - m, c->hi[k] + m);
}

/* Aims the view from eye e at the pivot (dist, yaw, pitch from the two points). atan2_refined / asin_refined are within one fsca step (9.6e-5 rad)
 * on the SH-4, so the pivot is put back on the view line through e afterwards: the eye stays exactly where it was and the pivot moves by at most
 * that angle times dist (under 1 mm at 3 wu), which nothing on screen shows. */
static inline void gallery_look_from(gallery_cam_t *c, shz_vec3_t e) {
    const shz_vec3_t d = shz_vec3_sub(shz_vec3_init(c->pivot[0], c->pivot[1], c->pivot[2]), e);
    const float len = shz_vec3_magnitude(d);   /* zero-safe: shz_sqrtf inside (tests/test_zero_vector.py) */
    if (len < 1e-6f) return;
    c->dist = len;
    c->yaw = atan2_refined(d.y, d.x);
    c->pitch = shz_clampf(asin_refined(d.z * shz_invf(len)), -GALLERY_PITCH_MAX, GALLERY_PITCH_MAX);
    const shz_vec3_t p = shz_vec3_add(e, shz_vec3_scale(gallery_forward(c), len));
    c->pivot[0] = p.x; c->pivot[1] = p.y; c->pivot[2] = p.z;
}

/* The opening view: the pivot at the centre, from the model's front left, a little above, the whole model in the frame. lo / hi: its box
 * about its centre. */
static inline void gallery_cam_reset(gallery_cam_t *c, const float lo[3], const float hi[3]) {
    memset(c, 0, sizeof(*c));
    float r2 = 0.0f;
    for (int k = 0; k < 3; k++) { c->lo[k] = lo[k]; c->hi[k] = hi[k]; r2 += 0.25f * (hi[k] - lo[k]) * (hi[k] - lo[k]); }
    c->radius = shz_sqrtf(r2) > 0.01f ? shz_sqrtf(r2) : 0.01f;
    c->fov = GALLERY_FOV_WIDE;
    c->yaw = 3.14159265f + 0.6f;   /* looking back along -x at the model's front (+x) */
    c->pitch = -0.25f;
    c->dist = shz_clampf(c->radius * 1.15f / gallery_half_tan_v(c), GALLERY_DIST_MIN, gallery_dist_max(c));
    c->glide_t = GALLERY_GLIDE;
}

/* Starts a glide of the pivot to p, the eye held still (FOCUS: p on the view line, the direction does not change; RESET: the view turns to it). */
static inline void gallery_glide_to(gallery_cam_t *c, const float p[3]) {
    const shz_vec3_t e = gallery_eye(c);
    c->eye[0] = e.x; c->eye[1] = e.y; c->eye[2] = e.z;
    for (int k = 0; k < 3; k++) { c->glide_from[k] = c->pivot[k]; c->glide_to[k] = p[k]; }
    c->glide_t = 0.0f;
}

/* ---- ANALOGUE TRIGGERS (user 2026-10-22: "the triggers are analogue, let them do variable speed instead of on/off") ----
 * The zoom rate follows the pull: 0 under the dead zone (9% of the travel), then ((t - dz) / (255 - dz))^1.5, so a light touch zooms slowly and finely and a
 * full pull at the full rate. Monotone, 1 at 255. A pad that reports a trigger as a button (0 / 255) gets the on / off it always had. */
#define GALLERY_TRIGGER_DEAD 23   /* 9% of 255 */
static inline float gallery_trigger_curve(unsigned t) {
    if (t <= GALLERY_TRIGGER_DEAD) return 0.0f;
    if (t >= 255u) return 1.0f;
    const float x = (float)(t - GALLERY_TRIGGER_DEAD) / (float)(255 - GALLERY_TRIGGER_DEAD);
    return x * shz_sqrtf(x);
}
/* The zoom amount of one action: trig is the trigger the action is bound to (-1: none), held the action's digital state. A trigger past the pad bit's threshold
 * (64) is analogue; held from another source (a key) is a full pull. */
static inline float gallery_trigger_amount(int trig, int held) {
    const float analog = trig >= 0 ? gallery_trigger_curve((unsigned)trig) : 0.0f;
    if (held && !(trig > 64)) return 1.0f;
    return analog;
}

/* One frame. look_x / look_y: right / up, -1..1 (the caller applies INVERT LOOK Y); move_x / move_y: strafe right / forward, -1..1; zoom: +1 in,
 * -1 out, 0 none; surface: the distance along the view to the model under the reticle, < 0 when the ray misses. */
static inline void gallery_cam_step(gallery_cam_t *c, float look_x, float look_y, float move_x, float move_y, float zoom, float surface, float dt) {
    if (dt > 0.1f) dt = 0.1f;
    const float zk = shz_fabsf(zoom);   /* how hard the trigger is pulled, 0..1: the zoom rate scales with it */
    if (c->glide_t < GALLERY_GLIDE) {   /* a glide owns the camera: the eye stays, the pivot moves, the view follows it */
        c->glide_t += dt;
        const float e = shz_smoothstepf(c->glide_t / GALLERY_GLIDE, 0.0f, 1.0f);
        for (int k = 0; k < 3; k++) c->pivot[k] = shz_lerpf(c->glide_from[k], c->glide_to[k], e);
        gallery_look_from(c, shz_vec3_init(c->eye[0], c->eye[1], c->eye[2]));
        return;
    }
    const float zoom_scale = c->fov / GALLERY_FOV_WIDE;   /* a narrow view turns and pans slower, as a long lens does */
    c->yaw -= look_x * GALLERY_ORBIT_RATE * zoom_scale * dt;
    if (c->yaw > 6.2831853f) c->yaw -= 6.2831853f;
    else if (c->yaw < 0.0f) c->yaw += 6.2831853f;
    c->pitch = shz_clampf(c->pitch + look_y * GALLERY_ORBIT_RATE * zoom_scale * dt, -GALLERY_PITCH_MAX, GALLERY_PITCH_MAX);
    if (zoom > 0) {
        const float room = surface >= 0.0f ? surface - GALLERY_SURFACE_MIN : c->dist - GALLERY_DIST_MIN;   /* how far the eye may still go */
        const float want = GALLERY_ZOOM_RATE * zk * dt * (surface >= 0.0f ? surface : c->dist);
        const float step = shz_clampf(want, 0.0f, room > 0.0f ? room : 0.0f);
        if (step > 1e-5f && c->dist - step >= GALLERY_DIST_MIN) c->dist -= step;
        else c->fov = shz_clampf(c->fov * (1.0f - GALLERY_ZOOM_RATE * zk * dt), GALLERY_FOV_NARROW, GALLERY_FOV_WIDE);   /* at the surface: the lens */
    } else if (zoom < 0) {
        if (c->fov < GALLERY_FOV_WIDE) c->fov = shz_clampf(c->fov * (1.0f + GALLERY_ZOOM_RATE * zk * dt), GALLERY_FOV_NARROW, GALLERY_FOV_WIDE);
        else c->dist = shz_clampf(c->dist + GALLERY_ZOOM_RATE * zk * dt * (surface >= 0.0f && surface > 0.05f ? surface : c->dist > 0.05f ? c->dist : 0.05f),
                                  GALLERY_DIST_MIN, gallery_dist_max(c));
    }
    if (move_x != 0.0f || move_y != 0.0f) {   /* the pivot slides in the view plane: the screen's half height at the pivot is dist x tan(half v) */
        const float s = GALLERY_PAN_RATE * c->dist * gallery_half_tan_v(c) * dt;
        const shz_vec3_t d = shz_vec3_add(shz_vec3_scale(gallery_right(c), move_x * s), shz_vec3_scale(gallery_up(c), move_y * s));
        c->pivot[0] += d.x; c->pivot[1] += d.y; c->pivot[2] += d.z;
        gallery_pivot_clamp(c);
    }
}

/* The near plane for a frame: GALLERY_NEAR_FRACTION of the nearest surface (the nearest vertex or the surface under the reticle, whichever is
 * nearer, < 0 unknown), clamped to [GALLERY_NEAR_MIN, GALLERY_NEAR_MAX]. A triangle crossing it is clipped (level.c clip_emit), not dropped;
 * the fraction keeps a big triangle whose middle is nearer than its corners in front of it. */
static inline float gallery_near_plane(float nearest) {
    if (nearest < 0.0f) return GALLERY_NEAR_MAX;
    return shz_clampf(nearest * GALLERY_NEAR_FRACTION, GALLERY_NEAR_MIN, GALLERY_NEAR_MAX);
}

/* Moller-Trumbore: the distance t > 0 along d (unit) from o to triangle abc, both faces, or -1. */
static inline float gallery_ray_triangle(shz_vec3_t o, shz_vec3_t d, shz_vec3_t a, shz_vec3_t b, shz_vec3_t c) {
    const shz_vec3_t e1 = shz_vec3_sub(b, a), e2 = shz_vec3_sub(c, a);
    const shz_vec3_t p = shz_vec3_cross(d, e2);
    const float det = shz_vec3_dot(e1, p);
    if (det > -1e-12f && det < 1e-12f) return -1.0f;
    const float inv = 1.0f / det;
    const shz_vec3_t s = shz_vec3_sub(o, a);
    const float u = shz_vec3_dot(s, p) * inv;
    if (u < 0.0f || u > 1.0f) return -1.0f;
    const shz_vec3_t q = shz_vec3_cross(s, e1);
    const float v = shz_vec3_dot(d, q) * inv;
    if (v < 0.0f || u + v > 1.0f) return -1.0f;
    const float t = shz_vec3_dot(e2, q) * inv;
    return t > 1e-6f ? t : -1.0f;
}

/* The HUD toggle (user 2026-10-22: "VMU say push button to toggle hud"): the VMU's A or B, or the SWITCH WEAPON action, flips it. */
static inline int gallery_hud_toggle(int shown, unsigned vmu_pressed, int action_pressed) {
    return (vmu_pressed || action_pressed) ? !shown : shown;
}

/* ---- the texture rule (user 2026-10-22: "Dreamcast Magic should always choose highest texture available for all models") ----
 * For every bitmap a model's shader names (tag, data index 0) the gallery uses the LARGEST picture the pak holds of it: the baked entry, or its
 * hero512 twin (the same tag at data index GALLERY_ALT_DATA_INDEX = hero512.h HERO512_DATA_INDEX, the Chief's and Cortana's 512 px map). Largest = most
 * pixels (rectangles count by both sides); a tie goes to the entry with the longer mip chain, then to the first. The other derived entries of a tag
 * (ripple, self illumination, sheen: data indices 0x80..0xF0 other than the twin) are different pictures, not alternatives, and are never chosen here.
 * No cap, no per distance mip skipping and no load time trimming applies in the gallery (level.c gallery_on, trim_scene_textures keeps the model's maps). */
#define GALLERY_ALT_DATA_INDEX 0xB0
/* Cortana's ORIGINAL face (the viewer's FACE row, her ask 2026-10-27): gallery.pak carries her 512 px body map twice: GALLERY_ALT_DATA_INDEX the shipping
 * FEATHER look (face skin lifted to about 0.93 opacity, eyes / teeth 0.93), this index the old flat 0.55 look (the eyes and teeth bleeding through) for
 * comparison (build_gallery.py, the facevar bake; the index is the bake's). */
#define GALLERY_FACE_ORIGINAL_DATA_INDEX 0xB1

typedef struct { uint32_t tag; uint8_t data_index, mips; uint16_t side, height; } gallery_tex_t;   /* the fields of a pak entry the rule reads (height 0: square) */

static inline uint32_t gallery_tex_pixels(const gallery_tex_t *e) { return (uint32_t)e->side * (e->height ? e->height : e->side); }
/* 1 when a is a better pick than b. */
static inline int gallery_tex_better(const gallery_tex_t *a, const gallery_tex_t *b) {
    const uint32_t pa = gallery_tex_pixels(a), pb = gallery_tex_pixels(b);
    return pa != pb ? pa > pb : a->mips > b->mips;
}
/* An alternative of (tag, data_index): the same tag at the same index, or the hero512 twin of index 0. */
static inline int gallery_tex_candidate(const gallery_tex_t *e, uint32_t tag, int data_index) {
    return e->tag == tag && (e->data_index == data_index || (data_index == 0 && e->data_index == GALLERY_ALT_DATA_INDEX));
}
/* The index in e[0..n) of the best entry for (tag, data_index), -1 when there is none; *alternatives = how many candidates there were. */
static inline int gallery_best_texture(const gallery_tex_t *e, uint32_t n, uint32_t tag, int data_index, unsigned *alternatives) {
    int best = -1;
    unsigned count = 0;
    for (uint32_t i = 0; i < n; i++) {
        if (!gallery_tex_candidate(&e[i], tag, data_index)) continue;
        count++;
        if (best < 0 || gallery_tex_better(&e[i], &e[best])) best = (int)i;
    }
    if (alternatives) *alternatives = count;
    return best;
}

/* ---- TURN MODEL (user 2026-10-22: "no booby bounce": the chest spring answers the model's own motion, so a still pose never bounces) ----
 * With the animation chord held (L + R) the right stick yaws the model about its vertical axis and the left stick slides it on the ground. The turn is
 * free (it wraps); the slide stays within GALLERY_SLIDE_MAX of the model's radius and eases back to the centre once the stick is let go. */
#define GALLERY_TURN_RATE 2.5f      /* radians a second at full stick */
#define GALLERY_SLIDE_RATE 0.8f     /* radii a second at full stick */
#define GALLERY_SLIDE_MAX 0.6f      /* radii: the farthest from the centre */
#define GALLERY_SLIDE_RETURN 5.0f   /* per second: the ease back to the centre */

/* ---- FLOOR (user 2026-10-22: "a flat surface all characters can stand on that you can toggle off... white plain") ----
 * A plain matte light disc in the plane of the model's lowest point (the bottom of its bounding box), the colour of the viewer's light on a level
 * surface, fading to the backdrop's grey at its rim: ON by default; OFF the models float as before. It is the receiver the shadows fall on. Drawn
 * only while the eye is above it. Radius: GALLERY_FLOOR_RADII times the farthest the camera may go, so its edge is out of sight at any zoom. */
#define GALLERY_FLOOR_RADII 3.0f
#define GALLERY_FLOOR_INNER 0.45f   /* the full colour reaches this fraction of the radius, then it fades */
#define GALLERY_FLOOR_SEGMENTS 24
static inline float gallery_floor_radius(const gallery_cam_t *c) { return GALLERY_FLOOR_RADII * gallery_dist_max(c); }
/* The disc's grey on a level surface (the key + fill light's z terms with the gain, or the sun's); rim: the colour at the edge. */
static inline float gallery_floor_grey(int key_fill) { return key_fill ? 0.90f : 0.80f; }
#define GALLERY_FLOOR_RIM 0.42f   /* grey of the rim over SPACE / SKY; over a gradient the rim is its horizon colour (level.c gallery_floor_draw) */
/* The FLOOR row (user 2026-10-23: "make it match the colour of the skybox primary colour... let user pick pure white too... White or Matching"):
 * OFF, MATCHING (the default: a sky's outdoor fog colour from its sky tag, map.bin; a gradient's horizon colour) or WHITE (the plain light disc). */
enum { GALLERY_FLOOR_OFF, GALLERY_FLOOR_MATCHING, GALLERY_FLOOR_WHITE, GALLERY_FLOORS };
static const char *const gallery_floor_names[GALLERY_FLOORS] = { "OFF", "MATCHING", "WHITE" };
#define GALLERY_FLOOR_MATCH_MIN 0.35f   /* a dark sky colour (a10's space and d20 are black) is lifted to this brightest channel, hue kept, so the floor still shows */
static inline void gallery_floor_match(const float colour[3], float out[3]) {
    float m = colour[0] > colour[1] ? colour[0] : colour[1];
    if (colour[2] > m) m = colour[2];
    if (m < 0.02f) { out[0] = out[1] = out[2] = GALLERY_FLOOR_MATCH_MIN; return; }
    const float k = m < GALLERY_FLOOR_MATCH_MIN ? GALLERY_FLOOR_MATCH_MIN / m : 1.0f;
    for (int c = 0; c < 3; c++) out[c] = colour[c] * k > 1.0f ? 1.0f : colour[c] * k;
}

/* ---- SHADOW (the viewer's own OBJECT SHADOWS; the user 2026-10-22: "offer the various shadow options here, separate from settings. Default it to World Series Low") ----
 * The seven values the VIDEO menu offers (menu.c video_shadow_order). The viewer no longer has a SHADOW row (her ask 2026-10-26): it draws GALLERY_SHADOW_DEFAULT, FOGGY HILL (HIGH),
 * and the names stay for the serial log. They need the FLOOR (the receiver the shadows fall on;
 * the shadow code ray traces a BSP in the game, a plane here); with the floor off the shadow draws nothing (gallery_shadow_passes). The light is the KEY of LIGHTS: its direction leant to at most
 * 45 degrees from the vertical, as OpenCE's shadow vector is (object_lights.c:2392-2406). KEY + FILL and SUN alike: the shadow follows the key. */
#define GALLERY_SHADOWS VIDEO_SHADOW_MENU
#define GALLERY_SHADOW_DEFAULT 6   /* the position of ROCKFORT HIGH (FOGGY_HILL_HIGH) in video_shadow_order: the viewer's shadow, fixed (her ask 2026-10-26: no SHADOW row; was CALIBUR) */
static const char *const gallery_shadow_names[GALLERY_SHADOWS] = { "OFF", "CHAO", "FAIRY", "SHADOW MAP LOW", "SHADOW MAP HIGH", "ROCKFORT LOW", "ROCKFORT HIGH", "WORLD SERIES" };
/* What a value asks of the viewer: the passes level.c draws for it, a bit each. */
enum { GALLERY_SH_BLOB = 1, GALLERY_SH_FAIRY = 2, GALLERY_SH_SOFT = 4, GALLERY_SH_LIMBS = 8, GALLERY_SH_MESH = 16, GALLERY_SH_TINT = 32, GALLERY_SH_VOLUMES = 64, GALLERY_SH_VEHICLES = 128 };
static inline unsigned gallery_shadow_passes(int pos, int floor_on) {
    if (!floor_on || pos < 0 || pos >= GALLERY_SHADOWS) return 0;
    const unsigned v = video_shadow_order[pos];
    unsigned p = 0;
    if (video_shadow_cap[v]) p |= GALLERY_SH_BLOB;                 /* the round blobs under the casters (draw_shadows) */
    if (video_shadow_fairy[v]) p |= GALLERY_SH_FAIRY;              /* FAIRY: a cone under each foot */
    if (video_shadow_soft[v]) p |= GALLERY_SH_SOFT;                /* the soft limbs on the characters (head_ss) */
    if (video_shadow_volume[v]) p |= GALLERY_SH_VOLUMES;           /* the modifier volumes ... */
    if (video_shadow_volume[v] && !video_shadow_mesh[v]) p |= GALLERY_SH_LIMBS;   /* ... the limb prisms only for a value with no mesh (none is offered since 2026-10-23) */
    if (video_shadow_mesh[v]) p |= GALLERY_SH_MESH;                /* WORLD SERIES: the posed mesh as the volumes (no range in the viewer) */
    if (video_shadow_mesh[v] == 2) p |= GALLERY_SH_TINT;           /* WORLD SERIES (COLOUR): Brooks' two-volume tint */
    if (video_shadow_vehicles[v]) p |= GALLERY_SH_VEHICLES;        /* (HIGH) and (COLOUR): a vehicle model casts its own mesh as the volume too (no range in the viewer) */
    return p;
}
/* ---- BUMP (the Halo 2 Chief's and his SMG's normal maps, session 66's data: bump texels at data index 0xF4 under the base map's id, FMT_BUMP, twiddled, no mips) ----
 * The PVR's native bump (the BSP's detail layer, level.c bump_setup) takes ONE light direction in the polygon's own uv frame: K1 K2 K3 and the angle Q in the vertex
 * offset colour, constant over the polygon. A BSP chunk is one frame; a posed character is not, so the viewer draws his bump parts as single triangles, each with
 * the frame of its own three corners (world space, as the BSP's) and the viewer's KEY light, which stands still in the room while the model turns under it. The light
 * of bump_setup is the camera's; the key here is the viewer's lights (the user, 2026-10-22: "so the models with bump maps receive the light when turning them").
 * Same constants as bump_setup: a flat texel stays at unity (K1 + K2 = 255), 0.65 of the full slope. Returns 0 for a degenerate triangle (no uv area or no area). */
#define GALLERY_BUMP_STRENGTH 0.65f
static inline int gallery_bump_params(const float p0[3], const float p1[3], const float p2[3], const float uv0[2], const float uv1[2], const float uv2[2],
                                      const float light[3], uint32_t *out) {
    const shz_vec3_t a = shz_vec3_init(p0[0], p0[1], p0[2]);
    const shz_vec3_t e1 = shz_vec3_sub(shz_vec3_init(p1[0], p1[1], p1[2]), a), e2 = shz_vec3_sub(shz_vec3_init(p2[0], p2[1], p2[2]), a);
    const float u1 = uv1[0] - uv0[0], v1 = uv1[1] - uv0[1], u2 = uv2[0] - uv0[0], v2 = uv2[1] - uv0[1];
    const float det = u1 * v2 - u2 * v1;
    const shz_vec3_t n = shz_vec3_cross(e1, e2);
    if (shz_fabsf(det) < 1e-14f || shz_vec3_magnitude_sqr(n) < 1e-24f) return 0;
    const float inv = 1.0f / det;
    const shz_vec3_t normal = shz_vec3_normalize(n);
    const shz_vec3_t tangent = shz_vec3_normalize(shz_vec3_scale(shz_vec3_sub(shz_vec3_scale(e1, v2), shz_vec3_scale(e2, v1)), inv));
    const shz_vec3_t bitangent = shz_vec3_scale(shz_vec3_cross(normal, tangent), det < 0.0f ? -1.0f : 1.0f);
    const shz_vec3_t l = shz_vec3_init(light[0], light[1], light[2]);
    const float x = shz_vec3_dot(l, tangent), y = shz_vec3_dot(l, bitangent), z = shz_saturatef(shz_vec3_dot(l, normal));
    const float planar = shz_vec2_magnitude_sqr(shz_vec2_init(x, y));
    float q = planar > 1e-12f ? atan2_refined(y, x) : 0.0f;
    if (q < 0.0f) q += 6.28318530718f;
    const unsigned k2 = (unsigned)(GALLERY_BUMP_STRENGTH * 255.0f * z);
    const unsigned k3 = (unsigned)(GALLERY_BUMP_STRENGTH * 255.0f * shz_saturatef(shz_sqrtf(planar)));
    *out = ((255u - k2) << 24) | (k2 << 16) | (k3 << 8) | (unsigned)(q * (255.0f / 6.28318530718f));
    return 1;
}

/* ---- DETAIL (the Halo 2 Chief only: MORE > DETAIL, row flag ROW_DETAIL; user report 2026-10-23, "he runs at about 15 fps", "can a Medium Halo 2 model be used") ----
 * His entry holds two geometries on one skeleton (tools/assets/h2_chief.py MEDIUM_CHIEF: Halo 2's level 4, 2124 of 3042 triangles, with the SMG's level 2, 494 of 690)
 * and a DCMD tier table (model_tier.h); the viewer draws Fidelity for MEDIUM (the default) and Xtreme for HIGH. Every other model is drawn at Xtreme, as before. */
enum { GALLERY_DETAIL_MEDIUM, GALLERY_DETAIL_HIGH, GALLERY_DETAILS };
static const char *const gallery_detail_names[GALLERY_DETAILS] = { "MEDIUM", "HIGH" };
#define GALLERY_DETAIL_DEFAULT GALLERY_DETAIL_MEDIUM
static inline unsigned gallery_detail_tier(int detail) { return detail == GALLERY_DETAIL_MEDIUM ? MODEL_TIER_FIDELITY : MODEL_TIER_XTREME; }
static inline int gallery_detail_step(int detail) { return detail == GALLERY_DETAIL_MEDIUM ? GALLERY_DETAIL_HIGH : GALLERY_DETAIL_MEDIUM; }

/* ---- D-PAD TURN (user 2026-10-22: "rotate the character left and right with the D-Pad, add velocity the longer it's held to a point and snap them to fast
 * stop, this way Cortana's boobs will bounce hard"): D-Pad LEFT / RIGHT, with the panel not focused, yaws the placement. The speed climbs from 30 to 240
 * degrees a second over 1.2 s of holding; letting go (or reversing) stops it within 0.09 s, a snap, not an ease, so the chest spring gets a hard kick. It
 * adds to the sticks' turn (STICKS: MODEL) without sharing state. dir: -1 left, 0 none, 1 right. dt is the frame's (1/30 s locked). */
#define GALLERY_SPIN_MIN 0.5236f    /* rad/s: 30 degrees a second at the first instant of holding */
#define GALLERY_SPIN_MAX 4.1888f    /* rad/s: 240 degrees a second, the cap */
#define GALLERY_SPIN_RAMP 1.2f      /* s from MIN to MAX */
#define GALLERY_SPIN_SNAP 0.09f     /* s: the longest a stop takes (from MAX) */
typedef struct { float vel; float held; } gallery_spin_t;   /* vel: signed rad/s; held: s the current direction has been held */
/* The angle (radians) to add to the turn this frame. */
static inline float gallery_spin_step(gallery_spin_t *s, int dir, float dt) {
    const float brake = GALLERY_SPIN_MAX / GALLERY_SPIN_SNAP * dt;   /* rad/s taken off per frame while stopping */
    const int moving = s->vel > 0.0f ? 1 : s->vel < 0.0f ? -1 : 0;
    if (dir != 0 && (moving == 0 || moving == dir)) {   /* start / keep going */
        if (moving == 0) s->held = 0.0f;
        s->held += dt;
        const float k = s->held >= GALLERY_SPIN_RAMP ? 1.0f : s->held / GALLERY_SPIN_RAMP;
        s->vel = (float)dir * shz_lerpf(GALLERY_SPIN_MIN, GALLERY_SPIN_MAX, k);
    } else {   /* released, or reversed: snap to a stop first (a reversal then ramps from zero on the following frames) */
        if (shz_fabsf(s->vel) <= brake) s->vel = 0.0f;
        else s->vel -= (s->vel > 0.0f ? brake : -brake);
        s->held = 0.0f;
    }
    return s->vel * dt;
}
static inline void gallery_slide_limit(float slide[2], float radius, int held, float dt) {
    const float limit = GALLERY_SLIDE_MAX * radius, len = shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(slide[0], slide[1])));
    if (len > limit && len > 0.0f) { const float k = limit * shz_invf(len); slide[0] *= k; slide[1] *= k; }
    if (!held) {
        const float keep = 1.0f - GALLERY_SLIDE_RETURN * (dt < 0.1f ? dt : 0.1f);
        slide[0] *= keep > 0.0f ? keep : 0.0f;
        slide[1] *= keep > 0.0f ? keep : 0.0f;
        if (shz_fabsf(slide[0]) < 1e-5f) slide[0] = 0.0f;
        if (shz_fabsf(slide[1]) < 1e-5f) slide[1] = 0.0f;
    }
}

/* ---- the VMUs (user 2026-10-22: "VMU screen 1 should say Push Y to Toggle HUD and VMU 2 should show the Halo VMU screen") ----
 * LCDs in Maple order (vmu.c: the first VMU found is VMU 1): the first shows the text, every other the Halo screen the game shows. */
enum { GALLERY_VMU_TEXT, GALLERY_VMU_LOGO };
static inline int gallery_vmu_role(int index) { return index == 0 ? GALLERY_VMU_TEXT : GALLERY_VMU_LOGO; }

/* ---- the gallery video profile (user 2026-10-22: "Xtreme settings for everything... ultra max everything", "like the Shenmue Passport") ----
 * The gallery runs on its own copy of video_t: every quality knob of the VIDEO tabs at its top value, whatever the player chose; the player's
 * settings are never written. Kept from the player: WIDESCREEN, HUD MARGIN and FILTER, which describe the TV, not a quality. tests/test_gallery.py
 * fails when menu.h video_t gains a field this function does not name. Where a knob draws nothing in the gallery yet (no BSP: no light grid,
 * no lamps, no floor for a shadow), level_gallery says so in its serial row. */
static inline void gallery_video_profile(video_t *out, const video_t *player) {
    video_t v;
    memset(&v, 0, sizeof(v));
    v.widescreen = player ? player->widescreen : 0;                          /* DISPLAY: the player's TV */
    v.hud_margin = player ? player->hud_margin : HUD_MARGIN_DEFAULT;          /* DISPLAY: the player's TV */
    v.hud_size = player ? player->hud_size : 0;                               /* HUD SIZE: the player's eyes */
    v.crt_filter = player ? player->crt_filter : VIDEO_CRT_OFF;               /* DISPLAY: the player's TV (FILTER, #155; a picture look, no quality) */
    v.campaign_fov = 70; /* Campaign-only option: viewer keeps its own 70-degree lens. */
    v.res_index = VIDEO_RES_DEFAULT;                                          /* DISPLAY: 640x480 */
    v.anti_aliasing = VIDEO_AA_COUNT - 1;                                     /* EFFECTS: 2X */
    v.draw_distance = VIDEO_DRAW_COUNT - 1;                                   /* WORLD: 100% */
    v.detail_distance = VIDEO_DETAIL_DISTANCE_COUNT - 1;                      /* WORLD: 24 wu */
    v.bump_distance = 0;                                                       /* unused since F-BUMP-REMOVE (the saved byte; the viewer's bump pass is its own) */
    v.object_distance = VIDEO_OBJECT_DISTANCE_FAR;                            /* WORLD: FAR */
    v.far_props = 0;                                                          /* WORLD: OFF (the viewer loads no level props) */
    v.cutscene_detail = VIDEO_DETAIL_LEVELS - 1;
    v.object_detail = VIDEO_OBJECT_XTREME;                                    /* OBJECTS: XTREME (Halo's best LOD the paks hold) */
    v.object_lighting = VIDEO_LIGHTING_LIGHTS_FULL;                           /* OBJECTS: MAX (ROOM + ALL LAMPS) */
    v.object_shadows = VIDEO_SHADOW_FOGGY_HILL_HIGH;                        /* OBJECTS: FOGGY HILL (HIGH), the viewer's fixed shadow (GALLERY_SHADOW_DEFAULT) */
    v.shader_water = 0;
#if SHADERS_TEST
    v.shader_grass = 0;
    v.shader_snow = 0;
    v.shader_water_z = 0;
    v.shader_force_detail = v.shader_detail_fade = 0;
#endif
    v.texture_filter = VIDEO_TF_PLAIN;   /* the viewer sets its own bias per pass (gallery_mip_bias): no TEXTURE FILTER bias, no point sampling */
    v.armour_detail = 1;                                                      /* OBJECTS: ON */
    v.debug_ship_cards = v.debug_all_cards = v.debug_upfails = v.debug_serial = 0;           /* DEBUG (dev images): never in the ONI DATABASE */
    v.debug_bits = 0u;
    v.debug_ladder = 0;
    v.eye_adapt = 0;   /* #218: campaign play only; the viewer never darkens */
#if PVR_FX_SUBSET
    v.fx_normal = 0; v.fx_diffraction = 0;   /* EFFECTS (her spec 2026-11-20): the viewer has no torch-lit BSP and no GODRAYS of its own: NORMAL MAPS and DIFFRACTION OFF */
#endif
    v.age = player ? player->age : VIDEO_AGE_DEFAULT;                         /* OBJECTS: AGE (CHEST MOTION): the player's saved value; level_gallery scales the amplitude to 10 % (jig_set_viewer_scale) */
    v.frame_rate = VIDEO_FPS_CAP30;                                           /* DISPLAY: the viewer is locked to 30 whatever FRAME RATE says (level_gallery) */
    v.reflection_environment = video_wall_order[VIDEO_WALL_COUNT - 1];       /* REFLECTIONS: REAL MAP (the costliest, video_wall_order) */
    v.reflection_distance = VIDEO_REFLECTION_DISTANCE_COUNT - 1;              /* REFLECTIONS: 32 wu */
    v.reflection_vehicles = VIDEO_REFL_LEVELS - 1;                            /* REFLECTIONS: REAL, ALL */
    v.reflection_armour = VIDEO_REFL_LEVELS - 1;                              /* REFLECTIONS: CHARACTER SHINE FINEST */
    v.particles = VIDEO_PARTICLE_COUNT - 1;                                   /* EFFECTS: 256, ALL EMITTERS */
    v.vehicle_particles = VIDEO_VEHICLE_PARTICLE_COUNT - 1;                   /* EFFECTS: VEHICLE PARTICLES 100 % */
    v.flash_objects = 1;                                                      /* EFFECTS: ON */
    v.skull_all = 0;
    v.skull_party = 0;                                                        /* SKULLS: off, a skull is campaign gameplay (the viewer has no Grunt kill) */
    *out = v;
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

/* ---- backdrops (MORE > BACKDROP; the grenade buttons cycle it) ----
 * SPACE (a10's, where a10 is on the disc) and every other map's sky on the disc (user 2026-10-23: "load all main level backdrops and let user cycle
 * between them"), one per map in map order, the map's first sky model (a map without one, b40 c10 c20 c40, offers none); then plain vertical gradients (user 2026-10-22: "offer other
 * gradient backgrounds than grey... let the player take the nicest screenshots"): untextured, no VRAM, two quads behind the model. A gradient is three
 * colours, top, horizon and bottom, with the horizon at a fraction of the screen height; the floor's rim fades to the horizon colour. GREY is the viewer's
 * first ramp (its horizon is the average, at the middle: the plain linear ramp it always was). */
#define GALLERY_SKY_MAPS 10   /* MAP_COUNT (level.c asserts it): GALLERY_BACK_SKY + map is that map's sky */
/* GALLERY_BACK_H2: Halo 2's Old Mombasa sky (gallery_h2sky.bin, tools/assets/export_h2_sky.py from the user's own Halo 2 disc), offered once the Halo 2 Chief is found (MENU_UNLOCK_H2_CHIEF). */
enum { GALLERY_BACK_SPACE, GALLERY_BACK_SKY, GALLERY_BACK_H2 = GALLERY_BACK_SKY + GALLERY_SKY_MAPS, GALLERY_BACK_DARK_GREY, GALLERY_BACK_GREY, GALLERY_BACK_BRICK_RED, GALLERY_BACK_DEEP_BLUE, GALLERY_BACK_FOREST,
       GALLERY_BACK_COPPER, GALLERY_BACK_DUSK, GALLERY_BACK_TEAL, GALLERY_BACK_STUDIO, GALLERY_BACKS };
static const char *const gallery_back_names[GALLERY_BACKS] = { "PILLAR OF AUTUMN SPACE",
                                                                "PILLAR OF AUTUMN", "HALO", "TRUTH AND RECONCILIATION", "SILENT CARTOGRAPHER", "CONTROL ROOM",
                                                                "343 GUILTY SPARK", "THE LIBRARY", "TWO BETRAYALS", "KEYES", "THE MAW", "HALO 2: OLD MOMBASA", "DARK GREY", "GREY", "BRICK RED", "DEEP BLUE", "FOREST GREEN",
                                                                "WARM COPPER", "PURPLE DUSK", "STEEL TEAL", "WHITE STUDIO" };
typedef struct { uint32_t top, horizon, bottom; float horizon_at; } gallery_gradient_t;   /* 0xRRGGBB; horizon_at: fraction of the height from the top */
static const gallery_gradient_t gallery_gradients[GALLERY_BACKS] = {
    [GALLERY_BACK_DARK_GREY] = { 0x2b2e32, 0x15171a, 0x050506, 0.62f },
    [GALLERY_BACK_GREY]      = { 0x8a9096, 0x565b60, 0x23272b, 0.50f },
    [GALLERY_BACK_BRICK_RED] = { 0x2a0e0c, 0x8a3526, 0x160706, 0.64f },
    [GALLERY_BACK_DEEP_BLUE] = { 0x07132b, 0x1f4a8c, 0x030812, 0.64f },
    [GALLERY_BACK_FOREST]    = { 0x08170f, 0x2e6a42, 0x030a06, 0.64f },
    [GALLERY_BACK_COPPER]    = { 0x2b1b11, 0xb8763d, 0x100804, 0.64f },
    [GALLERY_BACK_DUSK]      = { 0x140a2c, 0x9e4f7a, 0x080413, 0.64f },
    [GALLERY_BACK_TEAL]      = { 0x0a1d23, 0x3b8590, 0x040c0f, 0.64f },
    [GALLERY_BACK_STUDIO]    = { 0xcfd2d5, 0xf3f4f5, 0xaeb2b6, 0.64f },
};
#define GALLERY_FIRST_GRADIENT GALLERY_BACK_DARK_GREY
static inline const gallery_gradient_t *gallery_back_gradient(int back) { return back >= GALLERY_FIRST_GRADIENT && back < GALLERY_BACKS ? &gallery_gradients[back] : NULL; }
/* The map whose sky backdrop `back` is, -1 for SPACE and the gradients. */
/* The default backdrop of an entry (her ask 2026-10-27): the gradient with the best contrast to its primary colour (build_gallery.py primary_colour, in its
 * gallery.pak row): score = |L - L'| + 2 x |chroma - chroma'| (L the Rec. 601 luma, chroma the colour less its luma, each gradient taken as the mean of its top,
 * horizon and bottom), the highest wins, the earlier gradient on a tie. So a blue Elite opens on a light or warm one, white weapons on a dark one.
 * Cortana always opens on DARK GREY (level.c, her ruling). The player can still step it. */
/* A white-ish gradient (mean Rec. 601 luma of its top, horizon and bottom above 0.75: WHITE STUDIO): never the default of any entry. */
static inline int gallery_back_whitish(int back) {
    const gallery_gradient_t *gr = gallery_back_gradient(back);
    if (!gr) return 0;
    const uint32_t c[3] = { gr->top, gr->horizon, gr->bottom };
    float sum = 0.0f;
    for (int i = 0; i < 3; i++) sum += 0.299f * (float)(c[i] >> 16 & 255u) + 0.587f * (float)(c[i] >> 8 & 255u) + 0.114f * (float)(c[i] & 255u);
    return sum * (1.0f / (3.0f * 255.0f)) > 0.75f;
}
/* The entries that open on DARK GREY whatever their colour (her ask 2026-10-27, like Cortana): the energy things must be seen: ELITE SPEC OPS, the ENERGY SWORD, the TORPEDO BRIDGE. */
static inline int gallery_entry_dark_back(unsigned index) {
    static const char *const tags[] = { "characters\\elite\\elite_special\\elite_special", "weapons\\energy sword\\energy sword", "levels\\a30\\devices\\torpedo_bridge\\torpedo_bridge" };
    if (index >= GALLERY_ENTRIES) return 0;
    for (size_t i = 0; i < sizeof(tags) / sizeof(tags[0]); i++) if (!strcmp(gallery_catalog[index].tag, tags[i])) return 1;
    return 0;
}
static inline int gallery_contrast_back(const uint8_t rgb[3]) {
    const float r = rgb[0] * (1.0f / 255.0f), g = rgb[1] * (1.0f / 255.0f), b = rgb[2] * (1.0f / 255.0f);
    const float l = 0.299f * r + 0.587f * g + 0.114f * b;
    int best = GALLERY_BACK_DARK_GREY;
    float best_score = -1.0f;
    for (int k = GALLERY_FIRST_GRADIENT; k < GALLERY_BACKS; k++) {
        if (gallery_back_whitish(k)) continue;   /* her ask 2026-10-27: never a white backdrop by default (she can still step to it) */
        const gallery_gradient_t *gr = &gallery_gradients[k];
        float c[3];
        for (int i = 0; i < 3; i++) {
            const int sh = 16 - 8 * i;
            c[i] = (float)(((gr->top >> sh) & 255u) + ((gr->horizon >> sh) & 255u) + ((gr->bottom >> sh) & 255u)) * (1.0f / 765.0f);
        }
        const float lb = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
        const float dr = (r - l) - (c[0] - lb), dg = (g - l) - (c[1] - lb), db = (b - l) - (c[2] - lb);
        const float score = shz_fabsf(l - lb) + 2.0f * shz_sqrtf(shz_mag_sqr3f(dr, dg, db));
        if (score > best_score) { best_score = score; best = k; }
    }
    return best;
}
static inline int gallery_back_sky_map(int back) { return back >= GALLERY_BACK_SKY && back < GALLERY_BACK_SKY + GALLERY_SKY_MAPS ? back - GALLERY_BACK_SKY : -1; }
/* The next usable backdrop from cur in direction dir (+1 / -1); usable: bit per GALLERY_BACK_*. Every gradient is always usable (SPACE and SKY depend on the map). */
static inline int gallery_back_step(int cur, int dir, unsigned usable) {
    for (int b = GALLERY_FIRST_GRADIENT; b < GALLERY_BACKS; b++) usable |= 1u << b;
    for (int k = 1; k <= GALLERY_BACKS; k++) {
        const int b = ((cur + dir * k) % GALLERY_BACKS + GALLERY_BACKS) % GALLERY_BACKS;
        if (usable >> b & 1u) return b;
    }
    return GALLERY_BACK_GREY;
}
/* The colour of the gradient at fraction f of the height from the top (0..1): top to horizon to bottom, linear in each half, 0xRRGGBB. */
static inline uint32_t gallery_gradient_at(const gallery_gradient_t *g, float f) {
    const float h = g->horizon_at;
    const uint32_t from = f < h ? g->top : g->horizon, to = f < h ? g->horizon : g->bottom;
    const float t = f < h ? f / h : (f - h) / (1.0f - h);
    uint32_t out = 0;
    for (int sh = 16; sh >= 0; sh -= 8) {
        const float a = (float)((from >> sh) & 255u), b = (float)((to >> sh) & 255u);
        out |= (uint32_t)(shz_lerpf(a, b, shz_saturatef(t)) + 0.5f) << sh;
    }
    return out;
}

#endif

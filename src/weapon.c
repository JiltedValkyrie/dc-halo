#include <malloc.h>
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "collision.h"
#include "weapon.h"
#include "fp_weapon.h"   /* FP_STATE_* for weapon_fp_sound_slot */
#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

_Static_assert(sizeof(wpn_def_t) == 208, "weapons.bin weapon record");
_Static_assert(sizeof(wpn_trigger_def_t) == 192, "weapons.bin trigger record");
_Static_assert(sizeof(wpn_effect_t) == 32, "weapons.bin firing effect");
_Static_assert(sizeof(wpn_shock_t) == 12, "weapons.bin shock wave row (SHOCK)");
_Static_assert(sizeof(wpn_card_t) == 12, "weapons.bin card row (CARD)");
_Static_assert(sizeof(wpn_grenade_def_t) == 76, "weapons.bin grenade record");
_Static_assert(sizeof(wpn_variant_t) == 144, "weapons.bin variant record");
_Static_assert(sizeof(wpn_item_t) == 16, "weapons.bin item record");
_Static_assert(sizeof(wpn_projectile_def_t) == 200, "weapons.bin projectile record");
_Static_assert(sizeof(wpn_response_t) == 60, "weapons.bin material response record");
_Static_assert(sizeof(wpn_difficulty_t) == 320, "weapons.bin difficulty record");
_Static_assert(sizeof(wpn_ai_fire_t) == 224, "weapons.bin AI fire record (v13; 192 bytes before: the grenade floats sit before the four byte tail)");
#define WPN_AI_RECORD_V12 192
_Static_assert(sizeof(wpn_damage_def_t) == 164, "weapons.bin damage record (v12; 144 bytes before: the first 144 are the same)");
#define WPN_DAMAGE_RECORD_V11 144
_Static_assert(sizeof(wpn_mount_t) == 228, "weapons.bin v6 mount record");
_Static_assert(sizeof(wpn_melee_t) == 40, "weapons.bin melee record");
_Static_assert(sizeof(wpn_projectile_damage_t) == 4, "weapons.bin projectile damage record");
_Static_assert(sizeof(wpn_body_material_t) == 24, "weapons.bin body material");
_Static_assert(sizeof(wpn_body_band_t) == 8, "weapons.bin body band");
_Static_assert(sizeof(wpn_body_t) == 512, "weapons.bin body record");
_Static_assert(offsetof(wpn_ai_fire_t, body_vitality) == 12 && offsetof(wpn_ai_fire_t, defense) == 220, "AI fire floats run from body_vitality to the last grenade field");
_Static_assert(sizeof(wpn_ai_fire_t) == 224 && sizeof(wpn_defense_t) == 76, "weapons.bin AI fire and v7 defense rows");
_Static_assert(sizeof(wpn_appear_t) == 16 && sizeof(wpn_tint_t) == 72, "weapons.bin v8 appearance and tint rows");
_Static_assert(sizeof(wpn_ccpick_t) == 8 && sizeof(wpn_palette_t) == 8, "weapons.bin v9 pick and palette rows");
_Static_assert(sizeof(wpn_spatter_row_t) == 12, "weapons.bin v11 spatter row");
/* The blood column of each material response (weapon.h WPN_SPATTER_COLUMNS): the body materials, in the order of export_weapons.py
 * SPATTER_COLUMN_MATERIALS: 11 0, 12 1, 14 2, 15 3, 16 4, 19 5, 20 6, 21 7, 22 8, 24 9, 25 10, 26 11, 30 12. Pinned equal to the exporter's
 * table by tests/test_weapons.py. */
static const uint8_t spatter_columns[WPN_MATERIALS] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
    0, 1, 0xFF, 2, 3, 4, 0xFF, 0xFF, 5, 6, 7, 8, 0xFF, 9, 10, 11, 0xFF, 0xFF, 0xFF, 12, 0xFF, 0xFF,
};
_Static_assert(sizeof(spatter_columns) == 33, "one blood column per material response");

#define TICK (1.0f / 30.0f)
#if WPN_PC_KINDS
#define MAX_TRIGGERS 52      /* + PC flamethrower & fuel rod triggers */
#else
#define MAX_TRIGGERS 48      /* the 9 player triggers plus the triggers of every other weapon an actor carries, plus the vehicle weapons' (v6) */
#endif
#define MAX_GRENADES 4
#if WPN_H2_FULL && !(defined(DCE_MP_FF) && DCE_MP_FF)
#define MAX_VARIANTS 8       /* a match: every arena's weapons.bin has 1 actor variant (13 hosts baked); 452 B a row across the five variant arrays */
#else
#define MAX_VARIANTS 64      /* the campaign (c40: 40); the match ELF's FIREFIGHT test loads the c40 copy */
#endif
#if WPN_PC_KINDS
#define MAX_ITEMS 72
#else
#define MAX_ITEMS 64
#endif
#define MAX_CARRIED 2        /* units.c MAXIMUM_WEAPONS_PER_UNIT */
#if WPN_PC_KINDS
#define MAX_PROJECTILES 36   /* + PC flamethrower flame & fuel rod */
#elif WPN_H2_FULL
#define MAX_PROJECTILES 32   /* the multiplayer ELF: the Halo 2 guns that copy a Halo CE gun's projectile add records (#530: bloodgulch 26) */
#else
#define MAX_PROJECTILES 24   /* distinct projectile tags per map (the largest, c40: 19 with the vehicle weapons; F-DECAL-SIZES 2026-11-07: 32 -> 24 pays for the response rows) */
#endif
#if WPN_PC_KINDS
#define MAX_RESPONSES 124
#else
#define MAX_RESPONSES 116    /* distinct material responses per map (the largest, c40: 110 with the decal responses, F-DECAL-SIZES 2026-11-07) */
#endif
#if WPN_PC_KINDS
#define MAX_DAMAGES 64
#define MAX_BODIES 12
#elif WPN_H2_FULL
#define MAX_DAMAGES 52       /* the multiplayer ELF: Containment's own table is the Blood Gulch host's 47 + the Banshee's bolt and fuel rod explosion (F-MMP-BANSHEE) */
#define MAX_BODIES 12        /* the multiplayer ELF: every MP host has 2 (all 13 checked 2026-12-11), the host test's a30 file 10; 4 x 512 B less pays the 4 damage rows (F-MMP-BANSHEE) */
#else
#define MAX_DAMAGES 48       /* distinct damage effects (jpt!) the projectiles and the melee use per map (the largest, c40: 32) */
#define MAX_BODIES 16        /* distinct unit collision bodies per map, the player's included (the largest, c10 / c40: 13) */
#endif
#define WEAPONS_BIN_V10 10       /* still read: no spatter (the accessors return NULL) */
#define WEAPONS_BIN_V12 12       /* still read: the AI fire record without the grenade floats */
#define WEAPONS_BIN_V11 11       /* still read: the damage record without the stun / camo / acceleration floats */
#define WEAPONS_BIN_V13 13       /* still read: no perception rows (wpn_percep_at answers NULL) */
#define WEAPONS_BIN_V14 14       /* still read: the perception rows without the grenade dive chance (52 B, WPN_PERCEP_V14)  */
#define WPN_PERCEP_V14 52
#define WEAPONS_BIN_V15 15       /* still read: no decal sizes (the bytes were pad, zero) */
#define WEAPONS_BIN_V16 16       /* still read, LOUDLY: no tracer cadence byte (#172): bullet tracers OFF and one WEAPONS line at load (rebake weapons) */
#define WEAPONS_BIN_V17 17       /* still read: no shock wave rows (wpn_projectile_shock: NULL) */
#define WEAPONS_BIN_V18 18       /* still read: no card rows (wpn_trigger_flash: NULL) */
#define WEAPONS_BIN_V19 19       /* still read: no detonation effect rows (WPN_NONE) */
#define WEAPONS_BIN_V20 20       /* the sounds block ends with one effect tag per projectile */
#define WEAPONS_BIN_VERSION 20   /* the sounds block ends with the effect tags (v20),
                                    before them the card rows (v19);
                                    10 and up still load, an older file is refused; each version's
                                    change: export_weapons.py VERSION */
#define MAX_SPATTER WPN_MAX_SPATTER   /* distinct spatter rows per map (weapon.h; tools/assets/export_weapons.py MAX_SPATTER) */
#define MAX_DEFENSES WPN_MAX_DEFENSES
#define MAX_TINTS WPN_MAX_TINTS
#define MAX_PALETTE WPN_MAX_PALETTE
#define AI_FLOATS 52         /* wpn_ai_fire_t: body_vitality .. encounter_grenade_timeout */

typedef struct {
    char magic[4];
    uint16_t version, weapon_count, trigger_count, grenade_count, variant_count, item_count;
    uint32_t weapon_off, trigger_off, grenade_off, variant_off, item_off;
    uint16_t projectile_count, response_count;
    uint32_t projectile_off, response_off;
    /* version 4 */
    uint32_t difficulty_off, aifire_off, damage_off, projdmg_off, body_off;
    uint16_t damage_count, body_count, player_body, pad;
    uint32_t melee_off;   /* version 5: WPN_TYPES wpn_melee_t, then u32[WPN_MAT_COUNT] melee hit sounds */
    /* version 6 */
    uint16_t vehicle_weapon_count, mount_count;   /* weapon_count == WPN_TYPES + vehicle_weapon_count */
    uint32_t vfire_off, mount_off, sound_off;      /* vfire: wpn_ai_fire_t per vehicle weapon; sounds: u32 per trigger, then u32 per projectile */
    uint16_t vehicle_collision, pad2;              /* matg falling damage `vehicle collision damage`: damage block index (WPN_NO_BODY none) */
    float vehicle_collision_damage[3];             /* its jpt! damage lower bound, lo, hi */
    /* version 7 */
    uint32_t defense_off;                          /* wpn_defense_t rows, after the sounds block */
    uint16_t defense_count, pad3;
    /* version 8 */
    uint32_t appear_off, tint_off;                 /* wpn_appear_t per variant (parallel to the variants), then wpn_tint_t rows */
    uint16_t tint_count, pad4;
    /* version 9 */
    uint32_t pick_off, palette_off;                /* wpn_ccpick_t per variant (parallel to the variants), then wpn_palette_t rows */
    uint16_t palette_count, pad5;
    /* version 11 */
    uint32_t spatter_link_off, spatter_off;        /* u8[2] per projectile x body column (default, potential), then wpn_spatter_row_t rows */
    uint16_t spatter_count, pad6;
    /* version 14 */
    uint32_t percep_off;                           /* wpn_percep_t per variant (parallel to the variants), after the spatter rows */
    uint32_t h2_off;                               /* multiplayer ELF: wpn_h2_t per Halo 2 kind, after the perception rows; 0 in a campaign file (the two shorts were pad) */
} header_t;
_Static_assert(sizeof(header_t) == 164, "weapons.bin header");
_Static_assert(offsetof(header_t, spatter_link_off) == 144, "weapons.bin v10 header is the first 144 bytes");
_Static_assert(offsetof(header_t, percep_off) == 156, "weapons.bin v11 to v13 header is the first 156 bytes");
_Static_assert(sizeof(wpn_percep_t) == 60, "weapons.bin v15 perception row");
_Static_assert(offsetof(wpn_percep_t, grenade_dive) == WPN_PERCEP_V14, "a v14 row is the v15 row without its last two floats");

/* The loaded table (copied: the file buffer is not kept). */
static struct {
    wpn_def_t weapons[WPN_TYPES + WPN_MAX_VEHICLE_WEAPONS];   /* v6: the vehicle weapons after the eight kinds */
    wpn_trigger_def_t triggers[MAX_TRIGGERS];
    wpn_grenade_def_t grenades[MAX_GRENADES];
    wpn_variant_t variants[MAX_VARIANTS];
    wpn_item_t items[MAX_ITEMS];
    wpn_projectile_def_t projectiles[MAX_PROJECTILES];
    wpn_response_t responses[MAX_RESPONSES];
    wpn_difficulty_t difficulty;
    wpn_ai_fire_t ai_fire[MAX_VARIANTS];             /* parallel to variants */
    wpn_damage_def_t damages[MAX_DAMAGES];
    wpn_projectile_damage_t projectile_damage[MAX_PROJECTILES];   /* parallel to projectiles */
    wpn_body_t bodies[MAX_BODIES];
    wpn_melee_t melee[WPN_TYPES];
    uint32_t melee_sounds[WPN_MAT_COUNT];
    wpn_ai_fire_t vfire[WPN_MAX_VEHICLE_WEAPONS];    /* v6, parallel to weapons[WPN_TYPES..] */
    wpn_mount_t mounts[WPN_MAX_MOUNTS];              /* v6, sorted by vehi tag */
    uint32_t trigger_sounds[MAX_TRIGGERS], super_sounds[MAX_PROJECTILES];   /* v6 sounds block */
    wpn_shock_t shocks[MAX_PROJECTILES];             /* v18, the end of the sounds block */
    uint8_t shocks_loaded;                           /* the file has the shock rows */
    uint8_t cards_loaded;                            /* v19: the file has the card rows */
    wpn_card_t trigger_cards[MAX_TRIGGERS];          /* v19, after the shock rows */
    wpn_card_t projectile_cards[MAX_PROJECTILES][WPN_CARD_KINDS];
    uint32_t effect_tags[MAX_PROJECTILES];           /* v20, after the card rows */
    uint8_t effect_tags_loaded;                      /* the file has the detonation effect rows */
    wpn_defense_t defenses[MAX_DEFENSES];            /* v7 */
    unsigned defense_count;
    wpn_appear_t appear[MAX_VARIANTS];               /* v8, parallel to variants */
    wpn_tint_t tints[MAX_TINTS];                     /* v8 */
    unsigned tint_count;
    wpn_ccpick_t picks[MAX_VARIANTS];                /* v9, parallel to variants */
    wpn_palette_t palette[MAX_PALETTE];              /* v9 */
    unsigned palette_count;
    wpn_percep_t percep[MAX_VARIANTS];               /* v14, parallel to variants */
    unsigned percep_count;                           /* 0 for a v13 file */
    unsigned version;                                /* the loaded file's version (the PERCEPTION serial row) */
    wpn_spatter_row_t spatter[MAX_SPATTER];          /* v11: 12 B a row */
    uint8_t spatter_link[MAX_PROJECTILES * WPN_SPATTER_COLUMNS][2];   /* v11: per projectile x body column, default and potential (WPN_NO_SPATTER none) */
    unsigned spatter_count;
    unsigned vehicle_weapon_count, mount_count;
    unsigned vehicle_collision;                      /* v6: damage index of the run-over jpt!, WPN_NO_BODY none */
    float vehicle_collision_damage[3];
    unsigned trigger_count, grenade_count, variant_count, item_count, projectile_count, response_count, damage_count, body_count;
    unsigned player_body;
#if WPN_H2_KINDS
    wpn_h2_t h2[WPN_H2_KINDS];                       /* the Halo 2 kinds' rows (the trailer) */
#if WPN_H2_FULL
    wpn_h2_vitals_t h2_vitals;                       /* the arena's player values (the trailer's row after the kinds) */
    wpn_h2_blasts_t h2_blasts;                       /* the arena's grenade blasts (the trailer's row after the vitals) */
    uint32_t *h2_scope;                              /* the zoom pictures, heap (NULL: none) */
    uint32_t h2_scope_bytes;
    uint32_t h2_cam[WPN_H2_CAM_BYTES / 4];           /* #582 the camera section as the file has it (h2_cam_bytes 0: none) */
    uint32_t h2_cam_bytes;
#endif
    wpn_h2_lunge_t h2_lunge;                         /* #583 the lunge row of the one kind that lunges (the energy sword) */
    uint8_t h2_lunge_kind;                           /* its index past WPN_CE_TYPES; 0xFF: none (no section, or no kind lunges) */
#if WPN_H2_FULL
    uint32_t h2_rmb[WPN_H2_RUMBLE_BYTES / 4];   /* the rumble section as the file has it */
    uint32_t h2_rmb_bytes;                      /* 0: none */
#endif
#endif
    int loaded;
    int tracers;   /* #172: 1 when the file carries the tracer cadence byte (v17); a stale v16 file reads 0 there = a tracer every round, so the tracers stay off */
} table;

/* a10 pistol and assault rifle as weapons.bin has them (weapons\pistol\pistol, weapons\assault rifle\assault rifle). */
static wpn_def_t builtin[2];
static wpn_trigger_def_t builtin_triggers[2];
static wpn_def_t empty_def;
static wpn_melee_t builtin_melee[2], empty_melee;

static void builtin_init(void) {
    static int done;
    if (done) return;
    done = 1;
    for (int k = 0; k < 2; k++) {
        wpn_def_t *d = &builtin[k];
        wpn_trigger_def_t *t = &builtin_triggers[k];
        dce_memset(d, 0, sizeof(*d)); dce_memset(t, 0, sizeof(*t));
        d->trigger_count = 1; d->first_trigger = (uint8_t)k; d->magazine_count = 1;
        d->pickup_sound = d->ready_effect = d->overheated_effect = d->melee_damage = d->zoom_in_sound = d->zoom_out_sound = WPN_NONE;
        for (int s = 0; s < WFP_COUNT; s++) d->fp_sound[s] = WPN_NONE;
        t->magazine = 0; t->rounds_per_shot = 1; t->projectiles_per_shot = 1; t->effect_count = 1; t->hitscan = 1;
        t->projectile_def = WPN_NO_PROJECTILE;   /* hitscan with the trigger's flat damage until a weapons.bin loads */
        t->gravity_scale = 1.0f; t->maximum_range = 40.0f;
        for (int e = 0; e < 2; e++) {
            wpn_effect_t *x = &t->effects[e];
            x->fire_effect = x->misfire_effect = x->empty_effect = WPN_NONE;
            x->fire_sound = x->misfire_sound = x->empty_sound = x->firing_damage = WPN_NONE;
        }
    }
    wpn_def_t *p = &builtin[WPN_PISTOL];
    p->tag = 2136; dce_memcpy(p->label, "hp", 2); p->model_tag = 29;
    p->rounds_total_initial = 60; p->rounds_total_maximum = 120; p->rounds_loaded_maximum = 12; p->rounds_reloaded = 12;
    p->recoil_ticks = 5; p->ready_time = 0.0f;
    p->fp_model = 2144; p->fp_anims = 2147; p->hud_interface = 2152; p->ammo_equipment = 2127; p->ammo_rounds = 120;
    p->pickup_message = 20;
    p->fp_ticks[WFP_RELOAD_EMPTY] = 67; p->fp_ticks[WFP_RELOAD_FULL] = 65; p->fp_ticks[WFP_READY] = 35;
    p->fp_sound[WFP_RELOAD_EMPTY] = p->fp_sound[WFP_RELOAD_FULL] = 2151; p->fp_sound[WFP_READY] = 2150;
    wpn_trigger_def_t *pt = &builtin_triggers[WPN_PISTOL];
    pt->rof_initial = pt->rof_final = 3.5f; pt->rof_accel = pt->rof_decel = 1.0f;
    pt->error_lo = pt->error_inner = 0.0034907f; pt->error_hi = 0.0069813f;
    pt->damage = 2160; pt->velocity_initial = pt->velocity_final = 10.0f;
    pt->damage_min = pt->damage_lo = pt->damage_hi = 25.0f;
    pt->effects[0].fire_effect = 2189; pt->effects[0].fire_sound = 2190; pt->effects[0].empty_effect = 2198; pt->effects[0].empty_sound = 2199;
    wpn_def_t *r = &builtin[WPN_RIFLE];
    r->tag = 1164; dce_memcpy(r->label, "ar", 2); r->model_tag = 1165;
    r->rounds_total_initial = 240; r->rounds_total_maximum = 600; r->rounds_loaded_maximum = 60; r->rounds_reloaded = 60;
    r->ready_time = 1.3f;
    r->fp_model = 1206; r->fp_anims = 1208; r->hud_interface = 1212; r->ammo_equipment = 1223; r->ammo_rounds = 240;
    r->pickup_message = 4;
    r->fp_ticks[WFP_RELOAD_EMPTY] = r->fp_ticks[WFP_RELOAD_FULL] = 87; r->fp_ticks[WFP_READY] = 29;
    r->fp_sound[WFP_RELOAD_EMPTY] = r->fp_sound[WFP_RELOAD_FULL] = 1209; r->fp_sound[WFP_READY] = 1211;
    wpn_trigger_def_t *rt = &builtin_triggers[WPN_RIFLE];
    rt->rof_initial = rt->rof_final = 15.0f; rt->rof_accel = 0.0333333f; rt->rof_decel = 0.3333333f;
    rt->error_lo = 0.0349066f; rt->error_hi = 0.1134464f;
    rt->damage = 1235; rt->velocity_initial = rt->velocity_final = 10.8f;
    rt->damage_min = rt->damage_lo = rt->damage_hi = 10.0f;
    rt->effects[0].fire_effect = 1363; rt->effects[0].fire_sound = 1366; rt->effects[0].empty_effect = 1381; rt->effects[0].empty_sound = 1382;
    /* the pistol's and the rifle's melee as weapons.bin has them (a10): jpt 40 / 50-60, the animation's frames and key frame */
    for (int k = 0; k < 2; k++) {
        wpn_melee_t *m = &builtin_melee[k];
        m->damage_min = 40.0f; m->damage_lo = 50.0f; m->damage_hi = 60.0f; m->damage = m->response = WPN_NO_DAMAGE;
    }
    builtin_melee[WPN_PISTOL].damage_sound = 2142; builtin_melee[WPN_PISTOL].anim_sound = 2148;
    builtin_melee[WPN_PISTOL].fp_ticks = 45; builtin_melee[WPN_PISTOL].key_frame = 4;
    builtin_melee[WPN_RIFLE].damage_sound = 1202; builtin_melee[WPN_RIFLE].anim_sound = 1210;
    builtin_melee[WPN_RIFLE].fp_ticks = 37; builtin_melee[WPN_RIFLE].key_frame = 3;
    empty_melee.damage_sound = empty_melee.anim_sound = WPN_NONE; empty_melee.damage = empty_melee.response = WPN_NO_DAMAGE;
    dce_memset(&empty_def, 0, sizeof(empty_def));
    empty_def.tag = empty_def.fp_model = empty_def.fp_anims = empty_def.hud_interface = empty_def.model_tag = WPN_NONE;
    empty_def.ammo_equipment = WPN_NONE;
    for (int s = 0; s < WFP_COUNT; s++) empty_def.fp_sound[s] = WPN_NONE;
}

/* A float that is neither NaN nor an infinity, tested on the bits (a -ffinite-math-only build folds isfinite away). */
/* A perception row (weapons.bin v14) the sensing may use: every float finite and not negative (tested on the bits: a -ffinite-math-only build folds isfinite away). The angle ORDER (central <= max <=
 * peripheral) is not checked: perception_vision_distances guards an empty or inverted span, and the wounded marine's tag has a degree value in its central angle (kept as the tag has it). */
static int percep_float_ok(float v) { uint32_t b; dce_memcpy(&b, &v, 4); return (b & 0x7f800000u) != 0x7f800000u && v >= 0.0f; }
static int percep_row_valid(const wpn_percep_t *p) {
    return percep_float_ok(p->max_vision) && percep_float_ok(p->central_angle) && percep_float_ok(p->max_angle) && percep_float_ok(p->peripheral_angle) && percep_float_ok(p->peripheral_distance) &&
           percep_float_ok(p->hearing_distance) && percep_float_ok(p->notice_projectile) && percep_float_ok(p->notice_vehicle) && percep_float_ok(p->time_combat) && percep_float_ok(p->time_guard) &&
           percep_float_ok(p->time_non_combat) && percep_float_ok(p->modified_vision) && percep_float_ok(p->grenade_dive) && percep_float_ok(p->dive_distance);
}
/* One AI fire record of a file of `stride` bytes: a v12 record (192) lacks the eight grenade floats, which sit before the four byte tail (defense .. berserk_range_hi): the head and the tail are copied, the grenade floats stay 0. */
static void ai_fire_read(wpn_ai_fire_t *out, const uint8_t *src, uint32_t stride) {
    dce_memset(out, 0, sizeof(*out));
    if (stride >= sizeof(*out)) { dce_memcpy(out, src, sizeof(*out)); return; }
    dce_memcpy(out, src, stride - 4u);
    dce_memcpy(&out->defense, src + stride - 4u, 4u);
}
static int finite_bits(const void *p, unsigned count) {
    for (unsigned i = 0; i < count; i++) {
        uint32_t bits;
        dce_memcpy(&bits, (const uint8_t *)p + 4u * i, 4);
        if ((bits & 0x7F800000u) == 0x7F800000u) return 0;
    }
    return 1;
}

/* Every block, index and float is checked; a version 3 to 9 file is refused (the way campaign_load refuses an old DCAM): the previous table
 * stays. Version 10 is read without the spatter blocks (version 11 reads them): the v10 header is the first 144 bytes of the v11 one. */
#if WPN_H2_KINDS
#define CAM_HEAD 16u   /* the trailer sections' own headers: the loader steps over them */
#define RMB_HEAD 16u
#endif
#if WPN_H2_FULL
static void blast_forget(void);

/* The zoom pictures' section (weapon.h, tools/assets/h2_scopes.py) */
#define SCOPE_HEAD 12u                              /* magic, size, u16 kinds, u16 pad */
#define SCOPE_KINDS_AT 8u
#define SCOPE_LIST_HEAD 4u                          /* u16 layers, u16 pad */
#define SCOPE_STRIPS_HEAD 4u                        /* u16 strips, u16 pad */
#define SCOPE_OFFSET_BYTES 4u
#define SCOPE_VERTEX_BYTES 4u                       /* i16 x, y */
#define SCOPE_RECT_BYTES 8u                         /* i16 x0, y0, x1, y1 */
#define SCOPE_ZOOM_BITS 3u                          /* bit 0 the first zoom level, bit 1 second */
#define SCOPE_STRIP_MIN 3u                          /* a triangle strip's fewest vertices */
#define SCOPE_MASK_MIN (-WPN_SCOPE_MASK_UNIT / 8)   /* a little past the screen's edge */
#define SCOPE_MASK_MAX (WPN_SCOPE_MASK_UNIT / 2)    /* the top left quarter */
#define SCOPE_PIECE_X (320 * WPN_SCOPE_PIECE_UNIT)  /* half the 640 x 480 screen */
#define SCOPE_PIECE_Y (240 * WPN_SCOPE_PIECE_UNIT)
#define SCOPE_ALIGN 32u

static uint32_t scope_u32(const uint8_t *s, uint32_t at) {
    uint32_t v;
    dce_memcpy(&v, s + at, sizeof(v));
    return v;
}

static unsigned scope_u16(const uint8_t *s, uint32_t at) {
    uint16_t v;
    dce_memcpy(&v, s + at, sizeof(v));
    return v;
}

/* a mask layer's strips: lengths of 3 or more adding up to count, each vertex in the top left
 * quarter (a little past the screen's edge is allowed: the bake's outlines close just outside) */
static int scope_mask_ok(const uint8_t *s, uint32_t bytes, uint32_t q, unsigned count) {
    if (q > bytes - SCOPE_STRIPS_HEAD)
        return 0;
    const unsigned strips = scope_u16(s, q);
    const uint32_t lens = q + SCOPE_STRIPS_HEAD;
    const uint32_t verts = lens + ((2u * strips + 3u) & ~3u);   /* the lengths, padded to 4 B */
    if (!strips || verts > bytes || SCOPE_VERTEX_BYTES * count > bytes - verts)
        return 0;
    uint32_t sum = 0;
    for (unsigned j = 0; j < strips; j++) {
        const unsigned len = scope_u16(s, lens + 2u * j);
        if (len < SCOPE_STRIP_MIN)
            return 0;
        sum += len;
    }
    if (sum != count)
        return 0;
    for (unsigned j = 0; j < count; j++) {
        int16_t xy[2];
        dce_memcpy(xy, s + verts + SCOPE_VERTEX_BYTES * j, sizeof(xy));
        if (xy[0] < SCOPE_MASK_MIN || xy[1] < SCOPE_MASK_MIN)
            return 0;
        if (xy[0] > SCOPE_MASK_MAX || xy[1] > SCOPE_MASK_MAX)
            return 0;
    }
    return 1;
}

/* a piece layer's rectangles: not empty, inside the screen */
static int scope_piece_ok(const uint8_t *s, uint32_t bytes, uint32_t q, unsigned count) {
    if (SCOPE_RECT_BYTES * count > bytes - q)
        return 0;
    for (unsigned j = 0; j < count; j++) {
        int16_t r[4];
        dce_memcpy(r, s + q + SCOPE_RECT_BYTES * j, sizeof(r));
        if (r[0] >= r[2] || r[1] >= r[3])
            return 0;
        if (r[0] < -SCOPE_PIECE_X || r[2] > SCOPE_PIECE_X)
            return 0;
        if (r[1] < -SCOPE_PIECE_Y || r[3] > SCOPE_PIECE_Y)
            return 0;
    }
    return 1;
}

static int scope_layer_ok(const uint8_t *s, uint32_t bytes, uint32_t at) {
    if (at % 4 || at < SCOPE_HEAD || at > bytes - sizeof(wpn_scope_layer_t))
        return 0;
    wpn_scope_layer_t L;
    dce_memcpy(&L, s + at, sizeof(L));
    const uint32_t q = at + (uint32_t)sizeof(L);
    if (L.zoom == 0 || L.zoom > SCOPE_ZOOM_BITS || !L.count)
        return 0;
    if (L.kind == WPN_SCOPE_MASK)
        return scope_mask_ok(s, bytes, q, L.count);
    if (L.kind == WPN_SCOPE_PIECE)
        return scope_piece_ok(s, bytes, q, L.count);
    return 0;
}

/* the whole section: every offset 4 B aligned and inside, every count and coordinate in range */
static int scope_check(const uint8_t *s, uint32_t bytes) {
    const unsigned kinds = scope_u16(s, SCOPE_KINDS_AT);
    if (kinds != WPN_H2_KINDS || SCOPE_HEAD + SCOPE_OFFSET_BYTES * kinds > bytes)
        return 0;
    for (unsigned k = 0; k < kinds; k++) {
        const uint32_t lo = scope_u32(s, SCOPE_HEAD + SCOPE_OFFSET_BYTES * k);
        if (!lo)
            continue;
        if (lo % 4 || lo > bytes - SCOPE_LIST_HEAD)
            return 0;
        const unsigned n = scope_u16(s, lo);
        if (SCOPE_OFFSET_BYTES * n > bytes - lo - SCOPE_LIST_HEAD)
            return 0;
        for (unsigned i = 0; i < n; i++) {
            const uint32_t at = scope_u32(s, lo + SCOPE_LIST_HEAD + SCOPE_OFFSET_BYTES * i);
            if (!scope_layer_ok(s, bytes, at))
                return 0;
        }
    }
    return 1;
}

static void scope_forget(void) {
    free(table.h2_scope);
    table.h2_scope = NULL;
    table.h2_scope_bytes = 0;
}

static unsigned scope_guns(void) {
    unsigned guns = 0;
    for (unsigned k = WPN_CE_TYPES; k < WPN_BASE_TYPES; k++)
        guns += weapon_h2_scope_layers(k) != 0;
    return guns;
}

/* The section on the heap at its own size, 32 B aligned, until the next load or the reset.
 * One that does not check out is freed: no Halo 2 scope, the Halo CE ones. */
static void scope_load(const uint8_t *s, uint32_t bytes) {
    scope_forget();
    if (!bytes) {
        printf("SCOPES: weapons.bin has no zoom pictures (baked before them): Halo CE scopes\n");
        return;
    }
    if (bytes > WPN_H2_SCOPE_BYTES) {
        printf("SCOPES: section of %u B over the %u B room: no Halo 2 scope\n",
               (unsigned)bytes, (unsigned)WPN_H2_SCOPE_BYTES);
        return;
    }
    table.h2_scope = memalign(SCOPE_ALIGN, bytes);
    if (!table.h2_scope) {
        printf("SCOPES: no RAM for the %u B section: no Halo 2 scope\n", (unsigned)bytes);
        return;
    }
    dce_memcpy(table.h2_scope, s, bytes);   /* the file buffer may not be 4 B aligned */
    if (!scope_check((const uint8_t *)table.h2_scope, bytes)) {
        printf("SCOPES: section does not check out: no Halo 2 scope\n");
        scope_forget();
        return;
    }
    table.h2_scope_bytes = bytes;
    printf("SCOPES: %u Halo 2 zoom pictures, %u B\n", scope_guns(), (unsigned)bytes);
}

/* #582: the camera section (weapon.h wpn_h2_cam_t), checked whole: the tables inside, every row finite, not negative, a curve rf_curve knows (0 to 5), every
 * index a row or none; its projectiles inside the file's. */
#define CAM_FLAGS_AT 14u
#define CAM_HOLDER_BYTES 2u      /* per kind: melee row, overheat row */
#define CAM_GRENADE_BYTES 4u     /* frag, frag stuck, plasma, plasma stuck */
#define CAM_EXTRA_BYTES (CAM_HOLDER_BYTES * WPN_H2_KINDS + CAM_GRENADE_BYTES)
static uint16_t cam_flags_of(const uint8_t *s) {   /* u16 little endian, read by bytes */
    return (uint16_t)(s[CAM_FLAGS_AT] | (s[CAM_FLAGS_AT + 1u] << 8));
}
static uint32_t cam_extra_bytes(uint16_t flags) {
    if (flags & WPN_H2_CAM_EXTRA)
        return CAM_EXTRA_BYTES;
    return 0;
}
static int cam_check(const uint8_t *s, uint32_t bytes, unsigned projectiles) {
    uint16_t rows, first, count;
    dce_memcpy(&rows, s + 8, 2); dce_memcpy(&first, s + 10, 2); dce_memcpy(&count, s + 12, 2);
    const uint16_t flags = cam_flags_of(s);
    const uint32_t fire = CAM_HEAD + (uint32_t)sizeof(wpn_h2_cam_t) * rows;
    const uint32_t hit = fire + 4u * WPN_H2_KINDS + cam_extra_bytes(flags);
    const uint32_t end = hit + (uint32_t)WPN_DAMAGE_SLOTS * count;
    if (flags & ~WPN_H2_CAM_EXTRA) return 0;
    if (((end + 3u) & ~3u) != bytes || (unsigned)first + count > projectiles || rows >= 0xFF) return 0;
    for (unsigned i = 0; i < rows; i++) {
        wpn_h2_cam_t r;
        dce_memcpy(&r, s + CAM_HEAD + sizeof(r) * i, sizeof(r));
        if (!finite_bits(&r, 9) || r.fade > 5 || r.falloff > 5) return 0;
        if (r.impulse_seconds < 0.0f || r.impulse_rotation < 0.0f || r.pushback < 0.0f || r.jitter_lo < 0.0f || r.jitter_hi < r.jitter_lo ||
            r.shake_seconds < 0.0f || r.shake_translation < 0.0f || r.shake_rotation < 0.0f || r.radius < 0.0f) return 0;
    }
    for (uint32_t at = fire; at < end; at++)
        if (s[at] != 0xFF && s[at] >= rows) return 0;
    return 1;
}
static void cam_load(const uint8_t *s, uint32_t bytes, unsigned projectiles) {
    table.h2_cam_bytes = 0;
    if (!bytes) { printf("H2 CAMERA: weapons.bin has no camera section (baked before it): Halo CE stand-in kick\n"); return; }
    if (bytes > sizeof(table.h2_cam)) { printf("H2 CAMERA: section of %u B over the %u B room: no Halo 2 camera\n", (unsigned)bytes, (unsigned)sizeof(table.h2_cam)); return; }
    dce_memcpy(table.h2_cam, s,
        bytes);   /* checked in place: the file buffer may not be 4 B aligned */
    if (!cam_check((const uint8_t *)table.h2_cam, bytes, projectiles)) { printf("H2 CAMERA: section does not check out: no Halo 2 camera\n"); return; }
    table.h2_cam_bytes = bytes;
    uint16_t rows;
    dce_memcpy(&rows, (const uint8_t *)table.h2_cam + 8, 2);
    printf("H2 CAMERA: %u effects, %u B\n", (unsigned)rows, (unsigned)bytes);
}
#endif
/* #583: the lunge section (weapon.h wpn_h2_lunge_t), checked whole: one row per kind, every value finite and not negative, the angles under pi. */
#define LUNGE_HEAD 8u
static void lunge_load(const uint8_t *s, uint32_t bytes) {
    table.h2_lunge_kind = 0xFFu;
    if (!bytes) { printf("H2 LUNGE: weapons.bin has no lunge section (baked before it): the sword swings, no lunge\n"); return; }
    if (bytes != LUNGE_HEAD + sizeof(wpn_h2_lunge_t) * WPN_H2_KINDS) { printf("H2 LUNGE: section of %u B, not %u: no lunge\n", (unsigned)bytes, (unsigned)(LUNGE_HEAD + sizeof(wpn_h2_lunge_t) * WPN_H2_KINDS)); return; }
    unsigned n = 0, kind = 0xFFu;
    for (unsigned k = 0; k < WPN_H2_KINDS; k++) {
        wpn_h2_lunge_t r;
        dce_memcpy(&r, s + LUNGE_HEAD + sizeof(r) * k, sizeof(r));   /* the file buffer may not be 4 B aligned */
        if (!finite_bits(&r, 8) || r.autoaim_angle < 0.0f || r.autoaim_range < 0.0f || r.magnetism_angle < 0.0f || r.magnetism_range < 0.0f || r.length < 0.0f ||
            r.dash_min < 0.0f || r.dash_lo < 0.0f || r.dash_hi < 0.0f || r.autoaim_angle >= 3.14159265f || r.magnetism_angle >= 3.14159265f) {
            printf("H2 LUNGE: section does not check out: no lunge\n"); return;
        }
        if (r.dash_hi > 0.0f && r.autoaim_range > 0.0f && r.autoaim_angle > 0.0f && n++ == 0) { table.h2_lunge = r; kind = k; }
    }
    if (n > 1) printf("H2 LUNGE: %u kinds lunge, the first only (kind %u)\n", n, kind);
    table.h2_lunge_kind = (uint8_t)kind;
    printf("H2 LUNGE: kind %d lunges, %u B\n", kind == 0xFFu ? -1 : (int)kind, (unsigned)bytes);
}
#if WPN_H2_FULL
/* The rumble section (weapon.h wpn_h2_rumble_t), checked whole: the tables inside, every
 * row a model and curves rumble.c knows and a finite reach, every index a row or none. */
#define RMB_ROWS_AT 8u
#define RMB_FIRST_AT 10u
#define RMB_COUNT_AT 12u
#define RMB_FIRE_KIND_BYTES 4u      /* two triggers x two firing effects */
#define RMB_FIRE_TRIGGER_BYTES 2u
#define RMB_ROWS_MAX 0xFFu
#define RMB_CURVE_MAX 5u
#define RMB_FIRE_BYTES (RMB_FIRE_KIND_BYTES * WPN_H2_KINDS)
static uint16_t rumble_u16(const uint32_t *section, uint32_t at) {
    uint16_t v;
    shz_memcpy2(&v, (const uint8_t *)section + at, 2);   /* at is even: 2 B aligned */
    return v;
}
static int rumble_row_ok(const wpn_h2_rumble_t *r) {
    if (r->model >= WPN_RUMBLE_MODELS) return 0;
    if (r->curve0 > RMB_CURVE_MAX || r->curve1 > RMB_CURVE_MAX) return 0;
    if (!finite_bits(&r->reach, 1)) return 0;
    return r->reach >= 0.0f;
}
static int rumble_check(const uint32_t *s, uint32_t bytes, unsigned projectiles) {
    const unsigned rows = rumble_u16(s, RMB_ROWS_AT);
    const unsigned first = rumble_u16(s, RMB_FIRST_AT);
    const unsigned count = rumble_u16(s, RMB_COUNT_AT);
    const uint32_t fire = RMB_HEAD + (uint32_t)sizeof(wpn_h2_rumble_t) * rows;
    const uint32_t end = fire + RMB_FIRE_BYTES + (uint32_t)WPN_DAMAGE_SLOTS * count;
    if (bytes < RMB_HEAD || bytes % 4u || ((end + 3u) & ~3u) != bytes) return 0;
    if (rows >= RMB_ROWS_MAX || first + count > projectiles) return 0;
    const wpn_h2_rumble_t *row = (const wpn_h2_rumble_t *)((const uint8_t *)s + RMB_HEAD);
    for (unsigned i = 0; i < rows; i++)
        if (!rumble_row_ok(&row[i])) return 0;
    const uint8_t *index = (const uint8_t *)s;
    for (uint32_t at = fire; at < end; at++)
        if (index[at] != WPN_H2_RUMBLE_NONE && index[at] >= rows) return 0;
    return 1;
}
static void rumble_load(const uint8_t *s, uint32_t bytes, unsigned projectiles) {
    table.h2_rmb_bytes = 0;
    if (!bytes) {
        printf("H2 RUMBLE: weapons.bin has no rumble section: Halo CE rumble\n");
        return;
    }
    if (bytes > sizeof(table.h2_rmb)) {
        printf("H2 RUMBLE: section of %u B over the %u B room: Halo CE rumble\n",
               (unsigned)bytes, (unsigned)sizeof(table.h2_rmb));
        return;
    }
    shz_memcpy(table.h2_rmb, s, bytes);   /* the file buffer may not be 4 B aligned */
    if (!rumble_check(table.h2_rmb, bytes, projectiles)) {
        printf("H2 RUMBLE: section does not check out: Halo CE rumble\n");
        return;
    }
    table.h2_rmb_bytes = bytes;
    printf("H2 RUMBLE: %u effects, %u B\n", rumble_u16(table.h2_rmb, RMB_ROWS_AT), (unsigned)bytes);
}
#endif
/* Byte offset of the detonation effect tags in the sound block (weapons.bin v20): after the
 * trigger and projectile sound words, the shock rows and the card rows. */
static uint32_t effect_tags_offset(const header_t *h) {
    const uint32_t sounds = (uint32_t)sizeof(uint32_t) * (h->trigger_count + h->projectile_count);
    const uint32_t shocks = (uint32_t)sizeof(wpn_shock_t) * h->projectile_count;
    const uint32_t trigger_cards = (uint32_t)sizeof(wpn_card_t) * h->trigger_count;
    const uint32_t projectile_cards =
        (uint32_t)sizeof(table.projectile_cards[0]) * h->projectile_count;
    return h->sound_off + sounds + shocks + trigger_cards + projectile_cards;
}

int weapon_defs_load(const void *data, uint32_t size) {
    header_t h;
    const uint32_t v10_size = offsetof(header_t, spatter_link_off);
    dce_memset(&h, 0, sizeof(h));
    if (!data || size < v10_size) return -1;
    dce_memcpy(&h, data, v10_size);
    const int known = h.version >= WEAPONS_BIN_V10 && h.version <= WEAPONS_BIN_VERSION;
    if (memcmp(h.magic, "DCWP", 4) || !known)
        return -1;
    const int spatter = h.version >= WEAPONS_BIN_V11;
    const int percep = h.version >= WEAPONS_BIN_V14;
    const int shocks = h.version >= WEAPONS_BIN_V18;
    const int cards = h.version >= WEAPONS_BIN_V19;
    const int has_effect_tags = h.version >= WEAPONS_BIN_V20;
    const uint32_t shock_words = shocks ? (uint32_t)(sizeof(wpn_shock_t) / 4u) : 0u;
    const uint32_t row_count =
        (uint32_t)h.trigger_count + (uint32_t)h.projectile_count * (uint32_t)WPN_CARD_KINDS;
    const uint32_t card_rows = cards ? row_count : 0u;
    const uint32_t card_words = card_rows * (uint32_t)(sizeof(wpn_card_t) / 4u);
    const uint32_t effect_words = has_effect_tags ? h.projectile_count : 0u;
    const uint32_t sound_words =
        h.trigger_count + h.projectile_count * (1u + shock_words) + card_words + effect_words;
    const uint32_t percep_stride = h.version >= WEAPONS_BIN_V15 ? (uint32_t)sizeof(wpn_percep_t) : WPN_PERCEP_V14;
    const uint32_t damage_stride = h.version >= WEAPONS_BIN_V12 ? (uint32_t)sizeof(wpn_damage_def_t) : WPN_DAMAGE_RECORD_V11;
    const uint32_t ai_stride = h.version >= WEAPONS_BIN_V13 ? (uint32_t)sizeof(wpn_ai_fire_t) : WPN_AI_RECORD_V12;
    const uint32_t hsize = percep ? (uint32_t)sizeof(h) : spatter ? (uint32_t)offsetof(header_t, percep_off) : v10_size;
    if (size < hsize) return -1;
    dce_memcpy(&h, data, hsize);
    if (h.vehicle_weapon_count > WPN_MAX_VEHICLE_WEAPONS ||
        h.weapon_count != WPN_BASE_TYPES + h.vehicle_weapon_count || h.mount_count > WPN_MAX_MOUNTS || h.trigger_count > MAX_TRIGGERS ||
        h.grenade_count > MAX_GRENADES || h.variant_count > MAX_VARIANTS || h.item_count > MAX_ITEMS ||
        h.projectile_count > MAX_PROJECTILES || h.response_count > MAX_RESPONSES || h.damage_count > MAX_DAMAGES ||
        h.body_count > MAX_BODIES || h.defense_count > MAX_DEFENSES || h.tint_count > MAX_TINTS || h.palette_count > MAX_PALETTE || (h.player_body != WPN_NO_BODY && h.player_body >= h.body_count) ||
        (h.vehicle_collision != WPN_NO_BODY && h.vehicle_collision >= h.damage_count) || !finite_bits(h.vehicle_collision_damage, 3)) return -1;
    struct { uint32_t off, count, size; } blocks[24] = {   /* v11: the spatter link and spatter blocks (21, 22) follow the palette */
        { h.weapon_off, h.weapon_count, sizeof(wpn_def_t) }, { h.trigger_off, h.trigger_count, sizeof(wpn_trigger_def_t) },
        { h.grenade_off, h.grenade_count, sizeof(wpn_grenade_def_t) }, { h.variant_off, h.variant_count, sizeof(wpn_variant_t) },
        { h.item_off, h.item_count, sizeof(wpn_item_t) }, { h.projectile_off, h.projectile_count, sizeof(wpn_projectile_def_t) },
        { h.response_off, h.response_count, sizeof(wpn_response_t) },
        { h.difficulty_off, 1, sizeof(wpn_difficulty_t) }, { h.aifire_off, h.variant_count, ai_stride },
        { h.damage_off, h.damage_count, damage_stride }, { h.projdmg_off, h.projectile_count, sizeof(wpn_projectile_damage_t) },
        { h.body_off, h.body_count, sizeof(wpn_body_t) },
        { h.melee_off, 1, sizeof(wpn_melee_t) * WPN_BASE_TYPES + sizeof(table.melee_sounds) },
        { h.vfire_off, h.vehicle_weapon_count, ai_stride }, { h.mount_off, h.mount_count, sizeof(wpn_mount_t) },
        { h.sound_off, sound_words, 4 }, { h.defense_off, h.defense_count, sizeof(wpn_defense_t) },
        { h.appear_off, h.variant_count, sizeof(wpn_appear_t) }, { h.tint_off, h.tint_count, sizeof(wpn_tint_t) },
        { h.pick_off, h.variant_count, sizeof(wpn_ccpick_t) }, { h.palette_off, h.palette_count, sizeof(wpn_palette_t) } };
    if (spatter) {
        blocks[21].off = h.spatter_link_off; blocks[21].count = (uint32_t)h.projectile_count * WPN_SPATTER_COLUMNS; blocks[21].size = 2;
        blocks[22].off = h.spatter_off; blocks[22].count = h.spatter_count; blocks[22].size = sizeof(wpn_spatter_row_t);
    }
    if (percep) { blocks[23].off = h.percep_off; blocks[23].count = h.variant_count; blocks[23].size = percep_stride; }
    const int block_count = percep ? 24 : spatter ? 23 : 21;
    uint32_t expected = hsize;
    for (int b = 0; b < block_count; b++) {   /* the blocks follow each other exactly */
        if (blocks[b].off != expected) return -1;
        expected += blocks[b].count * blocks[b].size;
    }
#if WPN_H2_KINDS
    if (!percep || h.h2_off != expected) return -1;   /* the multiplayer ELF's file carries the Halo 2 rows last */
    expected += (uint32_t)(sizeof(wpn_h2_t) * WPN_H2_KINDS + sizeof(wpn_h2_vitals_t) + sizeof(wpn_h2_blasts_t));
    /* the zoom pictures' section, its size in its own header (a file baked before it: none) */
    uint32_t scope_at = expected;
    uint32_t scope_bytes = 0;
    if (size != expected) {
        if (size < expected + 12 || memcmp((const uint8_t *)data + expected, "SCP1", 4)) return -1;
        dce_memcpy(&scope_bytes, (const uint8_t *)data + expected + 4, 4);
        if (scope_bytes < 12 || scope_bytes % 4 || scope_bytes > size - expected) return -1;
        expected += scope_bytes;
    }
    uint32_t cam_at = expected, cam_bytes = 0;   /* #582: the camera section after the zoom pictures, its size in its own header (a file baked before it: none) */
    if (size != expected) {
        if (size < expected + CAM_HEAD || memcmp((const uint8_t *)data + expected, "CAM1", 4)) return -1;
        dce_memcpy(&cam_bytes, (const uint8_t *)data + expected + 4, 4);
        if (cam_bytes < CAM_HEAD || cam_bytes % 4 || cam_bytes > size - expected) return -1;
        expected += cam_bytes;
    }
    uint32_t lunge_at = expected, lunge_bytes = 0;   /* #583: the lunge section after the camera, its size in its own header (a file baked before it: none) */
    if (size != expected) {
        if (size < expected + LUNGE_HEAD || memcmp((const uint8_t *)data + expected, "LNG1", 4)) return -1;
        dce_memcpy(&lunge_bytes, (const uint8_t *)data + expected + 4, 4);
        if (lunge_bytes < LUNGE_HEAD || lunge_bytes % 4 || lunge_bytes > size - expected) return -1;
        expected += lunge_bytes;
    }
    const uint32_t rumble_at = expected;   /* the rumble section after the lunge (optional) */
    uint32_t rumble_bytes = 0;
    if (size != expected) {
        const uint8_t *head = (const uint8_t *)data + expected;
        if (size < expected + RMB_HEAD || memcmp(head, "RMB1", 4)) return -1;
        shz_memcpy1(&rumble_bytes, head + 4, 4);
        if (rumble_bytes < RMB_HEAD || rumble_bytes % 4) return -1;
        if (rumble_bytes > size - expected) return -1;
        expected += rumble_bytes;
    }
#endif
    uint32_t pcw_at = expected, pcw_bytes = 0;   /* optional Halo PC exclusive weapons trailer (flamethrower, fuel rod gun) */
    if (size != expected && size >= expected + 8 && !memcmp((const uint8_t *)data + expected, "PCW1", 4)) {
        dce_memcpy(&pcw_bytes, (const uint8_t *)data + expected + 4, 4);
        if (pcw_bytes < 20u || pcw_bytes % 4u || pcw_bytes > size - expected) return -1;
        expected += pcw_bytes;
    }
    if (expected != size) return -1;
    const uint8_t *p = data;
    if (spatter) {   /* v11: a spatter row's counts are the exporter's caps and its marker a WPN_MARK_*; a link names a row or none */
        if (h.spatter_count > MAX_SPATTER) return -1;
        for (unsigned i = 0; i < h.spatter_count; i++) {
            wpn_spatter_row_t r;
            dce_memcpy(&r, p + h.spatter_off + i * sizeof(r), sizeof(r));
            if (r.burst_count > WPN_SPATTER_BURST_MAX || r.trail_count > WPN_SPATTER_TRAIL_MAX ||
                (r.decal_marker > WPN_MARK_REFLECTION && r.decal_marker != WPN_MARK_NONE)) return -1;
        }
        for (unsigned i = 0; i < blocks[21].count; i++) {
            uint8_t link[2];
            dce_memcpy(link, p + h.spatter_link_off + 2u * i, sizeof(link));
            for (unsigned k = 0; k < 2; k++)
                if (link[k] != WPN_NO_SPATTER && link[k] >= h.spatter_count) return -1;
        }
    }
    const wpn_def_t *weapons = (const void *)(p + h.weapon_off);
    for (unsigned k = 0; k < h.weapon_count; k++) {   /* every trigger index stays inside the trigger table (the vehicle weapons too) */
        wpn_def_t d;
        dce_memcpy(&d, &weapons[k], sizeof(d));
        if ((unsigned)d.first_trigger + d.trigger_count > h.trigger_count) return -1;
    }
    for (unsigned i = 0; i < h.trigger_count; i++) {   /* a projectile index names a projectile or none */
        wpn_trigger_def_t t;
        dce_memcpy(&t, p + h.trigger_off + i * sizeof(t), sizeof(t));
        if (t.projectile_def != WPN_NO_PROJECTILE && t.projectile_def >= h.projectile_count) return -1;
    }
    for (unsigned i = 0; i < h.grenade_count; i++) {
        wpn_grenade_def_t g;
        dce_memcpy(&g, p + h.grenade_off + i * sizeof(g), sizeof(g));
        if (g.projectile_def != WPN_NO_PROJECTILE && g.projectile_def >= h.projectile_count) return -1;
    }
    for (unsigned i = 0; i < h.projectile_count; i++) {   /* every material response index stays inside the response table */
        wpn_projectile_def_t d;
        dce_memcpy(&d, p + h.projectile_off + i * sizeof(d), sizeof(d));
        for (unsigned m = 0; m < WPN_MATERIALS; m++) if (d.response_index[m] >= h.response_count) return -1;
    }
    for (unsigned i = 0; i < h.variant_count; i++) {   /* sorted for the binary search, strings terminated */
        wpn_variant_t v;
        dce_memcpy(&v, p + h.variant_off + i * sizeof(v), sizeof(v));
        if (!memchr(v.weapon_label, 0, sizeof(v.weapon_label)) || !memchr(v.hand_marker, 0, sizeof(v.hand_marker)) || v.dialogue_count > 6 ||
            (v.ai_trigger != WPN_NO_TRIGGER && v.ai_trigger >= h.trigger_count))
            return -1;
        if (i) {
            uint32_t prev;
            dce_memcpy(&prev, p + h.variant_off + (i - 1) * sizeof(v), 4);
            if (prev >= v.variant_tag) return -1;
        }
    }
    for (unsigned i = 1; i < h.item_count; i++) {
        uint32_t prev, cur;
        dce_memcpy(&prev, p + h.item_off + (i - 1) * sizeof(wpn_item_t), 4);
        dce_memcpy(&cur, p + h.item_off + i * sizeof(wpn_item_t), 4);
        if (prev >= cur) return -1;
    }
    if (!finite_bits(p + h.difficulty_off, WPN_DIFF_ROWS * WPN_DIFFICULTIES)) return -1;
    for (unsigned i = 0; i < h.variant_count; i++) {   /* the AI fire rows: a body that exists, finite numbers */
        wpn_ai_fire_t a;
        ai_fire_read(&a, p + h.aifire_off + i * ai_stride, ai_stride);
        if ((a.body != WPN_NO_BODY && a.body >= h.body_count) || (a.defense != WPN_NO_DEFENSE && a.defense >= h.defense_count) ||
            !finite_bits((const uint8_t *)&a + offsetof(wpn_ai_fire_t, body_vitality), AI_FLOATS)) return -1;
    }
    for (unsigned i = 0; i < h.defense_count; i++) {   /* v7: finite numbers, sound fractions and times */
        wpn_defense_t d;
        dce_memcpy(&d, p + h.defense_off + i * sizeof(d), sizeof(d));
        if (!finite_bits(&d.threshold_attacking, 18) || d.min_crouch_time < 0.0f || d.min_stand_time < 0.0f || d.change_facing_stand_time < 0.0f ||
            d.stationary_facing_angle < 0.0f || d.stationary_facing_angle > 3.1416f || d.leader_kind > 32u || d.cower_time[0] < 0.0f ||
            d.cower_time[1] < d.cower_time[0] || d.cower_time[1] > 60.0f) return -1;   /* J2c: a leader kind, the panicked cower in ticks of a u16 */
    }
    for (unsigned i = 0; i < h.variant_count; i++) {   /* v8: a variant's tint rows lie inside the tint block */
        wpn_appear_t a;
        dce_memcpy(&a, p + h.appear_off + i * sizeof(a), sizeof(a));
        if (a.tint_first == WPN_NO_TINT ? a.tint_count != 0 : (unsigned)a.tint_first + a.tint_count > h.tint_count) return -1;
    }
    for (unsigned i = 0; i < h.tint_count; i++) {   /* v8: a change colour, an input, a transition and a bounds mode it knows, finite colours in 0..1 */
        wpn_tint_t t;
        dce_memcpy(&t, p + h.tint_off + i * sizeof(t), sizeof(t));
        if (t.source >= WPN_CHANGE_COLORS || t.input > WPN_TINT_IN_BODY_VITALITY || t.map > 5 || t.bounds > WPN_TINT_BOUNDS_FIT || !finite_bits(t.lower, 15)) return -1;
        for (unsigned k = 0; k < 4; k++)
            if (t.lower[k] < 0.0f || t.lower[k] > 1.0f || t.upper[k] < 0.0f || t.upper[k] > 1.0f || t.color1[k] < 0.0f || t.color1[k] > 1.0f) return -1;
    }
    for (unsigned i = 0; i < h.variant_count; i++) {   /* v9: a change colour's palette rows lie inside the palette, none is empty */
        wpn_ccpick_t k;
        dce_memcpy(&k, p + h.pick_off + i * sizeof(k), sizeof(k));
        for (unsigned c = 0; c < WPN_CHANGE_COLORS; c++) {
            const unsigned first = k.first[2 * c], count = k.first[2 * c + 1];
            if (first == WPN_NO_PALETTE ? count != 0 : !count || first + count > h.palette_count) return -1;
        }
    }
    for (unsigned i = 0; i < h.damage_count; i++) {
        wpn_damage_def_t d;
        dce_memset(&d, 0, sizeof(d));
        dce_memcpy(&d, p + h.damage_off + i * damage_stride, damage_stride);
        if (d.side_effect > WPN_SIDE_EFFECT_EMP || !finite_bits(d.material_modifier, WPN_MAT_COUNT) || !finite_bits(&d.camo_damage, 5)) return -1;
    }
    for (unsigned i = 0; i < h.projectile_count; i++) {   /* a damage slot names a damage effect or none */
        wpn_projectile_damage_t pd;
        dce_memcpy(&pd, p + h.projdmg_off + i * sizeof(pd), sizeof(pd));
        for (unsigned k = 0; k < WPN_DAMAGE_SLOTS; k++) if (pd.damage[k] != WPN_NO_DAMAGE && pd.damage[k] >= h.damage_count) return -1;
    }
    for (unsigned i = 0; i < h.body_count; i++) {   /* counts inside the arrays, band and head materials inside the material list, bands rising */
        wpn_body_t b;
        dce_memcpy(&b, p + h.body_off + i * sizeof(b), sizeof(b));
        if (b.material_count > WPN_BODY_MATERIALS || (b.head_material != WPN_NO_MATERIAL && b.head_material >= b.material_count)) return -1;
        if (!finite_bits((const uint8_t *)&b + offsetof(wpn_body_t, max_body), 11)) return -1;
        for (unsigned m = 0; m < WPN_BODY_MATERIALS; m++)
            if (!finite_bits((const uint8_t *)&b.materials[m] + offsetof(wpn_body_material_t, shield_leak), 5)) return -1;
        for (unsigned v = 0; v < WPN_VIEWS; v++) {
            if (b.band_count[v] > WPN_BODY_BANDS) return -1;
            for (unsigned k = 0; k < b.band_count[v]; k++) {
                if (b.bands[v][k].material >= b.material_count || !finite_bits((const uint8_t *)&b.bands[v][k] + offsetof(wpn_body_band_t, z_lo), 1) ||
                    (k && b.bands[v][k].z_lo < b.bands[v][k - 1].z_lo)) return -1;
            }
        }
    }
    for (unsigned k = 0; k < WPN_BASE_TYPES; k++) {   /* a melee damage names a damage effect or none, finite numbers */
        wpn_melee_t m;
        dce_memcpy(&m, p + h.melee_off + k * sizeof(m), sizeof(m));
        if ((m.damage != WPN_NO_DAMAGE && m.damage >= h.damage_count) || (m.response != WPN_NO_DAMAGE && m.response >= h.damage_count) ||
            !finite_bits(&m.damage_min, 6)) return -1;
    }
    for (unsigned i = 0; i < h.vehicle_weapon_count; i++) {   /* v6: the gunners' fire rows, finite numbers */
        wpn_ai_fire_t a;
        ai_fire_read(&a, p + h.vfire_off + i * ai_stride, ai_stride);
        if (a.body != WPN_NO_BODY || !finite_bits((const uint8_t *)&a + offsetof(wpn_ai_fire_t, body_vitality), AI_FLOATS)) return -1;
    }
    for (unsigned i = 0; i < h.mount_count; i++) {   /* v6: a mount names a vehicle weapon, its markers fit, numbers are finite, sorted by vehi tag */
        wpn_mount_t mt;
        dce_memcpy(&mt, p + h.mount_off + i * sizeof(mt), sizeof(mt));
        if (mt.weapon < WPN_BASE_TYPES || mt.weapon >= h.weapon_count || mt.marker_count[0] > WPN_MOUNT_MARKERS || mt.marker_count[1] > WPN_MOUNT_MARKERS ||
            !finite_bits(&mt.yaw_lo, 6 + 2 * WPN_MOUNT_MARKERS * 6) || mt.yaw_lo > mt.yaw_hi || mt.pitch_lo > mt.pitch_hi) return -1;
        if (i) {
            uint32_t prev;
            dce_memcpy(&prev, p + h.mount_off + (i - 1) * sizeof(mt), 4);
            if (prev >= mt.vehi_tag) return -1;
        }
    }
#if WPN_H2_KINDS
    for (unsigned k = 0; k < WPN_H2_KINDS; k++) {   /* a mode it knows, a burst with rounds */
        wpn_h2_t r;
        dce_memcpy(&r, p + h.h2_off + sizeof(r) * k, sizeof(r));
        if (r.fire_mode > WPN_H2_MELEE || (r.fire_mode == WPN_H2_BURST && !r.burst_shots)) return -1;
        table.h2[k] = r;
    }
#if WPN_H2_FULL
    dce_memcpy(&table.h2_vitals, p + h.h2_off + sizeof(wpn_h2_t) * WPN_H2_KINDS, sizeof(table.h2_vitals));
    blast_forget();   /* a fresh file: its records are the Halo CE ones again */
    dce_memcpy(&table.h2_blasts, p + h.h2_off + sizeof(wpn_h2_t) * WPN_H2_KINDS + sizeof(wpn_h2_vitals_t), sizeof(table.h2_blasts));
    if (!finite_bits(&table.h2_blasts, 15)) return -1;
    if (!finite_bits(&table.h2_vitals, 6) || table.h2_vitals.body_recharge_per_tick < 0.0f || table.h2_vitals.body_stun_seconds < 0.0f || table.h2_vitals.max_body < 0.0f || table.h2_vitals.max_shield < 0.0f || table.h2_vitals.shield_recharge_per_tick < 0.0f || table.h2_vitals.shield_stun_seconds < 0.0f) return -1;
    scope_load(p + scope_at, scope_bytes);
    cam_load(p + cam_at, cam_bytes, h.projectile_count);
#endif
    lunge_load(p + lunge_at, lunge_bytes);
#if WPN_H2_FULL
    rumble_load(p + rumble_at, rumble_bytes, h.projectile_count);
#else
    (void)scope_at;   /* the campaign steps over these sections */
    (void)cam_at;
    (void)rumble_at;
#endif
#endif
    dce_memcpy(table.weapons, p + h.weapon_off, sizeof(wpn_def_t) * WPN_BASE_TYPES);
    for (unsigned k = WPN_BASE_TYPES; k < WPN_TYPES; k++) table.weapons[k] = empty_def;
    if (h.vehicle_weapon_count)
        dce_memcpy(&table.weapons[WPN_TYPES], p + h.weapon_off + sizeof(wpn_def_t) * WPN_BASE_TYPES,
                   sizeof(wpn_def_t) * h.vehicle_weapon_count);
    dce_memcpy(table.triggers, p + h.trigger_off, sizeof(wpn_trigger_def_t) * h.trigger_count);
    dce_memcpy(table.grenades, p + h.grenade_off, sizeof(wpn_grenade_def_t) * h.grenade_count);
    dce_memcpy(table.variants, p + h.variant_off, sizeof(wpn_variant_t) * h.variant_count);
    dce_memcpy(table.items, p + h.item_off, sizeof(wpn_item_t) * h.item_count);
    dce_memcpy(table.projectiles, p + h.projectile_off, sizeof(wpn_projectile_def_t) * h.projectile_count);
    dce_memcpy(table.responses, p + h.response_off, sizeof(wpn_response_t) * h.response_count);
    if (h.version < WEAPONS_BIN_V16) {   /* before v16 the decal bytes were pad: no size, the engine's defaults */
        for (unsigned i = 0; i < h.projectile_count; i++) table.projectiles[i].decal_lo = table.projectiles[i].decal_hi = 0;
        for (unsigned i = 0; i < h.response_count; i++) table.responses[i].decal_lo = table.responses[i].decal_hi = 0;
    }
    dce_memcpy(&table.difficulty, p + h.difficulty_off, sizeof(wpn_difficulty_t));
    for (unsigned i = 0; i < h.variant_count; i++) ai_fire_read(&table.ai_fire[i], p + h.aifire_off + i * ai_stride, ai_stride);
    for (unsigned i = 0; i < h.damage_count; i++) {   /* a v11 record is the first 144 bytes of the v12 one; the rest stays zero */
        dce_memset(&table.damages[i], 0, sizeof(table.damages[i]));
        dce_memcpy(&table.damages[i], p + h.damage_off + i * damage_stride, damage_stride);
    }
    dce_memcpy(table.projectile_damage, p + h.projdmg_off, sizeof(wpn_projectile_damage_t) * h.projectile_count);
    dce_memcpy(table.bodies, p + h.body_off, sizeof(wpn_body_t) * h.body_count);
    dce_memcpy(table.melee, p + h.melee_off, sizeof(wpn_melee_t) * WPN_BASE_TYPES);
    for (unsigned k = WPN_BASE_TYPES; k < WPN_TYPES; k++) {
        dce_memset(&table.melee[k], 0, sizeof(wpn_melee_t));
        table.melee[k].damage_sound = table.melee[k].anim_sound = WPN_NONE;
        table.melee[k].damage = table.melee[k].response = WPN_NO_DAMAGE;
    }
    dce_memcpy(table.melee_sounds, p + h.melee_off + sizeof(wpn_melee_t) * WPN_BASE_TYPES,
        sizeof(table.melee_sounds));
    for (unsigned i = 0; i < h.vehicle_weapon_count; i++) ai_fire_read(&table.vfire[i], p + h.vfire_off + i * ai_stride, ai_stride);
    dce_memcpy(table.mounts, p + h.mount_off, sizeof(wpn_mount_t) * h.mount_count);
    for (unsigned i = 0; i < h.mount_count; i++) table.mounts[i].weapon += WPN_PC_KINDS;
    dce_memcpy(table.trigger_sounds, p + h.sound_off, 4u * h.trigger_count);
    dce_memcpy(table.super_sounds, p + h.sound_off + 4u * h.trigger_count, 4u * h.projectile_count);
    table.shocks_loaded = shocks;
    if (shocks) {
        const uint32_t shock_off = h.sound_off + 4u * (h.trigger_count + h.projectile_count);
        dce_memcpy(table.shocks, p + shock_off, sizeof(wpn_shock_t) * h.projectile_count);
    }
    table.cards_loaded = cards;
    if (cards) {
        const uint32_t card_off = h.sound_off + 4u * (h.trigger_count + h.projectile_count) +
                                  (uint32_t)sizeof(wpn_shock_t) * h.projectile_count;
        const uint32_t trigger_bytes = (uint32_t)sizeof(wpn_card_t) * h.trigger_count;
        dce_memcpy(table.trigger_cards, p + card_off, trigger_bytes);
        dce_memcpy(table.projectile_cards, p + card_off + trigger_bytes,
                   sizeof(table.projectile_cards[0]) * h.projectile_count);
    }
    table.effect_tags_loaded = has_effect_tags;
    if (has_effect_tags) {
        const uint32_t effect_off = effect_tags_offset(&h);
        dce_memcpy(table.effect_tags, p + effect_off,
                   sizeof(table.effect_tags[0]) * h.projectile_count);
    }
    dce_memcpy(table.defenses, p + h.defense_off, sizeof(wpn_defense_t) * h.defense_count);
    table.defense_count = h.defense_count;
    dce_memcpy(table.appear, p + h.appear_off, sizeof(wpn_appear_t) * h.variant_count);
    dce_memcpy(table.tints, p + h.tint_off, sizeof(wpn_tint_t) * h.tint_count);
    table.tint_count = h.tint_count;
    dce_memcpy(table.picks, p + h.pick_off, sizeof(wpn_ccpick_t) * h.variant_count);
    dce_memcpy(table.palette, p + h.palette_off, sizeof(wpn_palette_t) * h.palette_count);
    table.palette_count = h.palette_count;
    table.spatter_count = spatter ? h.spatter_count : 0;
    table.percep_count = percep ? h.variant_count : 0;
    table.version = h.version;
    if (percep) {
        for (unsigned i = 0; i < h.variant_count; i++) {   /* a v14 row has no grenade_dive / dive_distance: they read 0 (no dive: the escape probe has no distance) */
            dce_memset(&table.percep[i], 0, sizeof(table.percep[i]));
            dce_memcpy(&table.percep[i], p + h.percep_off + (size_t)percep_stride * i,
                percep_stride);
        }
        for (unsigned i = 0; i < h.variant_count; i++) if (!percep_row_valid(&table.percep[i])) dce_memset(&table.percep[i], 0, sizeof(table.percep[i]));   /* a corrupt row is no row: the flat sensing */
    }
    if (spatter) {
        dce_memcpy(table.spatter, p + h.spatter_off, sizeof(wpn_spatter_row_t) * h.spatter_count);
        dce_memcpy(table.spatter_link, p + h.spatter_link_off, sizeof(table.spatter_link[0]) * blocks[21].count);
    }
    table.vehicle_weapon_count = h.vehicle_weapon_count; table.mount_count = h.mount_count;
    table.vehicle_collision = h.vehicle_collision;
    dce_memcpy(table.vehicle_collision_damage, h.vehicle_collision_damage, sizeof(table.vehicle_collision_damage));
    table.trigger_count = h.trigger_count; table.grenade_count = h.grenade_count;
    table.variant_count = h.variant_count; table.item_count = h.item_count;
    table.projectile_count = h.projectile_count; table.response_count = h.response_count;
    table.damage_count = h.damage_count; table.body_count = h.body_count; table.player_body = h.player_body;
    table.tracers = h.version >= WEAPONS_BIN_V17;
    if (!table.tracers)   /* once per load, never per frame: a stale bin must not pass silently (Lead 2026-11-08) */
        printf("WEAPONS: weapons.bin v%u has no tracer cadence (#172): bullet tracers OFF, rebake weapons\n", (unsigned)h.version);
    table.loaded = 1;
#if WPN_PC_KINDS
    if (pcw_bytes) {
        const uint8_t *q = p + pcw_at;
        uint16_t pc_cnt[8];
        dce_memcpy(pc_cnt, q + 8, sizeof(pc_cnt));
        const unsigned nw = pc_cnt[0], nt = pc_cnt[1], np = pc_cnt[2], nr = pc_cnt[3], nd = pc_cnt[4], ni = pc_cnt[5];
        if (nw <= WPN_PC_KINDS &&
            table.trigger_count + nt <= MAX_TRIGGERS &&
            table.projectile_count + np <= MAX_PROJECTILES &&
            table.response_count + nr <= MAX_RESPONSES &&
            table.damage_count + nd <= MAX_DAMAGES &&
            table.item_count + ni <= MAX_ITEMS) {
            const uint32_t need = 24u + (uint32_t)nw * (sizeof(wpn_def_t) + sizeof(wpn_melee_t)) +
                (uint32_t)nt * (sizeof(wpn_trigger_def_t) + 4u) +
                (uint32_t)np * (sizeof(wpn_projectile_def_t) + 4u + sizeof(wpn_projectile_damage_t)) +
                (uint32_t)nr * sizeof(wpn_response_t) +
                (uint32_t)nd * sizeof(wpn_damage_def_t) +
                (uint32_t)ni * sizeof(wpn_item_t);
            if (need <= pcw_bytes) {
                const unsigned t0 = table.trigger_count, p0 = table.projectile_count, r0 = table.response_count, d0 = table.damage_count;
                size_t off = 24u;
                for (unsigned i = 0; i < nw; i++) {
                    wpn_def_t wd;
                    dce_memcpy(&wd, q + off, sizeof(wd)); off += sizeof(wd);
                    if (wd.tag != WPN_NONE) wd.first_trigger = (uint8_t)(wd.first_trigger + t0);
                    table.weapons[WPN_BASE_TYPES + i] = wd;
                }
                for (unsigned i = 0; i < nw; i++) {
                    wpn_melee_t wm;
                    dce_memcpy(&wm, q + off, sizeof(wm)); off += sizeof(wm);
                    if (wm.damage != WPN_NO_DAMAGE) wm.damage = (uint8_t)(wm.damage + d0);
                    if (wm.response != WPN_NO_DAMAGE) wm.response = (uint8_t)(wm.response + d0);
                    table.melee[WPN_BASE_TYPES + i] = wm;
                }
                for (unsigned i = 0; i < nt; i++) {
                    wpn_trigger_def_t wt;
                    dce_memcpy(&wt, q + off, sizeof(wt)); off += sizeof(wt);
                    if (wt.projectile_def != WPN_NO_PROJECTILE) wt.projectile_def = (uint16_t)(wt.projectile_def + p0);
                    table.triggers[t0 + i] = wt;
                }
                if (nt) { dce_memcpy(&table.trigger_sounds[t0], q + off, 4u * nt); off += 4u * nt; }
                for (unsigned i = 0; i < np; i++) {
                    wpn_projectile_def_t wp;
                    dce_memcpy(&wp, q + off, sizeof(wp)); off += sizeof(wp);
                    for (unsigned m = 0; m < WPN_MATERIALS; m++) wp.response_index[m] = (uint8_t)(wp.response_index[m] + r0);
                    table.projectiles[p0 + i] = wp;
                }
                if (np) { dce_memcpy(&table.super_sounds[p0], q + off, 4u * np); off += 4u * np; }
                for (unsigned i = 0; i < np; i++) {
                    wpn_projectile_damage_t pd;
                    dce_memcpy(&pd, q + off, sizeof(pd)); off += sizeof(pd);
                    for (unsigned s = 0; s < WPN_DAMAGE_SLOTS; s++) if (pd.damage[s] != WPN_NO_DAMAGE) pd.damage[s] = (uint8_t)(pd.damage[s] + d0);
                    table.projectile_damage[p0 + i] = pd;
                }
                if (nr) { dce_memcpy(&table.responses[r0], q + off, sizeof(wpn_response_t) * nr); off += sizeof(wpn_response_t) * nr; }
                if (nd) { dce_memcpy(&table.damages[d0], q + off, sizeof(wpn_damage_def_t) * nd); off += sizeof(wpn_damage_def_t) * nd; }
                for (unsigned i = 0; i < ni; i++) {
                    wpn_item_t it;
                    dce_memcpy(&it, q + off, sizeof(it)); off += sizeof(it);
                    int matched = 0;
                    for (unsigned j = 0; j < table.item_count; j++) {
                        if (table.items[j].model_tag == it.model_tag) { table.items[j] = it; matched = 1; break; }
                    }
                    if (!matched) table.items[table.item_count++] = it;
                }
                table.trigger_count += (uint16_t)nt;
                table.projectile_count += (uint16_t)np;
                table.response_count += (uint16_t)nr;
                table.damage_count += (uint16_t)nd;
            }
        }
    }
#else
    (void)pcw_at; (void)pcw_bytes;
#endif
    return 0;
}

int weapon_defs_load_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    /* RAM diet D1: the staging copy lives on the heap only for this read (was a 70,788 B static in .bss for the whole run);
     * weapon_defs_load copies every block into table, nothing keeps a pointer into it. */
    const size_t cap = sizeof(header_t) + sizeof(table.weapons) + sizeof(table.triggers) + sizeof(table.grenades) +
                       sizeof(table.variants) + sizeof(table.items) + sizeof(table.projectiles) + sizeof(table.responses) +
                       sizeof(table.difficulty) + sizeof(table.ai_fire) + sizeof(table.damages) +
                       sizeof(table.projectile_damage) + sizeof(table.bodies) + sizeof(table.melee) + sizeof(table.melee_sounds) +
                       sizeof(table.vfire) + sizeof(table.mounts) + sizeof(table.trigger_sounds) + sizeof(table.super_sounds) +
                       sizeof(table.defenses) + sizeof(table.appear) + sizeof(table.tints) +
                       sizeof(table.picks) + sizeof(table.palette) + sizeof(table.spatter) + sizeof(table.spatter_link)
#if WPN_H2_KINDS
                       /* the trailer's sections */
                       + sizeof(table.h2) + sizeof(wpn_h2_vitals_t) + sizeof(wpn_h2_blasts_t)
                       + LUNGE_HEAD + sizeof(wpn_h2_lunge_t) * WPN_H2_KINDS
#if WPN_H2_FULL
                       + WPN_H2_SCOPE_BYTES + sizeof(table.h2_cam)
                       + sizeof(table.h2_rmb)
#endif
#endif
#if WPN_PC_KINDS
                       + 16384u
#endif
                       ;
    uint8_t *buffer = malloc(cap);
    if (!buffer) {
        fclose(f);
        printf("WEAPONS: %s: no RAM for the %lu B read buffer\n", path, (unsigned long)cap);
        return -1;
    }
    size_t n = fread(buffer, 1, cap, f);
    int more = fgetc(f) != EOF;
    fclose(f);
    int r = more ? -1 : weapon_defs_load(buffer, (uint32_t)n);
    free(buffer);
    return r;
}

int weapon_defs_loaded(void) { return table.loaded; }
int weapon_tracers_known(void) { return table.loaded && table.tracers; }
void weapon_defs_reset(void) {
    table.loaded = 0;
#if WPN_H2_FULL
    scope_forget();
#endif
}

const wpn_def_t *weapon_def(unsigned kind) {
    builtin_init();
    if (kind >= WPN_TYPES) return &empty_def;
    if (table.loaded) return &table.weapons[kind];
    return kind < 2 ? &builtin[kind] : &empty_def;
}

#if WPN_H2_KINDS
const wpn_h2_t *weapon_h2(unsigned kind) {
    return table.loaded && kind >= WPN_CE_TYPES && kind < WPN_BASE_TYPES ? &table.h2[kind - WPN_CE_TYPES] : NULL;
}
#if !DCE_MULTIPLAYER
static const wpn_def_t *ce_fallback_kind(unsigned kind, unsigned *ce) {
    const wpn_h2_t *h2 = weapon_h2(kind);
    if (!h2 || !h2->ce_fallback || h2->ce_fallback > WPN_CE_TYPES)
        return NULL;
    *ce = (unsigned)h2->ce_fallback - 1u;
    return weapon_def(*ce);
}

uint32_t weapon_ce_swing_fallback(unsigned kind) {
    unsigned ce = 0;
    return ce_fallback_kind(kind, &ce) ? weapon_melee(ce)->anim_sound : WPN_NONE;
}

uint32_t weapon_ce_ready_fallback(unsigned kind, int fp_state) {
    unsigned ce = 0;
    const wpn_def_t *d = ce_fallback_kind(kind, &ce);
    return d && weapon_fp_sound_slot(fp_state) == WFP_READY ? d->fp_sound[WFP_READY] : WPN_NONE;
}
#endif
#if WPN_H2_FULL
const wpn_h2_vitals_t *weapon_h2_vitals(void) { return table.loaded ? &table.h2_vitals : NULL; }

/* a kind's layer list in the section (checked at load, 4 B aligned), NULL: none */
static const uint8_t *scope_list(unsigned kind) {
    if (!table.h2_scope_bytes || kind < WPN_CE_TYPES || kind >= WPN_BASE_TYPES)
        return NULL;
    const uint32_t lo = table.h2_scope[SCOPE_HEAD / 4 + (kind - WPN_CE_TYPES)];
    if (!lo)
        return NULL;
    return (const uint8_t *)table.h2_scope + lo;
}

unsigned weapon_h2_scope_layers(unsigned kind) {
    const uint8_t *list = scope_list(kind);
    if (!list)
        return 0;
    return *(const uint16_t *)list;
}

const wpn_scope_layer_t *weapon_h2_scope_layer(unsigned kind, unsigned i) {
    if (i >= weapon_h2_scope_layers(kind))
        return NULL;
    const uint32_t *offsets = (const uint32_t *)(scope_list(kind) + SCOPE_LIST_HEAD);
    return (const wpn_scope_layer_t *)((const uint8_t *)table.h2_scope + offsets[i]);
}

/* #582 the camera section's rows (cam_check: the tables in range); a row is at 16 + 40 i, 4 B aligned in the uint32_t array */
int weapon_h2_cam_loaded(void) { return table.loaded && table.h2_cam_bytes != 0; }
static unsigned cam_rows(void) {
    uint16_t rows;
    dce_memcpy(&rows, (const uint8_t *)table.h2_cam + 8, 2);
    return rows;
}
static uint16_t cam_flags(void) {
    return cam_flags_of((const uint8_t *)table.h2_cam);
}
static uint32_t cam_fire_at(void) {
    return CAM_HEAD + (uint32_t)sizeof(wpn_h2_cam_t) * cam_rows();
}
/* the holder and grenade table (cam_check: there when the flag is) */
static uint32_t cam_extra_at(void) {
    return cam_fire_at() + 4u * WPN_H2_KINDS;
}
static int cam_extra_loaded(void) {
    return weapon_h2_cam_loaded() && (cam_flags() & WPN_H2_CAM_EXTRA);
}
static unsigned cam_holder(unsigned kind, unsigned which) {
    if (!cam_extra_loaded() || kind < WPN_CE_TYPES || kind >= WPN_BASE_TYPES) return WPN_H2_CAM_NONE;
    const uint32_t at = cam_extra_at() + CAM_HOLDER_BYTES * (kind - WPN_CE_TYPES) + which;
    return ((const uint8_t *)table.h2_cam)[at];
}
unsigned weapon_h2_cam_melee(const wpn_melee_t *melee) {
    if (!table.loaded || melee < table.melee || melee >= table.melee + WPN_TYPES)
        return WPN_H2_CAM_NONE;
    return cam_holder((unsigned)(melee - table.melee), 0u);
}
unsigned weapon_h2_cam_overheat(unsigned kind) {
    return cam_holder(kind, 1u);
}
/* below, with the grenade blasts */
static unsigned cam_grenade(unsigned projectile, unsigned slot);
unsigned weapon_h2_cam_fire(unsigned kind, unsigned trigger, unsigned effect) {
    if (!weapon_h2_cam_loaded() || kind < WPN_CE_TYPES || kind >= WPN_BASE_TYPES || trigger > 1 || effect > 1) return WPN_H2_CAM_NONE;
    const uint32_t at = cam_fire_at() + 4u * (kind - WPN_CE_TYPES) + 2u * trigger + effect;
    return ((const uint8_t *)table.h2_cam)[at];
}
unsigned weapon_h2_cam_hit(const wpn_projectile_def_t *projectile, unsigned slot) {
    if (!weapon_h2_cam_loaded() || slot >= WPN_DAMAGE_SLOTS || !projectile || projectile < table.projectiles || projectile >= table.projectiles + table.projectile_count) return WPN_H2_CAM_NONE;
    const unsigned index = (unsigned)(projectile - table.projectiles);
    const unsigned grenade = cam_grenade(index, slot);
    if (grenade != WPN_H2_CAM_NONE) return grenade;
    uint16_t head[2];
    dce_memcpy(head, (const uint8_t *)table.h2_cam + 10, 4);   /* first projectile, projectiles */
    if (index < head[0] || index - head[0] >= head[1]) return WPN_H2_CAM_NONE;
    const uint32_t hit = cam_extra_at() + cam_extra_bytes(cam_flags());
    const uint32_t at = hit + (uint32_t)WPN_DAMAGE_SLOTS * (index - head[0]) + slot;
    return ((const uint8_t *)table.h2_cam)[at];
}
#endif
const wpn_h2_lunge_t *weapon_h2_lunge(unsigned kind) {   /* #583 */
    return table.loaded && table.h2_lunge_kind != 0xFFu && kind == (unsigned)WPN_CE_TYPES + table.h2_lunge_kind ? &table.h2_lunge : NULL;
}
#if WPN_H2_FULL
const wpn_h2_cam_t *weapon_h2_cam_row(unsigned row) {
    if (!weapon_h2_cam_loaded() || row >= cam_rows()) return NULL;
    return (const wpn_h2_cam_t *)((const uint8_t *)table.h2_cam + CAM_HEAD + sizeof(wpn_h2_cam_t) * row);   /* 16 + 40 row: 4 B aligned in the uint32_t array */
}

/* The rumble section's rows and tables (rumble_check: every index in range). */
int weapon_h2_rumble_loaded(void) { return table.loaded && table.h2_rmb_bytes != 0; }
static uint32_t rumble_fire_at(void) {
    return RMB_HEAD + (uint32_t)sizeof(wpn_h2_rumble_t) * rumble_u16(table.h2_rmb, RMB_ROWS_AT);
}
unsigned weapon_h2_rumble_fire(unsigned kind, unsigned trigger, unsigned effect) {
    if (!weapon_h2_rumble_loaded()) return WPN_H2_RUMBLE_NONE;
    if (kind < WPN_CE_TYPES || kind >= WPN_BASE_TYPES || trigger > 1 || effect > 1)
        return WPN_H2_RUMBLE_NONE;
    const uint32_t at = rumble_fire_at() + RMB_FIRE_KIND_BYTES * (kind - WPN_CE_TYPES)
                        + RMB_FIRE_TRIGGER_BYTES * trigger + effect;
    return ((const uint8_t *)table.h2_rmb)[at];
}
unsigned weapon_h2_rumble_hit(const wpn_projectile_def_t *projectile, unsigned slot) {
    if (!weapon_h2_rumble_loaded() || slot >= WPN_DAMAGE_SLOTS || !projectile)
        return WPN_H2_RUMBLE_NONE;
    if (projectile < table.projectiles) return WPN_H2_RUMBLE_NONE;
    const unsigned index = (unsigned)(projectile - table.projectiles);
    const unsigned first = rumble_u16(table.h2_rmb, RMB_FIRST_AT);
    const unsigned count = rumble_u16(table.h2_rmb, RMB_COUNT_AT);
    if (index < first || index - first >= count) return WPN_H2_RUMBLE_NONE;
    const uint32_t at = rumble_fire_at() + RMB_FIRE_BYTES + WPN_DAMAGE_SLOTS * (index - first);
    return ((const uint8_t *)table.h2_rmb)[at + slot];
}
const wpn_h2_rumble_t *weapon_h2_rumble_row(unsigned row) {
    if (!weapon_h2_rumble_loaded() || row >= rumble_u16(table.h2_rmb, RMB_ROWS_AT)) return NULL;
    const uint8_t *rows = (const uint8_t *)table.h2_rmb + RMB_HEAD;
    return (const wpn_h2_rumble_t *)(rows + sizeof(wpn_h2_rumble_t) * row);   /* 4 B aligned */
}

/* The Halo CE records a Halo 2 arena's grenade blasts replace, kept to put them back: per grenade type the projectile's area (and for the plasma grenade attached) damages, and the damage
 * records' shield and body multipliers. The damage records can be shared with another projectile; only grenades are thrown on an arena, so the multipliers are set for the arena's length. */
static struct { int on; float area[2][3], attached[2][3]; uint8_t rec_area[2], rec_attached[2]; float mod[2][2][2]; } blast_ce;   /* [type][area / stuck][shield / body] */
static void blast_forget(void) { dce_memset(&blast_ce, 0, sizeof blast_ce); }
/* A grenade's blast or stuck blast while the arena's Halo 2 grenade damage is on: its row in the
 * holder and grenade table (two per grenade type: the blast, the stuck blast) */
static unsigned cam_grenade(unsigned projectile, unsigned slot) {
    if (!blast_ce.on || !cam_extra_loaded()) return WPN_H2_CAM_NONE;
    if (slot != WPN_DAMAGE_AREA && slot != WPN_DAMAGE_ATTACHED) return WPN_H2_CAM_NONE;
    for (unsigned t = 0; t < 2; t++) {
        const wpn_grenade_def_t *gd = weapon_grenade(t);
        if (!gd || gd->projectile_def != projectile) continue;
        const unsigned stuck = slot == WPN_DAMAGE_ATTACHED;
        const uint32_t at = cam_extra_at() + CAM_HOLDER_BYTES * WPN_H2_KINDS + 2u * t + stuck;
        return ((const uint8_t *)table.h2_cam)[at];
    }
    return WPN_H2_CAM_NONE;
}
void weapon_h2_arena_damage(int on) {
    if (!table.loaded) return;
    on = on && table.h2_blasts.frag.damage_hi > 0.0f;
    if (on == blast_ce.on) return;
    const wpn_h2_blast_t *src[2][2] = { { &table.h2_blasts.frag, NULL }, { &table.h2_blasts.plasma, &table.h2_blasts.plasma_stuck } };
    for (unsigned t = 0; t < 2; t++) {
        const wpn_grenade_def_t *gd = weapon_grenade(t);
        if (!gd || gd->projectile_def >= table.projectile_count) continue;
        wpn_projectile_def_t *pd = &table.projectiles[gd->projectile_def];
        const uint8_t *slot = table.projectile_damage[gd->projectile_def].damage;
        float *dst[2][3] = { { &pd->area_min, &pd->area_lo, &pd->area_hi }, { &pd->attached_min, &pd->attached_lo, &pd->attached_hi } };
        float *ce[2] = { blast_ce.area[t], blast_ce.attached[t] };
        const unsigned rec[2] = { slot[WPN_DAMAGE_AREA], slot[WPN_DAMAGE_ATTACHED] };
        for (unsigned k = 0; k < 2; k++) {   /* k 0: the explosion, 1: the stuck blast */
            if (!src[t][k]) continue;
            if (on) { for (unsigned i = 0; i < 3; i++) ce[k][i] = *dst[k][i]; }
            for (unsigned i = 0; i < 3; i++) *dst[k][i] = on ? (&src[t][k]->damage_min)[i] : ce[k][i];
            if (rec[k] < table.damage_count) {
                float *shield = &table.damages[rec[k]].material_modifier[WPN_MAT_CYBORG_ENERGY_SHIELD], *body = &table.damages[rec[k]].material_modifier[WPN_MAT_CYBORG];
                if (on) { blast_ce.mod[t][k][0] = *shield; blast_ce.mod[t][k][1] = *body; }
                *shield = on ? src[t][k]->shield_mult : blast_ce.mod[t][k][0];
                *body = on ? src[t][k]->body_mult : blast_ce.mod[t][k][1];
            }
        }
    }
    blast_ce.on = on;
}
#endif
#endif

const wpn_melee_t *weapon_melee(unsigned kind) {
    builtin_init();
    if (kind >= WPN_TYPES) return &empty_melee;
    if (table.loaded) return &table.melee[kind];
    return kind < 2 ? &builtin_melee[kind] : &empty_melee;
}

uint32_t weapon_melee_hit_sound(unsigned material_type) {
    return table.loaded && material_type < WPN_MAT_COUNT ? table.melee_sounds[material_type] : WPN_NONE;
}

/* ---- weapons.bin v6: the vehicle weapons ---- */
unsigned wpn_vehicle_weapon_count(void) { return table.loaded ? table.vehicle_weapon_count : 0; }

const wpn_def_t *weapon_def_any(unsigned kind) {
    if (kind < WPN_TYPES) return weapon_def(kind);
    return table.loaded && kind < WPN_TYPES + table.vehicle_weapon_count ? &table.weapons[kind] : NULL;
}

const wpn_trigger_def_t *weapon_trigger_any(unsigned kind, unsigned trigger) {
    if (kind < WPN_TYPES) return weapon_trigger(kind, trigger);
    const wpn_def_t *d = weapon_def_any(kind);
    if (!d || trigger >= d->trigger_count || (unsigned)d->first_trigger + trigger >= table.trigger_count) return NULL;
    return &table.triggers[d->first_trigger + trigger];
}

const wpn_ai_fire_t *wpn_vehicle_ai_fire(unsigned kind) {
    if (!table.loaded || kind < WPN_TYPES || kind >= WPN_TYPES + table.vehicle_weapon_count) return NULL;
    const wpn_ai_fire_t *a = &table.vfire[kind - WPN_TYPES];
    return a->firing_tag != WPN_NONE ? a : NULL;
}

unsigned wpn_mount_count(void) { return table.loaded ? table.mount_count : 0; }
const wpn_mount_t *wpn_mount_at(unsigned i) { return table.loaded && i < table.mount_count ? &table.mounts[i] : NULL; }

const wpn_mount_t *wpn_mount_for_vehi(uint32_t tag) {
    for (unsigned i = 0; table.loaded && i < table.mount_count; i++) if (table.mounts[i].vehi_tag == tag) return &table.mounts[i];
    return NULL;
}

uint32_t wpn_trigger_charging_sound(unsigned trigger_index) {
    return table.loaded && trigger_index < table.trigger_count ? table.trigger_sounds[trigger_index] : WPN_NONE;
}

static const wpn_card_t *card_or_null(const wpn_card_t *c) {
    return c->tag == WPN_CARD_NONE ? NULL : c;
}

const wpn_card_t *wpn_trigger_flash(const wpn_trigger_def_t *t) {
    if (!table.loaded || !table.cards_loaded || !t || t < table.triggers)
        return NULL;
    if (t >= table.triggers + table.trigger_count)
        return NULL;
    return card_or_null(&table.trigger_cards[t - table.triggers]);
}

const wpn_card_t *wpn_projectile_card(const wpn_projectile_def_t *p, unsigned kind) {
    if (!table.loaded || !table.cards_loaded || !p || p < table.projectiles)
        return NULL;
    if (p >= table.projectiles + table.projectile_count || kind >= WPN_CARD_KINDS)
        return NULL;
    return card_or_null(&table.projectile_cards[p - table.projectiles][kind]);
}

const wpn_shock_t *wpn_projectile_shock(const wpn_projectile_def_t *p) {
    if (!table.loaded || !table.shocks_loaded || !p || p < table.projectiles)
        return NULL;
    if (p >= table.projectiles + table.projectile_count)
        return NULL;
    const wpn_shock_t *s = &table.shocks[p - table.projectiles];
    if (s->tag == WPN_NONE || !(s->cutoff > 0.0f))
        return NULL;
    return s;
}

uint32_t wpn_projectile_effect_tag(const wpn_projectile_def_t *p) {
    if (!table.loaded || !table.effect_tags_loaded || !p || p < table.projectiles)
        return WPN_NONE;
    if (p >= table.projectiles + table.projectile_count)
        return WPN_NONE;
    return table.effect_tags[p - table.projectiles];
}

uint32_t wpn_projectile_super_sound(const wpn_projectile_def_t *p) {
    if (!table.loaded || !p || p < table.projectiles || p >= table.projectiles + table.projectile_count) return WPN_NONE;
    return table.super_sounds[p - table.projectiles];
}

const wpn_damage_def_t *wpn_vehicle_collision(float damage[3]) {
    if (!table.loaded || table.vehicle_collision >= table.damage_count) return NULL;
    if (damage) dce_memcpy(damage, table.vehicle_collision_damage, sizeof(table.vehicle_collision_damage));
    return &table.damages[table.vehicle_collision];
}

uint32_t weapon_charge_sound(unsigned kind) {
    const wpn_def_t *d = weapon_def_any(kind);
    if (!d || !table.loaded) return WPN_NONE;
    for (unsigned t = 0; t < d->trigger_count; t++) {   /* weapons.c:2972 the trigger's charging effect first */
        uint32_t s = wpn_trigger_charging_sound((unsigned)d->first_trigger + t);
        if (s != WPN_NONE) return s;
    }
    return d->charge_sound;
}

const wpn_damage_def_t *wpn_damage_at(unsigned index) {
    return table.loaded && index < table.damage_count ? &table.damages[index] : NULL;
}

const wpn_trigger_def_t *weapon_trigger(unsigned kind, unsigned trigger) {
    const wpn_def_t *d = weapon_def(kind);
    if (trigger >= d->trigger_count) return NULL;
    return table.loaded ? &table.triggers[d->first_trigger + trigger] : &builtin_triggers[d->first_trigger + trigger];
}

const wpn_trigger_def_t *weapon_trigger_at(unsigned index) {
    builtin_init();
    if (table.loaded) return index < table.trigger_count ? &table.triggers[index] : NULL;
    return index < 2 ? &builtin_triggers[index] : NULL;
}

const wpn_projectile_def_t *weapon_projectile(unsigned index) {
    return table.loaded && index < table.projectile_count ? &table.projectiles[index] : NULL;
}

const wpn_response_t *weapon_projectile_response(const wpn_projectile_def_t *p, unsigned material) {
    return p && material < WPN_MATERIALS && p->response_index[material] < table.response_count ? &table.responses[p->response_index[material]] : NULL;
}

unsigned weapon_projectile_count(void) { return table.loaded ? table.projectile_count : 0; }

void weapon_projectile_tables(const wpn_projectile_def_t **defs, unsigned *def_count, const wpn_response_t **responses, unsigned *response_count) {
    *defs = table.loaded && table.projectile_count ? table.projectiles : NULL;
    *def_count = table.loaded ? table.projectile_count : 0;
    *responses = table.loaded && table.response_count ? table.responses : NULL;
    *response_count = table.loaded ? table.response_count : 0;
}

const wpn_grenade_def_t *weapon_grenade(unsigned type) {
    return table.loaded && type < table.grenade_count ? &table.grenades[type] : NULL;
}

const wpn_variant_t *weapon_variant(uint32_t tag) {
    unsigned lo = 0, hi = table.loaded ? table.variant_count : 0;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (table.variants[mid].variant_tag < tag) lo = mid + 1;
        else hi = mid;
    }
    return lo < (table.loaded ? table.variant_count : 0) && table.variants[lo].variant_tag == tag ? &table.variants[lo] : NULL;
}

const wpn_item_t *weapon_item(uint32_t model_tag) {
    unsigned lo = 0, hi = table.loaded ? table.item_count : 0;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (table.items[mid].model_tag < model_tag) lo = mid + 1;
        else hi = mid;
    }
    return lo < (table.loaded ? table.item_count : 0) && table.items[lo].model_tag == model_tag ? &table.items[lo] : NULL;
}

unsigned weapon_item_count(void) { return table.loaded ? table.item_count : 0; }
const wpn_item_t *weapon_item_at(unsigned index) { return index < weapon_item_count() ? &table.items[index] : NULL; }

#if WPN_H2_FULL
/* A Halo CE map: each ammo pack the bake gave to a Halo 2 gun refills the Halo CE gun again
 * (its stand-in), because the Halo CE gun is the one placed on the map. */
void weapon_items_ce_ammo(void) {
    for (unsigned i = 0; i < weapon_item_count(); i++) {
        wpn_item_t *it = &table.items[i];
        if (it->kind != WPN_ITEM_AMMO || it->weapon_kind < WPN_CE_TYPES)
            continue;
        if (it->weapon_kind < WPN_BASE_TYPES)
            it->weapon_kind = (uint8_t)weapon_h2_standin(it->weapon_kind);
    }
}
#endif

int weapon_kind_for_tag(uint32_t tag) {
    for (unsigned k = 0; k < WPN_TYPES; k++) if (weapon_def(k)->tag == tag && tag != WPN_NONE) return (int)k;
    return -1;
}

/* ---- weapons.bin v4: difficulty rows, AI fire, damage materials, bodies ---- */
const float *wpn_difficulty_row(unsigned row) { return table.loaded && row < WPN_DIFF_ROWS ? table.difficulty.rows[row] : NULL; }

float wpn_difficulty(unsigned row, int difficulty) {   /* game_globals.c:166 game_difficulty_get_value_by_difficulty: 1.0 without the globals */
    const float *r = wpn_difficulty_row(row);
    if (!r) return 1.0f;
    return r[difficulty < 0 ? 0 : difficulty > WPN_DIFFICULTIES - 1 ? WPN_DIFFICULTIES - 1 : difficulty];
}

float wpn_difficulty_team(unsigned row, int difficulty, int team_is_enemy_of_player) {   /* game_globals.c:203 game_difficulty_get_team_value */
    if (team_is_enemy_of_player) return wpn_difficulty(row, difficulty);
    switch (row) {   /* global_difficulty_friend_settings: only enemy damage / vitality / shield / recharge have a friend row */
    case WPN_DIFF_ENEMY_DAMAGE: return 1.0f;   /* the friend damage row, which no OpenCE caller reads (damage.c:1529 tests the attacker's team only) */
    case WPN_DIFF_ENEMY_VITALITY: return wpn_difficulty(WPN_DIFF_FRIEND_VITALITY, difficulty);
    case WPN_DIFF_ENEMY_SHIELD: return wpn_difficulty(WPN_DIFF_FRIEND_SHIELD, difficulty);
    case WPN_DIFF_ENEMY_RECHARGE: return wpn_difficulty(WPN_DIFF_FRIEND_RECHARGE, difficulty);
    default: return wpn_difficulty(row, 1);    /* NONE: the Normal column */
    }
}

unsigned wpn_variant_count(void) { return table.loaded ? table.variant_count : 0; }
const wpn_variant_t *wpn_variant_at(unsigned i) { return table.loaded && i < table.variant_count ? &table.variants[i] : NULL; }
const wpn_ai_fire_t *wpn_ai_fire_at(unsigned i) { return table.loaded && i < table.variant_count ? &table.ai_fire[i] : NULL; }

const wpn_ai_fire_t *wpn_variant_ai_fire(uint32_t tag) {
    const wpn_variant_t *v = weapon_variant(tag);
    return v ? &table.ai_fire[v - table.variants] : NULL;
}

const wpn_damage_def_t *wpn_projectile_damage(const wpn_projectile_def_t *p, unsigned slot) {
    if (!table.loaded || !p || slot >= WPN_DAMAGE_SLOTS || p < table.projectiles || p >= table.projectiles + table.projectile_count) return NULL;
    unsigned d = table.projectile_damage[p - table.projectiles].damage[slot];
    return d < table.damage_count ? &table.damages[d] : NULL;
}

float wpn_damage_material_modifier(const wpn_damage_def_t *d, unsigned material_type) {
    return d && material_type < WPN_MAT_COUNT ? d->material_modifier[material_type] : 1.0f;
}

float wpn_material_modifier_slot(const wpn_projectile_def_t *p, unsigned slot, unsigned material_type) {
    return wpn_damage_material_modifier(wpn_projectile_damage(p, slot), material_type);
}

float wpn_material_modifier(const wpn_projectile_def_t *p, unsigned material_type) {   /* the damage trigger_record names: impact, else attached */
    const wpn_damage_def_t *d = wpn_projectile_damage(p, WPN_DAMAGE_IMPACT);
    if (!d) d = wpn_projectile_damage(p, WPN_DAMAGE_ATTACHED);
    return wpn_damage_material_modifier(d, material_type);
}

int wpn_can_cause_headshots(const wpn_projectile_def_t *p) {
    const wpn_damage_def_t *d = wpn_projectile_damage(p, WPN_DAMAGE_IMPACT);
    return d && (d->flags & WPN_DAMAGE_CAN_CAUSE_HEADSHOTS) != 0;
}

unsigned wpn_body_count(void) { return table.loaded ? table.body_count : 0; }
const wpn_body_t *wpn_body_at(unsigned i) { return table.loaded && i < table.body_count ? &table.bodies[i] : NULL; }
const wpn_appear_t *wpn_appear_at(unsigned i) { return table.loaded && i < table.variant_count ? &table.appear[i] : NULL; }
unsigned wpn_percep_rows(void) { return table.loaded ? table.percep_count : 0; }
unsigned wpn_defs_version(void) { return table.loaded ? table.version : 0; }
const wpn_percep_t *wpn_percep_at(unsigned i) { return table.loaded && i < table.percep_count && table.percep[i].max_vision > 0.0f ? &table.percep[i] : NULL; }
const wpn_tint_t *wpn_tint_at(unsigned i) { return table.loaded && i < table.tint_count ? &table.tints[i] : NULL; }
const wpn_ccpick_t *wpn_ccpick_at(unsigned i) { return table.loaded && i < table.variant_count ? &table.picks[i] : NULL; }
const wpn_palette_t *wpn_palette_at(unsigned i) { return table.loaded && i < table.palette_count ? &table.palette[i] : NULL; }
unsigned wpn_spatter_column(unsigned material) { return material < WPN_MATERIALS ? spatter_columns[material] : WPN_NO_COLUMN; }

const wpn_spatter_t *wpn_projectile_spatter(const wpn_projectile_def_t *p, unsigned material, int potential) {
    static wpn_spatter_t view;   /* the decoded record of the last call (weapon.h) */
    const unsigned column = wpn_spatter_column(material);
    if (!table.loaded || !table.spatter_count || !p || column == WPN_NO_COLUMN || p < table.projectiles || p >= table.projectiles + table.projectile_count)
        return NULL;
    const unsigned row = (unsigned)(p - table.projectiles) * WPN_SPATTER_COLUMNS + column;
    const uint8_t s = table.spatter_link[row][potential ? 1 : 0];
    if (s >= table.spatter_count) return NULL;
    const wpn_spatter_row_t *r = &table.spatter[s];
    view.tint565 = r->tint565;
    view.burst_count = r->burst_count;
    view.trail_count = r->trail_count;
    view.decal_marker = r->decal_marker;
    view.burst_radius = r->burst_radius / WPN_SPATTER_RADIUS_STEP;
    view.trail_radius = r->trail_radius / WPN_SPATTER_RADIUS_STEP;
    view.decal_radius = r->decal_radius / WPN_SPATTER_RADIUS_STEP;
    view.trail_speed = r->trail_speed / WPN_SPATTER_SPEED_STEP;
    view.trail_life = r->trail_life / WPN_SPATTER_TIME_STEP;
    view.decal_reach = r->decal_reach / WPN_SPATTER_REACH_STEP;
    return &view;
}

const wpn_defense_t *wpn_defense_of(const wpn_ai_fire_t *f) {
    return table.loaded && f && f->defense != WPN_NO_DEFENSE && f->defense < table.defense_count ? &table.defenses[f->defense] : NULL;
}
const wpn_body_t *wpn_player_body(void) { return wpn_body_at(table.player_body); }

const wpn_body_material_t *wpn_body_material(const wpn_body_t *b, unsigned i) {
    return b && i < b->material_count && i < WPN_BODY_MATERIALS ? &b->materials[i] : NULL;
}

int wpn_body_band_material(const wpn_body_t *b, unsigned view, float z_fraction) {
    if (!b || view >= WPN_VIEWS || !b->band_count[view]) return -1;
    unsigned n = b->band_count[view] < WPN_BODY_BANDS ? b->band_count[view] : WPN_BODY_BANDS, pick = 0;
    for (unsigned k = 1; k < n; k++) if (b->bands[view][k].z_lo <= z_fraction) pick = k;   /* rising; below the first band: the first */
    return b->bands[view][pick].material;
}

/* ---- inventory ---- */
static int has_magazine(unsigned kind) { return weapon_def(kind)->rounds_loaded_maximum > 0; }

int weapon_mag_capacity(const weapon_t *w) { return weapon_def(w->kind)->rounds_loaded_maximum; }

float weapon_damage(const weapon_t *w) {   /* objects/damage.c:1486 rolls lo..hi; the port takes the middle (a10 bullets: lo == hi) */
    const wpn_trigger_def_t *t = weapon_trigger(w->kind, w->last_trigger);
    return t ? (t->damage_lo + t->damage_hi) * 0.5f : 0.0f;
}

float weapon_range(const weapon_t *w) {
    const wpn_trigger_def_t *t = weapon_trigger(w->kind, w->last_trigger);
    return t && t->maximum_range > 0.0f ? t->maximum_range : WPN_NO_RANGE;
}

int weapon_hitscan(const weapon_t *w) {
    const wpn_trigger_def_t *t = weapon_trigger(w->kind, w->last_trigger);
    return t && t->hitscan;
}

uint32_t weapon_fire_sound(const weapon_t *w) {
    const wpn_trigger_def_t *t = weapon_trigger(w->kind, w->last_trigger);
    return t ? t->effects[w->last_effect < 2 ? w->last_effect : 0].fire_sound : WPN_NONE;
}

uint32_t weapon_empty_sound(const weapon_t *w) {
    const wpn_trigger_def_t *t = weapon_trigger(w->kind, 0);
    return t ? t->effects[0].empty_sound : WPN_NONE;
}

int weapon_fp_sound_slot(int fp_state) {
    switch (fp_state) {
        case FP_STATE_READY: return WFP_READY;
        case FP_STATE_OVERHEATING: return WFP_OVERHEATING;
        case FP_STATE_OVERHEATING_AGAIN: return WFP_OVERHEATING_AGAIN;
        case FP_STATE_OVERHEATED: return WFP_OVERHEATED;
        case FP_STATE_OVERHEATED_EXIT: return WFP_OVERHEATED_EXIT;
        case FP_STATE_SHOTGUN_ENTER: return WFP_SHOTGUN_ENTER;
        case FP_STATE_SHOTGUN_EXIT_EMPTY: return WFP_SHOTGUN_EXIT_EMPTY;
        case FP_STATE_SHOTGUN_EXIT_FULL: return WFP_SHOTGUN_EXIT_FULL;
        default: return -1;
    }
}

uint32_t weapon_fp_state_sound(unsigned kind, int fp_state) {
    const int slot = weapon_fp_sound_slot(fp_state);
    const wpn_def_t *d = slot < 0 ? NULL : weapon_def_any(kind);
    return d ? d->fp_sound[slot] : WPN_NONE;
}

uint32_t weapon_reload_sound(const weapon_t *w) {
    const wpn_def_t *d = weapon_def(w->kind);
    return d->fp_sound[w->mag == 0 ? WFP_RELOAD_EMPTY : WFP_RELOAD_FULL];
}

static float random_unit(weapon_t *w);

int weapon_shot_directions(weapon_t *w, const float dir[3], int zoomed, float out[][3], int max) {
    const wpn_trigger_def_t *t = weapon_trigger(w->kind, w->last_trigger);
    int n = t && t->projectiles_per_shot > 0 ? t->projectiles_per_shot : 1;
    if (n > max) n = max;
    float error = t ? shz_lerpf(t->error_lo, t->error_hi, w->error) : 0.0f;
    float inner = t ? t->error_inner : 0.0f;
    if (t && (t->flags & WPN_TRIGGER_USE_ERROR_WHEN_UNZOOMED) && zoomed) { error = 0.0f; inner = 0.0f; }
    /* an orthonormal frame around dir: u, w perpendicular to it and to each other */
    shz_vec3_t forward = shz_vec3_init(dir[0], dir[1], dir[2]);
    shz_vec3_t helper = shz_fabsf(dir[2]) < 0.9f ? shz_vec3_init(0, 0, 1) : shz_vec3_init(1, 0, 0);
    shz_vec3_t u = shz_vec3_normalize(shz_vec3_cross(forward, helper)), v = shz_vec3_cross(forward, u);
    for (int i = 0; i < n; i++) {
        float angle = error > inner ? shz_lerpf(inner, error, random_unit(w)) : error;
        shz_sincos_t tilt = shz_sincosf(angle), around = shz_sincosf(6.2831853f * random_unit(w));
        shz_vec3_t side = shz_vec3_add(shz_vec3_scale(u, around.cos), shz_vec3_scale(v, around.sin));
        shz_vec3_t shot = shz_vec3_add(shz_vec3_scale(forward, tilt.cos), shz_vec3_scale(side, tilt.sin));
        out[i][0] = shot.x; out[i][1] = shot.y; out[i][2] = shot.z;
    }
    return n;
}

float weapon_heat(const weapon_t *w) { return w->heat; }
float weapon_battery(const weapon_t *w) { return 1.0f - w->age; }

#if WPN_H2_KINDS
void weapon_sword_hit(weapon_t *w) {
    if (w->kind != WPN_H2_ENERGY_SWORD)
        return;
    w->age = shz_fminf(w->age + WPN_SWORD_BATTERY_PER_HIT, 1.0f);
    if (w->age > WPN_SWORD_EMPTY_AGE)
        w->age = 1.0f;
}

int weapon_sword_empty(const weapon_t *w) {
    return w->kind == WPN_H2_ENERGY_SWORD && w->age >= 1.0f;
}
#endif

static void store_slot(weapon_t *w) {
    weapon_slot_t *s = &w->slots[w->kind];
    s->mag = w->mag; s->reserve = w->reserve; s->heat = w->heat; s->age = w->age; s->overheated = w->overheated;
}

static int finish_reload(weapon_t *w, int fire_held);

/* weapons.c:764 weapon_stop_reload -> :2174 weapon_reset: a reload past its halfway point completes, any other is dropped; the triggers reset. */
static void stop_reload(weapon_t *w) {
    if (w->reload_t > 0 && w->reload_total > 0 && 2.0f * w->reload_t < w->reload_total) finish_reload(w, 1);
    w->reload_t = 0;
}

#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
_Static_assert(sizeof(weapon_machine_t) == 80, "native weapon object state budget");
#define WEAPON_MACHINE_FIELDS(X) \
    X(mag) X(reserve) X(cooldown) X(reload_t) X(kick) X(flash) X(kind) \
    X(heat) X(age) X(rate_of_fire) X(error) X(charge_t) X(recoil_t) X(reload_total) \
    X(seed) X(trigger_state) X(overheated) X(effect_index) X(last_effect) X(last_trigger) \
    X(melee_ticks) X(melee_attack_tick) X(melee_elapsed) X(melee_accum)
void weapon_machine_save(weapon_machine_t *out, const weapon_t *w) {
    dce_memset(out, 0, sizeof *out);
#define SAVE_FIELD(f) out->f = w->f;
    WEAPON_MACHINE_FIELDS(SAVE_FIELD)
#undef SAVE_FIELD
}
void weapon_machine_load(weapon_t *w, const weapon_machine_t *in) {
#define LOAD_FIELD(f) w->f = in->f;
    WEAPON_MACHINE_FIELDS(LOAD_FIELD)
#undef LOAD_FIELD
}
#undef WEAPON_MACHINE_FIELDS
void weapon_machine_put_away(weapon_t *w) {
    /* OpenCE weapon_reset finishes a reload beyond halfway, resets trigger
     * states/timers. Object heat/age/ammunition remain owned by that object. */
    stop_reload(w);
    w->cooldown = w->charge_t = 0.0f;
    w->trigger_state = WPN_TRIGGER_IDLE;
}
void weapon_machine_ready(weapon_t *w) {
    weapon_machine_put_away(w);
    w->kick = w->flash = 0.0f;
    w->melee_ticks = 0; w->melee_accum = 0.0f;
    w->cooldown = (float)weapon_def(w->kind)->fp_ticks[WFP_READY] * TICK;
}

#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
int weapon_select(weapon_t *w, unsigned kind) {
    if (kind >= WPN_TYPES || kind == w->kind || !w->slots[kind].owned) return 0;
#if WPN_H2_FULL
    if (w->off.active) return 0;   /* #530: both hands hold a gun, there is nothing to switch to */
#endif
    stop_reload(w);
    w->melee_ticks = 0; w->melee_accum = 0.0f;
    store_slot(w);
    w->kind = kind;
    const weapon_slot_t *s = &w->slots[kind];
    w->mag = s->mag; w->reserve = s->reserve; w->heat = s->heat; w->age = s->age;
    w->reload_t = 0.0f; w->kick = w->flash = 0.0f; w->charge_t = 0.0f;
    w->rate_of_fire = w->error = 0.0f;
    w->overheated = (uint8_t)s->overheated;   /* put away overheated: still overheated (heat only falls while held, as today) */
    w->trigger_state = WPN_TRIGGER_IDLE; w->last_trigger = 0; w->last_effect = 0;
    /* the weapon is not ready until its first person ready animation is over (weapon_get_first_person_animation_time, slot 10) */
    float ready = (float)weapon_def(kind)->fp_ticks[WFP_READY] * TICK;
    ready = shz_fmaxf(ready, 0.25f);
    if (w->cooldown < ready) w->cooldown = ready;
    return 1;
}

/* ---- two-weapon inventory (units.c MAXIMUM_WEAPONS_PER_UNIT 2) ---- */
int weapon_has(const weapon_t *w, unsigned kind) { return kind < WPN_TYPES && w->slots[kind].owned; }

unsigned weapon_count(const weapon_t *w) {
    unsigned n = 0;
    for (unsigned k = 0; k < WPN_TYPES; k++) n += w->slots[k].owned != 0;
    return n;
}

static int kind_exists(unsigned kind) { return kind < WPN_TYPES && weapon_def(kind)->tag != WPN_NONE; }

/* players.c:4419 unit_should_autopick_weapon: a free slot and a weapon of another definition. */
int weapon_can_autopick(const weapon_t *w, unsigned kind) {
#if WPN_H2_FULL
    if (w->off.active) return 0;   /* #550: both hands full: a walk-over takes no third gun (the swap drops the left gun first, then takes) */
#endif
    return kind_exists(kind) && !weapon_has(w, kind) && weapon_count(w) < MAX_CARRIED;
}

/* units.c:1943 unit_approve_weapon_swap: any weapon the unit does not carry; a carried kind only when it is the one in hand, its
 * battery is used (age > 0) and the pickup's is fresher. */
int weapon_can_swap(const weapon_t *w, unsigned kind, float age) {
    if (!kind_exists(kind) || !weapon_count(w)) return 0;
#if WPN_H2_FULL
    if (weapon_dual_can_swap(w, kind)) return 1;   /* #553: to the free left hand, a carried kind too */
#endif
    if (!weapon_has(w, kind)) return 1;
    return kind == w->kind && w->age > 0.0f && age < w->age;
}

#if WPN_H2_FULL
/* ---- #530 dual wield ---- */
int weapon_dual_kind(unsigned kind) { return kind == WPN_H2_MAGNUM || kind == WPN_H2_SMG || kind == WPN_H2_NEEDLER || kind == WPN_H2_PLASMA_PISTOL || kind == WPN_H2_PLASMA_RIFLE; }   /* the guns whose graph has the dual clips (Halo 2 weapon flag bit 22) */
int weapon_dual_active(const weapon_t *w) { return w->off.active != 0; }
/* #553: unit_object_type.cpp function_cd7b0 (retail 0xcd7b0): a unit has two hands and two more slots; the second hand takes a dual gun whenever the first hand holds one, so a holstered weapon
 * stays. Only the swap button takes the left hand, with or without a weapon holstered; a
 * walk-over never does, as in Halo 2 (which button Halo 2 uses is not in the decomp:
 * UNVERIFIED). */
int weapon_dual_can_swap(const weapon_t *w, unsigned kind) {
    return kind_exists(kind) && weapon_dual_kind(kind) && !w->off.active && w->slots[w->kind].owned && weapon_dual_kind(w->kind);
}

static weapon_t off_work;   /* the left gun lent as a weapon_t (weapon_off_begin) */
static void off_give(weapon_t *w, unsigned kind, int loaded, int reserve, float age) {
    const wpn_def_t *d = weapon_def(kind);
    weapon_off_t *o = &w->off;
    dce_memset(o, 0, sizeof(*o));
    o->active = 1; o->kind = (uint8_t)kind;
    if (has_magazine(kind)) {
        o->mag = loaded < 0 ? 0 : loaded > d->rounds_loaded_maximum ? d->rounds_loaded_maximum : loaded;
        o->reserve = reserve < 0 ? 0 : reserve > d->rounds_total_maximum ? d->rounds_total_maximum : reserve;
    }
    o->age = shz_saturatef(age);
    o->cooldown = shz_fmaxf((float)d->fp_ticks[WFP_READY] * TICK, 0.25f);   /* not ready until its ready animation is over, as weapon_select */
    o->seed = (w->seed ^ (0x85ebca6bu * (kind + 1u))) | 1u;
}
weapon_t *weapon_off_begin(weapon_t *w) {
    const weapon_off_t *o = &w->off;
    if (!o->active) return NULL;
    weapon_t *s = &off_work;
    dce_memset(s, 0, sizeof(*s));
    for (int i = 0; i < WPN_IMPACTS; i++) s->impacts[i].age = 1e9f;
    s->kind = o->kind; s->mag = o->mag; s->reserve = o->reserve; s->cooldown = o->cooldown; s->reload_t = o->reload_t;
    s->kick = o->kick; s->flash = o->flash; s->heat = o->heat; s->age = o->age; s->rate_of_fire = o->rate_of_fire; s->error = o->error;
    s->charge_t = o->charge_t; s->recoil_t = o->recoil_t; s->reload_total = o->reload_total; s->seed = o->seed;
    s->trigger_state = o->trigger_state; s->overheated = o->overheated; s->effect_index = o->effect_index; s->last_effect = o->last_effect;
    s->last_trigger = o->last_trigger; s->burst_left = o->burst_left;
    s->slots[o->kind].owned = 1;
    return s;
}
void weapon_off_end(weapon_t *w) {
    weapon_off_t *o = &w->off;
    const weapon_t *s = &off_work;
    if (!o->active) return;
    o->mag = s->mag; o->reserve = s->reserve; o->cooldown = s->cooldown; o->reload_t = s->reload_t; o->kick = s->kick; o->flash = s->flash;
    o->heat = s->heat; o->age = s->age; o->rate_of_fire = s->rate_of_fire; o->error = s->error; o->charge_t = s->charge_t;
    o->recoil_t = s->recoil_t; o->reload_total = s->reload_total; o->seed = s->seed;
    o->trigger_state = s->trigger_state; o->overheated = s->overheated; o->effect_index = s->effect_index; o->last_effect = s->last_effect;
    o->last_trigger = s->last_trigger; o->burst_left = s->burst_left;
}
/* Halo 2 reloads a hand on its own request (unknown_0a76b0.cpp function_e7280: types 0/1 the first hand, 10/11 the second); which button asks which hand is not in the decomp, so the one reload
 * button goes to the hand whose magazine holds the smaller share of its capacity (UNVERIFIED, tie: the right hand). A hand with no reserve cannot reload and is skipped. */
int weapon_dual_reload_hand(const weapon_t *w) {
    if (!w->off.active) return 0;
    const int main_ok = has_magazine(w->kind) && w->reserve > 0 && w->mag < weapon_def(w->kind)->rounds_loaded_maximum && w->reload_t <= 0;
    const int off_ok = has_magazine(w->off.kind) && w->off.reserve > 0 && w->off.mag < weapon_def(w->off.kind)->rounds_loaded_maximum && w->off.reload_t <= 0;
    if (!off_ok) return 0;
    if (!main_ok) return 1;
    return w->off.mag * weapon_def(w->kind)->rounds_loaded_maximum < w->mag * weapon_def(w->off.kind)->rounds_loaded_maximum;
}
/* The left gun leaves the hand: its values for the drop (the left hand is dropped first, UNVERIFIED in the decomp). */
static int off_drop(weapon_t *w, unsigned *kind, int *loaded, int *reserve, float *age) {
    if (kind) *kind = w->off.kind;
    if (loaded) *loaded = w->off.mag;
    if (reserve) *reserve = w->off.reserve;
    if (age) *age = w->off.age;
    const int fireable = w->off.age < 1.0f;
    dce_memset(&w->off, 0, sizeof(w->off));
    return fireable;
}
#endif

#if WPN_H2_KINDS
/* What a walk-over pickup of `kind` brings and whether the kind counts as carried (level.c,
 * remote humans): the autopick and carried tests. A walk-over never fills the left hand, so a
 * second gun of a kind in hand gives its rounds only. */
unsigned weapon_room_weapon(const weapon_t *w, unsigned kind) {
    return weapon_can_autopick(w, kind) ? weapon_pickup_room(w, kind) : 0;
}
int weapon_room_carried(const weapon_t *w, unsigned kind) {
#if WPN_H2_FULL
    if (kind < WPN_TYPES && w->off.active && w->off.kind == kind) return 1;
#endif
    return weapon_has(w, kind);
}
#endif

/* A pickup into a free slot, in hand when it is the only weapon. */
static int take_slot(weapon_t *w, unsigned kind, int loaded, int reserve, float age) {
    if (!weapon_can_autopick(w, kind)) return 0;
    const wpn_def_t *d = weapon_def(kind);
    weapon_slot_t *s = &w->slots[kind];
    dce_memset(s, 0, sizeof(*s));
    s->owned = 1;
    if (has_magazine(kind)) {
        s->mag = loaded < 0 ? 0 : loaded > d->rounds_loaded_maximum ? d->rounds_loaded_maximum : loaded;
        s->reserve = reserve < 0 ? 0 : reserve > d->rounds_total_maximum ? d->rounds_total_maximum : reserve;
    }
    s->age = shz_saturatef(age);
    if (weapon_count(w) == 1) {   /* the only weapon: nothing to put away, it is in hand */
        w->kind = kind; w->mag = s->mag; w->reserve = s->reserve; w->heat = 0.0f; w->age = s->age; w->overheated = 0;
        w->reload_t = w->charge_t = 0.0f; w->trigger_state = WPN_TRIGGER_IDLE; w->melee_ticks = 0;
        return 1;
    }
    weapon_select(w, kind);   /* units.c:8505 mode "starting": the new weapon is the one in hand */
    return 1;
}

int weapon_take(weapon_t *w, unsigned kind, int loaded, int reserve, float age) {
#if WPN_H2_FULL
    /* the swap button and a buy: a dual gun goes to the free left hand */
    if (weapon_dual_can_swap(w, kind)) {
        off_give(w, kind, loaded, reserve, age);
        return 1;
    }
#endif
    return take_slot(w, kind, loaded, reserve, age);
}
#if WPN_H2_KINDS
int weapon_take_walk(weapon_t *w, unsigned kind, int loaded, int reserve, float age) {
    return take_slot(w, kind, loaded, reserve, age);
}
#endif

int weapon_drop_current(weapon_t *w, unsigned *kind, int *loaded, int *reserve, float *age) {
#if WPN_H2_FULL
    if (w->off.active) return off_drop(w, kind, loaded, reserve, age);
#endif
    if (weapon_count(w) < 2) return -1;   /* the only weapon stays (players.c:3884 swaps one for another) */
    store_slot(w);
    unsigned dropped = w->kind;
    const weapon_slot_t *s = &w->slots[dropped];
    if (kind) *kind = dropped;
    if (loaded) *loaded = s->mag;
    if (reserve) *reserve = s->reserve;
    if (age) *age = s->age;
    int fireable = s->age < 1.0f;   /* weapons.c:1464 weapon_can_be_fired: a spent battery is deleted (units.c:7801) */
    for (unsigned k = 0; k < WPN_TYPES; k++) if (k != dropped && w->slots[k].owned) { weapon_select(w, k); break; }
    w->slots[dropped].owned = 0;
    return fireable;
}

/* players.c :4321-4362 + units.c:1943: a unit with ONE weapon may swap it for the same kind with a fresher battery; the held weapon is dropped whole (the swap then takes the
 * pickup, weapon_take puts it in hand). Returns what weapon_drop_current returns (1 drop it, 0 a spent battery is deleted), -1 unless exactly one weapon is carried. */
int weapon_drop_last(weapon_t *w, unsigned *kind, int *loaded, int *reserve, float *age) {
#if WPN_H2_FULL
    if (w->off.active) return off_drop(w, kind, loaded, reserve, age);
#endif
    if (weapon_count(w) != 1) return -1;
    store_slot(w);
    unsigned dropped = w->kind;
    const weapon_slot_t *s = &w->slots[dropped];
    if (kind) *kind = dropped;
    if (loaded) *loaded = s->mag;
    if (reserve) *reserve = s->reserve;
    if (age) *age = s->age;
    int fireable = s->age < 1.0f;
    w->slots[dropped].owned = 0;
    return fireable;
}

void weapon_refill(weapon_t *w) {
    for (unsigned k = 0; k < WPN_TYPES; k++) {
        weapon_slot_t *s = &w->slots[k];
        if (!s->owned) continue;
        const wpn_def_t *d = weapon_def(k);
        if (has_magazine(k)) { s->mag = d->rounds_loaded_maximum; s->reserve = d->rounds_total_maximum; }
        s->heat = s->age = 0.0f; s->overheated = 0;
    }
    const wpn_def_t *d = weapon_def(w->kind);
    if (has_magazine(w->kind)) { w->mag = d->rounds_loaded_maximum; w->reserve = d->rounds_total_maximum; }
    w->heat = w->age = 0.0f; w->overheated = 0;
#if WPN_H2_FULL
    if (w->off.active) {
        const wpn_def_t *od = weapon_def(w->off.kind);
        if (has_magazine(w->off.kind)) { w->off.mag = od->rounds_loaded_maximum; w->off.reserve = od->rounds_total_maximum; }
        w->off.heat = w->off.age = 0.0f; w->off.overheated = 0;
    }
#endif
}

int weapon_switch(weapon_t *w) {
#if WPN_H2_FULL
    if (w->off.active) return 0;   /* #530: both hands are full */
#endif
    for (unsigned step = 1; step < WPN_TYPES; step++)   /* the next owned weapon */
        if (weapon_select(w, (w->kind + step) % WPN_TYPES)) return 1;
    return 0;
}

/* BANDANNA (GitHub #33; Halo: DCE DEPARTURE, default OFF, single-player campaign only, level.c skull_frame): no weapon runs dry. Once a frame every carried gun's reserve is put back to its
 * maximum and a battery weapon's age to 0, so the magazine still empties and the reload still plays (weapons.c:1536 finish_reload, unchanged), it just never finds the reserve short. The
 * heat (the plasma weapons' overheat) is a rate limit, not ammunition, and stays. Cost: one pass over WPN_TYPES a frame, no state. */
void weapon_bandanna_refill(weapon_t *w) {
    for (unsigned k = 0; k < WPN_TYPES; k++) {
        const int active = k == w->kind;
        if (!w->slots[k].owned) continue;   /* as weapon_ammo_room: the active gun is owned too */
        if (has_magazine(k)) {
            int *reserve = active ? &w->reserve : &w->slots[k].reserve;
            const int cap = weapon_def(k)->rounds_total_maximum;
            if (*reserve < cap) *reserve = cap;
        } else {
            float *age = active ? &w->age : &w->slots[k].age;
            *age = 0.0f;
        }
    }
}

unsigned weapon_ammo_room(const weapon_t *w, unsigned kind) {
#if WPN_H2_FULL
    if (kind < WPN_TYPES && w->off.active && w->off.kind == kind && kind != w->kind && has_magazine(kind)) {   /* #530: the rounds of the gun in the left hand (the same kind as the right hand's: the right hand's) */
        const int cap = weapon_def(kind)->rounds_total_maximum;
        return w->off.reserve < cap ? (unsigned)(cap - w->off.reserve) : 0;
    }
#endif
    if (kind >= WPN_TYPES || !w->slots[kind].owned || !has_magazine(kind)) return 0;
    int reserve = kind == w->kind ? w->reserve : w->slots[kind].reserve, cap = weapon_def(kind)->rounds_total_maximum;
    return reserve < cap ? (unsigned)(cap - reserve) : 0;
}

unsigned weapon_pickup_room(const weapon_t *w, unsigned kind) {
    if (kind >= WPN_TYPES) return 0;
    if (w->slots[kind].owned) return weapon_ammo_room(w, kind);
    if (!weapon_can_autopick(w, kind)) return 0;   /* two carried: the swap prompt handles it (level.c) */
    if (!has_magazine(kind)) return 1;   /* a battery weapon: the weapon itself */
    const wpn_def_t *d = weapon_def(kind);
    return (unsigned)(d->rounds_loaded_maximum + d->rounds_total_maximum);
}

unsigned weapon_add_ammo(weapon_t *w, unsigned kind, unsigned rounds) {
    unsigned room = weapon_ammo_room(w, kind);
    if (rounds > room) rounds = room;
    if (!rounds) return 0;
#if WPN_H2_FULL
    if (w->off.active && w->off.kind == kind && kind != w->kind) { w->off.reserve += (int)rounds; return rounds; }
#endif
    if (kind == w->kind) w->reserve += (int)rounds;
    else w->slots[kind].reserve += (int)rounds;
    return rounds;
}

unsigned weapon_give(weapon_t *w, unsigned kind, unsigned rounds) {
    if (!kind_exists(kind)) return 0;
    if (w->slots[kind].owned) return weapon_add_ammo(w, kind, rounds);
    if (!weapon_can_autopick(w, kind)) return 0;   /* two weapons at most */
    weapon_slot_t *s = &w->slots[kind];
    s->owned = 1; s->heat = 0.0f; s->age = 0.0f; s->mag = s->reserve = s->overheated = 0;
    if (!has_magazine(kind)) {   /* weapons.c:852 weapon_new: a fresh battery */
        if (kind == w->kind) { w->mag = w->reserve = 0; w->heat = w->age = 0.0f; }
        return 1;
    }
    unsigned cap = (unsigned)weapon_def(kind)->rounds_loaded_maximum;
    unsigned magazine = rounds < cap ? rounds : cap;
    s->mag = (int)magazine;
    if (kind == w->kind) { w->mag = (int)magazine; w->reserve = 0; }
    return magazine + weapon_add_ammo(w, kind, rounds - magazine);
}

/* players.c:4648 create_weapon writes rounds_loaded and rounds_total raw, with no clamp to the tag's maximum (a50 sniper 4/64 where the pickup
 * cap is 24, a10 bridge0 pistol 6/48). Only the starting profile (level.c give_starting_profile / give_start_profile) calls this; every pickup
 * goes through weapon_give / weapon_add_ammo and keeps the cap. A weapon already held gets loaded + reserved added to its reserve, uncapped:
 * DEPARTURE (OpenCE makes a second weapon object, units.c:8455; the port has one slot per kind). */
unsigned weapon_give_raw(weapon_t *w, unsigned kind, unsigned loaded, unsigned reserved) {
    if (!kind_exists(kind)) return 0;
    if (w->slots[kind].owned) {
        if (!has_magazine(kind)) return 0;
        if (kind == w->kind) w->reserve += (int)(loaded + reserved); else w->slots[kind].reserve += (int)(loaded + reserved);
        return loaded + reserved;
    }
    if (!weapon_can_autopick(w, kind)) return 0;   /* two weapons at most */
    weapon_give(w, kind, 0);   /* claims the slot (a battery weapon starts fresh); the rounds follow below */
    if (!w->slots[kind].owned) return 0;
    if (!has_magazine(kind)) return 1;
    w->slots[kind].mag = (int)loaded; w->slots[kind].reserve = (int)reserved;
    if (kind == w->kind) { w->mag = (int)loaded; w->reserve = (int)reserved; }
    return loaded + reserved;
}

void weapon_init(weapon_t *w) {
    dce_memset(w, 0, sizeof(*w));
    w->mag = WPN_MAG;
    w->reserve = WPN_RESERVE;
    w->slots[WPN_PISTOL].owned = 1;
    w->seed = 0x9e3779b9u;
    for (int i = 0; i < WPN_IMPACTS; i++)
        w->impacts[i].age = 1e9f;
}

/* ---- triggers ---- */
static float random_unit(weapon_t *w) {   /* xorshift32 */
    uint32_t x = w->seed ? w->seed : 1u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    w->seed = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

static void ramp(float *value, float per_tick, float dt) {
    *value = shz_fmaf(per_tick * 30.0f, dt, *value);
    *value = shz_saturatef(*value);
}

#define WPN_TYPE_SHOTGUN 1   /* weapon_definitions.h weapon type */
#if WPN_H2_KINDS
#define WPN_H2_SMG_RELOAD_TICKS 45   /* 1.5 s at 30 Hz: matches the SMG reload animation */
#endif

/* initial: the player's reload command, not a chained cycle (weapons.c:1725 `unknown`). */
static int start_reload(weapon_t *w, int initial) {
    const wpn_def_t *d = weapon_def(w->kind);
    int ticks = d->fp_ticks[WFP_RELOAD_EMPTY];   /* weapons.c:1750: the timer is always the reload-while-empty length */
    /* weapons.c:1531-1578 a shotgun's first cycle plays the enter animation, every chained one the shell animation */
    if (d->type == WPN_TYPE_SHOTGUN)
        ticks = initial && d->fp_ticks[WFP_SHOTGUN_ENTER] > 1 ? d->fp_ticks[WFP_SHOTGUN_ENTER] : d->fp_ticks[WFP_RELOAD_EMPTY];
    if (ticks <= 1) ticks = 67;   /* no first person reload animation: the pistol's */
#if DCE_MULTIPLAYER && WPN_H2_KINDS
    if (w->kind == WPN_H2_SMG && ticks > WPN_H2_SMG_RELOAD_TICKS)
        ticks = WPN_H2_SMG_RELOAD_TICKS;
#endif
    /* weapons.c:1363: the timer is the reload animation's length; finish_reload runs when state_timer - 1 reaches 0 */
    w->reload_total = w->reload_t = (float)(ticks - 1) * TICK;
    w->trigger_state = WPN_TRIGGER_IDLE;
#if WPN_H2_KINDS
    w->burst_left = 0;   /* a burst the reload cuts off is over */
#endif
    return WPN_EV_RELOAD;
}

/* weapons.c:1536 weapon_magazine_finish_reload: rounds reloaded per reload, out of the reserve; then, with rounds left to load, the
 * magazine not "wastes rounds" (flag 0) and no trigger held, the next cycle starts (a shotgun loads one shell per cycle). */
static int finish_reload(weapon_t *w, int fire_held) {
    const wpn_def_t *d = weapon_def(w->kind);
    int take = d->rounds_loaded_maximum - w->mag, per = d->rounds_reloaded > 0 ? d->rounds_reloaded : d->rounds_loaded_maximum;
    if (take > per) take = per;
    if (take > w->reserve) take = w->reserve;
    w->mag += take;
    w->reserve -= take;
    if (w->reserve > 0 && w->mag < d->rounds_loaded_maximum && !(d->magazine_flags & 1u) && !fire_held)
        return start_reload(w, 0);
    return 0;
}

static void impact(weapon_t *w, const float eye[3], const float dir[3], float range, int *ev) {
    const shz_vec3_t tip = shz_vec3_add(shz_vec3_init(eye[0], eye[1], eye[2]), shz_vec3_scale(shz_vec3_init(dir[0], dir[1], dir[2]), range));
    float end[3] = { tip.x, tip.y, tip.z };
    coll_trace_t t;
    if (!coll_trace(eye, end, 0.0f, &t)) return;
    wpn_impact *im = &w->impacts[w->next_impact];
    w->next_impact = (w->next_impact + 1) % WPN_IMPACTS;
    for (int k = 0; k < 3; k++) {
        im->pos[k] = shz_fmaf(t.normal[k], 0.01f, shz_fmaf(dir[k] * range, t.fraction, eye[k]));
        im->normal[k] = t.normal[k];
    }
    im->age = 0;
    *ev |= WPN_EV_HIT;
}

/* weapons.c:2648 weapon_trigger_fire for one trigger. */
static int fire(weapon_t *w, unsigned trigger, const float eye[3], const float dir[3]) {
    const wpn_def_t *d = weapon_def(w->kind);
    const wpn_trigger_def_t *t = weapon_trigger(w->kind, trigger);
    if (!t) return 0;
    int ev = 0, magazine = t->magazine >= 0 && d->rounds_loaded_maximum > 0;
    if ((d->flags & WPN_FLAG_CANNOT_FIRE_AT_MAXIMUM_AGE) && w->age >= 1.0f) {   /* weapons.c:2677-2679 the age gate leaves fired FALSE: the empty effect (the plasma weapons' overheat sound) and the trigger locks (:2843) */
        w->trigger_state = WPN_TRIGGER_LOCKED;
        return WPN_EV_DRY;
    }
    if (magazine && w->mag < (t->rounds_per_shot > 0 ? t->rounds_per_shot : 1) && !(t->flags & WPN_TRIGGER_PARTIAL_AMMUNITION)) {
        w->trigger_state = WPN_TRIGGER_LOCKED;   /* :2727 the empty effect, :2843 locked until the trigger is let go */
        return WPN_EV_DRY;
    }
    if (magazine) { w->mag -= t->rounds_per_shot > 0 ? t->rounds_per_shot : 1; if (w->mag < 0) w->mag = 0; }
    w->heat = shz_fminf(w->heat + t->heat_per_round, 1.0f);
    w->age = shz_fminf(w->age + t->age_per_round, 1.0f);
    unsigned effects = t->effect_count ? (t->effect_count < 2 ? t->effect_count : 2) : 1;
    w->last_effect = (t->flags & WPN_TRIGGER_RANDOM_EFFECTS) ? (uint8_t)((unsigned)(random_unit(w) * (float)effects) % effects)
                                                            : (uint8_t)(w->effect_index % effects);
    w->effect_index = (uint8_t)((w->effect_index + 1) % effects);
    w->last_trigger = (uint8_t)trigger;
    /* :2700 misfire chance past the age where misfires start */
    int misfired = 0;
    if (d->age_misfire_chance > 0.0f && w->age > d->age_misfire_start && d->age_misfire_start < 1.0f)
        misfired = random_unit(w) < shz_divf((w->age - d->age_misfire_start) * d->age_misfire_chance, 1.0f - d->age_misfire_start);
    /* weapon_trigger_can_fire_again: the next shot after 30 / rate of fire ticks, longer with age */
    float rof = shz_lerpf(t->rof_initial, t->rof_final, w->rate_of_fire), ticks = rof > 0.0001f ? 30.0f / rof : 0.0f;
    if (d->age_rof_penalty > 0.0f) ticks *= shz_fmaf(w->age, d->age_rof_penalty, 1.0f);
    w->cooldown = ticks > 0.0f ? shz_ceilf(ticks - 0.0001f) * TICK : 0.0f;
    w->recoil_t = (float)d->recoil_ticks * TICK;
    if (d->heat_overheated > 0.0f && w->heat >= d->heat_overheated) {   /* weapon_update :3077: overheated until the heat recovers */
        w->overheated = 1;
        ev |= WPN_EV_OVERHEAT;
    }
    if (misfired) return ev | WPN_EV_MISFIRE;
    w->kick = 1.0f; w->flash = 1.0f;
    ev |= trigger ? WPN_EV_FIRE2 : WPN_EV_FIRE;
    if (t->hitscan) impact(w, eye, dir, weapon_range(w), &ev);
    return ev;
}

float weapon_overcharged(const weapon_t *w) {
    const wpn_trigger_def_t *t0 = weapon_trigger(w->kind, 0);
    if (!t0 || w->trigger_state != WPN_TRIGGER_CHARGED || t0->charged_ticks == 0) return 0.0f;
    const float total = (float)t0->charged_ticks * TICK, f = 1.0f - w->charge_t / total;   /* weapons.c:3411 */
    return shz_saturatef(f);
}

int weapon_update(weapon_t *w, float dt, int fire_held, int reload_pressed, const float eye[3], const float dir[3]) {
    const wpn_def_t *d = weapon_def(w->kind);
    const wpn_trigger_def_t *t0 = weapon_trigger(w->kind, 0);
    int ev = 0;
    if (w->melee_ticks > 0) fire_held = 0;   /* units.c:6047 a melee swing sets the weapon's user busy bit: weapons.c:3181 no trigger is down */
#if WPN_H2_KINDS
    if (fire_held && w->kind >= WPN_CE_TYPES && w->kind < WPN_TYPES) {   /* #530: a melee-only Halo 2 weapon (the energy sword): its trigger is the strike */
        const wpn_h2_t *h2 = weapon_h2(w->kind);
        if (h2 && h2->fire_mode == WPN_H2_MELEE) { weapon_melee_begin(w, 0); fire_held = 0; }
    }
#endif
    for (int i = 0; i < WPN_IMPACTS; i++)
        w->impacts[i].age += dt;
    w->kick = shz_fmaxf(w->kick - 8.0f * dt, 0.0f);
    w->flash = shz_fmaxf(w->flash - 14.0f * dt, 0.0f);
    if (w->cooldown > 0) {
        w->cooldown -= dt;
        /* Frame time is floating-point; source tick boundaries must not drift
         * one rendered frame late from a few ulps of subtraction error. */
        if (w->cooldown < 0.000001f) w->cooldown = 0;
    }
    if (w->recoil_t > 0) { w->recoil_t -= dt; if (w->recoil_t < 0.000001f) w->recoil_t = 0; }
    /* weapons.c:3142: heat falls every tick, except while a charged shot is held (overcharged != 0) */
    if (w->heat > 0.0f && d->heat_loss_per_second > 0.0f && !(w->trigger_state == WPN_TRIGGER_CHARGED && fire_held)) {
        w->heat = shz_fmaxf(w->heat - d->heat_loss_per_second * (1.0f - w->age * d->age_heat_recovery_penalty) * dt, 0.0f);
    }
    if (w->overheated && w->heat < d->heat_recovery) w->overheated = 0;
    if (t0) {   /* weapons.c:3482 the trigger's rate of fire and error ramp while it is held */
        ramp(&w->rate_of_fire, fire_held ? t0->rof_accel : -t0->rof_decel, dt);
        ramp(&w->error, fire_held || w->cooldown > 0 ? t0->error_accel : -t0->error_decel, dt);   /* :3455-3470: the error also climbs while the trigger recovers from a shot */
    }
    if (w->reload_t > 0) {
        w->reload_t -= dt;
        if (w->reload_t <= 0.000001f) {
            w->reload_t = 0;
            ev |= finish_reload(w, fire_held);
        }
        return ev;
    }
    if (has_magazine(w->kind) && w->reserve > 0) {
        if (reload_pressed && w->mag < d->rounds_loaded_maximum) return ev | start_reload(w, 1);
        /* weapons.c:3334 an empty magazine reloads on its own once the weapon is idle (after the recoil) */
        if (w->mag == 0 && w->recoil_t <= 0) return ev | start_reload(w, 1);
    }
    if (!t0) return ev;
#if WPN_H2_KINDS
    const wpn_h2_t *h2 = weapon_h2(w->kind);
    if (w->burst_left) {   /* the rest of a Halo 2 burst runs on at the trigger's rate of fire whether or not the trigger is held; an empty magazine or an overheat ends it */
        if (w->mag <= 0 || w->overheated) w->burst_left = 0;
        else if (w->cooldown <= 0) {
            ev |= fire(w, 0, eye, dir);
            if (!(ev & WPN_EV_FIRE) || --w->burst_left == 0) { w->burst_left = 0; if (h2) w->cooldown = (float)h2->recovery_ticks * TICK; }
        }
        return ev;
    }
#endif
    switch (w->trigger_state) {
        case WPN_TRIGGER_LOCKED:
            if (!fire_held) w->trigger_state = WPN_TRIGGER_IDLE;
            return ev;
        case WPN_TRIGGER_CHARGING:   /* weapons.c:3382 let go early: trigger 0 fires; held through: charged */
            if (!fire_held) { w->trigger_state = WPN_TRIGGER_IDLE; return ev | fire(w, 0, eye, dir); }
            w->charge_t -= dt;
            if (w->charge_t <= 0.000001f) {
                w->trigger_state = WPN_TRIGGER_CHARGED;
                w->charge_t = (float)t0->charged_ticks * TICK;
                ev |= WPN_EV_CHARGED;
            }
            return ev;
        case WPN_TRIGGER_CHARGED:    /* :3350 release fires the second trigger (weapon_trigger_release_charge) */
            if (fire_held) {
                if (w->charge_t > 0) w->charge_t -= dt;
                if (w->charge_t > 0 || t0->overcharged_action != 2) return ev;   /* overcharged: only `fire` releases (:2995) */
            }
            w->trigger_state = WPN_TRIGGER_IDLE;
            w->rate_of_fire = 0.0f;
            return ev | fire(w, d->trigger_count > 1 ? 1 : 0, eye, dir);
        default: break;
    }
    if (!fire_held || w->cooldown > 0 || w->overheated) return ev;
    if ((t0->flags & WPN_TRIGGER_LATCHED) && w->trigger_state == WPN_TRIGGER_LOCKED) return ev;
    /* weapons.c:2961 weapon_trigger_begin_firing: a charging trigger of a two-trigger weapon charges first and fires nothing */
    if (t0->charging_ticks > 0 && d->trigger_count > 1 &&
        !((d->flags & WPN_FLAG_CANNOT_FIRE_AT_MAXIMUM_AGE) && w->age >= 1.0f)) {
        w->trigger_state = WPN_TRIGGER_CHARGING;
        w->charge_t = (float)t0->charging_ticks * TICK;
        return ev | WPN_EV_CHARGING;
    }
    ev |= fire(w, 0, eye, dir);
    if ((t0->flags & WPN_TRIGGER_LATCHED) && (ev & WPN_EV_FIRE)) w->trigger_state = WPN_TRIGGER_LOCKED;
#if WPN_H2_KINDS
    if ((ev & WPN_EV_FIRE) && h2 && h2->fire_mode == WPN_H2_BURST) {   /* the first round of a burst: the others follow, then the recovery */
        if (h2->burst_shots > 1) w->burst_left = (uint8_t)(h2->burst_shots - 1);
        else w->cooldown = (float)h2->recovery_ticks * TICK;
    }
    if ((ev & WPN_EV_FIRE) && h2 && h2->fire_mode == WPN_H2_SEMI && (float)h2->recovery_ticks * TICK > w->cooldown)   /* #530: a semi gun has no rate of fire; the barrel's recovery is the wait before the next press counts */
        w->cooldown = (float)h2->recovery_ticks * TICK;
#endif
    return ev;
}

float weapon_lowered(const weapon_t *w) {
    if (w->reload_t <= 0 || w->reload_total <= 0)
        return 0;
    float p = 1.0f - shz_divf(w->reload_t, w->reload_total);   /* 0..1 through the reload */
    return shz_fminf(shz_fminf(p, 1.0f - p) * 4.0f, 1.0f);   /* = p / 0.25 below 0.25, (1 - p) / 0.25 above 0.75, else 1 (exact for every p) */
}

/* ---- melee (bipeds.c:4348 the player's swing) ---- */
int weapon_melee_busy(const weapon_t *w) { return w->melee_ticks > 0; }

#if WPN_H2_KINDS
void weapon_melee_set_blow(weapon_t *w, int elapsed) {
    const int remaining = w->melee_ticks - (elapsed - w->melee_elapsed);
    if (w->melee_ticks > 0 && remaining > 0 && remaining <= w->melee_ticks)
        w->melee_attack_tick = (int16_t)remaining;
}
#endif

/* The swing of `m` (a carried object's own melee, weapons ball melee: its fp animation frames and key frame; the gun's flags and triggers do not gate it) or, when m is NULL, the weapon's own. */
static int melee_begin(weapon_t *w, int zoomed, const wpn_melee_t *own) {
    const wpn_def_t *d = weapon_def(w->kind);
    const wpn_melee_t *m = own ? own : weapon_melee(w->kind);
    if (w->melee_ticks > 0 || zoomed || m->fp_ticks == 0) return 0;
#if WPN_H2_KINDS
    if (!own && weapon_sword_empty(w)) return 0;   /* a spent blade cannot strike */
#endif
    if (!own && ((d->flags & WPN_FLAG_PREVENTS_MELEE) || w->trigger_state == WPN_TRIGGER_CHARGING || w->trigger_state == WPN_TRIGGER_CHARGED)) return 0;   /* :821 */
    stop_reload(w);
    w->trigger_state = WPN_TRIGGER_IDLE; w->charge_t = 0.0f;   /* weapon_reset: the triggers go back to uninitialized */
    int ticks = m->fp_ticks, attack = ticks - m->key_frame, speedup = ticks >> 2;   /* :4389-4404 a quarter of the animation is cut */
    w->melee_ticks = (int16_t)(ticks - speedup);
    w->melee_attack_tick = (int16_t)(attack - speedup);
    w->melee_elapsed = 0; w->melee_accum = 0.0f;
    return 1;
}
int weapon_melee_begin(weapon_t *w, int zoomed) { return melee_begin(w, zoomed, NULL); }
int weapon_melee_begin_with(weapon_t *w, int zoomed, const wpn_melee_t *m) { return melee_begin(w, zoomed, m); }

int weapon_melee_update(weapon_t *w, float dt) {
    int ev = 0;
    if (w->melee_ticks <= 0) { w->melee_accum = 0.0f; return 0; }
    const wpn_melee_t *m = weapon_melee(w->kind);
    w->melee_accum += dt;
    w->melee_accum = shz_fminf(w->melee_accum, 0.25f);
    while (w->melee_accum >= TICK && w->melee_ticks > 0) {   /* :4408 the blow lands on the tick the counter reaches the attack tick */
        w->melee_accum -= TICK;
        if (w->melee_ticks == w->melee_attack_tick) ev |= WPN_MELEE_HIT;
        if (m->anim_sound != WPN_NONE && w->melee_elapsed == m->sound_frame) ev |= WPN_MELEE_SOUND;
        w->melee_ticks--; w->melee_elapsed++;
    }
    return ev;
}

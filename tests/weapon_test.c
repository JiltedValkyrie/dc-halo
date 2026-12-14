/* Host test for src/weapon.c:  gcc -Dmemalign\(a,n\)=malloc\(n\) -Isrc tests/weapon_test.c src/weapon.c src/collision.c -lm
 * ./weapon_test [assets_build/a10/bsp/a10a.dcc [assets_build/a10/weapons.bin]]
 * Without weapons.bin the built-in a10 pistol and rifle are tested; with it, the file must match them and the plasma weapons
 * follow OpenCE items/weapons.c (heat, battery, charging). */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "collision.h"
#include "weapon.h"
#include "fp_weapon.h"

static int failures, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
#define TICK (1.0f / 30.0f)

static float eye[3] = { -55.4303f, 0.79953f, 0.60100f }, dir[3] = { -1, 0, 0 };   /* ray 0 of collision_test: wall about 3.6 wu away */

static int step(weapon_t *w, int held) { return weapon_update(w, TICK, held, 0, eye, dir); }

static void magazine_weapons(void) {
    weapon_t w;
    weapon_init(&w);
    int ev = weapon_update(&w, 0.016f, 1, 0, eye, dir);
    CHECK((ev & WPN_EV_FIRE) && (ev & WPN_EV_HIT), "first shot should fire and hit (ev=%d)", ev);
    CHECK(w.mag == WPN_MAG - 1, "mag %d", w.mag);
    float dx = w.impacts[0].pos[0] - eye[0];
    printf("impact %.2f wu away, normal %.2f %.2f %.2f\n", -dx, w.impacts[0].normal[0], w.impacts[0].normal[1], w.impacts[0].normal[2]);
    CHECK(dx < -1.0f && dx > -20.0f, "impact distance");
    CHECK(!(weapon_update(&w, 0.016f, 1, 0, eye, dir) & WPN_EV_FIRE), "fired inside the fire interval");
    weapon_init(&w);
    CHECK(step(&w, 1) & WPN_EV_FIRE, "pistol should fire on first source tick");
    for (int tick = 1; tick < 9; tick++)
        CHECK(!(step(&w, 1) & WPN_EV_FIRE), "pistol fired before source 9-tick gate at tick %d", tick);
    CHECK(step(&w, 1) & WPN_EV_FIRE, "pistol should fire again on source tick 9");
    int shots = 2;
    for (int i = 0; i < 1200; i++)
        shots += (weapon_update(&w, 0.05f, 1, 0, eye, dir) & WPN_EV_FIRE) != 0;
    printf("shots fired in 60 s holding fire: %d (mag %d reserve %d)\n", shots, w.mag, w.reserve);
    CHECK(shots == WPN_MAG + WPN_RESERVE, "expected %d shots, got %d", WPN_MAG + WPN_RESERVE, shots);
    CHECK(!(weapon_update(&w, 0.5f, 1, 0, eye, dir) & WPN_EV_DRY), "one dry fire per trigger pull (:2843 locked)");
    weapon_update(&w, TICK, 0, 0, eye, dir);
    CHECK(weapon_update(&w, TICK, 1, 0, eye, dir) & WPN_EV_DRY, "dry fire when empty after a new pull");
    CHECK(weapon_empty_sound(&w) == 2199, "pistol empty sound");

    /* weapons.c:1725/1524: the reload lasts the empty-reload animation's frames minus one (pistol 67 -> 66 ticks) */
    weapon_init(&w);
    w.mag = 0;
    weapon_update(&w, TICK, 0, 0, eye, dir);
    int ticks = 0;
    while (w.mag == 0 && ticks < 200) { weapon_update(&w, TICK, 0, 0, eye, dir); ticks++; }
    CHECK(ticks == 66 && w.mag == 12 && w.reserve == 36, "pistol reload took %d ticks (mag %d)", ticks, w.mag);
    /* :3277 auto reload once the 5-tick recoil is over, no trigger press */
    weapon_init(&w);
    w.mag = 1;
    step(&w, 1);
    int waited = 0;
    while (w.reload_t <= 0 && waited < 20) { step(&w, 0); waited++; }
    CHECK(waited == 5, "auto reload after the recoil (%d ticks)", waited);

    weapon_init(&w);
    CHECK(!weapon_switch(&w), "cannot switch to unowned weapon");
    CHECK(weapon_ammo_room(&w, WPN_RIFLE) == 0 && weapon_pickup_room(&w, WPN_RIFLE) == 660,
          "unowned weapon accepts weapon pickup, rejects loose ammo");
    weapon_t rifle_rate;
    weapon_init(&rifle_rate);
    weapon_give(&rifle_rate, WPN_RIFLE, 120);
    weapon_select(&rifle_rate, WPN_RIFLE);
    rifle_rate.cooldown = 0; /* Isolate trigger cadence from switch animation. */
    CHECK(step(&rifle_rate, 1) & WPN_EV_FIRE, "rifle should fire on first source tick");
    CHECK(!(step(&rifle_rate, 1) & WPN_EV_FIRE), "rifle fired before source 2-tick gate");
    CHECK(step(&rifle_rate, 1) & WPN_EV_FIRE, "rifle should fire again on source tick 2");
    CHECK(weapon_fire_sound(&rifle_rate) == 1366 && weapon_empty_sound(&rifle_rate) == 1382, "rifle sounds from its tag");
    CHECK(weapon_range(&rifle_rate) == 40.0f && weapon_hitscan(&rifle_rate), "rifle projectile: range 40, hitscan");
    CHECK(weapon_give(&w, WPN_RIFLE, 120) == 120, "rifle pickup grants rounds");
    CHECK(weapon_switch(&w) && w.kind == WPN_RIFLE && w.mag == 60 && w.reserve == 60, "switch restores rifle inventory");
    CHECK(weapon_mag_capacity(&w) == 60 && weapon_damage(&w) == 10.0f, "rifle characteristics");
    w.cooldown = 0;   /* the ready animation is over (switching locks the weapon for its ready clip) */
    CHECK(weapon_update(&w, .3f, 1, 0, eye, dir) & WPN_EV_FIRE, "rifle fires");
    CHECK(w.mag == 59, "rifle round consumed");
    CHECK(weapon_update(&w, .1f, 0, 1, eye, dir) & WPN_EV_RELOAD, "rifle reload starts");
    CHECK(weapon_reload_sound(&w) == 1209, "rifle reload sound");
    CHECK(weapon_switch(&w) && w.kind == WPN_PISTOL && w.mag == 12 && w.reserve == 48, "switch cancels reload, preserves pistol");
    CHECK(weapon_select(&w, WPN_RIFLE) && w.mag == 59 && w.reserve == 60 && w.reload_t == 0, "cancelled reload duplicates no ammo");
    w.cooldown = 0;
    CHECK(weapon_add_ammo(&w, WPN_RIFLE, 1000) == 540 && w.reserve == 600, "reserve capacity enforced");
    CHECK(weapon_ammo_room(&w, WPN_RIFLE) == 0, "full reserve rejects pickup");
    weapon_update(&w, .3f, 0, 1, eye, dir);
    weapon_t checkpoint = w;
    weapon_update(&w, 3.0f, 0, 0, eye, dir);
    CHECK(w.mag == 60 && w.reserve == 599, "reload transfers only missing round");
    w = checkpoint;
    weapon_update(&w, 3.0f, 0, 0, eye, dir);
    CHECK(w.mag == 60 && w.reserve == 599, "checkpoint restores pending reload");
    CHECK(!weapon_select(&w, 99) && !weapon_give(&w, 99, 10), "invalid weapon rejected");
}

/* The file's pistol and rifle are the built-in ones (the built-in table is what the port ran with before weapons.bin). */
static void file_matches_builtin(const char *path) {
    wpn_def_t builtin[2]; wpn_trigger_def_t builtin_t[2];
    for (int k = 0; k < 2; k++) { builtin[k] = *weapon_def((unsigned)k); builtin_t[k] = *weapon_trigger((unsigned)k, 0); }
    CHECK(weapon_variant(2406) == NULL && weapon_item(29) == NULL, "nothing but the built-in weapons before loading");
    CHECK(builtin_t[0].projectile_def == WPN_NO_PROJECTILE && builtin_t[1].projectile_def == WPN_NO_PROJECTILE &&
          weapon_projectile(0) == NULL && weapon_projectile_count() == 0, "the built-in triggers are hitscan with flat damage: no projectile table");
    CHECK(weapon_trigger_at(1) == weapon_trigger(WPN_RIFLE, 0) && weapon_trigger_at(2) == NULL, "built-in triggers by index");
    CHECK(weapon_def(WPN_SNIPER)->tag == WPN_NONE || weapon_def(WPN_SNIPER)->trigger_count == 0, "no built-in sniper");
    CHECK(weapon_defs_load_file(path) == 0 && weapon_defs_loaded(), "load %s", path);
    for (int k = 0; k < 2; k++) {
        const wpn_def_t *d = weapon_def((unsigned)k);
        const wpn_trigger_def_t *t = weapon_trigger((unsigned)k, 0);
        CHECK(d->tag == builtin[k].tag && d->model_tag == builtin[k].model_tag && d->fp_model == builtin[k].fp_model &&
              d->hud_interface == builtin[k].hud_interface && d->rounds_loaded_maximum == builtin[k].rounds_loaded_maximum &&
              d->rounds_total_maximum == builtin[k].rounds_total_maximum && d->recoil_ticks == builtin[k].recoil_ticks &&
              d->fp_ticks[WFP_RELOAD_EMPTY] == builtin[k].fp_ticks[WFP_RELOAD_EMPTY] &&
              d->fp_sound[WFP_RELOAD_EMPTY] == builtin[k].fp_sound[WFP_RELOAD_EMPTY] &&
              d->ammo_equipment == builtin[k].ammo_equipment && d->ammo_rounds == builtin[k].ammo_rounds, "weapon %d record", k);
        CHECK(t->rof_initial == builtin_t[k].rof_initial && t->hitscan && t->maximum_range == builtin_t[k].maximum_range &&
              t->damage_lo == builtin_t[k].damage_lo && t->effects[0].fire_sound == builtin_t[k].effects[0].fire_sound &&
              t->effects[0].empty_sound == builtin_t[k].effects[0].empty_sound &&
              fabsf(t->rof_accel - builtin_t[k].rof_accel) < 1e-5f && fabsf(t->error_hi - builtin_t[k].error_hi) < 1e-5f, "weapon %d trigger", k);
    }
    CHECK(weapon_def(WPN_PLASMA_PISTOL)->tag == 2747 && weapon_def(WPN_PLASMA_RIFLE)->tag == 2512, "plasma weapons in record order");
    CHECK(weapon_kind_for_tag(2747) == WPN_PLASMA_PISTOL && weapon_kind_for_tag(1485) < 0, "kind by tag; vehicle weapons absent");
    const wpn_variant_t *v = weapon_variant(2406);
    CHECK(v && v->weapon_tag == 2136 && !strcmp(v->hand_marker, "right hand") && v->drop_ammo_lo == 90, "crewman security pistol");
    v = weapon_variant(2412);
    CHECK(v && v->weapon_tag == 2512 && !strcmp(v->hand_marker, "right hand elite") && v->grenade_type == 1, "elite minor");
    CHECK(weapon_variant(2404) && weapon_variant(2404)->weapon_tag == WPN_NONE, "crewman tech unarmed");
    const wpn_item_t *it = weapon_item(2128);
    CHECK(it && it->kind == WPN_ITEM_AMMO && it->weapon_kind == WPN_PISTOL && it->amount == 120, "pistol ammo box: 120 rounds");
    it = weapon_item(2113);
    CHECK(it && it->kind == WPN_ITEM_GRENADE && it->grenade_type == 0 && it->amount == 1, "frag grenade pickup");
    it = weapon_item(2103);
    CHECK(it && it->kind == WPN_ITEM_SHIELD, "over shield");
    const wpn_grenade_def_t *g = weapon_grenade(0);
    CHECK(g && g->projectile == 3023 && g->arming_time == 1.5f && g->radius_hi == 2.5f && g->explosion_sound == 1617, "frag grenade");
    g = weapon_grenade(1);
    CHECK(g && g->projectile == 3053 && g->timer_lo == 2.0f && g->attached_damage == 3061, "plasma grenade");
    static unsigned char junk[64];
    CHECK(weapon_defs_load(junk, sizeof(junk)) < 0 && weapon_defs_loaded() && weapon_def(WPN_PLASMA_RIFLE)->tag == 2512,
          "a bad blob is refused and the table kept");
}

/* weapons.bin v3 (W1): eight records, the projectile and response tables, the actors' trigger index. */
static void v3_tables(void) {
    CHECK(weapon_def(WPN_SNIPER)->tag == WPN_NONE && weapon_def(WPN_SHOTGUN)->tag == WPN_NONE &&
          weapon_def(WPN_ROCKET)->tag == WPN_NONE && weapon_def(WPN_NEEDLER)->tag == WPN_NONE,
          "a10 has no sniper, shotgun, rocket launcher or needler: the records are zeroed with tag NONE");
    CHECK(weapon_trigger(WPN_SNIPER, 0) == NULL && weapon_trigger(WPN_NEEDLER, 0) == NULL && weapon_kind_for_tag(WPN_NONE) < 0,
          "a missing kind has no triggers and matches no tag");
    CHECK(weapon_def(WPN_SNIPER)->fp_sound[WFP_READY] == WPN_NONE && weapon_def(WPN_SNIPER)->zoom_levels == 0, "zeroed record");
    const wpn_def_t *pistol = weapon_def(WPN_PISTOL);
    CHECK(pistol->zoom_levels == 1 && pistol->zoom_mag_lo == 2.0f && pistol->zoom_mag_hi == 2.0f, "the pistol zooms once, at 2x");
    CHECK(weapon_def(WPN_RIFLE)->fp_ticks[WFP_PUT_AWAY] == 11 && pistol->fp_ticks[WFP_PUT_AWAY] == 0, "put-away clip: the rifle's 11 ticks");
    CHECK(weapon_def(WPN_PLASMA_PISTOL)->fp_ticks[WFP_OVERHEATED_EXIT] == 24, "plasma pistol overheated exit");
    CHECK(weapon_projectile_count() == 10, "a10 uses 10 projectiles (%u): 7 + the cinematic hog's and scorpion's three (v6)", weapon_projectile_count());
    const wpn_trigger_def_t *t = weapon_trigger(WPN_PISTOL, 0);
    const wpn_projectile_def_t *p = weapon_projectile(t->projectile_def);
    CHECK(p && p->tag == 2159 && fabsf(p->v0 - 10.0f) < 1e-4f && fabsf(p->vf - 10.0f) < 1e-4f && p->max_range == 40.0f, "pistol bullet projectile");
    CHECK(WPN_RENDER_TRACER == 4 && WPN_RENDER_GRENADE == 3, "the render classes (53 VF2 added 4, a tracer: a model-less explosive shell drawn as a streak)");
    CHECK(p && p->impact_lo == 25.0f && p->render_class == WPN_RENDER_BULLET && p->decel == 0.0f, "pistol bullet damage");
    const wpn_response_t *r = weapon_projectile_response(p, 9);   /* glass */
    CHECK(r && r->default_action == WPN_RESP_OVERPENETRATE, "bullets pass through glass");
    r = weapon_projectile_response(p, 32);                         /* hunter shield */
    CHECK(r && r->default_action == WPN_RESP_REFLECT, "bullets bounce off a hunter shield");
    r = weapon_projectile_response(p, 2);                          /* stone */
    CHECK(r && r->default_action == WPN_RESP_DISAPPEAR, "bullets vanish in stone");
    CHECK(weapon_projectile_response(p, WPN_MATERIALS) == NULL && weapon_projectile_response(NULL, 0) == NULL, "material out of range");
    p = weapon_projectile(weapon_trigger(WPN_RIFLE, 0)->projectile_def);
    r = weapon_projectile_response(p, 11);
    CHECK(p && p->tag == 1231 && r && r->default_action == WPN_RESP_OVERPENETRATE && fabsf(r->initial_friction - 0.7f) < 1e-5f,
          "the rifle bullet overpenetrates flesh");
    const wpn_trigger_def_t *bolt = weapon_trigger(WPN_PLASMA_PISTOL, 0);
    p = weapon_projectile(bolt->projectile_def);
    CHECK(p && p->render_class == WPN_RENDER_BOLT && p->light_rgb565 != 0 && p->vf < p->v0 && p->decel > 0.0f &&
          fabsf(p->grav_per_tick2 - 0.1f * 0.0035651792f) < 1e-9f, "plasma pistol bolt: slows, tinted, light gravity");
    p = weapon_projectile(weapon_trigger(WPN_PLASMA_PISTOL, 1)->projectile_def);
    CHECK(p && p->tag == 2805 && (p->flags & 1u) && p->guided_rad_per_tick > 0.0f, "the charged bolt is guided");
    const wpn_grenade_def_t *g = weapon_grenade(0);
    p = g ? weapon_projectile(g->projectile_def) : NULL;
    CHECK(p && p->tag == 3023 && fabsf(p->arming_delta - 1.0f / 45.0f) < 1e-6f && p->timer_starts == 1 && p->render_class == WPN_RENDER_GRENADE,
          "frag grenade: 45 tick arming, timer starts after the first bounce (runs as when-at-rest, projectiles.c:700)");
    CHECK(p && p->area_lo == 120.0f && p->area_hi == 120.0f && p->area_min == 80.0f && p->area_falloff == 1.5f && p->area_cutoff == 2.5f &&
          fabsf(p->area_core - 0.4f) < 1e-6f, "frag explosion: 120 inside 1.5 wu, 80 at 2.5 wu");
    r = weapon_projectile_response(p, 2);
    CHECK(r && r->default_action == WPN_RESP_REFLECT && fabsf(r->parallel_friction - 0.7f) < 1e-5f &&
          fabsf(r->perpendicular_friction - 0.8f) < 1e-5f, "frag bounces off stone with friction 0.7 / 0.8");
    g = weapon_grenade(1);
    p = g ? weapon_projectile(g->projectile_def) : NULL;
    CHECK(p && p->tag == 3053 && fabsf(p->timer_delta_lo - 1.0f / 60.0f) < 1e-6f && p->attached_lo == 120.0f, "plasma grenade: 2 s timer, attached damage");
    const wpn_variant_t *v = weapon_variant(2412);   /* elite minor plasma rifle */
    CHECK(v && v->ai_trigger == 4 && weapon_trigger_at(v->ai_trigger) == weapon_trigger(WPN_PLASMA_RIFLE, 0) && v->unit_grenade_velocity == 15.0f,
          "an elite's trigger is the plasma rifle's; it throws at 15 wu/s");
    v = weapon_variant(2406);
    CHECK(v && v->ai_trigger == 0 && !strcmp(v->weapon_label, "hp"), "crewman pistol trigger");
    v = weapon_variant(1745);
    CHECK(v && v->ai_trigger == WPN_NO_TRIGGER && weapon_trigger_at(WPN_NO_TRIGGER) == NULL && weapon_trigger_at(8) == NULL,
          "an unarmed actor has no trigger; a10 has 8 (5 + the vehicle weapons' 3)");
    CHECK(weapon_projectile(WPN_NO_PROJECTILE) == NULL && weapon_projectile(10) == NULL, "projectile index out of range");
}

/* A blob the loader must refuse and leave the table alone: wrong version, a stray material response index, a trigger naming a
 * projectile that is not there. Offsets: header 144 B (projectile_off at 40, trigger_off at 20, aifire_off at 52, tint_off at 124, pick_off at 132), projectile record 200 B with
 * response_index at +164, trigger record 192 B with projectile_def at +80. */
static void refuses_bad_v3(const char *path) {
    static uint8_t blob[131072];
    FILE *f = fopen(path, "rb");
    size_t n = f ? fread(blob, 1, sizeof(blob), f) : 0;
    if (f) fclose(f);
    CHECK(n > 120 && n < sizeof(blob), "read %s for the corruption tests", path);
    if (n <= 120 || n >= sizeof(blob)) return;
    uint32_t projectile_off, trigger_off, aifire_off;
    memcpy(&projectile_off, blob + 40, 4);
    memcpy(&trigger_off, blob + 20, 4);
    memcpy(&aifire_off, blob + 52, 4);
    const uint8_t version = blob[4];   /* 10 (assets_build until it is rebuilt) or 11 (the spatter blocks) */
    CHECK((version >= 10 && version <= 19) && weapon_defs_load(blob, (uint32_t)n) == 0, "the file is version 10 to 19 and loads again");
    {   /* v11: the rifle's grunt blood is a record; a v10 file has none (the accessor is NULL) */
        const wpn_trigger_def_t *rifle = weapon_trigger(WPN_RIFLE, 0);
        const wpn_projectile_def_t *bullet = rifle ? weapon_projectile(rifle->projectile_def) : NULL;
        CHECK(bullet && (version == 10 ? wpn_projectile_spatter(bullet, 11, 0) == NULL : wpn_projectile_spatter(bullet, 11, 0) != NULL),
              "the grunt blood of the rifle bullet: a record in version 11, none in version 10");
    }
    blob[4] = version == 10 ? 11 : 10;
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "the other layout's version is refused (the header size and the blocks differ)");
    blob[4] = 9;
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "version 9 is refused (a 200 byte weapon record, no zoom sounds)");
    blob[4] = 8;
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "version 8 is refused (no change colour palettes, a 132 byte header)");
    blob[4] = 7;
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "version 7 is refused (no change colours or tints, a 120 byte header)");
    blob[4] = 6;
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "version 6 is refused (no defense block, a 112 byte header)");
    blob[4] = 5;
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "version 5 is refused (no vehicle weapons, an 80 byte header)");
    blob[4] = 4;
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "version 4 is refused (it has no melee block: the offset field is reserved there)");
    blob[4] = 3;
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "version 3 is refused (this file's blocks are v6: the old reader would misread them)");
    blob[4] = 2;
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "version 2 is refused");
    blob[4] = 18;   /* v17 is the tracer cadence (#172, 58c09a37): 18 is the future */
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "a future version is refused");
    blob[4] = version;
    const uint32_t defense_at = aifire_off + (version >= 13 ? 220u : 188u);   /* v7: the first AI fire row's defense index (after the v13 grenade floats) */
    uint8_t defense = blob[defense_at];
    blob[defense_at] = 200;
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "an AI fire row naming a defense row past the table is refused");
    blob[defense_at] = defense;
    uint32_t appear_off, tint_off;   /* v8 */
    uint16_t tint_count;
    memcpy(&appear_off, blob + 120, 4);
    memcpy(&tint_off, blob + 124, 4);
    memcpy(&tint_count, blob + 128, 2);
    const uint8_t first = blob[appear_off + 12], count = blob[appear_off + 13];
    blob[appear_off + 12] = 0; blob[appear_off + 13] = (uint8_t)(tint_count + 1);
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "a variant naming tint rows past the table is refused");
    blob[appear_off + 12] = WPN_NO_TINT; blob[appear_off + 13] = 1;
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "no tint with a count is refused");
    blob[appear_off + 12] = first; blob[appear_off + 13] = count;
    if (tint_count) {
        const uint8_t source = blob[tint_off + 5];
        blob[tint_off + 5] = WPN_CHANGE_COLORS;
        CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "a tint naming a fifth change colour is refused");
        blob[tint_off + 5] = source;
        float c, big = 2.0f;
        memcpy(&c, blob + tint_off + 12, 4);
        memcpy(blob + tint_off + 12, &big, 4);
        CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "a tint colour past 1 is refused");
        memcpy(blob + tint_off + 12, &c, 4);
    }
    blob[projectile_off + 164] = 255;
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "a material response index past the table is refused");
    blob[projectile_off + 160] = 0;
    uint16_t bad = 0x7000;
    memcpy(blob + trigger_off + 80, &bad, 2);
    CHECK(weapon_defs_load(blob, (uint32_t)n) < 0, "a trigger naming a missing projectile is refused");
    memcpy(blob + trigger_off + 80, &(uint16_t){ 0 }, 2);
    CHECK(weapon_defs_load(blob, (uint32_t)n - 4) < 0, "a truncated file is refused");
    CHECK(weapon_defs_load(blob, 79) < 0 && weapon_defs_load(blob, 0) < 0 && weapon_defs_load(NULL, 100) < 0, "a header that is not there is refused");
    blob[n] = 0;
    CHECK(weapon_defs_load(blob, (uint32_t)n + 1) < 0, "a file with a trailing byte is refused");
    CHECK(weapon_defs_loaded() && weapon_def(WPN_PLASMA_RIFLE)->tag == 2512, "the table was kept");
}

/* v11 spatter rows (weapon.c weapon_defs_load): a row with a burst count past WPN_SPATTER_BURST_MAX (2), a trail count past WPN_SPATTER_TRAIL_MAX (12),
 * or a marker past the reflection (and not none), and a link naming a row past the count, refuse the WHOLE file and the table stays as it was. 0xFF
 * (none) is accepted for a link and a marker. argv[4] is a v11 file (test_weapons.py passes the fresh export); a v10 file or none is skipped.
 * Offsets: spatter_link_off u32 at 144, spatter_off u32 at 148, spatter_count u16 at 152; a 12 B row: tint565 u16 at 0, burst, trail, marker u8 at
 * 2..4, burst / trail / decal radius, trail speed, trail life, decal reach u8 at 5..10, pad at 11; a link is 2 B (default, potential) per projectile
 * x body column (WPN_SPATTER_COLUMNS, 13). */
static int refused_with(uint8_t *blob, size_t n, size_t off, const void *val, size_t len) {
    uint8_t keep[8];
    memcpy(keep, blob + off, len);
    memcpy(blob + off, val, len);
    const int r = weapon_defs_load(blob, (uint32_t)n);
    memcpy(blob + off, keep, len);
    return r < 0;
}
/* weapons.bin v15 perception rows (60 B, + grenade_dive = the actr's `dive from grenade chance`, actor_perception.c:6252-6256, and dive_distance = the unit's `distance of dive anim`) and the v14 file the reader still takes (52 B rows, grenade_dive reads 0). */
static void perception_rows(const char *path) {
    static uint8_t blob[131072], old[131072];
    FILE *f = path ? fopen(path, "rb") : NULL;
    size_t n = f ? fread(blob, 1, sizeof(blob), f) : 0;
    if (f) fclose(f);
    if (n < 164 || n >= sizeof(blob) || blob[4] != 15) { printf("SKIP perception rows: no v15 weapons.bin given\n"); return; }
    uint32_t poff;
    uint16_t nv;
    memcpy(&poff, blob + 156, 4);
    memcpy(&nv, blob + 12, 2);
    CHECK(nv > 0 && nv <= 64 && poff + 60u * nv == n, "a v15 file ends after its %u 60 B perception rows", (unsigned)nv);
    if (!(nv > 0 && nv <= 64 && poff + 60u * nv == n)) return;   /* the arrays below hold 64 rows; the copy below reads exactly nv of them */
    CHECK(weapon_defs_load(blob, (uint32_t)n) == 0 && wpn_percep_rows() == nv && wpn_defs_version() == 15, "the v15 file loads with a row a variant");
    float vision[64];
    unsigned with_dive = 0, with_distance = 0, seeing = 0;
    for (unsigned i = 0; i < nv; i++) {
        const wpn_percep_t *r = wpn_percep_at(i);
        vision[i] = r ? r->max_vision : -1.0f;
        if (r) { seeing++; with_dive += r->grenade_dive > 0.0f; with_distance += r->dive_distance > 0.0f; CHECK(r->grenade_dive <= 1.0f, "variant %u: grenade_dive %.2f is a chance", i, r->grenade_dive); CHECK(r->dive_distance >= 0.0f && r->dive_distance <= 10.0f, "variant %u: dive_distance %.2f wu", i, r->dive_distance); }
    }
    CHECK(seeing > 0 && with_dive > 0 && with_distance > 0, "some actor dives from a grenade (%u) and has a dive distance (%u) of %u rows", with_dive, with_distance, seeing);
    memcpy(old, blob, poff);
    for (unsigned i = 0; i < nv; i++) memcpy(old + poff + 52u * i, blob + poff + 60u * i, 52);
    old[4] = 14;
    CHECK(weapon_defs_load(old, poff + 52u * nv) == 0 && wpn_percep_rows() == nv && wpn_defs_version() == 14, "the same file as v14 (52 B rows) loads");
    for (unsigned i = 0; i < nv; i++) {
        const wpn_percep_t *r = wpn_percep_at(i);
        CHECK((r != NULL) == (vision[i] >= 0.0f) && (!r || (r->grenade_dive == 0.0f && r->dive_distance == 0.0f && r->max_vision == vision[i])), "variant %u: the v14 row reads the same, grenade_dive and dive_distance 0", i);
    }
    CHECK(weapon_defs_load(old, poff + 52u * nv - 4u) < 0, "a v14 file cut short is refused");
    CHECK(weapon_defs_load(blob, (uint32_t)n) == 0 && wpn_percep_rows() == nv, "the v15 file loads again");
}
static void refuses_bad_spatter(const char *path) {
    static uint8_t blob[131072];
    FILE *f = path ? fopen(path, "rb") : NULL;
    size_t n = f ? fread(blob, 1, sizeof(blob), f) : 0;
    if (f) fclose(f);
    if (n < 160 || n >= sizeof(blob) || blob[4] != 11) { printf("SKIP spatter corruption tests: no v11 weapons.bin given\n"); return; }
    uint32_t link_off, rec_off;
    uint16_t count;
    memcpy(&link_off, blob + 144, 4);
    memcpy(&rec_off, blob + 148, 4);
    memcpy(&count, blob + 152, 2);
    CHECK(count > 0 && count <= WPN_MAX_SPATTER && weapon_defs_load(blob, (uint32_t)n) == 0, "the v11 file loads (%u spatter rows)", (unsigned)count);
    const wpn_trigger_def_t *rifle = weapon_trigger(WPN_RIFLE, 0);
    const wpn_projectile_def_t *bullet = rifle ? weapon_projectile(rifle->projectile_def) : NULL;
    const wpn_spatter_t *before = bullet ? wpn_projectile_spatter(bullet, 11, 0) : NULL;
    wpn_spatter_t kept = { 0 };
    CHECK(before != NULL, "the grunt blood of the rifle bullet is there before the corruption");
    if (before) memcpy(&kept, before, sizeof(kept));
    CHECK(wpn_spatter_column(11) == 0 && wpn_spatter_column(12) == 1 && wpn_spatter_column(30) == 12 && wpn_spatter_column(13) == WPN_NO_COLUMN &&
          wpn_spatter_column(0) == WPN_NO_COLUMN && wpn_spatter_column(WPN_MATERIALS) == WPN_NO_COLUMN,
          "the blood columns: the body materials only (grunt 0, armour 1, elite shield 12); the hunter skin 13 and dirt 0 have none");
    CHECK(bullet && wpn_projectile_spatter(bullet, 13, 0) == NULL && wpn_projectile_spatter(bullet, 0, 0) == NULL,
          "a material with no column has no blood record (the accessor is NULL)");
    if (bullet) {   /* the decode: the row's u8 sizes over the steps (weapon.h WPN_SPATTER_*_STEP), its counts and marker as they are */
        const uint8_t row = blob[link_off + 2u * ((uint32_t)rifle->projectile_def * WPN_SPATTER_COLUMNS + 0u)];   /* the grunt column, default */
        const uint8_t *raw = blob + rec_off + 12u * row;
        uint16_t raw_tint;   /* the row is 12 B at an odd offset in the file: copy, never a uint16_t read through the pointer */
        memcpy(&raw_tint, raw, sizeof(raw_tint));
        CHECK(row < count && kept.tint565 == raw_tint && kept.burst_count == raw[2] && kept.trail_count == raw[3] && kept.decal_marker == raw[4] &&
              fabsf(kept.burst_radius - raw[5] / WPN_SPATTER_RADIUS_STEP) < 1e-6f && fabsf(kept.decal_radius - raw[7] / WPN_SPATTER_RADIUS_STEP) < 1e-6f &&
              fabsf(kept.trail_speed - raw[8] / WPN_SPATTER_SPEED_STEP) < 1e-6f && fabsf(kept.trail_life - raw[9] / WPN_SPATTER_TIME_STEP) < 1e-6f &&
              fabsf(kept.decal_reach - raw[10] / WPN_SPATTER_REACH_STEP) < 1e-6f,
              "the grunt blood decodes from its row: counts and marker as stored, sizes over the 1/100, 1/20, 1/50 steps");
        /* the physical values of the rifle bullet's grunt row (a10 export, tests/test_weapons.py FreshWeaponsBinTests): burst 0.08 wu, decal 0.19 wu,
         * reach 1.5 wu, trail 0.8 wu/s for 2.24 s, gravity marker, the grunt's blue 0x5DFB; each within one quantum of its step */
        CHECK(kept.tint565 == 0x5DFB && kept.burst_count == 2 && kept.trail_count == 12 && kept.decal_marker == WPN_MARK_GRAVITY &&
              fabsf(kept.burst_radius - 0.08f) <= 1.0f / WPN_SPATTER_RADIUS_STEP && fabsf(kept.decal_radius - 0.19f) <= 1.0f / WPN_SPATTER_RADIUS_STEP &&
              fabsf(kept.decal_reach - 1.5f) <= 1.0f / WPN_SPATTER_REACH_STEP && fabsf(kept.trail_speed - 0.8f) <= 1.0f / WPN_SPATTER_SPEED_STEP &&
              fabsf(kept.trail_life - 2.24f) <= 1.0f / WPN_SPATTER_TIME_STEP,
              "the rifle bullet's grunt blood: 0.08 wu burst, 0.19 wu decal, 1.5 wu reach (one step each), tint 0x5DFB, gravity marker");
        /* the pistol's elite row: the purple of its mist, not the white of its trail (export_weapons.py spatter_tint565: the non-white entry wins) */
        const wpn_trigger_def_t *pistol = weapon_trigger(WPN_PISTOL, 0);
        const wpn_projectile_def_t *pistol_bullet = pistol ? weapon_projectile(pistol->projectile_def) : NULL;
        const wpn_spatter_t *elite = pistol_bullet ? wpn_projectile_spatter(pistol_bullet, 14, 0) : NULL;
        CHECK(elite && elite->tint565 == 0x70ED, "the pistol's elite blood is purple (0x70ED), not white");
    }
    const size_t r0 = rec_off;   /* row 0 */
    const uint8_t burst3 = 3, burst2 = 2, trail13 = 13, trail12 = 12, marker5 = 5, marker4 = 4, none = 0xFF;
    const uint8_t link_bad = (uint8_t)count;   /* a link naming the row past the table */
    CHECK(refused_with(blob, n, r0 + 2, &burst3, 1), "a burst count past 2 is refused");
    CHECK(refused_with(blob, n, r0 + 3, &trail13, 1), "a trail count past 12 is refused");
    CHECK(refused_with(blob, n, r0 + 4, &marker5, 1), "a decal marker past the reflection (and not none) is refused");
    CHECK(refused_with(blob, n, link_off, &link_bad, 1), "a default link naming a row past the count is refused");
    CHECK(refused_with(blob, n, link_off + 1, &link_bad, 1), "a potential link naming a row past the count is refused");
    CHECK(!refused_with(blob, n, r0 + 2, &burst2, 1) && !refused_with(blob, n, r0 + 3, &trail12, 1), "the caps themselves (burst 2, trail 12) are accepted");
    CHECK(!refused_with(blob, n, r0 + 4, &marker4, 1) && !refused_with(blob, n, r0 + 4, &none, 1), "the reflection marker and none (0xFF) are accepted");
    CHECK(!refused_with(blob, n, link_off, &none, 1) && !refused_with(blob, n, link_off + 1, &none, 1), "a link of none (0xFF) is accepted");
    CHECK(weapon_defs_load(blob, (uint32_t)n) == 0, "the file loads again after the corruptions");
    {   /* the table was kept: the same record as before the corruptions */
        const wpn_spatter_t *after = bullet ? wpn_projectile_spatter(bullet, 11, 0) : NULL;
        CHECK(after && before && memcmp(after, &kept, sizeof(kept)) == 0, "the grunt blood record is unchanged");
    }
}

/* ---- weapons.bin v4: the real a10 numbers (matg difficulty, actv, jpt!, coll) ---- */
#define NEAR(a, b) (fabsf((float)(a) - (float)(b)) < 1e-5f)
#define DEG(d) ((float)(d) * 3.14159265f / 180.0f)

static int row_is(unsigned row, float e, float n, float h, float i) {
    const float *r = wpn_difficulty_row(row);
    return r && NEAR(r[0], e) && NEAR(r[1], n) && NEAR(r[2], h) && NEAR(r[3], i);
}

static void v4_difficulty(void) {
    CHECK(row_is(WPN_DIFF_ENEMY_DAMAGE, 0.3f, 1.0f, 1.4f, 1.8f), "enemy damage 0.3 1 1.4 1.8 (matg: damage.c:1529)");
    CHECK(row_is(WPN_DIFF_ENEMY_VITALITY, 0.6f, 1.0f, 1.2f, 1.4f) && row_is(WPN_DIFF_ENEMY_SHIELD, 0.6f, 1.0f, 1.2f, 1.4f), "enemy vitality / shield");
    CHECK(row_is(WPN_DIFF_ENEMY_RECHARGE, 0.5f, 1.0f, 1.5f, 2.0f) && row_is(WPN_DIFF_FRIEND_RECHARGE, 0.5f, 1.0f, 1.5f, 2.0f), "recharge rows");
    CHECK(row_is(WPN_DIFF_FRIEND_VITALITY, 0.8f, 1.0f, 1.2f, 1.4f) && row_is(WPN_DIFF_FRIEND_SHIELD, 0.8f, 1.0f, 1.2f, 1.4f), "friend vitality / shield");
    CHECK(row_is(WPN_DIFF_RATE_OF_FIRE, 0.8f, 1.0f, 1.2f, 1.5f), "rate of fire");
    CHECK(row_is(WPN_DIFF_PROJECTILE_ERROR, 0.75f, 1.0f, 0.8f, 0.5f), "projectile error is not monotonic: Easy is 0.75");
    CHECK(row_is(WPN_DIFF_BURST_ERROR, 1.25f, 1.0f, 0.8f, 0.5f), "burst error");
    CHECK(row_is(WPN_DIFF_NEW_TARGET_DELAY, 1.4f, 1.0f, 0.6f, 0.3f), "new target delay");
    CHECK(row_is(WPN_DIFF_BURST_SEPARATION, 1.2f, 1.0f, 0.8f, 0.5f), "burst separation");
    CHECK(row_is(WPN_DIFF_GUIDANCE_VS_PLAYER, 0.5f, 0.5f, 0.75f, 1.0f), "guidance vs player");
    CHECK(row_is(WPN_DIFF_GRENADE_CHANCE, 0.2f, 1.0f, 1.5f, 2.0f) && row_is(WPN_DIFF_GRENADE_TIMER, 1.2f, 1.0f, 0.8f, 0.5f), "grenade rows");
    CHECK(row_is(WPN_DIFF_MELEE_DELAY_BASE, 1.5f, 0.0f, 0.0f, 0.0f) && row_is(WPN_DIFF_MELEE_DELAY_SCALE, 2.0f, 1.0f, 0.8f, 0.5f), "melee delay rows");
    CHECK(row_is(WPN_DIFF_MAJOR_UPGRADE, 0.15f, 0.25f, 0.5f, 0.75f) && row_is(WPN_DIFF_MAJOR_UPGRADE_1, 0.05f, 0.1f, 0.3f, 0.5f) &&
          row_is(WPN_DIFF_MAJOR_UPGRADE_2, 0.25f, 0.5f, 0.75f, 1.0f), "major upgrade rows");
    CHECK(NEAR(wpn_difficulty(WPN_DIFF_ENEMY_DAMAGE, 1), 1.0f) && NEAR(wpn_difficulty(WPN_DIFF_ENEMY_DAMAGE, -3), 0.3f) &&
          NEAR(wpn_difficulty(WPN_DIFF_ENEMY_DAMAGE, 9), 1.8f), "the level clamps to 0..3");
    CHECK(wpn_difficulty_row(WPN_DIFF_ROWS) == NULL && NEAR(wpn_difficulty(WPN_DIFF_ROWS, 2), 1.0f), "a row past the table: NULL / 1.0");
    /* game_difficulty_get_team_value: enemies read the row, friends the friend rows (damage: none) or the Normal column */
    CHECK(NEAR(wpn_difficulty_team(WPN_DIFF_ENEMY_VITALITY, 0, 1), 0.6f) && NEAR(wpn_difficulty_team(WPN_DIFF_ENEMY_VITALITY, 0, 0), 0.8f) &&
          NEAR(wpn_difficulty_team(WPN_DIFF_ENEMY_SHIELD, 3, 0), 1.4f) && NEAR(wpn_difficulty_team(WPN_DIFF_ENEMY_RECHARGE, 0, 0), 0.5f),
          "vitality / shield / recharge map to the friend rows for the player's team");
    CHECK(NEAR(wpn_difficulty_team(WPN_DIFF_RATE_OF_FIRE, 3, 0), 1.0f) && NEAR(wpn_difficulty_team(WPN_DIFF_RATE_OF_FIRE, 3, 1), 1.5f) &&
          NEAR(wpn_difficulty_team(WPN_DIFF_PROJECTILE_ERROR, 0, 0), 1.0f) && NEAR(wpn_difficulty_team(WPN_DIFF_GRENADE_CHANCE, 3, 0), 1.0f),
          "allies read the Normal column of every AI row (they never get harder)");
    CHECK(NEAR(wpn_difficulty_team(WPN_DIFF_ENEMY_DAMAGE, 3, 1), 1.8f) && NEAR(wpn_difficulty_team(WPN_DIFF_ENEMY_DAMAGE, 3, 0), 1.0f), "enemy damage by team");
}

static int vitality_is(const wpn_ai_fire_t *a, float body, float shield) { return a && NEAR(a->body_vitality, body) && NEAR(a->shield_vitality, shield); }

static void v4_ai_fire(void) {
    CHECK(wpn_variant_count() == 14, "a10 has 14 actor variants (%u)", wpn_variant_count());
    const wpn_ai_fire_t *a = wpn_variant_ai_fire(2648);   /* grunt minor plasma pistol */
    CHECK(a && a->firing_tag == 2648 && a->gp_kind == 2, "grunt minor: firing params are its own, kind grunt");
    CHECK(a && NEAR(a->rate_of_fire, 5.0f) && NEAR(a->projectile_error, DEG(3.0)) && NEAR(a->weapon_damage_modifier, 0.5f) &&
          vitality_is(a, 30.0f, 0.0f), "grunt minor: rof 5, error 3 degrees, damage modifier 0.5, vitality 30 / 0 (not the legacy 45)");
    CHECK(a && NEAR(a->first_burst_delay_lo, 0.5f) && NEAR(a->first_burst_delay_hi, 0.9f) && NEAR(a->new_target_pattern_time, 11.0f) &&
          NEAR(a->target_track_fraction, 0.5f) && NEAR(a->target_lead_fraction, 0.5f), "grunt minor: first burst 0.5-0.9 s, new target 11 s, track / lead 0.5");
    CHECK(a && NEAR(a->burst_origin_radius, 0.4f) && NEAR(a->burst_origin_angle, 0.0f) && NEAR(a->burst_return_lo, 0.2f) && NEAR(a->burst_return_hi, 0.5f) &&
          NEAR(a->burst_return_angle, DEG(15.0)) && NEAR(a->burst_duration_lo, 0.25f) && NEAR(a->burst_duration_hi, 0.7f) &&
          NEAR(a->burst_separation_lo, 1.2f) && NEAR(a->burst_separation_hi, 1.7f), "grunt minor: burst geometry");
    CHECK(a && NEAR(a->new_target.duration, 1.0f) && NEAR(a->new_target.separation, 1.25f) && NEAR(a->new_target.rate_of_fire, 0.75f) && NEAR(a->new_target.error, 2.0f) &&
          NEAR(a->moving.duration, 0.75f) && NEAR(a->moving.separation, 0.0f) && NEAR(a->moving.rate_of_fire, 0.0f) && NEAR(a->moving.error, 2.0f) &&
          NEAR(a->berserk.error, 0.0f), "grunt minor: new target and moving patterns");
    CHECK(a && NEAR(a->special_damage_modifier, 0.4f) && a->special_fire_mode == WPN_SPECIAL_NONE && NEAR(a->grenade_chance, 0.2f) &&
          NEAR(a->grenade_check_time, 0.5f) && NEAR(a->encounter_grenade_timeout, 5.0f), "grunt minor: grenades 0.2 / 0.5 s / 5 s");
    const wpn_body_t *b = a ? wpn_body_at(a->body) : NULL;
    CHECK(b && NEAR(b->max_body, 40.0f) && NEAR(b->max_shield, 0.0f), "the grunt collision model keeps 40 / 0 under the variant's 30 / 0");
    a = wpn_variant_ai_fire(2873);   /* grunt major */
    CHECK(a && NEAR(a->rate_of_fire, 6.0f) && NEAR(a->projectile_error, DEG(1.0)) && vitality_is(a, 60.0f, 0.0f) && NEAR(a->grenade_chance, 1.0f) &&
          NEAR(a->moving.separation, 1.0f) && NEAR(a->new_target_pattern_time, 8.0f), "grunt major: rof 6, error 1 degree, 60 / 0");
    a = wpn_variant_ai_fire(2412);   /* elite minor plasma rifle */
    CHECK(a && a->gp_kind == 4 && NEAR(a->rate_of_fire, 5.0f) && NEAR(a->projectile_error, DEG(1.5)) && vitality_is(a, 100.0f, 100.0f) &&
          NEAR(a->weapon_damage_modifier, 0.5f), "elite minor: rof 5, error 1.5 degrees, 100 / 100, damage modifier 0.5");
    CHECK(a && NEAR(a->burst_origin_radius, 0.3f) && NEAR(a->burst_origin_angle, DEG(5.0)) && NEAR(a->burst_return_lo, 0.275f) && NEAR(a->burst_return_hi, 0.5f) &&
          NEAR(a->burst_duration_lo, 0.75f) && NEAR(a->burst_duration_hi, 1.1f) && NEAR(a->burst_separation_lo, 0.5f) && NEAR(a->burst_separation_hi, 1.5f),
          "elite minor: burst geometry");
    CHECK(a && NEAR(a->new_target.duration, 0.75f) && NEAR(a->new_target.separation, 1.5f) && NEAR(a->new_target.rate_of_fire, 0.75f) && NEAR(a->new_target.error, 2.0f) &&
          NEAR(a->berserk.duration, 0.75f) && NEAR(a->berserk.separation, 0.75f) && NEAR(a->berserk.error, 3.0f) && NEAR(a->new_target_pattern_time, 5.0f),
          "elite minor: new target and berserk patterns");
    CHECK(a && NEAR(a->melee_range, 1.75f) && NEAR(a->melee_abort_range, 2.0f) && NEAR(a->berserk_melee_range, 2.5f) && NEAR(a->melee_attack_delay, 5.0f),
          "elite minor: melee 1.75 / 2.0, berserk 2.5, attack delay 5 s (actr)");
    b = a ? wpn_body_at(a->body) : NULL;
    CHECK(b && NEAR(b->max_body, 100.0f) && NEAR(b->max_shield, 100.0f) && b->shield_material_type == WPN_MAT_ELITE_ENERGY_SHIELD, "elite shield material");
    a = wpn_variant_ai_fire(2644);   /* elite major */
    CHECK(a && NEAR(a->rate_of_fire, 7.0f) && vitality_is(a, 100.0f, 150.0f) && NEAR(a->melee_attack_delay, 4.0f) && NEAR(a->first_burst_delay_hi, 0.5f),
          "elite major: rof 7, 100 / 150, melee delay 4 s");
    a = wpn_variant_ai_fire(2877);   /* elite minor plasma rifle ranged */
    CHECK(a && NEAR(a->rate_of_fire, 7.0f) && NEAR(a->new_target_pattern_time, 0.0f) && NEAR(a->new_target.duration, 0.0f), "elite ranged: no new target pattern");
    a = wpn_variant_ai_fire(2408);   /* marine */
    CHECK(a && a->gp_kind == 1 && NEAR(a->rate_of_fire, 10.0f) && NEAR(a->projectile_error, DEG(2.0)) && NEAR(a->weapon_damage_modifier, 0.6f) &&
          vitality_is(a, 60.0f, 45.0f) && NEAR(a->grenade_chance, 0.25f) && NEAR(a->encounter_grenade_timeout, 20.0f), "marine: rof 10, damage modifier 0.6, 60 / 45");
    b = a ? wpn_body_at(a->body) : NULL;
    CHECK(b && NEAR(b->max_body, 50.0f) && NEAR(b->max_shield, 50.0f), "marine collision model 50 / 50 under the variant's 60 / 45");
    a = wpn_variant_ai_fire(2410);   /* marine major */
    CHECK(a && NEAR(a->weapon_damage_modifier, 0.5f) && vitality_is(a, 75.0f, 45.0f), "marine major: damage modifier 0.5, 75 / 45");
    a = wpn_variant_ai_fire(2406);   /* crewman pistol */
    CHECK(a && a->gp_kind == 0 && NEAR(a->rate_of_fire, 0.0f) && NEAR(a->projectile_error, DEG(2.0)) && NEAR(a->weapon_damage_modifier, 0.5f) &&
          NEAR(a->burst_duration_lo, 0.2f) && NEAR(a->burst_duration_hi, 0.6f) && NEAR(a->burst_origin_radius, 0.0f) && vitality_is(a, 25.0f, 0.0f),
          "crewman pistol: rof 0 (the weapon's own), error 2 degrees, bursts 0.2-0.6 s, 25 / 0");
    a = wpn_variant_ai_fire(1745);   /* captain */
    b = a ? wpn_body_at(a->body) : NULL;
    CHECK(vitality_is(a, 25.0f, 0.0f) && b && NEAR(b->max_body, 60.0f), "captain: the variant's 25 / 0 beats the collision model's 60");
    CHECK(wpn_variant_ai_fire(1) == NULL && wpn_ai_fire_at(14) == NULL && wpn_ai_fire_at(0) == wpn_variant_ai_fire(wpn_variant_at(0)->variant_tag), "lookup bounds");
    /* every variant: the resolved vitality is the OpenCE rule (actors.c:2400): the variant's pair when either is above zero, else the collision model's */
    for (unsigned i = 0; i < wpn_variant_count(); i++) {
        const wpn_variant_t *v = wpn_variant_at(i);
        const wpn_ai_fire_t *f = wpn_ai_fire_at(i);
        const wpn_body_t *vb = f && f->body != WPN_NO_BODY ? wpn_body_at(f->body) : NULL;
        int custom = v->body_vitality > 0.0f || v->shield_vitality > 0.0f;
        CHECK(custom ? vitality_is(f, v->body_vitality, v->shield_vitality) : (vb ? vitality_is(f, vb->max_body, vb->max_shield) : vitality_is(f, 0.0f, 0.0f)),
              "variant %u resolved vitality", i);
        CHECK(f && f->firing_tag != WPN_NONE, "variant %u has a firing tag", i);
    }
}

static void v4_damage(void) {
    const wpn_projectile_def_t *pistol = weapon_projectile(weapon_trigger(WPN_PISTOL, 0)->projectile_def);
    const wpn_projectile_def_t *rifle = weapon_projectile(weapon_trigger(WPN_RIFLE, 0)->projectile_def);
    const wpn_projectile_def_t *pbolt = weapon_projectile(weapon_trigger(WPN_PLASMA_PISTOL, 0)->projectile_def);
    const wpn_projectile_def_t *charged = weapon_projectile(weapon_trigger(WPN_PLASMA_PISTOL, 1)->projectile_def);
    const wpn_projectile_def_t *rbolt = weapon_projectile(weapon_trigger(WPN_PLASMA_RIFLE, 0)->projectile_def);
    CHECK(pistol && wpn_projectile_damage(pistol, WPN_DAMAGE_IMPACT) && wpn_projectile_damage(pistol, WPN_DAMAGE_IMPACT)->flags == pistol->impact_flags,
          "the impact flags in the projectile record and the damage record agree");
    CHECK(pistol->impact_flags == 0x2u && wpn_can_cause_headshots(pistol), "pistol bullet: impact_flags 0x2, can cause headshots");
    CHECK(!wpn_can_cause_headshots(rifle) && rifle->impact_flags == 0 && !wpn_can_cause_headshots(pbolt) && !wpn_can_cause_headshots(rbolt),
          "the assault rifle and the plasma bolts cannot (the plasma rifle bolt's 0x804 is the multiplayer headshot bit, damage.c:1257)");
    CHECK(NEAR(wpn_material_modifier(pistol, WPN_MAT_ELITE_ENERGY_SHIELD), 0.8f) && NEAR(wpn_material_modifier(pistol, WPN_MAT_JACKAL_ENERGY_SHIELD), 0.0f) &&
          NEAR(wpn_material_modifier(pistol, WPN_MAT_CYBORG), 1.5f) && NEAR(wpn_material_modifier(pistol, WPN_MAT_ELITE), 1.0f) &&
          NEAR(wpn_material_modifier(pistol, WPN_MAT_CYBORG_ENERGY_SHIELD), 1.0f) && NEAR(wpn_material_modifier(pistol, WPN_MAT_GLASS), 4.0f),
          "pistol: elite shield 0.8, jackal shield 0, cyborg armor 1.5, cyborg shield 1");
    CHECK(NEAR(wpn_material_modifier(rifle, WPN_MAT_ELITE_ENERGY_SHIELD), 0.7f) && NEAR(wpn_material_modifier(rifle, WPN_MAT_JACKAL_ENERGY_SHIELD), 0.0f) &&
          NEAR(wpn_material_modifier(rifle, WPN_MAT_HUNTER_ARMOR), 0.5f), "assault rifle: elite shield 0.7, jackal shield 0");
    CHECK(NEAR(wpn_material_modifier(rbolt, WPN_MAT_ELITE_ENERGY_SHIELD), 2.0f) && NEAR(wpn_material_modifier(rbolt, WPN_MAT_CYBORG), 0.5f) &&
          NEAR(wpn_material_modifier(rbolt, WPN_MAT_CYBORG_ENERGY_SHIELD), 2.0f), "plasma rifle bolt: elite shield 2.0, cyborg armor 0.5, cyborg shield 2.0");
    CHECK(NEAR(wpn_material_modifier(pbolt, WPN_MAT_CYBORG), 0.6f) && NEAR(wpn_material_modifier(pbolt, WPN_MAT_CYBORG_ENERGY_SHIELD), 0.6f) &&
          NEAR(wpn_material_modifier(pbolt, WPN_MAT_ELITE_ENERGY_SHIELD), 2.0f), "plasma pistol bolt: cyborg armor 0.6 and shield 0.6, elite shield 2.0");
    CHECK(NEAR(wpn_material_modifier(charged, WPN_MAT_ELITE_ENERGY_SHIELD), 1.5f) && NEAR(wpn_material_modifier(charged, WPN_MAT_ARMORED_HUMAN), 0.2f) &&
          NEAR(wpn_material_modifier(charged, WPN_MAT_HUMAN), 0.2f) && wpn_projectile_damage(charged, WPN_DAMAGE_IMPACT)->side_effect == WPN_SIDE_EFFECT_EMP,
          "charged plasma pistol bolt: elite shield 1.5, human armor / skin 0.2, EMP");
    CHECK(NEAR(wpn_material_modifier(NULL, WPN_MAT_ELITE) , 1.0f) && NEAR(wpn_material_modifier(pistol, 99), 1.0f) && NEAR(wpn_material_modifier(pistol, WPN_MAT_COUNT), 1.0f),
          "no projectile or a type past the table: no modifier");
    const wpn_projectile_def_t *frag = weapon_projectile(weapon_grenade(0)->projectile_def);
    const wpn_projectile_def_t *plasma = weapon_projectile(weapon_grenade(1)->projectile_def);
    CHECK(wpn_projectile_damage(frag, WPN_DAMAGE_IMPACT) == NULL && wpn_projectile_damage(frag, WPN_DAMAGE_AREA) && NEAR(wpn_material_modifier(frag, WPN_MAT_ELITE), 1.0f) &&
          NEAR(wpn_material_modifier_slot(frag, WPN_DAMAGE_AREA, WPN_MAT_GLASS), 4.0f), "frag grenade: only the explosion has damage");
    CHECK(NEAR(wpn_material_modifier(plasma, WPN_MAT_ELITE_ENERGY_SHIELD), 4.0f) && NEAR(wpn_material_modifier_slot(plasma, WPN_DAMAGE_AREA, WPN_MAT_JACKAL_ENERGY_SHIELD), 1.5f) &&
          wpn_projectile_damage(plasma, WPN_DAMAGE_ATTACHED)->side_effect == WPN_SIDE_EFFECT_EMP, "plasma grenade: the attached damage answers when there is no impact damage");
    CHECK(wpn_projectile_damage(pistol, WPN_DAMAGE_SLOTS) == NULL && wpn_projectile_damage(pistol, WPN_DAMAGE_ATTACHED) == NULL, "slot bounds");
}

static const wpn_body_material_t *material_named(const wpn_body_t *b, unsigned type, unsigned flag, float body_mult) {
    for (unsigned i = 0; i < b->material_count; i++) {
        const wpn_body_material_t *m = wpn_body_material(b, i);
        if (m->type == type && (m->flags & WPN_MATERIAL_HEAD) == flag && NEAR(m->body_mult, body_mult)) return m;
    }
    return NULL;
}

static void v4_bodies(void) {
    const wpn_body_t *p = wpn_player_body();
    CHECK(p && NEAR(p->max_body, 75.0f) && NEAR(p->max_shield, 75.0f) && p->shield_material_type == WPN_MAT_CYBORG_ENERGY_SHIELD,
          "cyborg: 75 body, 75 shield, cyborg energy shield");
    CHECK(p && NEAR(p->shield_stun_time, 6.0f) && NEAR(p->shield_recharge_time, 4.0f) && NEAR(p->shield_recharge_velocity, 1.0f / 120.0f) &&
          NEAR(p->minimum_shield_stun_damage, 0.0f), "cyborg shield: stun 6 s, recharge 4 s = 1/120 per tick, every hit restarts the wait");
    CHECK(p && p->head_material != WPN_NO_MATERIAL && material_named(p, WPN_MAT_CYBORG, WPN_MATERIAL_HEAD, 1.0f) && material_named(p, WPN_MAT_CYBORG, 0, 0.8f),
          "cyborg materials: armor head, armor legs 0.8");
    CHECK(p && NEAR(p->standing_height, 0.7f) && p->band_count[WPN_VIEW_FRONT] >= 2, "cyborg standing height 0.7, front bands");
    const wpn_ai_fire_t *a = wpn_variant_ai_fire(2412);
    const wpn_body_t *e = a ? wpn_body_at(a->body) : NULL;
    CHECK(e && e->material_count == 4 && e->head_material == 0 && NEAR(e->standing_height, 0.8f), "elite: four materials, head first");
    const wpn_body_material_t *head = e ? wpn_body_material(e, e->head_material) : NULL;
    CHECK(head && head->type == WPN_MAT_ELITE && (head->flags & WPN_MATERIAL_HEAD) && NEAR(head->shield_mult, 1.0f) && NEAR(head->body_mult, 1.0f) &&
          NEAR(head->shield_leak, 0.0f) && head->z_lo > 0.69f && head->z_lo < 0.72f && head->z_hi > 0.95f && head->z_hi <= 1.0f, "elite head: material elite, flag, 1 / 1, any head surface from 0.70 of the height");
    CHECK(e && material_named(e, WPN_MAT_ELITE, 0, 0.5f) && material_named(e, WPN_MAT_ELITE, 0, 0.8f), "elite arms body 0.5, legs 0.8");
    int front_head = e ? wpn_body_band_material(e, WPN_VIEW_FRONT, 0.95f) : -1, front_legs = e ? wpn_body_band_material(e, WPN_VIEW_FRONT, 0.1f) : -1;
    int front_body = e ? wpn_body_band_material(e, WPN_VIEW_FRONT, 0.5f) : -1;
    CHECK(front_head == (int)e->head_material && front_legs >= 0 && NEAR(wpn_body_material(e, (unsigned)front_legs)->body_mult, 0.8f) &&
          front_body >= 0 && front_body != front_head && wpn_body_band_material(e, WPN_VIEW_FRONT, -5.0f) == front_legs,
          "elite front bands: head high, legs low, below the first band is the first band");
    CHECK(wpn_body_band_material(e, WPN_VIEWS, 0.5f) == -1 && wpn_body_band_material(NULL, WPN_VIEW_FRONT, 0.5f) == -1, "view / body bounds");
    a = wpn_variant_ai_fire(2408);
    const wpn_body_t *m = a ? wpn_body_at(a->body) : NULL;
    head = m ? wpn_body_material(m, m->head_material) : NULL;
    CHECK(head && head->type == WPN_MAT_HUMAN && NEAR(head->shield_leak, 0.2f) && head->z_lo > 0.83f && head->z_lo < 0.86f &&
          m->shield_material_type == WPN_MAT_ARMORED_HUMAN && material_named(m, WPN_MAT_ARMORED_HUMAN, 0, 0.8f),
          "marine: head human skin, shield leak 0.2, head from 0.84 of the height, shield human armor, legs 0.8");
    a = wpn_variant_ai_fire(2648);
    const wpn_body_t *g = a ? wpn_body_at(a->body) : NULL;
    head = g ? wpn_body_material(g, g->head_material) : NULL;
    CHECK(head && head->type == WPN_MAT_GRUNT && NEAR(head->shield_mult, 0.0f) && NEAR(head->body_mult, 1.0f) && head->z_lo > 0.6f && head->z_lo < 0.7f &&
          material_named(g, WPN_MAT_GRUNT, 0, 0.8f) && g->shield_material_type == WPN_MAT_DIRT && NEAR(g->max_shield, 0.0f), "grunt: head 1.0, body 0.8, no shield");
    CHECK(g && wpn_body_band_material(g, WPN_VIEW_FRONT, 0.75f) == (int)g->head_material && wpn_body_band_material(g, WPN_VIEW_BACK, 0.75f) != (int)g->head_material,
          "grunt: the head is a front band, the methane tank covers it from behind");
    a = wpn_variant_ai_fire(1745);
    const wpn_body_t *c = a ? wpn_body_at(a->body) : NULL;
    CHECK(c && c->head_material != WPN_NO_MATERIAL && c->shield_material_type == WPN_MAT_DIRT && NEAR(c->max_shield, 0.0f), "captain body");
    CHECK(wpn_body_count() == 6 && wpn_body_at(6) == NULL && wpn_body_material(g, g->material_count) == NULL && wpn_body_material(NULL, 0) == NULL, "a10: 6 bodies; bounds");
}

/* c40 has the jackal, the hunter, the sniper and the shotgun: the species and projectiles a10 lacks. */
static void v4_c40(const char *path) {
    CHECK(weapon_defs_load_file(path) == 0, "load %s", path);
    const wpn_projectile_def_t *sniper = weapon_projectile(weapon_trigger(WPN_SNIPER, 0)->projectile_def);
    const wpn_projectile_def_t *shotgun = weapon_projectile(weapon_trigger(WPN_SHOTGUN, 0)->projectile_def);
    CHECK(sniper->impact_flags == 0x2u && wpn_can_cause_headshots(sniper) && NEAR(wpn_material_modifier(sniper, WPN_MAT_ELITE_ENERGY_SHIELD), 2.0f) &&
          NEAR(wpn_material_modifier(sniper, WPN_MAT_JACKAL_ENERGY_SHIELD), 0.0f), "sniper: headshots, elite shield 2.0, jackal shield 0");
    CHECK(!wpn_can_cause_headshots(shotgun) && NEAR(wpn_material_modifier(shotgun, WPN_MAT_JACKAL_ENERGY_SHIELD), 0.0f) &&
          NEAR(wpn_material_modifier(shotgun, WPN_MAT_CYBORG_ENERGY_SHIELD), 0.5f), "shotgun: no headshots, jackal shield 0, cyborg shield 0.5");
    const wpn_ai_fire_t *a = wpn_variant_ai_fire(2436);   /* jackal minor plasma pistol */
    const wpn_body_t *j = a ? wpn_body_at(a->body) : NULL;
    CHECK(a && a->gp_kind == 3 && vitality_is(a, 50.0f, 200.0f) && NEAR(a->rate_of_fire, 6.0f) && NEAR(a->projectile_error, DEG(0.5)) &&
          a->special_fire_mode == WPN_SPECIAL_OVERCHARGE && NEAR(a->special_damage_modifier, 0.4f), "jackal minor: 50 / 200, rof 6, error 0.5 degrees, overcharge");
    CHECK(j && NEAR(j->max_body, 60.0f) && NEAR(j->max_shield, 100.0f) && j->shield_material_type == WPN_MAT_JACKAL_ENERGY_SHIELD && j->material_count == 4 &&
          j->head_material == 1, "jackal body: shield material jackal energy shield, head is the second material");
    const wpn_body_material_t *jh = j ? wpn_body_material(j, j->head_material) : NULL;
    CHECK(jh && NEAR(jh->shield_leak, 1.0f) && NEAR(jh->shield_mult, 0.0f) && NEAR(jh->body_mult, 1.0f) && jh->z_lo > 0.85f && jh->z_lo < 0.92f,
          "jackal head: leak 1.0 (the shield cannot block it), head from 0.89");
    a = wpn_variant_ai_fire(2527);
    CHECK(a && vitality_is(a, 75.0f, 250.0f) && NEAR(a->projectile_error, 0.0f), "jackal major: 75 / 250, error 0 (the trigger's own)");
    a = wpn_variant_ai_fire(2530);   /* hunter */
    const wpn_body_t *h = a ? wpn_body_at(a->body) : NULL;
    CHECK(a && a->gp_kind == 5 && vitality_is(a, 225.0f, 0.0f) && h && NEAR(h->max_body, 200.0f), "hunter: variant 225 / 0 over the collision model's 200");
    CHECK(wpn_player_body() && NEAR(wpn_player_body()->max_body, 75.0f) && wpn_body_count() == 13, "c40: 13 bodies, the cyborg among them");
    /* the Flood, the sentinel and their melee numbers (tools/assets/actor_kinds.py gp_kind, ai/actions.c:2283 berserk melee range for a weaponless actor) */
    a = wpn_variant_ai_fire(2695);   /* floodcombat elite unarmed */
    CHECK(a && a->gp_kind == 6 && vitality_is(a, 100.0f, 0.0f) && NEAR(a->melee_range, 4.0f) && NEAR(a->berserk_melee_range, 14.0f) && NEAR(a->melee_attack_delay, 2.0f),
          "floodcombat elite unarmed: kind 6, 100 / 0, melee range 4, berserk melee range 14, delay 2");
    a = wpn_variant_ai_fire(2666);   /* floodcombat elite assault rifle */
    CHECK(a && a->gp_kind == 6 && vitality_is(a, 120.0f, 0.0f) && NEAR(a->melee_range, 1.75f), "floodcombat elite assault rifle: kind 6, 120 / 0, melee range 1.75");
    a = wpn_variant_ai_fire(2704);   /* floodcombat_human unarmed */
    CHECK(a && a->gp_kind == 6 && vitality_is(a, 100.0f, 0.0f) && NEAR(a->berserk_melee_range, 6.0f), "floodcombat_human unarmed: kind 6, 100 / 0, berserk melee range 6");
    a = wpn_variant_ai_fire(2619);   /* flood_infection */
    const wpn_body_t *ib = a ? wpn_body_at(a->body) : NULL;
    CHECK(a && a->gp_kind == 7 && vitality_is(a, 0.01f, 0.0f) && NEAR(a->berserk_melee_range, 1.5f) && NEAR(a->melee_attack_delay, 3.0f) && ib && NEAR(ib->max_body, 80.0f),
          "flood_infection: kind 7, 0.01 / 0 over the collision model's 80, berserk melee range 1.5, delay 3");
    a = wpn_variant_ai_fire(2641);   /* floodcarrier */
    CHECK(a && a->gp_kind == 8 && vitality_is(a, 50.0f, 0.0f) && NEAR(a->berserk_melee_range, 4.5f) && NEAR(a->melee_attack_delay, 0.0f), "floodcarrier: kind 8, 50 / 0, berserk melee range 4.5, delay 0");
    a = wpn_variant_ai_fire(2325);   /* sentinel */
    const wpn_body_t *sb = a ? wpn_body_at(a->body) : NULL;
    CHECK(a && a->gp_kind == 9 && vitality_is(a, 80.0f, 0.0f) && sb && NEAR(sb->max_shield, 80.0f), "sentinel: kind 9, variant 80 / 0 over the collision model's 80 / 80");
    a = wpn_variant_ai_fire(2731);   /* sentinel_shielded major */
    CHECK(a && a->gp_kind == 9 && vitality_is(a, 80.0f, 80.0f), "sentinel_shielded major: kind 9, 80 / 80");
}

/* ---- a synthetic v4 blob: every block written from known numbers, read back through the accessors, then broken in turn ---- */
#define SYN_BODIES 2
#define SYN_VARIANTS 2
#define SYN_PROJECTILES 2
#define SYN_DAMAGES 3
#define SYN_TRIGGERS 1   /* v6: the one vehicle weapon's trigger */
static uint8_t syn[9216];
static uint32_t syn_off[21];

static void put16(uint32_t at, uint16_t v) { memcpy(syn + at, &v, 2); }
static void put32(uint32_t at, uint32_t v) { memcpy(syn + at, &v, 4); }
/* the synthetic blob is version 10: a 192 byte AI fire row (the head up to encounter_grenade_timeout, then the four byte tail) */
static void put_ai_v10(uint32_t at, const wpn_ai_fire_t *a) { memcpy(syn + at, a, 188u); memcpy(syn + at + 188u, &a->defense, 4u); }

static uint32_t build_synthetic(void) {
    memset(syn, 0, sizeof(syn));
    const uint32_t sizes[21] = { (WPN_TYPES + 1) * sizeof(wpn_def_t), SYN_TRIGGERS * sizeof(wpn_trigger_def_t), 0, SYN_VARIANTS * sizeof(wpn_variant_t), 0,
                                 SYN_PROJECTILES * sizeof(wpn_projectile_def_t),
                                 sizeof(wpn_response_t), sizeof(wpn_difficulty_t), SYN_VARIANTS * 192u, SYN_DAMAGES * 144u,   /* the synthetic blob is version 10: the 144 byte damage record */
                                 SYN_PROJECTILES * sizeof(wpn_projectile_damage_t), SYN_BODIES * sizeof(wpn_body_t),
                                 WPN_TYPES * sizeof(wpn_melee_t) + WPN_MAT_COUNT * 4,
                                 192u, sizeof(wpn_mount_t), 4u * (SYN_TRIGGERS + SYN_PROJECTILES), 0,   /* v6: vfire, mounts, sounds; v7: no defense rows */
                                 SYN_VARIANTS * sizeof(wpn_appear_t), sizeof(wpn_tint_t),   /* v8: the appearance rows, one tint */
                                 SYN_VARIANTS * sizeof(wpn_ccpick_t), 3 * sizeof(wpn_palette_t) };   /* v9: the picks, three palette rows */
    uint32_t at = 144;
    for (int i = 0; i < 21; i++) { syn_off[i] = at; at += sizes[i]; }
    memcpy(syn, "DCWP", 4);
    put16(4, 10); put16(6, WPN_TYPES + 1); put16(8, SYN_TRIGGERS); put16(10, 0); put16(12, SYN_VARIANTS); put16(14, 0);
    put32(16, syn_off[0]); put32(20, syn_off[1]); put32(24, syn_off[2]); put32(28, syn_off[3]); put32(32, syn_off[4]);
    put16(36, SYN_PROJECTILES); put16(38, 1); put32(40, syn_off[5]); put32(44, syn_off[6]);
    put32(48, syn_off[7]); put32(52, syn_off[8]); put32(56, syn_off[9]); put32(60, syn_off[10]); put32(64, syn_off[11]);
    put16(68, SYN_DAMAGES); put16(70, SYN_BODIES); put16(72, 1); put16(74, 0); put32(76, syn_off[12]);
    put16(80, 1); put16(82, 1); put32(84, syn_off[13]); put32(88, syn_off[14]); put32(92, syn_off[15]);   /* v6: one vehicle weapon, one mount */
    put16(96, 2); put16(98, 0); put32(100, 0x447A0000u); put32(104, 0x447A0000u); put32(108, 0x447A0000u);   /* v6: the run-over damage: damage effect 2, 1000 */
    put32(112, syn_off[16]); put16(116, 0); put16(118, 0);   /* v7: the defense block, empty */
    put32(120, syn_off[17]); put32(124, syn_off[18]); put16(128, 1); put16(130, 0);   /* v8: variant 0 has the one tint (the Jackal shield's numbers) */
    put32(132, syn_off[19]); put32(136, syn_off[20]); put16(140, 3); put16(142, 0);   /* v9: variant 0's change colour A has two rows, C one */
    for (int k = 0; k < SYN_VARIANTS; k++) {
        wpn_ccpick_t pk; memset(&pk, 0, sizeof(pk));
        for (int c = 0; c < WPN_CHANGE_COLORS; c++) pk.first[2 * c] = WPN_NO_PALETTE;
        if (k == 0) { pk.first[0] = 0; pk.first[1] = 2; pk.first[4] = 2; pk.first[5] = 1; }
        memcpy(syn + syn_off[19] + k * sizeof(pk), &pk, sizeof(pk));
    }
    {
        const wpn_palette_t rows[3] = { { 32768, { 255, 0, 0 }, { 255, 0, 0 } }, { 65535, { 0, 0, 255 }, { 0, 0, 255 } }, { 65535, { 33, 54, 255 }, { 33, 54, 255 } } };
        memcpy(syn + syn_off[20], rows, sizeof(rows));
    }
    for (int k = 0; k < SYN_VARIANTS; k++) {
        wpn_appear_t ap; memset(&ap, 0xFF, sizeof(ap));
        ap.change_color[2][0] = 33; ap.change_color[2][1] = 54; ap.change_color[2][2] = 255;
        ap.tint_first = k == 0 ? 0 : WPN_NO_TINT; ap.tint_count = k == 0 ? 1 : 0; ap.pad[0] = ap.pad[1] = 0;
        memcpy(syn + syn_off[17] + k * sizeof(ap), &ap, sizeof(ap));
    }
    {
        wpn_tint_t t; memset(&t, 0, sizeof(t));
        t.model_tag = 2628; t.shader = 6; t.source = 2; t.input = WPN_TINT_IN_SHIELD_DAMAGE; t.map = 2; t.bounds = WPN_TINT_BOUNDS_NORMALIZE;
        t.lower[1] = t.lower[2] = t.lower[3] = 1.0f; t.upper[0] = t.upper[1] = t.upper[2] = t.upper[3] = 1.0f; t.color1[1] = 1.0f; t.fn_lower = 0.5f; t.fn_upper = 1.0f;
        memcpy(syn + syn_off[18], &t, sizeof(t));
    }
    {   /* the vehicle weapon (record 8): one trigger (index 0) on projectile 1, chamber 9 ticks, a charge sound; its gunner fire row; a turret mount */
        wpn_def_t w; memset(&w, 0, sizeof(w)); w.tag = 900; w.trigger_count = 1; w.first_trigger = 0; w.chamber_ticks = 9; w.charge_sound = 4321;
        w.rounds_loaded_maximum = 10; w.rounds_reloaded = 10; w.rounds_total_initial = 50;
        memcpy(syn + syn_off[0] + WPN_TYPES * sizeof(w), &w, sizeof(w));
        wpn_trigger_def_t t; memset(&t, 0, sizeof(t)); t.projectile_def = 1; t.rof_initial = t.rof_final = 4.0f; t.rounds_per_shot = 1; t.projectiles_per_shot = 1;
        memcpy(syn + syn_off[1], &t, sizeof(t));
        wpn_ai_fire_t a; memset(&a, 0, sizeof(a)); a.firing_tag = 901; a.body = WPN_NO_BODY; a.maximum_firing_range = 40.0f; a.rate_of_fire = 2.0f; a.defense = WPN_NO_DEFENSE;
        put_ai_v10(syn_off[13], &a);
        wpn_mount_t mt; memset(&mt, 0, sizeof(mt)); mt.vehi_tag = 800; mt.weapon = WPN_TYPES; mt.marker_count[0] = 3; mt.flags = WPN_MOUNT_AIM_SCREEN;
        mt.yaw_lo = -3.0f; mt.yaw_hi = 3.0f; mt.pitch_lo = -0.4f; mt.pitch_hi = 0.8f; mt.aim_velocity = 0.1f; mt.aim_accel = 0.01f;
        for (int k = 0; k < 3; k++) { mt.marker[0][k][0] = 0.85f; mt.marker[0][k][1] = 0.1f * (float)(k - 1); mt.marker[0][k][2] = 0.8f; mt.marker[0][k][3] = 1.0f; }
        memcpy(syn + syn_off[14], &mt, sizeof(mt));
        put32(syn_off[15], 1234u);                                                  /* trigger 0's charging sound */
        for (int k = 0; k < SYN_PROJECTILES; k++) put32(syn_off[15] + 4u * (SYN_TRIGGERS + (uint32_t)k), k == 1 ? 2780u : WPN_NONE);   /* projectile 1's super detonation */
    }
    for (int k = 0; k < WPN_TYPES; k++) {   /* melee: weapon 3 has a swing, the rest none */
        wpn_melee_t m; memset(&m, 0, sizeof(m)); m.damage_sound = m.anim_sound = WPN_NONE; m.damage = m.response = WPN_NO_DAMAGE;
        if (k == 3) { m.damage_sound = 77; m.anim_sound = 78; m.damage_min = 40.0f; m.damage_lo = 50.0f; m.damage_hi = 60.0f; m.response_hi = 2.0f;
                      m.damage = 2; m.response = 1; m.fp_ticks = 40; m.key_frame = 6; m.sound_frame = 2; }
        memcpy(syn + syn_off[12] + k * sizeof(m), &m, sizeof(m));
    }
    for (int t = 0; t < WPN_MAT_COUNT; t++) put32(syn_off[12] + WPN_TYPES * (uint32_t)sizeof(wpn_melee_t) + 4u * (uint32_t)t, t == 7 ? 4242u : WPN_NONE);
    for (int k = 0; k < WPN_TYPES; k++) {   /* zeroed weapons: tag NONE */
        wpn_def_t w; memset(&w, 0, sizeof(w)); w.tag = WPN_NONE;
        memcpy(syn + syn_off[0] + k * sizeof(w), &w, sizeof(w));
    }
    for (int k = 0; k < SYN_VARIANTS; k++) {
        wpn_variant_t v; memset(&v, 0, sizeof(v));
        v.variant_tag = 10u + 10u * (unsigned)k; v.ai_trigger = WPN_NO_TRIGGER; v.body_vitality = 5.0f + (float)k;
        memcpy(syn + syn_off[3] + k * sizeof(v), &v, sizeof(v));
        wpn_ai_fire_t a; memset(&a, 0, sizeof(a));
        a.firing_tag = v.variant_tag; a.body = k == 0 ? 1 : WPN_NO_BODY; a.gp_kind = (uint8_t)(k + 2); a.special_fire_mode = WPN_SPECIAL_OVERCHARGE;
        a.body_vitality = 12.5f + (float)k; a.shield_vitality = 33.0f; a.rate_of_fire = 6.5f; a.projectile_error = 0.0123f;
        a.first_burst_delay_lo = 0.1f; a.first_burst_delay_hi = 0.2f; a.new_target_pattern_time = 9.0f; a.weapon_damage_modifier = 0.25f;
        a.burst_origin_radius = 0.7f; a.burst_return_hi = 0.8f; a.burst_separation_hi = 2.5f;
        a.new_target = (wpn_ai_pattern_t){ 1.0f, 2.0f, 3.0f, 4.0f }; a.moving.error = 5.0f; a.berserk.rate_of_fire = 6.0f;
        a.melee_attack_delay = 4.5f; a.encounter_grenade_timeout = 7.0f;
        a.defense = WPN_NO_DEFENSE;   /* v7 */
        put_ai_v10(syn_off[8] + k * 192u, &a);
    }
    for (int k = 0; k < SYN_PROJECTILES; k++) {
        wpn_projectile_def_t p; memset(&p, 0, sizeof(p)); p.tag = 100u + (unsigned)k;
        memcpy(syn + syn_off[5] + k * sizeof(p), &p, sizeof(p));
        wpn_projectile_damage_t pd = { { WPN_NO_DAMAGE, WPN_NO_DAMAGE, WPN_NO_DAMAGE, WPN_NO_DAMAGE } };
        if (k == 0) { pd.damage[WPN_DAMAGE_IMPACT] = 0; pd.damage[WPN_DAMAGE_ATTACHED] = 1; }
        else pd.damage[WPN_DAMAGE_ATTACHED] = 2;
        memcpy(syn + syn_off[10] + k * sizeof(pd), &pd, sizeof(pd));
    }
    for (int r = 0; r < WPN_DIFF_ROWS; r++) {
        wpn_difficulty_t d; memcpy(&d, syn + syn_off[7], sizeof(d));
        for (int l = 0; l < WPN_DIFFICULTIES; l++) d.rows[r][l] = (float)r + 0.25f * (float)l;
        memcpy(syn + syn_off[7], &d, sizeof(d));
    }
    for (int k = 0; k < SYN_DAMAGES; k++) {
        wpn_damage_def_t d; memset(&d, 0, sizeof(d));
        d.flags = k == 0 ? WPN_DAMAGE_CAN_CAUSE_HEADSHOTS : 0; d.side_effect = (uint8_t)(k == 1 ? WPN_SIDE_EFFECT_EMP : 0);
        for (int t = 0; t < WPN_MAT_COUNT; t++) d.material_modifier[t] = k == 0 ? 1.0f + 0.01f * (float)t : k == 1 ? 0.5f : 2.0f;
        d.vehicle_passthrough_penalty = k == 0 ? 0.25f : 0.0f;
        memcpy(syn + syn_off[9] + k * 144u, &d, 144u);   /* a v10 record is the first 144 bytes */
    }
    for (int k = 0; k < SYN_BODIES; k++) {
        wpn_body_t b; memset(&b, 0, sizeof(b));
        b.coll_tag = 500u + (unsigned)k; b.max_body = 75.0f; b.max_shield = 60.0f; b.shield_recharge_velocity = 0.01f; b.shield_stun_time = 6.0f;
        b.standing_height = 0.8f; b.shield_material_type = WPN_MAT_ELITE_ENERGY_SHIELD; b.material_count = 2; b.head_material = 0;
        b.materials[0] = (wpn_body_material_t){ WPN_MAT_ELITE, WPN_MATERIAL_HEAD, { 0, 0 }, 0.1f, 1.0f, 2.0f, 0.7f, 1.0f };
        b.materials[1] = (wpn_body_material_t){ WPN_MAT_HUMAN, 0, { 0, 0 }, 0.0f, 0.5f, 0.8f, 0.0f, 0.7f };
        b.band_count[WPN_VIEW_FRONT] = 2; b.band_count[WPN_VIEW_BACK] = 1;
        b.bands[WPN_VIEW_FRONT][0] = (wpn_body_band_t){ -1.0f, 1, { 0, 0, 0 } };
        b.bands[WPN_VIEW_FRONT][1] = (wpn_body_band_t){ 0.7f, 0, { 0, 0, 0 } };
        b.bands[WPN_VIEW_BACK][0] = (wpn_body_band_t){ -1.0f, 1, { 0, 0, 0 } };
        memcpy(syn + syn_off[11] + k * sizeof(b), &b, sizeof(b));
    }
    return at;
}

static void synthetic(void) {
#if WPN_H2_KINDS
    printf("SKIP synthetic blob: version 10, the Halo 2 rows need version 14\n");
    return;
#endif
    uint32_t n = build_synthetic();
    CHECK(weapon_defs_load(syn, n) == 0 && weapon_defs_loaded(), "the synthetic v6 blob loads");
    {   /* v6 readers */
        const wpn_def_t *v = weapon_def_any(WPN_TYPES);
        const wpn_mount_t *mt = wpn_mount_for_vehi(800);
        CHECK(wpn_vehicle_weapon_count() == 1 && v && v->tag == 900 && v->chamber_ticks == 9 && weapon_def_any(WPN_TYPES + 1) == NULL &&
              weapon_def_any(WPN_PISTOL) == weapon_def(WPN_PISTOL) && weapon_def(WPN_TYPES)->tag == WPN_NONE, "vehicle weapon record 8, the kinds unchanged");
        CHECK(weapon_trigger_any(WPN_TYPES, 0) && weapon_trigger_any(WPN_TYPES, 0)->projectile_def == 1 && weapon_trigger_any(WPN_TYPES, 1) == NULL, "its trigger");
        CHECK(wpn_vehicle_ai_fire(WPN_TYPES) && wpn_vehicle_ai_fire(WPN_TYPES)->firing_tag == 901 && NEAR(wpn_vehicle_ai_fire(WPN_TYPES)->maximum_firing_range, 40.0f) &&
              wpn_vehicle_ai_fire(WPN_PISTOL) == NULL, "the gunner's fire row");
        CHECK(mt && mt->weapon == WPN_TYPES && mt->marker_count[0] == 3 && NEAR(mt->pitch_hi, 0.8f) && wpn_mount_for_vehi(801) == NULL && wpn_mount_count() == 1 &&
              wpn_mount_at(0) == mt, "the mount by vehi tag");
        CHECK(wpn_trigger_charging_sound(0) == 1234 && wpn_trigger_charging_sound(1) == WPN_NONE && weapon_charge_sound(WPN_TYPES) == 1234,
              "charging sound: the trigger's first");
        CHECK(wpn_projectile_super_sound(weapon_projectile(1)) == 2780 && wpn_projectile_super_sound(weapon_projectile(0)) == WPN_NONE &&
              wpn_projectile_super_sound(NULL) == WPN_NONE, "super detonation sound by projectile");
        CHECK(NEAR(wpn_damage_at(0)->vehicle_passthrough_penalty, 0.25f), "the damage passthrough penalty");
        float vc[3] = { 0, 0, 0 };
        CHECK(wpn_vehicle_collision(vc) == wpn_damage_at(2) && NEAR(vc[1], 1000.0f), "the run-over damage effect and amounts");
    }
    CHECK(wpn_variant_count() == 2 && wpn_body_count() == 2 && wpn_player_body() == wpn_body_at(1), "synthetic counts, player body 1");
    {   /* v8: the appearance rows and the tint */
        const wpn_appear_t *a0 = wpn_appear_at(0), *a1 = wpn_appear_at(1);
        const wpn_tint_t *t = wpn_tint_at(0);
        CHECK(a0 && a1 && wpn_appear_at(2) == NULL && a0->tint_first == 0 && a0->tint_count == 1 && a1->tint_first == WPN_NO_TINT &&
              a0->change_color[2][2] == 255 && a0->change_color[0][0] == 255, "v8 appearance rows read back");
        CHECK(t && t->model_tag == 2628 && t->shader == 6 && t->source == 2 && NEAR(t->fn_lower, 0.5f) && wpn_tint_at(1) == NULL, "v8 tint row reads back");
        const wpn_ccpick_t *k0 = wpn_ccpick_at(0), *k1 = wpn_ccpick_at(1);
        CHECK(k0 && k1 && wpn_ccpick_at(2) == NULL && k0->first[0] == 0 && k0->first[1] == 2 && k0->first[4] == 2 && k1->first[0] == WPN_NO_PALETTE &&
              wpn_palette_at(2) && wpn_palette_at(2)->lower[2] == 255 && wpn_palette_at(3) == NULL, "v9 pick and palette rows read back");
    }
    {
        const wpn_melee_t *m = weapon_melee(3);
        CHECK(m->damage_sound == 77 && m->anim_sound == 78 && NEAR(m->damage_lo, 50.0f) && NEAR(m->response_hi, 2.0f) && m->damage == 2 && m->response == 1 &&
              m->fp_ticks == 40 && m->key_frame == 6 && m->sound_frame == 2 && weapon_melee(0)->fp_ticks == 0 && weapon_melee(0)->damage == WPN_NO_DAMAGE &&
              weapon_melee_hit_sound(7) == 4242 && weapon_melee_hit_sound(6) == WPN_NONE && weapon_melee_hit_sound(WPN_MAT_COUNT) == WPN_NONE &&
              wpn_damage_at(2) && wpn_damage_at(SYN_DAMAGES) == NULL && wpn_damage_at(WPN_NO_DAMAGE) == NULL, "melee block reads back");
    }
    CHECK(NEAR(wpn_difficulty(5, 0), 5.0f) && NEAR(wpn_difficulty(5, 3), 5.75f) && NEAR(wpn_difficulty(WPN_DIFF_ROWS - 1, 2), 19.5f), "difficulty rows read back");
    const wpn_ai_fire_t *a = wpn_variant_ai_fire(10), *b = wpn_variant_ai_fire(20);
    CHECK(a && b && a != b && a->firing_tag == 10 && b->firing_tag == 20 && a->gp_kind == 2 && b->gp_kind == 3, "variants are found by tag, each with its own row");
    CHECK(a->body == 1 && b->body == WPN_NO_BODY && NEAR(a->body_vitality, 12.5f) && NEAR(b->body_vitality, 13.5f) && NEAR(a->shield_vitality, 33.0f) &&
          NEAR(a->rate_of_fire, 6.5f) && NEAR(a->projectile_error, 0.0123f) && NEAR(a->first_burst_delay_hi, 0.2f) && NEAR(a->new_target_pattern_time, 9.0f) &&
          NEAR(a->weapon_damage_modifier, 0.25f) && NEAR(a->burst_origin_radius, 0.7f) && NEAR(a->burst_return_hi, 0.8f) && NEAR(a->burst_separation_hi, 2.5f) &&
          NEAR(a->new_target.separation, 2.0f) && NEAR(a->new_target.error, 4.0f) && NEAR(a->moving.error, 5.0f) && NEAR(a->berserk.rate_of_fire, 6.0f) &&
          NEAR(a->melee_attack_delay, 4.5f) && NEAR(a->encounter_grenade_timeout, 7.0f) && a->special_fire_mode == WPN_SPECIAL_OVERCHARGE, "AI fire fields read back");
    const wpn_projectile_def_t *p0 = weapon_projectile(0), *p1 = weapon_projectile(1);
    CHECK(p0 && p1 && wpn_can_cause_headshots(p0) && !wpn_can_cause_headshots(p1), "headshot flag by projectile");
    CHECK(NEAR(wpn_material_modifier(p0, 7), 1.07f) && NEAR(wpn_material_modifier_slot(p0, WPN_DAMAGE_ATTACHED, 7), 0.5f) && NEAR(wpn_material_modifier(p1, 7), 2.0f) &&
          NEAR(wpn_material_modifier(p0, WPN_MAT_COUNT - 1), 1.32f) && NEAR(wpn_material_modifier(p0, WPN_MAT_COUNT), 1.0f) && wpn_projectile_damage(p1, WPN_DAMAGE_AREA) == NULL,
          "modifiers by slot; impact first, attached when no impact; past the table 1.0");
    const wpn_body_t *body = wpn_body_at(0);
    CHECK(body && body->coll_tag == 500 && NEAR(body->max_shield, 60.0f) && NEAR(body->shield_recharge_velocity, 0.01f) && NEAR(body->shield_stun_time, 6.0f) &&
          body->shield_material_type == WPN_MAT_ELITE_ENERGY_SHIELD, "body fields read back");
    CHECK(wpn_body_band_material(body, WPN_VIEW_FRONT, 0.0f) == 1 && wpn_body_band_material(body, WPN_VIEW_FRONT, 0.69f) == 1 && wpn_body_band_material(body, WPN_VIEW_FRONT, 0.7f) == 0 &&
          wpn_body_band_material(body, WPN_VIEW_FRONT, 3.0f) == 0 && wpn_body_band_material(body, WPN_VIEW_BACK, 3.0f) == 1 && wpn_body_band_material(body, WPN_VIEW_LEFT, 0.5f) == -1,
          "band lookup: the last band at or below z; no bands for a view: -1");
    CHECK(NEAR(wpn_body_material(body, 0)->body_mult, 2.0f) && NEAR(wpn_body_material(body, 1)->shield_mult, 0.5f) && wpn_body_material(body, 2) == NULL, "materials");

    /* every break below must be refused, the good table kept */
    struct { const char *what; uint32_t at; uint32_t value; int bytes; } breaks[] = {
        { "version 3", 4, 3, 2 }, { "version 4", 4, 4, 2 }, { "version 5", 4, 5, 2 }, { "version 6", 4, 6, 2 }, { "version 7", 4, 7, 2 }, { "version 8", 4, 8, 2 }, { "version 9", 4, 9, 2 }, { "version 11", 4, 11, 2 }, { "magic", 0, 0x58585858u, 4 },
        { "weapon count not 8 + the vehicle weapons", 6, 8, 2 }, { "vehicle weapon count past the table", 80, 9, 2 },
        { "mount count past the table", 82, 13, 2 }, { "vfire block moved", 84, 96, 4 },
        { "mount names a player kind", syn_off[14] + offsetof(wpn_mount_t, weapon), 3, 2 },
        { "mount names a weapon past the table", syn_off[14] + offsetof(wpn_mount_t, weapon), 9, 2 },
        { "mount with 5 markers", syn_off[14] + offsetof(wpn_mount_t, marker_count), 5, 1 },
        { "mount NaN marker", syn_off[14] + offsetof(wpn_mount_t, marker) + 4 * 47, 0x7FC00000u, 4 },
        { "mount yaw bounds inverted", syn_off[14] + offsetof(wpn_mount_t, yaw_lo), 0x40800000u, 4 },
        { "vehicle weapon trigger past the table", syn_off[0] + WPN_TYPES * sizeof(wpn_def_t) + offsetof(wpn_def_t, first_trigger), 1, 1 },
        { "AI fire row names a defense row past the (empty) table", syn_off[8] + 188u, 0, 1 }   /* the v10 record's tail starts at 188 */,
        { "gunner fire row with a body", syn_off[13] + offsetof(wpn_ai_fire_t, body), 0, 2 },
        { "gunner fire row NaN", syn_off[13] + offsetof(wpn_ai_fire_t, rate_of_fire), 0x7FC00000u, 4 },
        { "run-over damage effect past the table", 96, 3, 2 }, { "run-over damage NaN", 104, 0x7FC00000u, 4 },
        { "melee damage names a missing damage effect", syn_off[12] + 3 * sizeof(wpn_melee_t) + offsetof(wpn_melee_t, damage), 3, 1 },
        { "melee response names a missing damage effect", syn_off[12] + 3 * sizeof(wpn_melee_t) + offsetof(wpn_melee_t, response), 9, 1 },
        { "melee NaN damage", syn_off[12] + 3 * sizeof(wpn_melee_t) + offsetof(wpn_melee_t, damage_lo), 0x7FC00000u, 4 },
        { "melee block moved", 76, 96, 4 },
        { "AI fire body index past the bodies", syn_off[8] + offsetof(wpn_ai_fire_t, body), 2, 2 },
        { "AI fire NaN", syn_off[8] + offsetof(wpn_ai_fire_t, rate_of_fire), 0x7FC00000u, 4 },
        { "AI fire infinity in the last float", syn_off[8] + offsetof(wpn_ai_fire_t, encounter_grenade_timeout), 0x7F800000u, 4 },
        { "difficulty NaN", syn_off[7] + 4 * 7, 0x7FC00000u, 4 },
        { "damage modifier infinity", syn_off[9] + offsetof(wpn_damage_def_t, material_modifier) + 4 * 32, 0xFF800000u, 4 },
        { "damage side effect past EMP", syn_off[9] + offsetof(wpn_damage_def_t, side_effect), 4, 1 },
        { "projectile names a damage effect that is not there", syn_off[10] + 1, 3, 1 },
        { "body: 9 materials", syn_off[11] + offsetof(wpn_body_t, material_count), 9, 1 },
        { "body: head material past the list", syn_off[11] + offsetof(wpn_body_t, head_material), 2, 1 },
        { "body: more than 8 bands", syn_off[11] + offsetof(wpn_body_t, band_count), 9, 1 },
        { "body: a band names a missing material", syn_off[11] + offsetof(wpn_body_t, bands) + 8 + 4, 2, 1 },
        { "body: NaN max shield", syn_off[11] + offsetof(wpn_body_t, max_shield), 0x7FC00000u, 4 },
        { "body: NaN in a material", syn_off[11] + offsetof(wpn_body_t, materials) + offsetof(wpn_body_material_t, z_hi), 0x7FC00000u, 4 },
        { "player body past the bodies", 72, 2, 2 },
        { "damage count past the table", 68, 33, 2 }, { "body count past the table", 70, 17, 2 },
        { "difficulty block moved", 48, 0, 4 },
        { "v8 tint: a fifth change colour", syn_off[18] + offsetof(wpn_tint_t, source), 4, 1 },
        { "v8 tint: a transition past cosine", syn_off[18] + offsetof(wpn_tint_t, map), 6, 1 },
        { "v8 tint: a colour past 1", syn_off[18] + offsetof(wpn_tint_t, lower) + 4, 0x40000000u, 4 },
        { "v8 tint: NaN bound", syn_off[18] + offsetof(wpn_tint_t, fn_upper), 0x7FC00000u, 4 },
        { "v8 appearance: tint rows past the table", syn_off[17] + offsetof(wpn_appear_t, tint_count), 2, 1 },
        { "v8 tint count past the table", 128, WPN_MAX_TINTS + 1, 2 },
        { "v9 pick: rows past the palette", syn_off[19] + 1, 4, 1 },
        { "v9 pick: a first row with no count", syn_off[19] + 5, 0, 1 },
        { "v9 pick: no row with a count", syn_off[19] + 8 + 1, 1, 1 },
        { "v9 palette count past the table", 140, WPN_MAX_PALETTE + 1, 2 },
    };
    for (unsigned k = 0; k < sizeof(breaks) / sizeof(breaks[0]); k++) {
        uint8_t saved[4];
        memcpy(saved, syn + breaks[k].at, 4);
        if (breaks[k].bytes == 1) syn[breaks[k].at] = (uint8_t)breaks[k].value;
        else if (breaks[k].bytes == 2) put16(breaks[k].at, (uint16_t)breaks[k].value);
        else put32(breaks[k].at, breaks[k].value);
        CHECK(weapon_defs_load(syn, n) < 0, "%s is refused", breaks[k].what);
        memcpy(syn + breaks[k].at, saved, 4);
    }
    {   /* bands that fall: the second band's z below the first band's */
        wpn_body_t bad;
        memcpy(&bad, syn + syn_off[11], sizeof(bad));
        wpn_body_t keep = bad;
        bad.bands[WPN_VIEW_FRONT][0].z_lo = 0.9f;
        memcpy(syn + syn_off[11], &bad, sizeof(bad));
        CHECK(weapon_defs_load(syn, n) < 0, "bands out of order are refused");
        memcpy(syn + syn_off[11], &keep, sizeof(keep));
    }
    CHECK(weapon_defs_load(syn, n - 1) < 0 && weapon_defs_load(syn, n + 4) < 0 && weapon_defs_load(syn, 111) < 0, "short / long blobs are refused");
    CHECK(weapon_defs_load(syn, n) == 0, "the intact blob still loads");
    CHECK(wpn_variant_ai_fire(10) && NEAR(wpn_variant_ai_fire(10)->body_vitality, 12.5f), "and the table is the intact one");
}

static int fires(int ev) { return ev & (WPN_EV_FIRE | WPN_EV_FIRE2); }

/* bipeds.c:4348-4406 the player's swing: length = the animation's frames less a quarter, the blow `key frame` ticks in (frames - key frame
 * counted from the end, less the same quarter), the weapon busy meanwhile. Same numbers for the built-in pistol and a10's weapons.bin. */
#if WPN_H2_KINDS
/* The lunge moves the blow later; a tick past the swing's end is refused. */
static void melee_blow_moved(void) {
    weapon_t w;
    weapon_init(&w);
    CHECK(weapon_melee_begin(&w, 0) == 1 && w.melee_ticks == 34 && w.melee_attack_tick == 30, "pistol swing");
    weapon_melee_set_blow(&w, 99);
    CHECK(w.melee_attack_tick == 30, "a blow past the swing is refused (%d)", w.melee_attack_tick);
    weapon_melee_set_blow(&w, 10);
    int hit_call = 0;
    for (int call = 1; weapon_melee_busy(&w) && call < 100; call++) {
        if (weapon_melee_update(&w, TICK) & WPN_MELEE_HIT)
            hit_call = call;
    }
    CHECK(hit_call == 11, "the blow moved to elapsed tick 10 lands on the 11th update (%d)", hit_call);
}
#endif

static void melee_swing(void) {
    weapon_t w;
    weapon_init(&w);
    const wpn_melee_t *m = weapon_melee(WPN_PISTOL);
    CHECK(m->fp_ticks == 45 && m->key_frame == 4 && NEAR(m->damage_min, 40.0f) && NEAR(m->damage_lo, 50.0f) && NEAR(m->damage_hi, 60.0f) && m->damage_sound == 2142 &&
          m->anim_sound == 2148, "pistol melee: 45 frames, key frame 4, jpt 40 / 50-60, sounds 2142 / 2148");
    CHECK(weapon_melee(WPN_RIFLE)->fp_ticks == 37 && weapon_melee(WPN_RIFLE)->key_frame == 3 && weapon_melee(WPN_SNIPER)->fp_ticks == 0 && weapon_melee(99)->fp_ticks == 0,
          "rifle 37 / 3; a weapon the map lacks and a bad kind have no swing");
    CHECK(weapon_melee_begin(&w, 1) == 0 && !weapon_melee_busy(&w), "no swing while zoomed (bipeds.c:4362 current_zoom_level == NONE)");
    w.trigger_state = WPN_TRIGGER_CHARGING;
    CHECK(weapon_melee_begin(&w, 0) == 0, "no swing while the trigger charges (weapons.c:756 weapon_overcharged)");
    w.trigger_state = WPN_TRIGGER_IDLE;
    w.mag = 5; w.reserve = 30;
    CHECK(weapon_update(&w, TICK, 0, 1, eye, dir) & WPN_EV_RELOAD && w.reload_t > 0.0f, "a reload is under way");
    CHECK(weapon_melee_begin(&w, 0) == 1 && weapon_melee_busy(&w) && w.reload_t == 0.0f, "the swing stops the reload (weapon_stop_reload)");
    CHECK(w.melee_ticks == 34 && w.melee_attack_tick == 30, "45 frames: 45 - 11 = 34 ticks, the blow at 45 - 4 - 11 = 30 (%d, %d)", w.melee_ticks, w.melee_attack_tick);
    CHECK(weapon_melee_begin(&w, 0) == 0, "no second swing while one is under way");
    int fired = weapon_update(&w, TICK, 1, 0, eye, dir) & WPN_EV_FIRE;
    CHECK(!fired, "a held trigger fires nothing during the swing (units.c:6047 user busy)");
    int hits = 0, sounds = 0, hit_call = 0, calls = 0;
    while (weapon_melee_busy(&w) && calls < 100) {
        int ev = weapon_melee_update(&w, TICK);
        calls++;
        if (ev & WPN_MELEE_HIT) { hits++; hit_call = calls; }
        if (ev & WPN_MELEE_SOUND) sounds++;
    }
    CHECK(hits == 1 && hit_call == 5 && sounds == 1 && calls == 34, "one blow on the fifth tick (key frame 4 after the first), one sound, 34 ticks (%d %d %d %d)", hits, hit_call, sounds, calls);
    CHECK(weapon_melee_update(&w, TICK) == 0 && weapon_melee_begin(&w, 0) == 1, "the weapon is free again and swings again");
    weapon_select(&w, WPN_PISTOL);
    weapon_give(&w, WPN_RIFLE, 0);
    weapon_select(&w, WPN_RIFLE);
    CHECK(!weapon_melee_busy(&w), "a weapon change ends the swing");
    /* a frame longer than a tick runs the ticks it covers, at most a quarter second of them */
    weapon_init(&w);
    weapon_melee_begin(&w, 0);
    int ev = weapon_melee_update(&w, 5 * TICK);
    CHECK((ev & WPN_MELEE_HIT) && w.melee_ticks == 34 - 5, "a slow frame runs 5 ticks (blow at the fifth call of one: it is inside)");
    /* a carried object's own melee (level.c ball_melee: weapons ball melee, 28 frames, key frame 6): its frames, not the gun's; the gun's melee flags do not gate it */
    wpn_melee_t ball;
    memset(&ball, 0, sizeof(ball));
    ball.fp_ticks = 28; ball.key_frame = 6; ball.damage_sound = ball.anim_sound = WPN_NONE;
    weapon_init(&w);
    CHECK(weapon_melee_begin_with(&w, 1, &ball) == 0, "the ball does not swing zoomed");
    CHECK(weapon_melee_begin_with(&w, 0, &ball) == 1 && w.melee_ticks == 21 && w.melee_attack_tick == 15, "28 frames: 28 - 7 = 21 ticks, the blow at 28 - 6 - 7 = 15 (%d, %d)", w.melee_ticks, w.melee_attack_tick);
    CHECK(weapon_melee_begin_with(&w, 0, &ball) == 0, "no second ball swing while one is under way");
    hits = 0; calls = 0; hit_call = 0;
    while (weapon_melee_busy(&w) && calls < 100) {
        int e = weapon_melee_update(&w, TICK);
        calls++;
        if (e & WPN_MELEE_HIT) { hits++; hit_call = calls; }
    }
    CHECK(hits == 1 && hit_call == 7 && calls == 21, "the ball's one blow on the seventh tick (key frame 6 after the first), 21 ticks (%d %d %d)", hits, hit_call, calls);
    w.trigger_state = WPN_TRIGGER_CHARGING;
    CHECK(weapon_melee_begin_with(&w, 0, &ball) == 1, "a charging gun trigger does not stop the ball's blow");
    weapon_init(&w);
    ball.fp_ticks = 0;
    CHECK(weapon_melee_begin_with(&w, 0, &ball) == 0, "a melee record with no frames cannot swing");
}

/* the real files: the melee numbers of a10's pistol and rifle and the material sound table */
static void v5_melee(void) {
    const wpn_melee_t *p = weapon_melee(WPN_PISTOL), *r = weapon_melee(WPN_RIFLE);
    CHECK(p->fp_ticks == 45 && p->key_frame == 4 && r->fp_ticks == 37 && r->key_frame == 3 && NEAR(p->damage_min, 40.0f) && NEAR(r->damage_hi, 60.0f), "weapons.bin pistol / rifle melee");
    CHECK(wpn_damage_at(p->damage) != NULL && wpn_damage_at(r->damage) != NULL, "their melee jpt! are in the damage block");
    CHECK(weapon_melee_hit_sound(0) != WPN_NONE && weapon_melee_hit_sound(7) != WPN_NONE && weapon_melee_hit_sound(32) == WPN_NONE && weapon_melee_hit_sound(33) == WPN_NONE,
          "material melee hit sounds: dirt and metal thick have one, hunter shield none, past the table none");
    CHECK(weapon_melee(WPN_SNIPER)->fp_ticks == 0, "a10 has no sniper: no swing");
}

static void plasma(void) {
    weapon_t w;
    /* plasma pistol: a tap fires one bolt on release (weapons.c:3382: charging, let go early) */
    weapon_init(&w);
    CHECK(weapon_give(&w, WPN_PLASMA_PISTOL, 0) == 1 && weapon_select(&w, WPN_PLASMA_PISTOL), "plasma pistol in hand");
    CHECK(weapon_mag_capacity(&w) == 0 && weapon_ammo_room(&w, WPN_PLASMA_PISTOL) == 0, "a battery weapon takes no ammo");
    w.cooldown = 0;
    CHECK(!fires(step(&w, 1)), "pressing starts a charge, no shot");
    int ev = step(&w, 0);
    CHECK((ev & WPN_EV_FIRE) && !weapon_hitscan(&w), "release fires a bolt, a projectile not hitscan");
    CHECK(fabsf(w.heat - 0.16f) < 0.01f && fabsf(w.age - 0.002f) < 1e-5f, "heat .16 / battery .002 per shot (%f %f)", w.heat, w.age);
    CHECK(weapon_fire_sound(&w) == 2596, "plasma fire sound");
    /* heat .16 per shot, overheated at 1.0, and it cools .65/s every tick (weapons.c:3142): a tap every 2 ticks nets .117, so
     * the 9th tap overheats; then nothing fires until it cools below .25 */
    weapon_init(&w); weapon_give(&w, WPN_PLASMA_PISTOL, 0); weapon_select(&w, WPN_PLASMA_PISTOL); w.cooldown = 0;
    int shots = 0, overheat_at = 0;
    for (int tap = 0; tap < 10; tap++) {
        step(&w, 1);
        ev = step(&w, 0);
        shots += fires(ev) != 0;
        if ((ev & WPN_EV_OVERHEAT) && !overheat_at) overheat_at = tap + 1;
    }
    CHECK(overheat_at == 9 && shots == 9 && w.overheated, "overheat on tap %d, %d shots", overheat_at, shots);
    int cool = 0;
    while (w.overheated && cool < 300) { step(&w, 0); cool++; }
    printf("plasma pistol cooled in %d ticks\n", cool);
    CHECK(cool > 15 && cool < 60, "recovers in about (heat - .25) / .65 s (%d ticks)", cool);
    step(&w, 1);
    CHECK(fires(step(&w, 0)), "fires again once recovered");
    /* held 18 ticks: charged; release fires trigger 2, which overheats it at once */
    weapon_init(&w); weapon_give(&w, WPN_PLASMA_PISTOL, 0); weapon_select(&w, WPN_PLASMA_PISTOL); w.cooldown = 0;
    int charged = 0, began = 0;
    for (int t = 0; t < 30; t++) { int e = step(&w, 1); charged |= e & WPN_EV_CHARGED; began += (e & WPN_EV_CHARGING) != 0; }
    CHECK(charged && w.trigger_state == WPN_TRIGGER_CHARGED, "18-tick charge");
    CHECK(began == 1, "one charge-begin event (v6 WPN_EV_CHARGING) for one press (%d)", began);
    CHECK(!weapon_defs_loaded() || weapon_charge_sound(WPN_PLASMA_PISTOL) == weapon_def(WPN_PLASMA_PISTOL)->charge_sound, "the charge sound is the weapon's charge attachment (no trigger charging effect)");
    ev = step(&w, 0);
    CHECK((ev & WPN_EV_FIRE2) && (ev & WPN_EV_OVERHEAT) && w.overheated, "overcharged bolt from trigger 2 overheats (ev %d)", ev);
    /* a flat battery cannot fire (weapon flag 11) */
    weapon_init(&w); weapon_give(&w, WPN_PLASMA_PISTOL, 0); weapon_select(&w, WPN_PLASMA_PISTOL); w.cooldown = 0;
    w.age = 1.0f;
    step(&w, 1);
    CHECK(!fires(step(&w, 0)) && weapon_battery(&w) == 0.0f, "no shots on an empty battery");

    /* plasma rifle: 7 -> 10 shots/s as the rate of fire ramps (5 ticks, then 3), stretched by the battery (age .005 per shot,
     * rate of fire penalty .2: 3 ticks become 3.03, and weapon_trigger_can_fire_again's idle_ticks + 1 >= required makes that 4);
     * heat .08 per shot against .3/s cooling: overheated on the 25th shot */
    weapon_init(&w); weapon_give(&w, WPN_PLASMA_RIFLE, 0); weapon_select(&w, WPN_PLASMA_RIFLE); w.cooldown = 0;
    int last = -1, first_gap = 0, late_gap = 0, n = 0, overheated = 0;
    for (int t = 0; t < 200 && !overheated; t++) {
        ev = step(&w, 1);
        if (fires(ev)) {
            if (last >= 0) { if (!first_gap) first_gap = t - last; late_gap = t - last; }
            last = t; n++;
        }
        overheated = (ev & WPN_EV_OVERHEAT) != 0;
    }
    printf("plasma rifle: first gap %d ticks, late gap %d, %d shots to overheat\n", first_gap, late_gap, n);
    CHECK(first_gap == 5 && late_gap == 4 && n == 25, "plasma rifle cadence %d/%d, %d shots", first_gap, late_gap, n);
    CHECK(weapon_fire_sound(&w) == 2596, "plasma rifle fire sound");
    /* a dead battery (age 1, "cannot fire at maximum age"): weapons.c:2677 leaves fired FALSE, so the empty effect (the overheat sound) plays and the trigger locks; no bolt */
    weapon_init(&w); weapon_give(&w, WPN_PLASMA_PISTOL, 0); weapon_select(&w, WPN_PLASMA_PISTOL); w.cooldown = 0; w.age = 1.0f;
    {
        const int e1 = step(&w, 1), e2 = step(&w, 0);
        CHECK(((e1 | e2) & WPN_EV_DRY) && !fires(e1 | e2), "a dead battery: the empty effect, no bolt (%d %d)", e1, e2);
    }
    /* first_person_weapons.c :1880: the entered state's animation sound; the reloads play theirs on the reload event */
    CHECK(weapon_fp_sound_slot(FP_STATE_READY) == WFP_READY && weapon_fp_sound_slot(FP_STATE_OVERHEATING) == WFP_OVERHEATING &&
          weapon_fp_sound_slot(FP_STATE_OVERHEATED_EXIT) == WFP_OVERHEATED_EXIT && weapon_fp_sound_slot(FP_STATE_RELOAD_FULL) == -1 &&
          weapon_fp_sound_slot(FP_STATE_FIRE) == -1 && weapon_fp_sound_slot(FP_STATE_IDLE) == -1, "first person state to sound slot");
    CHECK(weapon_fp_state_sound(WPN_PISTOL, FP_STATE_RELOAD_FULL) == WPN_NONE && weapon_fp_state_sound(9999, FP_STATE_READY) == WPN_NONE, "no sound for a reload state or an unknown weapon");
}

/* W2: two weapons at most (units.c MAXIMUM_WEAPONS_PER_UNIT), swap approval, drop, ready lockout. Needs the a10 weapons.bin. */
static void inventory(void) {
    weapon_t w;
    weapon_init(&w);
    CHECK(weapon_count(&w) == 1 && weapon_has(&w, WPN_PISTOL) && !weapon_has(&w, WPN_RIFLE), "a new game carries the pistol");
    CHECK(weapon_can_autopick(&w, WPN_RIFLE) && !weapon_can_autopick(&w, WPN_PISTOL) && !weapon_can_autopick(&w, WPN_SNIPER),
          "autopick: a free slot, a kind not carried, a kind the map has");
    CHECK(weapon_take(&w, WPN_RIFLE, 30, 100, 0.0f) && w.kind == WPN_RIFLE && w.mag == 30 && w.reserve == 100 && weapon_count(&w) == 2,
          "a taken weapon is in hand with its own rounds");
    CHECK(fabsf(w.cooldown - 29 * TICK) < 1e-4f, "not ready until the rifle's ready animation (29 ticks): %f", w.cooldown);
    CHECK(!weapon_can_autopick(&w, WPN_PLASMA_PISTOL) && !weapon_take(&w, WPN_PLASMA_PISTOL, 0, 0, 0.0f) &&
          weapon_give(&w, WPN_PLASMA_PISTOL, 0) == 0 && weapon_pickup_room(&w, WPN_PLASMA_PISTOL) == 0, "no third weapon");
    CHECK(weapon_pickup_room(&w, WPN_PISTOL) == weapon_ammo_room(&w, WPN_PISTOL) && weapon_ammo_room(&w, WPN_PISTOL) == 72,
          "a carried kind still takes ammo (pistol reserve 48 of 120)");
    CHECK(weapon_switch(&w) && w.kind == WPN_PISTOL && fabsf(w.cooldown - 35 * TICK) < 1e-4f, "switching readies the pistol: 35 ticks");
    /* units.c:1943: a kind not carried is swappable; a carried kind only if it is in hand, its battery is used and the pickup is fresher */
    CHECK(weapon_can_swap(&w, WPN_PLASMA_PISTOL, 0.0f) && !weapon_can_swap(&w, WPN_SNIPER, 0.0f), "swap for a kind not carried");
    CHECK(!weapon_can_swap(&w, WPN_RIFLE, 0.0f) && !weapon_can_swap(&w, WPN_PISTOL, 0.0f), "not for a carried kind");
    weapon_t b;   /* plasma pistol + pistol: the battery rule */
    weapon_init(&b);
    CHECK(weapon_take(&b, WPN_PLASMA_PISTOL, 0, 0, 0.5f) && b.kind == WPN_PLASMA_PISTOL && b.age == 0.5f, "a used plasma pistol");
    CHECK(weapon_can_swap(&b, WPN_PLASMA_PISTOL, 0.2f) && !weapon_can_swap(&b, WPN_PLASMA_PISTOL, 0.6f) &&
          !weapon_can_swap(&b, WPN_PLASMA_PISTOL, 0.5f), "a fresher battery of the kind in hand may swap in");
    weapon_switch(&b);   /* pistol in hand: the carried plasma pistol is not the current weapon */
    CHECK(!weapon_can_swap(&b, WPN_PLASMA_PISTOL, 0.2f), "only the weapon in hand takes a battery swap");
    /* units.c:7779 drop the weapon in hand: the other one is ready; a spent battery is deleted (weapons.c:1464) */
    unsigned kind; int loaded, reserve; float age;
    CHECK(weapon_drop_current(&w, &kind, &loaded, &reserve, &age) == 1 && kind == WPN_PISTOL && loaded == 12 && reserve == 48 &&
          w.kind == WPN_RIFLE && w.mag == 30 && w.reserve == 100 && weapon_count(&w) == 1 && !weapon_has(&w, WPN_PISTOL),
          "drop the pistol: the rifle is in hand with its rounds");
    CHECK(weapon_drop_current(&w, &kind, &loaded, &reserve, &age) == -1 && weapon_count(&w) == 1, "the only weapon cannot be dropped");
    CHECK(weapon_drop_last(&w, &kind, &loaded, &reserve, &age) == 1 && kind == WPN_RIFLE && loaded == 30 && reserve == 100 && weapon_count(&w) == 0 && weapon_drop_last(&w, &kind, &loaded, &reserve, &age) == -1,
          "a battery swap drops the only weapon whole (players.c :4321)");
    CHECK(weapon_take(&w, WPN_RIFLE, 30, 100, 0.0f) && w.kind == WPN_RIFLE && weapon_count(&w) == 1, "and the pickup is taken into the empty hand");
    weapon_switch(&b);   /* plasma pistol back in hand */
    b.age = 1.0f;
    CHECK(weapon_drop_current(&b, &kind, &loaded, &reserve, &age) == 0 && kind == WPN_PLASMA_PISTOL && b.kind == WPN_PISTOL,
          "a spent plasma pistol is deleted, not dropped");
    CHECK(weapon_take(&b, WPN_SNIPER, 4, 20, 0.0f) == 0 || weapon_def(WPN_SNIPER)->tag != WPN_NONE, "a10 has no sniper to take");
    weapon_init(&b);
    b.mag = 3; b.reserve = 7;
    weapon_take(&b, WPN_RIFLE, 10, 10, 0.0f);
    weapon_refill(&b);
    CHECK(b.mag == 60 && b.reserve == 600 && b.slots[WPN_PISTOL].mag == 12 && b.slots[WPN_PISTOL].reserve == 120, "refill: every carried weapon full");
}

/* W2: a shotgun reloads one shell per cycle (weapons.c:1536 weapon_magazine_finish_reload) until the magazine is full or the trigger
 * is held; the first cycle plays the enter animation. Needs a map with the shotgun (c40). */
static void shotgun(const char *path) {
    CHECK(weapon_defs_load_file(path) == 0, "load %s", path);
    const wpn_def_t *d = weapon_def(WPN_SHOTGUN);
    CHECK(d->tag != WPN_NONE && d->type == 1 && d->rounds_reloaded == 1 && d->rounds_loaded_maximum == 12, "the shotgun's magazine: 12 shells, 1 per reload");
    weapon_t w;
    weapon_init(&w);
    CHECK(weapon_take(&w, WPN_SHOTGUN, 0, 20, 0.0f) && w.kind == WPN_SHOTGUN && w.mag == 0, "empty shotgun in hand");
    w.cooldown = 0;
    int ticks = 0, first = 0, cycles = 0;
    int enter = d->fp_ticks[WFP_SHOTGUN_ENTER] - 1, shell = d->fp_ticks[WFP_RELOAD_EMPTY] - 1;
    while (w.mag < 12 && ticks < 400) {
        int before = w.mag;
        int ev = weapon_update(&w, TICK, 0, 0, eye, dir);
        ticks++;
        if (w.mag != before) { cycles++; if (!first) first = ticks; }
        if (ev & WPN_EV_DRY) break;
    }
    CHECK(w.mag == 12 && w.reserve == 8 && cycles == 12, "12 cycles, one shell each (mag %d reserve %d cycles %d)", w.mag, w.reserve, cycles);
    CHECK(first >= enter && first <= enter + 2, "the first shell after the enter animation (%d ticks, expected about %d)", first, enter);
    int expected = enter + 11 * shell;
    CHECK(ticks >= expected && ticks <= expected + 24, "full reload in %d ticks (expected about %d)", ticks, expected);
    /* holding the trigger ends the chain after the cycle in progress */
    weapon_init(&w);
    weapon_take(&w, WPN_SHOTGUN, 0, 20, 0.0f);
    w.cooldown = 0;
    int held_mag = -1;
    for (int t = 0; t < 40; t++) {
        weapon_update(&w, TICK, 1, 0, eye, dir);
        if (w.mag == 1 && held_mag < 0) held_mag = w.reload_t > 0;
    }
    CHECK(held_mag == 0, "no second cycle starts while the trigger is held (reload_t after shell 1: %d)", held_mag);
    /* weapons.c:2571 the shot's directions: fifteen pellets in the 10 degree cone; the zoomed sniper has no error at all */
    weapon_init(&w);
    weapon_take(&w, WPN_SHOTGUN, 12, 20, 0.0f);
    w.error = 1.0f;
    float aim[3] = { 0.0f, 0.6f, 0.8f }, pellets[20][3];
    int n = weapon_shot_directions(&w, aim, 0, pellets, 20);
    const wpn_trigger_def_t *st = weapon_trigger(WPN_SHOTGUN, 0);
    int ok = n == 15, off_axis = 0;
    for (int i = 0; i < n; i++) {
        float len = sqrtf(pellets[i][0] * pellets[i][0] + pellets[i][1] * pellets[i][1] + pellets[i][2] * pellets[i][2]);
        float dot = pellets[i][0] * aim[0] + pellets[i][1] * aim[1] + pellets[i][2] * aim[2];
        float angle = acosf(fminf(fmaxf(dot / len, -1.0f), 1.0f));
        ok &= fabsf(len - 1.0f) < 1e-4f && angle <= st->error_hi + 1e-3f && angle >= st->error_inner - 1e-3f;
        off_axis += angle > 0.01f;
    }
    CHECK(ok && off_axis >= 12, "15 pellets %d, each inside the error cone (%f..%f)", n, st->error_inner, st->error_hi);
    n = weapon_shot_directions(&w, aim, 0, pellets, 4);
    CHECK(n == 4, "capped by the caller's room");
    weapon_init(&w);
    weapon_take(&w, WPN_SNIPER, 4, 20, 0.0f);
    w.error = 1.0f;
    n = weapon_shot_directions(&w, aim, 1, pellets, 20);
    CHECK(n == 1 && fabsf(pellets[0][0] - aim[0]) < 1e-5f && fabsf(pellets[0][1] - aim[1]) < 1e-5f && fabsf(pellets[0][2] - aim[2]) < 1e-5f,
          "a zoomed sniper shot goes where it is aimed");
    n = weapon_shot_directions(&w, aim, 0, pellets, 20);
    CHECK(n == 1 && (st = weapon_trigger(WPN_SNIPER, 0)) && st->error_hi > 0.0f, "an unzoomed one has the trigger's error");
    /* a pressed reload on a half empty magazine starts a cycle too */
    weapon_init(&w);
    weapon_take(&w, WPN_SHOTGUN, 6, 20, 0.0f);
    w.cooldown = 0;
    CHECK(weapon_update(&w, TICK, 0, 1, eye, dir) & WPN_EV_RELOAD, "reload command on 6 shells");
    CHECK(fabsf(w.reload_t - (float)enter * TICK) < 1e-4f, "its first cycle is the enter animation");
}

/* BANDANNA (GitHub #33): once a frame every carried gun's reserve is put back to its maximum and a battery weapon's age to 0; the magazine and the reload stay the game's own. */
static void bandanna(int with_file) {
    weapon_t w;
    weapon_init(&w);
    weapon_give(&w, WPN_RIFLE, 120);
    const int pistol_max = weapon_def(WPN_PISTOL)->rounds_total_maximum, rifle_max = weapon_def(WPN_RIFLE)->rounds_total_maximum;
    w.mag = 3; w.reserve = 0;   /* the pistol, empty reserve */
    weapon_bandanna_refill(&w);
    CHECK(w.mag == 3 && w.reserve == pistol_max, "BANDANNA: the active gun's reserve is full, the magazine is not touched (mag %d reserve %d of %d)", w.mag, w.reserve, pistol_max);
    weapon_select(&w, WPN_RIFLE);
    w.slots[WPN_PISTOL].reserve = 0;
    w.reserve = 7;
    weapon_bandanna_refill(&w);
    CHECK(w.reserve == rifle_max && w.slots[WPN_PISTOL].reserve == pistol_max, "BANDANNA: the carried gun and the one on the back are both full (%d %d)", w.reserve, w.slots[WPN_PISTOL].reserve);
    CHECK(!w.slots[WPN_SHOTGUN].owned || w.slots[WPN_SHOTGUN].reserve <= weapon_def(WPN_SHOTGUN)->rounds_total_maximum, "BANDANNA: a gun not carried is not given");
    weapon_init(&w);
    w.mag = 0; w.reserve = 0;
    weapon_bandanna_refill(&w);
    weapon_update(&w, TICK, 0, 0, eye, dir);   /* the reload still plays (66 ticks) and finds the reserve there */
    int ticks = 0;
    while (w.mag == 0 && ticks < 200) { weapon_update(&w, TICK, 0, 0, eye, dir); ticks++; }
    CHECK(ticks == 66 && w.mag == 12, "BANDANNA: an empty gun still reloads (%d ticks, mag %d)", ticks, w.mag);
    if (with_file) {
        weapon_init(&w);
        weapon_give(&w, WPN_PLASMA_PISTOL, 0);
        weapon_select(&w, WPN_PLASMA_PISTOL);
        w.age = 0.9f; w.heat = 0.5f;
        weapon_bandanna_refill(&w);
        CHECK(w.age == 0.0f && w.heat == 0.5f, "BANDANNA: a battery is fresh, the heat is left alone (age %f heat %f)", w.age, w.heat);
    }
}

int main(int argc, char **argv) {
    CHECK(coll_load(argc > 1 ? argv[1] : "assets_build/a10/bsp/a10a.dcc") == 0, "load collision");
    magazine_weapons();
    melee_swing();   /* the built-in pistol */
#if WPN_H2_KINDS
    melee_blow_moved();
#endif
    bandanna(0);   /* the built-in guns (the plasma pistol has no battery before the file is read) */
    if (argc > 2) {
        file_matches_builtin(argv[2]);
        if (!weapon_defs_loaded()) {   /* refused: the checks below need the file's tables */
            printf("FAIL: %s refused\n", argv[2]);
            return 1;
        }
        v3_tables();
        refuses_bad_v3(argv[2]);
        refuses_bad_spatter(argc > 4 ? argv[4] : NULL);
        perception_rows(argc > 4 ? argv[4] : NULL);
        v4_difficulty();
        v4_ai_fire();
        v4_damage();
        v4_bodies();
        v5_melee();
        melee_swing();
        magazine_weapons();   /* the file's pistol and rifle behave as the built-in ones */
        plasma();
        bandanna(1);   /* ... and the file's battery weapons */
        inventory();
        if (argc > 3) { shotgun(argv[3]); v4_c40(argv[3]); }
        else printf("SKIP shotgun and c40 v4 tests: no c40 weapons.bin given\n");
        synthetic();
        weapon_defs_reset();
        CHECK(!weapon_defs_loaded() && NEAR(wpn_difficulty(WPN_DIFF_ENEMY_DAMAGE, 3), 1.0f) && wpn_difficulty_row(0) == NULL && wpn_variant_ai_fire(10) == NULL &&
              wpn_player_body() == NULL && wpn_body_at(0) == NULL && wpn_body_count() == 0 && wpn_variant_count() == 0 && wpn_ai_fire_at(0) == NULL && wpn_appear_at(0) == NULL && wpn_tint_at(0) == NULL && wpn_ccpick_at(0) == NULL && wpn_palette_at(0) == NULL,
              "after a reset the v4 readers are neutral (difficulty 1.0, everything else NULL)");
    } else printf("SKIP weapons.bin tests: no file given\n");
    printf("%d checks\n", checks);
    printf(failures ? "FAILED\n" : "ok\n");
    return failures != 0;
}

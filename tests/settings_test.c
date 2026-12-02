#define MENU_FLAGS_NEW ((unsigned)(MENU_FLAG_SHADOW_PRESETS | MENU_FLAG_DRAW30))   /* what a new profile carries in byte 321 besides the player's own bits */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
#include "settings.h"
#include "video_grade.h"   /* BRIGHTNESS / CONTRAST defaults */
#include "lang.h"   /* F-LANG-TABLE: LANG_EN, LANG_COUNT */

/* HALOCFG v39 moved OBJECT DETAIL up one value (DYNAMIC is 0). The older-version cases below pack today's values and relabel the version byte; an older build
 * stored the same choice one lower, and the Balanced preset (DYNAMIC today) as MEDIUM (1). old_unpack writes byte 305 as that build did, then loads.
 * The explicit v39 migration cases call (settings_unpack) with raw bytes. */
static int old_unpack(menu_t *m, const uint8_t *data, size_t size) {
    uint8_t copy[SETTINGS_SIZE];
    if (!data || size > sizeof(copy) || size <= 305 || data[4] >= 39 || data[4] < 3) return (settings_unpack)(m, data, size);
    memcpy(copy, data, size);
    copy[305] = video_object_dynamic(copy[305]) ? (copy[304] >= 101 ? 1 : 2) : (uint8_t)(copy[305] - 1);   /* DYNAMIC with DYNAMIC draw distance is the Balanced preset (MEDIUM); DYNAMIC with a plain percent is Fidelity (HIGH) */
    return (settings_unpack)(m, copy, size);
}
#define settings_unpack(m, d, s) old_unpack(m, d, s)

int main(void) {
    video_presets_active = VIDEO_PRESETS;   /* the migration tests below read the four-preset history (FIDELITY and XTREME left the menu, her spec 2026-11-12: the block at the end runs with two) */
    video_presets_saved(1);   /* #333: and the presets as they were before her b6 orders (the old saves these tests build hold those values); the block at the end runs on today's */
    menu_dev_image = 1;   /* DEBUG INFO round trips; a release image clears it (menu_sanitize) */
    { /* New lens byte and migration of saves without it. */
        menu_t f, g; uint8_t saved[SETTINGS_SIZE];
        menu_init(&f); menu_init(&g);
        for (int p = 0; p < VIDEO_PRESETS; p++) {
            video_apply_preset(&f.video, p); settings_pack(&f, saved); saved[4] = 39;   /* a save this short is v39 (no lens byte, no WATER RIPPLES byte) */
            assert(settings_unpack(&g, saved, 324) == 0);
            assert(g.video.campaign_fov == (p == VIDEO_PRESET_XTREME ? 70 : 60));
            assert(video_preset_of(&g.video) == p);
        }
        f.video.campaign_fov = 79; settings_pack(&f, saved);
        assert(settings_unpack(&g, saved, sizeof(saved)) == 0 && g.video.campaign_fov == 79);
        saved[324] = 255;
        assert(settings_unpack(&g, saved, sizeof(saved)) == 0 && g.video.campaign_fov == 70);
        f.video.draw_distance = VIDEO_DRAW_INDEX(55); settings_pack(&f, saved);
        assert(settings_unpack(&g, saved, 324) == 0 && g.video.campaign_fov == 70);
    }

    menu_t a, b;
    menu_init(&a);
    menu_init(&b);
    a.music_enabled = 0; a.music_volume = 3; a.effects_enabled = 0;
    a.controls.scheme = SCHEME_FACE_MOVE; a.controls.invert_y = 1; a.controls.look_sens = 9;
    controls_bind(&a.controls.maps[SCHEME_FACE_MOVE], ACT_JUMP, 1, IN_KEY + KEY_SPACE);
    controls_bind(&a.controls.maps[SCHEME_KEY_MOUSE], ACT_FIRE, 0, IN_MOUSE + MOUSE_BTN_MIDDLE);
    a.video.hud_margin = 3;
    a.video.hud_size = 2;   /* HUD SIZE: byte 344 bits 4-5 */
    a.video.widescreen = 1; a.video.res_index = 0; a.debug_info = 2; a.video.anti_aliasing = VIDEO_AA_2X;
    uint8_t blob[SETTINGS_SIZE];
    settings_pack(&a, blob);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(!b.music_enabled && b.music_volume == 3 && !b.effects_enabled);
    assert(b.controls.scheme == SCHEME_FACE_MOVE && b.controls.invert_y && b.controls.look_sens == 9 && b.video.hud_margin == 3 && b.video.hud_size == 2);
    assert(!memcmp(&a.controls, &b.controls, sizeof(a.controls)));   /* every binding, chord modifiers included, survives */
    assert(!(b.unlocks & (int)MENU_FLAG_SCHEME_ASKED) && (blob[SETTINGS_SIZE_V38] & MENU_UNLOCK_MASK) == MENU_FLAGS_NEW);   /* a fresh install has not been asked which controls it has (it has the 2026-10-24 shadow presets) */
    a.unlocks = MENU_UNLOCK_H2_CHIEF | (int)MENU_FLAG_SCHEME_ASKED; settings_pack(&a, blob);   /* the answer shares byte 321 with the unlocks, no version step */
    {   /* F-THEME-DOSSIER: byte 327, by version; a save below v42 is FEET FIRST and never asks; other bits ignored */
        uint8_t tb[SETTINGS_SIZE];
        static menu_t tm, tr;
        menu_init(&tm); menu_init(&tr);
        assert(tm.theme == 0 && tm.theme_asked == 0);   /* no save: both questions */
        tm.theme = 1; tm.theme_asked = 1;
        settings_pack(&tm, tb);
        assert(tb[327] == 3 && settings_unpack(&tr, tb, sizeof(tb)) == 0 && tr.theme == 1 && tr.theme_asked == 1);
        tb[327] = 0xfc;
        assert(settings_unpack(&tr, tb, sizeof(tb)) == 0 && tr.theme == 0 && tr.theme_asked == 0);
        tb[4] = 41; tb[327] = 1;   /* a v41 test save has GRASS here */
        assert(settings_unpack(&tr, tb, sizeof(tb)) == 0 && tr.theme == 0 && tr.theme_asked == 1);
        assert(settings_unpack(&tr, tb, SETTINGS_SIZE_V42 - 1) == 0 && tr.theme == 0 && tr.theme_asked == 1);
    }
    assert((blob[SETTINGS_SIZE_V38] & MENU_UNLOCK_MASK) == 3 && blob[4] == 44 && settings_unpack(&b, blob, sizeof(blob)) == 0 && (b.unlocks & ~(int)MENU_FLAGS_NEW) == 3);
    a.unlocks = 0; settings_pack(&a, blob); settings_unpack(&b, blob, sizeof(blob));
    assert(b.controls.maps[SCHEME_FACE_MOVE].slot[ACT_JUMP][1].input == IN_KEY + KEY_SPACE);
    assert(b.controls.maps[SCHEME_FACE_MOVE].slot[ACT_GRENADE][0].modifier == IN_PAD + PAD_DRIGHT);
    assert(b.video.widescreen && b.video.res_index == 0 && b.debug_info == 2);   /* 320x240 round trips */
    assert(b.video.anti_aliasing == VIDEO_AA_2X && blob[15] == VIDEO_AA_2X);
    blob[15] = 0;   /* a save from before ANTI-ALIASING: byte 15 was zero padding, OFF */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.anti_aliasing == VIDEO_AA_OFF);
    blob[15] = 200;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.anti_aliasing == VIDEO_AA_COUNT - 1);
    {   /* a release image has no DEBUG INFO row: a saved value goes */
        menu_dev_image = 0; blob[13] = 2;
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.debug_info == 0);
        menu_dev_image = 1;
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.debug_info == 2);
    }
    a.debug_info = 3; settings_pack(&a, blob);   /* DEBUG INFO: ASSETS, the per model list */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.debug_info == 3 && blob[13] == 3);
    blob[13] = 9;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.debug_info == DEBUG_INFO_KOS);   /* a byte past the last tier stops at KOS */
    blob[15] = VIDEO_AA_2X;
    a.vmu_screen[0] = VMU_SCREEN_POSITION; a.vmu_screen[1] = VMU_SCREEN_FRAME; a.vmu_spare = VMU_SCREEN_FPS | VMU_SCREEN_LOGO << 4;
    settings_pack(&a, blob);   /* v18: the VMU screens, a nibble each in byte 313; byte 314 (the old VMU 3 / 4) written back as read (F-VMU-LOADOUT: two VMUs) */
    assert(blob[313] == (VMU_SCREEN_POSITION | VMU_SCREEN_FRAME << 4) && blob[314] == (VMU_SCREEN_FPS | VMU_SCREEN_LOGO << 4));
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && !memcmp(a.vmu_screen, b.vmu_screen, sizeof(a.vmu_screen)) && b.vmu_spare == a.vmu_spare);   /* test screens stay saved (shown only with the debug code) */
    blob[313] = 0; blob[314] = 0;   /* both VMUs FPS: kept, a screen may show on both */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.vmu_screen[0] == VMU_SCREEN_FPS && b.vmu_screen[1] == VMU_SCREEN_FPS && b.vmu_spare == 0);
    blob[313] = VMU_SCREEN_LOADOUT | VMU_SCREEN_LOADOUT << 4;   /* id 6 round-trips */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.vmu_screen[0] == VMU_SCREEN_LOADOUT && b.vmu_screen[1] == VMU_SCREEN_LOADOUT);
    blob[313] = VMU_SCREEN_LEADERBOARD | VMU_SCREEN_LEADERBOARD << 4;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.vmu_screen[0] == VMU_SCREEN_LEADERBOARD && b.vmu_screen[1] == VMU_SCREEN_LEADERBOARD);
    blob[313] = 8 | 15 << 4;   /* 8..15: no such screen, each VMU's default */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.vmu_screen[0] == VMU_SCREEN_LEADERBOARD && b.vmu_screen[1] == VMU_SCREEN_CORTANA);
    /* MIGRATION (Lead 11-03): a save holding exactly the old four defaults (never touched) shows the new defaults; nothing is written at load */
    blob[313] = VMU_SCREEN_CORTANA | VMU_SCREEN_FPS << 4; blob[314] = VMU_SCREEN_LOGO | VMU_SCREEN_GEOMETRY << 4;
    { uint8_t was[sizeof(blob)]; memcpy(was, blob, sizeof(blob));
      assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.vmu_screen[0] == VMU_SCREEN_LEADERBOARD && b.vmu_screen[1] == VMU_SCREEN_CORTANA && b.vmu_spare == VMU_SPARE_CHOSEN);   /* marked in memory; the blob untouched */
      assert(!memcmp(was, blob, sizeof(blob)));
      settings_pack(&b, blob); assert(blob[313] == (VMU_SCREEN_LEADERBOARD | VMU_SCREEN_CORTANA << 4) && blob[314] == VMU_SPARE_CHOSEN);   /* the next save marks it: migrated once */
      assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.vmu_screen[0] == VMU_SCREEN_LEADERBOARD && b.vmu_screen[1] == VMU_SCREEN_CORTANA && b.vmu_spare == VMU_SPARE_CHOSEN);   /* and stays migrated */
      memcpy(blob, was, sizeof(blob)); }
    {   /* Parity 11-03: CORTANA, FPS picked in this build (the picker sets VMU_SPARE_CHOSEN) is kept across save and load, every boot */
      menu_t c = a; c.vmu_screen[0] = VMU_SCREEN_CORTANA; c.vmu_screen[1] = VMU_SCREEN_FPS; c.vmu_spare = VMU_SPARE_CHOSEN;
      uint8_t pick[sizeof(blob)]; settings_pack(&c, pick);
      for (int boot = 0; boot < 2; boot++) {
          assert(settings_unpack(&b, pick, sizeof(pick)) == 0 && b.vmu_screen[0] == VMU_SCREEN_CORTANA && b.vmu_screen[1] == VMU_SCREEN_FPS && b.vmu_spare == VMU_SPARE_CHOSEN);
          settings_pack(&b, pick);
      } }
    blob[313] = VMU_SCREEN_CORTANA | VMU_SCREEN_FPS << 4; blob[314] = VMU_SCREEN_LOGO | VMU_SCREEN_LOGO << 4;   /* VMU 4 once changed: a choice, kept */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.vmu_screen[0] == VMU_SCREEN_CORTANA && b.vmu_screen[1] == VMU_SCREEN_FPS);
    blob[313] = VMU_SCREEN_CORTANA | VMU_SCREEN_FPS << 4; blob[314] = 0;   /* a deliberate CORTANA, FPS (VMU 3 / 4 moved): kept */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.vmu_screen[0] == VMU_SCREEN_CORTANA && b.vmu_screen[1] == VMU_SCREEN_FPS);
    blob[313] = VMU_SCREEN_LOGO | VMU_SCREEN_GEOMETRY << 4;   /* hidden ids: the save keeps them, the stored byte comes back unchanged on the next save */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.vmu_screen[0] == VMU_SCREEN_LOGO && b.vmu_screen[1] == VMU_SCREEN_GEOMETRY);
    { uint8_t again[sizeof(blob)]; settings_pack(&b, again); assert(again[313] == blob[313] && again[314] == blob[314]); }
    settings_pack(&a, blob);
    blob[4] = 17;   /* a version 17 save: bytes 313-314 are ignored, the screens stay as they are (the defaults at start-up) */
    b.vmu_screen[0] = VMU_SCREEN_FRAME; b.vmu_screen[1] = VMU_SCREEN_FPS;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.vmu_screen[0] == VMU_SCREEN_FRAME && b.vmu_screen[1] == VMU_SCREEN_FPS);
    settings_pack(&a, blob);

    /* garbage values are clamped, bad magic/version/size is rejected and leaves the menu alone */
    blob[12] = 200; blob[10] = 0; blob[6] = 99;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(b.video.res_index == VIDEO_RES_COUNT - 1 && b.controls.look_sens == 1 && b.music_volume == 10);
    menu_init(&b);
    blob[0] = 'X';
    assert(settings_unpack(&b, blob, sizeof(blob)) == -1 && b.video.res_index == VIDEO_RES_DEFAULT);
    settings_pack(&a, blob);
    blob[4] = 99;
    assert(settings_unpack(&b, blob, sizeof(blob)) == -1);
    settings_pack(&a, blob);
    {   /* v41 WATER RIPPLES: byte 326 round trips; a 326 byte save loads OFF and keeps its FOV and flashlight bytes; a bad byte reads OFF */
        menu_t w = b; uint8_t wb[SETTINGS_SIZE], back_blob[SETTINGS_SIZE]; menu_t r;
        w.video.shader_water = 3; w.video.campaign_fov = 77;
        settings_pack(&w, wb);
        assert(wb[326] == 3 && settings_unpack(&r, wb, SETTINGS_SIZE) == 0 && r.video.shader_water == 3);
        memcpy(back_blob, wb, sizeof(wb));
        assert(settings_unpack(&r, back_blob, SETTINGS_SIZE_V40) == 0 && r.video.shader_water == 0 && r.video.campaign_fov == 77);
#if SHADERS_TEST
        /* GRASS one value, SNOW: round trip, a 326 byte save OFF, a bad byte OFF */
        w.video.shader_grass = 2; w.video.shader_snow = 1;
        settings_pack(&w, wb);
        assert(wb[328] == 2 && wb[329] == 1 && settings_unpack(&r, wb, SETTINGS_SIZE) == 0 && r.video.shader_grass == 2 && r.video.shader_snow == 1);
        assert(settings_unpack(&r, wb, SETTINGS_SIZE_V40) == 0 && r.video.shader_grass == 0 && r.video.shader_snow == 0);
        memcpy(back_blob, wb, sizeof(wb)); back_blob[328] = 3; back_blob[329] = 3;
        assert(settings_unpack(&r, back_blob, SETTINGS_SIZE) == 0 && r.video.shader_grass == 0 && r.video.shader_snow == 0);
#endif
        back_blob[326] = 99;
        assert(settings_unpack(&r, back_blob, SETTINGS_SIZE) == 0 && r.video.shader_water == 0);
    }
    {   /* UI-09 CUSTOMISE: NAME (bytes 335..342) and COLOUR (334) round trip; a shorter save or a bad byte reads empty / unset */
        menu_t a, r; uint8_t nb[SETTINGS_SIZE];
        menu_init(&a); memcpy(a.mp_name, "WA-1ZED9", 8); a.mp_name[8] = 0; a.mp_armour = 11;
        settings_pack(&a, nb);
        assert(nb[334] == 11 && !memcmp(nb + 335, "WA-1ZED9", 8));
        menu_init(&r); assert(settings_unpack(&r, nb, SETTINGS_SIZE) == 0 && !strcmp(r.mp_name, "WA-1ZED9") && r.mp_armour == 11);
        nb[337] = '?'; menu_init(&r); assert(settings_unpack(&r, nb, SETTINGS_SIZE) == 0 && !strcmp(r.mp_name, "WA"));   /* a bad byte ends the name */
        menu_init(&r); assert(settings_unpack(&r, nb, 335) == 0 && r.mp_name[0] == 0 && r.mp_armour == 11);   /* a save from before the name */
    }
    assert(settings_unpack(&b, blob, SETTINGS_SIZE_V38 - 1) == -1);   /* 321 bytes is a whole v38 save now (the unlocks byte is optional); 320 is short */
    /* a version 1 save (16 bytes, the dual stick flag) still loads, with the new settings at their defaults */
    menu_init(&b);
    uint8_t old[16];
    memcpy(old, blob, 16);
    old[4] = 1; old[8] = 1; old[10] = 7;
    assert(settings_unpack(&b, old, sizeof(old)) == 0);
    assert(b.controls.scheme == SCHEME_DUAL_STICK && b.controls.look_sens == 7 && b.video.hud_margin == HUD_MARGIN_DEFAULT);
    assert(b.controls.maps[SCHEME_CLASSIC].slot[ACT_JUMP][0].input == IN_PAD + PAD_Y);   /* CLASSIC now: the D-pad looks, Y (top of the diamond) jumps, A crouches / swaps */
    /* (user 2026-10-23, by content, no version step): a save whose CLASSIC map is still the old default (face buttons looked) loads the new one (the D-pad looks); a remapped one is kept */
    {
        menu_t o, n;
        menu_init(&o);
        controls_classic_defaults_v38(&o.controls.maps[SCHEME_CLASSIC]);
        settings_pack(&o, blob);
        menu_init(&n);
        assert(settings_unpack(&n, blob, sizeof(blob)) == 0);
        assert(n.controls.maps[SCHEME_CLASSIC].slot[ACT_LOOK_UP][0].input == IN_PAD + PAD_DUP && n.controls.maps[SCHEME_CLASSIC].slot[ACT_JUMP][0].input == IN_PAD + PAD_Y);
        controls_classic_defaults_v38(&o.controls.maps[SCHEME_CLASSIC]);
        controls_bind(&o.controls.maps[SCHEME_CLASSIC], ACT_JUMP, 0, IN_PAD + PAD_DUP);   /* one remap: it keeps its whole map */
        settings_pack(&o, blob);
        menu_init(&n);
        assert(settings_unpack(&n, blob, sizeof(blob)) == 0);
        assert(n.controls.maps[SCHEME_CLASSIC].slot[ACT_JUMP][0].input == IN_PAD + PAD_DUP && n.controls.maps[SCHEME_CLASSIC].slot[ACT_LOOK_UP][0].input == IN_PAD + PAD_Y);
    }
    /* (user 2026-10-23, by content, no version step): jump on TOP and crouch / swap on the BOTTOM of the action diamond. A CLASSIC (A jump, Y crouch + swap) or SOUTHPAW (D-pad down jump, D-pad up crouch + swap)
     * map that is still exactly the batch-16 default loads the new one; a remapped one is kept whole; the saved scheme byte is kept. */
    for (int sc = SCHEME_CLASSIC; sc <= SCHEME_FACE_MOVE; sc++) {
        menu_t o, n;
        menu_init(&o);
        o.controls.scheme = SCHEME_KEY_MOUSE;
        controls_defaults_v39(&o.controls.maps[sc], sc);
        assert(o.controls.maps[sc].slot[ACT_JUMP][0].input == (sc == SCHEME_CLASSIC ? IN_PAD + PAD_A : IN_PAD + PAD_DDOWN));
        settings_pack(&o, blob);
        menu_init(&n);
        assert(settings_unpack(&n, blob, sizeof(blob)) == 0);
        assert(n.controls.scheme == SCHEME_KEY_MOUSE);   /* an existing save keeps its scheme */
        assert(n.controls.maps[sc].slot[ACT_JUMP][0].input == (sc == SCHEME_CLASSIC ? IN_PAD + PAD_Y : IN_PAD + PAD_DUP));
        assert(n.controls.maps[sc].slot[ACT_CROUCH][0].input == (sc == SCHEME_CLASSIC ? IN_PAD + PAD_A : IN_PAD + PAD_DDOWN) && n.controls.maps[sc].slot[ACT_SWITCH_WEAPON][0].input == n.controls.maps[sc].slot[ACT_CROUCH][0].input);
        controls_defaults_v39(&o.controls.maps[sc], sc);
        controls_bind(&o.controls.maps[sc], ACT_RELOAD, 0, IN_PAD + PAD_L);   /* one remap: the whole map is kept, the old jump included */
        settings_pack(&o, blob);
        menu_init(&n);
        assert(settings_unpack(&n, blob, sizeof(blob)) == 0);
        assert(n.controls.maps[sc].slot[ACT_JUMP][0].input == (sc == SCHEME_CLASSIC ? IN_PAD + PAD_A : IN_PAD + PAD_DDOWN) && n.controls.maps[sc].slot[ACT_RELOAD][0].input == IN_PAD + PAD_L);
    }
    {   /* #347 CLASSIC + MOUSE: the scheme byte (4) is kept; its layout is FIXED, the save has no room for a map (one VMU block: 128 + SETTINGS_SIZE of 512, 18 B free, a scheme needs 76),
         * so the blob is the size it was and the four saved tables are byte for byte where they were */
        menu_t o, n;
        menu_init(&o);
        o.controls.scheme = SCHEME_CLASSIC_MOUSE;
        controls_bind(&o.controls.maps[SCHEME_CLASSIC_MOUSE], ACT_FIRE, 0, IN_PAD + PAD_A);   /* not saved: the next boot has the default */
        settings_pack(&o, blob);
        assert(blob[8] == SCHEME_CLASSIC_MOUSE && SETTINGS_SIZE == 371 && 128 + SETTINGS_SIZE <= 512);
        menu_init(&n);
        assert(settings_unpack(&n, blob, sizeof(blob)) == 0);
        assert(n.controls.scheme == SCHEME_CLASSIC_MOUSE);
        controls_map_t d;
        controls_scheme_defaults(&d, SCHEME_CLASSIC_MOUSE);
        assert(!memcmp(&n.controls.maps[SCHEME_CLASSIC_MOUSE], &d, sizeof(d)));
        assert(16 + SCHEME_CLASSIC_MOUSE * ACT_SAVED * CONTROLS_SLOTS * 2 + SCHEME_CLASSIC_MOUSE * 2 * 2 == 304);   /* bytes 16..303 hold the four saved schemes exactly: the table did not move */
    }
    /* damaged binding ids are dropped, an out of range scheme is clamped */
    settings_pack(&a, blob);
    blob[8] = 77; blob[16] = 0xff; blob[17] = 0xff;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(b.controls.scheme == CONTROLS_SCHEMES - 1 && b.controls.maps[0].slot[0][0].input == 0);

    /* version 3: the video options at byte 304 round trip, past the last binding byte */
    menu_init(&a);
    a.video.draw_distance = 0; a.video.object_detail = 1; a.video.particles = 0; a.video.flash_objects = 0;
    a.video.detail_distance = 6; a.video.bump_distance = 6;
    a.video.reflection_environment = VIDEO_REFL_BASIC; a.video.reflection_vehicles = VIDEO_REFL_OFF; a.video.reflection_armour = VIDEO_REFL_FULL;
    a.video.object_lighting = VIDEO_LIGHTING_LIGHTS_FULL; a.video.object_shadows = 3; a.video.reflection_distance = 5; a.video.object_distance = 4;   /* FULL LIGHTING (stored 3) round trips: the row is back (#437) and the byte carries bit 7 (SETTINGS_LIGHTING_CHOSEN) */
    a.video.armour_detail = 0;
    settings_pack(&a, blob);
    assert(blob[4] == 44 && blob[318] == 4 && blob[319] == (2 | (VIDEO_VEH_DEFAULT + 1) << 3) && blob[320] == VIDEO_AGE_DEFAULT &&   /* AGE has its own byte (v38), byte 319 holds armour detail 0, VEHICLE PARTICLES + 1 in bits 3-6 (Balanced's 70 %) and frame rate 0 */
           blob[304] == 30 && blob[305] == 1 && blob[306] == 0 && blob[307] == 0 && blob[308] == 6 && blob[309] == 6 &&
           blob[310] == VIDEO_REFL_BASIC && blob[311] == VIDEO_REFL_OFF && blob[312] == VIDEO_REFL_FULL && blob[313] == (VMU_SCREEN_LEADERBOARD | VMU_SCREEN_CORTANA << 4) && blob[314] == VMU_SPARE_DEFAULT &&   /* the default VMU screens, a nibble each; byte 314 the old VMU 3 / 4 defaults for an older build */
           blob[315] == (VIDEO_LIGHTING_LIGHTS_FULL | 0x80) && blob[316] == 3 && blob[317] == 5);
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(!memcmp(&a.video, &b.video, sizeof(a.video)));
    assert(!memcmp(&a.controls, &b.controls, sizeof(a.controls)));
    /* Version 11: QUALITY sets ANTI-ALIASING. A version 10 save that was a preset with anti-aliasing OFF (QUALITY left it) takes the preset's;
     * a version 10 custom mix, and a version 11 Balanced with OFF chosen by hand, keep OFF. */
    menu_init(&a);
    a.video.anti_aliasing = VIDEO_AA_OFF;
    settings_pack(&a, blob); blob[4] = 10;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT && b.video.anti_aliasing == VIDEO_AA_2X);
    blob[4] = 11;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM && b.video.anti_aliasing == VIDEO_AA_OFF);
    a.video.particles = 0;
    settings_pack(&a, blob); blob[4] = 10;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.anti_aliasing == VIDEO_AA_OFF);
    video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
    a.video.reflection_environment = a.video.reflection_vehicles = VIDEO_REFL_BASIC;   /* before v17 Performance stored BASIC wall / vehicle reflections */
    settings_pack(&a, blob); blob[4] = 10;   /* v25: Performance's anti-aliasing is OFF again */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE && b.video.anti_aliasing == VIDEO_AA_OFF);
    /* Version 12: a version 11 Performance save (the preset stored OFF) becomes 2X. The same options saved at version 12 were a hand-picked OFF and stay CUSTOM. */
    video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
    a.video.reflection_environment = a.video.reflection_vehicles = VIDEO_REFL_BASIC;   /* before v17 Performance stored BASIC wall / vehicle reflections */
    a.video.anti_aliasing = VIDEO_AA_OFF;
    settings_pack(&a, blob); blob[4] = 11;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE && b.video.anti_aliasing == VIDEO_AA_OFF);
    blob[4] = 12;   /* v25: the v12 hand-picked OFF is the Performance preset's value now */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE && b.video.anti_aliasing == VIDEO_AA_OFF);
    /* Version 13: a version 12 Balanced save (12 wu detail, bump off) becomes 6 wu and 6 wu. The same pair saved at version 13 was a hand-picked mix and stays CUSTOM. */
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
    a.video.detail_distance = 4;
    a.video.bump_distance = 0;
    settings_pack(&a, blob); blob[4] = 12;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT &&
           b.video.detail_distance == VIDEO_DETAIL_DISTANCE_DEFAULT && b.video.bump_distance == VIDEO_BUMP_DISTANCE_DEFAULT);
    blob[4] = 13;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM &&
           b.video.detail_distance == 4 && b.video.bump_distance == 0);
    /* Version 14: OBJECT DISTANCE (byte 318). Before it every prop and vehicle drew to the far clip: a save that was a preset takes that preset's
     * distance (an old Balanced becomes 36 wu), a hand-picked mix keeps the far clip (FAR) = the behaviour it was saved with. */
    for (int p = 0; p < VIDEO_PRESETS; ++p) {
        menu_init(&a);
        video_apply_preset(&a.video, p);
        a.video.object_distance = 0;   /* whatever a v13 save left: the byte did not exist */
        if (p == VIDEO_PRESET_XTREME || p == VIDEO_PRESET_FIDELITY) a.video.object_detail = VIDEO_OBJECT_FIDELITY;   /* before v15 the Xtreme preset stored OBJECT DETAIL FIDELITY; Fidelity stored it before DYNAMIC replaced it with the DYNAMIC object detail (v39) */
        if (p == VIDEO_PRESET_PERFORMANCE) a.video.reflection_environment = a.video.reflection_vehicles = VIDEO_REFL_BASIC;   /* before v17 Performance stored BASIC wall / vehicle reflections */
        settings_pack(&a, blob); blob[4] = 13; blob[318] = 3;   /* a stray value there is not read before v14 */
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == p &&
               b.video.object_distance == video_preset_rows[p].object_distance);
    }
    assert(video_preset_rows[VIDEO_PRESET_PERFORMANCE].object_distance == 1 && video_object_distance[2] == 24.0f &&
           video_preset_rows[VIDEO_PRESET_DEFAULT].object_distance == 1 && video_object_distance[1] == 16.0f &&   /* 16 wu since v37 (24 wu in v28-36) */
           video_preset_rows[VIDEO_PRESET_FIDELITY].object_distance == 2 && video_object_distance[4] == 55.0f &&   /* Fidelity 24 wu since v43 (55 wu before) */
           video_preset_rows[VIDEO_PRESET_XTREME].object_distance == VIDEO_OBJECT_DISTANCE_FAR && video_object_distance[VIDEO_OBJECT_DISTANCE_FAR] == 0.0f);
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
    a.video.particles = 0;   /* a hand-picked mix */
    settings_pack(&a, blob); blob[4] = 13;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM && b.video.object_distance == VIDEO_OBJECT_DISTANCE_FAR);
    blob[4] = 14; blob[318] = 1;   /* the same mix saved at v14 keeps the byte */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_distance == 1);
    blob[318] = 99;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_distance == VIDEO_OBJECT_DISTANCE_COUNT - 1);   /* clamped */
    /* Version 15: OBJECT DETAIL XTREME (3). A v14 Xtreme save stored FIDELITY (2) and takes XTREME; a v14 Fidelity save stays Fidelity; the same
     * Xtreme-with-FIDELITY mix saved at v15 was hand-picked and stays CUSTOM. */
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_XTREME);
    assert(a.video.object_detail == VIDEO_OBJECT_XTREME);
    a.video.object_detail = VIDEO_OBJECT_FIDELITY;
    settings_pack(&a, blob); blob[4] = 14;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_XTREME && b.video.object_detail == VIDEO_OBJECT_XTREME);
    blob[4] = 15;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM && b.video.object_detail == VIDEO_OBJECT_FIDELITY);
    video_apply_preset(&a.video, VIDEO_PRESET_FIDELITY);
    a.video.object_detail = VIDEO_OBJECT_FIDELITY;   /* an older Fidelity stored HIGH; today's preset has MEDIUM (v43; DYNAMIC in v39-42) */
    settings_pack(&a, blob); blob[4] = 14;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_FIDELITY && b.video.object_detail == VIDEO_OBJECT_BALANCED);
    /* Version 17 (the chrome matcap): Performance WALL / VEHICLE REFLECTIONS OFF, Balanced walls BASIC. A v16 or older Performance save stored
     * BASIC / BASIC and takes OFF / OFF; a v16 Balanced save stored MEDIUM walls and takes BASIC; a v15 Balanced (BASIC) is Balanced as it is;
     * a hand-picked BASIC / BASIC mix stays; the same Performance-with-BASIC saved at v17 was hand-picked and stays CUSTOM. */
    assert(video_preset_rows[VIDEO_PRESET_DEFAULT].reflection_environment == VIDEO_WALL_GLASS && video_preset_rows[VIDEO_PRESET_DEFAULT].reflection_vehicles == VIDEO_REFL_BASIC &&   /* v25: GLASS ONLY */
           video_preset_rows[VIDEO_PRESET_PERFORMANCE].reflection_environment == VIDEO_REFL_OFF && video_preset_rows[VIDEO_PRESET_PERFORMANCE].reflection_vehicles == VIDEO_REFL_OFF &&
           video_preset_rows[VIDEO_PRESET_PERFORMANCE].reflection_armour == VIDEO_REFL_BASIC);
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
    a.video.reflection_environment = a.video.reflection_vehicles = VIDEO_REFL_BASIC;   /* before v17 Performance stored BASIC wall / vehicle reflections */
    for (int version = 15; version <= 16; version++) {
        settings_pack(&a, blob); blob[4] = (uint8_t)version;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE &&
               b.video.reflection_environment == VIDEO_REFL_OFF && b.video.reflection_vehicles == VIDEO_REFL_OFF && b.video.reflection_armour == VIDEO_REFL_BASIC);
    }
    blob[4] = 17;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM && b.video.reflection_environment == VIDEO_REFL_BASIC);
    a.video.particles = 1;   /* a hand-picked mix */
    settings_pack(&a, blob); blob[4] = 16;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM &&
           b.video.reflection_environment == VIDEO_REFL_BASIC && b.video.reflection_vehicles == VIDEO_REFL_BASIC);
    video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
    a.video.reflection_environment = VIDEO_REFL_MEDIUM;   /* v16 Balanced */
    settings_pack(&a, blob); blob[4] = 16;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT && b.video.reflection_environment == VIDEO_WALL_GLASS);
    blob[4] = 15;   /* MEDIUM was hand-picked at v15 */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM && b.video.reflection_environment == VIDEO_REFL_MEDIUM);
    video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
    settings_pack(&a, blob); blob[4] = 15;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT && b.video.reflection_environment == VIDEO_WALL_GLASS);
    /* Version 9's exact old Fidelity table is now Xtreme; a custom version-9 mix would stay untouched. */
    menu_init(&a);
    a.video.res_index = 1; a.video.draw_distance = VIDEO_DRAW_COUNT - 1; a.video.object_detail = VIDEO_OBJECT_FIDELITY; a.video.particles = 2; a.video.flash_objects = 1;
    a.video.detail_distance = 6; a.video.bump_distance = 6;
    a.video.reflection_environment = VIDEO_REFL_FULL; a.video.reflection_vehicles = VIDEO_REFL_FULL; a.video.reflection_armour = VIDEO_REFL_FULL;
    a.video.object_lighting = VIDEO_LIGHTING_LIGHTMAP; a.video.object_shadows = 3; a.video.reflection_distance = 3;
    settings_pack(&a, blob); blob[4] = 9;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_XTREME);
    blob[304] = 9; blob[305] = 9; blob[306] = 9; blob[307] = 9; blob[308] = 99; blob[309] = 99;
    blob[310] = 99; blob[311] = 99; blob[312] = 7; blob[315] = 9; blob[316] = 99; blob[317] = 99;   /* clamped */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(b.video.draw_distance == VIDEO_DRAW_VALUES - 1 && b.video.object_detail == VIDEO_OBJECT_DETAIL_LEVELS - 1 &&
           b.video.particles == VIDEO_PARTICLE_COUNT - 1 && b.video.flash_objects == 1 &&
           b.video.detail_distance == VIDEO_DETAIL_DISTANCE_COUNT - 1 && b.video.bump_distance == VIDEO_BUMP_DISTANCE_COUNT - 1 &&
           b.video.reflection_environment == VIDEO_WALL_COUNT - 1 && b.video.reflection_vehicles == VIDEO_REFL_LEVELS - 1 &&
           b.video.reflection_armour == VIDEO_REFL_LEVELS - 1 && b.video.reflection_distance == VIDEO_REFLECTION_DISTANCE_COUNT - 1 &&
           b.video.object_lighting == video_preset_rows[VIDEO_PRESET_DEFAULT].object_lighting && b.video.object_shadows == video_shadow_kept[VIDEO_SHADOW_COUNT - 1]);   /* #437: a save matching no preset takes Balanced's lighting (ROOM + WEAPONS), whatever its byte says */
    /* versions 6 to 8 (reflection quality OFF / BASIC / FULL, a selected target, three toggles at 310-314): a save that was a preset stays that
     * preset (its new reflection levels, lighting, shadows, distance); the old presets stored BASIC / FULL / FULL with every toggle on */
    static const unsigned char old_quality[3] = { 1, 2, 2 };
    for (int version = 6; version <= 8; version++)
        for (int p = 0; p < 3; p++) {
            menu_init(&a);
            video_apply_preset(&a.video, p);
            settings_pack(&a, blob);
            blob[4] = (uint8_t)version;
            blob[310] = old_quality[p]; blob[311] = 0; blob[312] = 1; blob[313] = 1; blob[314] = 1;
            if (version < 7) { blob[315] = 0xEE; blob[316] = 0xEE; }   /* whatever lay there */
            if (version < 8) blob[317] = 0xEE;
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 &&
                   b.video.reflection_environment >= VIDEO_REFL_OFF && b.video.reflection_environment < VIDEO_WALL_COUNT &&   /* GLASS ONLY (v25) is the 5th */
                   b.video.reflection_armour >= VIDEO_REFL_OFF && b.video.reflection_armour <= VIDEO_REFL_FULL);
        }
    /* a version 6 custom mix maps each target: FULL quality with the environment toggle -> the real wall reflection, the vehicles toggle off -> off,
     * the visor level from OBJECT DETAIL (Balanced: the 4x visor) */
    menu_init(&a);
    a.video.particles = 0;   /* CUSTOM */
    settings_pack(&a, blob);
    blob[4] = 6; blob[310] = 2; blob[311] = 0; blob[312] = 1; blob[313] = 0; blob[314] = 1;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM &&
           b.video.reflection_environment == VIDEO_REFL_FULL && b.video.reflection_vehicles == VIDEO_REFL_OFF &&
           b.video.reflection_armour == VIDEO_REFL_MEDIUM && b.video.object_lighting == VIDEO_LIGHTING_BALANCED &&   /* a v6 blob does not hold lighting or reflection distance: they stay at the new Balanced's */
           b.video.object_shadows == VIDEO_SHADOW_DEFAULT && b.video.reflection_distance == VIDEO_REFLECTION_BALANCED);
    blob[310] = 0;   /* quality OFF: nothing reflects */
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.reflection_environment == VIDEO_REFL_OFF &&
           b.video.reflection_vehicles == VIDEO_REFL_OFF && b.video.reflection_armour == VIDEO_REFL_OFF);
    menu_init(&a);
    a.video.draw_distance = 0; a.video.object_detail = 1; a.video.particles = 0; a.video.flash_objects = 0;
    a.video.detail_distance = 6; a.video.bump_distance = 6;
    /* a version 2 save keeps its bindings and leaves the new options at their defaults (whatever lies at 304) */
    a.video.res_index = 1;
    settings_pack(&a, blob);
    blob[4] = 2; blob[12] = 5;   /* version 2 stored the render scale index: 5 = 100% */
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(b.video.res_index == 1 && !memcmp(&a.controls, &b.controls, sizeof(a.controls)));
    assert(b.video.draw_distance == VIDEO_DRAW_DEFAULT && b.video.object_detail == VIDEO_OBJECT_DETAIL_DEFAULT &&
           b.video.particles == VIDEO_PARTICLE_BALANCED && b.video.flash_objects == 1 &&
           b.video.detail_distance == VIDEO_DETAIL_DISTANCE_DEFAULT &&
           b.video.reflection_environment == video_preset_rows[VIDEO_PRESET_DEFAULT].reflection_environment &&
           b.video.reflection_vehicles == video_preset_rows[VIDEO_PRESET_DEFAULT].reflection_vehicles &&
           b.video.reflection_armour == video_preset_rows[VIDEO_PRESET_DEFAULT].reflection_armour &&
           b.video.anti_aliasing == VIDEO_AA_2X);   /* Balanced's; byte 15 was zero padding in version 2, the v11 step gives Balanced its 2X */
    /* byte 304: the percent; a save from before the 5% steps held the index of 60 / 80 / 100% */
    menu_init(&a);
    for (int i = 0; i < VIDEO_DRAW_VALUES; i++) {
        a.video.draw_distance = i;
        settings_pack(&a, blob);
        assert(blob[304] == (i == VIDEO_DRAW_DYNAMIC_STRONG ? 101 : i == VIDEO_DRAW_DYNAMIC ? 102 : (uint8_t)(video_draw_scale[i] * 100.0f + 0.5f)));   /* DYNAMIC (STRONG) (v39) and DYNAMIC (v43) are past 100% */
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.draw_distance == i);
    }
    static const float old_draw[3] = { 0.6f, 0.8f, 1.0f };
    for (int old = 0; old < 3; old++) {
        blob[304] = (uint8_t)old;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_draw_scale[b.video.draw_distance] == old_draw[old]);
    }
    assert(video_draw_scale[VIDEO_DRAW_60] == 0.6f && video_draw_scale[video_preset_rows[VIDEO_PRESET_PERFORMANCE].draw_distance] == 0.3f &&
           video_preset_rows[VIDEO_PRESET_FIDELITY].draw_distance == VIDEO_DRAW_INDEX(75) && video_preset_rows[VIDEO_PRESET_XTREME].draw_distance == VIDEO_DRAW_INDEX(90));
    assert(VIDEO_DRAW_DEFAULT == VIDEO_DRAW_DYNAMIC && video_particle_cap[VIDEO_PARTICLE_DEFAULT] == 64 &&   /* Balanced v28 (user 2026-10-21) */
           video_detail_distance[VIDEO_DETAIL_DISTANCE_DEFAULT] == 16.0f &&
           video_detail_distance[0] == 0.0f);
    /* versions 1-3 stored a render scale index: 100% (5) is 640x480, every lower scale the 320x240 video mode; the old 66%
     * default (index 3, versions 1-2) becomes 640x480 */
    blob[4] = 2; blob[12] = 3;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.res_index == VIDEO_RES_DEFAULT);
    blob[4] = 3;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.res_index == 0);
    blob[12] = 5;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.res_index == 1);
    blob[4] = 4; blob[12] = 0;   /* version 4 holds the new index as is */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.res_index == 0);
    blob[12] = 1;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.res_index == 1);
    blob[4] = 45;
    assert(settings_unpack(&b, blob, sizeof(blob)) == -1);   /* a newer version is refused (v44 is this build's: her spec 2026-11-20) */
    blob[4] = 2;
    assert(settings_unpack(&b, blob, SETTINGS_SIZE_V35 - 1) == -1);
    /* Version 19: ARMOUR DETAIL (byte 319). A version 18 save that was a preset takes that preset's (Performance off, Balanced on), a hand-picked
     * mix the default (ON); byte 319 is not read before v19. */
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
    assert(a.video.armour_detail == 0 && video_preset_rows[VIDEO_PRESET_DEFAULT].armour_detail == 1 &&
           video_preset_rows[VIDEO_PRESET_FIDELITY].armour_detail == 1 && video_preset_rows[VIDEO_PRESET_XTREME].armour_detail == 1);
    settings_pack(&a, blob); blob[4] = 18; blob[319] = 1;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE && b.video.armour_detail == 0);
    menu_init(&a);
    settings_pack(&a, blob); blob[4] = 18; blob[319] = 0;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT && b.video.armour_detail == 1);
    a.video.particles = 0;   /* a hand-picked mix */
    settings_pack(&a, blob); blob[4] = 18; blob[319] = 0;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.armour_detail == 1);
    blob[4] = 19;   /* the same bytes at v19: byte 319 as saved */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.armour_detail == 0);
    /* Version 20: OBJECT SHADOWS 4 = 16 CAST (Fidelity, Xtreme). A v19 Fidelity save stored 3: it stays Fidelity and takes 16 CAST; a v19
     * hand-picked mix with 16 keeps straight-down 16. */
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_FIDELITY);
    assert(a.video.object_shadows == video_preset_rows[VIDEO_PRESET_FIDELITY].object_shadows);   /* 16 CAST until v24 */
    a.video.object_shadows = 3;
    settings_pack(&a, blob); blob[4] = 19;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_FIDELITY && b.video.object_shadows == video_preset_rows[VIDEO_PRESET_FIDELITY].object_shadows);
    a.video.particles = 0;   /* hand-picked */
    settings_pack(&a, blob); blob[4] = 19;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == 3);
    video_apply_preset(&a.video, VIDEO_PRESET_FIDELITY);
    a.video.object_shadows = 3;
    settings_pack(&a, blob); blob[4] = 18;   /* v18 Fidelity: armour detail and the shadow value both migrate */
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_FIDELITY);
    /* Version 23: OBJECT SHADOWS 5 = 16 VOLUME (Xtreme). A v20-22 Xtreme save stored 16 CAST: it stays Xtreme and takes 16 VOLUME; a v19 Xtreme save
     * (16) too; a hand-picked 16 CAST stays; a v23 save keeps what it stored. */
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_XTREME);
    assert(a.video.object_shadows == video_preset_rows[VIDEO_PRESET_XTREME].object_shadows && video_shadow_volume[VIDEO_SHADOW_VOLUME] == 2 && video_shadow_volume[VIDEO_SHADOW_CAST] == 0);
    a.video.object_shadows = VIDEO_SHADOW_CAST;
    for (int version = 20; version <= 22; version++) {
        settings_pack(&a, blob); blob[4] = (uint8_t)version;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_XTREME && b.video.object_shadows == video_preset_rows[VIDEO_PRESET_XTREME].object_shadows);
    }
    settings_pack(&a, blob);   /* v23: a hand-picked 16 CAST on top of Xtreme stays (CUSTOM) */
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == VIDEO_SHADOW_CAST && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
    a.video.object_shadows = 3;
    settings_pack(&a, blob); blob[4] = 19;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_XTREME && b.video.object_shadows == video_preset_rows[VIDEO_PRESET_XTREME].object_shadows);
    a.video.object_shadows = VIDEO_SHADOW_CAST; a.video.particles = 0;   /* hand-picked at v22: stays 16 CAST */
    settings_pack(&a, blob); blob[4] = 22;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == VIDEO_SHADOW_CAST);
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_FIDELITY);   /* a v22 Fidelity save stored 16 CAST: it takes 8 VOLUME (v24) */
    a.video.object_shadows = VIDEO_SHADOW_CAST;
    settings_pack(&a, blob); blob[4] = 22;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_FIDELITY && b.video.object_shadows == video_preset_rows[VIDEO_PRESET_FIDELITY].object_shadows);
    /* Version 24: 4 / 8 / 16 VOLUME at 5 / 6 / 7. A v23 Balanced save (8) takes 4 VOLUME, a v23 Fidelity save (16 CAST) 8 VOLUME, a v23 Xtreme save
     * (16 VOLUME at index 5) stays Xtreme at 7; a hand-picked v23 16 VOLUME stays 16 VOLUME; a hand-picked 8 stays 8. */
    menu_init(&a);
    a.video.object_shadows = 2;
    settings_pack(&a, blob); blob[4] = 23;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT && b.video.object_shadows == VIDEO_SHADOW_DEFAULT);   /* 8 blobs again since v25 */
    video_apply_preset(&a.video, VIDEO_PRESET_FIDELITY);
    a.video.object_shadows = VIDEO_SHADOW_CAST;
    settings_pack(&a, blob); blob[4] = 23;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_FIDELITY && b.video.object_shadows == video_preset_rows[VIDEO_PRESET_FIDELITY].object_shadows);
    video_apply_preset(&a.video, VIDEO_PRESET_XTREME);
    a.video.object_shadows = 5;
    settings_pack(&a, blob); blob[4] = 23;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_XTREME && b.video.object_shadows == video_preset_rows[VIDEO_PRESET_XTREME].object_shadows);
    a.video.particles = 0;   /* hand-picked 16 VOLUME */
    settings_pack(&a, blob); blob[4] = 23;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == video_shadow_kept[VIDEO_SHADOW_VOLUME])   /* 16 VOLUME is CALIBUR now (2026-10-25) */;
    menu_init(&a);
    a.video.object_shadows = 2; a.video.particles = 0;   /* hand-picked 8 */
    settings_pack(&a, blob); blob[4] = 23;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == VIDEO_SHADOW_ITALIAN);   /* 8 blobs, deprecated in v31 */
    /* v21: PARTICLES 3 = XTREME. A v20 Xtreme save stored 2 (128) and becomes XTREME; a v20 Fidelity save keeps 2; a hand-picked 128 stays. */
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_XTREME);
    a.video.particles = 2; a.video.object_shadows = VIDEO_SHADOW_CAST; a.video.object_lighting = VIDEO_LIGHTING_LIGHTMAP;   /* as v20 stored Xtreme */
    settings_pack(&a, blob); blob[4] = 20;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_XTREME && b.video.particles == VIDEO_PARTICLE_XTREME);
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_FIDELITY);
    a.video.object_lighting = VIDEO_LIGHTING_LIGHTMAP;   /* as v20 stored Fidelity */
    settings_pack(&a, blob); blob[4] = 20;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_FIDELITY && b.video.particles == 2);
    menu_init(&a);
    a.video.particles = 1;   /* hand-picked 64 on Balanced (128 since 2026-11-10) at v20: stays */
    settings_pack(&a, blob); blob[4] = 20;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.particles == 1 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
    a.video.particles = VIDEO_PARTICLE_XTREME;   /* the new value survives a round trip */
    settings_pack(&a, blob);
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.particles == VIDEO_PARTICLE_XTREME);
    /* Version 25 (presets cheapest -> most expensive): a v24 save of each preset, with the values v24 stored, loads as that preset's v25 values */
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
    a.video.anti_aliasing = VIDEO_AA_2X; a.video.detail_distance = 2;
    settings_pack(&a, blob); blob[4] = 24;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE && b.video.anti_aliasing == VIDEO_AA_OFF &&
           b.video.detail_distance == 1);
    video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
    a.video.reflection_environment = VIDEO_REFL_BASIC; a.video.object_shadows = VIDEO_SHADOW_VOLUME_4; a.video.reflection_distance = 0;
    settings_pack(&a, blob); blob[4] = 24;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT && b.video.reflection_environment == VIDEO_WALL_GLASS &&
           b.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL && b.video.reflection_distance == VIDEO_REFLECTION_BALANCED);   /* and on to the current Balanced (v28, v37; the v24 step lands on the preset's own value: SH4DOW MAP 2026-11-27, ROCKFORT LOW again 2026-12-02) */
    video_apply_preset(&a.video, VIDEO_PRESET_FIDELITY);
    a.video.bump_distance = 0; a.video.reflection_vehicles = VIDEO_REFL_FULL;
    settings_pack(&a, blob); blob[4] = 24;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_FIDELITY && b.video.bump_distance == video_preset_rows[VIDEO_PRESET_FIDELITY].bump_distance &&
           b.video.reflection_vehicles == video_preset_rows[VIDEO_PRESET_FIDELITY].reflection_vehicles);
    a.video.particles = 0;   /* hand-picked: keeps its v24 values */
    settings_pack(&a, blob); blob[4] = 24;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM && b.video.bump_distance == 0 &&
           b.video.reflection_vehicles == VIDEO_REFL_FULL);
    a.video.reflection_environment = VIDEO_WALL_GLASS;   /* the new value packs and reads back */
    settings_pack(&a, blob);
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.reflection_environment == VIDEO_WALL_GLASS);
    /* Version 26 stored OBJECT LIGHTING value 3 = ROOM + ALL LAMPS for Xtreme (the user's ruling 2026-10-21). #282 (her order 2026-11-11): the menu was SIMPLE (1) and FULL (3, that value); #437: ROOM LIGHTS (1), ROOM + WEAPONS (2), FULL LIGHTING (3);
     * Balanced, Fidelity and Xtreme ROOM + WEAPONS, Performance ROOM LIGHTS: the load takes the preset's value (video_lighting_from_preset). Every stored value loads: 0 -> SIMPLE, 2 and 4 -> FULL, so an old preset save is still its preset. */
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_XTREME);
    assert(a.video.object_lighting == VIDEO_LIGHTING_WEAPONS && video_preset_rows[VIDEO_PRESET_FIDELITY].object_lighting == VIDEO_LIGHTING_WEAPONS);
    settings_pack(&a, blob); blob[4] = 25;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_XTREME && b.video.object_lighting == VIDEO_LIGHTING_WEAPONS);
    {   /* this version's saves, each stored value under the preset that held it: the old Performance (FIXED SUN, ROOM), the 2026-11-10 Balanced / Fidelity / Xtreme (ROOM + LAMPS),
         * a hand-picked LAMPS or MAX on Balanced: each loads as its preset */
        static const struct { int preset, stored, held, reads; } rows[] = {
            { VIDEO_PRESET_PERFORMANCE, VIDEO_LIGHTING_SIMPLE, VIDEO_LIGHTING_LIGHTMAP, VIDEO_PRESET_PERFORMANCE },      /* FIXED SUN -> SIMPLE */
            { VIDEO_PRESET_PERFORMANCE, VIDEO_LIGHTING_LIGHTMAP, VIDEO_LIGHTING_LIGHTMAP, VIDEO_PRESET_PERFORMANCE },    /* ROOM = SIMPLE */
            { VIDEO_PRESET_DEFAULT, VIDEO_LIGHTING_LIGHTS, VIDEO_LIGHTING_WEAPONS, VIDEO_PRESET_DEFAULT },            /* ROOM + LAMPS -> FULL */
            { VIDEO_PRESET_FIDELITY, VIDEO_LIGHTING_LIGHTS, VIDEO_LIGHTING_WEAPONS, VIDEO_PRESET_FIDELITY },
            { VIDEO_PRESET_XTREME, VIDEO_LIGHTING_LIGHTS, VIDEO_LIGHTING_WEAPONS, VIDEO_PRESET_XTREME },
            { VIDEO_PRESET_DEFAULT, VIDEO_LIGHTING_LAMPS, VIDEO_LIGHTING_WEAPONS, VIDEO_PRESET_DEFAULT },             /* LAMPS -> FULL */
            { VIDEO_PRESET_DEFAULT, VIDEO_LIGHTING_LIGHTS_FULL, VIDEO_LIGHTING_WEAPONS, VIDEO_PRESET_DEFAULT } };     /* MAX = FULL */
        for (unsigned i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
            menu_init(&a);
            video_apply_preset(&a.video, rows[i].preset);
            settings_pack(&a, blob);
            blob[315] = (uint8_t)rows[i].stored;
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_lighting == rows[i].held && video_preset_of(&b.video) == rows[i].reads);
        }
        assert(video_preset_rows[VIDEO_PRESET_PERFORMANCE].object_lighting == VIDEO_LIGHTING_LIGHTMAP && video_preset_rows[VIDEO_PRESET_DEFAULT].object_lighting == VIDEO_LIGHTING_WEAPONS &&
               video_preset_rows[VIDEO_PRESET_FIDELITY].object_lighting == VIDEO_LIGHTING_WEAPONS && video_preset_rows[VIDEO_PRESET_XTREME].object_lighting == VIDEO_LIGHTING_WEAPONS);   /* her order: Performance SIMPLE, the rest FULL */
        {   /* #437: a save of this build keeps the player's value (bit 7): FULL LIGHTING on a Balanced save stays 3 and reads CUSTOM (no preset holds it); a save without the bit (the no row days) takes the preset's */
            menu_init(&a);
            video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
            a.video.object_lighting = VIDEO_LIGHTING_LIGHTS_FULL;
            settings_pack(&a, blob);
            assert(blob[315] == (VIDEO_LIGHTING_LIGHTS_FULL | 0x80));
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_lighting == VIDEO_LIGHTING_LIGHTS_FULL && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
            blob[315] = VIDEO_LIGHTING_LIGHTS_FULL;   /* the same save without bit 7: an old save, the preset's value */
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_lighting == VIDEO_LIGHTING_BALANCED);
            video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
            a.video.object_lighting = VIDEO_LIGHTING_WEAPONS;   /* a chosen ROOM + WEAPONS on Performance */
            settings_pack(&a, blob);
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_lighting == VIDEO_LIGHTING_WEAPONS && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
        }
        menu_init(&a);
        video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
        settings_pack(&a, blob);
        menu_init(&b);
        assert(blob[315] == (VIDEO_LIGHTING_WEAPONS | 0x80) && settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_lighting == VIDEO_LIGHTING_WEAPONS && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT);
    }
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_FIDELITY);
    settings_pack(&a, blob); blob[4] = 25;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_FIDELITY && b.video.object_lighting == VIDEO_LIGHTING_WEAPONS);
    /* Version 27 (user 2026-10-21): DRAW DISTANCE presets 50 / 60 / 75 / 90% (were 60 / 80 / 100 / 100%), 30% the lowest. A v26 preset save takes its
     * preset's new percent; a hand-picked percent stays. */
    static const int v26_pct[VIDEO_PRESETS] = { 60, 80, 100, 100 }, v27_pct[VIDEO_PRESETS] = { 30, 90, 90, 90 }; (void)v27_pct;   /* Balanced 40% since v28, Performance 30% since 2026-10-25 (was 50%) */
    for (int p = 0; p < VIDEO_PRESETS; p++) {
        menu_init(&a);
        video_apply_preset(&a.video, p);
        a.video.draw_distance = VIDEO_DRAW_INDEX(v26_pct[p]);
        if (p == VIDEO_PRESET_DEFAULT) a.video.object_detail = VIDEO_OBJECT_BALANCED;   /* an old Balanced stored MEDIUM */
        settings_pack(&a, blob);
        blob[4] = 26;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.draw_distance == video_preset_rows[p].draw_distance && video_preset_of(&b.video) == p);
    }
    {   /* 2026-10-25: Performance's DRAW DISTANCE 50 -> 30% (below Balanced's 40%), once, by content (MENU_FLAG_DRAW30, byte 321): an old Performance save takes it; a mix keeps its percent */
        menu_init(&a);
        video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
        a.video.draw_distance = VIDEO_DRAW_INDEX(50);
        settings_pack(&a, blob);
        blob[SETTINGS_SIZE_V38] = 0;   /* a save from before the bit */
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.draw_distance == VIDEO_DRAW_INDEX(30) && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE && (b.unlocks & (int)MENU_FLAG_DRAW30));
        settings_pack(&b, blob);   /* saved again with the bit: a hand-picked 50% on Performance's other values now stays */
        b.video.draw_distance = VIDEO_DRAW_INDEX(50);
        settings_pack(&b, blob);
        menu_init(&a);
        assert(settings_unpack(&a, blob, sizeof(blob)) == 0 && a.video.draw_distance == VIDEO_DRAW_INDEX(50) && video_preset_of(&a.video) == VIDEO_PRESET_CUSTOM);
        menu_init(&a);
        video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
        a.video.draw_distance = VIDEO_DRAW_INDEX(50);   /* not Performance's other values: stays */
        settings_pack(&a, blob);
        blob[SETTINGS_SIZE_V38] = 0;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.draw_distance == VIDEO_DRAW_INDEX(50));
        menu_init(&a);   /* an older save (v30) that was Performance at 50% with the old FOGGY HILL: both moves happen */
        video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
        a.video.draw_distance = VIDEO_DRAW_INDEX(50);
        a.video.object_shadows = VIDEO_SHADOW_FOGGY_HILL;
        settings_pack(&a, blob);
        blob[SETTINGS_SIZE_V38] = 0;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE && b.video.draw_distance == VIDEO_DRAW_INDEX(30) && b.video.object_shadows == VIDEO_SHADOW_FAIRY);
    }
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
    a.video.draw_distance = VIDEO_DRAW_INDEX(85);   /* a hand-picked mix */
    settings_pack(&a, blob);
    blob[4] = 26;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.draw_distance == VIDEO_DRAW_INDEX(85));
    a.video.draw_distance = 0;   /* 30% round trips */
    settings_pack(&a, blob);
    menu_init(&b);
    assert(blob[304] == 30 && settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.draw_distance == 0);
    /* Version 28 (user 2026-10-21, "the gameplay framerate was perfect"): Balanced = 40% draw, 16 wu detail, 3 wu bump, 24 wu objects, 16 + SOFT LIMBS,
     * 24 wu reflections, FULL ARMOUR. A v27 save of the old Balanced loads as the new one; a hand-picked mix keeps its values. */
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
    assert(a.video.draw_distance == VIDEO_DRAW_DYNAMIC && video_detail_distance[a.video.detail_distance] == 16.0f &&
           video_object_distance[a.video.object_distance] == 16.0f &&
           a.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL && video_reflection_distance[a.video.reflection_distance] == 7.2f &&   /* her values 2026-11-10: 27 m, ROOM + LAMPS (FULL since #282), 128 */
           a.video.reflection_armour == VIDEO_SHINE_LOCK_ARMOUR && a.video.reflection_vehicles == VIDEO_REFL_BASIC &&
           a.video.reflection_environment == VIDEO_WALL_GLASS && a.video.object_lighting == VIDEO_LIGHTING_BALANCED && a.video.object_detail == VIDEO_OBJECT_DYNAMIC &&
           a.video.particles == VIDEO_PARTICLE_BALANCED && a.video.shader_water == VIDEO_WATER_BALANCED && a.video.flash_objects && a.video.anti_aliasing == VIDEO_AA_2X && a.video.armour_detail);
    a.video.draw_distance = VIDEO_DRAW_INDEX(60); a.video.detail_distance = 2; a.video.bump_distance = 2; a.video.object_distance = 3;
    a.video.object_shadows = 2; a.video.reflection_distance = 1; a.video.reflection_armour = VIDEO_REFL_MEDIUM;   /* the v27 Balanced */
    a.video.object_detail = VIDEO_OBJECT_BALANCED;   /* MEDIUM, as the old Balanced stored it */
    settings_pack(&a, blob);
    blob[4] = 27;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT && b.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL);   /* and on to the current Balanced */
    a.video.particles = 0;   /* hand-picked: keeps its v27 values */
    settings_pack(&a, blob);
    blob[4] = 27;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM && b.video.object_shadows == VIDEO_SHADOW_ITALIAN &&   /* 8 blobs: deprecated (v31) */
           b.video.draw_distance == VIDEO_DRAW_INDEX(60) && b.video.reflection_armour == VIDEO_REFL_MEDIUM);
    blob[4] = 28;   /* the old Balanced values saved at v28 are a hand-picked choice */
    a.video.particles = 1;
    settings_pack(&a, blob);
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
    /* OBJECT SHADOWS FULL LIMBS (9) and LIGHT LIMBS (10), appended (user 2026-10-21): no saved index moved. FULL LIMBS is deprecated since v31 (user 2026-10-22):
     * a saved one loads as FOGGY HILL (LIGHT LIMBS), which on a Balanced save is Balanced again */
    menu_init(&a);
    video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
    a.video.object_shadows = VIDEO_SHADOW_SOFT_FULL;
    settings_pack(&a, blob);
    menu_init(&b);
    assert(blob[4] == 44 && settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL_HIGH && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);   /* since 2026-10-24 stored 9 is FOGGY HILL (HIGH) itself: on Balanced a mix (it loaded as FOGGY HILL before) */
    a.video.object_shadows = VIDEO_SHADOW_SOFT_LIGHT;
    settings_pack(&a, blob);
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == VIDEO_SHADOW_SOFT_LIGHT);
    /* WORLD SERIES (12 since 2026-10-25; 11 until then, user 2026-10-22), appended the same way: it round trips on the current version and is no preset, so a Balanced save with it reads CUSTOM */
    a.video.object_shadows = VIDEO_SHADOW_WORLD_SERIES;
    settings_pack(&a, blob);
    menu_init(&b);
    assert(blob[4] == 44 && settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == VIDEO_SHADOW_WORLD_SERIES && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
    video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
    settings_pack(&a, blob);
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT && b.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL);
    /* Version 29 (user 2026-10-21): OBJECT SHADOWS Performance 16 + SOFT LIMBS (was OFF), Balanced / Fidelity / Xtreme 16 + LIGHT LIMBS (were 16 + SOFT LIMBS,
     * 8 VOLUME, 16 VOLUME). A v28 save of an old preset loads as the preset; a hand-picked mix keeps its shadows. */
    {
        static const int v28_shadows[VIDEO_PRESETS] = { 0, VIDEO_SHADOW_SOFT, VIDEO_SHADOW_VOLUME_8, VIDEO_SHADOW_VOLUME };
        assert(video_preset_rows[0].object_shadows == VIDEO_SHADOW_FAIRY && video_preset_rows[1].object_shadows == VIDEO_SHADOW_FOGGY_HILL &&
               video_preset_rows[2].object_shadows == VIDEO_SHADOW_FOGGY_HILL_HIGH && video_preset_rows[3].object_shadows == VIDEO_SHADOW_FOGGY_HILL_HIGH);   /* 2026-10-24: the SAVED table (video_presets_v43), still ROCKFORT HIGH for Fidelity and Xtreme */
        for (int pr = 0; pr < VIDEO_PRESETS; pr++) {
            menu_init(&a);
            video_apply_preset(&a.video, pr);
            a.video.object_shadows = v28_shadows[pr];
            settings_pack(&a, blob);
            blob[4] = 28;
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == pr && b.video.object_shadows == video_preset_rows[pr].object_shadows);
            a.video.particles = (a.video.particles + 1) & 3;   /* hand-picked: keeps its v28 shadows */
            settings_pack(&a, blob);
            blob[4] = 28;
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM && b.video.object_shadows == video_shadow_kept[v28_shadows[pr]]);   /* SOFT LIMBS: deprecated, FOGGY HILL (v31) */
        }
    }
    /* The unlocks (2026-10-23): byte 321, no version step. Round trip; a 321 byte v38 save reads none; an older reader of the 322 bytes ignores the byte. */
    {
        menu_init(&a);
        assert(a.unlocks == (int)MENU_FLAGS_NEW);   /* a new profile: the 2026-10-24 shadow presets need no move */
        a.unlocks = MENU_UNLOCK_H2_CHIEF;
        settings_pack(&a, blob);
        assert(blob[4] == 44 && (blob[321] & MENU_UNLOCK_MASK) == MENU_UNLOCK_H2_CHIEF);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && (b.unlocks & ~(int)MENU_FLAGS_NEW) == MENU_UNLOCK_H2_CHIEF);
        b.unlocks = 7;
        assert(settings_unpack(&b, blob, SETTINGS_SIZE_V38) == 0 && b.unlocks == (int)MENU_FLAGS_NEW);   /* a save from before the byte: nothing found; the shadow presets checked */
        a.unlocks = (int)(MENU_UNLOCK_H2_CHIEF | MENU_FLAG_SCHEME_ASKED | MENU_FLAG_ALT_CHIEF);   /* SETTINGS > MASTER CHIEF = HALO 2: bit 2, no version step */
        settings_pack(&a, blob);
        menu_init(&b);
        assert(blob[4] == 44 && (blob[321] & MENU_UNLOCK_MASK) == 7 && settings_unpack(&b, blob, sizeof(blob)) == 0 && (b.unlocks & ~(int)MENU_FLAGS_NEW) == 7);
        menu_sanitize(&b);
        assert((b.unlocks & ~(int)MENU_FLAGS_NEW) == 7);   /* found and chosen: kept */
        a.unlocks = (int)MENU_FLAG_ALT_CHIEF;   /* chosen but never found: the first model */
        settings_pack(&a, blob);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
        menu_sanitize(&b);
        assert((b.unlocks & ~(int)MENU_FLAGS_NEW) == 0);
    }
    /* The OBJECT SHADOWS presets of 2026-10-24 (Performance FAIRY, Fidelity / Xtreme FOGGY HILL (HIGH)): a save that was exactly one of those presets with the old
     * FOGGY HILL takes the new value once (MENU_FLAG_SHADOW_PRESETS, byte 321, no version step); a mix stays; once the bit is there nothing moves. */
    {
        static const int presets[3] = { VIDEO_PRESET_PERFORMANCE, VIDEO_PRESET_FIDELITY, VIDEO_PRESET_XTREME };
        assert(video_preset_rows[VIDEO_PRESET_PERFORMANCE].object_shadows == VIDEO_SHADOW_FAIRY && video_preset_rows[VIDEO_PRESET_DEFAULT].object_shadows == VIDEO_SHADOW_FOGGY_HILL &&
               video_preset_rows[VIDEO_PRESET_FIDELITY].object_shadows == VIDEO_SHADOW_FOGGY_HILL_HIGH && video_preset_rows[VIDEO_PRESET_XTREME].object_shadows == VIDEO_SHADOW_FOGGY_HILL_HIGH);   /* the SAVED table (v43): Balanced ROCKFORT LOW (a value menu_sanitize keeps) */
        for (int k = 0; k < 3; k++) {
            menu_init(&a);
            video_apply_preset(&a.video, presets[k]);
            const int now = a.video.object_shadows;
            a.video.object_shadows = VIDEO_SHADOW_FOGGY_HILL;   /* the old preset */
            a.unlocks = 0;
            settings_pack(&a, blob);
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == now && video_preset_of(&b.video) == presets[k] && (b.unlocks & (int)MENU_FLAG_SHADOW_PRESETS));
            a.unlocks = (int)MENU_FLAG_SHADOW_PRESETS;   /* already moved: a player's FOGGY HILL (LOW) on that preset stays */
            settings_pack(&a, blob);
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL);
        }
        menu_init(&a);
        video_apply_preset(&a.video, VIDEO_PRESET_FIDELITY);
        a.video.object_shadows = VIDEO_SHADOW_FOGGY_HILL;
        a.video.particles = 0;   /* a mix: not the preset */
        a.unlocks = 0;
        settings_pack(&a, blob);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL && (b.unlocks & (int)MENU_FLAG_SHADOW_PRESETS));
        menu_init(&a);   /* Balanced keeps FOGGY HILL, now named (LOW) */
        a.unlocks = 0;
        settings_pack(&a, blob);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT);
        a.video.object_shadows = VIDEO_SHADOW_FOGGY_HILL_HIGH;   /* stored value 9: itself now (it read as FOGGY HILL before) */
        settings_pack(&a, blob);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL_HIGH);
    }
    /* Version 30: CHEST MOTION on / off, bit 1 of byte 319; version 35: OFF / NORMAL / HIGH in bits 1-2; version 38 (user 2026-10-22; v36 was reserved for it, 47's Balanced took v37): AGE 0..99 in its own byte 320
     * (the blob is 321 bytes now; older saves are 320). A v38 save is read from byte 320; v35-37 OFF -> 0, NORMAL -> 30, HIGH -> 99; a v30-34 ON -> 30, OFF -> 0; older -> 30. */
    {
        menu_init(&a);
        assert(a.video.age == VIDEO_AGE_DEFAULT && VIDEO_AGE_DEFAULT == 35 && SETTINGS_SIZE == 371 && SETTINGS_SIZE_V39 == 322 && SETTINGS_SIZE_V38 == 321 && SETTINGS_SIZE_V35 == 320);
        for (int fr = 0; fr < 2; fr++)
            for (int age = 0; age <= VIDEO_AGE_MAX; age++) {
                a.video.armour_detail = age & 1; a.video.age = age; a.video.frame_rate = fr;
                settings_pack(&a, blob);
                assert(blob[4] == 44 && blob[320] == age && blob[319] == ((age & 1) | 2 | (VIDEO_VEH_DEFAULT + 1) << 3 | fr << 7));   /* bit 1 is FAR PROPS (default ON), bit 2 is no longer written */
                menu_init(&b); b.video.age = -1;
                assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.age == age && b.video.armour_detail == (age & 1) && b.video.frame_rate == fr);
            }
        for (int age = 29; age <= 36; age++) {   /* 2026-11-04: AGE is read as saved at every version (a v42 save at 30 stays 30, a v43 save at 35 stays 35); the default is 30 */
            a.video.age = age; settings_pack(&a, blob); blob[4] = 42;
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.age == age);
            blob[4] = 43;
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.age == age);
        }
        a.video.frame_rate = VIDEO_FPS_CAP30; a.video.armour_detail = 1;
        a.video.age = 42; settings_pack(&a, blob);
        assert(settings_unpack(&b, blob, SETTINGS_SIZE_V35) == -1);   /* a v38 blob needs its byte */
        blob[320] = 200; menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.age == VIDEO_AGE_MAX);   /* clamped */
        for (int ver = 35; ver <= 37; ver++)   /* v35-37 (320 bytes): OFF / NORMAL / HIGH in bits 1-2 */
            for (int bits = 0; bits < 4; bits++) {
                blob[4] = (uint8_t)ver; blob[319] = (uint8_t)(1 | bits << 1);
                menu_init(&b); b.video.age = 5;
                assert(settings_unpack(&b, blob, SETTINGS_SIZE_V35) == 0 && b.video.age == (bits == 0 ? VIDEO_AGE_OFF : bits == 1 ? VIDEO_AGE_DEFAULT : 99) && b.video.armour_detail == 1);   /* a 320 byte save loads; NORMAL is the default (35 since v43) */
            }
        for (int old = 30; old < 35; old++) {   /* the v30-34 bit: ON is the default 30, OFF is 0 */
            blob[4] = (uint8_t)old; blob[319] = 3;
            menu_init(&b); b.video.age = 0;
            assert(settings_unpack(&b, blob, SETTINGS_SIZE_V35) == 0 && b.video.age == VIDEO_AGE_DEFAULT && b.video.armour_detail == 1);
            blob[319] = 1;
            menu_init(&b);
            assert(settings_unpack(&b, blob, SETTINGS_SIZE_V35) == 0 && b.video.age == VIDEO_AGE_OFF);
            blob[319] = 1 | 2 << 1;   /* bit 2 meant nothing then: ON only from bit 1 */
            menu_init(&b);
            assert(settings_unpack(&b, blob, SETTINGS_SIZE_V35) == 0 && b.video.age == VIDEO_AGE_OFF);
        }
        for (int old = 19; old < 30; old++) {   /* a save from before the bit: 30, armour detail as stored */
            blob[4] = (uint8_t)old; blob[319] = 1;
            menu_init(&b); b.video.age = 0;
            assert(settings_unpack(&b, blob, SETTINGS_SIZE_V35) == 0 && b.video.age == VIDEO_AGE_DEFAULT && b.video.armour_detail == 1);
        }
        blob[4] = 18;   /* and before v19 the byte is not read at all */
        menu_init(&b); b.video.age = 0;
        assert(settings_unpack(&b, blob, SETTINGS_SIZE_V35) == 0 && b.video.age == 0);
        for (int pr = 0; pr < VIDEO_PRESETS; pr++)   /* no preset moves it, and it never makes a preset read CUSTOM */
            for (int age = 0; age <= VIDEO_AGE_MAX; age += 11) {
                menu_init(&a);
                video_apply_preset(&a.video, pr);
                a.video.age = age;
                assert(video_preset_of(&a.video) == pr);
            }
    }
    /* Version 31 (user 2026-10-22): OBJECT SHADOWS renamed; 4 / 8 blobs (1, 2) load as ITALIAN, 16 + SOFT / FULL LIMBS (8, 9) as FOGGY HILL, every other value as
     * itself, from every older version; a Performance save (16 + SOFT LIMBS in v29-30, OFF before) is Performance with FOGGY HILL; RESTORE DEFAULTS is Balanced's. */
    {
        static const int want[VIDEO_SHADOW_COUNT] = { 0, VIDEO_SHADOW_ITALIAN, VIDEO_SHADOW_ITALIAN, VIDEO_SHADOW_ITALIAN, VIDEO_SHADOW_FAIRY, VIDEO_SHADOW_FOGGY_HILL,   /* 5 and 6, HEDGEHOG (LOW) / (MED), and 7: CALIBUR (2026-10-23), SH4DOW MAP (2026-11-27), ROCKFORT LOW since 2026-12-02 */
                                                      VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL_HIGH,   /* 9: FOGGY HILL (HIGH) since 2026-10-24 */
                                                      VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_WORLD_SERIES, VIDEO_SHADOW_WORLD_SERIES, VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_WORLD_SERIES,
                                                      VIDEO_SHADOW_FOGGY_HILL, VIDEO_SHADOW_FOGGY_HILL };   /* 13 SHADOW MAP LOW, 15 YOKOSUKA, 16 SHADOW MAP HIGH: ROCKFORT LOW since 2026-12-02 (F-SHADOW-MAP-REMOVE) */   /* 2026-10-25: 11 and 14 (WORLD SERIES (LOW) / (HIGH)) load as WORLD SERIES (12, the former COLOUR), 13 is CALIBUR (the former HIGH), no version step */
        assert(video_preset_rows[VIDEO_PRESET_PERFORMANCE].object_shadows == VIDEO_SHADOW_FAIRY);   /* 2026-10-24 */
        for (int old = 25; old <= 31; old++)   /* the values appended after v31 without a version step: each loads as video_shadow_kept says */
            for (int sh = 0; sh < VIDEO_SHADOW_COUNT; sh++) {
                if (old < 29 && sh > VIDEO_SHADOW_SOFT) continue;   /* 9-11 did not exist yet */
                menu_init(&a);
                a.video.particles = 3; a.video.object_detail = VIDEO_OBJECT_PERFORMANCE;   /* a hand-picked mix: no preset step touches the shadows */
                a.video.object_shadows = sh;
                settings_pack(&a, blob);
                blob[4] = (uint8_t)old;
                menu_init(&b);
                assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == want[sh]);
            }
        for (int old = 29; old <= 30; old++) {   /* the v29-30 Performance preset */
            menu_init(&a);
            video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
            a.video.object_shadows = VIDEO_SHADOW_SOFT;
            settings_pack(&a, blob);
            blob[4] = (uint8_t)old;
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE && b.video.object_shadows == VIDEO_SHADOW_FAIRY);   /* FOGGY HILL, then the 2026-10-24 Performance: FAIRY */
        }
        menu_init(&b);
        assert(b.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL && VIDEO_SHADOW_DEFAULT == VIDEO_SHADOW_FOGGY_HILL);   /* RESTORE DEFAULTS / a new save: Balanced FOGGY HILL (2026-10-23) */
    }
    /* v32 SCREEN SHAPE: the old on/off byte 11 (0 off, 1 on) becomes 4:3 / 16:9 on every older version; v32 holds the shape itself */
    {
        for (int old = 2; old <= 31; old++)
            for (int on = 0; on <= 1; on++) {
                menu_init(&a);
                settings_pack(&a, blob);
                blob[4] = (uint8_t)old; blob[11] = (uint8_t)on;
                menu_init(&b);
                assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.widescreen == (on ? VIDEO_SHAPE_169 : VIDEO_SHAPE_43));
            }
        for (int shape = 0; shape < VIDEO_SHAPE_COUNT; shape++) {
            menu_init(&a);
            a.video.widescreen = shape;
            settings_pack(&a, blob);
            assert(blob[4] == 44 && blob[11] == shape);
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.widescreen == shape);
        }
        /* 768x480 round trips with its rules: 2X anti-aliasing off, no 4:3 (a hand-edited blob is corrected on load) */
        menu_init(&a);
        a.video.res_index = VIDEO_RES_WIDE; a.video.widescreen = VIDEO_SHAPE_169; a.video.anti_aliasing = VIDEO_AA_OFF;
        settings_pack(&a, blob);
        assert(blob[12] == VIDEO_RES_WIDE);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.res_index == VIDEO_RES_WIDE && b.video.widescreen == VIDEO_SHAPE_169 && b.video.anti_aliasing == VIDEO_AA_OFF);
        blob[11] = VIDEO_SHAPE_43;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.res_index == VIDEO_RES_WIDE && b.video.widescreen == VIDEO_SHAPE_1610);
        /* an older save (v31, 640x480, 16:9 on) keeps everything else and the res */
        menu_init(&a);
        a.video.res_index = 0;
        settings_pack(&a, blob);
        blob[4] = 31; blob[11] = 1;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.res_index == 0 && b.video.widescreen == VIDEO_SHAPE_169);
    }
    /* v34 FRAME RATE: byte 319 bit 7; 30 CAP is the default and what every older save loads as */
    {
        menu_init(&a);
        assert(a.video.frame_rate == VIDEO_FPS_CAP30);
        settings_pack(&a, blob);
        assert(!(blob[319] & 0x80));
        a.video.frame_rate = VIDEO_FPS_UNCAPPED; a.video.age = 0; a.video.armour_detail = 1;
        settings_pack(&a, blob);
        assert(blob[319] == (0x83 | (VIDEO_VEH_DEFAULT + 1) << 3) && blob[4] == 44);   /* armour detail bit 0, uncapped bit 7, chest motion clear */
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.frame_rate == VIDEO_FPS_UNCAPPED && !b.video.age && b.video.armour_detail);
        for (int old = 2; old <= 33; old++) {   /* an older version never has the bit: whatever the byte holds, 30 CAP */
            blob[4] = (uint8_t)old; blob[319] |= 0x80;
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.frame_rate == VIDEO_FPS_CAP30);
        }
        menu_init(&a); a.video.frame_rate = 7;
        menu_sanitize(&a);
        assert(a.video.frame_rate == VIDEO_FPS_COUNT - 1);
    }
    /* v37 (user 2026-10-22): BALANCED = OBJECT DISTANCE 16 wu (was 24), OBJECT SHADOWS FAIRY (was FOGGY HILL), REFLECTION DISTANCE 12 wu (was 24), the rest as before.
     * A save that is EXACTLY the old Balanced loads as the new one; any other mix keeps its values. */
    {
        const video_preset_t *nb = &video_preset_rows[VIDEO_PRESET_DEFAULT];
        assert(nb->object_distance == 1 && video_object_distance[1] == 16.0f && nb->object_shadows == VIDEO_SHADOW_FOGGY_HILL &&
               nb->reflection_distance == 1 && video_reflection_distance[1] == 7.2f);   /* 9 wu before the settings diet */
        assert(nb->draw_distance == VIDEO_DRAW_DYNAMIC && nb->detail_distance == 5 && nb->bump_distance == 1 && nb->particles == VIDEO_PARTICLE_BALANCED && nb->object_lighting == VIDEO_LIGHTING_BALANCED &&
               nb->reflection_environment == VIDEO_WALL_GLASS && nb->reflection_vehicles == VIDEO_REFL_BASIC && nb->reflection_armour == VIDEO_SHINE_LOCK_ARMOUR &&
               nb->anti_aliasing == VIDEO_AA_2X && nb->armour_detail == 1 && nb->object_detail == VIDEO_OBJECT_DYNAMIC && nb->flash_objects == 1);   /* every other knob as in v36 (OBJECT DETAIL MEDIUM until v39's DYNAMIC) */
        menu_init(&a);
        assert(a.video.object_distance == 1 && a.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL && a.video.reflection_distance == VIDEO_REFLECTION_BALANCED && video_preset_of(&a.video) == VIDEO_PRESET_DEFAULT);
        /* RESTORE DEFAULTS / a new game: video_defaults is the new Balanced */
        menu_init(&b);
        b.video.object_distance = 5; b.video.object_shadows = 0; b.video.reflection_distance = 5; b.video.anti_aliasing = VIDEO_AA_OFF;
        video_apply_preset(&b.video, VIDEO_PRESET_DEFAULT);
        assert(video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT && b.video.object_distance == 1 && b.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL && b.video.reflection_distance == VIDEO_REFLECTION_BALANCED);
        /* the old Balanced as every version 28-36 stored it: upgraded; at v37 it is a hand pick and reads CUSTOM */
        for (int old = 28; old <= 37; old++) {
            menu_init(&a);
            video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
            a.video.object_distance = 2; a.video.object_shadows = VIDEO_SHADOW_FOGGY_HILL; a.video.reflection_distance = 4;
            assert(video_preset_of(&a.video) == VIDEO_PRESET_CUSTOM);
            settings_pack(&a, blob);
            blob[4] = (uint8_t)old;
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
            if (old < 37)
                assert(video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT && b.video.object_distance == 1 && b.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL && b.video.reflection_distance == VIDEO_REFLECTION_BALANCED);
            else
                assert(video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM && b.video.object_distance == 2 && b.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL && b.video.reflection_distance == 4);
        }
        /* HALOCFG v43 holding the OLD Balanced (64 particles, 12 wu reflections, ROOM LIGHT, water OFF; before her values 2026-11-10): no version step, so it keeps every
         * value and reads CUSTOM (only an exact v42-or-older Balanced becomes the new one; F-PRESETS-BALANCED-HER old-save rule) */
        menu_init(&a);
        video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
        a.video.particles = 1; a.video.reflection_distance = 2; a.video.object_lighting = VIDEO_LIGHTING_LIGHTMAP; a.video.shader_water = 0;
        settings_pack(&a, blob);
        blob[315] &= 0x7f;   /* a save of the no row days: no bit 7 (#437), so the value is the preset's */
        assert(blob[4] == 44);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM &&
               b.video.particles == 1 && b.video.reflection_distance == 2 && b.video.object_lighting == video_preset_rows[VIDEO_PRESET_DEFAULT].object_lighting && b.video.shader_water == 0);   /* OBJECT LIGHTING: no row, the preset's value (her decision 2026-11-12) */
        /* a save that differs from the old Balanced in ANY knob keeps its values: each of these three is one old value short, or another QUALITY knob moved */
        for (int k = 0; k < 8; k++) {
            menu_init(&a);
            video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
            a.video.object_distance = 2; a.video.object_shadows = VIDEO_SHADOW_FOGGY_HILL; a.video.reflection_distance = 4;
            switch (k) {
                case 0: a.video.object_distance = 3; break;                       /* 36 wu: not the old Balanced */
                case 1: a.video.object_shadows = VIDEO_SHADOW_ITALIAN; break;
                case 2: a.video.reflection_distance = 3; break;                   /* 16 wu */
                case 3: a.video.particles = 1; break;                             /* another knob (64; Balanced is 128 since 2026-11-10) */
                case 4: a.video.draw_distance = VIDEO_DRAW_INDEX(45); break;
                case 5: a.video.anti_aliasing = VIDEO_AA_OFF; break;
                case 6: a.video.object_shadows = VIDEO_SHADOW_FAIRY; break;       /* the new shadows with the old distances */
                default: a.video.object_distance = 1; a.video.reflection_distance = 2; a.video.object_shadows = VIDEO_SHADOW_WORLD_SERIES; break;
            }
            video_t want = a.video;
            settings_pack(&a, blob);
            blob[4] = 36;
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
            assert(b.video.object_distance == want.object_distance && b.video.object_shadows == want.object_shadows && b.video.reflection_distance == want.reflection_distance &&
                   b.video.particles == want.particles && b.video.draw_distance == want.draw_distance && b.video.anti_aliasing == want.anti_aliasing);
            assert(video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
        }
        /* the new Balanced saved at v36 (a hand pick of the same values) stays Balanced; the other presets are untouched at any version */
        menu_init(&a);
        settings_pack(&a, blob); blob[4] = 36;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT && b.video.object_distance == 1);
        for (int p = 0; p < VIDEO_PRESETS; p++) {
            if (p == VIDEO_PRESET_DEFAULT) continue;
            menu_init(&a);
            video_apply_preset(&a.video, p);
            settings_pack(&a, blob); blob[4] = 36;
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == p && b.video.object_distance == video_preset_rows[p].object_distance &&
                   b.video.object_shadows == video_preset_rows[p].object_shadows && b.video.reflection_distance == video_preset_rows[p].reflection_distance);
        }
        /* a 768x480 WIDE save of the old Balanced upgrades too (the preset keeps its meaning there) */
        menu_init(&a);
        video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
        a.video.res_index = VIDEO_RES_WIDE; a.video.anti_aliasing = VIDEO_AA_OFF; a.video.widescreen = VIDEO_SHAPE_1610;
        a.video.object_distance = 2; a.video.object_shadows = VIDEO_SHADOW_FOGGY_HILL; a.video.reflection_distance = 4;
        settings_pack(&a, blob); blob[4] = 36;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.res_index == VIDEO_RES_WIDE && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT && b.video.object_distance == 1);
    }
    {   /* VEHICLE PARTICLES (Halo: DCE DEPARTURE, 2026-10-25; HALOCFG byte 319 bits 3-6 = index + 1, no version step) */
        static const int pct[VIDEO_VEHICLE_PARTICLE_COUNT] = { 25, 40, 50, 60, 70, 80, 90, 100 };
        for (int i = 0; i < VIDEO_VEHICLE_PARTICLE_COUNT; i++) assert(video_vehicle_particle_pct[i] == pct[i]);
        /* the table of the presets (her ruling: Performance 50 %, Balanced 70 %, Fidelity 80 %, Xtreme 100 %) */
        assert(video_vehicle_particle_pct[video_preset_rows[VIDEO_PRESET_PERFORMANCE].vehicle_particles] == 50 && video_vehicle_particle_pct[video_preset_rows[VIDEO_PRESET_DEFAULT].vehicle_particles] == 70 &&
               video_vehicle_particle_pct[video_preset_rows[VIDEO_PRESET_FIDELITY].vehicle_particles] == 80 && video_vehicle_particle_pct[video_preset_rows[VIDEO_PRESET_XTREME].vehicle_particles] == 100);
        /* every step round trips, and the byte keeps the bits that were already there */
        for (int i = 0; i < VIDEO_VEHICLE_PARTICLE_COUNT; i++) {
            menu_init(&a);
            a.video.armour_detail = i & 1; a.video.frame_rate = VIDEO_FPS_UNCAPPED; a.video.vehicle_particles = i;
            settings_pack(&a, blob);
            assert((blob[319] >> 3 & 15) == i + 1 && (blob[319] & 1) == (i & 1) && (blob[319] >> 7) == 1 && blob[4] == 44);
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.vehicle_particles == i && b.video.armour_detail == (i & 1) && b.video.frame_rate == VIDEO_FPS_UNCAPPED);
        }
        /* a preset with its slider moved reads CUSTOM, and keeps the slider across a save */
        menu_init(&a);
        video_apply_preset(&a.video, VIDEO_PRESET_FIDELITY);
        assert(video_preset_of(&a.video) == VIDEO_PRESET_FIDELITY);
        a.video.vehicle_particles = 0;
        assert(video_preset_of(&a.video) == VIDEO_PRESET_CUSTOM);
        settings_pack(&a, blob);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.vehicle_particles == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
        /* a v38 save from before the option (the bits are zero): a save that was exactly a preset takes that preset's share, a hand-picked mix keeps OpenCE's counts (100 %) */
        for (int p = 0; p < VIDEO_PRESETS; p++) {
            menu_init(&a);
            video_apply_preset(&a.video, p);
            settings_pack(&a, blob);
            blob[319] &= (uint8_t)~(15 << 3);
            menu_init(&b);
            b.video.vehicle_particles = 0;   /* whatever the menu held: the migration decides */
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == p && b.video.vehicle_particles == video_preset_rows[p].vehicle_particles);
        }
        menu_init(&a);
        video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
        a.video.draw_distance = 3; a.video.bump_distance = 2;   /* a hand-picked mix */
        settings_pack(&a, blob);
        blob[319] &= (uint8_t)~(15 << 3);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM && b.video.vehicle_particles == VIDEO_VEH_XTREME);
        /* a bad index (the 4 bit field holds 9 to 15) falls to the same rule, never past the table */
        blob[319] |= (uint8_t)(15 << 3);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.vehicle_particles == VIDEO_VEH_XTREME);
        /* an older save (v30..v37) never reads the bits, and the wildcard is gone from the menu's state */
        menu_init(&a);
        video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
        settings_pack(&a, blob); blob[4] = 37; blob[319] |= (uint8_t)(7 << 3);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.vehicle_particles == video_preset_rows[VIDEO_PRESET_PERFORMANCE].vehicle_particles && b.video.vehicle_particles != VIDEO_VEH_ANY);
        /* the settings page's value always sanitises into the table */
        menu_init(&a);
        a.video.vehicle_particles = 99;
        menu_sanitize(&a);
        assert(a.video.vehicle_particles == VIDEO_VEHICLE_PARTICLE_COUNT - 1);
        a.video.vehicle_particles = -4;
        menu_sanitize(&a);
        assert(a.video.vehicle_particles == 0);
    }
    /* RUMBLE STRENGTH (2026-10-25, no version step): byte 321 bits 5-7 hold index + 1, the unlocks and flags keep bits 0-4. Older saves (bits clear, or a 321 byte blob) read the default 75 % (2026-10-29, was 100 %), never OFF; a stored value is kept. */
    {
        static const int percent[RUMBLE_STRENGTH_STEPS] = { 0, 25, 50, 75, 100, 125, 150 };
        menu_init(&a);
        assert(a.rumble_strength == RUMBLE_STRENGTH_DEFAULT && menu_rumble_percent(a.rumble_strength) == 75);   /* a new profile: 75 % */
        settings_pack(&a, blob);
        assert(blob[4] == 44 && blob[321] == (MENU_FLAGS_NEW | (RUMBLE_STRENGTH_DEFAULT + 1) << MENU_RUMBLE_SHIFT) && blob[320] == a.video.age);   /* no other byte moved */
        for (int i = 0; i < RUMBLE_STRENGTH_STEPS; i++) {
            menu_init(&a);
            a.rumble_strength = i; a.unlocks = (int)(MENU_UNLOCK_H2_CHIEF | MENU_FLAG_ALT_CHIEF);
            settings_pack(&a, blob);
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.rumble_strength == i && menu_rumble_percent(b.rumble_strength) == percent[i] && (b.unlocks & ~(int)MENU_FLAGS_NEW) == a.unlocks);
        }
        assert(menu_rumble_percent(-1) == 75 && menu_rumble_percent(RUMBLE_STRENGTH_STEPS) == 75);
        menu_init(&a); a.rumble_strength = 0; settings_pack(&a, blob);   /* OFF is stored (1), not the same as never set (0) */
        assert((blob[321] >> MENU_RUMBLE_SHIFT) == 1);
        blob[321] &= MENU_UNLOCK_MASK;   /* a save from before the row: the bits are clear */
        menu_init(&b); b.rumble_strength = 2;
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.rumble_strength == RUMBLE_STRENGTH_DEFAULT);
        menu_init(&b); b.rumble_strength = 2;
        assert(settings_unpack(&b, blob, SETTINGS_SIZE_V38) == 0 && b.rumble_strength == RUMBLE_STRENGTH_DEFAULT);   /* a 321 byte v38 save */
        blob[321] |= 7 << MENU_RUMBLE_SHIFT;   /* index 6 + 1 is the top; the bits cannot hold more */
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.rumble_strength == RUMBLE_STRENGTH_STEPS - 1);
        b.rumble_strength = 99; menu_sanitize(&b);
        assert(b.rumble_strength == RUMBLE_STRENGTH_DEFAULT);
        b.rumble_strength = -3; menu_sanitize(&b);
        assert(b.rumble_strength == RUMBLE_STRENGTH_DEFAULT);
        /* v38 (with byte 321) to the current version: the stored strength is kept, the old default 100 % too (it cannot be told from a chosen 100 %) */
        menu_init(&a); settings_pack(&a, blob);
        for (int v = 38, top = blob[4]; v <= top; v++) {
            menu_init(&a); a.rumble_strength = 4; settings_pack(&a, blob); blob[4] = (uint8_t)v;
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.rumble_strength == 4 && menu_rumble_percent(b.rumble_strength) == 100);
            menu_init(&a); a.rumble_strength = 1; settings_pack(&a, blob); blob[4] = (uint8_t)v;
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && menu_rumble_percent(b.rumble_strength) == 25);
            blob[321] &= MENU_UNLOCK_MASK;   /* a save written before the row: no stored value, the new default */
            menu_init(&b); b.rumble_strength = 6;
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && menu_rumble_percent(b.rumble_strength) == 75);
        }
    }
    /* The new field shares byte 323 with debug toggles; old presets migrate,
     * custom choices inherit object detail, and new explicit choices stay. */
    for (int pr = 0; pr < VIDEO_PRESETS; pr++) {
        static const int old_pct[] = { 30, 40, 75, 90 };
        menu_init(&a); video_apply_preset(&a.video, pr);
        a.video.draw_distance = VIDEO_DRAW_INDEX(old_pct[pr]);
        settings_pack(&a, blob); blob[323] &= 31;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
        assert(video_preset_of(&b.video) == pr && b.video.cutscene_detail == video_preset_rows[pr].cutscene_detail);
        for (int cd = 0; cd < VIDEO_DETAIL_LEVELS; cd++) {
            a.video.cutscene_detail = cd;
            settings_pack(&a, blob);
            assert((blob[323] >> 5) == cd + 1);
            menu_init(&b); assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
            assert(b.video.cutscene_detail == cd && b.video.draw_distance == a.video.draw_distance);
        }
        a.video.detail_distance = 0; /* custom, including the old draw percent */
        settings_pack(&a, blob); blob[323] &= 31;
        menu_init(&b); assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
        assert(b.video.cutscene_detail == video_object_tier(a.video.object_detail) && b.video.draw_distance == a.video.draw_distance);   /* the tier, not the menu value (v39) */
    }
    {   /* v39 (2026-10-28): the preset table. An exact v38 Balanced (90% draw, MEDIUM) takes DYNAMIC draw distance + DYNAMIC object detail, an exact v38 Fidelity (90%, HIGH)
         * keeps 90% and takes DYNAMIC object detail, an exact v38 Xtreme (90%, SUPER HIGH) keeps both; any other 90% and every explicit percent stays. */
        static const int v38_obj[VIDEO_PRESETS] = { VIDEO_OBJECT_PERFORMANCE, VIDEO_OBJECT_BALANCED, VIDEO_OBJECT_FIDELITY, VIDEO_OBJECT_XTREME };
        for (int p = VIDEO_PRESET_DEFAULT; p <= VIDEO_PRESET_XTREME; p++) {
            menu_init(&a);
            video_apply_preset(&a.video, p);
            a.video.draw_distance = VIDEO_DRAW_INDEX(90);
            a.video.object_detail = v38_obj[p];
            settings_pack(&a, blob); blob[4] = 38;
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == p);
            assert(b.video.draw_distance == video_preset_rows[p].draw_distance && b.video.object_detail == video_preset_rows[p].object_detail);
            settings_pack(&b, blob);   /* saved as v40 (the current version): an explicit 90% afterwards is a choice and stays */
            b.video.draw_distance = VIDEO_DRAW_INDEX(90);
            settings_pack(&b, blob);
            menu_init(&a);
            assert(blob[4] == 44 && settings_unpack(&a, blob, sizeof(blob)) == 0 && a.video.draw_distance == VIDEO_DRAW_INDEX(90));
            assert((video_preset_of(&a.video) == p) == (p == VIDEO_PRESET_XTREME));   /* Xtreme IS 90%; for Balanced and Fidelity (75 % since v43) it is a choice (CUSTOM) */
        }
        assert(video_preset_rows[VIDEO_PRESET_DEFAULT].draw_distance == VIDEO_DRAW_DYNAMIC && video_preset_rows[VIDEO_PRESET_FIDELITY].draw_distance == VIDEO_DRAW_INDEX(75) &&
               video_preset_rows[VIDEO_PRESET_XTREME].draw_distance == VIDEO_DRAW_INDEX(90) && video_preset_rows[VIDEO_PRESET_PERFORMANCE].draw_distance == VIDEO_DRAW_INDEX(30));
        assert(video_preset_rows[VIDEO_PRESET_DEFAULT].object_detail == VIDEO_OBJECT_DYNAMIC && video_preset_rows[VIDEO_PRESET_FIDELITY].object_detail == VIDEO_OBJECT_BALANCED &&
               video_preset_rows[VIDEO_PRESET_XTREME].object_detail == VIDEO_OBJECT_XTREME && video_preset_rows[VIDEO_PRESET_PERFORMANCE].object_detail == VIDEO_OBJECT_PERFORMANCE);
        menu_init(&a);   /* a hand-picked mix with 90% stays at v38 */
        video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
        a.video.draw_distance = VIDEO_DRAW_INDEX(90); a.video.detail_distance = 0;
        settings_pack(&a, blob); blob[4] = 38;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.draw_distance == VIDEO_DRAW_INDEX(90));
        menu_init(&a);   /* Performance keeps its 30%, an explicit 85% stays, DYNAMIC round trips */
        video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
        settings_pack(&a, blob); blob[4] = 38;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.draw_distance == VIDEO_DRAW_INDEX(30) && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE);
        menu_init(&a); a.video.draw_distance = VIDEO_DRAW_DYNAMIC;
        settings_pack(&a, blob);
        menu_init(&b);
        assert(blob[304] == 102 && settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.draw_distance == VIDEO_DRAW_DYNAMIC);   /* v43 */
        a.video.draw_distance = VIDEO_DRAW_DYNAMIC_STRONG; settings_pack(&a, blob);
        assert(blob[304] == 101 && settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.draw_distance == VIDEO_DRAW_DYNAMIC_STRONG);   /* the v39-42 DYNAMIC's byte */
        menu_init(&a); video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);   /* a new profile is Balanced with DYNAMIC */
        assert(a.video.draw_distance == VIDEO_DRAW_DYNAMIC);
        blob[304] = 103;   /* past the last value: clamps to the last stored value (DYNAMIC) */
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.draw_distance == VIDEO_DRAW_DYNAMIC);
    }
    {   /* v39 (user 2026-10-28): OBJECT DETAIL DYNAMIC is value 0, LOW .. SUPER HIGH moved from 0..3 to 1..4. Raw v38 bytes (old values) through the real loader. */
        assert(video_object_tier(VIDEO_OBJECT_DYNAMIC) == 1 && video_object_tier(VIDEO_OBJECT_DYNAMIC_STRONG) == 1 && video_object_tier(VIDEO_OBJECT_PERFORMANCE) == 0 && video_object_tier(VIDEO_OBJECT_BALANCED) == 1 &&
               video_object_tier(VIDEO_OBJECT_FIDELITY) == 2 && video_object_tier(VIDEO_OBJECT_XTREME) == 3 && video_object_tier(-1) == 3 && video_object_tier(9) == 3);
        assert(video_preset_rows[VIDEO_PRESET_PERFORMANCE].object_detail == VIDEO_OBJECT_PERFORMANCE && video_preset_rows[VIDEO_PRESET_DEFAULT].object_detail == VIDEO_OBJECT_DYNAMIC &&
               video_preset_rows[VIDEO_PRESET_FIDELITY].object_detail == VIDEO_OBJECT_BALANCED && video_preset_rows[VIDEO_PRESET_XTREME].object_detail == VIDEO_OBJECT_XTREME);
        static const uint8_t old_byte[VIDEO_PRESETS] = { 0, 1, 2, 3 };   /* what a v38 build stored for each preset */
        for (int p = 0; p < VIDEO_PRESETS; p++) {   /* an exact v38 preset loads as that preset: Balanced with DYNAMIC, the others their tier one value up */
            menu_init(&a);
            video_apply_preset(&a.video, p);
            if (p != VIDEO_PRESET_PERFORMANCE) a.video.draw_distance = VIDEO_DRAW_INDEX(90);   /* the v38 presets' 90% */
            settings_pack(&a, blob); blob[4] = 38; blob[305] = old_byte[p];
            menu_init(&b);
            assert((settings_unpack)(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == p && b.video.object_detail == video_preset_rows[p].object_detail);
        }
        menu_init(&a);   /* v38 Balanced but a hand-picked HIGH: keeps HIGH (old 2 -> 3), and its 90% (not a preset) */
        video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT); a.video.draw_distance = VIDEO_DRAW_INDEX(90);
        settings_pack(&a, blob); blob[4] = 38; blob[305] = 2;
        menu_init(&b);
        assert((settings_unpack)(&b, blob, sizeof(blob)) == 0 && b.video.object_detail == VIDEO_OBJECT_FIDELITY && b.video.draw_distance == VIDEO_DRAW_INDEX(90) &&
               video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
        a.video.detail_distance = 0;   /* v38 hand-picked mix with MEDIUM: stays MEDIUM (old 1 -> 2), no DYNAMIC */
        settings_pack(&a, blob); blob[4] = 38; blob[305] = 1;
        menu_init(&b);
        assert((settings_unpack)(&b, blob, sizeof(blob)) == 0 && b.video.object_detail == VIDEO_OBJECT_BALANCED && b.video.draw_distance == VIDEO_DRAW_INDEX(90));
        blob[305] = 0;   /* ... and LOW stays LOW */
        assert((settings_unpack)(&b, blob, sizeof(blob)) == 0 && b.video.object_detail == VIDEO_OBJECT_PERFORMANCE);
        blob[305] = 2; blob[323] &= 31;   /* a hand-picked HIGH without the CUTSCENE DETAIL bits: the cutscenes take its tier (2), not the menu value (3) */
        assert((settings_unpack)(&b, blob, sizeof(blob)) == 0 && b.video.object_detail == VIDEO_OBJECT_FIDELITY && b.video.cutscene_detail == 2);
        blob[305] = 3;
        assert((settings_unpack)(&b, blob, sizeof(blob)) == 0 && b.video.object_detail == VIDEO_OBJECT_XTREME && b.video.cutscene_detail == 3);
        for (int od = 0; od < VIDEO_OBJECT_DETAIL_LEVELS; od++) {   /* v39 round trip, every value as itself */
            menu_init(&a); a.video.object_detail = od;
            settings_pack(&a, blob);
            menu_init(&b);
            assert(blob[4] == 44 && blob[305] == od && settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_detail == od);
        }
        menu_init(&a);   /* a v39 Balanced with MEDIUM picked by hand is a choice: CUSTOM, stays MEDIUM */
        a.video.object_detail = VIDEO_OBJECT_BALANCED;
        settings_pack(&a, blob);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_detail == VIDEO_OBJECT_BALANCED && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
        menu_init(&a);   /* a new profile: Balanced, DYNAMIC */
        assert(a.video.object_detail == VIDEO_OBJECT_DYNAMIC && video_preset_of(&a.video) == VIDEO_PRESET_DEFAULT);
        blob[305] = 9;   /* past the last stored value: clamps to it (DYNAMIC since v43) */
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_detail == VIDEO_OBJECT_DETAIL_LEVELS - 1);
    }
    {   /* FAR PROPS (user 2026-10-29): HALOCFG v40 byte 319 bit 1 (written since v39, read since v40); every preset and a new profile ON; any v39 or older save ON, even with the bit clear there */
        menu_t a, b; uint8_t blob[SETTINGS_SIZE];
        menu_init(&a);
        assert(a.video.far_props == 1 && video_preset_of(&a.video) == VIDEO_PRESET_DEFAULT);
        settings_pack(&a, blob);
        assert((blob[319] & 2) && blob[4] == 44);
        a.video.far_props = 0; settings_pack(&a, blob);
        assert(!(blob[319] & 2) && blob[4] == 44);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.far_props == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
        for (int ver = 19; ver < 40; ver++) {
            blob[4] = (uint8_t)ver; blob[319] &= (uint8_t)~2;   /* v30-37 held AGE in bits 1-2; v39 wrote FAR PROPS when every preset was OFF (v40, once) */
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.far_props == 1);
        }
        for (int p = 0; p < VIDEO_PRESETS; p++) {   /* a preset round-trips as that preset with FAR PROPS ON */
            video_apply_preset(&a.video, p); settings_pack(&a, blob);
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.far_props == 1 && video_preset_of(&b.video) == p);
        }
    }
    {   /* HALOCFG v40 (user 2026-10-29): FAR PROPS ON once. A v39 save (written when every preset had FAR PROPS OFF) loads ON with every other option kept */
        menu_t a, b, c; uint8_t blob[SETTINGS_SIZE];
        menu_init(&a);   /* a hand-picked mix, FAR PROPS OFF */
        a.video.draw_distance = VIDEO_DRAW_INDEX(85); a.video.object_detail = VIDEO_OBJECT_FIDELITY; a.video.detail_distance = 2; a.video.object_shadows = VIDEO_SHADOW_WORLD_SERIES;
        a.video.frame_rate = VIDEO_FPS_UNCAPPED; a.video.armour_detail = 0; a.video.age = 12; a.video.campaign_fov = 75; a.video.far_props = 0;
        settings_pack(&a, blob);
        assert(blob[4] == 44 && !(blob[319] & 2));
        menu_init(&c);
        assert(settings_unpack(&c, blob, sizeof(blob)) == 0 && c.video.far_props == 0 && video_preset_of(&c.video) == VIDEO_PRESET_CUSTOM);   /* v40: the bit is read, OFF stays OFF */
        blob[4] = 39;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.far_props == 1);   /* v39: ON */
        c.video.far_props = 1;
        assert(memcmp(&b.video, &c.video, sizeof(b.video)) == 0 && memcmp(&b.controls, &c.controls, sizeof(b.controls)) == 0 && b.unlocks == c.unlocks && b.debug_info == c.debug_info);
        for (int p = 0; p < VIDEO_PRESETS; p++) {   /* a v39 preset save (FAR PROPS OFF then) stays that preset, now with ON; the same bytes at v40 are a hand-picked OFF */
            menu_init(&a);
            video_apply_preset(&a.video, p); a.video.far_props = 0;
            settings_pack(&a, blob); blob[4] = 39;
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.far_props == 1 && video_preset_of(&b.video) == p);
            blob[4] = 40;
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.far_props == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
        }
    }
    {   /* #276 FLASHLIGHT bindings: bytes 345..360 round trip; a save before them takes each scheme's reload button (KEYBOARD + MOUSE: Q), so the migrations' whole-map compares still match */
        menu_t a, b; uint8_t blob[SETTINGS_SIZE];
        menu_init(&a);
        controls_bind(&a.controls.maps[SCHEME_DUAL_STICK], ACT_FLASHLIGHT, 0, IN_PAD + PAD_DUP);
        controls_bind(&a.controls.maps[SCHEME_DUAL_STICK], ACT_FLASHLIGHT, 1, IN_KEY + 0x09);
        settings_pack(&a, blob);
        assert(blob[SETTINGS_SIZE_FLASH_KEYS + (SCHEME_DUAL_STICK * 2) * 2] == (uint8_t)(IN_PAD + PAD_DUP) && blob[SETTINGS_SIZE_FLASH_KEYS + (SCHEME_DUAL_STICK * 2) * 2 + 1] == (IN_PAD + PAD_DUP) >> 8);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && !memcmp(&b.controls.maps, &a.controls.maps, sizeof(a.controls.maps)));
        controls_bind(&a.controls.maps[SCHEME_FACE_MOVE], ACT_RELOAD, 0, IN_PAD + PAD_B);   /* an old save with a remapped reload */
        settings_pack(&a, blob);
        menu_init(&b);
        assert(settings_unpack(&b, blob, SETTINGS_SIZE_FLASH_KEYS) == 0);
        assert(b.controls.maps[SCHEME_FACE_MOVE].slot[ACT_FLASHLIGHT][0].input == IN_PAD + PAD_DRIGHT && b.controls.maps[SCHEME_CLASSIC].slot[ACT_FLASHLIGHT][0].input == IN_PAD + PAD_B);   /* #292: a light that was the reload button (#276's fill, even a remapped reload) takes the scheme's melee-hold default */
        assert(b.controls.maps[SCHEME_KEY_MOUSE].slot[ACT_FLASHLIGHT][0].input == IN_KEY + 0x14 && !b.controls.maps[SCHEME_DUAL_STICK].slot[ACT_FLASHLIGHT][1].input);
        controls_map_t d;
        controls_scheme_defaults(&d, SCHEME_CLASSIC);
        assert(!memcmp(&d, &b.controls.maps[SCHEME_CLASSIC], sizeof(d)));   /* an untouched old map reads as today's default */
    }
    {   /* #276 AUTO FLASHLIGHT removed (her order 2026-11-11): byte 325 and byte 344 bit 6 are RETIRED. Byte 325 holds the #283 generation since (below);
         * the writer clears bit 6; a 363 B save written with AUTO on (bit 6, any step) loads exactly as the same save without them */
        menu_t a, b, c; uint8_t blob[SETTINGS_SIZE], old[SETTINGS_SIZE];
        menu_init(&a);
        settings_pack(&a, blob);
        assert(SETTINGS_SIZE == 371 && blob[SETTINGS_SIZE_GRADE] == 10 && blob[SETTINGS_SIZE_GRADE + 1] == 12 && blob[325] == (SETTINGS_GEN_MARK | SETTINGS_GENERATION) && !(blob[SETTINGS_SIZE_OPTIONAL_SHAKE] & 64) && blob[4] == 44);
        memcpy(old, blob, sizeof(old)); old[SETTINGS_SIZE_OPTIONAL_SHAKE] |= 64;   /* the #276 build's AUTO bit */
        menu_init(&b); menu_init(&c);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && settings_unpack(&c, old, sizeof(old)) == 0 && !memcmp(&b.video, &c.video, sizeof(b.video)) && b.weapon_shake == c.weapon_shake);
        settings_pack(&c, old);
        assert(!memcmp(old, blob, sizeof(blob)));   /* written back clean */
    }
    {   /* VIDEO BRIGHTNESS / CONTRAST (video_grade.h): bytes 361-362 = step + 10; neutral (0) is the zeroed video_t; menu_init and a save without the bytes or past 20 read the default 50 / 60 (0 / 2); a save holding 10 / 10 keeps 50 / 50, one holding 6 / 14 keeps 30 / 70 (the old default stays as saved); a value is clamped to -10 .. 10 */
        menu_t a, b; uint8_t blob[SETTINGS_SIZE];
        menu_init(&a);
        assert(a.video.grade_brightness == VIDEO_GRADE_BRIGHTNESS_DEFAULT && a.video.grade_contrast == VIDEO_GRADE_CONTRAST_DEFAULT && VIDEO_GRADE_BRIGHTNESS_DEFAULT == 0 && VIDEO_GRADE_CONTRAST_DEFAULT == 2);
        a.video.grade_brightness = -7; a.video.grade_contrast = 10;
        settings_pack(&a, blob);
        assert(blob[SETTINGS_SIZE_GRADE] == 3 && blob[SETTINGS_SIZE_GRADE + 1] == 20);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.grade_brightness == -7 && b.video.grade_contrast == 10);
        menu_init(&b); b.video.grade_brightness = 4;
        assert(settings_unpack(&b, blob, SETTINGS_SIZE_GRADE) == 0 && b.video.grade_brightness == 0 && b.video.grade_contrast == 2);   /* the 361 B save of the build before: 50 / 60 */
        blob[SETTINGS_SIZE_GRADE] = 21; blob[SETTINGS_SIZE_GRADE + 1] = 200;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.grade_brightness == 0 && b.video.grade_contrast == 2);   /* a byte past 20: 50 / 60 */
        blob[SETTINGS_SIZE_GRADE] = 10; blob[SETTINGS_SIZE_GRADE + 1] = 10;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.grade_brightness == 0 && b.video.grade_contrast == 0);   /* a save holding 50 / 50 keeps it */
        blob[SETTINGS_SIZE_GRADE] = 6; blob[SETTINGS_SIZE_GRADE + 1] = 14;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.grade_brightness == -4 && b.video.grade_contrast == 4);   /* a save made at the old 30 / 70 default keeps 30 / 70 */
        menu_init(&a); a.video.grade_brightness = 99; a.video.grade_contrast = -99; menu_sanitize(&a);
        assert(a.video.grade_brightness == 10 && a.video.grade_contrast == -10);
        settings_pack(&a, blob);
        assert(blob[SETTINGS_SIZE_GRADE] == 20 && blob[SETTINGS_SIZE_GRADE + 1] == 0);
        menu_init(&a); a.video.grade_brightness = 5; a.video.grade_contrast = -3;
        { menu_t quality = a; video_apply_preset(&quality.video, VIDEO_PRESET_XTREME); assert(quality.video.grade_brightness == 5 && quality.video.grade_contrast == -3); }   /* no preset sets it */
    }
    {   /* #283 (her order 2026-11-11): the settings GENERATION in byte 325 (SETTINGS_GEN_MARK | generation). settings_apply_saved (settings_load) applies a save of
         * SETTINGS_MIN_GENERATION or later as settings_unpack; an older one (every save before #283: byte 325 was a step index or 2, never bit 7; a short save has no byte 325)
         * keeps only the MASTER CHIEF unlock, the RECORDINGS seen and the MULTIPLAYER name and armour; every setting and every first-start answer is menu_init's again. */
        menu_t a, b, c, d; uint8_t blob[SETTINGS_SIZE], old[SETTINGS_SIZE];
        menu_init(&a);
        a.music_volume = 3; a.controls.invert_y = 1; a.video.crt_filter = VIDEO_CRT_GRAMPA; a.theme_asked = 1; a.experience_asked = 1; a.filter_asked = 1; a.weapon_shake = 0;
        video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);   /* BALANCED (the old XTREME stored OBJECT DETAIL SUPER HIGH, which settings_apply_saved retires since 2026-11-15) */
        a.unlocks |= (int)(MENU_UNLOCK_H2_CHIEF | MENU_FLAG_SCHEME_ASKED | MENU_FLAG_ALT_CHIEF);
        a.played = 5; memcpy(a.mp_name, "JV", 2); a.mp_armour = 7;
        settings_pack(&a, blob);
        assert(blob[SETTINGS_GEN_BYTE] == (SETTINGS_GEN_MARK | SETTINGS_GENERATION) && settings_generation(blob, sizeof(blob)) == SETTINGS_GENERATION);
        menu_init(&b); menu_init(&c);
        assert(settings_apply_saved(&b, blob, sizeof(blob)) == 0 && settings_unpack(&c, blob, sizeof(blob)) == 0);
        c.video.object_detail = video_object_sanitize(c.video.object_detail);   /* settings_apply_saved retires the removed OBJECT DETAIL values (her rule 2026-11-15); settings_unpack keeps them for its migrations */
        assert(!memcmp(&b, &c, sizeof(b)));   /* this generation: the whole save */
        assert(b.music_volume == 3 && b.controls.invert_y == 1 && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT && b.theme_asked && b.filter_asked);
        for (int od = 0; od < VIDEO_OBJECT_DETAIL_LEVELS; od++) {   /* her rule 2026-11-15: a save of this generation holding a retired OBJECT DETAIL value reads DYNAMIC, LOW stays; settings_unpack keeps the value for its own migrations */
            menu_t e, f; uint8_t tmp[SETTINGS_SIZE];
            menu_init(&e); menu_init(&f); menu_init(&b);
            e.video.object_detail = od; settings_pack(&e, tmp);
            assert(settings_unpack(&f, tmp, sizeof(tmp)) == 0 && f.video.object_detail == od);
            assert(settings_apply_saved(&b, tmp, sizeof(tmp)) == 0 && b.video.object_detail == (od == VIDEO_OBJECT_PERFORMANCE ? VIDEO_OBJECT_PERFORMANCE : VIDEO_OBJECT_DYNAMIC));
        }
        menu_init(&b); assert(settings_apply_saved(&b, blob, sizeof(blob)) == 0);   /* b is the BALANCED save again for the lines below */
        memcpy(old, blob, sizeof(old));
        for (int v = 0; v < 2; v++) {   /* the save before #283: byte 325 = 2 (the #276 builds) or a FLASHLIGHT SENSITIVITY index (4 = 150 %) */
            old[SETTINGS_GEN_BYTE] = v ? 4 : 2;
            assert(settings_generation(old, sizeof(old)) == 0);
            menu_init(&b); menu_init(&d);
            assert(settings_apply_saved(&b, old, sizeof(old)) == 1 && b.dirty == 1);
            assert(b.unlocks == (d.unlocks | (int)MENU_UNLOCK_H2_CHIEF) && b.played == 5 && !memcmp(b.mp_name, a.mp_name, sizeof(b.mp_name)) && b.mp_armour == 7);   /* kept */
            b.dirty = d.dirty; b.unlocks = d.unlocks; b.played = d.played; memcpy(b.mp_name, d.mp_name, sizeof(b.mp_name)); b.mp_armour = d.mp_armour;
            assert(!memcmp(&b, &d, sizeof(b)));   /* everything else: the defaults (Balanced, music 8, no question answered) */
        }
        memcpy(old, blob, sizeof(old));
        {   /* 2026-11-15 (generation 2): a save of generation 1 (b6 .. b14) is ignored too: settings, lighting and controls are the defaults, the four non-settings kept, never a crash, the new generation written at the next save */
            _Static_assert(SETTINGS_GENERATION == 4 && SETTINGS_MIN_GENERATION == 4, "the fourth generation (her order 2026-11-30, the shadow row, no migration): every older save is dropped");
            menu_t g1, d1; uint8_t one[SETTINGS_SIZE];
            memcpy(one, blob, sizeof(one)); one[SETTINGS_GEN_BYTE] = (uint8_t)(SETTINGS_GEN_MARK | 1u);
            assert(settings_generation(one, sizeof(one)) == 1);
            menu_init(&g1); menu_init(&d1);
            assert(settings_apply_saved(&g1, one, sizeof(one)) == 1 && g1.dirty == 1);
            assert(g1.played == 5 && g1.mp_armour == 7 && !memcmp(g1.mp_name, a.mp_name, sizeof(g1.mp_name)));
            g1.dirty = d1.dirty; g1.unlocks = d1.unlocks | (g1.unlocks & (int)MENU_UNLOCK_H2_CHIEF); g1.played = d1.played; memcpy(g1.mp_name, d1.mp_name, sizeof(g1.mp_name)); g1.mp_armour = d1.mp_armour;
            d1.unlocks |= (int)MENU_UNLOCK_H2_CHIEF * ((g1.unlocks & (int)MENU_UNLOCK_H2_CHIEF) != 0);
            assert(!memcmp(&g1, &d1, sizeof(g1)));   /* video, lighting, controls, audio, first-start answers: menu_init */
            for (int k = 0; k < 64; k++) {   /* garbage after a valid header: refused or defaults, never a value in the video, lighting or controls bytes */
                memcpy(one, blob, sizeof(one)); one[SETTINGS_GEN_BYTE] = (uint8_t)(SETTINGS_GEN_MARK | 1u);
                for (int j = 8; j < (int)sizeof(one); j++) if (j != SETTINGS_GEN_BYTE) one[j] = (uint8_t)(j * 37 + k * 11);
                menu_init(&g1); menu_init(&d1);
                const int r = settings_apply_saved(&g1, one, sizeof(one));
                assert(r == 1 || r == -1);
                g1.dirty = d1.dirty; g1.unlocks = d1.unlocks; g1.played = d1.played; memcpy(g1.mp_name, d1.mp_name, sizeof(g1.mp_name)); g1.mp_armour = d1.mp_armour;
                assert(!memcmp(&g1.video, &d1.video, sizeof(g1.video)) && !memcmp(&g1.controls, &d1.controls, sizeof(g1.controls)));
            }
        }
        {   /* 2026-11-30 (generation 4, the shadow row, no migration): a save of generation 3 (v44, b15 .. b26) is ignored: the shadow row and every other setting are the defaults (Balanced = ROCKFORT LOW since 2026-12-02, SH4DOW MAP then), the four non-settings kept */
            menu_t g3, d3; uint8_t three[SETTINGS_SIZE];
            memcpy(three, blob, sizeof(three)); three[SETTINGS_GEN_BYTE] = (uint8_t)(SETTINGS_GEN_MARK | 3u);
            assert(settings_generation(three, sizeof(three)) == 3);
            menu_init(&g3); menu_init(&d3);
            g3.video.object_shadows = VIDEO_SHADOW_FOGGY_HILL;   /* the old Balanced pick must not survive */
            assert(settings_apply_saved(&g3, three, sizeof(three)) == 1 && g3.dirty == 1 && d3.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL);
            assert(g3.played == 5 && g3.mp_armour == 7 && !memcmp(g3.mp_name, a.mp_name, sizeof(g3.mp_name)));
            assert(!memcmp(&g3.controls, &d3.controls, sizeof(g3.controls)));
            three[SETTINGS_GEN_BYTE] = (uint8_t)(SETTINGS_GEN_MARK | SETTINGS_GENERATION);
            menu_init(&g3);
            assert(settings_apply_saved(&g3, three, sizeof(three)) == 0);   /* this build's own generation loads as usual */
        }
        menu_init(&b);
        assert(settings_generation(old, SETTINGS_GEN_BYTE) == 0 && settings_apply_saved(&b, old, SETTINGS_SIZE_V39) == 1 && b.music_volume == d.music_volume);   /* a short save: generation 0 */
        menu_init(&b); b.music_volume = 9; old[0] = 'X';
        assert(settings_apply_saved(&b, old, sizeof(old)) == -1 && b.music_volume == 9);   /* not a HALOCFG blob: untouched */
        assert(SETTINGS_MIN_GENERATION <= SETTINGS_GENERATION && SETTINGS_GEN_BYTE == SETTINGS_SIZE_V40 - 1);
    }
    {   /* FILTER (#155): HALOCFG byte 343, optional, no version step; default OFF; each value round-trips; a save of 343 bytes, or a byte past the last value, reads OFF; no preset involvement */
        menu_t a, b; uint8_t blob[SETTINGS_SIZE];
        menu_init(&a);
        assert(VIDEO_CRT_COUNT == 4 && VIDEO_CRT_GRAMPA == 3 && a.video.crt_filter == VIDEO_CRT_OFF);   /* #199: GRAMPA'S TV appended: an old save's 0-2 keep their meaning */
        settings_pack(&a, blob);
        assert(blob[343] == VIDEO_CRT_OFF && blob[4] == 44);
        for (int i = 0; i < VIDEO_CRT_COUNT; i++) {
            a.video.crt_filter = i; settings_pack(&a, blob);
            assert(blob[343] == i);
            menu_init(&b); b.video.crt_filter = 9;
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.crt_filter == i);
        }
        menu_init(&b); b.video.crt_filter = 2;
        assert(settings_unpack(&b, blob, 343) == 0 && b.video.crt_filter == VIDEO_CRT_OFF);   /* a 343 byte save: OFF */
        menu_init(&b); assert(settings_unpack(&b, blob, 344) == 0 && b.video.crt_filter == VIDEO_CRT_GRAMPA && b.weapon_shake == 1);   /* a 344 byte save (before #173): FILTER kept (the loop packed the last value) */
        blob[343] = 7; menu_init(&b); b.video.crt_filter = 2;
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.crt_filter == VIDEO_CRT_OFF);   /* a byte past the last value: OFF */
        a.video.crt_filter = VIDEO_CRT_TV; settings_pack(&a, blob); menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == video_preset_of(&a.video));   /* no preset involvement */
    }
    {   /* #212: byte 344 bit 1 the TV FILTER answer, beside WEAPON SHAKE's bit 0; a save without it (344 bytes or bit clear) reads not asked */
        uint8_t blob[SETTINGS_SIZE];
        menu_t a, b;
        menu_init(&a); a.filter_asked = 1; a.weapon_shake = 0;
        settings_pack(&a, blob);
        assert(blob[SETTINGS_SIZE_OPTIONAL_SHAKE] == 3);   /* EYE ADAPT left the menu (her order 2026-11-20): bits 2-3 are not written */
        menu_init(&b); assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.filter_asked && !b.weapon_shake);
        menu_init(&b); b.filter_asked = 1; assert(settings_unpack(&b, blob, SETTINGS_SIZE_OPTIONAL_SHAKE) == 0 && !b.filter_asked && b.weapon_shake);
        a.filter_asked = 0; a.weapon_shake = 1; settings_pack(&a, blob);
        assert(blob[SETTINGS_SIZE_OPTIONAL_SHAKE] == 0);
        a.heartbeat = 0; settings_pack(&a, blob);   /* F-RUMBLE-HEARTBEAT: bit 7 = OFF, nothing else moves; a save without the byte reads ON */
        assert(blob[SETTINGS_SIZE_OPTIONAL_SHAKE] == 0x80);
        menu_init(&b); assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && !b.heartbeat && b.weapon_shake && !b.filter_asked);
        menu_init(&b); b.heartbeat = 0; assert(settings_unpack(&b, blob, SETTINGS_SIZE_OPTIONAL_SHAKE) == 0 && b.heartbeat);
        a.heartbeat = 1; settings_pack(&a, blob);
        assert(blob[SETTINGS_SIZE_OPTIONAL_SHAKE] == 0);
        /* #218 EYE ADAPT left the menu (her order 2026-11-20): nothing stored, an old save's bits 2-3 are ignored, the value stays OFF */
        a.video.eye_adapt = 1; settings_pack(&a, blob); assert((blob[SETTINGS_SIZE_OPTIONAL_SHAKE] & 12) == 0);
        menu_init(&b); assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.eye_adapt == 0);
        blob[SETTINGS_SIZE_OPTIONAL_SHAKE] |= 12u;   /* an old save's bits 2-3 set: ignored */
        menu_init(&b); assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.eye_adapt == 0 && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT);
        menu_init(&b); assert(settings_unpack(&b, blob, SETTINGS_SIZE_OPTIONAL_SHAKE) == 0 && b.video.eye_adapt == 0);
        video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE); settings_pack(&a, blob); blob[SETTINGS_SIZE_OPTIONAL_SHAKE] &= (uint8_t)~12u;
        menu_init(&b); assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.eye_adapt == 0 && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE);
        video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
        menu_init(&b); assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && !b.filter_asked && b.weapon_shake);
    }
    {   /* HALOCFG v43 (her picks 2026-11-02): a v42 save that is exactly a v42 preset (WATER RIPPLES not compared) takes the v43 preset, its WATER RIPPLES and, with the preset's lens,
         * its FOV; any other mix keeps every value (the old DYNAMIC values read STRONG); EXPERIENCE: byte 327 bit 2, a v42 save counts as answered, a new profile asks */
        menu_t a, b; uint8_t blob[SETTINGS_SIZE];
        static const struct { int draw, object, flash, detail, bump, wall, refl, objdist, fov; } v42[VIDEO_PRESETS] = {
            { VIDEO_DRAW_INDEX(30), VIDEO_OBJECT_PERFORMANCE, 0, 1, 0, VIDEO_REFL_OFF, 0, 1, 60 },
            { VIDEO_DRAW_DYNAMIC_STRONG, VIDEO_OBJECT_DYNAMIC_STRONG, 1, 5, 1, VIDEO_WALL_GLASS, 2, 1, 60 },
            { VIDEO_DRAW_INDEX(90), VIDEO_OBJECT_DYNAMIC_STRONG, 1, 5, 4, VIDEO_REFL_FULL, 3, 4, 70 },
            { VIDEO_DRAW_INDEX(90), VIDEO_OBJECT_XTREME, 1, 6, 6, VIDEO_REFL_FULL, 4, VIDEO_OBJECT_DISTANCE_FAR, 70 } };
        for (int p = 0; p < VIDEO_PRESETS; p++)
            for (int water = 0; water <= VIDEO_WATER_RIPPLE_STEPS; water += 2) {
                menu_init(&a);
                video_apply_preset(&a.video, p);
                a.video.draw_distance = v42[p].draw; a.video.object_detail = v42[p].object; a.video.flash_objects = v42[p].flash; a.video.detail_distance = v42[p].detail;
                a.video.bump_distance = v42[p].bump; a.video.reflection_environment = v42[p].wall; a.video.reflection_distance = v42[p].refl; a.video.object_distance = v42[p].objdist;
                a.video.campaign_fov = v42[p].fov; a.video.shader_water = water; a.video.age = 30;
                settings_pack(&a, blob); blob[4] = 42; blob[327] &= 3;
                menu_init(&b);
                assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == p && b.experience_asked && b.video.age == 30);   /* a saved AGE is read as saved: a v42 save at 30 stays 30, not the new default 35 (F-AGE-DEFAULT) */
                assert(b.video.shader_water == video_preset_rows[p].shader_water && b.video.campaign_fov == video_preset_fov(p));
                a.video.particles = (a.video.particles + 1) % VIDEO_PARTICLE_COUNT;   /* a hand-picked mix: every value kept */
                settings_pack(&a, blob); blob[4] = 42;
                menu_init(&b);
                assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM && b.video.draw_distance == v42[p].draw &&
                       b.video.object_detail == v42[p].object && b.video.flash_objects == v42[p].flash && b.video.detail_distance == v42[p].detail && b.video.shader_water == water &&
                       b.video.campaign_fov == v42[p].fov);
            }
        assert(video_preset_rows[VIDEO_PRESET_PERFORMANCE].flash_objects == 1 && video_preset_rows[VIDEO_PRESET_PERFORMANCE].shader_water == 0 && video_preset_rows[VIDEO_PRESET_DEFAULT].shader_water == VIDEO_WATER_BALANCED &&
               video_preset_rows[VIDEO_PRESET_FIDELITY].shader_water == VIDEO_WATER_RIPPLE_STEPS && video_preset_rows[VIDEO_PRESET_XTREME].shader_water == VIDEO_WATER_RIPPLE_STEPS);
        menu_init(&a);   /* the v42 Fidelity with a lens of its own: Fidelity's values, the lens kept (so CUSTOM by the lens alone) */
        video_apply_preset(&a.video, VIDEO_PRESET_FIDELITY);
        a.video.draw_distance = v42[2].draw; a.video.object_detail = v42[2].object; a.video.detail_distance = v42[2].detail; a.video.bump_distance = v42[2].bump;
        a.video.reflection_environment = v42[2].wall; a.video.reflection_distance = v42[2].refl; a.video.object_distance = v42[2].objdist; a.video.campaign_fov = 80;
        settings_pack(&a, blob); blob[4] = 42;
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.campaign_fov == 80 && video_preset_match(&b.video, 0) == VIDEO_PRESET_CUSTOM &&
               b.video.draw_distance == VIDEO_DRAW_INDEX(75) && b.video.object_detail == VIDEO_OBJECT_BALANCED && b.video.shader_water == VIDEO_WATER_RIPPLE_STEPS);
        /* EXPERIENCE */
        menu_init(&a);
        assert(!a.experience_asked);
        settings_pack(&a, blob);
        assert(!(blob[327] & 4) && settings_unpack(&b, blob, sizeof(blob)) == 0 && !b.experience_asked);
        a.experience_asked = 1; a.theme = 1; a.theme_asked = 1; settings_pack(&a, blob);
        assert(blob[327] == 7 && settings_unpack(&b, blob, sizeof(blob)) == 0 && b.experience_asked && b.theme == 1 && b.theme_asked);
        blob[327] = 0; blob[4] = 42;
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.experience_asked && !b.theme_asked);   /* v42: the theme by its bits, the experience answered */
        /* TEXTURE FILTER (her pick 2026-11-27): FAKE AF in every preset, byte 370 (bit 7 written, bits 0-1 the value), no version step; the old byte 327 bit 3 (MIP BIAS 1.00) is read once */
        for (int p = 0; p < VIDEO_PRESETS; p++) assert(video_preset_rows[p].texture_filter == VIDEO_TF_FAKE_AF);
        menu_init(&a);
        assert(a.video.texture_filter == VIDEO_TF_FAKE_AF);
        settings_pack(&a, blob);
        assert(blob[SETTINGS_SIZE_TEXFILTER] == (128 | VIDEO_TF_FAKE_AF) && !(blob[327] & 8));
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.texture_filter == VIDEO_TF_FAKE_AF && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT);
        a.video.texture_filter = VIDEO_TF_BILINEAR; settings_pack(&a, blob);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.texture_filter == VIDEO_TF_BILINEAR && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);   /* BILINEAR is a mix */
        a.video.texture_filter = VIDEO_TF_OFF; settings_pack(&a, blob);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.texture_filter == VIDEO_TF_OFF && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
        blob[SETTINGS_SIZE_TEXFILTER] = 128 | 3;   /* VIDEO_TF_PLAIN is never saved: it reads FAKE AF */
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.texture_filter == VIDEO_TF_FAKE_AF);
        blob[SETTINGS_SIZE_TEXFILTER] = 0; blob[327] |= 8;   /* an older save, MIP BIAS 1.00 was set: BILINEAR */
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.texture_filter == VIDEO_TF_BILINEAR);
        blob[327] &= (uint8_t)~8;   /* an older save, 0.75: FAKE AF */
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.texture_filter == VIDEO_TF_FAKE_AF);
        assert(settings_unpack(&b, blob, SETTINGS_SIZE_TEXFILTER) == 0 && b.video.texture_filter == VIDEO_TF_FAKE_AF);   /* a 370-byte save (no byte 370) too */
        /* UI-13 PC CROSSPLAY: byte 327 bits 4 (FIND MATCH) and 5 (LOCAL (LAN) PC), bit 6 LOCAL (LAN) XBOX (11-05); this campaign build keeps them through a save (the MP ELF sets them), no version step */
        menu_init(&a);
        assert(a.mp_crossplay == 0 && MENU_XPLAY_FIND == 0x10u && MENU_XPLAY_LAN == 0x20u && MENU_XPLAY_LAN_XBOX == 0x40u);
        for (unsigned x = 0; x < 8; x++) {
            a.mp_crossplay = (uint8_t)(x << 4); a.theme = (int)(x & 1); settings_pack(&a, blob);
            assert((blob[327] & 0x70u) == x << 4 && settings_unpack(&b, blob, sizeof(blob)) == 0 && b.mp_crossplay == a.mp_crossplay && b.theme == a.theme);
        }
        a.mp_crossplay = 0xff; settings_pack(&a, blob);
        assert((blob[327] & 0x80u) == 0 && settings_unpack(&b, blob, sizeof(blob)) == 0 && b.mp_crossplay == MENU_XPLAY_SAVED);   /* bit 7 stays free */
        a.video.skull_party = 1; settings_pack(&a, blob);   /* GRUNT BIRTHDAY PARTY bit 7 is RETIRED (#33): never written, an old save's 1 is ignored */
        assert((blob[327] & 0x80u) == 0);
        blob[327] |= 0x80u;
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.skull_party == 0);
        a.video.skull_party = 0; a.mp_crossplay = 0xff; settings_pack(&a, blob);
        blob[327] = (uint8_t)((blob[327] & 0x0fu) | MENU_XPLAY_LAN);   /* a save from before bit 6: LAN ON reads PC */
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.mp_crossplay == MENU_XPLAY_LAN);
        blob[4] = 41;
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.mp_crossplay == 0);   /* a v41 test save has GRASS there: OFF */
        assert(offsetof(menu_t, mp_name) - offsetof(menu_t, load_error) == 150);   /* load_error 147 + extras_row + mp_crossplay + load_error_back: menu_t keeps its size */
    }
    {   /* #333 (her b6 orders 2026-11-13): today's presets; a save keeps what it stored */
        video_presets_active = VIDEO_PRESETS_ACTIVE;
        video_presets_saved(0);
        menu_t a, b; uint8_t blob[SETTINGS_SIZE];
        menu_init(&a);
        assert(video_preset_of(&a.video) == VIDEO_PRESET_DEFAULT);
#if PVR_FX_SUBSET
        assert(a.video.fx_vig == 1 && a.video.fx_grain == 1 && a.video.fx_bloom_on == 0 && a.video.fx_rays_on == 0);   /* a new profile: VIGNETTE and GRAIN ON (GRAIN: her order 2026-11-15), BLOOM / GODRAYS OFF */
#endif
        video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
        assert(a.video.draw_distance == VIDEO_DRAW_DYNAMIC_STRONG && a.video.object_detail == VIDEO_OBJECT_DYNAMIC && video_detail_distance[a.video.detail_distance] == 9.0f);   /* OBJECT DETAIL DYNAMIC in every preset (her rule 2026-11-15) */
        settings_pack(&a, blob); menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE && b.video.object_lighting == VIDEO_LIGHTING_LIGHTMAP);   /* the new Performance round trips */
        assert(video_preset_rows == video_presets);   /* unpack puts today's rows back */
        video_presets_saved(1); video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE); video_presets_saved(0);   /* a save made before #333 as Performance */
        settings_pack(&a, blob); menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM && video_draw_scale[b.video.draw_distance] == 0.3f &&
               b.video.object_detail == VIDEO_OBJECT_PERFORMANCE && b.video.detail_distance == 1 && b.video.object_lighting == VIDEO_LIGHTING_LIGHTMAP);   /* kept as stored (SIMPLE lights too): reads CUSTOM */
        video_presets_saved(1); video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT); video_presets_saved(0);   /* an old Balanced: BLOOM / GODRAYS ON kept */
        settings_pack(&a, blob); menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
#if PVR_FX_SUBSET
        assert(b.video.fx_bloom_on == 1 && b.video.fx_rays_on == 1 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
#endif
    }
    {   /* 2026-12-02 (her order, F-SHADOW-MAP-REMOVE): SHADOW MAP removed: Balanced ROCKFORT LOW, Fidelity and Xtreme ROCKFORT HIGH, Performance FAIRY (2026-11-30 .. 12-01 they stored SH4DOW MAP) */
        menu_t a, b; uint8_t blob[SETTINGS_SIZE];
        menu_init(&a);
        video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
        settings_pack(&a, blob);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == video_preset_rows[VIDEO_PRESET_PERFORMANCE].object_shadows);
        assert(video_preset_rows[VIDEO_PRESET_FIDELITY].object_shadows == VIDEO_SHADOW_FOGGY_HILL_HIGH && video_preset_rows[VIDEO_PRESET_XTREME].object_shadows == VIDEO_SHADOW_FOGGY_HILL_HIGH && video_preset_rows[VIDEO_PRESET_DEFAULT].object_shadows == VIDEO_SHADOW_FOGGY_HILL);
        /* a save of this generation that holds SHADOW MAP LOW (13) or HIGH (16): a preset but for the shadow takes the preset's ROCKFORT (Fidelity does not read CUSTOM), any other save ROCKFORT LOW */
        static const int presets[3] = { VIDEO_PRESET_PERFORMANCE, VIDEO_PRESET_DEFAULT, VIDEO_PRESET_FIDELITY };
        for (int k = 0; k < 3; k++)
            for (int v = 0; v < 2; v++) {
                menu_init(&a);
                video_apply_preset(&a.video, presets[k]);
                a.video.object_shadows = v ? VIDEO_SHADOW_HIGH : VIDEO_SHADOW_MAP;
                settings_pack(&a, blob);
                menu_init(&b);
                assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.object_shadows == video_preset_rows[presets[k]].object_shadows && video_preset_of(&b.video) == presets[k]);
            }
        menu_init(&a);
        video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
        a.video.object_shadows = VIDEO_SHADOW_HIGH; a.video.particles = 0;   /* a hand-picked mix */
        settings_pack(&a, blob);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.particles == 0);
        menu_sanitize(&b);
        assert(b.video.object_shadows == VIDEO_SHADOW_FOGGY_HILL);   /* video_shadow_kept: ROCKFORT LOW */
    }
    {   /* SETTINGS DIET (her order 2026-11-15): Balanced PARTICLES 96, REFLECTION DISTANCE 22 m (7.2 wu), VEHICLE PARTICLES 50 %; a save of the Balanced before it (70 %) reads
         * Balanced (50 %), a 70 % mix keeps 70 %; Performance unchanged */
        video_presets_active = VIDEO_PRESETS_ACTIVE;
        video_presets_saved(0);
        menu_t a, b; uint8_t blob[SETTINGS_SIZE];
        menu_init(&a);
        assert(a.video.vehicle_particles == VIDEO_VEH_BALANCED && video_vehicle_particle_pct[VIDEO_VEH_BALANCED] == 50 && a.video.particles == VIDEO_PARTICLE_BALANCED &&
               video_particle_cap[VIDEO_PARTICLE_BALANCED] == 96 && a.video.reflection_distance == VIDEO_REFLECTION_BALANCED && video_reflection_distance[VIDEO_REFLECTION_BALANCED] == 7.2f);
        a.video.vehicle_particles = VIDEO_VEH_DEFAULT;
        assert(video_preset_of(&a.video) == VIDEO_PRESET_CUSTOM && video_vehicle_particle_pct[VIDEO_VEH_DEFAULT] == 70);
        settings_pack(&a, blob); menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.vehicle_particles == VIDEO_VEH_BALANCED && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT);
        a.video.particles = 1;   /* a mix: 64 particles and 70 % */
        settings_pack(&a, blob); menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.vehicle_particles == VIDEO_VEH_DEFAULT && b.video.particles == 1 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM);
        video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
        assert(a.video.vehicle_particles == VIDEO_VEH_PERFORMANCE && a.video.particles == 0 && video_particle_cap[0] == 32 && a.video.reflection_distance == 0 && video_reflection_distance[0] == 6.0f);
        video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
        assert(video_detail_distance[a.video.detail_distance] == 16.0f && a.video.anti_aliasing == VIDEO_AA_2X);   /* DETAIL DISTANCE 49 m and 2X stay (her word) */
    }
    {   /* her spec 2026-11-12 (#307; three presets from 2026-11-20): QUALITY presets, the SHINE rows locked, FLASHLIGHT ON OBJECTS always on, the SH4DER subset's On / Off byte */
        video_presets_active = VIDEO_PRESETS_ACTIVE;
        menu_t a, b; uint8_t blob[SETTINGS_SIZE];
        assert(VIDEO_PRESETS_ACTIVE == 3 && SETTINGS_SIZE == 371 && SETTINGS_SIZE_FX == 363);   /* her spec 2026-11-20: FIDELITY back */
        /* an old XTREME save reads BALANCED, the highest remaining preset below XTREME (her spec 2026-11-20: FIDELITY stays a preset; no version step) */
        for (int old = VIDEO_PRESET_XTREME; old <= VIDEO_PRESET_XTREME; old++) {
            menu_init(&a);
            video_presets_active = VIDEO_PRESETS; video_apply_preset(&a.video, old); video_presets_active = VIDEO_PRESETS_ACTIVE;
            settings_pack(&a, blob);
            menu_init(&b);
            assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_DEFAULT);
        }
        menu_init(&a); video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE); settings_pack(&a, blob);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE);   /* Performance stays */
        /* the SHINE values: Performance keeps OFF / OFF / the base visor, every other video_t reads LOW (glass only) / CHROME, YOURS / FINER, even a save that holds Xtreme's MAX */
        assert(b.video.reflection_environment == VIDEO_REFL_OFF && b.video.reflection_vehicles == VIDEO_REFL_OFF && b.video.reflection_armour == VIDEO_REFL_BASIC);
        menu_init(&a);
        a.video.reflection_environment = VIDEO_REFL_FULL; a.video.reflection_vehicles = VIDEO_REFL_FULL; a.video.reflection_armour = VIDEO_REFL_FULL;
        settings_pack(&a, blob);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.reflection_environment == VIDEO_WALL_GLASS && b.video.reflection_vehicles == VIDEO_REFL_BASIC && b.video.reflection_armour == VIDEO_REFL_MEDIUM);
        assert(1);   /* the bytes keep being written (values as held) */
        menu_init(&a); video_apply_preset(&a.video, VIDEO_PRESET_DEFAULT);
        assert(a.video.reflection_environment == VIDEO_SHINE_LOCK_WALL && a.video.reflection_vehicles == VIDEO_SHINE_LOCK_VEHICLE && a.video.reflection_armour == VIDEO_SHINE_LOCK_ARMOUR);
        /* FLASHLIGHT ON OBJECTS: ON everywhere, whatever the save holds */
        menu_init(&a); a.video.flash_objects = 0; menu_sanitize(&a);
        assert(a.video.flash_objects == 1);
        for (int p = 0; p < VIDEO_PRESETS_ACTIVE; p++) assert(video_presets[p].flash_objects == 1);
#if PVR_FX_SUBSET
        /* byte 363: BLOOM / GODRAYS / VIGNETTE / GRAIN, bit 7 = written; a save without it: BLOOM / GODRAYS by preset (OFF Performance), VIGNETTE and GRAIN OFF */
        menu_init(&a);
        assert(a.video.fx_bloom_on == 1 && a.video.fx_rays_on == 1 && a.video.fx_vig == 0 && a.video.fx_grain == 0);   /* VIGNETTE and GRAIN OFF by default (her change 2026-11-12: with both off the grain tile and the vignette mesh are not initialised) */
        assert(a.video.fx_eye == SH4DER_FX_EYE_DEFAULT && a.video.fx_bloom == SH4DER_FX_BLOOM_DEFAULT && a.video.fx_rays == SH4DER_FX_RAYS_DEFAULT && a.video.fx_shafts == SH4DER_FX_SHAFTS_DEFAULT && a.video.fx_box == SH4DER_FX_BOX_DEFAULT && a.video.fx_edge == 0 && a.video.fx_read == SH4DER_FX_READ_DEFAULT);
        a.video.fx_bloom_on = 0; a.video.fx_grain = 1;
        settings_pack(&a, blob);
        assert(blob[SETTINGS_SIZE_FX] == (128 | 2 | 8));
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.fx_bloom_on == 0 && b.video.fx_rays_on == 1 && b.video.fx_vig == 0 && b.video.fx_grain == 1);
        blob[SETTINGS_SIZE_FX] = 0;   /* no bit 7: the defaults */
        menu_init(&b); b.video.fx_vig = 1;
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.fx_vig == 0 && b.video.fx_grain == 0 && b.video.fx_bloom_on == 1 && b.video.fx_rays_on == 1);
        menu_init(&a); video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE); settings_pack(&a, blob); blob[SETTINGS_SIZE_FX] = 0;
        menu_init(&b);
        assert(settings_unpack(&b, blob, SETTINGS_SIZE_FX) == 0 && b.video.fx_bloom_on == 0 && b.video.fx_rays_on == 0 && b.video.eye_adapt == 0);   /* a 363 B save, Performance: OFF */
        menu_dev_image = 0; menu_init(&a); a.video.fx_eye = 3; a.video.fx_box = 1; menu_sanitize(&a);
        assert(a.video.fx_eye == SH4DER_FX_EYE_DEFAULT && a.video.fx_box == SH4DER_FX_BOX_DEFAULT); menu_dev_image = 1;   /* a release image: her values, not a debug leftover */
#endif
    }
    {   /* F-LANG-TABLE (her order 2026-11-13): byte 364 the LANGUAGE, optional; a shorter save or a value past LANG_COUNT reads English; no RESTORE DEFAULTS resets it */
        menu_t a, b; uint8_t blob[SETTINGS_SIZE];
        assert(SETTINGS_SIZE == 371 && SETTINGS_SIZE_LANG == 364 && LANG_EN == 0);
        menu_init(&a);
        assert(a.language == LANG_EN);
        settings_pack(&a, blob);
        assert(blob[SETTINGS_SIZE_LANG] == LANG_EN);
        menu_init(&b); b.language = 0x55;
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.language == LANG_EN);
        blob[SETTINGS_SIZE_LANG] = (uint8_t)LANG_COUNT;   /* a newer build's language this one has no table for: English */
        assert(!lang_included(LANG_COUNT) && lang_included(LANG_EN));
        menu_init(&b); b.language = 0x55;
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.language == LANG_EN);
        menu_init(&b); b.language = 0x55;
        assert(settings_unpack(&b, blob, SETTINGS_SIZE_LANG) == 0 && b.language == LANG_EN);   /* a 364 B save (every build before it): English */
        /* a 364 B save keeps its FLASHLIGHT keys (they were read only when the save reached SETTINGS_SIZE) */
        menu_init(&a); const uint16_t key = a.controls.maps[0].slot[ACT_JUMP][0].input; a.controls.maps[0].slot[ACT_FLASHLIGHT][1].input = key; settings_pack(&a, blob);
        menu_init(&b);
        assert(key && b.controls.maps[0].slot[ACT_FLASHLIGHT][1].input != key);
        assert(settings_unpack(&b, blob, SETTINGS_SIZE_LANG) == 0 && b.controls.maps[0].slot[ACT_FLASHLIGHT][1].input == key);
        /* RESTORE ALL DEFAULTS (the hub's, two rows, KEEP first) keeps the language; a value is set straight in (phase 1 has one table) */
        menu_init(&a); a.language = 1; a.page = PAGE_DEFAULTS_CONFIRM; a.defaults_choice = 1;
        uint64_t t = 1000;
        menu_update(&a, 0, t += 20); menu_update(&a, INPUT_ACCEPT, t += 20);
        assert(a.page == PAGE_SETTINGS && a.language == 1);
    }
    {   /* FISHING ROD (EXP): bytes 366-369 (bit 0 ON, bit 1 LEVEL ROD pressed, the level); a 366 B save (before it) reads OFF and the automatic level; still one VMU block */
        menu_t a, b; uint8_t blob[SETTINGS_SIZE];
        assert(SETTINGS_SIZE_ROD == 366 && SETTINGS_SIZE == SETTINGS_SIZE_ROD + 5 && SETTINGS_SIZE_TEXFILTER == SETTINGS_SIZE_ROD + 4 && 128 + SETTINGS_SIZE <= 512);
        menu_init(&a);
        assert(!a.controls.rod_on && !a.controls.rod_level);
        a.controls.rod_on = 1; a.controls.rod_level = 1; a.controls.rod_rest[0] = -3; a.controls.rod_rest[1] = 11; a.controls.rod_rest[2] = -128;
        settings_pack(&a, blob);
        assert(blob[SETTINGS_SIZE_ROD] == 3 && (int8_t)blob[SETTINGS_SIZE_ROD + 1] == -3 && blob[SETTINGS_SIZE_ROD + 2] == 11 && (int8_t)blob[SETTINGS_SIZE_ROD + 3] == -128);
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.controls.rod_on == 1 && b.controls.rod_level == 1 && b.controls.rod_rest[0] == -3 && b.controls.rod_rest[1] == 11 && b.controls.rod_rest[2] == -128);
        menu_init(&b); b.controls.rod_on = 1; b.controls.rod_level = 1;
        assert(settings_unpack(&b, blob, SETTINGS_SIZE_ROD) == 0 && !b.controls.rod_on && !b.controls.rod_level && !b.controls.rod_rest[1]);   /* a 366 B save */
        a.controls.rod_on = 0; settings_pack(&a, blob);
        assert(blob[SETTINGS_SIZE_ROD] == 2);
        /* #442 SECOND STICK: bits 2-3 of the same byte (0 AUTO, 1 ON, 2 OFF); a shorter save, and the unused 3, read AUTO; the rod's bits are untouched */
        menu_init(&a); assert(a.controls.second_stick == STICK2_AUTO);
        a.controls.rod_on = 1; a.controls.second_stick = STICK2_OFF; settings_pack(&a, blob);
        assert(blob[SETTINGS_SIZE_ROD] == (1 | STICK2_OFF << 2));
        menu_init(&b); assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.controls.second_stick == STICK2_OFF && b.controls.rod_on == 1 && controls_second_stick_mode == STICK2_OFF);
        a.controls.second_stick = STICK2_ON; settings_pack(&a, blob); assert(blob[SETTINGS_SIZE_ROD] == (1 | STICK2_ON << 2));
        blob[SETTINGS_SIZE_ROD] = (uint8_t)(3 << 2);
        menu_init(&b); b.controls.second_stick = STICK2_ON; assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.controls.second_stick == STICK2_AUTO);   /* 3 is no mode */
        blob[SETTINGS_SIZE_ROD] = (uint8_t)(STICK2_ON << 2);
        menu_init(&b); b.controls.second_stick = STICK2_ON; assert(settings_unpack(&b, blob, SETTINGS_SIZE_ROD) == 0 && b.controls.second_stick == STICK2_AUTO && controls_second_stick_mode == STICK2_AUTO);   /* a 366 B save */
        a.controls.second_stick = 9; settings_pack(&a, blob); assert(blob[SETTINGS_SIZE_ROD] >> 2 == 0);   /* a wild value is not stored */
    }
    {   /* F-LANG-TABLE SUBTITLES: byte 365, 0 follows the language (ON past English), 1 OFF, 2 ON; a shorter save follows; RESTORE ALL DEFAULTS: follow */
        menu_t a, b; uint8_t blob[SETTINGS_SIZE];
        assert(SETTINGS_SIZE == 371 && SETTINGS_SIZE_SUBS == 365);
        menu_init(&a);
        assert(a.subtitles == MENU_SUBS_FOLLOW && !menu_subtitles_on(&a));   /* English: OFF */
        a.language = LANG_PT_BR;
        assert(menu_subtitles_on(&a));                                      /* past English: ON (Gouache) */
        a.subtitles = MENU_SUBS_OFF; settings_pack(&a, blob);
        assert(blob[SETTINGS_SIZE_SUBS] == MENU_SUBS_OFF && blob[SETTINGS_SIZE_LANG] == LANG_PT_BR);   /* both outside PVR_FX_SUBSET: the MP ELF saves them too */
        menu_init(&b);
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.subtitles == MENU_SUBS_OFF && !menu_subtitles_on(&b));
        blob[SETTINGS_SIZE_SUBS] = 9;   /* not a value: follow */
        menu_init(&b); b.subtitles = MENU_SUBS_ON;
        assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.subtitles == MENU_SUBS_FOLLOW);
        menu_init(&b); b.subtitles = MENU_SUBS_ON;
        assert(settings_unpack(&b, blob, SETTINGS_SIZE_SUBS) == 0 && b.subtitles == MENU_SUBS_FOLLOW && b.language == LANG_PT_BR);   /* a 365 B save */
        menu_init(&a); a.language = LANG_PT_BR; a.subtitles = MENU_SUBS_OFF; a.page = PAGE_DEFAULTS_CONFIRM; a.defaults_choice = 1;
        uint64_t t = 1000;
        menu_update(&a, 0, t += 20); menu_update(&a, INPUT_ACCEPT, t += 20);
        assert(a.page == PAGE_SETTINGS && a.language == LANG_PT_BR && a.subtitles == MENU_SUBS_FOLLOW);
    }
    {   /* the SETTINGS hub: LANGUAGE and SUBTITLES hidden while the disc offers only English and no subtitles (Lead 11-13), first when shown */
        menu_t a;
        menu_init(&a);
        const int rows = menu_settings_rows(&a);
        for (int r = 0; r < rows; r++) assert(menu_settings_row_id(&a, r) != SROW_LANGUAGE && menu_settings_row_id(&a, r) != SROW_SUBTITLES);
        lang_subtitle_data = 1;
        assert(menu_settings_rows(&a) == rows + 1 && menu_settings_row_id(&a, 0) == SROW_SUBTITLES);
        lang_offered = 1u << LANG_EN | 1u << LANG_PT_BR;
        assert(menu_settings_rows(&a) == rows + 2 && menu_settings_row_id(&a, 0) == SROW_LANGUAGE && menu_settings_row_id(&a, 1) == SROW_SUBTITLES);
        uint64_t t = 2000;
        a.page = PAGE_SETTINGS; a.settings_row = 0;
        menu_update(&a, 0, t += 20); menu_update(&a, INPUT_RIGHT, t += 20);   /* LANGUAGE steps to the next offered one; no table on this disc (H3: /cd unread): the text stays English */
        assert(a.language == LANG_PT_BR && lang_get() == LANG_PT_BR && lang_hook == NULL && menu_subtitles_on(&a));
        menu_update(&a, 0, t += 20); menu_update(&a, INPUT_RIGHT, t += 20);
        assert(a.language == LANG_EN && !menu_subtitles_on(&a));             /* wraps */
        a.settings_row = 1;
        menu_update(&a, 0, t += 20); menu_update(&a, INPUT_ACCEPT, t += 20);   /* SUBTITLES flips and is stored */
        assert(a.subtitles == MENU_SUBS_ON && menu_subtitles_on(&a));
        a.campaign_active = 1;   /* her order 11-13: in a game (the pause, the main menu over a level) SETTINGS has no LANGUAGE; SUBTITLES stays */
        assert(menu_settings_rows(&a) == rows + 1 && menu_settings_row_id(&a, 0) == SROW_SUBTITLES);
        a.campaign_active = 0;
        lang_set(LANG_EN);
        lang_offered = 1u << LANG_EN; lang_subtitle_data = 0;
    }
    puts("Settings pack/unpack, clamping and rejection: PASS");
    return 0;
}

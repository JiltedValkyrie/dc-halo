#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "settings.h"

int main(void) {
    menu_t a, b;
    menu_init(&a);
    menu_init(&b);
    a.music_enabled = 0; a.music_volume = 3; a.effects_enabled = 0;
    a.controls.scheme = SCHEME_FACE_MOVE; a.controls.invert_y = 1; a.controls.look_sens = 9;
    controls_bind(&a.controls.maps[SCHEME_FACE_MOVE], ACT_JUMP, 1, IN_KEY + KEY_SPACE);
    controls_bind(&a.controls.maps[SCHEME_KEY_MOUSE], ACT_FIRE, 0, IN_MOUSE + MOUSE_BTN_MIDDLE);
    a.video.hud_margin = 3;
    a.video.widescreen = 1; a.video.res_index = 0; a.debug_info = 2; a.video.anti_aliasing = VIDEO_AA_2X;
    uint8_t blob[SETTINGS_SIZE];
    settings_pack(&a, blob);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(!b.music_enabled && b.music_volume == 3 && !b.effects_enabled);
    assert(b.controls.scheme == SCHEME_FACE_MOVE && b.controls.invert_y && b.controls.look_sens == 9 && b.video.hud_margin == 3);
    assert(!memcmp(&a.controls, &b.controls, sizeof(a.controls)));   /* every binding, chord modifiers included, survives */
    assert(b.controls.maps[SCHEME_FACE_MOVE].slot[ACT_JUMP][1].input == IN_KEY + KEY_SPACE);
    assert(b.controls.maps[SCHEME_FACE_MOVE].slot[ACT_GRENADE][0].modifier == IN_PAD + PAD_DRIGHT);
    assert(b.video.widescreen && b.video.res_index == 0 && b.debug_info == 2);   /* 320x240 round trips */
    assert(b.video.anti_aliasing == VIDEO_AA_2X && blob[15] == VIDEO_AA_2X);
    blob[15] = 0;   /* a save from before ANTI-ALIASING: byte 15 was zero padding, OFF */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.anti_aliasing == VIDEO_AA_OFF);
    blob[15] = 200;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.anti_aliasing == VIDEO_AA_COUNT - 1);
    blob[15] = VIDEO_AA_2X;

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
    assert(settings_unpack(&b, blob, SETTINGS_SIZE - 1) == -1);
    /* a version 1 save (16 bytes, the dual stick flag) still loads, with the new settings at their defaults */
    menu_init(&b);
    uint8_t old[16];
    memcpy(old, blob, 16);
    old[4] = 1; old[8] = 1; old[10] = 7;
    assert(settings_unpack(&b, old, sizeof(old)) == 0);
    assert(b.controls.scheme == SCHEME_DUAL_STICK && b.controls.look_sens == 7 && b.video.hud_margin == HUD_MARGIN_DEFAULT);
    assert(b.controls.maps[SCHEME_CLASSIC].slot[ACT_JUMP][0].input == IN_PAD + PAD_DDOWN);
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
    a.video.object_lighting = VIDEO_LIGHTING_SIMPLE; a.video.object_shadows = 3; a.video.reflection_distance = 5;
    settings_pack(&a, blob);
    assert(blob[4] == 13 && blob[304] == 0 && blob[305] == 1 && blob[306] == 0 && blob[307] == 0 && blob[308] == 6 && blob[309] == 6 &&
           blob[310] == VIDEO_REFL_BASIC && blob[311] == VIDEO_REFL_OFF && blob[312] == VIDEO_REFL_FULL && blob[313] == 0 && blob[314] == 0 &&
           blob[315] == VIDEO_LIGHTING_SIMPLE && blob[316] == 3 && blob[317] == 5);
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
    settings_pack(&a, blob); blob[4] = 10;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE && b.video.anti_aliasing == VIDEO_AA_2X);
    /* Version 12: a version 11 Performance save (the preset stored OFF) becomes 2X. The same options saved at version 12 were a hand-picked OFF and stay CUSTOM. */
    video_apply_preset(&a.video, VIDEO_PRESET_PERFORMANCE);
    a.video.anti_aliasing = VIDEO_AA_OFF;
    settings_pack(&a, blob); blob[4] = 11;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_PERFORMANCE && b.video.anti_aliasing == VIDEO_AA_2X);
    blob[4] = 12;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_CUSTOM && b.video.anti_aliasing == VIDEO_AA_OFF);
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
    /* Version 9's exact old Fidelity table is now Xtreme; a custom version-9 mix would stay untouched. */
    menu_init(&a);
    a.video.res_index = 1; a.video.draw_distance = 2; a.video.object_detail = 2; a.video.particles = 2; a.video.flash_objects = 1;
    a.video.detail_distance = 6; a.video.bump_distance = 6;
    a.video.reflection_environment = VIDEO_REFL_FULL; a.video.reflection_vehicles = VIDEO_REFL_FULL; a.video.reflection_armour = VIDEO_REFL_FULL;
    a.video.object_lighting = VIDEO_LIGHTING_LIGHTMAP; a.video.object_shadows = 3; a.video.reflection_distance = 3;
    settings_pack(&a, blob); blob[4] = 9;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && video_preset_of(&b.video) == VIDEO_PRESET_XTREME);
    blob[304] = 9; blob[305] = 9; blob[306] = 9; blob[307] = 9; blob[308] = 99; blob[309] = 99;
    blob[310] = 99; blob[311] = 99; blob[312] = 7; blob[315] = 9; blob[316] = 9; blob[317] = 99;   /* clamped */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(b.video.draw_distance == VIDEO_DRAW_COUNT - 1 && b.video.object_detail == VIDEO_DETAIL_LEVELS - 1 &&
           b.video.particles == VIDEO_PARTICLE_COUNT - 1 && b.video.flash_objects == 1 &&
           b.video.detail_distance == VIDEO_DETAIL_DISTANCE_COUNT - 1 && b.video.bump_distance == VIDEO_BUMP_DISTANCE_COUNT - 1 &&
           b.video.reflection_environment == VIDEO_REFL_LEVELS - 1 && b.video.reflection_vehicles == VIDEO_REFL_LEVELS - 1 &&
           b.video.reflection_armour == VIDEO_REFL_LEVELS - 1 && b.video.reflection_distance == VIDEO_REFLECTION_DISTANCE_COUNT - 1 &&
           b.video.object_lighting == VIDEO_LIGHTING_COUNT - 1 && b.video.object_shadows == VIDEO_SHADOW_COUNT - 1);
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
                   b.video.reflection_environment >= VIDEO_REFL_OFF && b.video.reflection_environment <= VIDEO_REFL_FULL &&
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
           b.video.reflection_armour == VIDEO_REFL_MEDIUM && b.video.object_lighting == VIDEO_LIGHTING_DEFAULT &&
           b.video.object_shadows == VIDEO_SHADOW_DEFAULT && b.video.reflection_distance == VIDEO_REFLECTION_DISTANCE_DEFAULT);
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
    assert(b.video.draw_distance == VIDEO_DRAW_DEFAULT && b.video.object_detail == VIDEO_DETAIL_DEFAULT &&
           b.video.particles == VIDEO_PARTICLE_DEFAULT && b.video.flash_objects == 1 &&
           b.video.detail_distance == VIDEO_DETAIL_DISTANCE_DEFAULT && b.video.bump_distance == VIDEO_BUMP_DISTANCE_DEFAULT &&
           b.video.reflection_environment == video_presets[VIDEO_PRESET_DEFAULT].reflection_environment &&
           b.video.reflection_vehicles == video_presets[VIDEO_PRESET_DEFAULT].reflection_vehicles &&
           b.video.reflection_armour == video_presets[VIDEO_PRESET_DEFAULT].reflection_armour &&
           b.video.anti_aliasing == VIDEO_AA_2X);   /* Balanced's; byte 15 was zero padding in version 2, the v11 step gives Balanced its 2X */
    assert(video_draw_scale[VIDEO_DRAW_DEFAULT] == 0.8f && video_particle_cap[VIDEO_PARTICLE_DEFAULT] == 64 &&
           video_detail_distance[VIDEO_DETAIL_DISTANCE_DEFAULT] == 6.0f && video_bump_distance[VIDEO_BUMP_DISTANCE_DEFAULT] == 6.0f &&
           video_detail_distance[0] == 0.0f);
    /* versions 1-3 stored a render scale index: 100% (5) is 640x480, every lower scale the 320x240 video mode; the old 66%
     * default (index 3, versions 1-2) becomes 640x480 */
    blob[12] = 3;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.res_index == VIDEO_RES_DEFAULT);
    blob[4] = 3;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.res_index == 0);
    blob[12] = 5;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.res_index == 1);
    blob[4] = 4; blob[12] = 0;   /* version 4 holds the new index as is */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.res_index == 0);
    blob[12] = 1;
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0 && b.video.res_index == 1);
    blob[4] = 14;
    assert(settings_unpack(&b, blob, sizeof(blob)) == -1);   /* a newer version is refused */
    blob[4] = 2;
    assert(settings_unpack(&b, blob, SETTINGS_SIZE - 1) == -1);
    puts("Settings pack/unpack, clamping and rejection: PASS");
    return 0;
}

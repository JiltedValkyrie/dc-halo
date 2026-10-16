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
    a.video.widescreen = 1; a.video.res_index = 0; a.debug_info = 2;
    uint8_t blob[SETTINGS_SIZE];
    settings_pack(&a, blob);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(!b.music_enabled && b.music_volume == 3 && !b.effects_enabled);
    assert(b.controls.scheme == SCHEME_FACE_MOVE && b.controls.invert_y && b.controls.look_sens == 9 && b.video.hud_margin == 3);
    assert(!memcmp(&a.controls, &b.controls, sizeof(a.controls)));   /* every binding, chord modifiers included, survives */
    assert(b.controls.maps[SCHEME_FACE_MOVE].slot[ACT_JUMP][1].input == IN_KEY + KEY_SPACE);
    assert(b.controls.maps[SCHEME_FACE_MOVE].slot[ACT_GRENADE][0].modifier == IN_PAD + PAD_DRIGHT);
    assert(b.video.widescreen && b.video.res_index == 0 && b.debug_info == 2);   /* 320x240 round trips */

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
    assert(b.controls.maps[SCHEME_CLASSIC].slot[ACT_JUMP][0].input == IN_PAD + PAD_A);
    /* damaged binding ids are dropped, an out of range scheme is clamped */
    settings_pack(&a, blob);
    blob[8] = 77; blob[16] = 0xff; blob[17] = 0xff;
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(b.controls.scheme == CONTROLS_SCHEMES - 1 && b.controls.maps[0].slot[0][0].input == 0);

    /* version 3: the video options at byte 304 round trip, past the last binding byte */
    menu_init(&a);
    a.video.draw_distance = 0; a.video.object_detail = 1; a.video.particles = 0; a.video.flash_objects = 0;
    a.video.detail_distance = 6;
    settings_pack(&a, blob);
    assert(blob[4] == 4 && blob[304] == 0 && blob[305] == 1 && blob[306] == 0 && blob[307] == 0 && blob[308] == 6);
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(!memcmp(&a.video, &b.video, sizeof(a.video)));
    assert(!memcmp(&a.controls, &b.controls, sizeof(a.controls)));
    blob[304] = 9; blob[305] = 9; blob[306] = 9; blob[307] = 9; blob[308] = 99;   /* clamped */
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(b.video.draw_distance == VIDEO_DRAW_COUNT - 1 && b.video.object_detail == VIDEO_DETAIL_LEVELS - 1 &&
           b.video.particles == VIDEO_PARTICLE_COUNT - 1 && b.video.flash_objects == 1 &&
           b.video.detail_distance == VIDEO_DETAIL_DISTANCE_COUNT - 1);
    /* a version 2 save keeps its bindings and leaves the new options at their defaults (whatever lies at 304) */
    a.video.res_index = 1;
    settings_pack(&a, blob);
    blob[4] = 2; blob[12] = 5;   /* version 2 stored the render scale index: 5 = 100% */
    menu_init(&b);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(b.video.res_index == 1 && !memcmp(&a.controls, &b.controls, sizeof(a.controls)));
    assert(b.video.draw_distance == VIDEO_DRAW_DEFAULT && b.video.object_detail == VIDEO_DETAIL_DEFAULT &&
           b.video.particles == VIDEO_PARTICLE_DEFAULT && b.video.flash_objects == 1 &&
           b.video.detail_distance == VIDEO_DETAIL_DISTANCE_DEFAULT);
    assert(video_draw_scale[VIDEO_DRAW_DEFAULT] == 0.8f && video_particle_cap[VIDEO_PARTICLE_DEFAULT] == 64 &&
           video_detail_distance[VIDEO_DETAIL_DISTANCE_DEFAULT] == 9.0f && video_detail_distance[0] == 0.0f);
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
    blob[4] = 5;
    assert(settings_unpack(&b, blob, sizeof(blob)) == -1);   /* a newer version is refused */
    blob[4] = 2;
    assert(settings_unpack(&b, blob, SETTINGS_SIZE - 1) == -1);
    puts("Settings pack/unpack, clamping and rejection: PASS");
    return 0;
}

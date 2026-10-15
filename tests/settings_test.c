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
    a.video.widescreen = 1; a.video.res_index = 5; a.debug_info = 2;
    uint8_t blob[SETTINGS_SIZE];
    settings_pack(&a, blob);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(!b.music_enabled && b.music_volume == 3 && !b.effects_enabled);
    assert(b.controls.scheme == SCHEME_FACE_MOVE && b.controls.invert_y && b.controls.look_sens == 9 && b.video.hud_margin == 3);
    assert(!memcmp(&a.controls, &b.controls, sizeof(a.controls)));   /* every binding, chord modifiers included, survives */
    assert(b.controls.maps[SCHEME_FACE_MOVE].slot[ACT_JUMP][1].input == IN_KEY + KEY_SPACE);
    assert(b.controls.maps[SCHEME_FACE_MOVE].slot[ACT_GRENADE][0].modifier == IN_PAD + PAD_DRIGHT);
    assert(b.video.widescreen && b.video.res_index == 5 && b.debug_info == 2);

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
    puts("Settings pack/unpack, clamping and rejection: PASS");
    return 0;
}

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "settings.h"

int main(void) {
    menu_t a, b;
    menu_init(&a);
    menu_init(&b);
    a.music_enabled = 0; a.music_volume = 3; a.effects_enabled = 0;
    a.controls.dual_stick = 1; a.controls.invert_y = 1; a.controls.look_sens = 9;
    a.video.widescreen = 1; a.video.res_index = 5; a.debug_info = 2;
    uint8_t blob[SETTINGS_SIZE];
    settings_pack(&a, blob);
    assert(settings_unpack(&b, blob, sizeof(blob)) == 0);
    assert(!b.music_enabled && b.music_volume == 3 && !b.effects_enabled);
    assert(b.controls.dual_stick && b.controls.invert_y && b.controls.look_sens == 9);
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
    puts("Settings pack/unpack, clamping and rejection: PASS");
    return 0;
}

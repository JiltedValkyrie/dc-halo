/* Host test of FIREFIGHT's FRAME RATE row (Halo: DCE DEPARTURE, not OpenCE: the Xbox game is 30 fps): menu.c video_firefight_profile, the choice in HALOFIRE's
 * flags byte, and the rule that a 60 run leaves HALOCFG's bytes as they were (level.c level_firefight packs the settings before and after; tests/test_firefight.py
 * pins that code). gcc -std=c11 -Wall -Wextra -Werror -I src tests/firefight_fps_test.c src/settings.c src/menu.c src/controls.c src/map.c */
#include <stdio.h>
#include <string.h>
#include "menu.h"
#include "settings.h"
#include "firefight_record.h"

static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

int main(void) {
    static menu_t m;
    menu_init(&m);
    CHECK(!(m.ff_table.flags & FFR_FLAG_FPS30));   /* no HALOFIRE: 60 */
    /* the saved set: Balanced on a 16:9 TV (FIDELITY is gone, her spec 2026-11-12), the widest HUD margin, AGE 77, 30 CAP */
    video_apply_preset(&m.video, VIDEO_PRESET_DEFAULT);
    m.video.widescreen = VIDEO_SHAPE_169; m.video.hud_margin = 3; m.video.age = 77; m.video.frame_rate = VIDEO_FPS_CAP30;
    const video_t saved = m.video;
    video_t v;

    /* 30: the saved set, every field */
    video_firefight_profile(&m.video, 0, &v);
    CHECK(!memcmp(&v, &saved, sizeof(v)));

    /* 60: every QUALITY knob is PERFORMANCE's, field by field */
    video_firefight_profile(&m.video, 1, &v);
    const video_preset_t *p = &video_presets[VIDEO_PRESET_PERFORMANCE];
    CHECK(v.res_index == p->res_index && v.draw_distance == p->draw_distance && v.object_detail == p->object_detail && v.particles == p->particles);
    CHECK(v.flash_objects == p->flash_objects && v.detail_distance == p->detail_distance && v.object_distance == p->object_distance);
    CHECK(v.reflection_environment == p->reflection_environment && v.reflection_vehicles == p->reflection_vehicles && v.reflection_armour == p->reflection_armour);
    CHECK(v.object_lighting == p->object_lighting && v.object_shadows == p->object_shadows && v.reflection_distance == p->reflection_distance);
    CHECK(v.anti_aliasing == p->anti_aliasing && v.armour_detail == p->armour_detail);
    CHECK(video_preset_of(&v) == VIDEO_PRESET_PERFORMANCE);
    CHECK(v.frame_rate == VIDEO_FPS_UNCAPPED);   /* a frame every vblank */
    CHECK(v.widescreen == VIDEO_SHAPE_169 && v.hud_margin == 3 && v.age == 77);   /* what no preset sets stays the player's */
    CHECK(!memcmp(&m.video, &saved, sizeof(saved)));   /* the saved set is not touched */
    video_t again = v;
    video_firefight_profile(&again, 1, &again);   /* in place, twice: the same */
    CHECK(!memcmp(&again, &v, sizeof(v)));

    /* level_firefight's hand-over: the menu holds the profile for the run, the pause VIDEO page edits it, the saved set comes back: HALOCFG's bytes are as before */
    uint8_t before[SETTINGS_SIZE], after[SETTINGS_SIZE];
    settings_pack(&m, before);
    m.video = v;
    video_apply_preset(&m.video, VIDEO_PRESET_PERFORMANCE);   /* the pause menu changed QUALITY during the run */
    m.video.frame_rate = VIDEO_FPS_CAP30;
    settings_pack(&m, after);
    CHECK(memcmp(before, after, SETTINGS_SIZE) != 0);   /* the profile would change the file ... */
    m.video = saved;
    settings_pack(&m, after);
    CHECK(!memcmp(before, after, SETTINGS_SIZE));   /* ... the restored set does not: nothing to write */
    m.music_volume = m.music_volume == 3 ? 4 : 3;   /* a setting outside the video set changed in the pause menu */
    settings_pack(&m, after);
    CHECK(memcmp(before, after, SETTINGS_SIZE) != 0);   /* ... that one is saved, later, with the saved video */
    {
        menu_t back;
        menu_init(&back);
        CHECK(settings_unpack(&back, after, SETTINGS_SIZE) == 0 && !memcmp(&back.video, &saved, sizeof(saved)));
    }

    /* HALOFIRE: byte 5 holds the choice; the entries and their checksum do not move */
    ffr_table_t t, u;
    memset(&t, 0, sizeof(t));
    ffr_entry_t e;
    memset(&e, 0, sizeof(e));
    e.score = 1234; e.wave = 3;
    ffr_insert(&t, &e);
    uint8_t buf[FFR_FILE_MAX], buf30[FFR_FILE_MAX];
    const unsigned n = ffr_pack(&t, buf);
    CHECK(buf[5] == 0 && ffr_unpack(&u, buf, n) == 0 && u.flags == 0);   /* 60 */
    t.flags = FFR_FLAG_FPS30;
    CHECK(ffr_pack(&t, buf30) == n && buf30[5] == FFR_FLAG_FPS30);
    CHECK(!memcmp(buf, buf30, 5) && !memcmp(buf + 6, buf30 + 6, n - 6));   /* only byte 5 differs */
    CHECK(ffr_unpack(&u, buf30, n) == 0 && u.flags == FFR_FLAG_FPS30 && u.count == 1 && u.e[0].score == 1234);
    buf30[n - 1] ^= 1;
    CHECK(ffr_unpack(&u, buf30, n) == -1 && u.flags == 0);   /* a bad file: 60 */
    memset(&t, 0, sizeof(t));
    t.flags = FFR_FLAG_FPS30;
    CHECK(ffr_pack(&t, buf) == 12 && ffr_unpack(&u, buf, 12) == 0 && u.flags == FFR_FLAG_FPS30);   /* the choice is kept with no runs on the list */

    printf(failures ? "firefight_fps_test: %d FAILED\n" : "firefight_fps_test: ok\n", failures);
    return failures != 0;
}

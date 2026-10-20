#include "settings.h"
#include <string.h>

#define VERSION 13   /* v13: Balanced detail maps and bump maps are 6 wu (bytes unchanged) */
/* bindings: from byte 16, every scheme, every action, both slots, 16 bit ids, then two chord modifiers per scheme */
#define BINDINGS_END (16 + CONTROLS_SCHEMES * ACT_COUNT * CONTROLS_SLOTS * 2 + CONTROLS_SCHEMES * 2 * 2)
#define VIDEO_MORE_AT 304   /* v3 five options; v5 bump; v6 reflection quality, selected target, and three target enables; v7 object lighting, shadows; v8 reflection distance;
                               * v9: bytes 6-8 the environment / vehicle / armour reflection levels (6-10 were quality, target, three toggles) */
_Static_assert(BINDINGS_END <= VIDEO_MORE_AT, "bindings overlap the version 3 video options");
_Static_assert(VIDEO_MORE_AT + 14 <= SETTINGS_SIZE, "video options past the blob");
#define OLD_RES_DEFAULT 3   /* versions 1-2: 66% was the default resolution (before pipelined RTT) */
#define OLD_RES_FULL 5      /* versions 1-3: index 5 was 100%; 0-4 were the render-to-texture scales, now the 320x240 video mode */

/* Version 9 was the three-tier table before Fidelity became the middle tier and Xtreme inherited the old maximum tier. Exact old
 * presets migrate as presets; any custom mix is left exactly as the player saved it. */
static int video_preset_of_v9(const video_t *v) {
    static const video_preset_t old[3] = {
        { 0, 0, 0, 0, 0, 0, 0, VIDEO_REFL_OFF, VIDEO_REFL_OFF, VIDEO_REFL_BASIC, VIDEO_LIGHTING_SIMPLE, 0, 0, VIDEO_AA_OFF },   /* anti-aliasing: not compared (version 9 had none) */
        { 1, 1, 1, 1, 1, 3, 2, VIDEO_REFL_MEDIUM, VIDEO_REFL_MEDIUM, VIDEO_REFL_MEDIUM, VIDEO_LIGHTING_LIGHTMAP, 2, 2, VIDEO_AA_OFF },
        { 1, 2, 2, 2, 1, 6, 6, VIDEO_REFL_FULL, VIDEO_REFL_FULL, VIDEO_REFL_FULL, VIDEO_LIGHTING_LIGHTMAP, 3, 3, VIDEO_AA_OFF },
    };
    for (int p = 0; p < 3; p++) {
        const video_preset_t *q = &old[p];
        if (v->res_index == q->res_index && v->draw_distance == q->draw_distance && v->object_detail == q->object_detail &&
            v->particles == q->particles && v->flash_objects == q->flash_objects && v->detail_distance == q->detail_distance &&
            v->bump_distance == q->bump_distance && v->reflection_environment == q->reflection_environment &&
            v->reflection_vehicles == q->reflection_vehicles && v->reflection_armour == q->reflection_armour &&
            v->object_lighting == q->object_lighting && v->object_shadows == q->object_shadows &&
            v->reflection_distance == q->reflection_distance)
            return p;
    }
    return -1;
}

void settings_pack(const menu_t *m, uint8_t out[SETTINGS_SIZE]) {
    memset(out, 0, SETTINGS_SIZE);
    memcpy(out, "HALO", 4);
    out[4] = VERSION;
    out[5] = (uint8_t)m->music_enabled;
    out[6] = (uint8_t)m->music_volume;
    out[7] = (uint8_t)m->effects_enabled;
    out[8] = (uint8_t)m->controls.scheme;
    out[9] = (uint8_t)m->controls.invert_y;
    out[10] = (uint8_t)m->controls.look_sens;
    out[11] = (uint8_t)m->video.widescreen;
    out[12] = (uint8_t)m->video.res_index;
    out[13] = (uint8_t)m->debug_info;   /* old saves hold 0 here = OFF */
    out[14] = (uint8_t)m->video.hud_margin;
    out[15] = (uint8_t)m->video.anti_aliasing;   /* old saves hold 0 here = OFF */
    /* bindings from byte 16: every scheme, every action, both slots, 16 bit input ids; then the two chord modifiers */
    uint8_t *p = out + 16;
    for (int s = 0; s < CONTROLS_SCHEMES; s++)
        for (int a = 0; a < ACT_COUNT; a++)
            for (int k = 0; k < CONTROLS_SLOTS; k++) {
                uint16_t v = m->controls.maps[s].slot[a][k].input;
                *p++ = (uint8_t)v; *p++ = (uint8_t)(v >> 8);
            }
    for (int s = 0; s < CONTROLS_SCHEMES; s++)
        for (int i = 0; i < 2; i++) {
            uint16_t v = m->controls.maps[s].slot[i ? ACT_SWITCH_GRENADE : ACT_GRENADE][0].modifier;
            *p++ = (uint8_t)v; *p++ = (uint8_t)(v >> 8);
        }
    out[VIDEO_MORE_AT + 0] = (uint8_t)m->video.draw_distance;
    out[VIDEO_MORE_AT + 1] = (uint8_t)m->video.object_detail;
    out[VIDEO_MORE_AT + 2] = (uint8_t)m->video.particles;
    out[VIDEO_MORE_AT + 3] = (uint8_t)m->video.flash_objects;
    out[VIDEO_MORE_AT + 4] = (uint8_t)m->video.detail_distance;
    out[VIDEO_MORE_AT + 5] = (uint8_t)m->video.bump_distance;
    out[VIDEO_MORE_AT + 6] = (uint8_t)m->video.reflection_environment;
    out[VIDEO_MORE_AT + 7] = (uint8_t)m->video.reflection_vehicles;
    out[VIDEO_MORE_AT + 8] = (uint8_t)m->video.reflection_armour;
    out[VIDEO_MORE_AT + 11] = (uint8_t)m->video.object_lighting;
    out[VIDEO_MORE_AT + 12] = (uint8_t)m->video.object_shadows;
    out[VIDEO_MORE_AT + 13] = (uint8_t)m->video.reflection_distance;
}

int settings_unpack(menu_t *m, const uint8_t *data, size_t size) {
    if (!data || size < 16 || memcmp(data, "HALO", 4) || data[4] < 1 || data[4] > VERSION)
        return -1;
    int version = data[4];
    if (version >= 2 && size < SETTINGS_SIZE) return -1;   /* versions 2 to 4 share the 320 byte blob */
    m->music_enabled = data[5];
    m->music_volume = data[6];
    m->effects_enabled = data[7];
    m->controls.scheme = version == 1 ? (data[8] ? SCHEME_DUAL_STICK : SCHEME_CLASSIC) : data[8];   /* version 1 held the dual stick flag */
    m->controls.invert_y = data[9];
    m->controls.look_sens = data[10];
    m->video.widescreen = data[11];
    /* Versions 1-3 stored a render scale index (25 33 50 66 80 100%). The scaler is gone: 100% is 640x480, any lower scale the
     * 320x240 video mode. An old save holding the old default (66%) was nobody's choice and becomes 640x480. */
    int res = data[12];
    if (version < 3 && res == OLD_RES_DEFAULT) res = OLD_RES_FULL;
    m->video.res_index = version < 4 ? (res >= OLD_RES_FULL ? 1 : 0) : res;
    m->debug_info = data[13];
    if (version >= 3) {   /* older saves leave the video options as they were (menu_init: the defaults) */
        m->video.draw_distance = data[VIDEO_MORE_AT + 0];
        m->video.object_detail = data[VIDEO_MORE_AT + 1];
        m->video.particles = data[VIDEO_MORE_AT + 2];
        m->video.flash_objects = data[VIDEO_MORE_AT + 3];
        m->video.detail_distance = data[VIDEO_MORE_AT + 4];
        if (version >= 5)
            m->video.bump_distance = data[VIDEO_MORE_AT + 5];
        int old_preset_reflections = 1;   /* versions 6-8: the reflection bytes are what a preset stored (quality BASIC / FULL / FULL, all three on) */
        int old_quality = -1;
        if (version >= 9) {
            m->video.reflection_environment = data[VIDEO_MORE_AT + 6];
            m->video.reflection_vehicles = data[VIDEO_MORE_AT + 7];
            m->video.reflection_armour = data[VIDEO_MORE_AT + 8];
        } else if (version >= 6) {   /* quality OFF / BASIC / FULL and three target toggles -> a level per target */
            int q = data[VIDEO_MORE_AT + 6], env = data[VIDEO_MORE_AT + 8], veh = data[VIDEO_MORE_AT + 9], arm = data[VIDEO_MORE_AT + 10];
            int detail = m->video.object_detail;   /* the visor tessellation used to follow OBJECT DETAIL */
            old_quality = q;
            old_preset_reflections = env && veh && arm;
            m->video.reflection_environment = q == 2 && env ? VIDEO_REFL_FULL : VIDEO_REFL_OFF;
            m->video.reflection_vehicles = q != 0 && veh ? VIDEO_REFL_FULL : VIDEO_REFL_OFF;
            m->video.reflection_armour = q == 0 ? VIDEO_REFL_OFF : detail <= 0 ? VIDEO_REFL_BASIC : detail == 1 || !arm ? VIDEO_REFL_MEDIUM : VIDEO_REFL_FULL;
        }
        if (version >= 7) {
            m->video.object_lighting = data[VIDEO_MORE_AT + 11];
            m->video.object_shadows = data[VIDEO_MORE_AT + 12];
        }
        if (version >= 8)
            m->video.reflection_distance = data[VIDEO_MORE_AT + 13];
        if (version < 9) {   /* an older save whose options were a preset takes that preset's newer options (a Performance save stays Performance) */
            static const int old_quality_of[3] = { 1, 2, 2 };
            static const int current_preset_of_old[3] = { VIDEO_PRESET_PERFORMANCE, VIDEO_PRESET_DEFAULT, VIDEO_PRESET_XTREME };
            for (int old_preset = 0; old_preset < 3 && old_preset_reflections; old_preset++) {
                int p = current_preset_of_old[old_preset];
                if (old_quality >= 0 && old_quality != old_quality_of[old_preset]) continue;
                video_t v = m->video;
                v.reflection_environment = video_presets[p].reflection_environment;
                v.reflection_vehicles = video_presets[p].reflection_vehicles;
                v.reflection_armour = video_presets[p].reflection_armour;
                if (version < 7) {
                    v.object_lighting = video_presets[p].object_lighting;
                    v.object_shadows = video_presets[p].object_shadows;
                }
                v.reflection_distance = video_presets[p].reflection_distance;
                v.anti_aliasing = video_presets[p].anti_aliasing;   /* byte 15 below decides it (the v11 step) */
                if (video_preset_of(&v) == p) { m->video = v; break; }
            }
        }
    }
    if (version >= 2) {
        m->video.hud_margin = data[14];
        m->video.anti_aliasing = data[15];   /* zero padding before it existed: OFF */
        const uint8_t *p = data + 16;
        for (int s = 0; s < CONTROLS_SCHEMES; s++)
            for (int a = 0; a < ACT_COUNT; a++)
                for (int k = 0; k < CONTROLS_SLOTS; k++) {
                    m->controls.maps[s].slot[a][k].input = (uint16_t)(p[0] | p[1] << 8);
                    m->controls.maps[s].slot[a][k].modifier = 0;
                    p += 2;
                }
        for (int s = 0; s < CONTROLS_SCHEMES; s++)
            for (int i = 0; i < 2; i++) {
                m->controls.maps[s].slot[i ? ACT_SWITCH_GRENADE : ACT_GRENADE][0].modifier = (uint16_t)(p[0] | p[1] << 8);
                p += 2;
            }
    }
    if (version == 9) {
        static const int current_preset_of_old[3] = { VIDEO_PRESET_PERFORMANCE, VIDEO_PRESET_DEFAULT, VIDEO_PRESET_XTREME };
        int old_preset = video_preset_of_v9(&m->video);
        if (old_preset >= 0) video_apply_preset(&m->video, current_preset_of_old[old_preset]);
    }
    if (version < 11 && m->video.anti_aliasing == VIDEO_AA_OFF) {   /* before v11 QUALITY left anti-aliasing OFF: a save that was a preset stays that preset */
        video_t v = m->video;
        for (int p = 0; p < VIDEO_PRESETS; p++) {
            v.anti_aliasing = video_presets[p].anti_aliasing;
            if (video_preset_of(&v) == p) { m->video = v; break; }
        }
    }
    if (version < 12 && m->video.anti_aliasing == VIDEO_AA_OFF) {   /* v11 Performance stored OFF; that exact preset becomes 2X. A hand-picked OFF stays OFF. */
        video_t v = m->video;
        v.anti_aliasing = video_presets[VIDEO_PRESET_PERFORMANCE].anti_aliasing;
        if (video_preset_of(&v) == VIDEO_PRESET_PERFORMANCE) m->video = v;
    }
    if (version < 13 && m->video.detail_distance == 4 && m->video.bump_distance == 0) {   /* old Balanced: 12 wu detail, bump off. A hand-picked pair saved at v13 stays. */
        video_t v = m->video;
        v.detail_distance = video_presets[VIDEO_PRESET_DEFAULT].detail_distance;
        v.bump_distance = video_presets[VIDEO_PRESET_DEFAULT].bump_distance;
        if (video_preset_of(&v) == VIDEO_PRESET_DEFAULT) m->video = v;
    }
    menu_sanitize(m);
    return 0;
}

#ifdef _arch_dreamcast
#include <kos.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include <stdlib.h>

#define FILE_NAME "HALOCFG"

/* First slot that has a memory card; the same card is used for load and save. */
static maple_device_t *card(void) {
    return maple_enum_type(0, MAPLE_FUNC_MEMCARD);
}

int settings_load(menu_t *m) {
    maple_device_t *dev = card();
    void *buf = NULL;
    int size = 0;
    if (!dev || vmufs_read(dev, FILE_NAME, &buf, &size) < 0)
        return -1;
    int result = -1;
    vmu_pkg_t pkg;
    if (vmu_pkg_parse(buf, (size_t)size, &pkg) == 0)
        result = settings_unpack(m, pkg.data, (size_t)pkg.data_len);
    free(buf);
    return result;
}

int settings_save(const menu_t *m) {
    maple_device_t *dev = card();
    if (!dev)
        return -1;
    uint8_t blob[SETTINGS_SIZE];
    settings_pack(m, blob);
    vmu_pkg_t pkg;
    memset(&pkg, 0, sizeof(pkg));
    strcpy(pkg.desc_short, "Halo DCE");
    strcpy(pkg.desc_long, "Halo settings");
    strcpy(pkg.app_id, "HaloDCE");
    pkg.data = blob;
    pkg.data_len = sizeof(blob);
    uint8_t *out = NULL;
    int out_size = 0;
    if (vmu_pkg_build(&pkg, &out, &out_size) < 0)
        return -1;
    int result = vmufs_write(dev, FILE_NAME, out, out_size, VMUFS_OVERWRITE) < 0 ? -1 : 0;
    free(out);
    return result;
}
#endif

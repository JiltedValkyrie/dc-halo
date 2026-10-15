#include "settings.h"
#include <string.h>

#define VERSION 2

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
}

int settings_unpack(menu_t *m, const uint8_t *data, size_t size) {
    if (!data || size < 16 || memcmp(data, "HALO", 4) || (data[4] != 1 && data[4] != VERSION))
        return -1;
    int version = data[4];
    if (version == VERSION && size < SETTINGS_SIZE) return -1;
    m->music_enabled = data[5];
    m->music_volume = data[6];
    m->effects_enabled = data[7];
    m->controls.scheme = version == 1 ? (data[8] ? SCHEME_DUAL_STICK : SCHEME_CLASSIC) : data[8];   /* version 1 held the dual stick flag */
    m->controls.invert_y = data[9];
    m->controls.look_sens = data[10];
    m->video.widescreen = data[11];
    m->video.res_index = data[12];
    m->debug_info = data[13];
    if (version == VERSION) {
        m->video.hud_margin = data[14];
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

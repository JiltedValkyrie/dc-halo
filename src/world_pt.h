/* #92 the world's alpha-tested chunks (material kind 3: foliage, grates) in the PVR punch-through list, a match on IVORY TOWER (cyclotron) only.
 * OpenCE draws an alpha-tested environment shader alpha tested, unblended, with z write (rasterizer/xbox/rasterizer_xbox_environment.c:751 D3DRS_ALPHATESTENABLE from
 * _shader_environment_alpha_tested_bit; :1077 ALPHAREF 0x7F, ALPHABLENDENABLE FALSE, ZWRITEENABLE TRUE). The port drew them blended in the TR list (no PT bin): every
 * other map still does. DEPARTURE (VRAM): the PT bin costs what the OP_MOD bin does (640x480 AA 2X 262 KB, 640x480 131 KB), so it opens on one arena only, the one with
 * the foliage (cyclotron 14,738 of 31,323 triangles; lockout 152, midship 0), and a load that then leaves the VRAM reserve short reloads without it (world_pt_keep). */
#ifndef WORLD_PT_H
#define WORLD_PT_H

#include <stdint.h>
#include <string.h>

#define WORLD_PT_KIND 3u                 /* materials[].kind: alpha tested (convert_bsp) */
#define WORLD_PT_CMD_TYPE (7u << 24)     /* header cmd: the list type (KOS PVR_TA_CMD_TYPE) */
#define WORLD_PT_CMD_PT (4u << 24)       /* PVR_LIST_PT_POLY */
#define WORLD_PT_M1_ZWRITE_OFF (1u << 26)   /* mode1: z write disable (KOS PVR_TA_PM1_DEPTHWRITE) */

/* The arenas whose PVR set-up opens the PT bin: a match only, not after a reload that gave it up. */
static inline int world_pt_map(int mp_mode, int forced_off, const char *map_id) {
    return mp_mode && !forced_off && map_id && !strcmp(map_id, "cyclotron");
}
/* A chunk the PT pass draws: alpha tested, not glass or a sliding surface (those keep their TR passes), and its picture has an alpha the test can cut:
 * pak fmt 0 ARGB1555 or 2 ARGB4444. b18 (Gouache): cyclotron's palm_frond (tag 53026) is RGB565, so the test passed every texel and the whole card drew as a dark block;
 * an RGB565 card stays in the TR list as before. */
#define WORLD_PT_FMT_565 1u
static inline int world_pt_chunk(int bin, unsigned kind, int glass, int surf, unsigned pak_fmt) {
    return bin && kind == WORLD_PT_KIND && !glass && !surf && (pak_fmt == 0u || pak_fmt == 2u);
}
/* The TR header of the texture as a PT header: the list type, z write on (alpha test: the kept texels write depth). */
static inline void world_pt_bits(uint32_t *cmd, uint32_t *mode1) {
    *cmd = (*cmd & ~WORLD_PT_CMD_TYPE) | WORLD_PT_CMD_PT;
    *mode1 &= ~WORLD_PT_M1_ZWRITE_OFF;
}
/* The PT pass's vertex budget, taken from the TR list's (draw_list gives the TR list what the pass did not use): what the TR list keeps under the
 * worst modifier charge it subtracts (list / 4) is the cards' and the detail pass's reserve, so both lists together stay within the TR budget. */
static inline uint32_t world_pt_budget(uint32_t tr_budget, uint32_t list_budget, uint32_t fx_reserve, uint32_t detail_reserve) {
    const uint32_t held = list_budget / 4u + fx_reserve + detail_reserve;
    return tr_budget > held ? tr_budget - held : 0u;
}
/* The end of the load with the PT bin: kept only when no texture failed and the fit pass shrank nothing (free VRAM at least the reserve without halving a picture). */
static inline int world_pt_keep(uint32_t upload_fails, int fit_short, uint32_t fit_levels) {
    return !upload_fails && !fit_short && !fit_levels;
}

#endif

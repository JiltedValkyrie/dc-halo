/* Sniper scope picture as flat primitives (Dreamcast departure, Emerald May's pick D, 2026-10-24). Portable (no KOS): hud_game.c draws the triangles.
 * OpenCE: interface.c interface_draw_screen :567 hands the weapon's screen effect mask (sniper_scope_mask2: a rounded black box, corner radius 14,
 * 2 px white outline on grey, 512x256 texels, 1 texel = 1 pixel at 640x480, centred) to rasterizer_xbox_screen_effect.c _rasterizer_screen_effect
 * :462, which blurs and tints through it. The PVR has no blur pass, so the mask's picture is drawn instead: the outside dimmed, the white outline,
 * and the night vision green inside. No texture, no VRAM. docs/HUD.md "Scope picture". */
#ifndef HALO_HUD_SCOPE_H
#define HALO_HUD_SCOPE_H

/* Box in HUD units (640x480), from the mask's black region (texels 63,8 .. 449,248 of 512x256, centred on 320,240). */
#define HUD_SCOPE_X0 127.0f
#define HUD_SCOPE_Y0 120.0f
#define HUD_SCOPE_X1 513.0f
#define HUD_SCOPE_Y1 360.0f
#define HUD_SCOPE_RADIUS 14.0f
#define HUD_SCOPE_OUTLINE 2.0f
#define HUD_SCOPE_SEGS 8                   /* arc segments per corner */

/* Colours: ARGB. The dim is a stand-in for the blurred, darker outside (a choice, not an OpenCE number); the green is the sniper screen
 * effect's tint (0, 1, 0) at 30 %. */
#define HUD_SCOPE_DIM_ARGB 0x9e000000u
#define HUD_SCOPE_OUTLINE_ARGB 0xd9ffffffu
#define HUD_SCOPE_GREEN_ARGB 0x4d1eff3cu

#define HUD_SCOPE_OUTSIDE_TRIS (8 + 4 * HUD_SCOPE_SEGS)
#define HUD_SCOPE_OUTLINE_TRIS (2 * 4 * (HUD_SCOPE_SEGS + 1))
#define HUD_SCOPE_FILL_TRIS (4 * (HUD_SCOPE_SEGS + 1))

typedef struct { float x[3], y[3]; } hud_scope_tri_t;
typedef struct {
    hud_scope_tri_t outside[HUD_SCOPE_OUTSIDE_TRIS];   /* the frame outside the box, out to full_x0..full_x1 by 0..480 */
    hud_scope_tri_t outline[HUD_SCOPE_OUTLINE_TRIS];   /* the white ring just inside the box edge */
    hud_scope_tri_t fill[HUD_SCOPE_FILL_TRIS];         /* the box interior (night vision green) */
} hud_scope_t;

/* Fills the three lists. full_x0 / full_x1: the screen's left and right edge in HUD units (widescreen reaches past 0..640). */
void hud_scope_build(hud_scope_t *out, float full_x0, float full_x1);

#endif

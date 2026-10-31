/* Scope pictures as flat primitives (Dreamcast departure, Emerald May's picks, 2026-10-24): the sniper's rounded box and the pistol's round spot.
 * Portable (no KOS): hud_game.c draws the triangles.
 * OpenCE: interface.c interface_draw_screen :567 hands the weapon's screen effect mask to rasterizer_xbox_screen_effect.c _rasterizer_screen_effect
 * :462, which blurs and tints through it. The masks are two channels: ALPHA the blur strength, RGB the picture of the window, 1 texel = 1 pixel at
 * 640x480, centred. sniper_scope_mask2 (512x256): black rounded rectangle texels 63,8 .. 449,248, corner radius 14, 2 px white ring outside it, grey
 * outside. pistol_scope_mask (256x256): black disc of radius 119, 2 px white ring outside it. The PVR has no blur pass, so the picture is drawn
 * instead: the outside dimmed, the white ring, and for the sniper the night vision green inside. No texture, no VRAM. docs/archive/feature/HUD.md "Scope pictures". */
#ifndef HALO_HUD_SCOPE_H
#define HALO_HUD_SCOPE_H

enum { HUD_SCOPE_SNIPER, HUD_SCOPE_PISTOL, HUD_SCOPE_SHAPES };

/* Window in HUD units (640x480): the OUTER edge of the white ring (the mask's black region grown by the ring), a rounded rectangle; the pistol's is
 * a circle (radius = half the size). outline: ring width, pulled in from the edge. */
typedef struct { float x0, y0, x1, y1, radius, outline; int segs; } hud_scope_shape_t;
extern const hud_scope_shape_t hud_scope_shapes[HUD_SCOPE_SHAPES];

/* Colours: ARGB. The dim is a stand-in for the blurred, darker outside (a choice, not an OpenCE number); the green is the sniper screen effect's
 * tint (0, 1, 0) at 30 %; the pistol's effect has none. */
#define HUD_SCOPE_DIM_ARGB 0x9e000000u
#define HUD_SCOPE_OUTLINE_ARGB 0xd9ffffffu
#define HUD_SCOPE_GREEN_ARGB 0x4d1eff3cu

#define HUD_SCOPE_MAX_SEGS 16
#define HUD_SCOPE_MAX_OUTSIDE (8 + 4 * HUD_SCOPE_MAX_SEGS)
#define HUD_SCOPE_MAX_OUTLINE (2 * 4 * (HUD_SCOPE_MAX_SEGS + 1))
#define HUD_SCOPE_MAX_FILL (4 * (HUD_SCOPE_MAX_SEGS + 1))

typedef struct { float x[3], y[3]; } hud_scope_tri_t;
typedef struct {
    int outside_count, outline_count, fill_count;
    hud_scope_tri_t outside[HUD_SCOPE_MAX_OUTSIDE];   /* the frame outside the window, out to full_x0..full_x1 by 0..480 */
    hud_scope_tri_t outline[HUD_SCOPE_MAX_OUTLINE];   /* the white ring just inside the window edge */
    hud_scope_tri_t fill[HUD_SCOPE_MAX_FILL];         /* the window interior (night vision green) */
} hud_scope_t;

/* Fills the three lists for a shape. full_x0 / full_x1: the screen's left and right edge in HUD units (widescreen reaches past 0..640). */
void hud_scope_build(hud_scope_t *out, int shape, float full_x0, float full_x1);

#endif

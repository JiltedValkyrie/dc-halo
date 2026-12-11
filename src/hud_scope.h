/* Scope pictures as flat primitives (Dreamcast departure, Emerald May's picks, 2026-10-24): the sniper's rounded box and the pistol's round spot.
 * Portable (no KOS): hud_game.c draws the strips.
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
#define HUD_SCOPE_MAX_RING (4 * (HUD_SCOPE_MAX_SEGS + 1))
#define HUD_SCOPE_MAX_OUTSIDE (2 * HUD_SCOPE_MAX_RING + 2 + 4 * 7)   /* two per ring point, the closing pair; at most 8 corner triangles of 3 (4 corners, 4 gaps) and 4 restarts */
#define HUD_SCOPE_MAX_OUTLINE (2 * HUD_SCOPE_MAX_RING + 2)
#define HUD_SCOPE_MAX_FILL (3 * HUD_SCOPE_MAX_RING)

/* Triangle strips whose triangles share their vertices exactly (#576): no vertex sits on another triangle's edge (a T-junction), no triangle is a long
 * hair-thin sliver, and no triangle repeats a vertex. The HUD headers cull nothing, so a zero-area triangle reaches the rasteriser as a line; the old
 * geometry sent every triangle as a, b, c, c, and those lines ran along the pistol circle's tangents across the screen. Emulators drop them.
 * *_end[i] is 1 on the last vertex of each strip. */
typedef struct {
    int outside_count, outline_count, fill_count;
    float outside[HUD_SCOPE_MAX_OUTSIDE][2];   /* the frame outside the window, out to full_x0..full_x1 by 0..480 */
    float outline[HUD_SCOPE_MAX_OUTLINE][2];   /* the white ring just inside the window edge */
    float fill[HUD_SCOPE_MAX_FILL][2];         /* the window interior (night vision green): one triangle a strip, a fan from the centre */
    unsigned char outside_end[HUD_SCOPE_MAX_OUTSIDE], outline_end[HUD_SCOPE_MAX_OUTLINE], fill_end[HUD_SCOPE_MAX_FILL];
} hud_scope_t;

/* Fills the three strips for a shape. full_x0 / full_x1: the screen's left and right edge in HUD units (widescreen reaches past 0..640). */
void hud_scope_build(hud_scope_t *out, int shape, float full_x0, float full_x1);

#endif

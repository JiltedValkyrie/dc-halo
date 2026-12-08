/* DREAMCAST MAGIC, the viewer's HUD panel and the picker's tab strip (slice 1g; user 2026-10-22: "I don't like all the text.... just make a menu with
 * dropdowns for which animation to play with a start/pause/reset button", "All these extra options should be HUD elements", "L+R+D-Pad is so dumb",
 * "the tabs for the models goes off the side of the menu... clip it and fade ramp"). Portable, host tested by tests/gallery_test.c; level.c draws it.
 *
 * THE PANEL is part of the HUD: a small block docked on screen with the model's name. The HUD toggle (SWITCH WEAPON, Y on DUAL STICK, or a VMU
 * button) shows and hides the whole of it; hidden, nothing is on screen. START moves the input FOCUS into the panel (the camera is idle while it has
 * it); B or START gives it back to the camera and the panel stays; START with the HUD hidden shows it and focuses it.
 * TABS (user 2026-10-24: "the DCM viewer menu is quite messy ... very tall ... tabs can help reduce height creep based on typed groups"): the rows are grouped into five tabs and only
 * the current tab's rows are on screen (at most 5), L / R (Q / E on a keyboard) switch tab: PLAY (ANIMATION, a dropdown of the model's animations; PLAY / PAUSE; RESET; STEP; SPEED),
 * VIEW (STICKS, BACKDROP, FLOOR, CAMERA: reset the pivot and lens), LIGHT (LIGHTS, KEY LIGHT, GLOW; the shadow is fixed, FOGGY HILL (HIGH), her ask 2026-10-26), MODEL (BUMP and DETAIL for the Halo 2 Chief, COLOUR where the model has
 * variants; a model with none of them shows no MODEL tab) and MORE (MUSIC when there is a second track, HELP: every control by the player's own bindings and the lens readout, MODELS).
 * With Cortana on show five more tabs sit after LIGHT: HALO, XYZ and INNER (her chest glow and inner light sliders, below), HEAD and HXYZ (a second glow
 * at her head); with an energy sword on show, SWORD, TIP and TINT (its bloom's sliders). */
#ifndef DCE_GALLERY_UI_H
#define DCE_GALLERY_UI_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>

#include "menu.h"   /* INPUT_* */
#include "jet_glow.h"   /* JET_GLOW_KNOBS: the JET GLOW rows below (GH_JG_ON .. GH_JG_SIZE) are read in this order */

enum {
    GUI_ROW_ANIM, GUI_ROW_PLAY, GUI_ROW_RESET,
    GUI_ROW_STEP, GUI_ROW_SPEED, GUI_ROW_STICKS, GUI_ROW_BACKDROP, GUI_ROW_LIGHTS, GUI_ROW_KEY, GUI_ROW_FLOOR, GUI_ROW_BUMP, GUI_ROW_DETAIL, GUI_ROW_COLOUR,
    GUI_ROW_MUSIC, GUI_ROW_CAMERA, GUI_ROW_HELP,
    GUI_ROW_MODELS, GUI_ROW_GLOW,
    GUI_ROW_HALO_FIRST, GUI_ROW_HALO_LAST = GUI_ROW_HALO_FIRST + 166, GUI_ROWS   /* the glow sliders (Cortana's, the sword's, the chip's), one row each (gallery_halo_sliders) */
};
enum { GUI_TAB_PLAY, GUI_TAB_VIEW, GUI_TAB_LIGHT, GUI_TAB_HALO, GUI_TAB_HALO_XYZ, GUI_TAB_INNER, GUI_TAB_HEAD, GUI_TAB_HEAD_XYZ, GUI_TAB_HIPS, GUI_TAB_HIPS_XYZ,
       GUI_TAB_HAND, GUI_TAB_HAND_XYZ, GUI_TAB_SHADE, GUI_TAB_BONE1, GUI_TAB_BONE2, GUI_TAB_BONE3, GUI_TAB_FACE, GUI_TAB_SWORD, GUI_TAB_TIP, GUI_TAB_TINT, GUI_TAB_ROT, GUI_TAB_TPOS, GUI_TAB_OSC, GUI_TAB_BRIDGE, GUI_TAB_PULSE, GUI_TAB_HOLO, GUI_TAB_READ, GUI_TAB_LAMPS, GUI_TAB_CARHD, GUI_TAB_CARHD2, GUI_TAB_CARHD3, GUI_TAB_CARTL, GUI_TAB_CARTL2, GUI_TAB_CARTL3, GUI_TAB_JETS,
       GUI_TAB_JG_GLOW, GUI_TAB_JG_SHAPE, GUI_TAB_JG_LOOK,   /* the JET GLOW knobs in three tabs (each 4 to 5 sliders) */
       GUI_TAB_CH_LIGHT, GUI_TAB_CH_L0, GUI_TAB_CH_ARM, GUI_TAB_CH_FX,   /* the CHIEF tuning room (docs/archive/graphics/CHIEF_TUNING_ROOM.md): the Chief's light, light 0's colour, armour and visor, reflection and wear */
       GUI_TAB_CHIP, GUI_TAB_CHIP_XYZ, GUI_TAB_MODEL,
       GUI_TAB_MORE, GUI_TABS };
static const char *const gallery_ui_tab_names[GUI_TABS] = { "PLAY", "VIEW", "LIGHT", "HALO", "XYZ", "INNER", "HEAD", "HXYZ", "HIPS", "PXYZ", "HAND", "HAXYZ",
                                                            "SHADE", "BONE1", "BONE2", "BONE3", "FACE", "SWORD", "TIP", "TINT", "ROT", "TPOS", "OSC", "BRIDGE", "PULSE", "HOLO", "READ", "LAMPS", "HEADLT", "HDCOL", "HDFADE", "TAILLT", "TLCOL", "TLSHP", "JETS", "JGLOW", "JGSHAP", "JGLOOK", "CHLIT", "CHL0", "CHARM", "CHFX", "CHIP", "CXYZ", "MODEL", "MORE" };   /* short; a strip wider than the panel scrolls (level.c gallery_hud_draw) */
#define GUI_DROPDOWN_ROWS 6   /* list rows shown at once; beyond them the list scrolls under a fade ramp */

/* ---- LIGHTS (user 2026-10-22: "a couple lights so the models with bump maps receive the light when turning them, not the camera") ----
 * KEY + FILL (the default): two distant coloured lights and an ambient, fixed in the WORLD, through the same two light vertex path the game's OBJECT LIGHTING
 * uses (level.c build_ctx with an objlight_lighting_t). The camera orbits and the model turns (STICKS: MODEL) under them. SUN: the single fixed grey sun
 * of before. Directions are as OpenCE stores them (the direction the light travels, objlight.h); the model looks along +x at the camera's start, whose
 * left is -y. The backdrop room is not lit by these (its bump light stays camera side, level.c bump_setup). */
enum { GALLERY_LIGHTS_KEY_FILL, GALLERY_LIGHTS_SUN, GALLERY_LIGHTS_KEY_SWEEP, GALLERY_LIGHTS_MODES };
static const char *const gallery_lights_names[GALLERY_LIGHTS_MODES] = { "KEY + FILL", "SUN", "KEY SWEEP" };
/* KEY + FILL and KEY SWEEP light the model with the key and the fill; the SUN is the old single light. KEY SWEEP is KEY + FILL with the key moving (below). */
#define GALLERY_LIGHTS_USE_KEY(mode) ((mode) != GALLERY_LIGHTS_SUN)
#define GALLERY_KEY_TO_LIGHT  { 0.55f, -0.45f, 0.70f }   /* front, camera left, above (not normalised here) */
#define GALLERY_FILL_TO_LIGHT { -0.20f, 0.90f, 0.20f }   /* camera right, a little behind and above */
static inline int gallery_lights_step(int mode, int dir) { return (mode + (dir < 0 ? GALLERY_LIGHTS_MODES - 1 : 1)) % GALLERY_LIGHTS_MODES; }

/* ---- GLOW (her ask 2026-10-26: "MAX BRIGHT WHITE, make it glow", to see the SH4DER effects clearly): LIGHT > GLOW, a viewer-only TEST toggle, never saved, NORMAL on
 * every visit. NORMAL is what the game draws. MAX WHITE: the energy sword's blades (SH4DER-CORE, level.c sh4der_part_vertices) white-hot with their structure kept:
 * the same tubes, blocker and pulse on the white-hot params (sh4der_blade_params_white: base lifted, the blocker's knot the brightest) and the white ramp, plus
 * the big bloom (sh4der_bloom_params_max: a huge tip disc; docs/archive/graphics/SH4DER_BLOOM.md), never a flat silhouette; the sword's point light on the holder white (1, 1, 1),
 * steady (no pulse), radius GALLERY_GLOW_SWORD_RADIUS (twice the light tag's 0.875 wu) at the game's gain; Cortana (CORTANA2) body level GALLERY_GLOW_CORTANA_BODY
 * (the game: 0.56 to 0.62 with her breath) and core GALLERY_GLOW_CORTANA_CORE (the game: 0.24 to 0.40), so her chest saturates at 1.0 and the texture (trim, flesh)
 * still shapes the rest. Departure for testing only: DREAMCAST MAGIC is not OpenCE, and nothing of it reaches a game (level.c resets it on entry and on exit). */
enum { GALLERY_GLOW_NORMAL, GALLERY_GLOW_MAX_WHITE, GALLERY_GLOWS };
static const char *const gallery_glow_names[GALLERY_GLOWS] = { "NORMAL", "MAX WHITE" };
#define GALLERY_GLOW_SWORD_RADIUS 1.75f    /* wu: the MAX WHITE sword light (the game's: 0.875, level.c SWORD_LIGHT_RADIUS) */
#define GALLERY_GLOW_CORTANA_BODY 0.85f    /* MAX WHITE: her level away from the core (a) */
#define GALLERY_GLOW_CORTANA_CORE 1.00f    /* MAX WHITE: the core's add (k): a + k = 1.85, so the level is 1.0 wherever the core weight is 0.15 or more */
static inline int gallery_glow_step(int glow, int dir) { return (glow + (dir < 0 ? GALLERY_GLOWS - 1 : 1)) % GALLERY_GLOWS; }

/* ---- The viewer's glow sliders (her asks after the gallery-2 and gallery-3 boots; viewer only, the game never reads them). Six tabs of at most 5 rows
 * (the panel stays short), each set shown only for its model.
 * Cortana (has_cortana): HALO: a round soft additive disc at her chest core facing the camera (level.c gallery_halo_draw, SH4DER-CORE's feathered disc):
 * BRIGHT its centre level, SIZE its radius (wu), FEATHER how soft its edge is (1, the default: soft from the centre, never a hard edge; 0: a hard edge),
 * DEPTH how far it is pulled toward the camera (wu), HUE the colour of the halo and of her light (saturation 0.6). XYZ: X / Y / Z its offset from the
 * core (her bind model space, wu) and DRAW: TEST (the default: depth tested against the world, so walls, the Chief and any opaque part hide it, while her
 * own translucent body never does, it writes no depth) or ON TOP (no depth test: over everything, for comparison). INNER: a point light inside her that lights her body (level.c
 * cortana2_part_vertices): LIGHT X / Y / Z its offset from the core, LEVEL, RANGE its radius. HEAD (BRIGHT SIZE FEATHER DEPTH HUE) and HXYZ (X Y Z ON TOP):
 * a second halo the same way, its X Y Z from the chest core in her bind space but carried by her head node (GALLERY_HALO_HEAD_NODE), so it moves with
 * her head when she is posed. HIPS / PXYZ: a third, X Y Z from her pelvis (bip01 pelvis, node 0) and carried by it. HAND / HAXYZ: one set for a halo
 * at each hand (bip01 l hand 35, r hand 36), X Y Z from each hand with Y (her left / right) mirrored for the right one. Each halo's values are one
 * block (GH_BRIGHT .. GH_TOP, at 0, GH_HEAD, GH_HIPS, GH_HAND). The node indices are read from her own tags (a10 characters\cortana\cortana and
 * b40 halo_enhanced: the same rig).
 * SHADE (her ask 2026-10-27, the viewer first): the camera as the blocker: each vertex of her glows by how squarely it faces the camera (n . v, her bind
 * normal against the camera in that vertex's node space), feathered to 0 at glancing edges, so she always reads lit. INTENSITY (0, the default: off),
 * HUE / SAT its colour, FEATHER the softness of the turn, SOLID the see-through parts too (a second additive pass of her alpha parts, untextured: the
 * PVR cannot raise a texel's own alpha in the pass that draws it). BONE1..3: twelve bone groups (HEAD, HAIR, TORSO, HIPS, L / R ARM, L / R HAND,
 * L / R LEG, L / R FOOT) switched on / off (her 41 nodes mapped in level.c cortana_shade_group).
 * The energy sword (has_sword, held or on show; level.c sh4der_bloom_draw / sh4der_part_vertices): SWORD: SIZE (x the whole bloom), BRIGHT (x the
 * ribbon), WIDTH (x the ribbon's width), LENGTH (the ribbon's tail past the tip, wu) and FEATHER (the ribbon's soft edge share; 0.86 is the game's).
 * TIP: TIP SIZE (x the tip disc), TIP BRIGHT (x its peak), FLARE (its side-on share). TINT: FADE (how far from the blade's base the blade fades in,
 * wu), HUE and TINT (0: the texture's blue-white, the game's; 1: the HUE). ROT: ROLL (the glow spun round the blade's axis), YAW and PITCH (the whole
 * glow tilted about the hilt), degrees. TPOS: TIP X / Y / Z, the tip glow moved off the blade tip (blade space, wu; it can sit anywhere, like a halo).
 * OSC: SPEED (x the glow's clock: the tubes, the knot, the pulse; 0 holds it), AMOUNT (the pulse's depth, sh4der_blade glow_amp), PULSES (a period),
 * DETAIL (ripples along the blade, sh4der_blade ripple_freq; the game's 0: none) and DEPTH (a ripple trough's darkness).
 * The Cortana data chip (has_chip: scenery\cortana_chip\cortana_chip, the model her chip stand and the cutscenes' chip use): CHIP: BRIGHT (the disc's centre
 * level), SIZE (its radius, wu), FEATHER (soft edge, 1 soft from the centre), DEPTH (pulled toward the camera, wu), HUE (blue at 230, as her chest). CXYZ:
 * X / Y / Z its offset from the chip's own bounds centre (model space, wu, +-0.5), and DRAW (TEST: depth tested, the default; ON TOP: over everything).
 * The same disc as her chest halo (level.c gallery_halo_draw, SH4DER-CORE's feathered disc, one 16-rim disc = 48 triangles). The game draws it only when
 * CHIP_HALO_IN_GAME is set in level.c (off until her numbers are picked); the viewer always shows it. Each change prints GALLERY SLIDERS on the serial line.
 * A machine whose texture animation reads its device (has_bridge: the a30 torpedo bridge's energy deck, function 'bridge power'): BRIDGE: DECK the
 * device position the viewer feeds it (1, the default: the deck fully lit, as in the game once it has slid out; the fade runs 0 below 0.5), ENERGY x
 * its device-driven values (1: the game's), HUE and TINT (a colour over the texture's; 0: the game's). PULSE: test knobs with no CE counterpart in
 * the drawn layer (the deck's record only fades; CE's motion is in its three 'bridge energy pulse' layers, which the port does not draw): SPEED and
 * AMOUNT a sine on the gain, FLOW a scroll of the texture, PHASE the sine's offset (0 AMOUNT and FLOW: the game's look). The viewer does not slide the
 * deck's geometry (it draws the model as it is).
 * The defaults are her own tuned values (the sword and the bridge from her gallery-7 readouts; the sword's rows are the game's sword too, level.c
 * sh4der_tuning; the bridge's stay the viewer's; Cortana's); LEFT / RIGHT steps a value (DRAW toggles), A sets it back; every change
 * prints the values on the serial log (GALLERY SLIDERS ...) and while one of these tabs is open small lines above the panel show them all
 * (gallery_halo_readout), so a screenshot carries them. One array (level.c gallery_halo[GALLERY_HALO_SLIDERS], defaults on every visit, never saved): a
 * per-model copy later is one memcpy. ---- */
/* A halo's block (GH_BRIGHT .. GH_TOP, GALLERY_HALO_BLOCK values): the chest's at 0 (then its inner light), the head's at GH_HEAD; gallery_halo_draw
 * reads either through a pointer to its block. */
enum { GH_BRIGHT, GH_SIZE, GH_FEATHER, GH_DEPTH, GH_HUE, GH_X, GH_Y, GH_Z, GH_TOP, GALLERY_HALO_BLOCK, GH_LX = GALLERY_HALO_BLOCK, GH_LY, GH_LZ, GH_LEVEL, GH_RANGE,
       GH_HEAD, GH_H_X = GH_HEAD + GH_X, GH_H_END = GH_HEAD + GALLERY_HALO_BLOCK,
       GH_HIPS = GH_H_END, GH_HIPS_X = GH_HIPS + GH_X, GH_HIPS_END = GH_HIPS + GALLERY_HALO_BLOCK,
       GH_HAND = GH_HIPS_END, GH_HAND_X = GH_HAND + GH_X, GH_HAND_END = GH_HAND + GALLERY_HALO_BLOCK,
       GH_SH_INT = GH_HAND_END, GH_SH_HUE, GH_SH_SAT, GH_SH_FEATHER, GH_SH_SOLID, GH_SH_B0, GH_SH_END = GH_SH_B0 + 12,
       GH_FACE = GH_SH_END, GH_S_SIZE, GH_S_BRIGHT, GH_S_WIDTH, GH_S_LENGTH, GH_S_FEATHER, GH_T_SIZE, GH_T_BRIGHT, GH_T_FLARE, GH_C_FADE, GH_C_HUE, GH_C_TINT,
       GH_R_ROLL, GH_R_YAW, GH_R_PITCH, GH_P_X, GH_P_Y, GH_P_Z, GH_O_SPEED, GH_O_AMOUNT, GH_O_PULSES, GH_O_DETAIL, GH_O_DEPTH,
       GH_B_DECK, GH_B_ENERGY, GH_B_HUE, GH_B_TINT, GH_B_CE, GH_B_SPEED, GH_B_AMOUNT, GH_B_FLOW, GH_B_PHASE,
       GH_HL_BASE, GH_HL_GLOW, GH_HL_BAND, GH_HL_BAND_LV, GH_HL_BAND_SP, GH_HL_READ, GH_HL_READ_LV, GH_HL_READ_SP,
       GH_LP_FLARE_SIZE, GH_LP_FLARE_LV, GH_LP_CAR_SIZE, GH_LP_CAR_LV, GH_LP_HALO_LV,
       /* HEADLT / TAILLT (her ask 2026-10-30: the Warthog halos): the head and tail light halos each on their own (level.c vlight_*; CAR SIZE / CAR LV stay the master multipliers) */
       GH_VH_ON, GH_VH_MODE, GH_VH_SIZE, GH_VH_LV, GH_VH_ALPHA, GH_VH_FEATHER, GH_VH_R, GH_VH_G, GH_VH_B, GH_VH_NEAR, GH_VH_FAR, GH_VH_RIM, GH_VH_SPOT, GH_VH_SPOT_LV,
       GH_VT_ON, GH_VT_SIZE, GH_VT_LV, GH_VT_ALPHA, GH_VT_FEATHER, GH_VT_R, GH_VT_G, GH_VT_B, GH_VT_NEAR, GH_VT_FAR, GH_VT_RIM,
       GH_PJ_SOFT, GH_PJ_ALPHA, GH_PJ_VOL,   /* JETS (her ask 2026-10-30, the Pelican jets): the facing fade strength and the colour scale of the additive parts that fade when parallel (level.c facing_fade_vertices) */   /* LAMPS: x the game's lens flares, vehicle light halos, placement halos (level.c lamp_knob) */   /* HOLO: the holo displays' passes (level.c holo_knob) */
       /* JET GLOW (docs/archive/graphics/JET_GLOW.md; src/jet_glow.h, the order jet_glow_from_knobs reads): the procedural plume (the new look; VOLUMES above is the old one) */
       GH_JG_ON, GH_JG_OPAC, GH_JG_CORE, GH_JG_SIZE, GH_JG_LEN,   /* JG GLOW tab */
       GH_JG_SOFTNESS, GH_JG_TR, GH_JG_TG, GH_JG_TB,   /* JG SHAPE tab */
       GH_JG_KEYG, GH_JG_KEYGAMMA, GH_JG_STREAK, GH_JG_SPEED,   /* JG LOOK tab (the 13 knobs: GH_JG_ON + JET_GLOW_KNOBS is the next slot) */
       /* CHIEF tuning room (docs/archive/graphics/CHIEF_TUNING_ROOM.md; level.c chief_knob): the Chief's object light and colour, read in the game while the tuners are live (DEBUG INFO) and in the viewer. The defaults are today's values. */
       GH_CH_ROOM, GH_CH_GAIN, GH_CH_AMB, GH_CH_L1, GH_CH_PTL,   /* CHLIT tab: a room's light sample (viewer only), OBJ LIGHT GAIN, ambient x, light 1 x, the cutscene POINT LIGHTS (WORLD_LOOK #4) */
       GH_CH_L0R, GH_CH_L0G, GH_CH_L0B,   /* CHL0 tab: light 0's colour x */
       GH_CH_TR, GH_CH_TG, GH_CH_TB, GH_CH_VISOR,   /* CHARM tab: the armour parts' vertex colour x, the visor's x */
       GH_CH_REFL, GH_CH_WEAR,   /* CHFX tab: the armour reflection pass x, the ARMOUR DETAIL layer on / off */
       GH_CHIP,GH_CHIP_X = GH_CHIP + GH_X, GH_CHIP_END = GH_CHIP + GALLERY_HALO_BLOCK,   /* the chip's halo block (GH_BRIGHT .. GH_TOP, as the chest's) */
       GALLERY_HALO_SLIDERS = GH_CHIP_END };
/* HALO, XYZ, INNER, HEAD, HXYZ, HIPS, PXYZ, HAND, HAXYZ, SHADE, BONE1, BONE2, BONE3, FACE, SWORD, TIP, TINT, ROT, TPOS, OSC, BRIDGE, PULSE, CHIP, CXYZ: their
 * first slider (each runs to the next) */
static const uint8_t gallery_halo_tab_first[42] = { GH_BRIGHT, GH_X, GH_LX, GH_HEAD, GH_H_X, GH_HIPS, GH_HIPS_X, GH_HAND, GH_HAND_X, GH_SH_INT, GH_SH_B0,
                                                    GH_SH_B0 + 4, GH_SH_B0 + 8, GH_FACE, GH_S_SIZE, GH_T_SIZE, GH_C_FADE, GH_R_ROLL, GH_P_X, GH_O_SPEED, GH_B_DECK,
                                                    GH_B_SPEED, GH_HL_BASE, GH_HL_READ, GH_LP_FLARE_SIZE, GH_VH_ON, GH_VH_FEATHER, GH_VH_FAR, GH_VT_ON, GH_VT_R, GH_VT_RIM, GH_PJ_SOFT,
                                                    GH_JG_ON, GH_JG_SOFTNESS, GH_JG_KEYG, GH_CH_ROOM, GH_CH_L0R, GH_CH_TR, GH_CH_REFL, GH_CHIP, GH_CHIP_X, GALLERY_HALO_SLIDERS };
/* SHADE's bone groups, in slider order (level.c cortana_shade_group maps her 41 nodes onto them) */
/* SHADE's distance fade (her ask 2026-10-27: 'only shows up when she's up close', and it costs nothing beyond): full within NEAR of the camera, 0 from
 * FAR on (smoothstep between, camera to her chest core); at 0 the per-vertex work and the SOLID pass are skipped. wu. */
#define GALLERY_SHADE_FADE_NEAR 0.6f   /* her 'Try 1 wu' (2026-10-27): gone at 1.0 */
#define GALLERY_SHADE_FADE_FAR 1.0f
enum { SHG_HEAD, SHG_HAIR, SHG_TORSO, SHG_HIPS, SHG_LARM, SHG_RARM, SHG_LHAND, SHG_RHAND, SHG_LLEG, SHG_RLEG, SHG_LFOOT, SHG_RFOOT, SHG_COUNT };
enum { GS_NUMBER, GS_WRAPS, GS_ON_OFF, GS_TOGGLE, GS_FACE };   /* GS_ON_OFF: a halo's DRAW (TEST / ON TOP); GS_TOGGLE: ON / OFF; GS_FACE: FEATHER / ORIGINAL */
typedef struct { const char *label; float def, step, lo, hi; int kind; } gallery_slider_t;
/* The defaults are her own final presets (2026-10-27, her readout of the gallery-8 image, DRAW TEST for all four halos): the chest, head, hips and hands
 * halos, her inner light and SHADE. */
static const gallery_slider_t gallery_halo_sliders[GALLERY_HALO_SLIDERS] = {
    { "BRIGHT", 0.35f, 0.05f, 0.0f, 2.0f, GS_NUMBER },
    { "SIZE", 0.030f, 0.005f, 0.005f, 0.40f, GS_NUMBER },
    { "FEATHER", 0.6f, 0.1f, 0.0f, 1.0f, GS_NUMBER },
    { "DEPTH", 0.0f, 0.005f, 0.0f, 0.20f, GS_NUMBER },
    { "HUE", 230.0f, 10.0f, 0.0f, 360.0f, GS_WRAPS },
    { "X", 0.0f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "Y", 0.0f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "Z", 0.0f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "DRAW", 0.0f, 1.0f, 0.0f, 1.0f, GS_ON_OFF },   /* 0 DEPTH TEST (the default), 1 ON TOP */
    { "LIGHT X", 0.0f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "LIGHT Y", 0.0f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "LIGHT Z", 0.025f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "LEVEL", 0.15f, 0.05f, 0.0f, 2.0f, GS_NUMBER },
    { "RANGE", 0.09f, 0.01f, 0.02f, 0.50f, GS_NUMBER },
    { "BRIGHT", 0.60f, 0.05f, 0.0f, 2.0f, GS_NUMBER },   /* the head's: X Y Z from the chest core, carried by her head node */
    { "SIZE", 0.010f, 0.005f, 0.005f, 0.40f, GS_NUMBER },
    { "FEATHER", 1.0f, 0.1f, 0.0f, 1.0f, GS_NUMBER },
    { "DEPTH", 0.015f, 0.005f, 0.0f, 0.20f, GS_NUMBER },
    { "HUE", 240.0f, 10.0f, 0.0f, 360.0f, GS_WRAPS },
    { "X", 0.0f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "Y", 0.0f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "Z", 0.030f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "DRAW", 0.0f, 1.0f, 0.0f, 1.0f, GS_ON_OFF },   /* 0 DEPTH TEST (the default), 1 ON TOP */
    { "BRIGHT", 0.30f, 0.05f, 0.0f, 2.0f, GS_NUMBER },   /* the hips': X Y Z from her pelvis, carried by it */
    { "SIZE", 0.020f, 0.005f, 0.005f, 0.40f, GS_NUMBER },
    { "FEATHER", 1.0f, 0.1f, 0.0f, 1.0f, GS_NUMBER },
    { "DEPTH", 0.040f, 0.005f, 0.0f, 0.20f, GS_NUMBER },
    { "HUE", 260.0f, 10.0f, 0.0f, 360.0f, GS_WRAPS },
    { "X", 0.0f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "Y", 0.0f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "Z", 0.0f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "DRAW", 0.0f, 1.0f, 0.0f, 1.0f, GS_ON_OFF },   /* 0 DEPTH TEST (the default), 1 ON TOP */
    { "BRIGHT", 0.40f, 0.05f, 0.0f, 2.0f, GS_NUMBER },   /* both hands': X Y Z from each hand (Y mirrored for the right) */
    { "SIZE", 0.005f, 0.0025f, 0.0025f, 0.40f, GS_NUMBER },
    { "FEATHER", 1.0f, 0.1f, 0.0f, 1.0f, GS_NUMBER },
    { "DEPTH", 0.020f, 0.005f, 0.0f, 0.20f, GS_NUMBER },
    { "HUE", 240.0f, 10.0f, 0.0f, 360.0f, GS_WRAPS },
    { "X", 0.0f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "Y", 0.0f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "Z", 0.0f, 0.005f, -0.20f, 0.20f, GS_NUMBER },
    { "DRAW", 0.0f, 1.0f, 0.0f, 1.0f, GS_ON_OFF },   /* 0 DEPTH TEST (the default), 1 ON TOP */
    { "INTENSITY", 0.90f, 0.05f, 0.0f, 2.0f, GS_NUMBER },   /* SHADE (her ask 2026-10-27): the camera-facing glow; 0: off (her final look: 0.90) */
    { "HUE", 250.0f, 10.0f, 0.0f, 360.0f, GS_WRAPS },
    { "SAT", 1.0f, 0.1f, 0.0f, 1.0f, GS_NUMBER },
    { "FEATHER", 1.0f, 0.05f, 0.05f, 1.0f, GS_NUMBER },   /* how soft the turn from facing to glancing is */
    { "SOLID", 0.25f, 0.05f, 0.0f, 1.0f, GS_NUMBER },   /* the see-through parts lit too (a second additive pass of her alpha parts); 0: off */
    { "HEAD", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },   /* the bone groups SHADE lights (SHG_*), all on */
    { "HAIR", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },
    { "TORSO", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },
    { "HIPS", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },
    { "L ARM", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },
    { "R ARM", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },
    { "L HAND", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },
    { "R HAND", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },
    { "L LEG", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },
    { "R LEG", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },
    { "L FOOT", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },
    { "R FOOT", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },
    { "FACE", 0.0f, 1.0f, 0.0f, 1.0f, GS_FACE },   /* 0 FEATHER (the shipping face, the default), 1 ORIGINAL (the old flat look, for comparison) */
    { "SIZE", 1.00f, 0.1f, 0.2f, 3.0f, GS_NUMBER },   /* the sword's: her tuned values (gallery-15 readout 2026-10-30: size, tip, fade, hue, oscillation) (gallery-7 readout), the GAME's too (her yes 2026-10-27, level.c sh4der_tuning); the library's base in the comments */
    { "BRIGHT", 0.30f, 0.1f, 0.0f, 3.0f, GS_NUMBER },   /* library 1 */
    { "WIDTH", 1.10f, 0.1f, 0.2f, 3.0f, GS_NUMBER },   /* library 1 */
    { "LENGTH", 0.12f, 0.01f, 0.01f, 0.50f, GS_NUMBER },   /* library 0.10 */
    { "FEATHER", 1.0f, 0.05f, 0.0f, 1.0f, GS_NUMBER },   /* library 0.86 */
    { "TIP SIZE", 0.40f, 0.1f, 0.1f, 3.0f, GS_NUMBER },   /* library 1 */
    { "TIP BRIGHT", 1.20f, 0.1f, 0.0f, 3.0f, GS_NUMBER },   /* library 1 */
    { "FLARE", 0.70f, 0.05f, 0.0f, 1.0f, GS_NUMBER },   /* library 0.15 */
    { "FADE", 0.135f, 0.005f, 0.005f, 0.40f, GS_NUMBER },   /* library 0.065 */
    { "HUE", 210.0f, 10.0f, 0.0f, 360.0f, GS_WRAPS },
    { "TINT", 1.0f, 0.1f, 0.0f, 1.0f, GS_NUMBER },   /* library 0: the texture's own ramp */
    { "ROLL", 0.0f, 15.0f, 0.0f, 360.0f, GS_WRAPS },   /* degrees round the blade's axis */
    { "YAW", 0.0f, 5.0f, -90.0f, 90.0f, GS_NUMBER },   /* degrees, the whole glow about the hilt */
    { "PITCH", 0.0f, 5.0f, -90.0f, 90.0f, GS_NUMBER },
    { "TIP X", 0.0f, 0.01f, -0.40f, 0.40f, GS_NUMBER },   /* the tip glow's offset from the blade tip (wu, the blade's space: X along it) */
    { "TIP Y", 0.0f, 0.01f, -0.40f, 0.40f, GS_NUMBER },
    { "TIP Z", 0.0f, 0.01f, -0.40f, 0.40f, GS_NUMBER },
    { "SPEED", 2.30f, 0.1f, 0.0f, 4.0f, GS_NUMBER },   /* x the glow's clock (0 holds it); library 1 */
    { "AMOUNT", 0.20f, 0.05f, 0.0f, 1.0f, GS_NUMBER },   /* the pulse's depth (sh4der_blade glow_amp; library 0.45) */
    { "PULSES", 8.0f, 1.0f, 1.0f, 8.0f, GS_NUMBER },   /* pulses a 6.4 s period (library 2) */
    { "DETAIL", 2.0f, 1.0f, 0.0f, 16.0f, GS_NUMBER },   /* ripples along the blade (sh4der_blade ripple_freq; library 0: none) */
    { "DEPTH", 0.50f, 0.1f, 0.0f, 1.0f, GS_NUMBER },   /* how dark a ripple's trough is */
    { "DECK", 1.0f, 0.05f, 0.0f, 1.0f, GS_NUMBER },   /* the bridge's: her tuned values (gallery-7 readout), the GAME's too (level.c sh4der_knobs); DECK: the viewer only (the game's deck is its machine) */
    { "ENERGY", 2.30f, 0.1f, 0.0f, 3.0f, GS_NUMBER },   /* x the deck's function values (CE: 1) */
    { "HUE", 150.0f, 10.0f, 0.0f, 360.0f, GS_WRAPS },
    { "TINT", 1.0f, 0.1f, 0.0f, 1.0f, GS_NUMBER },   /* 0: the texture's own colour (CE) */
    { "CE PULSE", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },   /* the shader's three real 'bridge energy pulse' layers (the extra layer table); ON, as in the game (her approval 2026-10-27) */
    { "SPEED", 1.20f, 0.1f, 0.0f, 4.0f, GS_NUMBER },   /* the test pulse, cycles a second */
    { "AMOUNT", 0.35f, 0.05f, 0.0f, 1.0f, GS_NUMBER },   /* its depth (0: no pulse, as CE) */
    { "FLOW", 0.0f, 0.05f, -2.0f, 2.0f, GS_NUMBER },   /* the texture's scroll, widths a second (0: none) */
    { "PHASE", 0.35f, 0.05f, 0.0f, 1.0f, GS_WRAPS },   /* the pulse's offset, in cycles */
    /* HOLO (her ask 2026-10-30, c10's displays showed a waving band of vertical stripes): the passes of a holo display's shader (shader_transparent_generic, additive: readout x face alpha
     * + face x band, level.c shader_is_holo). OpenCE multiplies the band and the readout into the face in the stage combiners; the PVR cannot, so the port draws the face (BASE) and may ADD the
     * band and the readout as layers of their own, unmasked: BAND and READOUT default OFF, the game's too (the added band was the stripes). LEVEL x the layer's brightness, SPEED x its slide. */
    { "BASE", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },   /* the face (map 1, the glyphs) */
    { "GLOW", 1.0f, 0.05f, 0.0f, 2.0f, GS_NUMBER },   /* the face's own level (HOLO_SCREEN_GLOW, 1.0: OpenCE's) */
    { "BAND", 0.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },   /* the sliding stripes layer (u slide, 10 s) */
    { "BAND LV", 1.0f, 0.1f, 0.0f, 2.0f, GS_NUMBER },
    { "BAND SPD", 1.0f, 0.1f, -4.0f, 4.0f, GS_NUMBER },   /* x the u slide (0 holds it) */
    { "READOUT", 0.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },   /* the scrolling readout layer (v slide, 0.25 s) */
    { "READ LV", 1.0f, 0.1f, 0.0f, 2.0f, GS_NUMBER },
    { "READ SPD", 1.0f, 0.1f, -4.0f, 4.0f, GS_NUMBER },   /* x the v slide */
    /* LAMPS (her ask 2026-10-30): live multipliers of the game's own lamp glows, read by the game while DEBUG INFO is on (level.c lamp_knob); 1 = the game's values */
    { "FLARE SIZE", 1.0f, 0.1f, 0.0f, 3.0f, GS_NUMBER },   /* the placed lamps' lens flares: x their radius */
    { "FLARE LV", 1.0f, 0.1f, 0.0f, 3.0f, GS_NUMBER },     /* x their brightness */
    { "CAR SIZE", 1.0f, 0.1f, 0.0f, 3.0f, GS_NUMBER },     /* the vehicles' head and tail light halos: x their size */
    { "CAR LV", 1.0f, 0.1f, 0.0f, 3.0f, GS_NUMBER },       /* x their brightness */
    { "HALO LV", 1.0f, 0.1f, 0.0f, 3.0f, GS_NUMBER },      /* the map editor's placement halos: x their brightness */
    /* HEADLT (her ask 2026-10-30): the headlight halos, the game's values by default (level.c VLIGHT_HEAD_*, ligh `headlights` colour); the game reads them while DEBUG INFO is on */
    { "HEAD ON", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },
    { "VIEW LIGHTS", 3.0f, 1.0f, 0.0f, 3.0f, GS_WRAPS },   /* viewer only: 0 headlights, 1 brake, 2 reverse, 3 all (the port lights the same tail lamps for brake and reverse) */
    { "SIZE", 0.60f, 0.1f, 0.0f, 6.0f, GS_NUMBER },       /* x VLIGHT_HALF (0.12 wu + 0.012 wu a wu of depth); her new setting (#174, 2026-11-08; was 1.5, the gallery-15 pick) */
    { "LEVEL", 1.30f, 0.05f, 0.0f, 3.0f, GS_NUMBER },   /* #174: was 1.75 */
    { "ALPHA", 1.0f, 0.05f, 0.0f, 1.0f, GS_NUMBER },      /* additive: the colour scale */
    { "SOFTNESS", 0.90f, 0.05f, 0.0f, 1.0f, GS_NUMBER },  /* the disc's feather: 1 soft from the centre, 0 a hard edge (#174: was 0.85) */
    { "RED", 1.0f, 0.05f, 0.0f, 1.0f, GS_NUMBER },        /* bright halogen amber (her ask 2026-10-30), drawn flat: no white-hot core */
    { "GREEN", 0.70f, 0.05f, 0.0f, 1.0f, GS_NUMBER },   /* #174: was 0.50 */
    { "BLUE", 0.45f, 0.05f, 0.0f, 1.0f, GS_NUMBER },   /* #174: was 0.10 */
    { "FADE NEAR", 5.0f, 0.5f, 0.0f, 100.0f, GS_NUMBER }, /* wu: full brightness up to here */
    { "FADE FAR", 10.0f, 0.5f, 0.5f, 120.0f, GS_NUMBER }, /* wu: gone from here */
    { "SHAPE", 7.0f, 1.0f, 3.0f, 12.0f, GS_NUMBER },      /* rim points: 3 a triangle, 4 a diamond, 6 the game's, 12 a round disc */
    { "SPOT ON", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },     /* the headlight's spot on the world (game only: the viewer has no world to light) */
    { "SPOT LV", 1.0f, 0.05f, 0.0f, 3.0f, GS_NUMBER },
    /* TAILLT: the brake / tail light halos (VLIGHT_TAIL_*, ligh `taillights` colour) */
    { "TAIL ON", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },
    { "SIZE", 0.60f, 0.1f, 0.0f, 6.0f, GS_NUMBER },       /* her new setting (#174, 2026-11-08; was 1.2, the gallery-15 pick) */
    { "LEVEL", 1.0f, 0.05f, 0.0f, 3.0f, GS_NUMBER },
    { "ALPHA", 1.0f, 0.05f, 0.0f, 1.0f, GS_NUMBER },
    { "SOFTNESS", 0.90f, 0.05f, 0.0f, 1.0f, GS_NUMBER },
    { "RED", 1.0f, 0.05f, 0.0f, 1.0f, GS_NUMBER },        /* red, drawn flat */
    { "GREEN", 0.0f, 0.05f, 0.0f, 1.0f, GS_NUMBER },
    { "BLUE", 0.0f, 0.05f, 0.0f, 1.0f, GS_NUMBER },
    { "FADE NEAR", 4.5f, 0.5f, 0.0f, 100.0f, GS_NUMBER },
    { "FADE FAR", 50.0f, 1.0f, 0.5f, 120.0f, GS_NUMBER },
    { "SHAPE", 6.0f, 1.0f, 3.0f, 12.0f, GS_NUMBER },
    /* JETS (her ask 2026-10-30): SOFT 1 = OpenCE's fade when parallel (|N.V|), 0 off (the old solid planks), 2 a tighter core; ALPHA x the colour */
    { "SOFT", 1.0f, 0.1f, 0.0f, 3.0f, GS_NUMBER },
    { "ALPHA", 1.0f, 0.05f, 0.0f, 3.0f, GS_NUMBER },
    { "VOLUMES", 0.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },   /* FADE MODE: 0 JETS ONLY (the Pelican / fighterbomber jets), 1 ALL VOLUMES (+ the light cones, teleport rings, beams, holo volumes, spotlights); her "show me first" 2026-10-30 */
    /* JET GLOW (her go 2026-10-30; the look is parity's signed-off Xbox reading, docs/archive/graphics/JET_GLOW.md): the defaults are jet_glow_defaults (src/jet_glow.c). Written in the order jet_glow_from_knobs reads. */
    /* JG GLOW tab: the glow on or off, its level, core and size */
    { "GLOW", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },   /* ON / OFF: the procedural plume (the old VOLUMES look is the fade path above) */
    { "OPACITY", 0.85f, 0.05f, 0.0f, 1.0f, GS_NUMBER },   /* the glow's alpha, 0 to 1 (Gouache 2026-11-08, variant E) */
    { "CORE", 0.6f, 0.05f, 0.0f, 1.0f, GS_NUMBER },   /* how far the centre goes white (0 = the edge colour only) */
    { "SIZE", 1.0f, 0.05f, 0.25f, 4.0f, GS_NUMBER },   /* the plume's radius, x */
    { "LENGTH", 1.0f, 0.05f, 0.25f, 4.0f, GS_NUMBER },   /* the plume's length, x */
    /* JG SHAPE tab: the falloff and the tint */
    { "SOFTNESS", 0.5f, 0.1f, 0.5f, 4.0f, GS_NUMBER },   /* the falloff along the plume (higher = the fade starts nearer the nozzle; Gouache 2026-11-08, variant E: 0.5) */
    { "TINT R", 1.0f, 0.05f, 0.0f, 2.0f, GS_NUMBER },   /* colour multiplier, red */
    { "TINT G", 1.0f, 0.05f, 0.0f, 2.0f, GS_NUMBER },   /* colour multiplier, green */
    { "TINT B", 1.0f, 0.05f, 0.0f, 2.0f, GS_NUMBER },   /* colour multiplier, blue */
    /* JG LOOK tab: the key colour, the streak and the shimmer */
    { "KEY GAIN", 1.0f, 0.05f, 0.25f, 4.0f, GS_NUMBER },   /* pushes the key level up (above 1) or crushes it down (below 1) */
    { "KEY GAMMA", 1.0f, 0.05f, 0.5f, 3.0f, GS_NUMBER },   /* above 1 crushes the mids dark, below 1 lifts them */
    { "STREAK", 0.0f, 0.05f, 0.0f, 1.0f, GS_NUMBER },   /* faint vertical streak across the plume (0 = off) */
    { "SHIMMER", 1.0f, 0.1f, 0.0f, 4.0f, GS_NUMBER },   /* the shimmer clock, x (0 holds still) */
    /* CHIEF (docs/archive/graphics/CHIEF_TUNING_ROOM.md): every default is today's value, so the tab changes nothing until a knob moves. */
    { "ROOM", 0.0f, 1.0f, 0.0f, 4.0f, GS_NUMBER },   /* the light the viewer's Chief takes: 0 the viewer's own, 1 x20 bridge, 2 a30 bridge, 3 a10 cryo, 4 x30 lifepod (the grid sample there; the game uses the room it is in) */
    { "OBJ LIGHT GAIN", 1.6f, 0.05f, 1.0f, 2.5f, GS_NUMBER },   /* level.c OBJ_LIGHT_GAIN, the Chief only */
    { "AMBIENT X", 1.0f, 0.05f, 0.5f, 2.0f, GS_NUMBER },   /* the ambient term, x */
    { "LIGHT 1 X", 1.0f, 0.05f, 0.5f, 2.0f, GS_NUMBER },   /* distant light 1, x */
    { "POINT LIGHTS", 0.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },   /* the placed point lights on the characters in a baked cutscene at ROOM LIGHT (OpenCE always runs them, level.c cine_point_lights): OFF = today */
    { "LIGHT 0 R", 1.0f, 0.05f, 0.5f, 1.5f, GS_NUMBER },   /* distant light 0's colour, red x */
    { "LIGHT 0 G", 1.0f, 0.05f, 0.5f, 1.5f, GS_NUMBER },
    { "LIGHT 0 B", 1.0f, 0.05f, 0.5f, 1.5f, GS_NUMBER },
    { "TINT R", 1.0f, 0.02f, 0.7f, 1.3f, GS_NUMBER },   /* the armour parts' colour, red x (a part, not a region: the plates and the undersuit share one map) */
    { "TINT G", 1.0f, 0.02f, 0.7f, 1.3f, GS_NUMBER },
    { "TINT B", 1.0f, 0.02f, 0.7f, 1.3f, GS_NUMBER },
    { "VISOR X", 1.0f, 0.05f, 0.5f, 1.5f, GS_NUMBER },   /* the visor part's colour, x */
    { "REFLECTION X", 1.35f, 0.05f, 0.0f, 1.5f, GS_NUMBER },   /* the Chief's reflection tint alpha, x (the 0.5 baked into the colour map stays; the per pixel pass is alpha x this - 0.5). Her approved look 2026-10-31: 1.35, the default of the viewer AND of every baked scene */
    { "WEAR", 1.0f, 1.0f, 0.0f, 1.0f, GS_TOGGLE },   /* the ARMOUR DETAIL layer: ON / OFF */
    /* CHIP (her ask 2026-10-28): the Cortana data chip (scenery\cortana_chip\cortana_chip) gets the same disc as her chest halo, centred on the chip's own
     * bounds (chip_halo_draw, level.c). Viewer defaults are a starting guess for her to tune; the GAME draws it only when CHIP_HALO_IN_GAME is set (off). */
    { "BRIGHT", 0.40f, 0.05f, 0.0f, 2.0f, GS_NUMBER },   /* the disc's centre level */
    { "SIZE", 0.040f, 0.005f, 0.005f, 0.60f, GS_NUMBER },   /* its radius, wu (the chip's scale, times the placement's) */
    { "FEATHER", 0.6f, 0.1f, 0.0f, 1.0f, GS_NUMBER },   /* soft edge (1 soft from the centre, 0 hard) */
    { "DEPTH", 0.0f, 0.005f, 0.0f, 0.20f, GS_NUMBER },   /* how far it is pulled toward the camera, wu */
    { "HUE", 230.0f, 10.0f, 0.0f, 360.0f, GS_WRAPS },   /* blue, as her chest halo */
    { "X", 0.0f, 0.01f, -0.50f, 0.50f, GS_NUMBER },   /* offset from the chip's bounds centre, wu (its own model space) */
    { "Y", 0.0f, 0.01f, -0.50f, 0.50f, GS_NUMBER },
    { "Z", 0.0f, 0.01f, -0.50f, 0.50f, GS_NUMBER },
    { "DRAW", 0.0f, 1.0f, 0.0f, 1.0f, GS_ON_OFF },   /* 0 DEPTH TEST (the default), 1 ON TOP */
};
_Static_assert(GUI_ROW_HALO_LAST - GUI_ROW_HALO_FIRST + 1 == GALLERY_HALO_SLIDERS, "one row a slider");
_Static_assert(GH_CH_ROOM - GH_JG_ON == JET_GLOW_KNOBS, "the JET GLOW rows are the knobs jet_glow_from_knobs reads");
static inline void gallery_halo_defaults(float v[GALLERY_HALO_SLIDERS]) {
    for (int i = 0; i < GALLERY_HALO_SLIDERS; i++) v[i] = gallery_halo_sliders[i].def;
}
/* One step of slider id: dir -1 / +1, clamped to its range (HUE wraps round 360, DRAW toggles); dir 0 sets the default. */
static inline float gallery_halo_step(int id, float v, int dir) {
    const gallery_slider_t *s = &gallery_halo_sliders[id];
    if (!dir) return s->def;
    if (s->kind == GS_ON_OFF || s->kind == GS_TOGGLE || s->kind == GS_FACE) return v > 0.5f ? 0.0f : 1.0f;
    v += (float)dir * s->step;
    if (s->kind == GS_WRAPS) {
        while (v >= s->hi) v -= s->hi;
        while (v < s->lo) v += s->hi;
        return v;
    }
    return v < s->lo ? s->lo : v > s->hi ? s->hi : v;
}
/* The values on compact lines (her ask: she reads screenshots, not the serial log), each under 100 characters: lines 0..4 Cortana's (the chest halo,
 * her inner light, the head, hips and hands halos), 5 her SHADE, 6 and 7 the sword's, 8 the bridge's. The defaults:
 *   "H b0.35 s0.030 f0.60 d0.000 h230 top0 | XYZ 0.000 0.000 0.000"
 *   "L 0.000 0.000 0.025 l0.15 r0.09"
 *   "HD b0.60 s0.010 f1.00 d0.015 h240 top0 | XYZ 0.000 0.000 0.030"
 *   "HP b0.30 s0.020 f1.00 d0.040 h260 top0 | XYZ 0.000 0.000 0.000"
 *   "HN b0.40 s0.005 f1.00 d0.020 h240 top0 | XYZ 0.000 0.000 0.000"
 *   "SH i0.90 h250 s1.00 f1.00 so0.25 fd0.6-1.0 | bones 111111111111 | face f"
 *   "S s1.00 b0.20 w1.50 l0.12 f1.00 | T s0.60 b0.50 fl0.70 | C fd0.355 h230 t0.70"
 *   "R r0 y0 p0 | TP 0.000 0.000 0.000 | O sp0.80 a0.90 pu6 d16 dp1.00"
 *   "B deck1.00 e2.30 h150 t1.00 ce1 | P sp1.20 a0.35 fl0.00 ph0.35"
 *   "CP b0.40 s0.040 f0.60 d0.000 h230 top0 | XYZ 0.000 0.000 0.000"   (the chip's, line 9)   -> the length snprintf reports. */
#define GALLERY_HALO_LINES 19
#define GALLERY_LINE_CHIEF 18   /* the CHIEF tabs' line: every knob */
#define GALLERY_LINE_JETS 14   /* the jets facing fade */
#define GALLERY_LINE_JG_GLOW 15   /* JET GLOW's GLOW tab: on, opacity, core, size, length */
#define GALLERY_LINE_JG_SHAPE 16  /* its SHAPE tab: softness, tint */
#define GALLERY_LINE_JG_LOOK 17   /* its LOOK tab: key gain, gamma, streak, shimmer */
#define GALLERY_LINE_CAR_HEAD 12   /* the headlight halos */
#define GALLERY_LINE_CAR_TAIL 13   /* the tail light halos */
#define GALLERY_LINE_LAMPS 11   /* the lamps' multipliers */
#define GALLERY_LINE_HOLO 10    /* the holo displays' */
#define GALLERY_LINE_SWORD 6    /* the sword's first line (Cortana's are 0..5) */
#define GALLERY_LINE_BRIDGE 8   /* the bridge's */
#define GALLERY_LINE_CHIP 9     /* the Cortana chip's halo */
static inline int gallery_halo_readout(const float v[GALLERY_HALO_SLIDERS], int line, char *out, size_t cap) {
    if (line == 0 || (line >= 2 && line <= 4)) {
        static const uint8_t block[5] = { 0, 0, GH_HEAD, GH_HIPS, GH_HAND };
        static const char *const name[5] = { "H", "", "HD", "HP", "HN" };
        const float *h = v + block[line];
        return snprintf(out, cap, "%s b%.2f s%.3f f%.2f d%.3f h%.0f top%d | XYZ %.3f %.3f %.3f", name[line], (double)h[GH_BRIGHT], (double)h[GH_SIZE],
                        (double)h[GH_FEATHER], (double)h[GH_DEPTH], (double)h[GH_HUE], h[GH_TOP] > 0.5f, (double)h[GH_X], (double)h[GH_Y], (double)h[GH_Z]);
    }
    if (line == 5) {   /* SHADE: its values and the twelve bone groups, 1 on, 0 off, in slider order */
        char g[SHG_COUNT + 1];
        for (int k = 0; k < SHG_COUNT; k++) g[k] = v[GH_SH_B0 + k] > 0.5f ? '1' : '0';
        g[SHG_COUNT] = 0;
        return snprintf(out, cap, "SH i%.2f h%.0f s%.2f f%.2f so%.2f fd%.1f-%.1f | bones %s | face %c", (double)v[GH_SH_INT], (double)v[GH_SH_HUE],
                        (double)v[GH_SH_SAT], (double)v[GH_SH_FEATHER], (double)v[GH_SH_SOLID], (double)GALLERY_SHADE_FADE_NEAR, (double)GALLERY_SHADE_FADE_FAR, g,
                        v[GH_FACE] > 0.5f ? 'o' : 'f');
    }
    if (line == 7)
        return snprintf(out, cap, "R r%.0f y%.0f p%.0f | TP %.3f %.3f %.3f | O sp%.2f a%.2f pu%.0f d%.0f dp%.2f", (double)v[GH_R_ROLL], (double)v[GH_R_YAW],
                        (double)v[GH_R_PITCH], (double)v[GH_P_X], (double)v[GH_P_Y], (double)v[GH_P_Z], (double)v[GH_O_SPEED], (double)v[GH_O_AMOUNT],
                        (double)v[GH_O_PULSES], (double)v[GH_O_DETAIL], (double)v[GH_O_DEPTH]);
    if (line == 8)
        return snprintf(out, cap, "B deck%.2f e%.2f h%.0f t%.2f ce%d | P sp%.2f a%.2f fl%.2f ph%.2f", (double)v[GH_B_DECK], (double)v[GH_B_ENERGY], (double)v[GH_B_HUE],
                        (double)v[GH_B_TINT], v[GH_B_CE] > 0.5f, (double)v[GH_B_SPEED], (double)v[GH_B_AMOUNT], (double)v[GH_B_FLOW], (double)v[GH_B_PHASE]);
    if (line == GALLERY_LINE_LAMPS)
        return snprintf(out, cap, "LP flare s%.2f l%.2f | car s%.2f l%.2f | halo l%.2f", (double)v[GH_LP_FLARE_SIZE], (double)v[GH_LP_FLARE_LV], (double)v[GH_LP_CAR_SIZE],
                        (double)v[GH_LP_CAR_LV], (double)v[GH_LP_HALO_LV]);
    if (line == GALLERY_LINE_JETS)
        return snprintf(out, cap, "JT soft%.2f a%.2f | fade mode %s", (double)v[GH_PJ_SOFT], (double)v[GH_PJ_ALPHA], v[GH_PJ_VOL] > 0.5f ? "ALL VOLUMES" : "JETS ONLY");
    if (line == GALLERY_LINE_JG_GLOW)
        return snprintf(out, cap, "JG glow %s o%.2f c%.2f s%.2f L%.2f", v[GH_JG_ON] > 0.5f ? "on" : "off", (double)v[GH_JG_OPAC], (double)v[GH_JG_CORE],
                        (double)v[GH_JG_SIZE], (double)v[GH_JG_LEN]);
    if (line == GALLERY_LINE_JG_SHAPE)
        return snprintf(out, cap, "JG shape soft%.2f tint %.2f,%.2f,%.2f", (double)v[GH_JG_SOFTNESS], (double)v[GH_JG_TR], (double)v[GH_JG_TG], (double)v[GH_JG_TB]);
    if (line == GALLERY_LINE_JG_LOOK)
        return snprintf(out, cap, "JG look k%.2f g%.2f st%.2f sp%.2f", (double)v[GH_JG_KEYG], (double)v[GH_JG_KEYGAMMA], (double)v[GH_JG_STREAK], (double)v[GH_JG_SPEED]);
    if (line == GALLERY_LINE_CAR_HEAD)
        return snprintf(out, cap, "HD on%d v%.0f s%.2f l%.2f a%.2f f%.2f rgb%.2f,%.2f,%.2f fd%.1f-%.1f sh%.0f | spot%d l%.2f", v[GH_VH_ON] > 0.5f, (double)v[GH_VH_MODE],
                        (double)v[GH_VH_SIZE], (double)v[GH_VH_LV], (double)v[GH_VH_ALPHA], (double)v[GH_VH_FEATHER], (double)v[GH_VH_R], (double)v[GH_VH_G], (double)v[GH_VH_B],
                        (double)v[GH_VH_NEAR], (double)v[GH_VH_FAR], (double)v[GH_VH_RIM], v[GH_VH_SPOT] > 0.5f, (double)v[GH_VH_SPOT_LV]);
    if (line == GALLERY_LINE_CAR_TAIL)
        return snprintf(out, cap, "TL on%d s%.2f l%.2f a%.2f f%.2f rgb%.2f,%.2f,%.2f fd%.1f-%.1f sh%.0f", v[GH_VT_ON] > 0.5f, (double)v[GH_VT_SIZE], (double)v[GH_VT_LV],
                        (double)v[GH_VT_ALPHA], (double)v[GH_VT_FEATHER], (double)v[GH_VT_R], (double)v[GH_VT_G], (double)v[GH_VT_B], (double)v[GH_VT_NEAR], (double)v[GH_VT_FAR], (double)v[GH_VT_RIM]);
    if (line == GALLERY_LINE_HOLO)
        return snprintf(out, cap, "HL base%d band%d lv%.2f sp%.2f | read%d lv%.2f sp%.2f | glow%.2f", v[GH_HL_BASE] > 0.5f, v[GH_HL_BAND] > 0.5f, (double)v[GH_HL_BAND_LV], (double)v[GH_HL_BAND_SP],
                        v[GH_HL_READ] > 0.5f, (double)v[GH_HL_READ_LV], (double)v[GH_HL_READ_SP], (double)v[GH_HL_GLOW]);
    if (line == GALLERY_LINE_CHIEF)
        return snprintf(out, cap, "CH room%.0f g%.2f a%.2f l1 %.2f pl%d | l0 %.2f,%.2f,%.2f | tint %.2f,%.2f,%.2f vis%.2f | refl%.2f wear%d", (double)v[GH_CH_ROOM], (double)v[GH_CH_GAIN], (double)v[GH_CH_AMB], (double)v[GH_CH_L1], v[GH_CH_PTL] > 0.5f,
                        (double)v[GH_CH_L0R], (double)v[GH_CH_L0G], (double)v[GH_CH_L0B], (double)v[GH_CH_TR], (double)v[GH_CH_TG], (double)v[GH_CH_TB], (double)v[GH_CH_VISOR], (double)v[GH_CH_REFL], v[GH_CH_WEAR] > 0.5f);
    if (line == GALLERY_LINE_CHIP) {   /* the chip's halo: the chest's fields, its XYZ from the chip's bounds centre */
        const float *h = v + GH_CHIP;
        return snprintf(out, cap, "CP b%.2f s%.3f f%.2f d%.3f h%.0f top%d | XYZ %.3f %.3f %.3f", (double)h[GH_BRIGHT], (double)h[GH_SIZE], (double)h[GH_FEATHER],
                        (double)h[GH_DEPTH], (double)h[GH_HUE], h[GH_TOP] > 0.5f, (double)h[GH_X], (double)h[GH_Y], (double)h[GH_Z]);
    }
    if (line == 1)
        return snprintf(out, cap, "L %.3f %.3f %.3f l%.2f r%.2f", (double)v[GH_LX], (double)v[GH_LY], (double)v[GH_LZ], (double)v[GH_LEVEL], (double)v[GH_RANGE]);
    return snprintf(out, cap, "S s%.2f b%.2f w%.2f l%.2f f%.2f | T s%.2f b%.2f fl%.2f | C fd%.3f h%.0f t%.2f", (double)v[GH_S_SIZE], (double)v[GH_S_BRIGHT],
                    (double)v[GH_S_WIDTH], (double)v[GH_S_LENGTH], (double)v[GH_S_FEATHER], (double)v[GH_T_SIZE], (double)v[GH_T_BRIGHT], (double)v[GH_T_FLARE],
                    (double)v[GH_C_FADE], (double)v[GH_C_HUE], (double)v[GH_C_TINT]);
}
/* HUE (degrees) at saturation 0.6, value 1 -> rgb 0..1. */
static inline void gallery_hsv_rgb(float hue, float s, float out[3]) {   /* value 1 */
    const float h = (hue - 360.0f * (float)(int)(hue / 360.0f)) / 60.0f;
    const int i = (int)h;
    const float f = h - (float)i, p = 1.0f - s, q = 1.0f - s * f, t = 1.0f - s * (1.0f - f);
    const float rgb[6][3] = { { 1, t, p }, { q, 1, p }, { p, 1, t }, { p, q, 1 }, { t, p, 1 }, { 1, p, q } };
    for (int k = 0; k < 3; k++) out[k] = rgb[i % 6][k];
}
static inline void gallery_hue_rgb(float hue, float out[3]) { gallery_hsv_rgb(hue, 0.6f, out); }
#include <math.h>
/* The shadow vector: the key's travel direction, leant at most 45 degrees from straight down (OpenCE's own limit, object_lights.c:2392-2406). to_light: the
 * direction TOWARD the key (any length). With the key lower than 45 degrees above the floor the shadow stays at that lean while the lighting and the bump
 * pass go on following the key (docs/archive/feature/DREAMCAST_MAGIC.md KEY LIGHT). */
static inline void gallery_shadow_dir_of(const float to_light[3], float out[3]) {
    const shz_vec3_t k = shz_vec3_normalize(shz_vec3_init(to_light[0], to_light[1], to_light[2]));
    float x = -k.x, y = -k.y, z = -k.z;
    const float h = shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(x, y))), lean = 0.70710678f;
    if (h > lean) { x *= lean / h; y *= lean / h; z = -0.70710678f; }
    out[0] = x; out[1] = y; out[2] = z;
}
/* The shadow vector of the default key. */
static inline void gallery_shadow_dir(float out[3]) {
    const float k[3] = GALLERY_KEY_TO_LIGHT;
    gallery_shadow_dir_of(k, out);
}

/* ---- KEY LIGHT (user 2026-10-23: "I want to control the key light's location on screen") ----
 * MORE > KEY LIGHT: A grabs the light, the sticks (or the D-Pad) move it, A or B lets go. The light is a direction on a sphere about the model: az (radians,
 * from +x toward +y, the way GALLERY_KEY_TO_LIGHT is written) and el (above the floor). The model stands at the middle and the camera orbits it, so az is
 * the room's, not the camera's: a stick pushed right always carries a light on the camera's side to the right of the screen, whatever the orbit (a turn
 * of az about the vertical axis is a turntable, and it moves the near side to the right when it grows). Up raises it. el is held between
 * GALLERY_KEY_EL_MIN (a grazing light shows the bump best) and the zenith. Never saved: the default again on every visit and on RESET. The same vector
 * lights the model (KEY + FILL), feeds the shadow (gallery_shadow_dir_of) and the Halo 2 bump pass. */
typedef struct { float az, el; } gallery_key_t;
#define GALLERY_KEY_EL_MIN 0.17453293f   /* 10 degrees above the floor */
#define GALLERY_KEY_EL_MAX 1.57079633f   /* straight above */
#define GALLERY_KEY_RATE 1.6f            /* radians a second at full stick (92 degrees: a full turn in 3.9 s) */
#define GALLERY_KEY_STEP 0.08726646f     /* 5 degrees a D-Pad step */
/* az wrapped to [-pi, pi), el clamped. */
static inline void gallery_key_clamp(gallery_key_t *k) {
    k->az = shz_wrapf(k->az, -3.14159265359f, 3.14159265359f);
    k->el = shz_clampf(k->el, GALLERY_KEY_EL_MIN, GALLERY_KEY_EL_MAX);
}
/* The key that points along v (toward the light, any length). */
static inline gallery_key_t gallery_key_of(const float v[3]) {
    const shz_vec3_t n = shz_vec3_normalize(shz_vec3_init(v[0], v[1], v[2]));
    gallery_key_t k = { shz_atan2f(n.y, n.x), shz_asinf(shz_clampf(n.z, -1.0f, 1.0f)) };
    gallery_key_clamp(&k);
    return k;
}
static inline gallery_key_t gallery_key_default(void) {
    const float d[3] = GALLERY_KEY_TO_LIGHT;
    return gallery_key_of(d);
}
/* The unit vector toward the light. */
static inline void gallery_key_dir(const gallery_key_t *k, float out[3]) {
    const shz_sincos_t a = shz_sincosf(k->az), e = shz_sincosf(k->el);
    out[0] = e.cos * a.cos; out[1] = e.cos * a.sin; out[2] = e.sin;
}
/* One frame of stick: sx right, sy up (each -1..1, a stick or two summed and clamped by the caller), dt seconds. */
static inline void gallery_key_stick(gallery_key_t *k, float sx, float sy, float dt) {
    k->az += shz_clampf(sx, -1.0f, 1.0f) * GALLERY_KEY_RATE * dt;
    k->el += shz_clampf(sy, -1.0f, 1.0f) * GALLERY_KEY_RATE * dt;
    gallery_key_clamp(k);
}
/* A D-Pad step: daz, del in {-1, 0, 1} steps of 5 degrees. */
static inline void gallery_key_step(gallery_key_t *k, int daz, int del) {
    k->az += (float)daz * GALLERY_KEY_STEP;
    k->el += (float)del * GALLERY_KEY_STEP;
    gallery_key_clamp(k);
}
/* KEY SWEEP (user 2026-10-24: "a keylight option that oscillates it to move in a wide pattern"): the key swings about where it was put in a slow Lissajous,
 * azimuth +-70 degrees on a 20 s period, elevation +-26 degrees on 13 s (half the first speed, her ask 2026-10-27) (the two never line up, so the light draws a wide figure of eight about the
 * model), elevation held by gallery_key_clamp. Still while the light is grabbed (MORE > KEY LIGHT: A), so it can be placed. t: seconds since the viewer opened. */
#define GALLERY_SWEEP_AZ 1.2217305f
#define GALLERY_SWEEP_EL 0.4537856f
#define GALLERY_SWEEP_AZ_PERIOD 20.0f
#define GALLERY_SWEEP_EL_PERIOD 13.0f
static inline gallery_key_t gallery_key_swayed(const gallery_key_t *base, int on, float t) {
    gallery_key_t k = *base;
    if (!on) return k;
    k.az += GALLERY_SWEEP_AZ * shz_sincosf(6.2831853f * t * (1.0f / GALLERY_SWEEP_AZ_PERIOD)).sin;
    k.el += GALLERY_SWEEP_EL * shz_sincosf(6.2831853f * t * (1.0f / GALLERY_SWEEP_EL_PERIOD) + 1.0f).sin;
    gallery_key_clamp(&k);
    return k;
}
/* The row's text: the azimuth 0..359 (0 = +x, the direction the model faces) and the elevation in whole degrees, e.g. "AZ 321  EL 45". */
static inline void gallery_key_text(const gallery_key_t *k, char *out, size_t cap) {
    float az = k->az * (180.0f / 3.14159265359f);
    if (az < 0.0f) az += 360.0f;
    int a = (int)(az + 0.5f) % 360;
    snprintf(out, cap, "AZ %d  EL %d", a, (int)(k->el * (180.0f / 3.14159265359f) + 0.5f));
}
/* The HUD marker: where the light is on a disc of radius 1 seen from the camera. right, up, fwd: the camera's unit axes in the world (fwd looks at the model).
 * x to the right, y up, *toward = 1 when the light is on the camera's side of the model (it lights the face you see), 0 behind it (a ring, not a dot). */
static inline void gallery_key_marker(const gallery_key_t *k, const float right[3], const float up[3], const float fwd[3], float *x, float *y, int *toward) {
    float d[3];
    gallery_key_dir(k, d);
    const shz_vec3_t v = shz_vec3_init(d[0], d[1], d[2]);
    *x = shz_vec3_dot(v, shz_vec3_init(right[0], right[1], right[2]));
    *y = shz_vec3_dot(v, shz_vec3_init(up[0], up[1], up[2]));
    *toward = shz_vec3_dot(v, shz_vec3_init(fwd[0], fwd[1], fwd[2])) < 0.0f;
}


typedef struct {
    int visible;                    /* the HUD is shown (the HUD toggle) */
    int focus;                      /* input goes to the panel, not the camera */
    int tab;                        /* the current tab (GUI_TAB_*): its rows are the panel's rows */
    int row;                        /* the highlighted row, an index into the current tab's rows */
    int dd_open, dd_cursor, dd_first;   /* the ANIMATION dropdown: open, the highlighted entry, the first entry shown */
    int help;                       /* the HELP page is showing */
    int sticks_model;               /* STICKS: 1 the sticks turn and slide the model, 0 they move the camera */
    int variants;                   /* the colour variants the model on show has (level.c, from gallery.pak); the COLOUR row shows with two or more */
    int has_bump;                   /* the model has a bump map (the Halo 2 Chief): the BUMP row shows */
    int has_detail;                 /* the model holds a MEDIUM and a HIGH geometry (the Halo 2 Chief): the DETAIL row shows */
    int key_grab;                   /* the KEY LIGHT row has the light: the sticks and the D-Pad move it (A or B lets go) */
    int has_cortana;                /* Cortana is on show: the HALO, XYZ, INNER, HEAD, HXYZ, HIPS, PXYZ, HAND, HAXYZ, SHADE and BONE1..3 tabs show */
    int has_bridge;                 /* the entry's texture animation reads a device input (the a30 torpedo bridge's energy deck): the BRIDGE tab shows */
    int dev;                        /* the tuning UI (LIGHT, the glow / sword / bridge tabs and their readouts): only the gallery-only image (make gallery) sets it; gallery_ui_reset leaves it on for the host tests, level_gallery sets it from level_gallery_dev */
    int has_sword;                  /* an energy sword is on show (held or the entry itself): the SWORD, TIP and TINT tabs show */
    int has_jets;                   /* a model with fade-when-parallel parts (the Pelican / fighterbomber jets) is on show: the JETS tab shows */
    int has_car_lights;             /* a vehicle with head / tail light markers is on show: the HEADLT and TAILLT tabs show */
    int has_lamps;                  /* the LAMPS tab (the game's lamp glow multipliers): level.c sets it with the tuning UI */
    int has_holo;                   /* a holo display is on show (its shader names a holo control / panel): the HOLO tab shows */
    int has_chip;                   /* the Cortana data chip is on show (scenery\cortana_chip\cortana_chip): the CHIP and CXYZ tabs show */
    int has_chief;                  /* the Chief is on show (the campaign Chief or his gallery entry): the CHLIT, CHL0, CHARM and CHFX tabs show */
} gallery_ui_t;

typedef enum { GUI_NONE, GUI_PICK_ANIM, GUI_TOGGLE_PLAY, GUI_RESET, GUI_STEP, GUI_SPEED, GUI_STICKS, GUI_BACKDROP, GUI_LIGHTS, GUI_KEY, GUI_KEY_ELEV, GUI_KEY_GRAB, GUI_FLOOR, GUI_BUMP, GUI_DETAIL, GUI_COLOUR, GUI_MUSIC, GUI_CAMERA, GUI_MODELS, GUI_GLOW, GUI_HALO } gallery_ui_act_t;
typedef struct { gallery_ui_act_t act; int value; int which; } gallery_ui_event_t;   /* value: the picked entry, or -1 / +1 for a left / right adjust; which: GUI_HALO's slider */

static inline void gallery_ui_reset(gallery_ui_t *u) { memset(u, 0, sizeof(*u)); u->visible = 1; u->dev = 1; }

/* The room a row's value has: the row's width less the label's left margin and width, a gap of 16 and the right margin of 8 (level.c gallery_row_draw: the value
 * shrinks to 70% and then is cut with ".." to fit it, so it never lies over the label or leaves the panel). */
#define GUI_LABEL_MARGIN 10.0f
#define GUI_VALUE_GAP 16.0f
#define GUI_VALUE_MARGIN 8.0f
static inline float gallery_row_value_room(float row_w, float label_w) {
    const float room = row_w - GUI_LABEL_MARGIN - label_w - GUI_VALUE_GAP - GUI_VALUE_MARGIN;
    return room > 24.0f ? room : 24.0f;
}

/* The rows on screen now, top to bottom, into out[GUI_ROWS]: the current tab's; the count. tracks: the music tracks on the disc. */
static inline int gallery_ui_rows(const gallery_ui_t *u, int tracks, int out[GUI_ROWS]) {
    int n = 0;
    switch (u->tab) {
        case GUI_TAB_VIEW: out[n++] = GUI_ROW_STICKS; out[n++] = GUI_ROW_BACKDROP; out[n++] = GUI_ROW_FLOOR; out[n++] = GUI_ROW_CAMERA; break;
        case GUI_TAB_LIGHT: out[n++] = GUI_ROW_LIGHTS; out[n++] = GUI_ROW_KEY; out[n++] = GUI_ROW_GLOW; break;
        case GUI_TAB_HALO: case GUI_TAB_HALO_XYZ: case GUI_TAB_INNER: case GUI_TAB_HEAD: case GUI_TAB_HEAD_XYZ: case GUI_TAB_HIPS: case GUI_TAB_HIPS_XYZ:
        case GUI_TAB_HAND: case GUI_TAB_HAND_XYZ: case GUI_TAB_SHADE: case GUI_TAB_BONE1: case GUI_TAB_BONE2: case GUI_TAB_BONE3: case GUI_TAB_FACE: case GUI_TAB_SWORD: case GUI_TAB_TIP:
        case GUI_TAB_TINT: case GUI_TAB_ROT: case GUI_TAB_TPOS: case GUI_TAB_OSC: case GUI_TAB_BRIDGE: case GUI_TAB_PULSE: case GUI_TAB_HOLO: case GUI_TAB_READ: case GUI_TAB_LAMPS: case GUI_TAB_CARHD: case GUI_TAB_CARHD2: case GUI_TAB_CARHD3: case GUI_TAB_CARTL: case GUI_TAB_CARTL2: case GUI_TAB_CARTL3: case GUI_TAB_JETS: case GUI_TAB_JG_GLOW: case GUI_TAB_JG_SHAPE: case GUI_TAB_JG_LOOK: case GUI_TAB_CH_LIGHT: case GUI_TAB_CH_L0: case GUI_TAB_CH_ARM: case GUI_TAB_CH_FX: case GUI_TAB_CHIP: case GUI_TAB_CHIP_XYZ: {
            const int k = u->tab - GUI_TAB_HALO, end = gallery_halo_tab_first[k + 1];
            for (int i = gallery_halo_tab_first[k]; i < end; i++)
                if (i != GH_CH_WEAR) out[n++] = GUI_ROW_HALO_FIRST + i;   /* WEAR hidden: the Chief's detail is baked into his maps, no layer to switch (F-CHIEF-DETAIL-BAKE) */
            break;
        }
        case GUI_TAB_MODEL:
            if (u->has_bump) out[n++] = GUI_ROW_BUMP;
            if (u->has_detail) out[n++] = GUI_ROW_DETAIL;
            if (u->variants > 1) out[n++] = GUI_ROW_COLOUR;
            break;
        case GUI_TAB_MORE:
            if (tracks > 1) out[n++] = GUI_ROW_MUSIC;
            out[n++] = GUI_ROW_HELP; out[n++] = GUI_ROW_MODELS;
            break;
        default: out[n++] = GUI_ROW_ANIM; out[n++] = GUI_ROW_PLAY; out[n++] = GUI_ROW_RESET; out[n++] = GUI_ROW_STEP; out[n++] = GUI_ROW_SPEED; break;
    }
    return n;
}

/* The tabs on show, in order, into out[GUI_TABS]; the count. MODEL is left out when the model has nothing for it (no BUMP, DETAIL or COLOUR row): L / R pass over it. */
static inline int gallery_ui_tabs(const gallery_ui_t *u, int out[GUI_TABS]) {
    int n = 0;
    for (int t = 0; t < GUI_TABS; t++) {
        if (t == GUI_TAB_MODEL && !u->has_bump && !u->has_detail && u->variants <= 1) continue;
        if (!u->dev && (t == GUI_TAB_LIGHT || (t >= GUI_TAB_HALO && t <= GUI_TAB_CHIP_XYZ))) continue;   /* her ask 2026-10-27: the tuning tabs only in the gallery-only image; 2026-10-30: and in the game while DEBUG INFO is on (level.c) */
        if ((t == GUI_TAB_HOLO || t == GUI_TAB_READ) && !u->has_holo) continue;
        if (t == GUI_TAB_LAMPS && !u->has_lamps) continue;
        if (t >= GUI_TAB_CARHD && t <= GUI_TAB_CARTL3 && !u->has_car_lights) continue;
        if ((t == GUI_TAB_JETS || t == GUI_TAB_JG_GLOW || t == GUI_TAB_JG_SHAPE || t == GUI_TAB_JG_LOOK) && !u->has_jets) continue;   /* a holo display's passes; the JET GLOW tabs go with them */
        if (t >= GUI_TAB_CH_LIGHT && t <= GUI_TAB_CH_FX && !u->has_chief) continue;   /* the CHIEF tuning room: only while the Chief is on show */
        if ((t == GUI_TAB_CHIP || t == GUI_TAB_CHIP_XYZ) && !u->has_chip) continue;   /* the chip's halo only while the chip is on show */
        if (t >= GUI_TAB_HALO && t <= GUI_TAB_FACE && !u->has_cortana) continue;   /* Cortana's sliders only while she is on show */
        if (t >= GUI_TAB_SWORD && t <= GUI_TAB_OSC && !u->has_sword) continue;   /* the sword's only while one is on show (held or as the entry) */
        if ((t == GUI_TAB_BRIDGE || t == GUI_TAB_PULSE) && !u->has_bridge) continue;   /* a model whose texture animation reads a machine's device (the torpedo bridge's deck) */
        out[n++] = t;
    }
    return n;
}
/* A tab that is no longer on show (a model without MODEL rows was picked while the panel stood on it) falls back to PLAY. */
static inline void gallery_ui_fix_tab(gallery_ui_t *u) {
    int tabs[GUI_TABS];
    const int n = gallery_ui_tabs(u, tabs);
    for (int i = 0; i < n; i++) if (tabs[i] == u->tab) return;
    u->tab = GUI_TAB_PLAY;
    u->row = 0;
}

/* The HUD toggle: shows or hides the whole panel; hiding hands the focus back and closes what is open. */
static inline void gallery_ui_hud_toggle(gallery_ui_t *u) {
    u->visible = !u->visible;
    if (!u->visible) { u->focus = 0; u->dd_open = 0; u->help = 0; u->key_grab = 0; }
}
/* START: hidden panel -> shown and focused; else the focus changes sides. */
static inline void gallery_ui_start(gallery_ui_t *u) {
    if (!u->visible) { u->visible = 1; u->focus = 1; return; }
    u->focus = !u->focus;
    if (!u->focus) { u->dd_open = 0; u->help = 0; u->key_grab = 0; }
}

static inline void gallery_ui_dd_window(gallery_ui_t *u, int count) {
    if (u->dd_cursor < 0) u->dd_cursor = 0;
    if (u->dd_cursor >= count) u->dd_cursor = count > 0 ? count - 1 : 0;
    if (u->dd_cursor < u->dd_first) u->dd_first = u->dd_cursor;
    if (u->dd_cursor >= u->dd_first + GUI_DROPDOWN_ROWS) u->dd_first = u->dd_cursor - GUI_DROPDOWN_ROWS + 1;
    const int last = count - GUI_DROPDOWN_ROWS > 0 ? count - GUI_DROPDOWN_ROWS : 0;
    if (u->dd_first > last) u->dd_first = last;
    if (u->dd_first < 0) u->dd_first = 0;
}
static inline int gallery_ui_dd_more_above(const gallery_ui_t *u) { return u->dd_first > 0; }
static inline int gallery_ui_dd_more_below(const gallery_ui_t *u, int count) { return u->dd_first + GUI_DROPDOWN_ROWS < count; }

/* One frame of panel input while it has the focus. edges: the INPUT_* bits that went down (repeats of UP / DOWN included). anims: the entries of the
 * ANIMATION list (the bind pose and the clips, 1 = a model with no animations), current: the playing entry, tracks: music tracks. -> the event. */
static inline gallery_ui_event_t gallery_ui_nav(gallery_ui_t *u, unsigned edges, int anims, int current, int tracks) {
    gallery_ui_event_t ev = { GUI_NONE, 0, 0 };
    if (u->help) {   /* the HELP page: any of A / B closes it */
        if (edges & (INPUT_ACCEPT | INPUT_BACK)) u->help = 0;
        return ev;
    }
    if (u->key_grab) {   /* the KEY LIGHT row holds the light: the D-Pad nudges it (the sticks are level.c's), A or B lets go and nothing else moves */
        if (edges & (INPUT_ACCEPT | INPUT_BACK)) { u->key_grab = 0; ev.act = GUI_KEY_GRAB; ev.value = 0; }
        else if (edges & (INPUT_LEFT | INPUT_RIGHT)) { ev.act = GUI_KEY; ev.value = (edges & INPUT_LEFT) ? -1 : 1; }
        else if (edges & (INPUT_UP | INPUT_DOWN)) { ev.act = GUI_KEY_ELEV; ev.value = (edges & INPUT_UP) ? 1 : -1; }
        return ev;
    }
    if (u->dd_open) {
        if (edges & INPUT_UP) u->dd_cursor = (u->dd_cursor + anims - 1) % anims;
        if (edges & INPUT_DOWN) u->dd_cursor = (u->dd_cursor + 1) % anims;
        gallery_ui_dd_window(u, anims);
        if (edges & INPUT_ACCEPT) { u->dd_open = 0; ev.act = GUI_PICK_ANIM; ev.value = u->dd_cursor; }
        else if (edges & INPUT_BACK) u->dd_open = 0;
        (void)current;
        return ev;
    }
    if (edges & (INPUT_TAB_PREV | INPUT_TAB_NEXT)) {   /* L / R (Q / E): the next tab, wrapping; the cursor starts at its first row */
        int tabs[GUI_TABS];
        const int nt = gallery_ui_tabs(u, tabs);
        int at = 0;
        for (int i = 0; i < nt; i++) if (tabs[i] == u->tab) at = i;
        u->tab = tabs[(at + ((edges & INPUT_TAB_NEXT) ? 1 : nt - 1)) % nt];
        u->row = 0;
        return ev;
    }
    if (u->tab < 0 || u->tab >= GUI_TABS) u->tab = GUI_TAB_PLAY;
    gallery_ui_fix_tab(u);
    int rows[GUI_ROWS];
    const int n = gallery_ui_rows(u, tracks, rows);
    if (u->row >= n) u->row = n - 1;
    if (edges & INPUT_UP) u->row = (u->row + n - 1) % n;
    if (edges & INPUT_DOWN) u->row = (u->row + 1) % n;
    const int row = rows[u->row];
    const int dir = (edges & INPUT_LEFT) ? -1 : (edges & INPUT_RIGHT) ? 1 : 0;
    if (edges & INPUT_BACK) { u->focus = 0; return ev; }
    if (row >= GUI_ROW_HALO_FIRST && row <= GUI_ROW_HALO_LAST && (dir || (edges & INPUT_ACCEPT))) {   /* a HALO / INNER slider: a step, or A for its default */
        ev.act = GUI_HALO;
        ev.value = dir;
        ev.which = row - GUI_ROW_HALO_FIRST;
        return ev;
    }
    if (dir) {   /* LEFT / RIGHT adjusts the value rows */
        switch (row) {
            case GUI_ROW_STEP: ev.act = GUI_STEP; break;
            case GUI_ROW_SPEED: ev.act = GUI_SPEED; break;
            case GUI_ROW_STICKS: u->sticks_model = !u->sticks_model; ev.act = GUI_STICKS; break;
            case GUI_ROW_BACKDROP: ev.act = GUI_BACKDROP; break;
            case GUI_ROW_LIGHTS: ev.act = GUI_LIGHTS; break;
            case GUI_ROW_KEY: ev.act = GUI_KEY; break;   /* a D-Pad step of the azimuth without grabbing it */
            case GUI_ROW_FLOOR: ev.act = GUI_FLOOR; break;
            case GUI_ROW_BUMP: ev.act = GUI_BUMP; break;
            case GUI_ROW_DETAIL: ev.act = GUI_DETAIL; break;
            case GUI_ROW_COLOUR: ev.act = GUI_COLOUR; break;
            case GUI_ROW_MUSIC: ev.act = GUI_MUSIC; break;
            case GUI_ROW_GLOW: ev.act = GUI_GLOW; break;
            default: break;
        }
        ev.value = dir;
        return ev;
    }
    if (edges & INPUT_ACCEPT) {
        switch (row) {
            case GUI_ROW_ANIM:
                if (anims > 1) { u->dd_open = 1; u->dd_cursor = current; u->dd_first = 0; gallery_ui_dd_window(u, anims); }
                break;
            case GUI_ROW_PLAY: ev.act = GUI_TOGGLE_PLAY; break;
            case GUI_ROW_RESET: ev.act = GUI_RESET; break;
            case GUI_ROW_STICKS: u->sticks_model = !u->sticks_model; ev.act = GUI_STICKS; break;
            case GUI_ROW_STEP: ev.act = GUI_STEP; ev.value = 1; break;
            case GUI_ROW_SPEED: ev.act = GUI_SPEED; ev.value = 1; break;
            case GUI_ROW_BACKDROP: ev.act = GUI_BACKDROP; ev.value = 1; break;
            case GUI_ROW_LIGHTS: ev.act = GUI_LIGHTS; ev.value = 1; break;
            case GUI_ROW_KEY: u->key_grab = 1; ev.act = GUI_KEY_GRAB; ev.value = 1; break;   /* A grabs the light */
            case GUI_ROW_FLOOR: ev.act = GUI_FLOOR; ev.value = 1; break;
            case GUI_ROW_BUMP: ev.act = GUI_BUMP; ev.value = 1; break;
            case GUI_ROW_DETAIL: ev.act = GUI_DETAIL; ev.value = 1; break;
            case GUI_ROW_COLOUR: ev.act = GUI_COLOUR; ev.value = 1; break;
            case GUI_ROW_MUSIC: ev.act = GUI_MUSIC; ev.value = 1; break;
            case GUI_ROW_CAMERA: ev.act = GUI_CAMERA; break;
            case GUI_ROW_HELP: u->help = 1; break;
            case GUI_ROW_MODELS: ev.act = GUI_MODELS; break;
            case GUI_ROW_GLOW: ev.act = GUI_GLOW; ev.value = 1; break;
        }
    }
    return ev;
}

/* ---- the picker's tab strip: only the tabs that fit, the selected one always among them ----
 * widths[n]: each tab's text width, gap between tabs, avail: the strip's width. -> first and last tab drawn (inclusive); more_left / more_right say
 * whether tabs are hidden on that side (a fade ramp and an arrow are drawn there). The window is the shortest scroll that shows the selected tab:
 * it starts at 0 and only moves right as far as it must, then fills to the right while tabs still fit. A tab wider than the strip is drawn alone. */
static inline void gallery_tab_layout(const float *widths, int n, int selected, float avail, float gap, int *first, int *last, int *more_left, int *more_right) {
    int f = 0;
    for (;;) {
        float used = 0.0f;
        for (int i = f; i <= selected; i++) used += widths[i] + (i > f ? gap : 0.0f);
        if (used <= avail || f >= selected) break;
        f++;
    }
    int l = selected;
    float used = 0.0f;
    for (int i = f; i <= selected; i++) used += widths[i] + (i > f ? gap : 0.0f);
    while (l + 1 < n && used + gap + widths[l + 1] <= avail) { used += gap + widths[l + 1]; l++; }
    *first = f; *last = l;
    *more_left = f > 0;
    *more_right = l + 1 < n;
}

#endif

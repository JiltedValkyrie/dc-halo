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
 * With Cortana on show three more tabs sit after LIGHT: HALO, HALO XYZ and INNER (her glow and inner light sliders, below). */
#ifndef DCE_GALLERY_UI_H
#define DCE_GALLERY_UI_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <sh4zam/shz_sh4zam.h>

#include "menu.h"   /* INPUT_* */

enum {
    GUI_ROW_ANIM, GUI_ROW_PLAY, GUI_ROW_RESET,
    GUI_ROW_STEP, GUI_ROW_SPEED, GUI_ROW_STICKS, GUI_ROW_BACKDROP, GUI_ROW_LIGHTS, GUI_ROW_KEY, GUI_ROW_FLOOR, GUI_ROW_BUMP, GUI_ROW_DETAIL, GUI_ROW_COLOUR,
    GUI_ROW_MUSIC, GUI_ROW_CAMERA, GUI_ROW_HELP,
    GUI_ROW_MODELS, GUI_ROW_GLOW,
    GUI_ROW_HALO_FIRST, GUI_ROW_HALO_LAST = GUI_ROW_HALO_FIRST + 11, GUI_ROWS   /* the HALO and INNER sliders, one row each (gallery_halo_sliders) */
};
enum { GUI_TAB_PLAY, GUI_TAB_VIEW, GUI_TAB_LIGHT, GUI_TAB_HALO, GUI_TAB_HALO_XYZ, GUI_TAB_INNER, GUI_TAB_MODEL, GUI_TAB_MORE, GUI_TABS };
static const char *const gallery_ui_tab_names[GUI_TABS] = { "PLAY", "VIEW", "LIGHT", "HALO", "HALO XYZ", "INNER", "MODEL", "MORE" };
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
 * the big bloom (sh4der_bloom_params_max: a huge tip disc; docs/plans/SH4DER_BLOOM.md), never a flat silhouette; the sword's point light on the holder white (1, 1, 1),
 * steady (no pulse), radius GALLERY_GLOW_SWORD_RADIUS (twice the light tag's 0.875 wu) at the game's gain; Cortana (CORTANA2) body level GALLERY_GLOW_CORTANA_BODY
 * (the game: 0.56 to 0.62 with her breath) and core GALLERY_GLOW_CORTANA_CORE (the game: 0.24 to 0.40), so her chest saturates at 1.0 and the texture (trim, flesh)
 * still shapes the rest. Departure for testing only: DREAMCAST MAGIC is not OpenCE, and nothing of it reaches a game (level.c resets it on entry and on exit). */
enum { GALLERY_GLOW_NORMAL, GALLERY_GLOW_MAX_WHITE, GALLERY_GLOWS };
static const char *const gallery_glow_names[GALLERY_GLOWS] = { "NORMAL", "MAX WHITE" };
#define GALLERY_GLOW_SWORD_RADIUS 1.75f    /* wu: the MAX WHITE sword light (the game's: 0.875, level.c SWORD_LIGHT_RADIUS) */
#define GALLERY_GLOW_CORTANA_BODY 0.85f    /* MAX WHITE: her level away from the core (a) */
#define GALLERY_GLOW_CORTANA_CORE 1.00f    /* MAX WHITE: the core's add (k): a + k = 1.85, so the level is 1.0 wherever the core weight is 0.15 or more */
static inline int gallery_glow_step(int glow, int dir) { return (glow + (dir < 0 ? GALLERY_GLOWS - 1 : 1)) % GALLERY_GLOWS; }

/* ---- HALO, HALO XYZ and INNER (her ask after the gallery-2 boot: "no glow extending off Cortana"): three tabs (each at most 5 rows: the panel stays
 * short) shown only while Cortana is on show. HALO: a soft additive disc (SH4DER-CORE's bloom disc, level.c gallery_halo_draw) at her chest core, facing
 * the camera: BRIGHT its centre level, SIZE its radius, DEPTH how far it is pulled toward the camera (wu), HUE the colour of the halo and of the light
 * (saturation 0.6). HALO XYZ: X / Y / Z its offset from the core (her bind model space, wu). INNER: a point light inside her that lights her body (level.c
 * cortana2_part_vertices): LIGHT X / Y / Z its offset from the core, LEVEL, RANGE its radius.
 * LEFT / RIGHT steps a value, A sets it back to its default; every change prints all the values on the serial log (GALLERY HALO ...), so she can send
 * the numbers to bake as defaults. Viewer only: the game never draws them. ---- */
enum { GH_BRIGHT, GH_SIZE, GH_DEPTH, GH_HUE, GH_X, GH_Y, GH_Z, GH_LX, GH_LY, GH_LZ, GH_LEVEL, GH_RANGE, GALLERY_HALO_SLIDERS };
static const uint8_t gallery_halo_tab_first[3] = { GH_BRIGHT, GH_X, GH_LX };   /* HALO, HALO XYZ, INNER: their first slider (each runs to the next one's) */
typedef struct { const char *label; float def, step, lo, hi; int wraps; } gallery_slider_t;
static const gallery_slider_t gallery_halo_sliders[GALLERY_HALO_SLIDERS] = {
    { "BRIGHT", 0.60f, 0.05f, 0.0f, 2.0f, 0 },
    { "SIZE", 0.08f, 0.01f, 0.01f, 0.40f, 0 },
    { "DEPTH", 0.02f, 0.005f, 0.0f, 0.20f, 0 },
    { "HUE", 200.0f, 10.0f, 0.0f, 360.0f, 1 },
    { "X", 0.0f, 0.005f, -0.20f, 0.20f, 0 },
    { "Y", 0.0f, 0.005f, -0.20f, 0.20f, 0 },
    { "Z", 0.0f, 0.005f, -0.20f, 0.20f, 0 },
    { "LIGHT X", 0.0f, 0.005f, -0.20f, 0.20f, 0 },
    { "LIGHT Y", 0.0f, 0.005f, -0.20f, 0.20f, 0 },
    { "LIGHT Z", 0.0f, 0.005f, -0.20f, 0.20f, 0 },
    { "LEVEL", 0.50f, 0.05f, 0.0f, 2.0f, 0 },
    { "RANGE", 0.12f, 0.01f, 0.02f, 0.50f, 0 },
};
_Static_assert(GUI_ROW_HALO_LAST - GUI_ROW_HALO_FIRST + 1 == GALLERY_HALO_SLIDERS, "one row a slider");
static inline void gallery_halo_defaults(float v[GALLERY_HALO_SLIDERS]) {
    for (int i = 0; i < GALLERY_HALO_SLIDERS; i++) v[i] = gallery_halo_sliders[i].def;
}
/* One step of slider id: dir -1 / +1, clamped to its range (HUE wraps round 360); dir 0 sets the default. */
static inline float gallery_halo_step(int id, float v, int dir) {
    const gallery_slider_t *s = &gallery_halo_sliders[id];
    if (!dir) return s->def;
    v += (float)dir * s->step;
    if (s->wraps) {
        while (v >= s->hi) v -= s->hi;
        while (v < s->lo) v += s->hi;
        return v;
    }
    return v < s->lo ? s->lo : v > s->hi ? s->hi : v;
}
/* Every value on one compact line (her ask: she reads screenshots, not the serial log), drawn at the bottom of the viewer while a HALO, HALO XYZ or
 * INNER tab is open: "H b0.60 s0.08 d0.020 h200 | XYZ 0.000 0.000 0.000 | L 0.000 0.000 0.000 l0.50 r0.12". The twelve values stay one array
 * (level.c gallery_halo[GALLERY_HALO_SLIDERS]): a per-model copy later is one memcpy. -> the length snprintf reports. */
static inline int gallery_halo_readout(const float v[GALLERY_HALO_SLIDERS], char *out, size_t cap) {
    return snprintf(out, cap, "H b%.2f s%.2f d%.3f h%.0f | XYZ %.3f %.3f %.3f | L %.3f %.3f %.3f l%.2f r%.2f", (double)v[GH_BRIGHT], (double)v[GH_SIZE],
                    (double)v[GH_DEPTH], (double)v[GH_HUE], (double)v[GH_X], (double)v[GH_Y], (double)v[GH_Z], (double)v[GH_LX], (double)v[GH_LY],
                    (double)v[GH_LZ], (double)v[GH_LEVEL], (double)v[GH_RANGE]);
}
/* HUE (degrees) at saturation 0.6, value 1 -> rgb 0..1. */
static inline void gallery_hue_rgb(float hue, float out[3]) {
    const float h = (hue - 360.0f * (float)(int)(hue / 360.0f)) / 60.0f;
    const int i = (int)h;
    const float f = h - (float)i, s = 0.6f, p = 1.0f - s, q = 1.0f - s * f, t = 1.0f - s * (1.0f - f);
    const float rgb[6][3] = { { 1, t, p }, { q, 1, p }, { p, 1, t }, { p, q, 1 }, { t, p, 1 }, { 1, p, q } };
    for (int k = 0; k < 3; k++) out[k] = rgb[i % 6][k];
}
#include <math.h>
/* The shadow vector: the key's travel direction, leant at most 45 degrees from straight down (OpenCE's own limit, object_lights.c:2354-2368). to_light: the
 * direction TOWARD the key (any length). With the key lower than 45 degrees above the floor the shadow stays at that lean while the lighting and the bump
 * pass go on following the key (docs/plans/DREAMCAST_MAGIC.md KEY LIGHT). */
static inline void gallery_shadow_dir_of(const float to_light[3], float out[3]) {
    const shz_vec3_t k = shz_vec3_normalize(shz_vec3_init(to_light[0], to_light[1], to_light[2]));
    float x = -k.x, y = -k.y, z = -k.z;
    const float h = shz_sqrtf(x * x + y * y), lean = 0.70710678f;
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
 * azimuth +-70 degrees on a 10 s period, elevation +-26 degrees on 6.5 s (the two never line up, so the light draws a wide figure of eight about the
 * model), elevation held by gallery_key_clamp. Still while the light is grabbed (MORE > KEY LIGHT: A), so it can be placed. t: seconds since the viewer opened. */
#define GALLERY_SWEEP_AZ 1.2217305f
#define GALLERY_SWEEP_EL 0.4537856f
#define GALLERY_SWEEP_AZ_PERIOD 10.0f
#define GALLERY_SWEEP_EL_PERIOD 6.5f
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
    int has_cortana;                /* Cortana is on show: the HALO and INNER tabs show */
} gallery_ui_t;

typedef enum { GUI_NONE, GUI_PICK_ANIM, GUI_TOGGLE_PLAY, GUI_RESET, GUI_STEP, GUI_SPEED, GUI_STICKS, GUI_BACKDROP, GUI_LIGHTS, GUI_KEY, GUI_KEY_ELEV, GUI_KEY_GRAB, GUI_FLOOR, GUI_BUMP, GUI_DETAIL, GUI_COLOUR, GUI_MUSIC, GUI_CAMERA, GUI_MODELS, GUI_GLOW, GUI_HALO } gallery_ui_act_t;
typedef struct { gallery_ui_act_t act; int value; int which; } gallery_ui_event_t;   /* value: the picked entry, or -1 / +1 for a left / right adjust; which: GUI_HALO's slider */

static inline void gallery_ui_reset(gallery_ui_t *u) { memset(u, 0, sizeof(*u)); u->visible = 1; }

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
        case GUI_TAB_HALO: case GUI_TAB_HALO_XYZ: case GUI_TAB_INNER: {
            const int k = u->tab - GUI_TAB_HALO, end = k < 2 ? gallery_halo_tab_first[k + 1] : GALLERY_HALO_SLIDERS;
            for (int i = gallery_halo_tab_first[k]; i < end; i++) out[n++] = GUI_ROW_HALO_FIRST + i;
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
        if ((t == GUI_TAB_HALO || t == GUI_TAB_HALO_XYZ || t == GUI_TAB_INNER) && !u->has_cortana) continue;   /* Cortana's sliders only while she is on show */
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

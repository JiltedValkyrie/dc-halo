#include "map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cinematic.h"
#include <sh4zam/shz_sh4zam.h>
#include "atan2_refined.h"
#include "finite_f32.h"   /* OP_OFFSET: NaN / infinity refused by their bits (-ffast-math folds isfinite) */
#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

enum { OP_BSP = 1, OP_CAMERA, OP_CREATE, OP_DESTROY, OP_MOVE, OP_SCALE,
       OP_SOUND, OP_MUSIC, OP_MUSIC_STOP, OP_CLEAR, OP_SFX, OP_ANIMATION,
       OP_ATTACH, OP_DETACH, OP_VARIANT, OP_RECORDING, OP_BEAUTIFY, OP_REPRESENTATION, OP_PATH,
       OP_SOUND_STOP = 20,
       OP_LOD = 21,     /* dce-map-editor per-actor character LOD: aux 1 high, 2 low (level.c placement_t.lod); CREATE resets it to auto */
       OP_VPATH = 22,   /* a vehicle under a recorded unit control follows the baked DCVP path aux of campaign/cinematic_vpaths.bin from this tick */
       OP_NEAR = 23,    /* cinematic_set_near_clip_distance: value[0] the distance in wu, 0 = default (cinematic_stop compiles to NEAR 0); arg = aux = 0 */
       OP_FADE = 24,    /* fade_in (arg 0) / fade_out (arg 1): aux ticks (hs short), value[0..2] the colour 0..1 */
       OP_HIDE = 25,    /* dce-map-editor 'Hide in cutscene': aux 1 = not drawn (OpenCE draws every object, render_objects.c
                         * render_object_list; a Dreamcast VRAM / fill departure chosen per actor). CREATE resets it */
       OP_OFFSET = 26,  /* dce-map-editor 'Offset': aux 1, value[0..2] world units added to the drawn position, value[3] radians added to
                         * the drawn yaw (level.c cinematic_models, after the floor snap). OpenCE draws the object where the scenario /
                         * recording says; a Dreamcast departure for an actor that sits in a bad spot. CREATE resets it */
       OP_LIGHTS = 45,  /* #318 dce-map-editor 'Dynamic lights': aux 1 = this actor takes no dynamic point light (level.c placement_t.no_dynlight; OpenCE lights every object,
                         * object_lights.c lights_prepare_for_object_dynamic: a Dreamcast frame time departure chosen per actor). CREATE resets it */
       OP_FIRE_SOUND = 44, /* #58: a recorded unit holds its primary trigger: arg the held weapon's fire sound, aux the shooter, value[0] the run's ticks, value[1] the shot period (CINEMATIC_FIRE_SOUND) */
       OP_SCREEN_FX = 43, /* hs cinematic_screen_effect_*: arg 0 start (aux 1 = clear the tint), 1 stop, 2 set_filter (value[0..3] light lo hi, desaturation lo hi, value[4] additive 1,
                         * value[5] seconds), 3 set_filter_desaturation_tint (value[0..2]), 4 set_video (aux the overbright 0 none 1 2x 2 4x, value[0] the noise 0..1); cinematic_frame_t.screen_light / screen_desat / screen_tint / screen_video. Convolution is not compiled */
       OP_COUNTDOWN = 42, /* hs numeric_countdown_timer_set (aux 0: value[0] the milliseconds, value[1] 1 = start now), _stop (aux 1), _restart (aux 2); cinematic_frame_t.countdown_ms (shaders.c:735-840) */
       OP_FIRE = 41, /* a command list shoot atom: arg the actor, aux the burst's ticks, value[0..2] the target point, value[3] the muzzle node, value[4..6] the marker in it (CINEMATIC_FIRE) */
       OP_MODEL_TINT = 40, /* hs rasterizer_model_ambient_reflection_tint alpha red green blue: value[0..3], arg = aux = 0; cinematic_frame_t.model_tint (rasterizer_xbox_models.c:543; all 0 = off) */
       OP_EMOTION = 39, /* hs unit_set_emotion: arg the actor, aux the emotion index (a frame of the emotions overlay clip, units.c:11460) */
       OP_SOUND_CLASS = 38, /* hs sound_class_set_gain: arg the index of the class string (scene_sound_class), aux the ticks, value[0] the gain 0..1; handed to level.c as CINEMATIC_SOUND_CLASS */
       OP_TITLE = 37,   /* hs cinematic_set_title: arg the string index, aux up_time | 4096 no shadow (build_cinematics.py TITLE) */
       OP_HERO = 36,    /* dce-map-editor 'Hero shadow': aux 1 force the hero volume on, 2 force it off (shadow.h shadow_actor_t.override, level.c placement_t.shadow_hero); CREATE resets it to the rules */
       OP_EFFECT = 28,  /* hs effect_new at a cutscene flag: arg the effe tag index, value[0..2] the flag position, value[3..4] its facing (yaw, pitch);
                         * handed to level.c as CINEMATIC_EFFECT (its scripted effect instance, src/fx.h owner_kind 2) */
       OP_VELOCITY = 29, /* an effect part's object moves at value[0..2] wu/s from this tick (arg the object; build_cinematics.py VELOCITY) */
       OP_SHAKE = 30,   /* player_effect_set_max_translation (aux 0) / _rotation (aux 1, degrees): value[0..2]; handed to level.c as CINEMATIC_PLAYER_EFFECT */
       OP_MARKER_EFFECT = 33, /* hs effect_new_on_object_marker: arg the effe tag index, aux the object, value[0..7] the marker in its node (local xyz, quaternion xyzw, node index: build_cinematics.py
                         * Markers.attachment_models); handed to level.c as CINEMATIC_EFFECT_MARKER, which resolves the marker on the posed actor and starts the effect there */
       OP_FIRST_PERSON = 35, /* hs camera_set_first_person: arg the unit, aux its look track (a DCVP path, UINT32_MAX none), value[0] the camera height, value[1..3] the seat
                         * camera marker in node value[4] of the parent (-1 its origin), value[5] 1 seated (build_cinematics.py FIRST_PERSON, cinematic.h fp_object) */
       OP_DEVICE = 32,  /* device_set_position (aux 0) / device_set_power (aux 1) / device_set_position_immediate (aux 2): arg the machine's scenario object name index, value[0] the target 0..1; handed to level.c as CINEMATIC_DEVICE (volume = aux) */
       OP_RUMBLE = 31,  /* player_effect_set_max_rumble (aux 0, value[0..1]) / _start (aux 1, value[0] intensity, value[1] attack) / _stop (aux 2, value[0] duration) */
       OP_FOCUS = 27 }; /* hs camera_set_relative, just before its CAMERA at the same tick: arg the object (UINT32_MAX none), value[0..2] the
                         * object tag's bounding offset. The camera point is then an offset from the object's bounding sphere centre every tick
                         * (OpenCE camera_scripting.c scripted_camera_update; level.c cinematic_focus resolves the centre on the posed actor) */
typedef struct { uint32_t first, count, ticks, bsp; } scene_t;
typedef struct { uint32_t tick, op, arg, aux; float value[8]; } event_t;
_Static_assert(sizeof(scene_t) == 16 && sizeof(event_t) == 48, "DCCI layout");
/* campaign/cinematic_paths.bin 'DCRP' (beside cinematics.bin, optional): version 1, path count; per path samples u32, clip count u32, clip names
 * char[48] x count, then one 8 byte record per tick (x and y from the start in 1/1024 wu, yaw in pi / 32768 as i16, clip number, frame). A
 * scene without it keeps its actors' poses, as before. Version 2 (#288) adds after the paths: floor track count u32; per track samples u32, then
 * one i16 per tick (the floor height from the PATH origin in 1/256 wu), padded to 4 bytes. A PATH event's value[4] = track + 1 (0 none). */
#define CINEMATIC_OFFSET_MAX 500.0f   /* OP_OFFSET: each axis within +-500 wu (#288; was 100: an actor placed far from where he belongs). tools/assets/cutscene_profiles.py OFFSET_MAX holds the same number; NaN and infinity are refused by their bits (finite_f32.h) */
#define CINE_PATH_NAME 48
#define CINE_PATH_COUNT 64
#define CINE_PATH_CLIPS 12
#define CINE_PATH_TICKS 1024   /* the hangar marines' recorded walks are 613 and 637 ticks */
typedef struct { uint32_t samples, clip_count; char names[CINE_PATH_CLIPS][CINE_PATH_NAME]; uint8_t *data; } path_t;
static path_t paths[CINE_PATH_COUNT];
static uint32_t path_count;
/* #288: the floor under a recorded walk (d20 captain: the Chief climbs 1.4 wu up the ramp to Keyes; a held height sank him into it). Baked per use,
 * so a path walked from two places has two tracks; level.c's floor snap still looks 1 wu round it */
#define CINE_ZTRACK_COUNT 64
static int16_t *ztracks[CINE_ZTRACK_COUNT];
static uint32_t ztrack_len[CINE_ZTRACK_COUNT], ztrack_count;
/* campaign/cinematic_vpaths.bin 'DCCV' (beside cinematics.bin, optional): magic, version 1, path count u32; per path the byte size u32 and a DCVP v1 blob
 * (tools/assets/recorded_paths.py encode_path; vehicles spec P-C1 appendix "DCVP v1"), padded to 4 bytes.  Key positions are model origins (header flag 2).
 * Loaded into float positions (every key is a multiple of 1/128 wu, so the running sum is exact) and the raw quaternion shorts. */
#define CINE_VPATH_COUNT 48
#define CINE_VPATH_TICKS 2048
#define CINE_VPATH_BYTES (256 * 1024)
typedef struct { uint32_t ticks, stride, keys; float (*pos)[3]; int16_t (*q)[4]; } vpath_t;
static vpath_t vpaths[CINE_VPATH_COUNT];
static uint32_t vpath_count;
static int fp_vpath = -1;    /* OP_FIRST_PERSON: the look track (a vpath), -1 the unit's facing */
static float fp_start;
static scene_t scenes[CINEMATIC_MAX_SCENES];
static uint32_t scene_count;
static event_t *events;
static uint32_t event_count, next_event, end_event;
static cinematic_actor_t actors[CINEMATIC_MAX_ACTORS];
static cinematic_frame_t frame;
static int32_t cd_ms, cd_on;   /* OP_COUNTDOWN: the timer's milliseconds at cd_since (a scene tick), and whether it runs (shaders.c numeric_countdown_timer_milliseconds / .on) */
static uint32_t cd_since;
static int (*held_card_test)(uint32_t child_model, uint32_t parent_model);
void cinematic_set_held_card_test(int (*test)(uint32_t child_model, uint32_t parent_model)) { held_card_test = test; }
static cinematic_event_t pending[64];
static unsigned pending_read, pending_write;
static float elapsed_ticks, motion_start_ticks, camera_start, camera_end, camera_inverse, camera_from[7], camera_to[7];
static int focus_pending, eye_noted;           /* an OP_FOCUS waits for its CAMERA; level.c has reported the eye it drew (cinematic_note_eye) */
static uint32_t focus_pending_object;
static float focus_pending_offset[3], eye_drawn[3];
static int playing, failed;
/* player_effects.c:205 screen_fade_definition: colour, start (here the scene tick), ticks (-1 = NONE: no fade), fading out */
static struct { float rgb[3], start; int ticks, out; } fade;
typedef struct { float light[2], desat[2], t0, t1, tint[3], noise; int control, ever, video, over; } screen_fx_t;   /* the OpenCE cinematic parameters (rasterizer_cinematics.c:69) minus the convolution */
static screen_fx_t sfx;   /* OP_SCREEN_FX: the scene's */
/* #364: the same state in play (hs cinematic_screen_effect_* of a gameplay script, CAMP_SCREEN_FX), clocked by the game tick. OpenCE has one game state global
 * (rasterizer_cinematics.c:122 game_state_malloc): a baked scene's end hands its control, tint and the filter it reached to play (cinematic_stop). */
static screen_fx_t play_fx;
/* rasterizer_cinematics.c: start :193-214, stop :463-472, set_filter :246-283, set_filter_desaturation_tint :402-419; op 0 start (aux 1 = clear), 1 stop, 2 set_filter
 * (v[0..3] light lo hi, desaturation lo hi, v[5] seconds), 3 tint (v[0..2]), 4 video (aux overbright, v[0] noise). `tick`: the clock of the state (scene or game ticks). */
static void screen_fx_apply(screen_fx_t *s, uint32_t op, uint32_t aux, const float *v, float tick) {
    switch (op) {
    case 0: if (aux || !s->ever) { dce_memset(s->tint, 0, sizeof(s->tint)); s->video = 0; } s->ever = s->control = 1; break;   /* clear zeroes the parameters (the video too), not the ramp */
    case 1: s->control = 0; break;   /* the state is kept, only no longer applied */
    case 2:
        s->light[0] = v[0]; s->light[1] = v[1]; s->desat[0] = v[2]; s->desat[1] = v[3];
        s->t0 = tick; s->t1 = s->t0 + v[5] * 30.0f;
        s->video = 0;   /* set_filter forces the video off (:259-266) */
        break;
    case 4:   /* set_video memsets every parameter, zeroes the convolution and the filter (:424-436), video_on, overbright, noise */
        dce_memset(s->tint, 0, sizeof(s->tint)); s->light[0] = s->light[1] = s->desat[0] = s->desat[1] = 0;
        s->video = 1; s->over = (int)aux; s->noise = v[0];
        break;
    default: dce_memcpy(s->tint, v, sizeof(s->tint)); break;
    }
}

/* rasterizer_cinematics.c:286-385: while the script has control, fraction = pin((now - t0) / (t1 - t0)) with the game clock (ticks / 30), time 0 = at once; light
 * and desaturation = (1 - f) lo + f hi, 0..1; a black tint reads as green (global_real_rgb_green); both at 0 once the ramp has ended = no filter. 1: a filter to draw. */
static int screen_fx_eval(const screen_fx_t *s, float ticks, float *light_out, float *desat_out, float tint[3]) {
    float f = s->t1 > s->t0 ? (ticks - s->t0) / (s->t1 - s->t0) : 1.0f;
    f = shz_saturatef(f);
    const float light = shz_lerpf(s->light[0], s->light[1], f), desat = shz_lerpf(s->desat[0], s->desat[1], f);
    if (light <= 1e-6f && desat <= 1e-6f) return 0;
    *light_out = light > 1 ? 1 : light;
    *desat_out = desat > 1 ? 1 : desat;
    const int black = s->tint[0] == 0 && s->tint[1] == 0 && s->tint[2] == 0;
    tint[0] = 0; tint[1] = black ? 1.0f : s->tint[1]; tint[2] = 0;
    if (!black) { tint[0] = s->tint[0]; tint[2] = s->tint[2]; }
    return 1;
}

static const char *titles[] = {"THE PILLAR OF AUTUMN", "CAPTAIN KEYES", "ESCAPE FROM THE AUTUMN"};

/* Bit check remains valid under -ffast-math. */
static int finite_value(float value) {
    uint32_t bits;
    dce_memcpy(&bits, &value, 4);
    return (bits & 0x7f800000u) != 0x7f800000u;
}

void cinematic_stop(void) {
    if (sfx.ever) {   /* #364: the scene's end hands the one OpenCE state to play: control, tint, video, the filter as far as its ramp reached (held) */
        float light = 0, desat = 0, tint[3];
        const int lit = screen_fx_eval(&sfx, elapsed_ticks, &light, &desat, tint);
        play_fx = sfx;
        play_fx.light[0] = play_fx.light[1] = lit ? light : 0; play_fx.desat[0] = play_fx.desat[1] = lit ? desat : 0;
        play_fx.t0 = play_fx.t1 = 0;
    }
    playing = failed = 0;
    pending_read = pending_write = 0;
    dce_memset(actors, 0, sizeof(actors));
    dce_memset(&frame, 0, sizeof(frame));
    cd_ms = cd_on = 0; cd_since = 0;
    frame.actors = actors;
    frame.fov = 1.22173048f;
    elapsed_ticks = motion_start_ticks = camera_start = camera_end = camera_inverse = 0;
    frame.focus_object = UINT32_MAX;
    frame.fp_object = UINT32_MAX;
    fp_vpath = -1;
    focus_pending = eye_noted = 0;
    dce_memset(&sfx, 0, sizeof(sfx));
    dce_memset(&fade, 0, sizeof(fade));
    fade.ticks = -1;   /* player_effect_initialize_for_new_map: screen_fade.ticks = NONE */
}

void cinematic_unload(void) {
    cinematic_stop();
    cinematic_play_screen_fx_reset();   /* rasterizer_screen_effects_initialize_for_new_map */
    for (uint32_t i = 0; i < path_count; ++i) free(paths[i].data);
    dce_memset(paths, 0, sizeof(paths)); path_count = 0;
    for (uint32_t i = 0; i < ztrack_count; ++i) free(ztracks[i]);
    dce_memset(ztracks, 0, sizeof(ztracks)); ztrack_count = 0;
    for (uint32_t i = 0; i < vpath_count; ++i) { free(vpaths[i].pos); free(vpaths[i].q); }
    dce_memset(vpaths, 0, sizeof(vpaths)); vpath_count = 0;
    free(events); events = NULL; event_count = 0;
    dce_memset(scenes, 0, sizeof(scenes));
    scene_count = 0;
}

size_t cinematic_sfx_tags(unsigned bsp, uint32_t *out, size_t capacity) {
    if (!events || !out) return 0;
    size_t count = 0;
    for (unsigned scene = 0; scene < scene_count; scene++) {
        unsigned current = scenes[scene].bsp & CINEMATIC_SCENE_BSP;
        uint32_t end = scenes[scene].first + scenes[scene].count;
        for (uint32_t i = scenes[scene].first; i < end; i++) {
            const event_t *e = &events[i];
            if (e->op == OP_BSP) current = e->arg;
            if (e->op != OP_SFX || current != bsp) continue;
            size_t j = 0;
            while (j < count && out[j] != e->arg) j++;
            if (j == count && count < capacity) out[count++] = e->arg;
        }
    }
    return count;
}

/* Gather a scene's entire effect set before playback, including later BSPs. */
size_t cinematic_scene_sfx_tags(unsigned scene, uint32_t *out, size_t capacity) {
    if (!events || !out || scene >= scene_count) return 0;
    size_t count = 0;
    uint32_t end = scenes[scene].first + scenes[scene].count;
    for (uint32_t i = scenes[scene].first; i < end; ++i) {
        const event_t *e = &events[i];
        if (e->op != OP_SFX) continue;
        size_t j = 0;
        while (j < count && out[j] != e->arg) ++j;
        if (j == count && count < capacity) out[count++] = e->arg;
    }
    return count;
}

/* #148: the music loops a scene stops (OP_MUSIC_STOP) but never starts before that (no earlier OP_MUSIC of the same tag), each once: the scene expects the level's music already playing
 * (d20 cinematic_outro stops d20_06 at tick 325, OpenCE plays it on from gameplay). level.c starts them for a THEATRE cold start, which has no level before the scene. */
size_t cinematic_scene_orphan_music(unsigned scene, uint32_t *out, size_t capacity) {
    if (!events || !out || scene >= scene_count) return 0;
    size_t count = 0;
    uint32_t first = scenes[scene].first, end = first + scenes[scene].count;
    for (uint32_t i = first; i < end; ++i) {
        const event_t *e = &events[i];
        if (e->op != OP_MUSIC_STOP) continue;
        uint32_t k = first;
        while (k < i && !(events[k].op == OP_MUSIC && events[k].arg == e->arg)) ++k;
        if (k < i) continue;   /* the scene starts it itself */
        size_t j = 0;
        while (j < count && out[j] != e->arg) ++j;
        if (j == count && count < capacity) out[count++] = e->arg;
    }
    return count;
}

/* The effe tags a scene fires (OP_EFFECT, hs effect_new at a cutscene flag), each once: level.c preloads their sprite textures before the scene. */
size_t cinematic_scene_effect_tags(unsigned scene, uint32_t *out, size_t capacity) {
    if (!events || !out || scene >= scene_count) return 0;
    size_t count = 0;
    uint32_t end = scenes[scene].first + scenes[scene].count;
    for (uint32_t i = scenes[scene].first; i < end; ++i) {
        const event_t *e = &events[i];
        if (e->op != OP_EFFECT) continue;
        size_t j = 0;
        while (j < count && out[j] != e->arg) ++j;
        if (j == count && count < capacity) out[count++] = e->arg;
    }
    return count;
}

int cinematic_scene_has_paths(unsigned scene) {
    if (!events || scene >= scene_count) return 0;
    uint32_t end = scenes[scene].first + scenes[scene].count;
    for (uint32_t i = scenes[scene].first; i < end; ++i)
        if (events[i].op == OP_PATH) return 1;
    return 0;
}

static void add_model(uint32_t tag, uint32_t *out, size_t capacity, size_t *count) {
    for (size_t i = 0; i < *count; ++i)
        if (out[i] == tag) return;
    if (*count < capacity) out[(*count)++] = tag;
}

/* Include actors carried across BSP switches, not only ones created there.
 * The opening keeps fighterbombers alive when it switches from space to a10a. */
size_t cinematic_model_tags(unsigned scene, unsigned bsp, uint32_t *out, size_t capacity) {
    if (!events || !out || scene >= scene_count) return 0;
    size_t count = 0;
    unsigned current = scenes[scene].bsp & CINEMATIC_SCENE_BSP;
    struct { uint32_t object, model, recording_token; } active[CINEMATIC_MAX_ACTORS];
    size_t active_count = 0;
    uint32_t end = scenes[scene].first + scenes[scene].count;
    for (uint32_t i = scenes[scene].first; i < end; ++i) {
        const event_t *e = &events[i];
        if (e->op == OP_BSP) current = e->arg;
        else if (e->op == OP_CAMERA) current = e->aux;
        else if (e->op == OP_CREATE) {
            size_t j = 0;
            while (j < active_count && active[j].object != e->arg) ++j;
            if (j == active_count && active_count < CINEMATIC_MAX_ACTORS) ++active_count;
            if (j < active_count) {
                active[j].object = e->arg;
                active[j].model = e->aux;
                active[j].recording_token = 0;
            }
            if (current == bsp) add_model(e->aux, out, capacity, &count);
        } else if (e->op == OP_RECORDING) {
            for (size_t j = 0; j < active_count; ++j)
                if (active[j].object == e->arg) {
                    active[j].recording_token = e->aux;
                    break;
                }
        } else if (e->op == OP_DESTROY) {
            for (size_t j = 0; j < active_count; ++j)
                if (active[j].object == e->arg &&
                    (!e->aux || active[j].recording_token == e->aux)) {
                    active[j] = active[--active_count];
                    break;
                }
        } else if (e->op == OP_CLEAR) active_count = 0;
        if ((e->op == OP_BSP || e->op == OP_CAMERA) && current == bsp) {
            for (size_t j = 0; j < active_count; ++j)
                add_model(active[j].model, out, capacity, &count);
        }
    }
    return count;
}

/* Source object_beautify sets the movie-star flag on a live object. Reserve mesh
 * texture VRAM for every model that becomes a movie star anywhere in this scene;
 * the renderer still chooses mesh per actor, so other instances can use cards. */
size_t cinematic_movie_star_models(unsigned scene, uint32_t *out, size_t capacity) {
    if (!events || !out || scene >= scene_count) return 0;
    size_t count = 0, active_count = 0;
    struct { uint32_t object, model, recording_token; } active[CINEMATIC_MAX_ACTORS];
    uint32_t end = scenes[scene].first + scenes[scene].count;
    for (uint32_t i = scenes[scene].first; i < end; ++i) {
        const event_t *e = &events[i];
        if (e->op == OP_CREATE) {
            size_t j = 0;
            while (j < active_count && active[j].object != e->arg) ++j;
            if (j == active_count && active_count < CINEMATIC_MAX_ACTORS) ++active_count;
            if (j < active_count) {
                active[j].object = e->arg;
                active[j].model = e->aux;
                active[j].recording_token = 0;
            }
        } else if (e->op == OP_RECORDING) {
            for (size_t j = 0; j < active_count; ++j)
                if (active[j].object == e->arg) active[j].recording_token = e->aux;
        } else if (e->op == OP_BEAUTIFY && e->aux) {
            for (size_t j = 0; j < active_count; ++j)
                if (active[j].object == e->arg) {
                    add_model(active[j].model, out, capacity, &count);
                    break;
                }
        } else if (e->op == OP_DESTROY) {
            for (size_t j = 0; j < active_count; ++j)
                if (active[j].object == e->arg &&
                    (!e->aux || active[j].recording_token == e->aux)) {
                    active[j] = active[--active_count];
                    break;
                }
        } else if (e->op == OP_CLEAR) active_count = 0;
    }
    return count;
}

/* How the actors of each model appear in one BSP: explicit card actors (REPRESENTATION 2, chosen in the editor),
 * hidden actors (HIDE: only CINEMATIC_USE_HIDDEN, so a model every actor of which is hidden loads no texture) and actors that keep their mesh, in ONE scan of the actor lifecycle (CREATE resets the representation, RECORDING tokens
 * guard DESTROY, CLEAR empties). Loading uses it for the per-shot VRAM boundary; a model with both flags is a mixed
 * model (cards and meshes of one tag in one BSP), which the renderer draws per actor.
 * Mesh use is sampled once per tick, after that tick's CREATE + REPRESENTATION pair has settled; card use is also taken
 * when a BSP/CAMERA event shows the BSP and when the REPRESENTATION lands, so a card that lives within one tick counts. */
static void add_use(uint32_t tag, unsigned flags, cinematic_model_use_t *out, size_t capacity, size_t *count) {
    for (size_t i = 0; i < *count; ++i)
        if (out[i].tag == tag) { out[i].flags |= (uint8_t)flags; return; }
    if (*count < capacity) {
        out[*count].tag = tag;
        out[*count].flags = (uint8_t)flags;
        ++*count;
    }
}

size_t cinematic_model_uses(unsigned scene, unsigned bsp, cinematic_model_use_t *out, size_t capacity) {
    if (!events || !out || scene >= scene_count) return 0;
    size_t count = 0, active_count = 0;
    struct { uint32_t object, model, recording_token; uint8_t card, mesh_forced, hidden, held; } active[CINEMATIC_MAX_ACTORS];   /* held: a weapon in a non-hero's hand (held_card_test): its card, like card */
    uint32_t end = scenes[scene].first + scenes[scene].count;
    unsigned current = scenes[scene].bsp & CINEMATIC_SCENE_BSP;
    uint32_t i = scenes[scene].first;
    while (i < end) {
        uint32_t tick = events[i].tick;
        do {
            const event_t *e = &events[i++];
            if (e->op == OP_BSP) current = e->arg;
            else if (e->op == OP_CAMERA) current = e->aux;
            if (e->op == OP_CREATE) {
                size_t j = 0;
                while (j < active_count && active[j].object != e->arg) ++j;
                if (j == active_count && active_count < CINEMATIC_MAX_ACTORS) ++active_count;
                if (j < active_count) {
                    active[j].object = e->arg;
                    active[j].model = e->aux;
                    active[j].recording_token = 0;
                    active[j].card = 0;
                    active[j].mesh_forced = 0;
                    active[j].hidden = 0;
                    active[j].held = 0;
                }
            } else if (e->op == OP_ATTACH || e->op == OP_DETACH) {   /* a weapon model in a non-hero's hand is a card (held_card_test); detached, it is a prop again */
                size_t c = 0, p = 0;
                while (c < active_count && active[c].object != e->arg) ++c;
                while (p < active_count && active[p].object != e->aux) ++p;
                if (c < active_count && p < active_count) {
                    active[c].held = e->op == OP_ATTACH && held_card_test && held_card_test(active[c].model, active[p].model);
                    if (active[c].held && !active[c].hidden && current == bsp) add_use(active[c].model, CINEMATIC_USE_CARD, out, capacity, &count);
                }
            } else if (e->op == OP_REPRESENTATION && e->aux <= 2) {
                for (size_t j = 0; j < active_count; ++j)
                    if (active[j].object == e->arg) {
                        active[j].card = e->aux == 2;
                        active[j].mesh_forced = e->aux == 1;
                        if (active[j].card && !active[j].hidden && current == bsp)
                            add_use(active[j].model, CINEMATIC_USE_CARD, out, capacity, &count);
                        break;
                    }
            } else if (e->op == OP_HIDE) {
                for (size_t j = 0; j < active_count; ++j)
                    if (active[j].object == e->arg) active[j].hidden = 1;
            } else if (e->op == OP_RECORDING) {
                for (size_t j = 0; j < active_count; ++j)
                    if (active[j].object == e->arg) active[j].recording_token = e->aux;
            } else if (e->op == OP_DESTROY) {
                for (size_t j = 0; j < active_count; ++j)
                    if (active[j].object == e->arg &&
                        (!e->aux || active[j].recording_token == e->aux)) {
                        active[j] = active[--active_count];
                        break;
                    }
            } else if (e->op == OP_CLEAR) active_count = 0;
            if ((e->op == OP_BSP || e->op == OP_CAMERA) && current == bsp)
                for (size_t j = 0; j < active_count; ++j)
                    if ((active[j].card || active[j].held) && !active[j].hidden) add_use(active[j].model, CINEMATIC_USE_CARD, out, capacity, &count);
        } while (i < end && events[i].tick == tick);
        if (current == bsp)
            for (size_t j = 0; j < active_count; ++j)
                add_use(active[j].model, active[j].hidden ? CINEMATIC_USE_HIDDEN : active[j].card || active[j].held ? CINEMATIC_USE_CARD :
                        active[j].mesh_forced ? CINEMATIC_USE_MESH | CINEMATIC_USE_MESH_FORCED : CINEMATIC_USE_MESH,
                        out, capacity, &count);
    }
    return count;
}

/* The two views of cinematic_model_uses, kept for callers that want a plain tag list. */
static size_t uses_with(unsigned scene, unsigned bsp, unsigned flag, uint32_t *out, size_t capacity) {
    cinematic_model_use_t uses[CINEMATIC_MAX_ACTORS];
    size_t total = cinematic_model_uses(scene, bsp, uses, CINEMATIC_MAX_ACTORS), count = 0;
    if (!out) return 0;
    for (size_t i = 0; i < total && count < capacity; ++i)
        if (uses[i].flags & flag) out[count++] = uses[i].tag;
    return count;
}

size_t cinematic_card_model_tags(unsigned scene, unsigned bsp, uint32_t *out, size_t capacity) {
    return uses_with(scene, bsp, CINEMATIC_USE_CARD, out, capacity);
}

size_t cinematic_mesh_model_tags(unsigned scene, unsigned bsp, uint32_t *out, size_t capacity) {
    return uses_with(scene, bsp, CINEMATIC_USE_MESH, out, capacity);
}

static int validate_event(const event_t *e) {
    if ((e->op == OP_ATTACH || e->op == OP_DETACH || e->op == OP_VARIANT) && (e->arg >= 65536 || e->aux >= 65536)) return 0;

    if (e->op < OP_BSP || (e->op > OP_MARKER_EFFECT && e->op != OP_FIRST_PERSON && e->op != OP_HERO && e->op != OP_TITLE && e->op != OP_SOUND_CLASS && e->op != OP_EMOTION && e->op != OP_MODEL_TINT && e->op != OP_FIRE && e->op != OP_COUNTDOWN && e->op != OP_SCREEN_FX && e->op != OP_FIRE_SOUND && e->op != OP_LIGHTS) || e->tick > 108000) return 0;
    if (e->op == OP_FIRE_SOUND && (e->arg >= 65536 || e->aux >= 65536 || !(e->value[0] >= 1.0f && e->value[0] <= 3600.0f) || !(e->value[1] >= 1.0f && e->value[1] <= 60.0f))) return 0;
    if (e->op == OP_COUNTDOWN && (e->arg || e->aux > 2 || !(e->value[0] >= 0.0f && e->value[0] <= 16000000.0f) || !(e->value[1] >= 0.0f && e->value[1] <= 1.0f))) return 0;
    if (e->op == OP_FIRE && (e->arg >= 65536 || e->aux < 1 || e->aux > 3600 || !(e->value[3] >= 0.0f && e->value[3] < 256.0f) || !(e->value[0] > -100000.0f && e->value[0] < 100000.0f) ||
                             !(e->value[1] > -100000.0f && e->value[1] < 100000.0f) || !(e->value[2] > -100000.0f && e->value[2] < 100000.0f) || !(e->value[4] > -100.0f && e->value[4] < 100.0f) ||
                             !(e->value[5] > -100.0f && e->value[5] < 100.0f) || !(e->value[6] > -100.0f && e->value[6] < 100.0f))) return 0;
    if (e->op == OP_MODEL_TINT && (e->arg || e->aux || !(e->value[0] >= 0.0f && e->value[0] <= 8.0f) || !(e->value[1] >= 0.0f && e->value[1] <= 8.0f) ||
                                   !(e->value[2] >= 0.0f && e->value[2] <= 8.0f) || !(e->value[3] >= 0.0f && e->value[3] <= 8.0f))) return 0;
    if (e->op == OP_EMOTION && (e->arg >= 65536 || e->aux >= 4096)) return 0;
    if (e->op == OP_SOUND_CLASS && (e->arg >= 14 || e->aux > 32767 || !(e->value[0] >= 0.0f && e->value[0] <= 1.0f))) return 0;
    if (e->op == OP_FIRST_PERSON && (e->arg >= 65536 || (e->aux != UINT32_MAX && e->aux >= CINE_VPATH_COUNT) || !(e->value[0] >= 0 && e->value[0] <= 5) ||
                                     e->value[4] < -1 || e->value[4] >= 64 || e->value[4] != (int)e->value[4])) return 0;
    if (e->op == OP_MARKER_EFFECT && (e->arg >= 65536 || e->aux >= 65536 || e->value[7] < 0 || e->value[7] >= 64 || e->value[7] != (int)e->value[7])) return 0;
    if (e->op == OP_DEVICE && (e->arg >= 65536 || e->aux > 2 || e->value[0] < 0 || e->value[0] > 1)) return 0;
    if (e->op == OP_SHAKE && (e->arg || e->aux > 1)) return 0;
    if (e->op == OP_RUMBLE && (e->arg || e->aux > 2)) return 0;
    if (e->op == OP_VELOCITY && (e->arg >= 65536 || e->aux)) return 0;
    if (e->op == OP_EFFECT && (e->arg >= 65536 || e->aux || e->value[3] < -100 || e->value[3] > 100 || e->value[4] < -100 || e->value[4] > 100)) return 0;
    if (e->op == OP_FOCUS && e->arg >= 65536 && e->arg != UINT32_MAX) return 0;
    const int own_range = e->op == OP_TITLE ? 5 : e->op == OP_COUNTDOWN ? 0 : -1;   /* the title's packed colour and the countdown's value: their own checks above and below */
    for (int i = 0; i < 8; ++i)
        if (!finite_value(e->value[i]) || (i != own_range && (e->value[i] < -1000000 || e->value[i] > 1000000))) return 0;
    if (e->op == OP_ATTACH && (e->value[7] < -1 || e->value[7] >= 64 || e->value[7] != (int)e->value[7])) return 0;
    if (e->op == OP_BSP && e->arg >= MAP_MAX_BSPS) return 0;
    if (e->op == OP_CAMERA && (e->aux >= MAP_MAX_BSPS || e->value[6] < 0.05f || e->value[6] > 3.14f ||
                             e->value[7] < 0 || e->value[7] > 108000)) return 0;
    if ((e->op == OP_CAMERA || e->op == OP_CREATE || e->op == OP_MOVE) &&
        (e->value[3] < -100 || e->value[3] > 100 || e->value[4] < -100 || e->value[4] > 100 ||
         e->value[5] < -100 || e->value[5] > 100)) return 0;
    if (e->op == OP_CREATE && (e->arg >= 65536 || e->aux >= 65536 || e->value[6] < 0 ||
                              e->value[6] > 10000 || e->value[7] < 0 || e->value[7] > 1023 ||
                              (int)e->value[7] != e->value[7] || ((int)e->value[7] & 8))) return 0;
    if (e->op == OP_SCALE && (e->value[0] < 0 || e->value[0] > 10000 || !(e->value[1] >= 0) || e->value[1] > 32767 || e->value[1] != (int)e->value[1])) return 0;
    if (e->op == OP_ANIMATION && (e->arg >= 65536 ||
        (e->aux != UINT32_MAX && (e->aux >= 4096 || e->value[0] < 1 || e->value[0] > 65535 || !(e->value[1] >= 0) || e->value[1] >= e->value[0] ||
                              (e->value[2] != 0.0f && e->value[2] != 1.0f) ||
                              (e->value[3] != 0.0f && e->value[3] != 1.0f) ||
                              (e->value[4] != 0.0f && e->value[4] != 1.0f) || !(e->value[5] >= -3.5f && e->value[5] <= 3.5f))))) return 0;
    if (e->op == OP_RECORDING && (e->arg >= 65536 || e->aux > 8192 ||
                                  e->value[0] < 0 || e->value[0] > 1024)) return 0;
    if (e->op == OP_DESTROY && e->aux > 8192) return 0;
    if (e->op == OP_PATH && (e->arg >= 65536 || e->aux >= CINE_PATH_COUNT)) return 0;
    if (e->op == OP_VPATH && (e->arg >= 65536 || e->aux >= CINE_VPATH_COUNT)) return 0;
    if (e->op == OP_BEAUTIFY && (e->arg >= 65536 || e->aux > 1)) return 0;
    if (e->op == OP_REPRESENTATION && (e->arg >= 65536 || e->aux < 1 || e->aux > 2)) return 0;
    if (e->op == OP_LOD && (e->arg >= 65536 || e->aux < 1 || e->aux > 2)) return 0;
    if (e->op == OP_HIDE && (e->arg >= 65536 || e->aux != 1)) return 0;
    if (e->op == OP_HERO && (e->arg >= 65536 || e->aux < 1 || e->aux > 2)) return 0;
    if (e->op == OP_LIGHTS && (e->arg >= 65536 || e->aux != 1)) return 0;
    if (e->op == OP_TITLE && (e->arg >= 65536 || e->aux >= 8192 ||
                              (e->value[6] != 0.0f && (e->value[6] != 1.0f || !(e->value[0] >= 0 && e->value[0] <= 640) || !(e->value[1] >= 0 && e->value[1] <= 480) || (e->value[2] != 0.0f && e->value[2] != 1.0f) ||
                                                       !(e->value[3] >= 0 && e->value[3] <= 600) || !(e->value[4] >= 0 && e->value[4] <= 600) || !(e->value[5] >= 0 && e->value[5] <= 16777215.0f))))) return 0;
    if (e->op == OP_OFFSET && (e->arg >= 65536 || e->aux != 1 || !finite_f32(e->value[0]) || !finite_f32(e->value[1]) || !finite_f32(e->value[2]) || !finite_f32(e->value[3]) || e->value[0] < -CINEMATIC_OFFSET_MAX || e->value[0] > CINEMATIC_OFFSET_MAX ||
                               e->value[1] < -CINEMATIC_OFFSET_MAX || e->value[1] > CINEMATIC_OFFSET_MAX || e->value[2] < -CINEMATIC_OFFSET_MAX || e->value[2] > CINEMATIC_OFFSET_MAX ||
                               e->value[3] < -3.2f || e->value[3] > 3.2f)) return 0;
    if (e->op == OP_NEAR && (e->arg || e->aux || e->value[0] < 0 || e->value[0] > 1)) return 0;
    if (e->op == OP_FADE && (e->arg > 1 || e->aux > 32767 || e->value[0] < 0 || e->value[0] > 1 ||
                             e->value[1] < 0 || e->value[1] > 1 || e->value[2] < 0 || e->value[2] > 1)) return 0;
    if (e->op == OP_SCREEN_FX && (e->arg > 4 || (e->arg == 0 && e->aux > 1) || (e->arg == 4 && (e->aux > 2 || !(e->value[0] >= 0 && e->value[0] <= 1))) ||
                                  (e->arg == 2 && (e->value[0] < 0 || e->value[0] > 1 || e->value[1] < 0 || e->value[1] > 1 || e->value[2] < 0 || e->value[2] > 1 ||
                                                   e->value[3] < 0 || e->value[3] > 1 || e->value[4] != 1.0f || e->value[5] < 0 || e->value[5] > 600)) ||
                                  (e->arg == 3 && (e->value[0] < 0 || e->value[0] > 1 || e->value[1] < 0 || e->value[1] > 1 || e->value[2] < 0 || e->value[2] > 1)))) return 0;
    if ((e->op == OP_SOUND || e->op == OP_MUSIC || e->op == OP_MUSIC_STOP || e->op == OP_SFX || e->op == OP_SOUND_STOP) &&
        (e->arg >= 65536 || e->aux > 255)) return 0;
    return 1;
}

/* The baked paths beside the scene file; absent is fine, a file that is there must be sound. */
static int load_paths(const char *scene_file) {
    char name[160];
    const char *slash = strrchr(scene_file, '/'), *back = strrchr(scene_file, 0x5c);   /* the host tests run on Windows paths */
    if (back > slash) slash = back;
    size_t directory = slash ? (size_t)(slash - scene_file) + 1 : 0;
    if (directory + sizeof("cinematic_paths.bin") > sizeof(name)) return -1;
    dce_memcpy(name, scene_file, directory);
    strcpy(name + directory, "cinematic_paths.bin");
    FILE *file = fopen(name, "rb");
    if (!file) return 0;
    uint32_t head[3];
    int result = -1;
    if (fread(head, 4, 3, file) != 3 || memcmp(head, "DCRP", 4) || (head[1] != 1 && head[1] != 2) || head[2] > CINE_PATH_COUNT) goto done;
    for (uint32_t i = 0; i < head[2]; ++i) {
        path_t *path = &paths[i];
        uint32_t counts[2];
        if (fread(counts, 4, 2, file) != 2 || !counts[0] || counts[0] > CINE_PATH_TICKS || !counts[1] || counts[1] > CINE_PATH_CLIPS) goto done;
        path->samples = counts[0]; path->clip_count = counts[1];
        path_count = i + 1;   /* from here unload frees this one too */
        if (fread(path->names, CINE_PATH_NAME, counts[1], file) != counts[1]) goto done;
        for (uint32_t k = 0; k < counts[1]; ++k) if (!memchr(path->names[k], 0, CINE_PATH_NAME) || !path->names[k][0]) goto done;
        path->data = malloc((size_t)counts[0] * 8);
        if (!path->data || fread(path->data, 8, counts[0], file) != counts[0]) goto done;
        for (uint32_t k = 0; k < counts[0]; ++k) if (path->data[k * 8 + 6] >= counts[1]) goto done;
    }
    if (head[1] == 2) {   /* #288: the floor tracks */
        uint32_t count, samples;
        if (fread(&count, 4, 1, file) != 1 || !count || count > CINE_ZTRACK_COUNT) goto done;
        for (uint32_t i = 0; i < count; ++i) {
            if (fread(&samples, 4, 1, file) != 1 || !samples || samples > CINE_PATH_TICKS) goto done;
            ztracks[i] = malloc((size_t)samples * 2 + 2);
            if (!ztracks[i]) goto done;
            ztrack_len[i] = samples; ztrack_count = i + 1;   /* from here unload frees this one too */
            if (fread(ztracks[i], 2, (samples + 1) & ~1u, file) != ((samples + 1) & ~1u)) goto done;   /* the i16s and their pad to 4 bytes */
        }
    }
    result = fgetc(file) == EOF && !ferror(file) ? 0 : -1;
done:
    fclose(file);
    return result;
}

/* The baked vehicle paths beside the scene file; absent is fine, a file that is there must be sound (every DCVP header, size and key checked). */
static int load_vpaths(const char *scene_file) {
    char name[256];
    const char *slash = strrchr(scene_file, '/'), *back = strrchr(scene_file, 0x5c);
    if (back > slash) slash = back;
    size_t directory = slash ? (size_t)(slash - scene_file) + 1 : 0;
    if (directory + sizeof("cinematic_vpaths.bin") > sizeof(name)) return -1;
    dce_memcpy(name, scene_file, directory);
    strcpy(name + directory, "cinematic_vpaths.bin");
    FILE *file = fopen(name, "rb");
    if (!file) return 0;
    uint32_t head[3], total = 12;
    uint8_t *blob = NULL;
    int result = -1;
    if (fread(head, 4, 3, file) != 3 || memcmp(head, "DCCV", 4) || head[1] != 1 || !head[2] || head[2] > CINE_VPATH_COUNT) goto done;
    for (uint32_t i = 0; i < head[2]; ++i) {
        uint32_t size;
        if (fread(&size, 4, 1, file) != 1 || size < 32 + 14 * 2 || size > 32 + 14 * (CINE_VPATH_TICKS + 1)) goto done;
        total += 4 + size + ((4 - (size & 3)) & 3);
        if (total > CINE_VPATH_BYTES) goto done;
        free(blob);
        blob = malloc(size);
        if (!blob || fread(blob, 1, size, file) != size) goto done;
        for (uint32_t pad = (4 - (size & 3)) & 3; pad; --pad) if (fgetc(file) == EOF) goto done;
        uint16_t version, stride;
        uint32_t ticks, keys, flags;
        float start[3];
        dce_memcpy(&version, blob + 4, 2); dce_memcpy(&stride, blob + 6, 2);
        dce_memcpy(&ticks, blob + 8, 4); dce_memcpy(&keys, blob + 12, 4); dce_memcpy(&flags, blob + 16, 4); dce_memcpy(start, blob + 20, 12);
        if (memcmp(blob, "DCVP", 4) || version != 1 || stride < 1 || stride > 64 || ticks < 2 || ticks > CINE_VPATH_TICKS ||
            keys != (ticks - 1 + stride - 1) / stride + 1 || size != 32 + 14 * keys || (flags & ~3u)) goto done;
        for (int k = 0; k < 3; ++k) if (!finite_value(start[k]) || start[k] < -100000 || start[k] > 100000) goto done;
        vpath_t *p = &vpaths[i];
        p->ticks = ticks; p->stride = stride; p->keys = keys;
        p->pos = malloc((size_t)keys * sizeof(*p->pos));
        p->q = malloc((size_t)keys * sizeof(*p->q));
        vpath_count = i + 1;   /* from here unload frees this one too */
        if (!p->pos || !p->q) goto done;
        float at[3] = { start[0], start[1], start[2] };
        for (uint32_t k = 0; k < keys; ++k) {
            int16_t row[7];
            dce_memcpy(row, blob + 32 + 14 * k, 14);
            for (int c = 0; c < 3; ++c) { at[c] += (float)row[c] * (1.0f / 128.0f); p->pos[k][c] = at[c]; }
            float len2 = 0;
            for (int c = 0; c < 4; ++c) { p->q[k][c] = row[3 + c]; len2 += (float)row[3 + c] * (float)row[3 + c]; }
            len2 *= 1.0f / (32767.0f * 32767.0f);
            if (len2 < 0.5f || len2 > 1.5f) goto done;   /* a unit quaternion within the rounding of 16 bits */
        }
        for (int c = 0; c < 3; ++c) if (!finite_value(at[c]) || at[c] < -100000 || at[c] > 100000) goto done;
    }
    result = fgetc(file) == EOF && !ferror(file) ? 0 : -1;
done:
    free(blob);
    fclose(file);
    return result;
}

/* OpenCE camera/camera_scripting.c:288 vectors3d_from_euler_angles3d (math/real_math.c:391 -> matrix_math.c:656-686): forward and up are rows 0 and 2
 * of matrix4x3_rotation_from_angles:
 *   forward = (cy cp, sy cr - cy sp sr, cy sp cr + sy sr), up = (-sp, -cp sr, cp cr).
 * set_camera (level.c) wants forward = (cp' cy', cp' sy', sp'), right = (sy', -cy', 0), up = (-sp' cy', -sp' sy', cp') rolled about forward,
 * so y' = atan2(f.y, f.x), p' = asin(f.z), r' = atan2(-up.right0, up.up0). Checked against OpenCE's forward and up on 20000 random poses
 * and on all 292 a10 camera points. SH4ZAM (2026-11-08: approximate maths allowed): atan2_refined / asin_refined, not libm; worst
 * axis error against OpenCE 1.5e-5 on the host (the float sin / cos, as with libm; tests/camera_angles_test.c pins 5e-5), on the SH-4 up to
 * one fsca step more on an angle (atan2_refined.h: 9.6e-5 rad, 0.05 px). */
void cinematic_camera_angles(float yaw, float pitch, float roll, float out[3]) {
    shz_sincos_t y = shz_sincosf(yaw), p = shz_sincosf(pitch), r = shz_sincosf(roll);
    float fx = y.cos * p.cos, fy = y.sin * r.cos - y.cos * p.sin * r.sin, fz = y.cos * p.sin * r.cos + y.sin * r.sin;
    float ux = -p.sin, uy = -p.cos * r.sin, uz = p.cos * r.cos;
    float yaw2 = atan2_refined(fy, fx), pitch2 = asin_refined(fz);
    shz_sincos_t y2 = shz_sincosf(yaw2), p2 = shz_sincosf(pitch2);
    float rx = y2.sin, ry = -y2.cos;                                   /* right0 */
    float upx = -p2.sin * y2.cos, upy = -p2.sin * y2.sin, upz = p2.cos;   /* up0 */
    const shz_vec3_t u = shz_vec3_init(ux, uy, uz);
    float roll2 = atan2_refined(-shz_vec2_dot(shz_vec2_init(ux, uy), shz_vec2_init(rx, ry)), shz_vec3_dot(u, shz_vec3_init(upx, upy, upz)));
    out[0] = yaw2; out[1] = pitch2; out[2] = roll2;
}

int cinematic_load(const char *path) {
    cinematic_unload();
    char fallback[64];
    snprintf(fallback, sizeof(fallback), "%s/campaign/cinematics.bin", map_root());
    FILE *file = fopen(path ? path : fallback, "rb");
    if (!file) return -1;
    uint32_t head[6];
    if (fread(head, 1, sizeof(head), file) != sizeof(head) || memcmp(head, "DCCI", 4) ||
        head[1] != 1 || !head[2] || head[2] > CINEMATIC_MAX_SCENES || !head[3] || head[3] > 8192 || head[4] != 48 || head[5] ||
        fread(scenes, sizeof(scene_t), head[2], file) != head[2]) goto invalid;
    scene_count = head[2];
    event_count = head[3];
    events = malloc(event_count * sizeof(event_t));
    if (!events || fread(events, sizeof(event_t), event_count, file) != event_count ||
        fgetc(file) != EOF || ferror(file)) goto invalid;
    if (load_paths(path ? path : fallback) < 0 || load_vpaths(path ? path : fallback) < 0) goto invalid;
    for (uint32_t n = 0; n < event_count; ++n) {   /* OpenCE's camera angles, once: cinematic_camera_angles */
        event_t *e = &events[n];
        if (e->op == OP_CAMERA && e->value[6] == 0.0f) e->value[6] = 1.22173047f;   /* a point with no field of view (d20 outro_1, outro_2): camera_scripting.c:292-295 scripted_camera_set */
        if (e->op == OP_CAMERA && finite_value(e->value[3]) && finite_value(e->value[4]) && finite_value(e->value[5]) &&
            e->value[3] >= -100 && e->value[3] <= 100 && e->value[4] >= -100 && e->value[4] <= 100 && e->value[5] >= -100 && e->value[5] <= 100)
            cinematic_camera_angles(e->value[3], e->value[4], e->value[5], e->value + 3);
    }
    uint32_t expected_first = 0;
    for (unsigned i = 0; i < scene_count; ++i) {
        const scene_t *scene = &scenes[i];
        if (scene->first != expected_first || !scene->count || scene->first > event_count ||
            scene->count > event_count - scene->first || !scene->ticks || scene->ticks > 108000 || (scene->bsp & CINEMATIC_SCENE_BSP) >= MAP_MAX_BSPS ||
            (scene->bsp & 0xc00u) ||
            (((scene->bsp & CINEMATIC_SCENE_MERGED_MASK) >> CINEMATIC_SCENE_MERGED_SHIFT) > scene_count) ||
            (scene->bsp >> CINEMATIC_SCENE_LOCK_SHIFT) > scene->ticks)
            goto invalid;
        expected_first += scene->count;
        int camera_seen = 0;
        uint32_t last_tick = 0;
        for (uint32_t n = scene->first; n < expected_first; ++n) {
            const event_t *e = &events[n];
            if (!validate_event(e) || e->tick < last_tick || e->tick > scene->ticks) goto invalid;
            if (e->op == OP_CAMERA && !e->tick) camera_seen = 1;
            last_tick = e->tick;
        }
        if (!camera_seen) goto invalid;
    }
    if (expected_first != event_count) goto invalid;
    fclose(file);
    return 0;
invalid:
    fclose(file);
    cinematic_unload();
    return -1;
}

static void sample_camera(float tick) {
    float t = camera_end > camera_start ? (tick - camera_start) * camera_inverse : 1;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    float result[7];
    for (unsigned i = 0; i < 7; ++i) {
        float delta = camera_to[i] - camera_from[i];
        if (i >= 3 && i <= 5) {
            while (delta > 3.14159265f) delta -= 6.28318531f;
            while (delta < -3.14159265f) delta += 6.28318531f;
        }
        result[i] = camera_from[i] + delta * t;
    }
    dce_memcpy(frame.eye, result, 12);
    frame.yaw = result[3]; frame.pitch = result[4]; frame.roll = result[5]; frame.fov = result[6];
    frame.focus_t = t;   /* a relative camera: level.c places the eye at from + (centre + point - from) * t */
    dce_memcpy(frame.focus_from, camera_from, 12); dce_memcpy(frame.focus_point, camera_to, 12);
}

void cinematic_note_eye(const float eye[3]) { dce_memcpy(eye_drawn, eye, 12); eye_noted = 1; }

static cinematic_actor_t *find_actor(uint32_t object_index) {
    for (uint32_t i = 0; i < frame.actor_count; ++i)
        if (actors[i].object_index == object_index) return &actors[i];
    return NULL;
}

/* The world pose level.c cinematic_mount drew an attached actor at: kept, so a detach leaves it there (OpenCE objects.c:2180-2214 object_detach converts the
 * parent-local pose to world with the parent's node matrix). A pending detach (OP_DETACH) ends here, on the first pose drawn after it. */
void cinematic_actor_pose(uint32_t object, const float position[3], float yaw, float pitch, float roll) {
    cinematic_actor_t *a=find_actor(object);
    if(a && a->parent_object != UINT32_MAX) {
        dce_memcpy(a->position,position,12);a->yaw=yaw;a->pitch=pitch;a->roll=roll;
        if(a->detach_pending) { a->parent_object=UINT32_MAX; a->detach_pending=0; }
    }
}

/* A pending detach whose parent goes first (OP_DESTROY, a teleport): it ends where the actor stands (no marker to place it on). */
static void detach_now(cinematic_actor_t *a) { a->parent_object = UINT32_MAX; a->detach_pending = 0; }

static void update_paths(float ticks);
static void update_vpaths(float ticks);

void cinematic_set_mouth_aperture(uint32_t source_object, float aperture) {
    if (!(aperture >= 0.0f)) aperture = 0.0f;
    if (aperture > 1.0f) aperture = 1.0f;
    for (uint32_t i = 0; i < frame.actor_count; ++i) {
        cinematic_actor_t *actor = &actors[i];
        float target = actor->object_index == source_object ? aperture : 0.0f;
        /* OpenCE units.c unit_set_mouth_aperture: clamp delta to +/- 0.3. */
        float delta = target - actor->mouth_aperture;
        if (delta > 0.3f) delta = 0.3f;
        if (delta < -0.3f) delta = -0.3f;
        actor->mouth_aperture += delta;
    }
}

static int apply(const event_t *e) {
    cinematic_actor_t *actor;
    switch (e->op) {
    case OP_BSP: frame.bsp = e->arg; break;
    case OP_FOCUS:
        focus_pending = 1; focus_pending_object = e->arg; dce_memcpy(focus_pending_offset, e->value, 12);
        break;
    case OP_CAMERA:
        sample_camera((float)e->tick);
        dce_memcpy(camera_from, frame.focus_object != UINT32_MAX && eye_noted ? eye_drawn : frame.eye, 12);   /* a relative shot's eye is level.c's */
        frame.focus_object = focus_pending ? focus_pending_object : UINT32_MAX;
        dce_memcpy(frame.focus_offset, focus_pending_offset, 12);
        focus_pending = 0;
        frame.camera_serial++;
        if (e->value[7] <= 0.0f && frame.focus_object == UINT32_MAX) { frame.camera_cut_serial = frame.camera_serial; dce_memcpy(frame.camera_cut, e->value, sizeof(frame.camera_cut)); }
        else if (frame.focus_object != UINT32_MAX) frame.camera_cut_serial = 0;   /* a focus-object camera supersedes a same-tick cut (review fix) */
        frame.fp_object = UINT32_MAX;   /* scripted_camera_set: the camera point mode */
        dce_memcpy(frame.camera_target, e->value, sizeof(frame.camera_target));
        frame.camera_seconds = e->value[7] * (1.0f / 30.0f);
        camera_from[3] = frame.yaw; camera_from[4] = frame.pitch; camera_from[5] = frame.roll; camera_from[6] = frame.fov;
        dce_memcpy(camera_to, e->value, sizeof(camera_to));
        camera_start = (float)e->tick; camera_end = camera_start + e->value[7];
        camera_inverse = e->value[7] > 0 ? 1.0f / e->value[7] : 0; /* once per camera key */
        frame.bsp = e->aux;
        break;
    case OP_CREATE:
        actor = find_actor(e->arg);
        if (!actor) {
            if (frame.actor_count == CINEMATIC_MAX_ACTORS) return -1;
            actor = &actors[frame.actor_count++];
        }
        actor->object_index = e->arg; actor->model_tag = e->aux;
        dce_memcpy(actor->position, e->value, 12);
        actor->yaw = e->value[3]; actor->pitch = e->value[4]; actor->roll = e->value[5];
        actor->scale = e->value[6]; actor->kind = (uint32_t)e->value[7] & 15u;
        actor->non_speaking = ((uint32_t)e->value[7] & 16u) != 0;
        actor->no_emitter = ((uint32_t)e->value[7] & CINEMATIC_NO_EMITTER) != 0;
        actor->template_ord = (uint8_t)((uint32_t)e->value[7] >> CINEMATIC_TEMPLATE_SHIFT & 15u);
        actor->scale_ticks = 0;
        actor->parent_object = UINT32_MAX;
        actor->animation_index = -1; actor->animation_start = 0; actor->animation_end = 0; actor->animation_loops = 0; actor->blend_on = 0; actor->animation_world = 0;
        actor->variant = 0; actor->recording_token = 0; actor->movie_star = 0;
        actor->representation = 0; actor->lod = 0; actor->hidden = 0; actor->shadow_hero = 0; actor->no_dynlight = 0; actor->detach_pending = 0;
        actor->offset[0] = actor->offset[1] = actor->offset[2] = actor->offset[3] = 0;
        actor->path = -1; actor->path_z = -1; actor->locomotion_clip = NULL; actor->locomotion_frame = 0;
        actor->animation_turn = 0; actor->path_turn = 0;
        actor->mouth_aperture = 0.0f; actor->emotion1 = 0;
        actor->vpath = -1; actor->vpath_start = 0;
        actor->velocity_start = -1.0f;
        actor->detonate[0] = actor->detonate[1] = actor->detonate[2] = 0;
        break;
    case OP_VELOCITY:
        actor = find_actor(e->arg);
        if (actor) {
            dce_memcpy(actor->velocity, e->value, 12);
            for (int k = 0; k < 3; k++) actor->detonate[k] = e->value[3 + k] >= 0.0f && e->value[3 + k] < 65536.0f ? (uint32_t)e->value[3 + k] : 0;
            dce_memcpy(actor->velocity_origin, actor->position, 12);
            actor->velocity_start = (float)e->tick;
        }
        break;
    case OP_VARIANT:
        actor = find_actor(e->arg);
        if (actor) actor->variant = (int16_t)(uint16_t)e->aux;
        break;
    case OP_BEAUTIFY:
        actor = find_actor(e->arg);
        if (actor) actor->movie_star = (uint8_t)e->aux;
        break;
    case OP_REPRESENTATION:
        actor = find_actor(e->arg);
        if (actor) actor->representation = (uint8_t)e->aux;
        break;
    case OP_LOD:
        actor = find_actor(e->arg);
        if (actor) actor->lod = (uint8_t)e->aux;
        break;
    case OP_EMOTION:
        actor = find_actor(e->arg);
        if (actor) actor->emotion1 = (uint16_t)(e->aux + 1u);
        break;
    case OP_SOUND_CLASS:   /* sound_class_set_gain: queued for level.c (the gain moves with the frame time in sndclass_frame) */
        if (pending_write - pending_read >= 64) pending_read++;   /* the oldest cue goes, never the scene */
        pending[pending_write++ % 64] = (cinematic_event_t){CINEMATIC_SOUND_CLASS, e->arg, UINT32_MAX, (int)e->aux, { e->value[0], 0, 0 }, 0, 0, { 0, 0, 0, 0 }};
        break;
    case OP_TITLE:
        frame.title_string = (int32_t)e->arg; frame.title_value = e->aux; frame.title_serial++;
        dce_memcpy(frame.title_layout, e->value, sizeof(frame.title_layout));
        break;
    case OP_HERO:
        actor = find_actor(e->arg);
        if (actor) actor->shadow_hero = (uint8_t)e->aux;
        break;
    case OP_HIDE:
        actor = find_actor(e->arg);
        if (actor) actor->hidden = 1;
        break;
    case OP_LIGHTS:   /* #318 */
        actor = find_actor(e->arg);
        if (actor) actor->no_dynlight = 1;
        break;
    case OP_OFFSET:
        actor = find_actor(e->arg);
        if (actor) dce_memcpy(actor->offset, e->value, 16);
        break;
    case OP_DESTROY:
        actor = find_actor(e->arg);
        if (actor && (!e->aux || actor->recording_token == e->aux)) {
            *actor = actors[--frame.actor_count];
            actor = e->arg < CINEMATIC_HELD_BASE ? find_actor(CINEMATIC_HELD_BASE + e->arg) : NULL;   /* the weapon he held goes with him */
            if (actor) *actor = actors[--frame.actor_count];
            for (uint32_t i = 0; i < frame.actor_count; ++i)
                if (actors[i].detach_pending && actors[i].parent_object == e->arg) detach_now(&actors[i]);
        }
        break;
    case OP_MOVE:
        actor = find_actor(e->arg);
        if (actor) {
            dce_memcpy(actor->position, e->value, 12);
            actor->yaw = e->value[3]; actor->pitch = e->value[4]; actor->roll = e->value[5];
            actor->vpath = -1;   /* object_teleport (hs_object_orient): the vehicle starts again from the flag; a VPATH of the same tick, if any, follows */
            if (actor->detach_pending) detach_now(actor);   /* detached, then teleported in the same tick: the flag wins */
            /* the same for a biped's baked walk: the teleport ends it (a finished path held its last sample over the flag); a recording
             * still running walks on from the flag in the PATH of this tick the compiler bakes (build_cinematics.py object_teleport).
             * A seated unit keeps its seat clip path: cinematic_mount places it on the seat whatever its own pose says. */
            if (actor->parent_object == UINT32_MAX) { actor->path = -1; actor->locomotion_clip = NULL; actor->path_turn = 0; }
        }
        break;
    case OP_SCALE:
        actor = find_actor(e->arg);
        if (actor && e->value[1] >= 1.0f) {   /* #96: drawn over value[1] ticks from the scale it has now (objects.c:1490 object_start_interpolation) */
            actor->scale_from = actor->scale; actor->scale_to = e->value[0];
            actor->scale_start = (float)e->tick; actor->scale_ticks = (uint16_t)e->value[1];
        } else if (actor) { actor->scale = e->value[0]; actor->scale_ticks = 0; }
        break;
    case OP_CLEAR: frame.actor_count = 0; break;
    case OP_RECORDING:
        actor = find_actor(e->arg);
        if (actor) {
            update_vpaths((float)e->tick);   /* the vehicle is where its path puts it at this tick, whether it stops here or another recording starts */
            actor->recording_token = e->aux;
            if (!e->aux) { actor->path = -1; actor->locomotion_clip = NULL; }   /* recording_kill: the unit stops where it is */
            actor->vpath = -1;               /* a new recording replaces the path (its VPATH, when it was baked, follows this event); a kill freezes the pose */
        }
        break;
    case OP_VPATH:
        actor = find_actor(e->arg);
        if (actor && e->aux < vpath_count) {
            actor->vpath = (int16_t)e->aux; actor->vpath_start = (float)e->tick;
        }
        break;
    case OP_PATH:
        update_paths((float)e->tick);   /* a skipped frame must not leave the previous path short of its end */
        actor = find_actor(e->arg);
        if (actor && e->aux < path_count) {
            actor->path = (int16_t)e->aux; actor->path_start = (float)e->tick; actor->path_turn = 0;   /* #144: a new path faces as recorded */
            dce_memcpy(actor->path_origin, actor->position, 12);   /* where the unit stands now: a path may follow another */
            const int z = e->value[4] >= 1.0f && e->value[4] <= (float)ztrack_count ? (int)e->value[4] - 1 : -1;   /* #288: its floor track, baked for this origin */
            actor->path_z = (int16_t)(z >= 0 && ztrack_len[z] == paths[e->aux].samples ? z : -1);
        }
        break;
    case OP_ATTACH:
        actor = find_actor(e->arg);
        if (actor && find_actor(e->aux) && (actor->parent_object == UINT32_MAX || actor->detach_pending) && e->arg != e->aux) {
            actor->parent_object = e->aux; actor->detach_pending = 0;   /* attached again before the detach was drawn: the new parent */
            dce_memcpy(actor->attachment,e->value,sizeof(actor->attachment));
        }
        break;
    case OP_DETACH:
        /* OpenCE objects.c:2180-2214 object_detach (from objects_detach :3036, hs.c:6626): the child's parent-local pose becomes WORLD with the parent's node matrix
         * at this tick. d40 x70 snaps the Chief onto the fighter's "positionchief" marker by objects_attach + objects_detach in ONE tick (docs/cutscenes/d40_x70.md
         * :150-151,:181-182,:190-191,:398-399,:428-429,:458-459,:491-492): clearing the parent here drew him where he stood before (b4: 555 wu off).
         * The parent is kept for the next level.c cinematic_mount; its cinematic_actor_pose places him and detaches. ADAPTATION: the parent's pose of that drawn
         * frame (the event tick, or the first frame drawn after it), not re-evaluated at the tick. */
        actor = find_actor(e->arg);
        if(actor && actor->parent_object == e->aux) actor->detach_pending = 1;
        break;
    case OP_ANIMATION:
        actor = find_actor(e->arg);
        if (actor) {
            /* value[3] = 1: object_start_interpolation(unit, 6) before the new clip (units.c:4184): the replaced clip's pose at this tick is the blend's from pose */
            if (e->aux != UINT32_MAX && e->value[3] == 1.0f && e->tick <= 65535u) {   /* (a scene past 65535 ticks, 36 minutes, has none) */
                if (!(actor->blend_on && e->tick - actor->blend_tick < 5u)) {   /* not inside a running blend (ticks 0 .. 4 after its event, level.c cine_blend_of k < 5): that one keeps its older pose */
                    const float frames_in = ((float)e->tick / 30.0f - actor->animation_start) * 30.0f;
                    actor->blend_prev = actor->animation_index >= 0 ? (int16_t)actor->animation_index : -2;
                    actor->blend_prev_loops = actor->animation_loops;
                    /* a clip: its frame number; the default stance idle (-2): the tick it was replaced on, the frame level.c counts its loop from (frozen here, not read from the retrigger's blend_tick) */
                    actor->blend_prev_t = actor->blend_prev == -2 ? (uint16_t)e->tick : frames_in > 0.0f ? (uint16_t)(frames_in < 65535.0f ? frames_in + 0.5f : 65535.0f) : 0;
                }
                actor->blend_on = 1; actor->blend_tick = (uint16_t)e->tick;
            } else actor->blend_on = 0;
            actor->animation_index = e->aux == UINT32_MAX ? -1 : (int32_t)e->aux;
            /* value[0]: frames, 1..65535; value[1]: the start frame (scenery_animation_start_at_frame, OpenCE scenery.c:215), 0 .. frames - 1 (validate_event) */
            actor->animation_start = ((float)e->tick - e->value[1]) / 30.0f;
            actor->animation_end = e->aux == UINT32_MAX ? 0.0f : (float)e->tick + e->value[0] - e->value[1] - 1.0f;
            /* value[2] = 1: a looping clip (the magic seat's idle): it never ends, level.c wraps the frame */
            actor->animation_loops = e->aux != UINT32_MAX && e->value[2] == 1.0f;
            if (actor->animation_loops) actor->animation_end = 3.0e38f;
            actor->animation_world = e->aux != UINT32_MAX && e->value[4] == 1.0f;   /* #105: a world relative clip (cinematic.h) */
            actor->animation_turn = e->aux != UINT32_MAX ? (int16_t)(e->value[5] * CINEMATIC_TURN_SCALE) : 0;   /* #144: the clip's net body turn (cinematic.h) */
        }
        break;
    case OP_SOUND: case OP_MUSIC: case OP_MUSIC_STOP: case OP_SFX:
        /* Under heavy frame skipping drop the oldest cue, never the scene. */
        if (pending_write - pending_read >= 64) pending_read++;
        pending[pending_write++ % 64] = (cinematic_event_t){
            e->op == OP_SOUND ? CINEMATIC_SOUND : e->op == OP_MUSIC ? CINEMATIC_MUSIC :
            e->op == OP_SFX ? CINEMATIC_SFX : CINEMATIC_MUSIC_STOP, e->arg,
            e->op == OP_SOUND && e->value[0] >= 0.0f ? (uint32_t)e->value[0] : UINT32_MAX, (int)e->aux, { 0, 0, 0 }, 0, 0, { 0, 0, 0, 0 }};
        if (e->op == OP_MUSIC) pending[(pending_write - 1) % 64].pos[0] = e->value[0];   /* 1: the loop goes on into the level when the scene ends (build_cinematics.py music_carry, F-CINE-MUSIC-WAKE) */
        if (e->op == OP_SOUND) {   /* the speaker's snd! minimum and maximum distance (build_cinematics.py: values 1 and 2; 0 where the data has none) */
            pending[(pending_write - 1) % 64].pos[0] = e->value[1];
            pending[(pending_write - 1) % 64].pos[1] = e->value[2];
        }
        break;
    case OP_EFFECT:
        if (pending_write - pending_read >= 64) pending_read++;
        pending[pending_write++ % 64] = (cinematic_event_t){CINEMATIC_EFFECT, e->arg, UINT32_MAX, 0,
                                                           { e->value[0], e->value[1], e->value[2] }, e->value[3], e->value[4], { 0, 0, 0, 0 }};
        break;
    case OP_SOUND_STOP:
        if (pending_write - pending_read >= 64) pending_read++;
        pending[pending_write++ % 64] = (cinematic_event_t){CINEMATIC_SOUND_STOP, e->arg, UINT32_MAX, 0, { 0, 0, 0 }, 0, 0, { 0, 0, 0, 0 }};
        break;
    case OP_MARKER_EFFECT:   /* effect_new_on_object_marker: tag the effect, source_object the actor, volume the node, pos the marker's local position, quat its rotation */
        if (pending_write - pending_read >= 64) pending_read++;
        pending[pending_write++ % 64] = (cinematic_event_t){CINEMATIC_EFFECT_MARKER, e->arg, e->aux, (int)e->value[7], { e->value[0], e->value[1], e->value[2] }, 0, 0,
                                                           { e->value[3], e->value[4], e->value[5], e->value[6] }};
        break;
    case OP_FIRST_PERSON:   /* camera_set_first_person (camera_scripting.c:225): the camera follows the unit until the next camera_set */
        frame.fp_object = e->arg;
        frame.fp_height = e->value[0];
        dce_memcpy(frame.fp_marker, e->value + 1, 12);
        frame.fp_node = (int32_t)e->value[4];
        frame.fp_seated = e->value[5] != 0.0f;
        fp_vpath = e->aux != UINT32_MAX && e->aux < vpath_count ? (int)e->aux : -1;
        fp_start = (float)e->tick;
        break;
    case OP_DEVICE:   /* device_set_position: the level sets the campaign device's desired position (devices.c device_set_desired_position) */
        if (pending_write - pending_read >= 64) pending_read++;
        pending[pending_write++ % 64] = (cinematic_event_t){CINEMATIC_DEVICE, e->arg, UINT32_MAX, (int)e->aux, { e->value[0], 0, 0 }, 0, 0, { 0, 0, 0, 0 }};
        break;
    case OP_SHAKE: case OP_RUMBLE:   /* the scripted player effect: level.c applies the shake in set_camera and the rumble through rumble.c, as for an in-level script */
        if (pending_write - pending_read >= 64) pending_read++;
        pending[pending_write++ % 64] = (cinematic_event_t){CINEMATIC_PLAYER_EFFECT,
                                                           e->op == OP_SHAKE ? (e->aux ? CINEMATIC_FX_ROTATION : CINEMATIC_FX_TRANSLATION) : CINEMATIC_FX_RUMBLE_SET + e->aux,
                                                           UINT32_MAX, 0, { e->value[0], e->value[1], e->value[2] }, 0, 0, { 0, 0, 0, 0 }};
        break;
    /* Departure (counted in the tracker): OpenCE's update (shaders.c:803-820) subtracts from previous_game_time, refreshed only while the timer runs, so a stop and a later restart charge the stopped span; here stop / restart hold the value and charge nothing. d40's bridge scenes only set and stop it. */
    case OP_COUNTDOWN: {   /* shaders.c:735-840: set stores the milliseconds and the running flag; stop and restart only change the flag; update subtracts the game time while it runs */
        const int32_t now = cd_on ? cd_ms - (int32_t)((e->tick - cd_since) * 1000u / 30u) : cd_ms;
        if (e->aux == 0) { cd_ms = (int32_t)e->value[0]; cd_on = e->value[1] != 0.0f; cd_since = e->tick; }
        else { cd_ms = now < 0 ? 0 : now; cd_on = e->aux == 2; cd_since = e->tick; }
        break;
    }
    case OP_FIRE:   /* a shoot atom: handed to level.c, which draws the actor's beam from its muzzle marker to the point for the burst */
        if (pending_write - pending_read >= 64) pending_read++;
        pending[pending_write++ % 64] = (cinematic_event_t){CINEMATIC_FIRE, e->aux, e->arg, (int)e->value[3], { e->value[0], e->value[1], e->value[2] }, 0, 0, { e->value[4], e->value[5], e->value[6], 0.0f }};
        break;
    case OP_FIRE_SOUND:   /* a held trigger run: handed to level.c, which plays the weapon's fire sound at the shooter once a shot period */
        if (pending_write - pending_read >= 64) pending_read++;
        pending[pending_write++ % 64] = (cinematic_event_t){CINEMATIC_FIRE_SOUND, e->arg, e->aux, (int)e->value[0], { e->value[1], 0, 0 }, 0, 0, { 0, 0, 0, 0 }};
        break;
    case OP_MODEL_TINT: dce_memcpy(frame.model_tint, e->value, sizeof(frame.model_tint)); break;   /* rasterizer_model_ambient_reflection_tint: alpha red green blue */
    case OP_NEAR: frame.near_clip = e->value[0]; break;   /* rasterizer_set_near_clip_distance; 0 restores the default */
    case OP_SCREEN_FX: screen_fx_apply(&sfx, e->arg, e->aux, e->value, (float)e->tick); break;
    case OP_FADE:   /* player_effect_screen_fade_in / _out: colour, ticks, direction, start = now */
        dce_memcpy(fade.rgb, e->value, sizeof(fade.rgb));
        fade.ticks = (int)e->aux; fade.out = e->arg == 1; fade.start = (float)e->tick;
        break;
    default: return -1;
    }
    return 0;
}

/* build_cinematics.py SCENE_SOUND_CLASSES: the class strings of hs sound_class_set_gain the scenes use (sndclass.c matches them as substrings of OpenCE's class names) */
static const char *const scene_sound_classes[] = { "", "ambient", "ambient_nature", "ambient_machinery", "unit_dialog", "unit_footsteps", "weapon_fire", "vehicle_engine", "projectile_impact",
                                                   "projectile_detonation", "device_door", "device_machinery", "music", "vehicle" };
const char *cinematic_sound_class_name(unsigned index) { return index < sizeof(scene_sound_classes) / sizeof(scene_sound_classes[0]) ? scene_sound_classes[index] : NULL; }

unsigned cinematic_scene_count(void) { return events ? scene_count : 0; }
int cinematic_scene_skippable(unsigned scene) { return events && scene < scene_count && !(scenes[scene].bsp & CINEMATIC_SCENE_LOCKED); }
int cinematic_scene_suppresses_bsp_objects(unsigned scene) { return events && scene < scene_count && (scenes[scene].bsp & CINEMATIC_SCENE_NO_BSP_OBJECTS) != 0; }
int cinematic_scene_merged(unsigned scene) {
    if (!events || scene >= scene_count) return -1;
    return (int)((scenes[scene].bsp & CINEMATIC_SCENE_MERGED_MASK) >> CINEMATIC_SCENE_MERGED_SHIFT) - 1;
}
float cinematic_scene_lock_seconds(unsigned scene) {
    if (!events || scene >= scene_count || !(scenes[scene].bsp >> CINEMATIC_SCENE_LOCK_SHIFT)) return -1.0f;
    return (float)(scenes[scene].bsp >> CINEMATIC_SCENE_LOCK_SHIFT) / 30.0f;
}

int cinematic_start(unsigned scene) {
    cinematic_stop();
    if (!events || scene >= scene_count) { printf("Cinematic: scene %u of %lu not loaded\n", scene, (unsigned long)scene_count); return -1; }
    const int a10 = map_current() == MAP_A10;   /* a10's three movies: their chapter titles, x10's presentation counter */
    frame.bsp = scenes[scene].bsp & CINEMATIC_SCENE_BSP;
    frame.duration = (float)scenes[scene].ticks / 30.0f;
    frame.title = a10 && scene < 3 ? titles[scene] : "";
    frame.title_string = -1; frame.title_value = 0; dce_memset(frame.title_layout, 0, sizeof(frame.title_layout));
    next_event = scenes[scene].first; end_event = next_event + scenes[scene].count;
    if (a10 && scene == 0) {
        for (uint32_t i = next_event; i < end_event; ++i)
            if (events[i].op == OP_CAMERA && events[i].value[7] > 0) {
                motion_start_ticks = (float)events[i].tick;
                break;
            }
    }
    dce_memset(camera_from, 0, sizeof(camera_from));
    dce_memset(camera_to, 0, sizeof(camera_to));
    camera_from[6] = camera_to[6] = frame.fov;
    playing = 1;
    return cinematic_update(0) < 0 ? -1 : 0;
}

/* The baked root motion at this tick: position from the start by linear interpolation, yaw the short way, the clip and frame of the sample
 * the tick is in (a frame runs on into the next when the next sample is the same clip's next frame). */
static void update_paths(float ticks) {
    for (uint32_t n = 0; n < frame.actor_count; ++n) {
        cinematic_actor_t *a = &actors[n];
        if (a->path < 0 || (uint32_t)a->path >= path_count) continue;
        const path_t *p = &paths[a->path];
        float t = ticks - a->path_start;
        if (t < 0) continue;
        uint32_t i = (uint32_t)t, last = p->samples - 1;
        float fraction = t - (float)i;
        if (i >= last) { i = last; fraction = 0; }
        int16_t s0[3], s1[3];
        const uint8_t *r0 = p->data + (size_t)i * 8, *r1 = p->data + (size_t)(i < last ? i + 1 : i) * 8;
        dce_memcpy(s0, r0, 6); dce_memcpy(s1, r1, 6);
        a->position[0] = a->path_origin[0] + ((float)s0[0] + ((float)s1[0] - (float)s0[0]) * fraction) * (1.0f / 1024.0f);
        a->position[1] = a->path_origin[1] + ((float)s0[1] + ((float)s1[1] - (float)s0[1]) * fraction) * (1.0f / 1024.0f);
        a->position[2] = a->path_origin[2];
        if (a->path_z >= 0 && (uint32_t)a->path_z < ztrack_count) {   /* #288: the baked floor (ramps, steps); without one the height is held */
            const int16_t *z = ztracks[a->path_z];
            a->position[2] += shz_lerpf((float)z[i], (float)z[i < last ? i + 1 : i], fraction) * (1.0f / 256.0f);
        }
        float yaw0 = (float)s0[2] * (3.14159265f / 32768.0f), delta = (float)s1[2] * (3.14159265f / 32768.0f) - yaw0;
        while (delta > 3.14159265f) delta -= 6.28318531f;
        while (delta < -3.14159265f) delta += 6.28318531f;
        a->yaw = yaw0 + delta * fraction + (float)a->path_turn * (1.0f / CINEMATIC_TURN_SCALE);   /* #144: plus the clip turns committed on this held path (0 while it runs) */
        a->locomotion_clip = p->names[r0[6]];
        a->locomotion_frame = (float)r0[7] + (r1[6] == r0[6] && r1[7] == r0[7] + 1 ? fraction : 0.0f);
    }
}

int cinematic_path_sample(const cinematic_actor_t *a, int32_t tick, const char **clip, int *frame) {
    if (!a || a->path < 0 || (uint32_t)a->path >= path_count) return 0;
    const path_t *p = &paths[a->path];
    int32_t i = tick - (int32_t)a->path_start;
    if (i < 0 || (uint32_t)i >= p->samples) return 0;
    const uint8_t *r = p->data + (size_t)i * 8;
    *clip = p->names[r[6]];
    *frame = r[7];
    return 1;
}

/* The baked six degree of freedom pose at this tick (DCVP v1 contract, vehicles spec P-C1 appendix): shz_vec3_lerp of the two keys' origins and
 * shz_quat_nlerp of their quaternions, key n at tick n * stride, the last key at tick ticks - 1.  The path holds pose(ticks - 1) after its end.  The quaternion
 * is the rotation of the forward / left / up frame (the rows of its matrix are forward, left, up); the actor wants level.c's yaw / pitch / roll, the same
 * extraction level.c cinematic_mount makes from a placement matrix: yaw = atan2(forward.y, forward.x), pitch = asin(-forward.z) (as an atan2 of the horizontal
 * length, no clamp needed), roll = atan2(left.z, up.z).
 * The nine products of the matrix rows stay plain scalar code: three rows of a unit quaternion need no SH4ZAM call (vehicle.c path_eval does the same). */
static __attribute__((noinline)) void vpath_pose(const vpath_t *p, float t, float pos[3], float *yaw, float *pitch, float *roll) {   /* noinline: vehicle.c path_eval's reason (sh-elf gcc register pressure with SH4ZAM inline asm) */
    const float last = (float)(p->ticks - 1);
    if (!(t > 0)) t = 0;
    if (t > last) t = last;
    uint32_t n = (uint32_t)t / p->stride;
    if (n > p->keys - 2) n = p->keys - 2;
    const float t0 = (float)(n * p->stride), t1 = n + 2 == p->keys ? last : (float)((n + 1) * p->stride);
    const float u = (t - t0) * shz_invf(t1 - t0);
    const float s = 1.0f / 32767.0f;
    shz_vec3_t a = shz_vec3_init(p->pos[n][0], p->pos[n][1], p->pos[n][2]), b = shz_vec3_init(p->pos[n + 1][0], p->pos[n + 1][1], p->pos[n + 1][2]);
    shz_vec3_t at = shz_vec3_lerp(a, b, u);
    pos[0] = at.x; pos[1] = at.y; pos[2] = at.z;
    shz_quat_t qa = shz_quat_init((float)p->q[n][0] * s, (float)p->q[n][1] * s, (float)p->q[n][2] * s, (float)p->q[n][3] * s);
    shz_quat_t qb = shz_quat_init((float)p->q[n + 1][0] * s, (float)p->q[n + 1][1] * s, (float)p->q[n + 1][2] * s, (float)p->q[n + 1][3] * s);
    if (shz_quat_dot(qa, qb) < 0.0f) qb = shz_quat_init(-qb.w, -qb.x, -qb.y, -qb.z);   /* the short way round */
    shz_quat_t q = shz_quat_nlerp(qa, qb, u);
    const float w = q.w, x = q.x, y = q.y, z = q.z;
    const float fx = 1.0f - 2.0f * shz_vec2_magnitude_sqr(shz_vec2_init(y, z)), fy = 2.0f * (x * y - w * z), fz = 2.0f * (x * z + w * y);
    const float lz = 2.0f * (y * z - w * x), uz = 1.0f - 2.0f * shz_vec2_magnitude_sqr(shz_vec2_init(x, y));
    *yaw = atan2_refined(fy, fx);
    *pitch = atan2_refined(-fz, shz_vec2_magnitude(shz_vec2_init(fx, fy)));
    *roll = atan2_refined(lz, uz);
}

/* OpenCE units.c:10488-10492 / :10491: the update on which a user (custom) animation reaches its last frame (model_animations.c:539, frame_index + 1 ==
 * frame_count, result 2) sets the unit's desired state, the move clip of the recording's throttle (units.c:8054: never sooner, a user animation is not
 * interruptable). Dreamcast reduction: only a unit with a baked path (a recording, or a seat clip) takes it here, its path's clip being that state; a unit
 * without one keeps the last frame (its source idle would be seat aware: the bridge crew's pchair idles, the cryo Chief's CT-driver idle). */
static void end_custom_animations(float ticks) {
    for (uint32_t n = 0; n < frame.actor_count; ++n) {
        cinematic_actor_t *a = &actors[n];
        if (a->path >= 0 && a->animation_index >= 0 && ticks >= a->animation_end) {
            a->animation_index = -1;
            /* #144 DEPARTURE (cinematic.h animation_turn): the idle of a finished path faces where the clip's body ended */
            if ((uint32_t)a->path < path_count && a->animation_end - a->path_start >= (float)(paths[a->path].samples - 1) && a->animation_turn != 0) {
                int32_t turn = (int32_t)a->path_turn + a->animation_turn;   /* wrapped to -pi..pi (25736 = pi x 8192) so repeated commits stay in the int16 */
                if (turn > 25736) turn -= 51472; else if (turn < -25736) turn += 51472;
                a->path_turn = (int16_t)turn; a->yaw += (float)a->animation_turn * (1.0f / CINEMATIC_TURN_SCALE);
            }
        }
    }
}

static void update_vpaths(float ticks) {
    for (uint32_t n = 0; n < frame.actor_count; ++n) {
        cinematic_actor_t *a = &actors[n];
        if (a->vpath < 0 || (uint32_t)a->vpath >= vpath_count) continue;
        float t = ticks - a->vpath_start;
        if (t < 0) continue;
        vpath_pose(&vpaths[a->vpath], t, a->position, &a->yaw, &a->pitch, &a->roll);
    }
}

/* player_effects.c:755-771 player_effect_get_screen_flash: while ticks != NONE and (fading out, or the fade has not run its ticks), a lighten
 * flash of the colour at intensity = the cosine transition (periodic_functions.c:391, (sin(pi x - pi/2) + 1) / 2 = (1 - cos(pi x)) / 2) of
 * the elapsed fraction, 1 - that for a fade in; ticks 0: intensity 1. A finished fade in clears ticks to NONE. The lighten blend
 * (rasterizer_xbox_screen_effect.c:1361: ONE, INVSRCALPHA with the colour premultiplied by the intensity) is the plain alpha blend of
 * the colour at alpha = intensity, which is what level.c draws. */
static void update_screen_fx(float ticks) {
    frame.screen_light = frame.screen_desat = frame.screen_noise = 0;
    frame.screen_video = 0;
    if (!sfx.control) return;
    if (sfx.video) { frame.screen_video = 1 + (uint32_t)sfx.over; frame.screen_noise = sfx.noise > 1.0f ? 1.0f : sfx.noise; frame.screen_video_tick = (uint32_t)ticks; return; }
    float light, desat, tint[3];
    if (!screen_fx_eval(&sfx, ticks, &light, &desat, tint)) return;
    frame.screen_light = light; frame.screen_desat = desat; dce_memcpy(frame.screen_tint, tint, sizeof(tint));
}

/* #364 (CAMP_SCREEN_FX): a gameplay script's call, on the game tick. Play draws the filter only (no video, no convolution: the converter keeps them out). */
void cinematic_play_screen_fx(uint32_t op, uint32_t aux, const float v[6], uint32_t game_tick) { screen_fx_apply(&play_fx, op, aux, v, (float)game_tick); }
int cinematic_play_screen_fx_frame(uint32_t game_tick, float *light, float *desat, float tint[3]) {
    return play_fx.control && !play_fx.video && screen_fx_eval(&play_fx, (float)game_tick, light, desat, tint);
}
void cinematic_play_screen_fx_reset(void) { dce_memset(&play_fx, 0, sizeof(play_fx)); }

static void update_fade(float ticks) {
    frame.fade_argb = 0;
    if (fade.ticks < 0) return;
    float t = ticks - fade.start;
    if (!fade.out && t > (float)fade.ticks) { fade.ticks = -1; return; }
    float x = fade.ticks > 0 ? t * shz_invf((float)fade.ticks) : 1.0f;
    x = shz_saturatef(x);
    float intensity = fade.ticks > 0 ? (1.0f - shz_sincosf(3.14159265f * x).cos) * 0.5f : 1.0f;
    if (!fade.out) intensity = 1.0f - intensity;
    intensity = shz_saturatef(intensity);
    uint32_t argb = (uint32_t)(intensity * 255.0f + 0.5f) << 24;
    for (int c = 0; c < 3; ++c) argb |= (uint32_t)(fade.rgb[c] * 255.0f + 0.5f) << (16 - 8 * c);
    frame.fade_argb = argb;
}

int cinematic_update(float dt) {
    if (failed) return -1;
    if (!playing) return 0;
    if (!finite_value(dt) || dt < 0) { failed = 1; playing = 0; return -1; }
    /* Audio keeps playing through a BSP load. Do not discard stall time with
     * an arbitrary five-second cap: bound only at the scene end. Clamp before
     * multiplication so even a finite huge dt cannot overflow. */
    float remaining = frame.duration - elapsed_ticks / 30.0f;
    if (dt >= remaining) elapsed_ticks = frame.duration * 30.0f;
    else elapsed_ticks += dt * 30;
    while (next_event < end_event && events[next_event].tick <= elapsed_ticks) {
        if (apply(&events[next_event++]) < 0) {   /* CREATE past CINEMATIC_MAX_ACTORS, or an op apply() does not know */
            const event_t *e = &events[next_event - 1];
            printf("Cinematic: event %lu (op %lu, tick %lu, object %lu) failed, %lu actors\n", (unsigned long)(next_event - 1), (unsigned long)e->op,
                   (unsigned long)e->tick, (unsigned long)e->arg, (unsigned long)frame.actor_count);
            failed = 1; playing = 0; return -1;
        }
    }
    sample_camera(elapsed_ticks);
    update_paths(elapsed_ticks);
    end_custom_animations(elapsed_ticks);
    update_vpaths(elapsed_ticks);
    frame.fp_look = frame.fp_object != UINT32_MAX && fp_vpath >= 0;
    if (frame.fp_look) {   /* the look track: forward = the first row of its quaternion's matrix; vpath_pose's pitch is asin(-forward.z) */
        float origin[3], y, p, r;
        vpath_pose(&vpaths[fp_vpath], elapsed_ticks - fp_start, origin, &y, &p, &r);
        shz_sincos_t sy = shz_sincosf(y), sp = shz_sincosf(p);
        frame.fp_forward[0] = sp.cos * sy.cos; frame.fp_forward[1] = sp.cos * sy.sin; frame.fp_forward[2] = -sp.sin;
    }
    for (uint32_t i = 0; i < frame.actor_count; ++i)   /* #96 OP_SCALE with ticks: the drawn scale on its way */
        if (actors[i].scale_ticks) {
            const float t = (elapsed_ticks - actors[i].scale_start) / (float)actors[i].scale_ticks;
            if (t >= 1.0f) { actors[i].scale = actors[i].scale_to; actors[i].scale_ticks = 0; }
            else actors[i].scale = actors[i].scale_from + (actors[i].scale_to - actors[i].scale_from) * (t > 0.0f ? t : 0.0f);
        }
    for (uint32_t i = 0; i < frame.actor_count; ++i)   /* OP_VELOCITY: constant velocity from its tick */
        if (actors[i].velocity_start >= 0.0f) {
            float s = (elapsed_ticks - actors[i].velocity_start) * (1.0f / 30.0f);
            for (int k = 0; k < 3; k++) actors[i].position[k] = actors[i].velocity_origin[k] + actors[i].velocity[k] * s;
        }
    update_fade(elapsed_ticks);
    update_screen_fx(elapsed_ticks);
    {   /* numeric_countdown_timer_update (shaders.c:803): the milliseconds drop with the game time while the timer runs, never below 0 */
        const int32_t left = cd_on ? cd_ms - (int32_t)((elapsed_ticks - (float)cd_since) * (1000.0f / 30.0f)) : cd_ms;
        frame.countdown_ms = left < 0 ? 0 : left;
    }
    frame.elapsed = elapsed_ticks / 30.0f;
    frame.motion_elapsed = elapsed_ticks > motion_start_ticks ?
        (elapsed_ticks - motion_start_ticks) / 30.0f : 0;
    if (next_event == end_event && frame.elapsed >= frame.duration) playing = 0;
    return playing;
}

const cinematic_frame_t *cinematic_frame(void) { return &frame; }
void cinematic_projectile_stop(uint32_t object, const float pos[3], uint32_t effect, float yaw, float pitch) {
    cinematic_actor_t *actor = find_actor(object);
    if (!actor) return;
    actor->velocity_start = -1.0f;   /* cinematic_update stops moving it */
    dce_memcpy(actor->position, pos, 12);
    actor->hidden = 1;
    if (!effect) return;
    if (pending_write - pending_read >= 64) pending_read++;
    pending[pending_write++ % 64] = (cinematic_event_t){CINEMATIC_EFFECT, effect, UINT32_MAX, 0, { pos[0], pos[1], pos[2] }, yaw, pitch, { 0, 0, 0, 0 }};
}

int cinematic_pop_event(cinematic_event_t *event) {
    if (!event || pending_read == pending_write) return 0;
    *event = pending[pending_read++ % 64];
    return 1;
}

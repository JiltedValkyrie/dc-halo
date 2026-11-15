#ifndef DCE_CINEMATIC_H
#define DCE_CINEMATIC_H
#include <stdint.h>
#include <stddef.h>

#define CINEMATIC_MAX_ACTORS 128
/* The weapon a biped holds is an actor of object index CINEMATIC_HELD_BASE + the holder's (build_cinematics.py attach_held_weapons):
 * made and attached to the hand marker right after him, destroyed with him (units.c:2466 unit_add_initial_weapons, :7639 unit_ready_desired_weapon). */
#define CINEMATIC_HELD_BASE 0x8000u
#define CINEMATIC_TEMPLATE_SHIFT 6u /* CREATE value[7] bits 6-9: 1..15 the actor's own tag among the emitter tags of its model (fx_inst_def_t.template_ord), 0 any (#96) */
#define CINEMATIC_TURN_SCALE 8192.0f /* #144 animation_turn / path_turn: radians x 8192 in an int16 (+-4 rad, 0.007 deg steps) */
#define CINEMATIC_NO_EMITTER 32u /* CREATE value[7] bit: the actor's OWN object tag has no pctl / effe attachment (tools/assets/build_cinematics.py NO_EMITTER) */
typedef struct {
    uint32_t object_index, model_tag;
    float position[3], yaw, pitch, roll, scale;
    uint32_t kind; /* same placement kind as DCPL */
    int32_t animation_index; /* -1: default pose; else selected DCN2 clip index */
    uint32_t parent_object; /* UINT32_MAX when detached */
    float attachment[8]; /* local xyz, quaternion xyzw, parent node */
    float animation_start;   /* source timeline seconds; independent of load time */
    int16_t variant;         /* scenario desired permutation (OpenCE object variant_number); 0 none */
    int16_t animation_turn;  /* #144 the clip's net body turn x CINEMATIC_TURN_SCALE (see below); in the padding before recording_token */
    uint32_t recording_token; /* source recording lifecycle; controls need full unit simulation */
    uint8_t movie_star; /* object_beautify: OpenCE keeps this actor at highest mesh LOD */
    uint8_t non_speaking; /* no source dialogue attached to this object in the scene */
    uint8_t no_emitter;   /* CINEMATIC_NO_EMITTER: level.c att_cinematic runs no template of its model (it sits in the padding before representation: the struct keeps its size) */
    uint8_t representation; /* 0 source, 1 mesh, 2 explicit Dreamcast card */
    uint8_t lod;            /* dce-map-editor character LOD (OP_LOD): 0 auto, 1 high, 2 low; level.c placement_t.lod */
    uint8_t shadow_hero;    /* dce-map-editor 'Hero shadow' (OP_HERO): 0 the rules, 1 force the hero volume, 2 force none; level.c placement_t.shadow_hero */
    uint8_t hidden;         /* dce-map-editor 'Hide in cutscene' (OP_HIDE): lives, moves and carries children but is never drawn */
    uint8_t detach_pending; /* OP_DETACH seen, parent_object kept for one more level.c cinematic_mount: its cinematic_actor_pose writes the marker's world pose and detaches
                             * (OpenCE objects.c:2180-2214 object_detach; x70's attach + detach of one tick). Sits in the padding before offset: the struct keeps its size */
    float offset[4];        /* dce-map-editor 'Offset' (OP_OFFSET): x y z wu and yaw radians added to the drawn pose (level.c cinematic_models); position is left alone, PATH copies it */
    /* A biped under a recorded unit control (docs/archive/campaign/CAMPAIGN_PRESENTATION.md, tools/assets/recorded_paths.py): position and yaw follow the
     * baked root motion; locomotion_clip names the clip of its own graph to show at locomotion_frame (NULL: the model's idle). */
    int16_t path;            /* index of the baked path, -1 none */
    int16_t path_turn;       /* #144 clip turns committed on this held path x CINEMATIC_TURN_SCALE, kept in -pi..pi; in the padding before path_start */
    int16_t path_z;          /* #288: its floor track (DCRP v2, PATH value[4] - 1), -1 none: the height held at path_origin[2] */
    uint8_t no_dynlight;     /* #318 dce-map-editor 'Dynamic lights' Off (OP_LIGHTS): no dynamic point light, the baked lamp fold instead (level.c placement_t.no_dynlight); in the padding after path_z (1 byte more) */
    float path_start, path_origin[3];
    const char *locomotion_clip;
    float locomotion_frame;
    float mouth_aperture; /* source speech curve after OpenCE's unit smoothing */
    uint16_t emotion1;    /* hs unit_set_emotion: the emotion (a frame of the stand seat's emotions overlay) + 1, 0 none (OP_EMOTION) */
    /* A vehicle under a recorded unit control (docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Recorded vehicle movement"): position and yaw / pitch / roll follow the baked
     * six degree of freedom path (OP_VPATH, tools/assets/cinematic_vehicles.py). vpath is its index, -1 none; the path ends holding its last pose. */
    int16_t vpath;
    float vpath_start;
    /* The scene tick of the custom animation's last frame (ANIMATION value[0] = its frame count: start + frames - 1). A user animation does not loop
     * (units.c:8079 unit_animation_state_loops); on the update its frame reaches frame_count - 1 (model_animations.c:539 result 2) units.c:10492
     * applies the desired state (:10491 unit_animation_set_state), so a unit under a recording walks on in its move clip. Only an actor with a path
     * (path >= 0) leaves its clip there (cinematic.c end_custom_animations); the others hold the last frame (docs/archive/campaign/CAMPAIGN_PRESENTATION.md). */
    float animation_end;
    /* ANIMATION value[2] = 1: the clip loops (a unit's idle in its magic seat, units.c:10316 with :8038 unit_animation_state_loops: the idle state loops). animation_end is then
     * never reached and level.c wraps the frame; 0: a user animation, played once and held. */
    uint8_t animation_loops;
    /* ANIMATION value[3] = 1 (custom_animation's interpolate flag, units.c:4184 -> objects.c:1490 object_start_interpolation(unit, 6)): the pose of the clip it replaced, frozen at
     * blend_tick, is blended into the new clip over 6 ticks (weight (k + 1) / 6, objects.c:3990). blend_prev is that clip (-1 none, -2 the default stance idle),
     * blend_prev_t its frame number (whole: both tick clocks are, raw: level.c clamps / wraps it with blend_prev_loops; for -2 the tick the idle was replaced on), blend_tick the event's scene tick. A retrigger inside a running
     * blend keeps the older pose (labelled approximation, as the gameplay actors' blend). blend_on 0: no blend. */
    int16_t blend_prev;
    uint16_t blend_prev_t, blend_tick;
    uint8_t blend_prev_loops, blend_on;
    /* OP_VELOCITY (an effect part's object, x30's blast bolts: effects.c object_new with a translational velocity): position = velocity_origin + velocity
     * (wu/s) x the scene time since velocity_start (ticks). velocity_start < 0: not moving. CREATE resets it. */
    float velocity[3], velocity_origin[3], velocity_start;
    /* The projectile's detonation effe tags for the struck material types 5, 6, 7 (metal hollow, thin, thick; 0 none): projectiles.c projectile_collision
     * picks the material response's detonation effect. level.c cinematic_projectiles traces the flight against the scene BSP's collision and calls
     * cinematic_projectile_stop where it hits. */
    uint32_t detonate[3];
    /* #96 OP_SCALE value[1] = ticks (hs object_set_scale's interpolation frames): OpenCE objects.c:1910 sets the scale and object_start_interpolation (:1490) blends the drawn
     * nodes from the old pose over that many ticks; here the drawn scale goes linearly from scale_from to scale_to from scale_start (scene tick). scale_ticks 0: none. */
    float scale_from, scale_to, scale_start;
    uint16_t scale_ticks;
    uint8_t template_ord;   /* CINEMATIC_TEMPLATE_SHIFT: level.c att_cinematic runs only the templates of its own tag where its model has several (0: all) */
    /* #105 ANIMATION value[4] = 1: the clip is world relative (OpenCE model_animation_definitions.h:34 _animation_world_relative_bit; objects.c:2677, :2785, :2833 object_compute_node_matrices:
     * node 0 from the clip in world space, the object's position and facing not applied). level.c cinematic_models draws the actor at the world origin while the clip is its pose. */
    uint8_t animation_world;
    /* #144 DEPARTURE (Lead call 2026-11-08; evidence: the Xbox c40 footage, Scholar's re-check; the OpenCE trace has no facing commit at a user animation's end, units.c:10491):
     * ANIMATION value[5] = the clip's net node 0 turn (radians, start frame to last, stored x CINEMATIC_TURN_SCALE in animation_turn next to variant: both int16 sit in existing padding, the struct keeps its size, build_cinematics.py ANIMATION_TURN_MIN and over; 0 none). When
     * end_custom_animations leaves the clip for the idle of a FINISHED path, the turn is committed: path_turn (next to path) adds it to the held path's yaw (update_paths), so the
     * idle faces where the clip's body ended (c40 clip08 to the Monitor) instead of snapping back. A path still running keeps its recorded facing (no commit). */
} cinematic_actor_t;
typedef struct {
    uint32_t bsp;
    float eye[3], yaw, pitch, roll, fov;
    const char *title;
    /* OP_TITLE (hs cinematic_set_title, build_cinematics.py TITLE): the chapter title's string index (-1 none) and up_time | 4096 no shadow; title_serial counts them, the
     * level starts the HUD title (hud_game_screen kind 2) when it changes. */
    int32_t title_string;
    uint32_t title_value, title_serial;
    float title_layout[7];   /* OP_TITLE value[0..6]: left, top, right justified, fade in, fade out, 0xrrggbb, 1 = this layout (0: the standard title) */
    const cinematic_actor_t *actors;
    uint32_t actor_count;
    float elapsed, duration;
    float motion_elapsed; /* x10 presentation counter begins at first moving camera */
    /* OP_NEAR: hs cinematic_set_near_clip_distance (rasterizer_cinematics.c:474-497); 0 = the rasterizer default (rasterizer.c:568
     * near 0.0625). Reset to 0 by cinematic_start and by the compiled cinematic_stop (cinematics.c:257). level.c clamps it. */
    float near_clip;
    /* OP_MODEL_TINT: hs rasterizer_model_ambient_reflection_tint (rasterizer_xbox_models.c:543): alpha, red, green, blue. Any component > 0 makes the model pass use it as the
     * reflection tint and drops the specular (rasterizer_xbox_models.c:2155-2175); all 0 (the default, restored by cinematic_start and by the scene's end, cinematics.c:250) = the per-object lightmap tint. */
    float model_tint[4];
    /* OP_COUNTDOWN: hs numeric_countdown_timer_* (OpenCE shaders.c:735-840): the timer's milliseconds this frame (0 when never set); level.c draws it on the shaders flagged as the countdown display */
    int32_t countdown_ms;
    /* OP_FADE: player_effects.c screen_fade (fade_in / fade_out, :432-460, drawn :755-771) at this frame: 0 none, else ARGB with
     * alpha = the cosine transition of the fade. A fade_out holds its colour until the next fade; a fade_in ends at its tick count. */
    uint32_t fade_argb;
    /* OP_SCREEN_FX: the script's cinematic screen filter at this frame (rasterizer_cinematics.c get_cinematic_parameters :286-385, only while the script has
     * control): light enhancement and desaturation intensity 0..1 (the lo -> hi ramp over the call's seconds of game time) and the desaturation tint
     * (black = green, :343-350). 0 / 0 = no filter. level.c draws the one additive quad (screen_fx_draw). */
    float screen_light, screen_desat, screen_tint[3];
    /* OP_SCREEN_FX arg 4, hs cinematic_screen_effect_set_video (rasterizer_cinematics.c:409-461): the video look while the script has control. screen_video 0 off,
     * 1 scanlines + noise, 2 with 2x overbright, 3 with 4x; screen_noise the intensity 0..1 (pinned); screen_video_tick the game tick, the seed of the noise offset
     * (OpenCE: a new random offset every tick, rasterizer_xbox_screen_effect.c:425-455). set_video wipes the filter and set_filter wipes it (:229-266). */
    uint32_t screen_video, screen_video_tick;
    float screen_noise;
    /* hs camera_set_relative (OP_FOCUS): UINT32_MAX = an absolute camera, eye as above. Else the camera point (focus_point, the shot's offset) is relative to
     * that object's bounding sphere centre, its node 0 matrix applied to focus_offset (the tag's bounding offset; OpenCE objects.c:3085), every tick
     * (camera_scripting.c scripted_camera_update): level.c resolves it on the posed actor, eye = focus_from + (centre + focus_point - focus_from) * focus_t,
     * and reports the eye back with cinematic_note_eye (the next shot's transition starts there). The object gone: the eye holds (OpenCE breaks out). */
    uint32_t focus_object;
    float focus_offset[3], focus_point[3], focus_from[3], focus_t;
    /* The camera command of the last CAMERA event (camera_scripting.c scripted_camera_set): camera_serial counts them, camera_target is the point
     * (x y z, set_camera's yaw pitch roll, fov; a relative point's x y z is its offset from the focus), camera_seconds the transition. level.c runs
     * OpenCE's observer on it (src/cam_observer.h); eye / yaw / pitch / roll / fov above are the old straight interpolation, kept for the tools. */
    uint32_t camera_serial;
    float camera_target[7], camera_seconds;
    /* The last CAMERA event with a 0 tick transition and no focus object (a cut): camera_cut_serial is its camera_serial (0: none), camera_cut its point. Retail pairs a shot's
     * `camera_set a 0` with `camera_set b N` on one tick; level.c's observer sees one frame, so it jumps to `a` first and eases to `b` from there (no glide across the cut). */
    uint32_t camera_cut_serial;
    float camera_cut[7];
    /* hs camera_set_first_person (OP_FIRST_PERSON; OpenCE camera_scripting.c:488 -> first_person_camera.c:159 first_person_camera_for_unit_and_vector): UINT32_MAX = none,
     * else the camera is that unit's (units.c:7413 unit_get_camera_position): standing, its origin raised by fp_height (bipeds.c:992 biped_get_sight_position); seated
     * (fp_seated), the parent's seat camera marker (fp_marker in node fp_node of the parent; node -1: the parent's origin). It looks along fp_forward (the unit's
     * aiming vector, the baked look track) when fp_look, else along the unit's facing; up from forward in the seat's vehicle frame (first_person_camera.c:215),
     * 70 degrees. The unit and its children are not drawn (render_objects.c:497). A later CAMERA ends it. */
    uint32_t fp_object;
    float fp_height, fp_marker[3], fp_forward[3];
    int32_t fp_node;
    uint8_t fp_seated, fp_look;
} cinematic_frame_t;
void cinematic_note_eye(const float eye[3]);
/* CINEMATIC_SOUND: source_object = the speaker (UINT32_MAX none), pos[0] and pos[1] = the snd!'s minimum and maximum distance in wu (0: the data has none) */
typedef enum { CINEMATIC_SOUND = 1, CINEMATIC_MUSIC = 2, CINEMATIC_MUSIC_STOP = 3,
               CINEMATIC_SFX = 4, CINEMATIC_SOUND_STOP = 5,
               CINEMATIC_EFFECT = 6, /* hs effect_new: tag = the effe tag index, at pos facing (yaw, pitch) */
               /* hs player_effect_*: tag = CINEMATIC_FX_*, pos = the arguments (translation: horizontal, vertical, depth wu; rotation: yaw, pitch, roll degrees; rumble set:
                * the two motors; rumble start: pos[0] maximum intensity, pos[1] attack seconds; rumble stop: pos[0] duration seconds) */
               CINEMATIC_PLAYER_EFFECT = 7,
               CINEMATIC_DEVICE = 8, /* hs device_set_position (volume 0) / device_set_power (volume 1): tag = the machine's scenario object name index, pos[0] = the desired position / power 0..1 */
               /* hs effect_new_on_object_marker: tag = the effe tag index, source_object = the actor, volume = the marker's node index, pos = the marker's position in that node, quat = its rotation
                * (xyzw); level.c resolves it on the posed actor (objects.c object_get_marker_by_name) and starts the effect there */
               CINEMATIC_EFFECT_MARKER = 9,
               CINEMATIC_SOUND_CLASS = 10,
               /* an actor's weapon fired at a point for a burst (hs ai_command_list_by_unit, a command list shoot atom; OpenCE ai/action_obey.c:2139-2152): tag = the burst's ticks, source_object = the actor,
                * volume = the muzzle's node, pos = the target point (world), quat[0..2] = the `primary trigger` marker's position in that node; level.c draws the sentinel beam from it every tick */
               CINEMATIC_FIRE = 11,
               /* #58: a recorded unit's held trigger run: tag = the weapon's fire sound, source_object = the shooter, volume = the run's ticks, pos[0] = the shot period in ticks; level.c plays it */
               CINEMATIC_FIRE_SOUND = 12 } cinematic_event_type_t;   /* hs sound_class_set_gain: tag = the class string's index (cinematic_sound_class_name), volume = the ticks, pos[0] = the gain */
const char *cinematic_sound_class_name(unsigned index);   /* the substring of the scene op's class index (build_cinematics.py SCENE_SOUND_CLASSES), NULL out of range */
enum { CINEMATIC_FX_TRANSLATION, CINEMATIC_FX_ROTATION, CINEMATIC_FX_RUMBLE_SET, CINEMATIC_FX_RUMBLE_START, CINEMATIC_FX_RUMBLE_STOP };
typedef struct { cinematic_event_type_t type; uint32_t tag, source_object; int volume; float pos[3], yaw, pitch; float quat[4]; } cinematic_event_t;

/* Reduced in-engine source timeline. Camera/flags/audio/custom animations remain
 * from the owned scenario; cinematic_anims.pak is keyed (scene << 16) | model_tag.
 * load(NULL) reads <map>/campaign/cinematics.bin of the current map. No GPU/audio ownership here. */
void cinematic_actor_pose(uint32_t object, const float position[3], float yaw, float pitch, float roll);
void cinematic_set_mouth_aperture(uint32_t source_object, float aperture);
/* A cutscene camera point stores OpenCE's (yaw, pitch, roll): camera_scripting.c:288 scripted_camera_set builds forward and up with
 * vectors3d_from_euler_angles3d -> matrix4x3_rotation_from_angles (matrix_math.c:656-686), which is NOT the plain yaw / pitch / roll of
 * level.c set_camera (forward (cp cy, cp sy, sp), right (sy, -cy, 0), roll about forward). This converts once, at load, to the angles
 * set_camera reads: the same forward and up. cinematics.bin and cameras.bin stay in OpenCE's angles (the map editor reads them). */
void cinematic_camera_angles(float yaw, float pitch, float roll, float out[3]);
int cinematic_load(const char *path);
void cinematic_unload(void);
/* The scenes of the map's cinematics.bin (DCCI header word 2, 1..CINEMATIC_MAX_SCENES): the index into its campaign_maps module's CINEMATIC_SCENES
 * (a10: 0 x10, 1 x20, 2 x30; d40: 0 x70, 1 x70 on Legendary). A scene's bsp word holds its first BSP (CINEMATIC_SCENE_BSP, an index into the map's
 * whole BSP list, map_scene_bsp_name: a10's cutscene sets a10_space and x10hangar included) and CINEMATIC_SCENE_LOCKED for a scene OpenCE does not let the player skip (no cinematic_skip_start around it). */
#define CINEMATIC_MAX_SCENES 8
#define CINEMATIC_SCENE_BSP 0xffu
#define CINEMATIC_SCENE_LOCKED 0x100u
/* The scene calls `cinematic_suppress_bsp_object_creation true` (OpenCE hs.c:10245, cinematics.c:228): while it runs object_types_reconnect_to_structure_bsp places no scenario object of the BSP
 * it loads (objects/object_types.c:1170), so a baked scene draws none of that BSP's placed rows, only its own cast (d40's x70 finale, both variants). */
#define CINEMATIC_SCENE_NO_BSP_OBJECTS 0x200u
/* A scene whose timeline carries another scene baked onto its end (campaign_maps option "merge": a10's x20 and the Keyes handover, DEPARTURE for the
 * second scene's BSP and actor load): bits 12..15 the merged scene's index + 1, bits 16..31 the tick from which START does nothing (the merged part is
 * outside OpenCE's cinematic_skip_start). */
#define CINEMATIC_SCENE_MERGED_SHIFT 12
#define CINEMATIC_SCENE_MERGED_MASK 0xf000u
#define CINEMATIC_SCENE_LOCK_SHIFT 16
unsigned cinematic_scene_count(void);
int cinematic_scene_skippable(unsigned scene);
int cinematic_scene_suppresses_bsp_objects(unsigned scene); /* CINEMATIC_SCENE_NO_BSP_OBJECTS */
int cinematic_scene_merged(unsigned scene); /* the index of the scene baked onto this one's end, -1 none */
float cinematic_scene_lock_seconds(unsigned scene); /* scene time from which START is ignored, -1 never */
int cinematic_start(unsigned scene); /* the scene index; -1 missing/invalid */
int cinematic_update(float dt); /* 1 playing, 0 done, -1 invalid runtime event */
const cinematic_frame_t *cinematic_frame(void);
int cinematic_pop_event(cinematic_event_t *event);
/* A projectile (an OP_VELOCITY object) detonated at `pos` (OpenCE projectile_detonate: the object is deleted, its detonation effect starts at the hit facing along the
 * surface normal): it stops, is never drawn again, and `effect` (an effe tag, 0 none) is queued as a CINEMATIC_EFFECT facing (yaw, pitch). CREATE of the same object starts anew. */
void cinematic_projectile_stop(uint32_t object, const float pos[3], uint32_t effect, float yaw, float pitch);
void cinematic_stop(void); /* clear actors/events for skipped + watched paths */
/* #364: hs cinematic_screen_effect_* of a gameplay script (CAMP_SCREEN_FX): op 0 start (aux 1 = clear), 1 stop, 2 set_filter (v[0..3] light lo hi, desaturation lo hi,
 * v[5] seconds), 3 tint (v[0..2]); game_tick = gameplay.tick. The frame call gives the filter to draw (1) in play; a scene's end hands its state over (cinematic_stop),
 * a new map clears it (cinematic_unload), level.c clears it on a revert (restore_checkpoint). */
void cinematic_play_screen_fx(uint32_t op, uint32_t aux, const float v[6], uint32_t game_tick);
int cinematic_play_screen_fx_frame(uint32_t game_tick, float *light, float *desat, float tint[3]);
void cinematic_play_screen_fx_reset(void);
size_t cinematic_sfx_tags(unsigned bsp, uint32_t *out, size_t capacity);
size_t cinematic_scene_sfx_tags(unsigned scene, uint32_t *out, size_t capacity);
size_t cinematic_scene_orphan_music(unsigned scene, uint32_t *out, size_t capacity);   /* #148: music loops the scene stops but never starts (level.c THEATRE) */
size_t cinematic_scene_effect_tags(unsigned scene, uint32_t *out, size_t capacity);   /* the effe tags the scene fires (OP_EFFECT), each once */
/* The baked sample of an actor under a recorded unit control (OP_PATH) at scene tick `tick`: its clip and frame (the sample 8 bytes, update_paths); 0 when the actor has no
 * path or the tick is outside it. cinematic_scene_has_paths: the scene starts a recorded unit (its footsteps need the sound table). */
int cinematic_path_sample(const cinematic_actor_t *actor, int32_t tick, const char **clip, int *frame);
int cinematic_scene_has_paths(unsigned scene);
size_t cinematic_model_tags(unsigned scene, unsigned bsp, uint32_t *out, size_t capacity);
size_t cinematic_movie_star_models(unsigned scene, uint32_t *out, size_t capacity);
/* Per model of one BSP: some actor is an explicit card (CINEMATIC_USE_CARD) and/or some actor keeps its mesh
 * (CINEMATIC_USE_MESH). Both flags: a mixed model (a card crowd member beside its mesh twins), valid; the loader keeps the
 * atlas and the mesh textures. cinematic_card_model_tags / cinematic_mesh_model_tags list the models with one flag. */
/* A weapon an actor holds is its card for every character but the heroes (user ruling 2026-10-22, "this is already true for gameplay": docs/archive/graphics/IMPOSTORS.md held weapons). The
 * test says whether a (child model tag, parent model tag) attachment is one: level.c supplies it (a weapon model of weapons.bin on a parent that is neither Cortana nor the
 * captain). NULL (the default, and the host tests): none is. The uses below then count such a child as a card, and level.c cinematic_models marks its placement
 * (placement_t.cine_held) so that draw_models hands it to draw_held_cards, the gameplay path. */
void cinematic_set_held_card_test(int (*test)(uint32_t child_model, uint32_t parent_model));
enum { CINEMATIC_USE_CARD = 1, CINEMATIC_USE_MESH = 2,
       CINEMATIC_USE_MESH_FORCED = 4,     /* with MESH: some actor asked for the mesh (REPRESENTATION 1) */
       CINEMATIC_USE_HIDDEN = 8 };        /* some actor of the model is hidden (OP_HIDE): it alone needs no texture or card */
typedef struct { uint32_t tag; uint8_t flags; } cinematic_model_use_t;
size_t cinematic_model_uses(unsigned scene, unsigned bsp, cinematic_model_use_t *out, size_t capacity);
size_t cinematic_card_model_tags(unsigned scene, unsigned bsp, uint32_t *out, size_t capacity);
size_t cinematic_mesh_model_tags(unsigned scene, unsigned bsp, uint32_t *out, size_t capacity);

#endif

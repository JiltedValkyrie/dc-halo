#ifndef DCE_CINEMATIC_H
#define DCE_CINEMATIC_H
#include <stdint.h>
#include <stddef.h>

#define CINEMATIC_MAX_ACTORS 128
typedef struct {
    uint32_t object_index, model_tag;
    float position[3], yaw, pitch, roll, scale;
    uint32_t kind; /* same placement kind as DCPL */
    int32_t animation_index; /* -1: default pose; else selected DCN2 clip index */
    uint32_t parent_object; /* UINT32_MAX when detached */
    float attachment[8]; /* local xyz, quaternion xyzw, parent node */
    float animation_start;   /* source timeline seconds; independent of load time */
    int16_t variant;         /* scenario desired permutation (OpenCE object variant_number); 0 none */
    uint32_t recording_token; /* source recording lifecycle; controls need full unit simulation */
    uint8_t movie_star; /* object_beautify: OpenCE keeps this actor at highest mesh LOD */
    uint8_t non_speaking; /* no source dialogue attached to this object in the scene */
    uint8_t representation; /* 0 source, 1 mesh, 2 explicit Dreamcast card */
    uint8_t lod;            /* dce-map-editor character LOD (OP_LOD): 0 auto, 1 high, 2 low; level.c placement_t.lod */
    /* A biped under a recorded unit control (docs/CAMPAIGN_PRESENTATION.md, tools/assets/recorded_paths.py): position and yaw follow the
     * baked root motion; locomotion_clip names the clip of its own graph to show at locomotion_frame (NULL: the model's idle). */
    int16_t path;            /* index of the baked path, -1 none */
    float path_start, path_origin[3];
    const char *locomotion_clip;
    float locomotion_frame;
    /* A vehicle under a recorded unit control (docs/CAMPAIGN_PRESENTATION.md "Recorded vehicle movement"): position and yaw / pitch / roll follow the baked
     * six degree of freedom path (OP_VPATH, tools/assets/cinematic_vehicles.py). vpath is its index, -1 none; the path ends holding its last pose. */
    int16_t vpath;
    float vpath_start;
} cinematic_actor_t;
typedef struct {
    uint32_t bsp;
    float eye[3], yaw, pitch, roll, fov;
    const char *title;
    const cinematic_actor_t *actors;
    uint32_t actor_count;
    float elapsed, duration;
    float motion_elapsed; /* x10 presentation counter begins at first moving camera */
} cinematic_frame_t;
typedef enum { CINEMATIC_SOUND = 1, CINEMATIC_MUSIC = 2, CINEMATIC_MUSIC_STOP = 3,
               CINEMATIC_SFX = 4, CINEMATIC_SOUND_STOP = 5 } cinematic_event_type_t;
typedef struct { cinematic_event_type_t type; uint32_t tag; int volume; } cinematic_event_t;

/* Reduced in-engine source timeline. Camera/flags/audio/custom animations remain
 * from the owned scenario; cinematic_anims.pak is keyed (scene << 16) | model_tag.
 * load(NULL) reads /cd/a10/campaign/cinematics.bin. No GPU/audio ownership here. */
void cinematic_actor_pose(uint32_t object, const float position[3], float yaw, float pitch, float roll);
int cinematic_load(const char *path);
void cinematic_unload(void);
int cinematic_start(unsigned scene); /* 0 x10, 1 x20, 2 x30. -1 missing/invalid */
int cinematic_update(float dt); /* 1 playing, 0 done, -1 invalid runtime event */
const cinematic_frame_t *cinematic_frame(void);
int cinematic_pop_event(cinematic_event_t *event);
void cinematic_stop(void); /* clear actors/events for skipped + watched paths */
size_t cinematic_sfx_tags(unsigned bsp, uint32_t *out, size_t capacity);
size_t cinematic_scene_sfx_tags(unsigned scene, uint32_t *out, size_t capacity);
size_t cinematic_model_tags(unsigned scene, unsigned bsp, uint32_t *out, size_t capacity);
size_t cinematic_movie_star_models(unsigned scene, uint32_t *out, size_t capacity);
/* Per model of one BSP: some actor is an explicit card (CINEMATIC_USE_CARD) and/or some actor keeps its mesh
 * (CINEMATIC_USE_MESH). Both flags: a mixed model (a card crowd member beside its mesh twins), valid; the loader keeps the
 * atlas and the mesh textures. cinematic_card_model_tags / cinematic_mesh_model_tags list the models with one flag. */
enum { CINEMATIC_USE_CARD = 1, CINEMATIC_USE_MESH = 2,
       CINEMATIC_USE_MESH_FORCED = 4 };   /* with MESH: some actor asked for the mesh (REPRESENTATION 1) */
typedef struct { uint32_t tag; uint8_t flags; } cinematic_model_use_t;
size_t cinematic_model_uses(unsigned scene, unsigned bsp, cinematic_model_use_t *out, size_t capacity);
size_t cinematic_card_model_tags(unsigned scene, unsigned bsp, uint32_t *out, size_t capacity);
size_t cinematic_mesh_model_tags(unsigned scene, unsigned bsp, uint32_t *out, size_t capacity);

#endif

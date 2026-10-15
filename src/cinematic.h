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
    float animation_start;   /* source timeline seconds; independent of load time */
} cinematic_actor_t;
typedef struct {
    uint32_t bsp;
    float eye[3], yaw, pitch, roll, fov;
    const char *title;
    const cinematic_actor_t *actors;
    uint32_t actor_count;
    float elapsed, duration;
} cinematic_frame_t;
typedef enum { CINEMATIC_SOUND = 1, CINEMATIC_MUSIC = 2, CINEMATIC_MUSIC_STOP = 3,
               CINEMATIC_SFX = 4 } cinematic_event_type_t;
typedef struct { cinematic_event_type_t type; uint32_t tag; int volume; } cinematic_event_t;

/* Reduced in-engine source timeline. Camera/flags/audio/custom animations remain
 * from the owned scenario; cinematic_anims.pak is keyed (scene << 16) | model_tag.
 * load(NULL) reads /cd/a10/campaign/cinematics.bin. No GPU/audio ownership here. */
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

#endif

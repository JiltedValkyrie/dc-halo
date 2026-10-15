#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cinematic.h"

enum { OP_BSP = 1, OP_CAMERA, OP_CREATE, OP_DESTROY, OP_MOVE, OP_SCALE,
       OP_SOUND, OP_MUSIC, OP_MUSIC_STOP, OP_CLEAR, OP_SFX, OP_ANIMATION,
       OP_ATTACH, OP_DETACH, OP_VARIANT, OP_RECORDING, OP_BEAUTIFY, OP_REPRESENTATION };
typedef struct { uint32_t first, count, ticks, bsp; } scene_t;
typedef struct { uint32_t tick, op, arg, aux; float value[8]; } event_t;
_Static_assert(sizeof(scene_t) == 16 && sizeof(event_t) == 48, "DCCI layout");
static scene_t scenes[3];
static event_t *events;
static uint32_t event_count, next_event, end_event;
static cinematic_actor_t actors[CINEMATIC_MAX_ACTORS];
static cinematic_frame_t frame;
static cinematic_event_t pending[64];
static unsigned pending_read, pending_write;
static float elapsed_ticks, motion_start_ticks, camera_start, camera_end, camera_inverse, camera_from[7], camera_to[7];
static int playing, failed;
static const char *titles[] = {"THE PILLAR OF AUTUMN", "CAPTAIN KEYES", "ESCAPE FROM THE AUTUMN"};

/* Bit check remains valid under -ffast-math. */
static int finite_value(float value) {
    uint32_t bits;
    memcpy(&bits, &value, 4);
    return (bits & 0x7f800000u) != 0x7f800000u;
}

void cinematic_stop(void) {
    playing = failed = 0;
    pending_read = pending_write = 0;
    memset(actors, 0, sizeof(actors));
    memset(&frame, 0, sizeof(frame));
    frame.actors = actors;
    frame.fov = 1.22173048f;
    elapsed_ticks = motion_start_ticks = camera_start = camera_end = camera_inverse = 0;
}

void cinematic_unload(void) {
    cinematic_stop();
    free(events); events = NULL; event_count = 0;
    memset(scenes, 0, sizeof(scenes));
}

size_t cinematic_sfx_tags(unsigned bsp, uint32_t *out, size_t capacity) {
    if (!events || !out) return 0;
    size_t count = 0;
    for (unsigned scene = 0; scene < 3; scene++) {
        unsigned current = scenes[scene].bsp;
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
    if (!events || !out || scene >= 3) return 0;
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

static void add_model(uint32_t tag, uint32_t *out, size_t capacity, size_t *count) {
    for (size_t i = 0; i < *count; ++i)
        if (out[i] == tag) return;
    if (*count < capacity) out[(*count)++] = tag;
}

/* Include actors carried across BSP switches, not only ones created there.
 * The opening keeps fighterbombers alive when it switches from space to a10a. */
size_t cinematic_model_tags(unsigned scene, unsigned bsp, uint32_t *out, size_t capacity) {
    if (!events || !out || scene >= 3) return 0;
    size_t count = 0;
    unsigned current = scenes[scene].bsp;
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
    if (!events || !out || scene >= 3) return 0;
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

/* Explicit card actors are chosen in the editor. Collect only cards needed in
 * this BSP so loading still respects the existing per-shot VRAM boundary. */
size_t cinematic_card_model_tags(unsigned scene, unsigned bsp, uint32_t *out, size_t capacity) {
    if (!events || !out || scene >= 3) return 0;
    size_t count = 0, active_count = 0;
    struct { uint32_t object, model, recording_token; uint8_t card; } active[CINEMATIC_MAX_ACTORS];
    uint32_t end = scenes[scene].first + scenes[scene].count;
    unsigned current = scenes[scene].bsp;
    for (uint32_t i = scenes[scene].first; i < end; ++i) {
        const event_t *e = &events[i];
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
            }
        } else if (e->op == OP_REPRESENTATION && e->aux <= 2) {
            for (size_t j = 0; j < active_count; ++j)
                if (active[j].object == e->arg) {
                    active[j].card = e->aux == 2;
                    break;
                }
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
        if ((e->op == OP_BSP || e->op == OP_CAMERA) && current == bsp) {
            for (size_t j = 0; j < active_count; ++j)
                if (active[j].card) add_model(active[j].model, out, capacity, &count);
        }
        if (e->op == OP_REPRESENTATION && current == bsp && e->aux == 2) {
            for (size_t j = 0; j < active_count; ++j)
                if (active[j].object == e->arg) {
                    add_model(active[j].model, out, capacity, &count);
                    break;
                }
        }
    }
    return count;
}

/* Models can be shared by card and mesh actors in one shot. Keep the mesh
 * texture resident when any non-card instance of that model is still active. */
size_t cinematic_mesh_model_tags(unsigned scene, unsigned bsp, uint32_t *out, size_t capacity) {
    if (!events || !out || scene >= 3) return 0;
    size_t count = 0, active_count = 0;
    struct { uint32_t object, model, recording_token; uint8_t card; } active[CINEMATIC_MAX_ACTORS];
    uint32_t end = scenes[scene].first + scenes[scene].count;
    unsigned current = scenes[scene].bsp;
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
                }
            } else if (e->op == OP_REPRESENTATION && e->aux <= 2) {
                for (size_t j = 0; j < active_count; ++j)
                    if (active[j].object == e->arg) {
                        active[j].card = e->aux == 2;
                        break;
                    }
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
        } while (i < end && events[i].tick == tick);
        if (current == bsp)
            for (size_t j = 0; j < active_count; ++j)
                if (!active[j].card) add_model(active[j].model, out, capacity, &count);
    }
    return count;
}

static int validate_event(const event_t *e) {
    if ((e->op == OP_ATTACH || e->op == OP_DETACH || e->op == OP_VARIANT) && (e->arg >= 65536 || e->aux >= 65536)) return 0;

    if (e->op < OP_BSP || e->op > OP_REPRESENTATION || e->tick > 108000) return 0;
    for (int i = 0; i < 8; ++i)
        if (!finite_value(e->value[i]) || e->value[i] < -1000000 || e->value[i] > 1000000) return 0;
    if (e->op == OP_ATTACH && (e->value[7] < -1 || e->value[7] >= 64 || e->value[7] != (int)e->value[7])) return 0;
    if (e->op == OP_BSP && e->arg > 8) return 0;
    if (e->op == OP_CAMERA && (e->aux > 8 || e->value[6] < 0.05f || e->value[6] > 3.14f ||
                             e->value[7] < 0 || e->value[7] > 108000)) return 0;
    if ((e->op == OP_CAMERA || e->op == OP_CREATE || e->op == OP_MOVE) &&
        (e->value[3] < -100 || e->value[3] > 100 || e->value[4] < -100 || e->value[4] > 100 ||
         e->value[5] < -100 || e->value[5] > 100)) return 0;
    if (e->op == OP_CREATE && (e->arg >= 65536 || e->aux >= 65536 || e->value[6] < 0 ||
                              e->value[6] > 10000 || e->value[7] < 0 || e->value[7] > 23 ||
                              (int)e->value[7] != e->value[7] || ((int)e->value[7] & 8))) return 0;
    if (e->op == OP_SCALE && (e->value[0] < 0 || e->value[0] > 10000)) return 0;
    if (e->op == OP_ANIMATION && (e->arg >= 65536 ||
        (e->aux != UINT32_MAX && (e->aux >= 4096 || e->value[0] < 1 || e->value[0] > 65535)))) return 0;
    if (e->op == OP_RECORDING && (e->arg >= 65536 || e->aux > 8192 ||
                                  e->value[0] < 0 || e->value[0] > 1024)) return 0;
    if (e->op == OP_DESTROY && e->aux > 8192) return 0;
    if (e->op == OP_BEAUTIFY && (e->arg >= 65536 || e->aux > 1)) return 0;
    if (e->op == OP_REPRESENTATION && (e->arg >= 65536 || e->aux < 1 || e->aux > 2)) return 0;
    if ((e->op == OP_SOUND || e->op == OP_MUSIC || e->op == OP_MUSIC_STOP || e->op == OP_SFX) &&
        (e->arg >= 65536 || e->aux > 255)) return 0;
    return 1;
}

int cinematic_load(const char *path) {
    cinematic_unload();
    FILE *file = fopen(path ? path : "/cd/a10/campaign/cinematics.bin", "rb");
    if (!file) return -1;
    uint32_t head[6];
    if (fread(head, 1, sizeof(head), file) != sizeof(head) || memcmp(head, "DCCI", 4) ||
        head[1] != 1 || head[2] != 3 || !head[3] || head[3] > 8192 || head[4] != 48 || head[5] ||
        fread(scenes, 1, sizeof(scenes), file) != sizeof(scenes)) goto invalid;
    event_count = head[3];
    events = malloc(event_count * sizeof(event_t));
    if (!events || fread(events, sizeof(event_t), event_count, file) != event_count ||
        fgetc(file) != EOF || ferror(file)) goto invalid;
    uint32_t expected_first = 0;
    for (unsigned i = 0; i < 3; ++i) {
        const scene_t *scene = &scenes[i];
        if (scene->first != expected_first || !scene->count || scene->first > event_count ||
            scene->count > event_count - scene->first || !scene->ticks || scene->ticks > 108000 || scene->bsp > 8)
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
    memcpy(frame.eye, result, 12);
    frame.yaw = result[3]; frame.pitch = result[4]; frame.roll = result[5]; frame.fov = result[6];
}

static cinematic_actor_t *find_actor(uint32_t object_index) {
    for (uint32_t i = 0; i < frame.actor_count; ++i)
        if (actors[i].object_index == object_index) return &actors[i];
    return NULL;
}

/* Preserve the last rendered attached pose when a later source event detaches. */
void cinematic_actor_pose(uint32_t object, const float position[3], float yaw, float pitch, float roll) {
    cinematic_actor_t *a=find_actor(object);
    if(a && a->parent_object != UINT32_MAX) {
        memcpy(a->position,position,12);a->yaw=yaw;a->pitch=pitch;a->roll=roll;
    }
}

static int apply(const event_t *e) {
    cinematic_actor_t *actor;
    switch (e->op) {
    case OP_BSP: frame.bsp = e->arg; break;
    case OP_CAMERA:
        sample_camera((float)e->tick);
        memcpy(camera_from, frame.eye, 12);
        camera_from[3] = frame.yaw; camera_from[4] = frame.pitch; camera_from[5] = frame.roll; camera_from[6] = frame.fov;
        memcpy(camera_to, e->value, sizeof(camera_to));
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
        memcpy(actor->position, e->value, 12);
        actor->yaw = e->value[3]; actor->pitch = e->value[4]; actor->roll = e->value[5];
        actor->scale = e->value[6]; actor->kind = (uint32_t)e->value[7] & 15u;
        actor->non_speaking = ((uint32_t)e->value[7] & 16u) != 0;
        actor->parent_object = UINT32_MAX;
        actor->animation_index = -1; actor->animation_start = 0;
        actor->variant = 0; actor->recording_token = 0; actor->movie_star = 0;
        actor->representation = 0;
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
    case OP_DESTROY:
        actor = find_actor(e->arg);
        if (actor && (!e->aux || actor->recording_token == e->aux))
            *actor = actors[--frame.actor_count];
        break;
    case OP_MOVE:
        actor = find_actor(e->arg);
        if (actor) {
            memcpy(actor->position, e->value, 12);
            actor->yaw = e->value[3]; actor->pitch = e->value[4]; actor->roll = e->value[5];
        }
        break;
    case OP_SCALE:
        actor = find_actor(e->arg);
        if (actor) actor->scale = e->value[0];
        break;
    case OP_CLEAR: frame.actor_count = 0; break;
    case OP_RECORDING:
        actor = find_actor(e->arg);
        if (actor) actor->recording_token = e->aux;
        break;
    case OP_ATTACH:
        actor = find_actor(e->arg);
        if (actor && find_actor(e->aux) && actor->parent_object == UINT32_MAX && e->arg != e->aux) {
            actor->parent_object = e->aux;
            memcpy(actor->attachment,e->value,sizeof(actor->attachment));
        }
        break;
    case OP_DETACH:
        actor = find_actor(e->arg);
        if(actor && actor->parent_object == e->aux) actor->parent_object = UINT32_MAX;
        break;
    case OP_ANIMATION:
        actor = find_actor(e->arg);
        if (actor) {
            actor->animation_index = e->aux == UINT32_MAX ? -1 : (int32_t)e->aux;
            actor->animation_start = (float)e->tick / 30.0f;
        }
        break;
    case OP_SOUND: case OP_MUSIC: case OP_MUSIC_STOP: case OP_SFX:
        /* Under heavy frame skipping drop the oldest cue, never the scene. */
        if (pending_write - pending_read >= 64) pending_read++;
        pending[pending_write++ % 64] = (cinematic_event_t){
            e->op == OP_SOUND ? CINEMATIC_SOUND : e->op == OP_MUSIC ? CINEMATIC_MUSIC :
            e->op == OP_SFX ? CINEMATIC_SFX : CINEMATIC_MUSIC_STOP, e->arg, (int)e->aux};
        break;
    default: return -1;
    }
    return 0;
}

int cinematic_start(unsigned scene) {
    cinematic_stop();
    if (!events || scene >= 3) return -1;
    frame.bsp = scenes[scene].bsp;
    frame.duration = (float)scenes[scene].ticks / 30.0f;
    frame.title = titles[scene];
    next_event = scenes[scene].first; end_event = next_event + scenes[scene].count;
    if (scene == 0) {
        for (uint32_t i = next_event; i < end_event; ++i)
            if (events[i].op == OP_CAMERA && events[i].value[7] > 0) {
                motion_start_ticks = (float)events[i].tick;
                break;
            }
    }
    memset(camera_from, 0, sizeof(camera_from));
    memset(camera_to, 0, sizeof(camera_to));
    camera_from[6] = camera_to[6] = frame.fov;
    playing = 1;
    return cinematic_update(0) < 0 ? -1 : 0;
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
        if (apply(&events[next_event++]) < 0) { failed = 1; playing = 0; return -1; }
    }
    sample_camera(elapsed_ticks);
    frame.elapsed = elapsed_ticks / 30.0f;
    frame.motion_elapsed = elapsed_ticks > motion_start_ticks ?
        (elapsed_ticks - motion_start_ticks) / 30.0f : 0;
    if (next_event == end_event && frame.elapsed >= frame.duration) playing = 0;
    return playing;
}

const cinematic_frame_t *cinematic_frame(void) { return &frame; }
int cinematic_pop_event(cinematic_event_t *event) {
    if (!event || pending_read == pending_write) return 0;
    *event = pending[pending_read++ % 64];
    return 1;
}

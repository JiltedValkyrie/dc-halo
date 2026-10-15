#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cinematic.h"

enum { OP_BSP = 1, OP_CAMERA, OP_CREATE, OP_DESTROY, OP_MOVE, OP_SCALE,
       OP_SOUND, OP_MUSIC, OP_MUSIC_STOP, OP_CLEAR, OP_SFX, OP_ANIMATION };
typedef struct { uint32_t first, count, ticks, bsp; } scene_t;
typedef struct { uint32_t tick, op, arg, aux; float value[8]; } event_t;
_Static_assert(sizeof(scene_t) == 16 && sizeof(event_t) == 48, "DCCI layout");
static scene_t scenes[3];
static event_t *events;
static uint32_t event_count, next_event, end_event;
static cinematic_actor_t actors[CINEMATIC_MAX_ACTORS];
static cinematic_frame_t frame;
static cinematic_event_t pending[16];
static unsigned pending_read, pending_write;
static float elapsed_ticks, camera_start, camera_end, camera_inverse, camera_from[7], camera_to[7];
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
    elapsed_ticks = camera_start = camera_end = camera_inverse = 0;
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
    struct { uint32_t object, model; } active[CINEMATIC_MAX_ACTORS];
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
            }
            if (current == bsp) add_model(e->aux, out, capacity, &count);
        } else if (e->op == OP_DESTROY) {
            for (size_t j = 0; j < active_count; ++j)
                if (active[j].object == e->arg) {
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

static int validate_event(const event_t *e) {
    if (e->op < OP_BSP || e->op > OP_ANIMATION || e->tick > 108000) return 0;
    for (int i = 0; i < 8; ++i)
        if (!finite_value(e->value[i]) || e->value[i] < -1000000 || e->value[i] > 1000000) return 0;
    if (e->op == OP_BSP && e->arg > 8) return 0;
    if (e->op == OP_CAMERA && (e->aux > 8 || e->value[6] < 0.05f || e->value[6] > 3.14f ||
                             e->value[7] < 0 || e->value[7] > 108000)) return 0;
    if ((e->op == OP_CAMERA || e->op == OP_CREATE || e->op == OP_MOVE) &&
        (e->value[3] < -100 || e->value[3] > 100 || e->value[4] < -100 || e->value[4] > 100 ||
         e->value[5] < -100 || e->value[5] > 100)) return 0;
    if (e->op == OP_CREATE && (e->arg >= 65536 || e->aux >= 65536 || e->value[6] < 0 ||
                              e->value[6] > 10000 || e->value[7] < 0 || e->value[7] > 7)) return 0;
    if (e->op == OP_SCALE && (e->value[0] < 0 || e->value[0] > 10000)) return 0;
    if (e->op == OP_ANIMATION && (e->arg >= 65536 ||
        (e->aux != UINT32_MAX && (e->aux >= 4096 || e->value[0] < 1 || e->value[0] > 65535)))) return 0;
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
        actor->scale = e->value[6]; actor->kind = (uint32_t)e->value[7];
        actor->animation_index = -1; actor->animation_start = 0;
        break;
    case OP_DESTROY:
        actor = find_actor(e->arg);
        if (actor) *actor = actors[--frame.actor_count];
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
    case OP_ANIMATION:
        actor = find_actor(e->arg);
        if (actor) {
            actor->animation_index = e->aux == UINT32_MAX ? -1 : (int32_t)e->aux;
            actor->animation_start = (float)e->tick / 30.0f;
        }
        break;
    case OP_SOUND: case OP_MUSIC: case OP_MUSIC_STOP: case OP_SFX:
        if (pending_write - pending_read >= 16) return -1;
        pending[pending_write++ % 16] = (cinematic_event_t){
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
    /* A disc stall cannot skip seconds of dialogue or overflow the event queue. */
    if (dt > 0.25f) dt = 0.25f;
    elapsed_ticks += dt * 30;
    while (next_event < end_event && events[next_event].tick <= elapsed_ticks) {
        if (apply(&events[next_event++]) < 0) { failed = 1; playing = 0; return -1; }
    }
    sample_camera(elapsed_ticks);
    frame.elapsed = elapsed_ticks / 30.0f;
    if (next_event == end_event && frame.elapsed >= frame.duration) playing = 0;
    return playing;
}

const cinematic_frame_t *cinematic_frame(void) { return &frame; }
int cinematic_pop_event(cinematic_event_t *event) {
    if (!event || pending_read == pending_write) return 0;
    *event = pending[pending_read++ % 16];
    return 1;
}

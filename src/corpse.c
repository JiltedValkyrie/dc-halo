#include <math.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "corpse.h"

static int finite_f(float v) { return v == v && fabsf(v) < 1.0e30f; }

/* objects_visible_to_any_player stand-in: drawn within the last CORPSE_SEEN_FRAMES frames. A stamp from the future (the frame counter
 * was reset) counts as recent: protecting a body is the safe error. */
static int recently_seen(const corpse_t *c, uint32_t frame) {
    return c->seen && (int32_t)(frame - c->visible_stamp) < CORPSE_SEEN_FRAMES;
}

/* True if a is older than b (insertion order, wrap safe). */
static int older(const corpse_t *a, const corpse_t *b) { return (int32_t)(a->seq - b->seq) < 0; }

void corpse_init(corpse_pool_t *p) { if (p) memset(p, 0, sizeof *p); }
void corpse_clear(corpse_pool_t *p) { corpse_init(p); }

/* The slot an actor body takes. objects.c:4208-4220 walks the garbage list from its end (the oldest) and skips whatever a player can
 * see; with no pressure (a free slot) nothing is collected at all. */
static int pick_actor_slot(const corpse_pool_t *p, uint32_t frame) {
    int unseen = -1, any = -1, placed = -1;
    for (int i = 0; i < CORPSE_ACTOR_SLOTS; i++)
        if (!p->c[i].used) return i;
    for (int i = 0; i < CORPSE_ACTOR_SLOTS; i++) {
        const corpse_t *c = &p->c[i];
        if (c->placed) {    /* _object_cannot_be_garbage_bit (units.c:4786): evicted only when nothing else is left */
            if (placed < 0 || older(c, &p->c[placed])) placed = i;
            continue;
        }
        if (any < 0 || older(c, &p->c[any])) any = i;
        if (!recently_seen(c, frame) && (unseen < 0 || older(c, &p->c[unseen]))) unseen = i;
    }
    if (unseen >= 0) return unseen;
    return any >= 0 ? any : placed;         /* every body in sight: DC departure, OpenCE would not collect */
}

int corpse_add(corpse_pool_t *p, const corpse_spawn_t *s, uint32_t frame) {
    if (!p || !s || !finite_f(s->pos[0]) || !finite_f(s->pos[1]) || !finite_f(s->pos[2]) || !finite_f(s->yaw)) return -1;
    int slot;
    if (s->is_player) slot = CORPSE_PLAYER_SLOT;
    else {
        slot = corpse_find_by_actor(p, s->actor_id);    /* the same actor again: keep one body, refresh it */
        if (slot < 0) slot = pick_actor_slot(p, frame);
    }
    corpse_t *c = &p->c[slot];
    memset(c, 0, sizeof *c);
    c->model_tag = s->model_tag; c->actor_id = s->is_player ? CORPSE_NO_ACTOR : s->actor_id; c->start_tick = s->start_tick;
    for (int k = 0; k < 3; k++) c->pos[k] = s->pos[k];
    c->yaw = s->yaw;
    c->clip = s->clip; c->clip_frames = s->clip_frames;
    c->seq = p->next_seq++;
    c->used = 1; c->is_player = s->is_player ? 1 : 0;
    c->placed = (s->placed && !s->is_player) ? 1 : 0;
    /* A body is made in sight of the fight and is drawn on the next frame: stamp it rendered now, so a second death in the same moment
     * cannot evict the one that has not been drawn yet while older, drawn bodies are protected. */
    c->seen = 1; c->visible_stamp = frame;
    c->done = (s->clip < 0 || s->clip_frames == 0 || c->placed);     /* no clip: nothing to play, nothing to move; a placed body is already at its rest frame */
    return slot;
}

int corpse_add_placed(corpse_pool_t *p, const corpse_spawn_t *s, uint32_t frame) {
    if (!p || !s || s->is_player || !s->placed) return -1;
    int have = corpse_find_by_actor(p, s->actor_id);
    if (have >= 0) return have;
    int free_slots = 0;
    for (int i = 0; i < CORPSE_ACTOR_SLOTS; i++) free_slots += !p->c[i].used;
    if (free_slots <= CORPSE_ACTOR_RESERVE) return -1;   /* corpse_add would find a free slot: it never reaches the eviction path */
    return corpse_add(p, s, frame);
}

int corpse_placed_try(corpse_pool_t *p, uint8_t *attempted, const corpse_spawn_t *s, uint32_t frame) {
    if (!p || !attempted || !s) return -1;
    if (*attempted) return s->placed ? corpse_find_by_actor(p, s->actor_id) : -1;
    *attempted = 1;
    return corpse_add_placed(p, s, frame);
}

void corpse_mark_visible(corpse_pool_t *p, int slot, uint32_t frame) {
    if (!p || slot < 0 || slot >= CORPSE_MAX || !p->c[slot].used) return;
    p->c[slot].seen = 1;
    p->c[slot].visible_stamp = frame;
}

int corpse_find_by_actor(const corpse_pool_t *p, uint32_t actor_id) {
    if (!p || actor_id == CORPSE_NO_ACTOR) return -1;
    for (int i = 0; i < CORPSE_ACTOR_SLOTS; i++)
        if (p->c[i].used && p->c[i].actor_id == actor_id) return i;
    return -1;
}

int corpse_find_player(const corpse_pool_t *p) { return p && p->c[CORPSE_PLAYER_SLOT].used ? CORPSE_PLAYER_SLOT : -1; }

const corpse_t *corpse_get(const corpse_pool_t *p, int slot) {
    return p && slot >= 0 && slot < CORPSE_MAX && p->c[slot].used ? &p->c[slot] : NULL;
}

float corpse_pose_time(const corpse_t *c, uint32_t tick) {
    if (c && c->placed && c->clip >= 0 && c->clip_frames != 0)
        return (float)(c->clip_frames > 4 ? c->clip_frames - 4 : 0);    /* units.c:4782 death_frame_index = MAX(0, frame_count - 4) */
    if (!c || c->clip < 0 || c->clip_frames == 0 || tick < c->start_tick) return 0.0f;
    uint32_t t = tick - c->start_tick, last = (uint32_t)c->clip_frames - 1u;
    return (float)(t > last ? last : t);    /* one frame per 30 Hz tick, hold the last (units.c:10351-10391) */
}

int corpse_step(corpse_pool_t *p, uint32_t tick, corpse_motion_fn fn, void *user) {
    if (!p) return 0;
    int moved = 0;
    for (int i = 0; i < CORPSE_MAX; i++) {
        corpse_t *c = &p->c[i];
        if (!c->used || c->done || tick < c->start_tick) continue;     /* before its clip starts: no frame to consume */
        uint32_t target = (uint32_t)corpse_pose_time(c, tick);
        int consumed = 0;
        while (c->next_frame <= target && c->next_frame < c->clip_frames) {
            float m[3] = {0.0f, 0.0f, 0.0f};
            if (fn && fn(user, c->model_tag, c->clip, c->next_frame, m) && finite_f(m[0]) && finite_f(m[1]) && finite_f(m[2])) {
                /* bipeds.c:3719-3741 turns the body by dyaw first, then the velocity is taken in the new forward/left frame */
                c->yaw += m[2];
                shz_sincos_t sc = shz_sincosf(c->yaw);
                c->pos[0] += m[0] * sc.cos - m[1] * sc.sin;
                c->pos[1] += m[0] * sc.sin + m[1] * sc.cos;
            }
            c->next_frame++; consumed = 1;
        }
        if (c->next_frame >= c->clip_frames) c->done = 1;   /* ignore_translation (units.c:10387) */
        moved += consumed;
    }
    return moved;
}

void corpse_remove(corpse_pool_t *p, int slot) {
    if (p && slot >= 0 && slot < CORPSE_MAX) memset(&p->c[slot], 0, sizeof p->c[slot]);
}

int corpse_remove_model(corpse_pool_t *p, uint32_t model_tag) {
    int n = 0;
    if (!p) return 0;
    for (int i = 0; i < CORPSE_MAX; i++)
        if (p->c[i].used && p->c[i].model_tag == model_tag) { corpse_remove(p, i); n++; }
    return n;
}

int corpse_count(const corpse_pool_t *p) {
    int n = 0;
    if (p) for (int i = 0; i < CORPSE_MAX; i++) n += p->c[i].used;
    return n;
}

int corpse_count_actors(const corpse_pool_t *p) {
    int n = 0;
    if (p) for (int i = 0; i < CORPSE_ACTOR_SLOTS; i++) n += p->c[i].used;
    return n;
}

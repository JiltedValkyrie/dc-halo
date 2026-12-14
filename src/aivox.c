#include "aivox.h"
#include "asset_open.h"
#include <stdio.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "sfx.h"
#include "dce_mem.h"

/* OpenCE units/unit_dialogue.c global_speech_override_priorities :178 (indexed by unit_speech_priority) */
static const uint8_t override_priority[AIVOX_PRIORITIES] = {
    AIVOX_NONE, AIVOX_NONE, AIVOX_IDLE, AIVOX_IDLE, AIVOX_PAIN, AIVOX_PAIN, AIVOX_SHOUT, AIVOX_SHOUT,
    AIVOX_INVOLUNTARY, AIVOX_INVOLUNTARY, AIVOX_DEATH };
/* global_speech_queue_times :195, seconds; 0: never queued, REAL_MAX (scripted): always */
static const float queue_seconds[AIVOX_PRIORITIES] = { 0, 0, 0, 1.5f, 3, 4, -1, 3, 3, 3, 3 };

/* ai/ai_communication.c :1000-1075 */
enum { COMM_YELL = 6, COMM_EXCLAIM = 7, COMM_PRIORITIES = 8 };
static const uint8_t comm_speech_priority[COMM_PRIORITIES] = { 0, 3, 3, 3, 4, 5, 5, 8 };   /* communication_speech_priorities */
static const float timer_tolerance[COMM_PRIORITIES][2][5] = {   /* communication_timer_tolerances: chatter, talk, -, shout, minimum */
    { { 0, 0, 0, 0, 0 }, { 0, 0, 0, 0, 0 } },
    { { 4.0f, 4.5f, 2.5f, 2.0f, 0 }, { 5.0f, 5.0f, 3.0f, 2.5f, 0 } },
    { { 3.0f, 3.5f, 2.0f, 1.5f, 0 }, { 4.5f, 4.5f, 2.5f, 2.0f, 0 } },
    { { 0.3f, 1.0f, 1.0f, 1.0f, 0.8f }, { 1.0f, 2.0f, 1.5f, 1.5f, 0.3f } },
    { { 0, 0.5f, 0.5f, 0.5f, 1.3f }, { 0.2f, 1.0f, 1.0f, 1.0f, 0.8f } },
    { { 0, 0, 1.0f, 1.0f, 1.5f }, { 0, 0, 1.5f, 1.5f, 1.0f } },
    { { 0, 0, 0.5f, 0, 1.5f }, { 0, 0, 0.5f, 0, 1.5f } },
    { { 0, 0, 0.5f, 0, 0 }, { 0, 0, 0.5f, 0, 0 } },
};
#define OVERLAP_TICKS 45          /* communication_overlap_time_modifier */
#define LOW_PRIORITY_TIMEOUT 30   /* communication_timeout_low_priority_modifier */
#define PLAYER_RANGE 30.0f        /* communication_player_absolute_range */
#define IDEAL_MIN 3.0f            /* communication_player_ideal_range_min / max / fov */
#define IDEAL_MAX 15.0f
#define IDEAL_FOV 0.70710677f
#define LOW_RATING 2.0f           /* communication_player_rating_low_priority */
#define LOST_TICKS 180            /* enemy_status_enabled[2] */

/* The dialogue usages this port raises (global_dialogue_table :1180: sighted_enemy 108 and 109, found_enemy 110). `status` is
 * required_enemy_status: 0 the actor never had a target, 2 it has none visible for 180 ticks or ever. lookup flag clear: the voice
 * must own the slot itself. */
enum { EV_SIGHTED, EV_FOUND, EV_DEATH };
enum { STATUS_NEVER = 0, STATUS_LOST = 2, STATUS_ANY = 255 };
enum { HOST_ANY = 255, HOST_SELF = 1, HOST_FRIEND = 2, HOST_ENEMY = 3 };   /* _comm_hostility_* (ai_communication.h) */
/* hostility / cause_player: required_hostility and required_cause_race (race player bit, ai/actor_types.h _race_player) of the row. The two death rows
 * (:1131-1137) have protagonist_type friend: a WITNESS speaks, found by run_friend_died, 0.8 s later (communication_play_delays[2]). */
typedef struct { uint8_t event, comm_priority, voc, status, hostility, cause_player; float weight, repeat; } usage_t;
static const usage_t usages[AIVOX_USAGES] = {
    { EV_SIGHTED, 5, AIVOX_VOC_NEW_ENEMY, STATUS_NEVER, HOST_ANY, 0, 10.0f, 10.0f },
    { EV_SIGHTED, 5, AIVOX_VOC_RECENT_ENEMY, STATUS_LOST, HOST_ANY, 0, 10.0f, 25.0f },
    { EV_FOUND, 5, AIVOX_VOC_OLD_ENEMY, STATUS_LOST, HOST_ANY, 0, 10.0f, 25.0f },
    { EV_DEATH, 2, AIVOX_VOC_FRIEND_DIED, STATUS_ANY, HOST_ANY, 0, 10.0f, 0.0f },
    { EV_DEATH, 2, AIVOX_VOC_FRIEND_KILLED_BY_PLAYER, STATUS_ANY, HOST_ENEMY, 1, 10.0f, 0.0f },
};
#define FRIEND_RANGE 10.0f        /* ai_communication_event :6425 find_global_actor_to_talk maximum_distance for protagonist friend */
#define FRIEND_DELAY 24           /* communication_play_delays[friend] 0.8 s */

enum { PEND_HURT, PEND_DIE, PEND_SCREAM, PEND_SIGHTED, PEND_FRIEND_DIED };

static float frand(aivox_t *a) {
    a->rng = a->rng * 1664525u + 1013904223u;
    return (float)(a->rng >> 8) * (1.0f / 16777216.0f);
}

static int imax(int x, int y) { return x > y ? x : y; }

static shz_vec3_t vec(const float p[3]) { return shz_vec3_init(p[0], p[1], p[2]); }

/* #111 (hardware report: no Flood pain or death sounds): played / dropped, then each voice that played a pain or a death, "v_flood pain 3 death 5". One row a level exit. */
void aivox_vocals_row(const aivox_t *a) {
    if (!a->loaded) return;
    char line[240];
    int n = snprintf(line, sizeof(line), "VOCALS: played %lu, dropped %lu", (unsigned long)a->stats_played, (unsigned long)a->stats_dropped);
    for (uint32_t i = 0; i < a->voice_count && i < AIVOX_MAX_VOICES && n > 0 && (size_t)n < sizeof(line); i++)
        if (a->voice_pain[i] || a->voice_death[i])
            n += snprintf(line + n, sizeof(line) - (size_t)n, "; %s pain %u death %u", a->voices[i].block, (unsigned)a->voice_pain[i], (unsigned)a->voice_death[i]);
    printf("%s\n", line);
}

void aivox_reset(aivox_t *a) {
    uint32_t rng = a->rng ? a->rng : 0x6a09e667u;
    dce_memset(a, 0, sizeof(*a));
    a->rng = rng;
    for (unsigned i = 0; i < GP_MAX_ACTORS; i++) { a->units[i].id = UINT32_MAX; a->units[i].voice = AIVOX_NO_VOICE; a->units[i].live = -1; }
    for (unsigned i = 0; i < AIVOX_MAX_LIVE; i++) a->live[i].chan = -1;
    for (unsigned u = 0; u < AIVOX_USAGES; u++)
        for (unsigned t = 0; t < AIVOX_TEAMS; t++) a->usage[u][t].last_spoken = a->usage[u][t].disable_until = AIVOX_NONE_TIME;
}

/* ---- the table ---- */
int aivox_parse(aivox_t *a, const uint8_t *data, size_t size) {
    aivox_reset(a);
    if (!data || size < 20 || memcmp(data, "DCAV", 4)) return -1;
    uint32_t version, nv, ns, nr;
    dce_memcpy(&version, data + 4, 4); dce_memcpy(&nv, data + 8, 4); dce_memcpy(&ns, data + 12, 4); dce_memcpy(&nr, data + 16, 4);
    if (version != 1 || nv > AIVOX_MAX_VOICES || ns > AIVOX_MAX_SLOTS || nr > AIVOX_MAX_VARIANTS) return -1;
    if (size != 20u + nv * 24u + ns * 8u + nr * 12u) return -1;
    const uint8_t *p = data + 20;
    for (uint32_t i = 0; i < nv; i++, p += 24) {
        aivox_voice_t *v = &a->voices[i];
        dce_memcpy(v->block, p, 16);
        v->block[16] = 0;
        dce_memcpy(&v->first, p + 16, 2); dce_memcpy(&v->count, p + 18, 2);
        v->pool = p[20];
        v->ally = (uint8_t)(p[21] & AIVOX_VOICE_ALLY);
        if ((uint32_t)v->first + v->count > ns) { aivox_reset(a); return -1; }
    }
    for (uint32_t i = 0; i < ns; i++, p += 8) {
        aivox_slot_t *s = &a->slots[i];
        dce_memcpy(&s->tag, p, 4); dce_memcpy(&s->ticks, p + 4, 2);
        s->voc = p[6];
        s->exact = p[7] & 1u;
    }
    for (uint32_t i = 0; i < nr; i++, p += 12) {
        aivox_variant_t *r = &a->variants[i];
        dce_memcpy(&r->actv, p, 4);
        r->voice = p[4]; r->pool = p[5];
        dce_memcpy(r->idle, p + 6, 4);
        if (r->voice != AIVOX_NO_VOICE && r->voice >= nv) { aivox_reset(a); return -1; }
    }
    a->voice_count = nv; a->slot_count = ns; a->variant_count = nr;
    a->loaded = 1;
    return 0;
}

int aivox_load(aivox_t *a, const char *path) {
    aivox_reset(a);
    FILE *f = sh4der_asset_fopen(path, "rb");
    if (!f) return -1;
    uint8_t buf[20 + AIVOX_MAX_VOICES * 24 + AIVOX_MAX_SLOTS * 8 + AIVOX_MAX_VARIANTS * 12 + 1];
    size_t n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    return aivox_parse(a, buf, n);
}

static int prepare_voices(aivox_t *a, int allies) {
    int ready = 0;
    for (uint32_t i = 0; i < a->voice_count; i++) {
        aivox_voice_t *v = &a->voices[i];
        sfx_block_t b;
        if (v->ally != (allies != 0)) continue;
        v->ready = 0;
        int index = sfx_block_find(v->block, &b);
        if (index >= 0 && sfx_block_in_area((uint32_t)index) && sfx_preload_block(b.first, b.count) > 0) {
            v->ready = 1;
            ready++;
        }
    }
    return ready;
}

int aivox_prepare(aivox_t *a) {
    for (uint32_t i = 0; i < a->voice_count; i++) a->voices[i].ready = 0;   /* the allies too, until aivox_prepare_allies */
    return prepare_voices(a, 0);
}
int aivox_prepare_allies(aivox_t *a) { return prepare_voices(a, 1); }

int aivox_prepare_chatter(aivox_t *a) {
    int loaded = 0;
    for (uint32_t i = 0; i < a->voice_count; i++) {
        const aivox_voice_t *v = &a->voices[i];
        char name[24];
        sfx_block_t b;
        if (!v->ready) continue;   /* the voice's own block is not in: its unit never speaks */
        snprintf(name, sizeof(name), "%s_c", v->block);
        const int index = sfx_block_find(name, &b);
        if (index >= 0 && sfx_block_in_area((uint32_t)index) && sfx_preload_block(b.first, b.count) > 0) loaded++;
    }
    return loaded;
}

/* ---- speech rules ---- */
static int find_slot(const aivox_t *a, unsigned voice, int voc, int allow_lookup) {
    if (voice >= a->voice_count) return AIVOX_NO_SLOT;
    const aivox_voice_t *v = &a->voices[voice];
    for (unsigned i = 0; i < v->count; i++) {
        const aivox_slot_t *s = &a->slots[v->first + i];
        if (s->voc == voc) return (allow_lookup || s->exact) ? (int)(v->first + i) : AIVOX_NO_SLOT;
    }
    return AIVOX_NO_SLOT;
}

/* unit_dialogue.c unit_test_speech :229. The vocalization lookup is baked: the voice's slot for `voc` already holds the sound the
 * fallback table reaches (tools/assets/aivox.py resolve_slot); without allow_lookup only a slot the voice owns counts. */
int aivox_test_speech(const aivox_t *a, const aivox_unit_t *u, int priority, int allow_lookup, int allow_queue, int voc, int dead, int *slot) {
    int found = find_slot(a, u->voice, voc, allow_lookup);
    if (slot) *slot = found;
    if (found < 0 || priority <= AIVOX_NONE || priority >= AIVOX_PRIORITIES) return AIVOX_PLAY_NONE;
    if (dead && priority != AIVOX_DEATH) return AIVOX_PLAY_NONE;
    int current = u->cur.prio;
    if (current == AIVOX_NONE) return AIVOX_PLAY_IMMEDIATE;
    int queued = u->queued.prio, highest = imax(current, queued);
    if ((priority == AIVOX_PAIN || priority == AIVOX_INVOLUNTARY || priority == AIVOX_DEATH) &&
        u->played && u->sound_timer == 0 && priority > highest) {
        current = AIVOX_NONE;
        highest = queued;
    }
    if (override_priority[priority] >= highest) return AIVOX_PLAY_IMMEDIATE_DEQUEUE;
    if (priority >= AIVOX_INVOLUNTARY && override_priority[priority] >= current) return AIVOX_PLAY_IMMEDIATE;
    if (!allow_queue || queue_seconds[priority] == 0.0f) return AIVOX_PLAY_NONE;
    int can_queue = queue_seconds[priority] < 0.0f || u->post_delay + u->sound_timer < (int16_t)(queue_seconds[priority] * 30.0f);
    if (!can_queue) return AIVOX_PLAY_NONE;
    /* :357-385: below the highest priority a line queues only when it outranks the queued one (the switch there can only set
     * can_queue to TRUE again, it is already TRUE after the time test) */
    if (priority <= highest && priority <= queued) return AIVOX_PLAY_NONE;
    return AIVOX_PLAY_QUEUE;
}

/* unit_speak :607. A dead unit speaks only at death priority; the sound timer is the sound's longest permutation (:351). */
static void speak(const aivox_t *a, aivox_unit_t *u, int play_type, const aivox_item_t *item) {
    if (u->dead && item->prio != AIVOX_DEATH) return;
    if (play_type >= AIVOX_PLAY_IMMEDIATE) {
        aivox_item_t copy = *item;   /* the item may be the queued one */
        u->cur = copy;
        if (play_type == AIVOX_PLAY_IMMEDIATE_DEQUEUE && u->queued.prio > AIVOX_NONE) u->queued.prio = AIVOX_NONE;
        u->pre_delay = copy.delay;
        u->played = 0;
        u->finished = 0;
        u->post_delay = copy.pause;
        u->sound_timer = copy.slot >= 0 ? (int16_t)a->slots[copy.slot].ticks : 45;
        u->live = -1;
    } else if (play_type == AIVOX_PLAY_QUEUE && u->cur.prio > AIVOX_NONE) u->queued = *item;
}

/* ai_communication.c:2473 actor_communication_team: the clock team is the actor TYPE's race (_race_human_bit -> 0, _race_covenant_bit -> 1, else NONE and no clock),
 * NOT game_team / the allegiance table (a Flood-allied or script-allied actor keeps its race). The port's faction is the race for human and covenant kinds, so this
 * is already the OpenCE mapping and must not read gameplay_faction_of_team. Flood / sentinel kinds (race flood*, sentinel: NONE in OpenCE) share the covenant
 * clocks here: HYPOTHESIS, harmless, they have no dialogue tags. */
static int team_of(unsigned faction) { return faction == GP_HUMAN || faction == GP_PLAYER || faction == GP_NEUTRAL ? 0 : 1; }

/* actor_reset_idle_vocalization_timer :2637 */
static void reset_idle(aivox_t *a, aivox_unit_t *u, int in_combat) {
    const uint8_t *b = u->idle + (in_combat ? 2 : 0);
    float lo = (float)b[0] * 0.1f, hi = (float)b[1] * 0.1f;
    float delay = lo + frand(a) * (hi - lo);
    int offset = u->cur.prio > AIVOX_NONE ? u->sound_timer : 0;
    u->idle_combat = (uint8_t)in_combat;
    u->idle_timer = (int16_t)(delay * 30.0f + (float)offset);
}

/* ai_communication_update_speech_timers :3122 (usage < 0: no dialogue usage, as unit_scream). `team` follows the speaker. */
static void speech_timers(aivox_t *a, aivox_unit_t *u, int prio, int usage, int team) {
    int32_t notification = a->now + imax(0, u->sound_timer - OVERLAP_TICKS);
    u->last_finished = notification;
    reset_idle(a, u, u->idle_combat);
    if (prio <= AIVOX_SHOUT) {
        a->last_chatter[team] = imax(a->last_chatter[team], notification);
        if (prio >= AIVOX_TALK) a->last_talk[team] = imax(a->last_talk[team], notification);
        if (prio >= AIVOX_SHOUT) a->last_shout[team] = imax(a->last_shout[team], notification);
    }
    if (usage >= 0) {
        a->usage[usage][team].last_spoken = a->now;
        if (usages[usage].repeat > 0.0f) a->usage[usage][team].disable_until = (int32_t)(usages[usage].repeat * 30.0f) + notification;
    }
}

/* ---- the listener ---- */
/* The AI clips are mono, so OpenCE plays them on a 3D channel (sound_manager.c update_channels :3474): DirectSound inverse distance
 * with the class minimum distance, min / d beyond it (port/linux/src/dsound_sdl.c distance_attenuation, rolloff 1), and the sound is
 * cut past the class maximum distance (source_audible :3263-3316). The linear 1 - (d - min) / (max - min) of :3597 is the 2D stereo path. */
float aivox_volume(float distance) {
    if (distance <= AIVOX_MIN_DISTANCE) return 1.0f;
    if (distance > AIVOX_MAX_DISTANCE) return 0.0f;
    return AIVOX_MIN_DISTANCE * shz_invf(distance);
}

/* ai_communication_get_player_rating :2840 for one player (the listener). */
float aivox_player_rating(const float head[3], const aivox_listener_t *l, const aivox_world_t *world) {
    shz_vec3_t eye = vec(l->eye), h = vec(head);
    float d2 = shz_vec3_distance_sqr(eye, h);
    if (d2 >= PLAYER_RANGE * PLAYER_RANGE) return 0.0f;
    float d = shz_sqrtf(d2), rating = 1.0f;
    if (d >= IDEAL_MAX) return rating;
    int clear = d2 < IDEAL_MIN * IDEAL_MIN || !world || !world->trace || world->trace(world->user, l->eye, head) >= 0.999f;
    rating = d < IDEAL_MIN ? 2.0f : 1.0f + (IDEAL_MAX - d) / (IDEAL_MAX - IDEAL_MIN);
    if (clear) rating += 0.5f;
    if (d > 1.0e-4f) {
        float facing = shz_vec3_dot(vec(l->forward), shz_vec3_sub(h, eye)) / d;
        if (facing > IDEAL_FOV) rating += 0.7f - (1.0f - facing) / (1.0f - IDEAL_FOV) * 0.35f;
    }
    return rating;
}

static void head_of(const gameplay_actor_t *act, float head[3]) {
    head[0] = act->pos[0]; head[1] = act->pos[1]; head[2] = act->pos[2] + act->height * 0.9f;
}

/* ---- live voices ---- */
static int live_free(aivox_t *a, int prio) {
    int victim = -1;
    for (int i = 0; i < AIVOX_MAX_LIVE; i++) {
        if (a->live[i].chan < 0 || a->live[i].end <= a->now) { a->live[i].chan = -1; return i; }
        if (a->live[i].prio < prio && (victim < 0 || a->live[i].prio < a->live[victim].prio ||
            (a->live[i].prio == a->live[victim].prio && a->live[i].end < a->live[victim].end))) victim = i;
    }
    if (victim >= 0) {   /* a line takes the voice of a lesser one: death and scream always find room, an idle remark never does */
        sfx_stop(a->live[victim].chan);   /* only while it still plays: the channel is reused once it ends */
        a->live[victim].chan = -1;
        return victim;
    }
    return -1;
}

/* object_impulse_sound_new at the head marker (unit_dialogue.c:1040): the Dreamcast plays it at a volume and pan fixed at the start
 * (sfxmgr has no per-clip update), from the unit_dialog class distances, and at most AIVOX_MAX_LIVE at once. */
/* dsound_sdl.c spatialize: side over the horizontal distance in the listener frame (side and ahead), shrunk inside the minimum
 * distance, times 0.75; 128 centred. Small and out of line: sh-elf-gcc ices on long shz_vec3 chains. */
__attribute__((noinline)) static int pan_of(const float head[3], const aivox_listener_t *l, float d) {
    shz_vec3_t delta = shz_vec3_sub(vec(head), vec(l->eye));
    float side = shz_vec3_dot(delta, vec(l->right)), ahead = shz_vec3_dot(delta, vec(l->forward));
    float h2 = shz_vec2_magnitude_sqr(shz_vec2_init(side, ahead));
    float pn = h2 > 1.0e-8f ? side * shz_inv_sqrtf(h2) : 0.0f;
    if (d < AIVOX_MIN_DISTANCE) pn *= d * shz_invf(AIVOX_MIN_DISTANCE);
    pn *= 0.75f;
    int pan = 128 + (int)(pn * 127.0f + (pn >= 0.0f ? 0.5f : -0.5f));
    return pan < 0 ? 0 : pan > 255 ? 255 : pan;
}

/* sound_find_channel :2240: a speech class sound takes over the channel of the same source's earlier speech sound, so a unit's new
 * line cuts its previous clip (only while that one still plays: the KOS channel is reused once it ends). */
static void cut_own_clip(aivox_t *a, unsigned index) {
    for (int i = 0; i < AIVOX_MAX_LIVE; i++)
        if (a->live[i].chan >= 0 && a->live[i].unit == index && a->live[i].end > a->now) {
            sfx_stop(a->live[i].chan);
            a->live[i].chan = -1;
        }
}

__attribute__((noinline)) static void start_sound(aivox_t *a, aivox_unit_t *u, unsigned index, const gameplay_actor_t *act, const aivox_listener_t *l) {
    const aivox_slot_t *s = &a->slots[u->cur.slot];
    float head[3];
    head_of(act, head);
    float d = shz_vec3_distance(vec(l->eye), vec(head)), gain = aivox_volume(d);
    int volume = (int)(255.0f * gain + 0.5f);
    cut_own_clip(a, index);
    if (volume < 3) { a->stats_dropped++; return; }   /* out of earshot: the speech timers still run */
    int pan = pan_of(head, l, d);
    int slot = live_free(a, u->cur.prio);
    if (slot < 0) { a->stats_dropped++; return; }
    int chan = sfx_play(s->tag, volume, pan);
    if (chan < 0) { a->stats_dropped++; return; }
    uint32_t ms = sfx_duration_ms(s->tag);
    int32_t ticks = ms ? (int32_t)(ms * 30u / 1000u) + 2 : (int32_t)s->ticks;
    a->live[slot].chan = chan;
    a->live[slot].end = a->now + ticks;
    a->live[slot].prio = u->cur.prio;
    a->live[slot].unit = (uint8_t)index;
    u->live = (int8_t)slot;
    a->stats_played++;
    if (u->voice < AIVOX_MAX_VOICES) {   /* #111: the VOCALS row's counts */
        if (s->voc >= AIVOX_VOC_PAIN_MINOR && s->voc <= AIVOX_VOC_PAIN_SHIELD) { if (a->voice_pain[u->voice] < UINT16_MAX) a->voice_pain[u->voice]++; }
        else if ((s->voc == AIVOX_VOC_DEATH_QUIET || s->voc == AIVOX_VOC_DEATH_VIOLENT || s->voc == AIVOX_VOC_DEATH_INSTANT || s->voc == AIVOX_VOC_DEATH_FLYING) && a->voice_death[u->voice] < UINT16_MAX) a->voice_death[u->voice]++;
    }
}

/* ai_communication_started :3726 */
static void started(aivox_t *a, aivox_unit_t *u, unsigned faction) {
    switch (u->cur.prio) {
    case AIVOX_NONE: case AIVOX_IDLE: case AIVOX_PAIN: case AIVOX_INVOLUNTARY: case AIVOX_DEATH: break;
    default:
        if (!u->cur.timers_done) { speech_timers(a, u, u->cur.prio, -1, team_of(faction)); u->cur.timers_done = 1; }
    }
}

/* unit_dialogue_update :975 for one tick (the idle chatter of actor_communication_update is idle_tick). */
static void dialogue_tick(aivox_t *a, aivox_unit_t *u, unsigned index, const gameplay_actor_t *act, const aivox_listener_t *l) {
    if (u->minor_decay > 0 && --u->minor_decay == 0 && u->minor_sounds > 0) { u->minor_sounds--; u->minor_decay = 22; }
    if (u->minor_timer > 0) u->minor_timer--;
    if (u->minor_timer > 0) u->minor_timer--;   /* as the original game, kept (unit_dialogue.c:995): counts down twice */
    /* and the major pain timer never counts down, so a unit cries out in major pain once (:1017 comment) */
    if (u->cur.prio > AIVOX_NONE) {
        if (u->pre_delay > 0) u->pre_delay--;
        else {
            if (!u->played) {
                if (u->cur.slot >= 0) start_sound(a, u, index, act, l);
                started(a, u, act->faction);
                u->played = 1;
            }
            if (u->sound_timer > 0) u->sound_timer--;
            else {
                u->finished = 1;
                if (u->post_delay > 0) u->post_delay--;
            }
        }
    }
    if (u->cur.prio > AIVOX_NONE && u->sound_timer == 0 && u->post_delay == 0) u->cur.prio = AIVOX_NONE;
    if (u->cur.prio == AIVOX_NONE && u->queued.prio > AIVOX_NONE) {
        aivox_item_t item = u->queued;
        speak(a, u, AIVOX_PLAY_IMMEDIATE_DEQUEUE, &item);
    }
}

static void say(const aivox_t *a, aivox_unit_t *u, int play_type, int prio, int voc, int slot, int delay, int pause, int timers_done) {
    aivox_item_t item = { (uint8_t)prio, (uint8_t)voc, (uint8_t)timers_done, 0, (int16_t)slot, (int16_t)delay, (int16_t)pause };
    speak(a, u, play_type, &item);
}

/* ---- units ---- */
static int variant_voice(const aivox_t *a, uint32_t variant, uint32_t id, const uint8_t **idle) {
    for (uint32_t i = 0; i < a->variant_count; i++) {
        const aivox_variant_t *r = &a->variants[i];
        if (r->actv != variant) continue;
        *idle = r->idle;
        if (!r->pool) return r->voice != AIVOX_NO_VOICE && a->voices[r->voice].ready ? r->voice : AIVOX_NO_VOICE;
        /* unit_dialogue_determine_variant :402 takes the variants in turn; a stable pick by spawn id keeps one actor on one voice */
        unsigned n = 0, pick;
        for (uint32_t v = 0; v < a->voice_count; v++) n += a->voices[v].pool == r->pool && a->voices[v].ready;
        if (!n) return AIVOX_NO_VOICE;
        pick = (id * 2654435761u >> 8) % n;
        for (uint32_t v = 0; v < a->voice_count; v++)
            if (a->voices[v].pool == r->pool && a->voices[v].ready && pick-- == 0) return (int)v;
    }
    return AIVOX_NO_VOICE;
}

static aivox_unit_t *bind(aivox_t *a, unsigned index, const gameplay_actor_t *act) {
    aivox_unit_t *u = &a->units[index];
    if (u->id == act->id) return u;
    static const uint8_t none[4] = { 0, 0, 0, 0 };
    const uint8_t *idle = none;
    dce_memset(u, 0, sizeof(*u));
    u->id = act->id;
    u->live = -1;
    u->last_finished = AIVOX_NONE_TIME;
    u->voice = (uint8_t)variant_voice(a, act->variant_tag, act->id, &idle);
    dce_memcpy(u->idle, idle, 4);
    return u;
}

static void release(aivox_t *a, unsigned index) {
    aivox_unit_t *u = &a->units[index];
    dce_memset(u, 0, sizeof(*u));
    u->id = UINT32_MAX; u->voice = AIVOX_NO_VOICE; u->live = -1;
}

/* actor_communication_update :3033 */
static void idle_tick(aivox_t *a, aivox_unit_t *u, const gameplay_actor_t *act) {
    if (act->ai_flags & GP_AI_BRAINDEAD) return;   /* mode braindead: below _actor_mode_alert */
    int in_combat = act->target != GP_TARGET_NONE && act->last_seen > 0.0f;
    if (u->idle_timer == 0 || u->idle_combat != in_combat) reset_idle(a, u, in_combat);
    if (u->idle_timer > 0 && --u->idle_timer == 0) {
        int voc = in_combat ? AIVOX_VOC_IDLE_COMBAT : AIVOX_VOC_IDLE, slot;
        int play = aivox_test_speech(a, u, AIVOX_IDLE, 1, 0, voc, u->dead, &slot);
        if (play > AIVOX_PLAY_NONE) say(a, u, play, AIVOX_IDLE, voc, slot, 0, 0, 0);
    }
}

/* unit_make_damage_sound :733, the alive branch */
static void run_hurt(aivox_t *a, aivox_unit_t *u, float recent) {
    int took_body = recent > 0.0f, took_major = recent >= 0.6f, voc = -1, involuntary = 0;
    if (u->major_timer == 0) {
        if (took_major) { involuntary = 1; voc = AIVOX_VOC_PAIN_MAJOR; }
        else if (u->minor_timer == 0 && u->minor_sounds < 3 && (u->cur.prio == AIVOX_NONE || frand(a) < 0.4f))
            voc = took_body ? AIVOX_VOC_PAIN_MINOR : AIVOX_VOC_PAIN_SHIELD;
    }
    if (voc < 0) return;
    int prio = involuntary ? AIVOX_INVOLUNTARY : AIVOX_PAIN, slot;
    int play = aivox_test_speech(a, u, prio, 1, 0, voc, u->dead, &slot);
    if (play == AIVOX_PLAY_NONE) return;
    say(a, u, play, prio, voc, slot, 0, 7, 0);
    if (took_major) u->major_timer = 60;
    else { u->minor_sounds++; u->minor_timer = 30; u->minor_decay = 22; }
}

static void run_die(aivox_t *a, aivox_unit_t *u, uint8_t how) {
    int voc = (how & 1) ? AIVOX_VOC_DEATH_FLYING : !(how & 4) ? AIVOX_VOC_DEATH_QUIET :
              (how & 2) ? AIVOX_VOC_DEATH_INSTANT : AIVOX_VOC_DEATH_VIOLENT, slot;
    int play = aivox_test_speech(a, u, AIVOX_DEATH, 1, 0, voc, u->dead, &slot);
    if (play != AIVOX_PLAY_NONE) say(a, u, play, AIVOX_DEATH, voc, slot, 0, 7, 0);
    /* ai_handle_unit_effect(death scream) for the neighbours: not ported (docs/archive/audio/AUDIO.md, Vocals) */
}

/* unit_scream :895 for a grenade attached to us */
static void run_scream(aivox_t *a, aivox_unit_t *u) {
    int voc = frand(a) < 0.5f ? AIVOX_VOC_HURT_GRENADE : AIVOX_VOC_SCREAM_PAIN;
    int slot = find_slot(a, u->voice, voc, 0);   /* the udlg itself must have the slot (:640) */
    if (slot < 0) return;
    int play = aivox_test_speech(a, u, AIVOX_SCREAM, 1, 0, voc, u->dead, &slot);
    if (play != AIVOX_PLAY_NONE) say(a, u, play, AIVOX_SCREAM, voc, slot, 0, 7, 0);
}

/* ai_communication_event :5770 for sighted_enemy / found_enemy, one speaker. */
typedef struct { float weight; uint8_t usage; int slot, play, delay; } possibility_t;
static void choose_line(aivox_t *a, aivox_unit_t *u, const gameplay_actor_t *act, float rating, int event, int never, int lost, int hostility, int cause_player, int extra_delay);
__attribute__((noinline)) static void run_sighted(aivox_t *a, aivox_unit_t *u, const gameplay_actor_t *act, const aivox_pending_t *p,
                                                   const aivox_listener_t *l, const aivox_world_t *world) {
    if (act->state == GP_DEAD || (act->ai_flags & GP_AI_BRAINDEAD)) return;
    float head[3];
    head_of(act, head);
    float rating = aivox_player_rating(head, l, world);
    if (rating <= 0.0f) return;
    int event = p->kind == GP_SIGHT_FIRST ? EV_SIGHTED : EV_FOUND;
    choose_line(a, u, act, rating, event, p->kind == GP_SIGHT_FIRST, p->kind == GP_SIGHT_FIRST || p->unseen >= LOST_TICKS, HOST_ANY, 0, 0);
}

/* The possibility loop of ai_communication_event :6290 for one speaker `u` (rating = its player rating): every usage of the event whose requirements hold, one picked
 * by weight, spoken after extra_delay ticks. hostility / cause_player: the event's (death events), HOST_ANY for the sighted ones. */
__attribute__((noinline)) static void choose_line(aivox_t *a, aivox_unit_t *u, const gameplay_actor_t *act, float rating, int event, int never, int lost,
                                                   int hostility, int cause_player, int extra_delay) {
    int near = rating < LOW_RATING, team = team_of(act->faction);
    possibility_t pick[AIVOX_USAGES];
    unsigned count = 0;
    float total = 0.0f;
    for (unsigned k = 0; k < AIVOX_USAGES; k++) {
        const usage_t *use = &usages[k];
        if (use->event != event) continue;
        if (a->scripted && use->comm_priority < COMM_YELL) continue;                  /* :6269 scripted dialogue wins */
        if ((use->status == STATUS_NEVER && !never) || (use->status == STATUS_LOST && !lost)) continue;
        if (use->hostility != HOST_ANY && use->hostility != hostility) continue;       /* required_hostility :6283 */
        if (use->cause_player && !cause_player) continue;                              /* required_cause_race :6320 */
        /* :6130 the team speech clocks: a priority is disabled while a clock reads below its tolerance and the delay is what remains.
         * OpenCE re-enables a disabled priority whose minimum tolerance (slot 4) is positive (the "BUG (original)" comment at :6173:
         * it compares the delay it has not written yet), so shouts and calls are only delayed, never refused. */
        int prio = use->comm_priority, delay = 0, disabled = 0;
        const float *tol = timer_tolerance[prio][near];
        if (prio >= 1 && prio < COMM_YELL) {
            int since[3] = { imax(0, a->now - a->last_chatter[team]), imax(0, a->now - a->last_talk[team]), imax(0, a->now - a->last_shout[team]) };
            static const uint8_t which[3] = { 0, 1, 3 };
            for (unsigned t = 0; t < 3; t++) {
                if (!(tol[which[t]] > 0.0f)) continue;
                int remaining = (int)(tol[which[t]] * 30.0f) - since[t];
                if (remaining > 0) { disabled = 1; delay = imax(delay, remaining); }
            }
            if (disabled && tol[4] > 0.0f && 0 < tol[4] * 30.0f) disabled = 0;
        }
        if (disabled) continue;
        const aivox_usage_state_t *st = &a->usage[k][team];
        float repeat = 1.0f;
        if (prio < COMM_EXCLAIM) {
            if (st->last_spoken != AIVOX_NONE_TIME) {
                repeat = (float)(a->now - st->last_spoken) * 0.0011111111f;
                repeat = shz_saturatef(repeat);   /* finite: an int tick difference times a constant */
            }
            if (st->disable_until != AIVOX_NONE_TIME) {
                int remaining = st->disable_until - a->now + (near ? LOW_PRIORITY_TIMEOUT : 0);
                if (remaining > 0) continue;
            }
        }
        int slot, play = aivox_test_speech(a, u, comm_speech_priority[prio], 0, 1, use->voc, u->dead, &slot);   /* usage flags: no lookup */
        if (play == AIVOX_PLAY_NONE) continue;
        float weight = (play == AIVOX_PLAY_QUEUE ? 0.3f : 1.0f) * rating * use->weight * repeat;
        if (weight <= 0.0f) continue;
        pick[count] = (possibility_t){ weight, (uint8_t)k, slot, play, delay };
        total += weight;
        count++;
    }
    if (!count) return;
    unsigned chosen = 0;
    if (count > 1) {   /* :7066 the first possibility whose running total reaches the random draw; the last one is the fallback */
        float draw = frand(a) * total, running = 0.0f;
        for (chosen = 0; chosen < count - 1; chosen++) {
            running += pick[chosen].weight;
            if (running >= draw) break;
        }
    }
    const possibility_t *w = &pick[chosen];
    int prio = usages[w->usage].comm_priority;
    say(a, u, w->play, comm_speech_priority[prio], usages[w->usage].voc, w->slot, w->delay + extra_delay, 24, 1);
    speech_timers(a, u, comm_speech_priority[prio], w->usage, team);   /* :7192 right after unit_speak */
}

/* ai_communication_find_global_actor_to_talk :2379 for protagonist friend (mode friend: not an enemy of the dead unit's team; the dead unit itself never; 10 wu of the dead
 * unit or of its killer; near-player rating 0 refuses, else weight 10 + 5 x rating; the unit must be able to speak the row's line). The witness test OpenCE makes through the
 * actor's props (it must know the dead unit) is a distance here: the port has no prop memory (HYPOTHESIS, docs/archive/audio/AUDIO.md Vocals). */
__attribute__((noinline)) static void run_friend_died(aivox_t *a, const gameplay_t *g, const aivox_pending_t *p, const aivox_listener_t *l, const aivox_world_t *world) {
    const gameplay_actor_t *dead = &g->actors[p->slot];
    float subject[3], cause[3] = { 0, 0, 0 };
    head_of(dead, subject);
    int have_cause = 0, killer_player = p->flags & 1;
    if (killer_player) { dce_memcpy(cause, l->eye, sizeof cause); have_cause = 1; }
    else if (p->unseen && p->unseen - 1 < GP_MAX_ACTORS && g->actors[p->unseen - 1].occupied) { head_of(&g->actors[p->unseen - 1], cause); have_cause = 1; }
    const float range2 = FRIEND_RANGE * FRIEND_RANGE;
    int best = -1;
    float best_weight = 0.0f, best_rating = 0.0f;
    for (unsigned i = 0; i < GP_MAX_ACTORS; i++) {
        const gameplay_actor_t *c = &g->actors[i];
        if (i == p->slot || !c->occupied || c->state == GP_DEAD || (c->ai_flags & GP_AI_BRAINDEAD)) continue;
        if (gameplay_factions_hostile(g, dead->faction, c->faction)) continue;          /* mode friend: !enemy */
        float head[3];
        head_of(c, head);
        if (shz_vec3_distance_sqr(vec(head), vec(subject)) >= range2 && !(have_cause && shz_vec3_distance_sqr(vec(head), vec(cause)) < range2)) continue;
        aivox_unit_t *cu = bind(a, i, c);
        if (cu->voice == AIVOX_NO_VOICE) continue;
        cu->dead = 0;
        float rating = aivox_player_rating(head, l, world);
        if (rating <= 0.0f) continue;                                               /* _find_actor_near_to_players_bit */
        if (aivox_test_speech(a, cu, comm_speech_priority[usages[AIVOX_USAGES - 2].comm_priority], 0, 1, AIVOX_VOC_FRIEND_DIED, 0, NULL) == AIVOX_PLAY_NONE) continue;
        float weight = rating * 5.0f + 10.0f;
        if (weight > best_weight) { best = (int)i; best_weight = weight; best_rating = rating; }
    }
    if (best < 0) return;
    int hostility = p->kind == AIVOX_HOSTILITY_SELF ? HOST_SELF : p->kind == AIVOX_HOSTILITY_FRIEND ? HOST_FRIEND : p->kind == AIVOX_HOSTILITY_ENEMY ? HOST_ENEMY : HOST_ANY;
    choose_line(a, &a->units[best], &g->actors[best], best_rating, EV_DEATH, 0, 0, hostility, killer_player, FRIEND_DELAY);
}

static void run_pending(aivox_t *a, const gameplay_t *g, const aivox_listener_t *l, const aivox_world_t *world) {
    for (uint32_t i = 0; i < a->pending_count; i++) {
        const aivox_pending_t *p = &a->pending[i];
        if (p->slot >= GP_MAX_ACTORS) continue;
        const gameplay_actor_t *act = &g->actors[p->slot];
        if (!act->occupied || act->id != p->id) continue;
        if (g->dialogue_triggers_off && (p->type == PEND_FRIEND_DIED || p->type == PEND_SIGHTED)) continue;   /* ai_communication.c :6198: no communication line while the dialogue triggers are off (a cinematic, ai_dialogue_triggers false) */
        if (p->type == PEND_FRIEND_DIED) { run_friend_died(a, g, p, l, world); continue; }   /* the speaker is a witness, the dead unit needs no voice */
        aivox_unit_t *u = bind(a, p->slot, act);
        u->dead = act->state == GP_DEAD;
        if (u->voice == AIVOX_NO_VOICE) continue;
        switch (p->type) {
        case PEND_HURT: run_hurt(a, u, p->x); break;
        case PEND_DIE: run_die(a, u, p->flags); break;
        case PEND_SCREAM: run_scream(a, u); break;
        case PEND_SIGHTED: run_sighted(a, u, act, p, l, world); break;
        default: break;
        }
    }
    a->pending_count = 0;
}

/* ---- events ---- */
static void queue(aivox_t *a, unsigned type, const aivox_who_t *who, int kind, float x, float y, unsigned unseen, unsigned flags) {
    if (!a->loaded || who->slot < 0 || who->slot >= GP_MAX_ACTORS) return;
    if (a->pending_count >= AIVOX_MAX_PENDING) {
        if (type != PEND_DIE) return;   /* a death outranks the rest: it takes the oldest entry's place */
        dce_memmove(&a->pending[0], &a->pending[1],
            (AIVOX_MAX_PENDING - 1) * sizeof(a->pending[0]));
        a->pending_count--;
    }
    aivox_pending_t *p = &a->pending[a->pending_count++];
    p->type = (uint8_t)type; p->kind = (uint8_t)kind; p->slot = (uint8_t)who->slot; p->pad = 0;
    p->id = who->id; p->variant = who->variant; p->x = x; p->y = y;
    p->unseen = (uint16_t)(unseen > 0xFFFFu ? 0xFFFFu : unseen);
    p->faction = who->faction; p->flags = (uint8_t)flags;
}

void aivox_hurt(aivox_t *a, const aivox_who_t *who, float recent, float body) { queue(a, PEND_HURT, who, 0, recent, body, 0, 0); }
void aivox_die(aivox_t *a, const aivox_who_t *who, const aivox_death_t *how) {
    queue(a, PEND_DIE, who, 0, 0, 0, 0, (how->flying ? 1u : 0u) | (how->headshot ? 2u : 0u) | (how->aware ? 4u : 0u));
}
void aivox_friend_died(aivox_t *a, const aivox_who_t *who, int killer, int hostility) {
    queue(a, PEND_FRIEND_DIED, who, hostility, 0, 0, killer >= 0 && killer < GP_MAX_ACTORS ? (unsigned)killer + 1u : 0u, killer == -1 ? 1u : 0u);
}
void aivox_scream(aivox_t *a, const aivox_who_t *who) { queue(a, PEND_SCREAM, who, 0, 0, 0, 0, 0); }
void aivox_sighted(aivox_t *a, const aivox_who_t *who, int kind, unsigned unseen) { queue(a, PEND_SIGHTED, who, kind, 0, 0, unseen, 0); }
void aivox_set_scripted(aivox_t *a, int playing) { a->scripted = playing != 0; }

void aivox_update(aivox_t *a, uint32_t tick, const gameplay_t *g, const aivox_listener_t *l, const aivox_world_t *world) {
    if (!a->loaded) { a->pending_count = 0; return; }
    uint32_t ticks = 1;
    if (a->last_tick) {
        ticks = tick >= a->last_tick ? tick - a->last_tick : 0;   /* gameplay_init started the clock over: wait for the next tick */
        if (ticks > AIVOX_MAX_TICKS) ticks = AIVOX_MAX_TICKS;
    }
    a->last_tick = tick;
    run_pending(a, g, l, world);
    for (uint32_t t = 0; t < ticks; t++) {
        a->now++;
        for (unsigned i = 0; i < GP_MAX_ACTORS; i++) {
            const gameplay_actor_t *act = &g->actors[i];
            if (!act->occupied) {
                if (a->units[i].id != UINT32_MAX) release(a, i);
                continue;
            }
            aivox_unit_t *u = bind(a, i, act);
            if (u->voice == AIVOX_NO_VOICE) continue;
            u->dead = act->state == GP_DEAD;
            dialogue_tick(a, u, i, act, l);
            if (!u->dead && !g->dialogue_triggers_off) idle_tick(a, u, act);   /* actor_communication_update :3041: no idle chatter while the dialogue triggers are off */
        }
    }
}

void aivox_silence(aivox_t *a) {
    for (unsigned i = 0; i < AIVOX_MAX_LIVE; i++) {
        if (a->live[i].chan >= 0 && a->live[i].end > a->now) sfx_stop(a->live[i].chan);
        a->live[i].chan = -1;
    }
}

void aivox_shutdown(aivox_t *a) {
    aivox_silence(a);
    aivox_reset(a);
}

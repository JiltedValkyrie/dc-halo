/* Enemy and ally vocals: pain, death, scream, sighted and idle speech of the AI units, played from resident AICA clips.
 *
 * A port of the OpenCE unit speech machine with value-only state (no pointers into the game):
 *   units/unit_dialogue.c   unit_test_speech :229, unit_speak :607, unit_make_damage_sound :733, unit_scream :895,
 *                           unit_dialogue_update :975 (priorities, override and queue tables, the minor and major pain timers)
 *   ai/ai_communication.c   ai_communication_event :5770 for sighted_enemy / found_enemy (the usage table :1180, team timers :6104,
 *                           repeat delays, player rating :2840), ai_communication_update_speech_timers :3122,
 *                           actor_communication_update :3033 and actor_reset_idle_vocalization_timer :2637 (idle chatter)
 *   ai/actor_stimulus.c     actor_stimulus_prop_sighted :1040 (where gameplay.c raises GP_EVENT_ACTOR_SIGHTED)
 * Data: sfx/aivox.bin (DCAV, tools/assets/aivox.py) and the voice blocks of the sfx play group. Without aivox.bin, or without the
 * voices of a BSP in the index, everything here is silent (an Alpha map has neither). docs/archive/audio/AUDIO.md, "Vocals", lists the departures.
 *
 * Use: aivox_load once per level load, aivox_prepare after sfx_enter_area (the one place that reads the CD), aivox_hurt / _die /
 * _scream / _sighted from the gameplay event callback, aivox_update once per frame (it runs the 30 Hz ticks gameplay did). */
#ifndef AIVOX_H
#define AIVOX_H

#include <stddef.h>
#include <stdint.h>
#include "gameplay.h"

#define AIVOX_MAX_VOICES 16
#define AIVOX_MAX_SLOTS 256
#define AIVOX_MAX_VARIANTS 64
#define AIVOX_MAX_LIVE 3           /* concurrent AI voices on the AICA (OpenCE: 4 per sound definition, 1 per object) */
#define AIVOX_MAX_PENDING 48       /* events queued between two aivox_update calls */
#define AIVOX_MAX_TICKS 4          /* game ticks one aivox_update catches up (gameplay.c GP_MAX_STEPS) */
#define AIVOX_MIN_DISTANCE 3.0f    /* unit_dialog sound class (sound_classes.c:165): full volume inside, min / d beyond, cut past the maximum */
#define AIVOX_MAX_DISTANCE 20.0f
#define AIVOX_NO_VOICE 255
#define AIVOX_NO_SLOT (-1)
#define AIVOX_TEAMS 2              /* ai_communication.c: human, covenant (flood and sentinels count as covenant) */
#define AIVOX_USAGES 5             /* the dialogue usages this port raises: 108, 109 (sighted_enemy), 110 (found_enemy), 96, 101 (death: a friend died) */
#define AIVOX_NONE_TIME INT32_MIN

/* units.h unit_speech_priority */
enum { AIVOX_NONE, AIVOX_IDLE, AIVOX_PAIN, AIVOX_TALK, AIVOX_COMMUNICATE, AIVOX_SHOUT, AIVOX_SCRIPTED, AIVOX_INVOLUNTARY,
       AIVOX_EXCLAIM, AIVOX_SCREAM, AIVOX_DEATH, AIVOX_PRIORITIES };
/* unit_test_speech results (ai_communication.c:663 and the immediate ones) */
enum { AIVOX_PLAY_NONE, AIVOX_PLAY_QUEUE, AIVOX_PLAY_IMMEDIATE, AIVOX_PLAY_IMMEDIATE_DEQUEUE };
/* dialogue vocalization indices (units/dialogue_definitions.c names) */
enum { AIVOX_VOC_IDLE = 0, AIVOX_VOC_IDLE_COMBAT = 1, AIVOX_VOC_PAIN_MINOR = 6, AIVOX_VOC_PAIN_MAJOR = 7, AIVOX_VOC_PAIN_SHIELD = 8,
       AIVOX_VOC_SCREAM_FEAR = 10, AIVOX_VOC_SCREAM_PAIN = 11, AIVOX_VOC_DEATH_QUIET = 14, AIVOX_VOC_DEATH_VIOLENT = 15,
       AIVOX_VOC_DEATH_INSTANT = 18, AIVOX_VOC_DEATH_FLYING = 19, AIVOX_VOC_HURT_GRENADE = 39,
       AIVOX_VOC_FRIEND_DIED = 96, AIVOX_VOC_FRIEND_KILLED_BY_PLAYER = 101,
       AIVOX_VOC_NEW_ENEMY = 108, AIVOX_VOC_RECENT_ENEMY = 109, AIVOX_VOC_OLD_ENEMY = 110 };

/* ---- the DCAV table (tools/assets/aivox.py), as read ---- */
typedef struct { char block[17]; uint16_t first, count; uint8_t pool, ready, ally; } aivox_voice_t;   /* ready: the block is resident; ally: DCAV flags bit0 (AIVOX_VOICE_ALLY) */
#define AIVOX_VOICE_ALLY 1u   /* tools/assets/aivox.py VOICE_ALLY: a human ally's voice, tier T4a (docs/archive/audio/AUDIO_TIERS.md): loaded by aivox_prepare_allies */
typedef struct { uint32_t tag; uint16_t ticks; uint8_t voc, exact; } aivox_slot_t;
typedef struct { uint32_t actv; uint8_t voice, pool, idle[4]; } aivox_variant_t;   /* idle: noncombat lo/hi, combat lo/hi in 0.1 s */

/* ---- state ---- */
typedef struct { uint8_t prio, voc, timers_done, pad; int16_t slot, delay, pause; } aivox_item_t;   /* unit_speech_item */
typedef struct {
    uint32_t id;                            /* the actor this record belongs to, UINT32_MAX: none */
    aivox_item_t cur, queued;
    int16_t pre_delay, sound_timer, post_delay;
    int16_t minor_decay, minor_sounds, minor_timer, major_timer;
    int32_t last_finished;                  /* unit.speech.last_speech_finished_time */
    int16_t idle_timer;
    uint8_t idle[4];                        /* the variant's idle speech bounds: noncombat lo/hi, combat lo/hi, 0.1 s */
    uint8_t voice, played, finished, idle_combat, dead;
    int8_t live;                            /* live voice record of the sound this unit started last, -1 */
} aivox_unit_t;
typedef struct { int32_t last_spoken, disable_until; } aivox_usage_state_t;
typedef struct { int chan; int32_t end; uint8_t prio, unit; } aivox_live_t;
typedef struct { uint8_t type, kind, slot, pad; uint32_t id, variant; float x, y; uint16_t unseen; uint8_t faction, flags; } aivox_pending_t;

typedef struct {
    int loaded;                             /* a DCAV table was read */
    uint32_t voice_count, slot_count, variant_count;
    aivox_voice_t voices[AIVOX_MAX_VOICES];
    aivox_slot_t slots[AIVOX_MAX_SLOTS];
    aivox_variant_t variants[AIVOX_MAX_VARIANTS];
    aivox_unit_t units[GP_MAX_ACTORS];
    aivox_usage_state_t usage[AIVOX_USAGES][AIVOX_TEAMS];
    int32_t last_chatter[AIVOX_TEAMS], last_talk[AIVOX_TEAMS], last_shout[AIVOX_TEAMS];   /* ai_globals team speech clocks */
    aivox_live_t live[AIVOX_MAX_LIVE];
    aivox_pending_t pending[AIVOX_MAX_PENDING];
    uint32_t pending_count;
    int32_t now;                            /* game ticks run so far */
    uint32_t last_tick;                     /* gameplay.tick of the last aivox_update, 0: none yet */
    uint32_t rng;
    int scripted;                           /* a scripted line plays (sound_scripted_dialog_is_playing) */
    uint32_t stats_played, stats_dropped;   /* sounds started / refused for lack of a live voice or inaudible */
    uint16_t voice_pain[AIVOX_MAX_VOICES], voice_death[AIVOX_MAX_VOICES];   /* #111: pain / death clips started, per voice (the VOCALS row) */
} aivox_t;

/* What the speaker is, as the gameplay event callback knows it. */
typedef struct { int slot; uint32_t id, variant; uint8_t faction; } aivox_who_t;
/* The listener (the player's head): sound position, view right (pan) and forward (the player rating's facing term) vectors. */
typedef struct { float eye[3], right[3], forward[3]; } aivox_listener_t;
/* Optional: 1 when the way between two points is clear (the player rating's line of sight); NULL: clear. */
typedef float (*aivox_trace_fn)(void *user, const float from[3], const float to[3]);
typedef struct { aivox_trace_fn trace; void *user; } aivox_world_t;
typedef struct { uint8_t aware, flying, headshot; } aivox_death_t;   /* the proxies unit_make_damage_sound reads, see aivox_die */

void aivox_reset(aivox_t *a);                                /* forget everything (a new level); silent until aivox_load */
void aivox_vocals_row(const aivox_t *a);                     /* #111: one serial row of what the vocals played this load (a level exit) */
int aivox_parse(aivox_t *a, const uint8_t *data, size_t size);   /* a DCAV table: 0 ok, -1 bad (the state stays empty) */
int aivox_load(aivox_t *a, const char *path);                /* aivox_parse of the file; -1 and silent when missing */
/* After sfx_enter_area: preloads (sfx_preload_block, one read each) the voice blocks the BSP's area holds. Returns the voices ready. */
int aivox_prepare(aivox_t *a);
/* T4a (the lead's ruling 2026-10-31): the human allies' voice blocks, which aivox_prepare leaves out; called after the variety and the ambient details,
 * before the chatter, so a marine's pain and death are the first sounds to give when the AICA is full. Returns the voices made ready. */
int aivox_prepare_allies(aivox_t *a);
/* AICA tier 4 (her ruling 2026-10-31): the chatter block of every ready voice (tools/assets/aivox.py: <block>_c, the idle / sighted / friend died clips; the voice's own block holds pain,
 * scream and death). Called after the ambience; a block that does not fit is left out and those lines play nothing (sfx_play: resident permutations only). Returns the blocks loaded. */
int aivox_prepare_chatter(aivox_t *a);

/* Speech events. All are queued and run by the next aivox_update, in the order they came. */
/* unit_make_damage_sound, alive: recent = the actor's recent body damage fraction after the hit, body = this hit's share. */
void aivox_hurt(aivox_t *a, const aivox_who_t *who, float recent, float body);
/* unit_make_damage_sound, died: aware = the actor was in definite combat (severe), flying = an explosive death (instantaneous
 * acceleration >= 2), headshot = killed_instantly. */
void aivox_die(aivox_t *a, const aivox_who_t *who, const aivox_death_t *how);
/* unit_scream(grenade attached to us). */
void aivox_scream(aivox_t *a, const aivox_who_t *who);
/* actor_stimulus_prop_sighted: kind GP_SIGHT_FIRST / GP_SIGHT_AGAIN, unseen = ticks since the actor last saw an enemy. */
void aivox_sighted(aivox_t *a, const aivox_who_t *who, int kind, unsigned unseen);

/* ai_handle_death :940 -> ai_communication_event(death): a friend of the dead unit within 10 wu speaks (vocalizations 96, and 101 when the player killed it).
 * killer: -1 the player, an actor slot, GP_TARGET_NONE nobody (gameplay_actor_t.death_source); hostility: AIVOX_HOSTILITY_*. */
enum { AIVOX_HOSTILITY_NONE = 0, AIVOX_HOSTILITY_SELF, AIVOX_HOSTILITY_FRIEND, AIVOX_HOSTILITY_ENEMY };
void aivox_friend_died(aivox_t *a, const aivox_who_t *who, int killer, int hostility);

/* A scripted line plays (ai_communication.c:6269: communication below the yell priority is dropped meanwhile). */
void aivox_set_scripted(aivox_t *a, int playing);
/* Runs the ticks since the last call (at most AIVOX_MAX_TICKS): queued events, unit_dialogue_update and idle chatter of every actor,
 * and starts the sounds. `tick` is gameplay.tick. */
void aivox_update(aivox_t *a, uint32_t tick, const gameplay_t *g, const aivox_listener_t *listener, const aivox_world_t *world);
void aivox_silence(aivox_t *a);                              /* stop the voices still playing (pause) */
void aivox_shutdown(aivox_t *a);                             /* silence and reset (before sfx_shutdown) */

/* The pure rules, for the host test. */
int aivox_test_speech(const aivox_t *a, const aivox_unit_t *u, int priority, int allow_lookup, int allow_queue, int voc, int dead, int *slot);
float aivox_player_rating(const float head[3], const aivox_listener_t *l, const aivox_world_t *world);
float aivox_volume(float distance);                          /* 0..1 gain of the unit_dialog class distances */

#endif

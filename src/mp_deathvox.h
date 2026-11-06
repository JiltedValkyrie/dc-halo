/* MULTIPLAYER death voices (F15.y, her order 2026-11-03). MP ELF only (level.c mp_deathvox_*). Pure: no sfx, no globals.
 *
 * OpenCE units/unit_dialogue.c:733 unit_make_damage_sound, the `died` branch (called from units.c:7195 for every unit, a player's too): the vocalization is
 *   death falling     the damage's category is falling (:790)
 *   death agonizing   flame (:794): no flame damage in a Halo CE match, not raised here
 *   death flying      instantaneous_acceleration >= 2 (:773, :798)
 *   death quiet       not severe (:802)
 *   death instant / violent   severe, killed instantly (the headshot rule, damage.c:1240) or not (:808)
 * severe, for a unit with no actor (a player; the port's bots stand in for players): recent_body_damage > the killing hit's body damage + 0.2 (:783).
 * object.recent_body_damage (objects/damage.c): every body hit adds its damage fraction (:1296; at most 1, :1297-1300), and 2 s after the last hit it falls by 1/60
 * a tick (:2128-2147). mp_dv_track_t keeps it per player from the body fraction level.c samples every match tick.
 * The sound is local on every machine (unit_dialogue.c:1032 object_impulse_sound_new; network_actors_note_speech, :1046, is for units with no player and
 * skips death speech anyway): no net cost.
 * Data: sfx/aivox.bin of an MP map (tools/assets/mp_deathvox.py): voice MP_DV_BLOCK_MALE (the player unit's udlg, sound\dialog\chief\chief) and
 * MP_DV_BLOCK_FEMALE (Halo 2 marine_tough cries, DEPARTURE: her ask), only death slots, no actor variant row.
 * ADAPTATION: OpenCE passes the killing hit's UNCLAMPED actual_damage (damage.c:1254) while recent clamps to 1 (:1297-1300); the port takes the body the
 * victim had left (the overkill is not recorded). They differ only on an overkill: there OpenCE's hit + 0.2 can pass the clamped recent (a quiet death)
 * where the port's smaller hit still reads severe (a violent one), e.g. 0.25 taken earlier, 0.5 left, a 0.9 hit.
 * HYPOTHESIS (labelled): the human's death records no damage definition, so it is never `flying` or `instant`; a fall = the last hit had no owner
 * (gameplay_player_t.hit_ownerless), so an ownerless explosion or vehicle death also plays the fall cry; the bots never fall. */
#ifndef DCE_MP_DEATHVOX_H
#define DCE_MP_DEATHVOX_H

#include <stdint.h>
#include <string.h>
#include "aivox.h"
#include "mp_engine.h"
#include "sh4zam/shz_sh4zam.h"

#define MP_DV_BLOCK_MALE "v_mp_male"       /* tools/assets/mp_deathvox.py MALE_BLOCK */
#define MP_DV_BLOCK_FEMALE "v_mp_female"   /* FEMALE_BLOCK */
#define MP_DV_SEVERE 0.2f                  /* unit_dialogue.c:782 */
#define MP_DV_DECAY_TICKS 60               /* damage.c:2137 TICKS_PER_SECOND * 2 */
#define MP_DV_DECAY 0.016666668f           /* damage.c:2138 */
#define MP_DV_NO_TIMER (-1)                /* body_damage_decay_timer NONE */

typedef struct {
    float recent[MP_MAX_PLAYERS];          /* object.recent_body_damage */
    float body[MP_MAX_PLAYERS];            /* the body fraction (1 full, 0 dead) at the last sample */
    int16_t timer[MP_MAX_PLAYERS];         /* body_damage_decay_timer, MP_DV_NO_TIMER: not decaying */
} mp_dv_track_t;

static inline void mp_dv_reset(mp_dv_track_t *t, int p) {
    if (p < 0 || p >= MP_MAX_PLAYERS) return;
    t->recent[p] = 0.0f; t->body[p] = 1.0f; t->timer[p] = MP_DV_NO_TIMER;
}
static inline void mp_dv_reset_all(mp_dv_track_t *t) { for (int p = 0; p < MP_MAX_PLAYERS; p++) mp_dv_reset(t, p); }

/* One match tick of player p: `body` is its body fraction now (0..1). A drop is a body hit (damage.c:1293-1300: timer 0, recent += it, at most 1); a full body
 * again is a new unit (a respawn: recent 0); else the decay (:2133-2145). */
static inline void mp_dv_sample(mp_dv_track_t *t, int p, float body) {
    if (p < 0 || p >= MP_MAX_PLAYERS) return;
    body = body < 0.0f ? 0.0f : body > 1.0f ? 1.0f : body;
    const float hit = t->body[p] - body;
    if (body >= 0.999f && hit < 0.0f) { mp_dv_reset(t, p); return; }
    t->body[p] = body;
    if (hit > 0.0f) {
        t->recent[p] += hit;
        if (t->recent[p] > 1.0f) t->recent[p] = 1.0f;
        t->timer[p] = 0;
        return;
    }
    if (t->timer[p] == MP_DV_NO_TIMER) return;
    if (t->timer[p] < 0x7FFF) t->timer[p]++;
    if (t->timer[p] >= MP_DV_DECAY_TICKS) t->recent[p] -= MP_DV_DECAY;
    if (t->recent[p] <= 0.0f) { t->recent[p] = 0.0f; t->timer[p] = MP_DV_NO_TIMER; }
}

/* unit_dialogue.c:780-783 at the death of player p (before this tick's sample): the killing hit adds what body was left (HYPOTHESIS, see the top). */
static inline int mp_dv_severe(const mp_dv_track_t *t, int p) {
    if (p < 0 || p >= MP_MAX_PLAYERS) return 0;
    const float hit = t->body[p];
    float recent = t->recent[p] + hit;
    if (recent > 1.0f) recent = 1.0f;
    return recent > hit + MP_DV_SEVERE;
}

/* unit_dialogue.c:785-809: the death vocalization (AIVOX_VOC_*, 16 = death falling). */
#define MP_DV_VOC_FALLING 16
static inline int mp_dv_voc(int falling, int instantaneous, int killed_instantly, int severe) {
    if (falling) return MP_DV_VOC_FALLING;
    if (instantaneous) return AIVOX_VOC_DEATH_FLYING;
    if (!severe) return AIVOX_VOC_DEATH_QUIET;
    return killed_instantly ? AIVOX_VOC_DEATH_INSTANT : AIVOX_VOC_DEATH_VIOLENT;
}

/* F-MP-GUEST-VOICES: the host's pick for a guest, in the dead entry's SNAP flags (net_snap.h NET_SNAP_DEAD_VOC). 0: not told, the quiet one. No new bytes. */
static inline unsigned mp_dv_wire(int voc) {
    switch (voc) {
    case AIVOX_VOC_DEATH_QUIET: return 1u;
    case AIVOX_VOC_DEATH_VIOLENT: return 2u;
    case MP_DV_VOC_FALLING: return 3u;
    case AIVOX_VOC_DEATH_INSTANT: return 4u;
    case AIVOX_VOC_DEATH_FLYING: return 5u;
    default: return 0u;
    }
}
static inline int mp_dv_unwire(unsigned code) {
    static const int vocs[6] = { AIVOX_VOC_DEATH_QUIET, AIVOX_VOC_DEATH_QUIET, AIVOX_VOC_DEATH_VIOLENT, MP_DV_VOC_FALLING, AIVOX_VOC_DEATH_INSTANT, AIVOX_VOC_DEATH_FLYING };
    return code < 6u ? vocs[code] : AIVOX_VOC_DEATH_QUIET;
}

/* The voice of a body: the female block when `female` and it is resident, else the male one; a male body only ever the male one (her order 11-04:
 * male bodies male voice; missing male block = silent, never the female cry); -1 none. */
static inline int mp_dv_voice(const aivox_t *a, int female) {
    int male = -1, fem = -1;
    if (!a->loaded) return -1;
    for (uint32_t i = 0; i < a->voice_count && i < AIVOX_MAX_VOICES; i++) {
        if (!a->voices[i].ready) continue;
        if (!strcmp(a->voices[i].block, MP_DV_BLOCK_MALE)) male = (int)i;
        else if (!strcmp(a->voices[i].block, MP_DV_BLOCK_FEMALE)) fem = (int)i;
    }
    return female && fem >= 0 ? fem : male;
}

/* The slot of `voc` in voice v (the bake resolved the fallback: aivox.resolve_slot), -1 none. */
static inline int mp_dv_slot(const aivox_t *a, int v, int voc) {
    if (v < 0 || (uint32_t)v >= a->voice_count) return -1;
    const aivox_voice_t *r = &a->voices[v];
    for (unsigned i = 0; i < r->count; i++) {
        const unsigned s = r->first + i;
        if (s < a->slot_count && s < AIVOX_MAX_SLOTS && a->slots[s].voc == voc) return (int)s;
    }
    return -1;
}

/* aivox.c pan_of (dsound_sdl.c spatialize): side over the horizontal distance in the listener frame, shrunk inside the minimum distance, times 0.75; 128 centred. */
static inline int mp_dv_pan(const float src[3], const aivox_listener_t *l, float d) {
    const shz_vec3_t delta = shz_vec3_sub(shz_vec3_init(src[0], src[1], src[2]), shz_vec3_init(l->eye[0], l->eye[1], l->eye[2]));
    const float side = shz_vec3_dot(delta, shz_vec3_init(l->right[0], l->right[1], l->right[2]));
    const float ahead = shz_vec3_dot(delta, shz_vec3_init(l->forward[0], l->forward[1], l->forward[2]));
    const float h2 = side * side + ahead * ahead;
    float pn = h2 > 1.0e-8f ? side * shz_inv_sqrtf(h2) : 0.0f;
    if (d < AIVOX_MIN_DISTANCE) pn *= d * shz_invf(AIVOX_MIN_DISTANCE);
    pn *= 0.75f;
    const int pan = 128 + (int)(pn * 127.0f + (pn >= 0.0f ? 0.5f : -0.5f));
    return pan < 0 ? 0 : pan > 255 ? 255 : pan;
}

#endif

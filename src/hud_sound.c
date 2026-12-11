/* HUD warning sounds, portable part. See hud_sound.h and docs/archive/feature/HUD.md (HUD warning sounds). */
#include <string.h>
#include "hud_sound.h"
#include "dce_mem.h"

/* by flag bit: shield_charge 1418, shield_hit 1416, shield_low 1420, shield_depleted 1422, health_low_heart 1424. The unhi block's lsnd
 * wrappers (1417/1419/1421/1423) only name the snd! beside them. */
const uint32_t hud_sound_default_tags[HUD_SOUND_COUNT] = { 1418, 1416, 1420, 1422, 1424 };
uint32_t hud_sound_tags[HUD_SOUND_COUNT] = { 1418, 1416, 1420, 1422, 1424 };

void hud_sound_set_tags(const uint32_t tags[HUD_SOUND_COUNT]) { dce_memcpy(hud_sound_tags, tags, sizeof(hud_sound_tags)); }

uint32_t hud_sound_flags(const hud_sound_in_t *in) {   /* hud_unit.c:454-489 */
    uint32_t flags = 0;
    if (!in->visible || in->dead || in->hide_all) return 0;   /* dead: body_vitality <= 0 (:430); hidden: show_hud FALSE (hud.c:1523) */
    if (in->last_shield != -1.0f && !in->hide_shield) {       /* :435-444, game_engine_has_shield is always true in a campaign */
        if (in->shield_charging) flags |= 1u << 0;
        if (in->last_shield > in->shield) flags |= 1u << 1;   /* the held memory, not last frame's value: one rising edge per burst */
        if (in->shield < 0.25f && in->shield > 0.0f) flags |= 1u << 2;
        if (in->shield == 0.0f) flags |= 1u << 3;
    }
    if (!in->hide_health && in->health < 0.25f) flags |= 1u << 4;   /* :465-468 */
    return flags;
}

static int volume_of(int bit) { return bit == 1 ? HUD_SND_VOL_HIT : bit == 4 ? HUD_SND_VOL_HEART : HUD_SND_VOL_LOOP; }

/* The clip length in ticks plus one, or 1 when its length is unknown. */
static int clip_ticks(const hud_sound_io_t *io, uint32_t tag) { return (int)(io->duration_ms(io->user, tag) * 30u / 1000u) + 1; }

/* A clip is stopped only while it should still be playing: after that its channel may belong to another sound. */
static void stop_if_running(hud_sound_t *s, const hud_sound_io_t *io, int bit, int ticks) {
    if (s->chan[bit] >= 0 && ticks < s->next_tick[bit]) io->stop(io->user, s->chan[bit]);
    s->chan[bit] = -1;
}

void hud_sound_reset(hud_sound_t *s) {
    dce_memset(s, 0, sizeof(*s));
    for (int i = 0; i < HUD_SOUND_COUNT; i++) s->chan[i] = -1;
}

void hud_sound_update(hud_sound_t *s, const hud_sound_io_t *io, uint32_t flags, int ticks) {   /* hud_sounds.c:55 */
    s->tick = ticks;
    for (int bit = 0; bit < HUD_SOUND_COUNT; bit++) {
        if (!((flags >> bit) & 1u)) {
            if (bit == HUD_SOUND_IMPULSE) continue;   /* an impulse finishes (:119); its clip is stopped only if the next one replaces it */
            stop_if_running(s, io, bit, ticks);       /* unattached_looping_sound_stop */
            s->next_tick[bit] = 0;
            continue;
        }
        if (bit == HUD_SOUND_IMPULSE) {   /* SOUND_DEFINITION_TAG: new impulse on the rising edge, the old one stopped first (:93-97) */
            if (s->flags_last & (1u << bit)) continue;
            stop_if_running(s, io, bit, ticks);
            s->chan[bit] = io->play(io->user, hud_sound_tags[bit], volume_of(bit));
            s->next_tick[bit] = ticks + clip_ticks(io, hud_sound_tags[bit]);
        } else if (ticks >= s->next_tick[bit]) {   /* LOOPING_SOUND_DEFINITION_TAG: no looping voice, re-trigger each clip length */
            s->chan[bit] = io->play(io->user, hud_sound_tags[bit], volume_of(bit));
            s->next_tick[bit] = ticks + clip_ticks(io, hud_sound_tags[bit]);
        }
    }
    s->flags_last = flags;
}

void hud_sound_stop_loops(hud_sound_t *s, const hud_sound_io_t *io) {
    for (int bit = 0; bit < HUD_SOUND_COUNT; bit++) {
        if (bit == HUD_SOUND_IMPULSE) continue;
        stop_if_running(s, io, bit, s->tick);
        s->next_tick[bit] = 0;
    }
}

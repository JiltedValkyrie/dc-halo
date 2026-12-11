/* MULTIPLAYER active camouflage: a shot reveals the shooter, the camo grows back (F15.k step 2, her camo check: "shooting must reveal the player over a gradient"). MP ELF only
 * (gameplay.c tick_player_shield and level.c mp_level_human_fired, under DCE_MULTIPLAYER). Pure, host tested by tests/mp_camo_test.c. OpenCE, CONFIRMED:
 * - game/game_engine.c:5512-5551 game_engine_weapon_fired (items/weapons.c:2812-2822: each shot of a player's weapon while game_engine_running): the decrease is 0.1, or the
 *   weapon's `active camo ding` when non-zero, or 0 when the weapon has _weapon_does_not_depower_active_camo_bit (game_engine_player_has_stealth_weapon, :5340-5375);
 *   applied only while active_camouflage >= 0.05, floored at 0.05, and it sets cause_for_camo_regrowth to shot fired (1).
 * - units/units.c:5657-5706: while camouflaged the value climbs each tick by the weapon in hand's `active camo regrowth rate` when the cause is shot fired and the rate is
 *   non-zero, else 1/120; above 1 it is 1 and the cause goes back to default (0). Not camouflaged: it falls 1/120 a tick (gameplay.c, unchanged).
 * - items/weapon_definitions.h:219-220 (the two fields), :41 (flag bit 13). The fields are baked per map into mpcamo.bin (tools/assets/mp_weapons.py); a map without
 *   the file reads 0 for both, which is OpenCE's own fallback (0.1 and 1/120).
 * The bots see a cloaked enemy only at or below 0.5 (actor_perception.c:4183, level.c mp_level_bodies), so a ding under 0.5 shows the shooter until the regrowth hides him. */
#ifndef DCE_MP_CAMO_H
#define DCE_MP_CAMO_H

#include <stdint.h>
#include <string.h>
#include "dce_mem.h"

#define MP_CAMO_DING_DEFAULT 0.1f                /* game_engine.c:5525 */
#define MP_CAMO_REGROWTH_DEFAULT (1.0f / 120.0f) /* units.c:5685, :5652, :5655 */
#define MP_CAMO_FLOOR 0.05f                      /* game_engine.c:5542-5548 */
#define MP_CAMO_NO_DEPOWER (1u << 13)            /* weapon_definitions.h:41 _weapon_does_not_depower_active_camo_bit (weapons.bin wpn_def_t.flags) */
#define MP_CAMO_CAUSE_SHOT 1u                    /* cause_for_camo_regrowth_shot_fired */
#define MP_CAMO_MAGIC 0x434D4344u                /* "DCMC" */
#define MP_CAMO_ROW_BYTES 12u                    /* u32 weap tag index, f32 ding, f32 regrowth rate */

/* The decrease of one shot of a weapon with this ding field and these weapon flags (game_engine.c:5525-5539). */
static inline float mp_camo_decrease(float ding, uint32_t weapon_flags) {
    if (weapon_flags & MP_CAMO_NO_DEPOWER) return 0.0f;
    return ding != 0.0f ? ding : MP_CAMO_DING_DEFAULT;
}

/* game_engine.c:5542-5548: one shot fired. */
static inline void mp_camo_fired(float *camo, uint8_t *cause, float decrease) {
    if (*camo >= MP_CAMO_FLOOR) {
        *camo -= decrease;
        *cause = (uint8_t)MP_CAMO_CAUSE_SHOT;
        if (*camo < MP_CAMO_FLOOR) *camo = MP_CAMO_FLOOR;
    }
}

/* units.c:5663-5694: this tick's climb while camouflaged. */
static inline float mp_camo_regrowth(uint8_t cause, float rate) {
    return cause == MP_CAMO_CAUSE_SHOT && rate != 0.0f ? rate : MP_CAMO_REGROWTH_DEFAULT;
}

/* units.c:5696-5701: the climb applied; above 1 the value is 1 and the cause goes back to default. */
static inline void mp_camo_grow(float *camo, uint8_t *cause, float rate) {
    *camo += mp_camo_regrowth(*cause, rate);
    if (*camo > 1.0f) { *camo = 1.0f; *cause = 0; }
}

/* units.c:5648-5706, one unit's tick: while the powerup runs (players.c:2353 counts `ticks` down; the flag is on until it reaches 0) the value climbs, after it ends it falls
 * 1/120 a tick to 0. F15.camo: the same step for a BOT body (a bot has no player datum in the port, so the match keeps ticks / value / cause for it). */
static inline void mp_camo_tick(float *camo, uint16_t *ticks, uint8_t *cause, float rate) {
    if (*ticks) { (*ticks)--; mp_camo_grow(camo, cause, rate); }
    else if (*camo > 0.0f) { *camo -= MP_CAMO_REGROWTH_DEFAULT; if (*camo < 0.0f) *camo = 0.0f; }
}

/* F15.camo, the cloak's look (DEPARTURE: OpenCE refracts the frame behind the unit, rasterizer_xbox_active_camouflage.c; the PVR cannot): a cloaked body is drawn at this opacity
 * at full camo, the viewmodel's rule (level.c camo_viewmodel_alpha) on the body. ONE constant, no player setting. 0.20 not 0.15 (Cortana 11-05: at 0.15 the body against the
 * background falls under the RGB565 dither and reads fully invisible); the boot can retune it. */
#define CLOAK_MIN_ALPHA 0.20f
static inline float mp_camo_cloak_alpha(float camo) {
    if (camo <= 0.0f) return 1.0f;
    if (camo >= 1.0f) return CLOAK_MIN_ALPHA;
    return 1.0f - camo * (1.0f - CLOAK_MIN_ALPHA);
}

/* units.c:7086-7098: a hit lowers a camouflaged unit's value by the damage's `active camouflage damage` (the flag: the powerup timer runs), to 0 at the lowest. */
static inline void mp_camo_hit(float *camo, uint16_t ticks, float damage) {
    if (!ticks || damage <= 0.0f) return;
    *camo -= damage;
    if (*camo < 0.0f) *camo = 0.0f;
}

/* mpcamo.bin ("DCMC", u32 row count, rows): the ding and regrowth rate of weap tag `tag`. 1 found, 0 not (both 0: OpenCE's fallback), -1 a bad file. */
static inline int mp_camo_find(const void *blob, uint32_t len, uint32_t tag, float *ding, float *rate) {
    const uint8_t *b = (const uint8_t *)blob;
    uint32_t head[2];
    *ding = 0.0f; *rate = 0.0f;
    if (!b || len < 8u) return -1;
    dce_memcpy(head, b, 8);
    if (head[0] != MP_CAMO_MAGIC || head[1] > (len - 8u) / MP_CAMO_ROW_BYTES) return -1;
    for (uint32_t i = 0; i < head[1]; i++) {
        uint32_t t;
        const uint8_t *r = b + 8u + i * MP_CAMO_ROW_BYTES;
        dce_memcpy(&t, r, 4);
        if (t != tag) continue;
        dce_memcpy(ding, r + 4, 4);
        dce_memcpy(rate, r + 8, 4);
        if (!(*ding >= 0.0f && *ding <= 1.0f)) *ding = 0.0f;   /* NaN or out of the tag's range: the fallback */
        if (!(*rate >= 0.0f && *rate <= 1.0f)) *rate = 0.0f;
        return 1;
    }
    return 0;
}

#endif
